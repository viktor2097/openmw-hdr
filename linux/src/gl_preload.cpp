#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "linux_config.hpp"
#include "vk_presenter.hpp"

#include <GL/gl.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER                     0x8D40
#define GL_READ_FRAMEBUFFER                0x8CA8
#define GL_DRAW_FRAMEBUFFER                0x8CA9
#define GL_DRAW_FRAMEBUFFER_BINDING        0x8CA6
#define GL_READ_FRAMEBUFFER_BINDING        0x8CAA
#define GL_RENDERBUFFER                    0x8D41
#define GL_RENDERBUFFER_BINDING            0x8CA7
#define GL_COLOR_ATTACHMENT0               0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT        0x821A
#define GL_DEPTH24_STENCIL8                0x88F0
#define GL_FRAMEBUFFER_COMPLETE            0x8CD5
#define GL_RGBA16F                         0x881A
#define GL_RGBA8                           0x8058
#define GL_HALF_FLOAT                      0x140B
#define GL_CLAMP_TO_EDGE                   0x812F
#define GL_BLEND_DST_RGB                   0x80C8
#define GL_BLEND_SRC_RGB                   0x80C9
#define GL_BLEND_DST_ALPHA                 0x80CA
#define GL_BLEND_SRC_ALPHA                 0x80CB
#define GL_PIXEL_PACK_BUFFER_BINDING       0x88ED
#endif
#ifndef GL_TEXTURE_IMMUTABLE_FORMAT
#define GL_TEXTURE_IMMUTABLE_FORMAT        0x912F
#define GL_TEXTURE_IMMUTABLE_LEVELS        0x82DF
#endif

// Minimal SDL2 ABI declarations (verified against SDL2 2.32 headers).
extern "C" {
    struct SDL_Window;
    using SDL_GLContext = void*;
    using Uint8 = uint8_t;
    using Uint32 = uint32_t;
    using Sint32 = int32_t;
    using SDL_bool = int;

    struct SDL_WindowEvent
    {
        Uint32 type;
        Uint32 timestamp;
        Uint32 windowID;
        Uint8 event;
        Uint8 padding1;
        Uint8 padding2;
        Uint8 padding3;
        Sint32 data1;
        Sint32 data2;
    };

    union SDL_Event
    {
        Uint32 type;
        SDL_WindowEvent window;
        Uint8 padding[64];
    };

    using SDL_EventFilter = int (*)(void* userdata, SDL_Event* event);
}

namespace
{
    constexpr Uint32 kSdlWindowOpenGl = 0x00000002u;
    constexpr Uint32 kSdlWindowHidden = 0x00000008u;
    constexpr Uint32 kSdlWindowVulkan = 0x10000000u;

    constexpr Uint32 kSdlQuit = 0x100u;
    constexpr Uint32 kSdlWindowEvent = 0x200u;
    constexpr Uint8 kSdlWindowEventResized = 5u;
    constexpr Uint8 kSdlWindowEventSizeChanged = 6u;
    constexpr Uint8 kSdlWindowEventClose = 14u;

    constexpr std::string_view kTrueHdrMarker = "OPENMW_TRUE_HDR_OUTPUT_PASS";
    // OpenMW 0.49-0.51 emissive shader pattern
    constexpr std::string_view kEmissiveDeclLegacy = "uniform float emissiveMult;";
    constexpr std::string_view kEmissiveTargetLegacy = "getEmissionColor().xyz * emissiveMult";
    // OpenMW 0.52+ Material-struct emissive shader patterns
    constexpr std::string_view kEmissiveTargetFrag052 = "getEmissionColor(material, passColor).xyz * material.emissiveMult";
    constexpr std::string_view kEmissiveTargetVert052 = "emissionColor * material.emissiveMult";

    struct RealFuncs
    {
        // SDL2
        SDL_Window* (*SDL_CreateWindow)(const char*, int, int, int, int, Uint32) = nullptr;
        void (*SDL_DestroyWindow)(SDL_Window*) = nullptr;
        Uint32 (*SDL_GetWindowFlags)(SDL_Window*) = nullptr;
        Uint32 (*SDL_GetWindowID)(SDL_Window*) = nullptr;
        void (*SDL_GetWindowSize)(SDL_Window*, int*, int*) = nullptr;
        void (*SDL_SetWindowSize)(SDL_Window*, int, int) = nullptr;
        void (*SDL_AddEventWatch)(SDL_EventFilter, void*) = nullptr;
        int (*SDL_PushEvent)(SDL_Event*) = nullptr;
        SDL_GLContext (*SDL_GL_CreateContext)(SDL_Window*) = nullptr;
        void (*SDL_GL_DeleteContext)(SDL_GLContext) = nullptr;
        int (*SDL_GL_MakeCurrent)(SDL_Window*, SDL_GLContext) = nullptr;
        void (*SDL_GL_SwapWindow)(SDL_Window*) = nullptr;
        int (*SDL_GL_SetSwapInterval)(int) = nullptr;
        void (*SDL_GL_GetDrawableSize)(SDL_Window*, int*, int*) = nullptr;
        void* (*SDL_GL_GetProcAddress)(const char*) = nullptr;
        SDL_bool (*SDL_Vulkan_GetInstanceExtensions)(SDL_Window*, unsigned int*, const char**) = nullptr;
        SDL_bool (*SDL_Vulkan_CreateSurface)(SDL_Window*, VkInstance, VkSurfaceKHR*) = nullptr;
        void (*SDL_Vulkan_GetDrawableSize)(SDL_Window*, int*, int*) = nullptr;

        // Proc address forwarders (lazy-resolved for H7 safety)
        void* (*glXGetProcAddress)(const GLubyte*) = nullptr;
        void* (*glXGetProcAddressARB)(const GLubyte*) = nullptr;
        void* (*eglGetProcAddress)(const char*) = nullptr;

        // Core GL
        void (*glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*) = nullptr;
        void (*glTexStorage2D)(GLenum, GLsizei, GLenum, GLsizei, GLsizei) = nullptr;
        void (*glRenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei) = nullptr;
        void (*glRenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei) = nullptr;
        void (*glBindFramebuffer)(GLenum, GLuint) = nullptr;
        void (*glGenFramebuffers)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteFramebuffers)(GLsizei, const GLuint*) = nullptr;
        void (*glFramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint) = nullptr;
        void (*glFramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint) = nullptr;
        GLenum (*glCheckFramebufferStatus)(GLenum) = nullptr;
        void (*glGenRenderbuffers)(GLsizei, GLuint*) = nullptr;
        void (*glDeleteRenderbuffers)(GLsizei, const GLuint*) = nullptr;
        void (*glBindRenderbuffer)(GLenum, GLuint) = nullptr;
        void (*glDrawBuffer)(GLenum) = nullptr;
        void (*glReadBuffer)(GLenum) = nullptr;
        void (*glShaderSource)(GLuint, GLsizei, const GLchar* const*, const GLint*) = nullptr;
        void (*glAttachShader)(GLuint, GLuint) = nullptr;
        void (*glLinkProgram)(GLuint) = nullptr;
        void (*glUseProgram)(GLuint) = nullptr;
        void (*glDeleteProgram)(GLuint) = nullptr;
        void (*glDeleteShader)(GLuint) = nullptr;
        void (*glDrawArrays)(GLenum, GLint, GLsizei) = nullptr;
        void (*glDrawElements)(GLenum, GLsizei, GLenum, const void*) = nullptr;
        void (*glBlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum) = nullptr;
        GLint (*glGetUniformLocation)(GLuint, const GLchar*) = nullptr;
        void (*glGetUniformiv)(GLuint, GLint, GLint*) = nullptr;
        void (*glUniform1f)(GLint, GLfloat) = nullptr;
        void (*glClear)(GLbitfield) = nullptr;
        void (*glClearColor)(GLclampf, GLclampf, GLclampf, GLclampf) = nullptr;
        void (*glColorMask)(GLboolean, GLboolean, GLboolean, GLboolean) = nullptr;
        void (*glViewport)(GLint, GLint, GLsizei, GLsizei) = nullptr;
        void (*glScissor)(GLint, GLint, GLsizei, GLsizei) = nullptr;
        void (*glGetBooleanv)(GLenum, GLboolean*) = nullptr;
        void (*glGetFloatv)(GLenum, GLfloat*) = nullptr;
        void (*glGetTexParameteriv)(GLenum, GLenum, GLint*) = nullptr;
        void (*glGetTexLevelParameteriv)(GLenum, GLint, GLenum, GLint*) = nullptr;

        omwhdr::GlInteropProcs interop{};
    };

    struct State
    {
        std::mutex mutex;
        bool initialized = false;
        bool isOpenMw = false;
        bool eventWatchRegistered = false;
        bool vulkanDisabled = false;
        int initFailures = 0;
        int consecutiveResizeFailures = 0;
        bool glLoaded = false;
        bool inInternal = false;

        RealFuncs real{};
        omwhdr::VkHdrPresenter presenter;

        // Visible Vulkan SDL_Window* -> Hidden OpenGL SDL_Window*
        std::unordered_map<SDL_Window*, SDL_Window*> visToHidden;
        std::unordered_map<Uint32, SDL_Window*> idToVisWin;
        std::unordered_set<SDL_Window*> initialViewportDone;
        SDL_Window* activeVisWin = nullptr;
        int swapInterval = 1;

        int width = 0;
        int height = 0;
        // Live drawable dimensions updated atomically on resize/event/query for OSG draw thread (fixes B2).
        std::atomic<int> liveW{ 0 };
        std::atomic<int> liveH{ 0 };

        GLuint hdrSceneFbo = 0;
        GLuint hdrSceneTex = 0;
        GLuint uiOverlayFbo = 0;
        GLuint uiOverlayTex = 0;
        GLuint depthRbo = 0;
        int fboW = 0;
        int fboH = 0;

        GLuint logicalDrawFbo = 0;
        GLuint logicalReadFbo = 0;
        GLuint currentProgram = 0;
        bool virtualFboActive = false;
        bool sawTrueHdrThisFrame = false;
        bool uiOverlayActive = false;
        bool hasUiDrawsThisFrame = false;
        bool emissiveBoostEnabled = false;
        uint64_t upgradedCount = 0;
        uint64_t patchedEmissiveCount = 0;

        std::unordered_set<GLuint> trueHdrShaders;
        std::unordered_map<GLuint, bool> trueHdrShaderStaticEmissive;
        std::unordered_set<GLuint> trueHdrPrograms;
        std::unordered_map<GLuint, bool> trueHdrProgramStaticEmissive;
        std::unordered_map<GLuint, GLint> trueHdrEmissiveToggleLoc;
        std::unordered_map<GLuint, GLint> emissiveBoostUniformLoc;

        GLuint ActiveVirtualDrawFbo() const
        {
            if (!virtualFboActive || hdrSceneFbo == 0)
                return 0;
            return (uiOverlayActive && uiOverlayFbo != 0) ? uiOverlayFbo : hdrSceneFbo;
        }
    };

    State& S()
    {
        static State* s = new State();
        return *s;
    }

    struct InternalGuard
    {
        bool prev;
        InternalGuard() : prev(S().inInternal) { S().inInternal = true; }
        ~InternalGuard() { S().inInternal = prev; }
    };

    bool CheckIsOpenMwProcess()
    {
        if (const char* force = std::getenv("OPENMW_HDR_FORCE"); force && force[0] == '1')
            return true;
        char buf[4096]{};
        ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n <= 0)
            return false;
        buf[n] = '\0';
        std::string name = std::filesystem::path(buf).filename().string();
        return name == "openmw" ||
               name == ".openmw-wrapped" ||
               name == "openmw-wrapped" ||
               name == "test_linux_hdr";
    }

    template <typename T>
    T ResolveNextOrLib(T& cache, const char* name, const char* libA = nullptr, const char* libB = nullptr)
    {
        if (cache)
            return cache;
        void* p = dlsym(RTLD_NEXT, name);
        if (!p && libA)
        {
            if (void* h = dlopen(libA, RTLD_LAZY | RTLD_NOLOAD))
                p = dlsym(h, name);
        }
        if (!p && libB)
        {
            if (void* h = dlopen(libB, RTLD_LAZY | RTLD_NOLOAD))
                p = dlsym(h, name);
        }
        if (p)
            cache = reinterpret_cast<T>(p);
        return cache;
    }

    template <typename T>
    T ResolveSdl(T& cache, const char* name)
    {
        return ResolveNextOrLib(cache, name, "libSDL2-2.0.so.0", "libSDL2.so");
    }

    template <typename T>
    T ResolveGlCore(T& cache, const char* name)
    {
        if (cache)
            return cache;
        void* p = dlsym(RTLD_NEXT, name);
        if (!p && S().real.SDL_GL_GetProcAddress)
            p = S().real.SDL_GL_GetProcAddress(name);
        if (!p)
        {
            if (void* h = dlopen("libGL.so.1", RTLD_LAZY | RTLD_NOLOAD))
                p = dlsym(h, name);
        }
        if (!p)
        {
            if (void* h = dlopen("libOpenGL.so.0", RTLD_LAZY | RTLD_NOLOAD))
                p = dlsym(h, name);
        }
        if (p)
            cache = reinterpret_cast<T>(p);
        return cache;
    }

    void EnsureBootstrap()
    {
        if (S().initialized)
            return;
        S().initialized = true;
        S().isOpenMw = CheckIsOpenMwProcess();

        if (S().isOpenMw)
        {
            auto cfg = omwhdr::LoadOrCreateConfig();
            if (cfg.enabled)
            {
                const char* wlDisp = std::getenv("WAYLAND_DISPLAY");
                const char* sdlDrv = std::getenv("SDL_VIDEODRIVER");
                const char* gsDisp = std::getenv("GAMESCOPE_WAYLAND_DISPLAY");
                const char* desk = std::getenv("XDG_CURRENT_DESKTOP");
                const bool inGamescope = (gsDisp && gsDisp[0] != '\0') ||
                                         (desk && std::strcmp(desk, "gamescope") == 0);
                if (!inGamescope && wlDisp && wlDisp[0] != '\0' && (!sdlDrv || sdlDrv[0] == '\0'))
                {
                    setenv("SDL_VIDEODRIVER", "wayland", 0);
                    omwhdr::LogInfo("[Linux] Auto-selected SDL_VIDEODRIVER=wayland for native Wayland HDR.");
                }
            }
            omwhdr::LogInfo("OpenMW True HDR Linux LD_PRELOAD loaded (v1.4.2-exp SDL2, Enabled=%d, EmissiveBoost=%.2fx)",
                cfg.enabled ? 1 : 0, cfg.emissiveHdrBoost);
        }
    }

    void QueryVisibleDrawableSize(SDL_Window* visWin, int& outW, int& outH)
    {
        outW = 0;
        outH = 0;
        if (!visWin)
            return;
        if (auto vkDrawable = ResolveSdl(S().real.SDL_Vulkan_GetDrawableSize, "SDL_Vulkan_GetDrawableSize"))
            vkDrawable(visWin, &outW, &outH);
        if (outW <= 0 || outH <= 0)
        {
            if (auto winSize = ResolveSdl(S().real.SDL_GetWindowSize, "SDL_GetWindowSize"))
                winSize(visWin, &outW, &outH);
        }
    }

    // Event watch fixes B1 (SDL_QUIT on closing last visible window) and B2 (live size tracking on compositor resize).
    int OnSdlEventWatch(void*, SDL_Event* ev)
    {
        if (!ev || ev->type != kSdlWindowEvent)
            return 1;

        SDL_Window* visWin = nullptr;
        size_t trackedCount = 0;
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            auto it = S().idToVisWin.find(ev->window.windowID);
            if (it != S().idToVisWin.end())
                visWin = it->second;
            trackedCount = S().visToHidden.size();
        }
        if (!visWin)
            return 1;

        if (ev->window.event == kSdlWindowEventClose && trackedCount == 1)
        {
            if (auto pushEv = ResolveSdl(S().real.SDL_PushEvent, "SDL_PushEvent"))
            {
                SDL_Event q{};
                q.type = kSdlQuit;
                pushEv(&q);
            }
        }
        else if (ev->window.event == kSdlWindowEventResized || ev->window.event == kSdlWindowEventSizeChanged)
        {
            int dw = 0, dh = 0;
            QueryVisibleDrawableSize(visWin, dw, dh);
            if (dw < 64 || dh < 64)
            {
                dw = ev->window.data1;
                dh = ev->window.data2;
            }
            if (dw >= 64 && dh >= 64)
            {
                S().liveW.store(dw, std::memory_order_relaxed);
                S().liveH.store(dh, std::memory_order_relaxed);
            }
        }
        return 1;
    }

    void* ResolveGlExt(const char* name)
    {
        if (auto sdlGetProc = ResolveSdl(S().real.SDL_GL_GetProcAddress, "SDL_GL_GetProcAddress"))
        {
            if (void* p = sdlGetProc(name))
                return p;
        }
        if (auto glxGetProc = ResolveNextOrLib(S().real.glXGetProcAddress, "glXGetProcAddress", "libGLX.so.0", "libGL.so.1"))
        {
            if (void* p = glxGetProc(reinterpret_cast<const GLubyte*>(name)))
                return p;
        }
        if (auto eglGetProc = ResolveNextOrLib(S().real.eglGetProcAddress, "eglGetProcAddress", "libEGL.so.1", nullptr))
        {
            if (void* p = eglGetProc(name))
                return p;
        }
        return dlsym(RTLD_NEXT, name);
    }

    void EnsureGlExtensions()
    {
        if (S().glLoaded)
            return;

        auto load = [&](auto& dst, const char* primary, const char* fallback = nullptr) {
            if (dst) return;
            void* p = ResolveGlExt(primary);
            if (!p && fallback) p = ResolveGlExt(fallback);
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(p);
        };

        ResolveGlCore(S().real.glTexImage2D, "glTexImage2D");
        ResolveGlCore(S().real.glDrawArrays, "glDrawArrays");
        ResolveGlCore(S().real.glDrawElements, "glDrawElements");
        ResolveGlCore(S().real.glDrawBuffer, "glDrawBuffer");
        ResolveGlCore(S().real.glReadBuffer, "glReadBuffer");
        ResolveGlCore(S().real.glClear, "glClear");
        ResolveGlCore(S().real.glClearColor, "glClearColor");
        ResolveGlCore(S().real.glColorMask, "glColorMask");
        ResolveGlCore(S().real.glViewport, "glViewport");
        ResolveGlCore(S().real.glScissor, "glScissor");
        ResolveGlCore(S().real.glGetBooleanv, "glGetBooleanv");
        ResolveGlCore(S().real.glGetFloatv, "glGetFloatv");
        ResolveGlCore(S().real.glGetTexParameteriv, "glGetTexParameteriv");
        ResolveGlCore(S().real.glGetTexLevelParameteriv, "glGetTexLevelParameteriv");

        ResolveGlCore(S().real.interop.glGenTextures, "glGenTextures");
        ResolveGlCore(S().real.interop.glDeleteTextures, "glDeleteTextures");
        ResolveGlCore(S().real.interop.glBindTexture, "glBindTexture");
        ResolveGlCore(S().real.interop.glTexParameteri, "glTexParameteri");
        ResolveGlCore(S().real.interop.glGetIntegerv, "glGetIntegerv");
        ResolveGlCore(S().real.interop.glGetString, "glGetString");
        ResolveGlCore(S().real.interop.glGetError, "glGetError");
        ResolveGlCore(S().real.interop.glFlush, "glFlush");
        ResolveGlCore(S().real.interop.glFinish, "glFinish");
        ResolveGlCore(S().real.interop.glReadPixels, "glReadPixels");
        ResolveGlCore(S().real.interop.glPixelStorei, "glPixelStorei");
        ResolveGlCore(S().real.interop.glIsEnabled, "glIsEnabled");
        ResolveGlCore(S().real.interop.glEnable, "glEnable");
        ResolveGlCore(S().real.interop.glDisable, "glDisable");

        load(S().real.interop.glGetStringi, "glGetStringi");
        load(S().real.glTexStorage2D, "glTexStorage2D");
        load(S().real.glRenderbufferStorage, "glRenderbufferStorage", "glRenderbufferStorageEXT");
        load(S().real.glRenderbufferStorageMultisample, "glRenderbufferStorageMultisample", "glRenderbufferStorageMultisampleEXT");
        load(S().real.glBindFramebuffer, "glBindFramebuffer", "glBindFramebufferEXT");
        load(S().real.glGenFramebuffers, "glGenFramebuffers", "glGenFramebuffersEXT");
        load(S().real.glDeleteFramebuffers, "glDeleteFramebuffers", "glDeleteFramebuffersEXT");
        load(S().real.glFramebufferTexture2D, "glFramebufferTexture2D", "glFramebufferTexture2DEXT");
        load(S().real.glFramebufferRenderbuffer, "glFramebufferRenderbuffer", "glFramebufferRenderbufferEXT");
        load(S().real.glCheckFramebufferStatus, "glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
        load(S().real.glGenRenderbuffers, "glGenRenderbuffers", "glGenRenderbuffersEXT");
        load(S().real.glDeleteRenderbuffers, "glDeleteRenderbuffers", "glDeleteRenderbuffersEXT");
        load(S().real.glBindRenderbuffer, "glBindRenderbuffer", "glBindRenderbufferEXT");
        load(S().real.glShaderSource, "glShaderSource");
        load(S().real.glAttachShader, "glAttachShader");
        load(S().real.glLinkProgram, "glLinkProgram");
        load(S().real.glUseProgram, "glUseProgram");
        load(S().real.glDeleteProgram, "glDeleteProgram");
        load(S().real.glDeleteShader, "glDeleteShader");
        load(S().real.glBlendFuncSeparate, "glBlendFuncSeparate", "glBlendFuncSeparateEXT");
        load(S().real.glGetUniformLocation, "glGetUniformLocation");
        load(S().real.glGetUniformiv, "glGetUniformiv");
        load(S().real.glUniform1f, "glUniform1f");

        S().real.interop.glGenFramebuffers = S().real.glGenFramebuffers;
        S().real.interop.glDeleteFramebuffers = S().real.glDeleteFramebuffers;
        S().real.interop.glBindFramebuffer = S().real.glBindFramebuffer;
        S().real.interop.glFramebufferTexture2D = S().real.glFramebufferTexture2D;
        S().real.interop.glCheckFramebufferStatus = S().real.glCheckFramebufferStatus;
        load(S().real.interop.glBlitFramebuffer, "glBlitFramebuffer", "glBlitFramebufferEXT");
        load(S().real.interop.glGenBuffers, "glGenBuffers", "glGenBuffersARB");
        load(S().real.interop.glDeleteBuffers, "glDeleteBuffers", "glDeleteBuffersARB");
        load(S().real.interop.glBindBuffer, "glBindBuffer", "glBindBufferARB");
        load(S().real.interop.glBufferData, "glBufferData", "glBufferDataARB");
        load(S().real.interop.glMapBuffer, "glMapBuffer", "glMapBufferARB");
        load(S().real.interop.glUnmapBuffer, "glUnmapBuffer", "glUnmapBufferARB");

        load(S().real.interop.glGetUnsignedBytevEXT, "glGetUnsignedBytevEXT");
        load(S().real.interop.glGetUnsignedBytei_vEXT, "glGetUnsignedBytei_vEXT");
        load(S().real.interop.glCreateMemoryObjectsEXT, "glCreateMemoryObjectsEXT");
        load(S().real.interop.glDeleteMemoryObjectsEXT, "glDeleteMemoryObjectsEXT");
        load(S().real.interop.glImportMemoryFdEXT, "glImportMemoryFdEXT");
        load(S().real.interop.glTexStorageMem2DEXT, "glTexStorageMem2DEXT");
        load(S().real.interop.glMemoryObjectParameterivEXT, "glMemoryObjectParameterivEXT");
        load(S().real.interop.glGenSemaphoresEXT, "glGenSemaphoresEXT");
        load(S().real.interop.glDeleteSemaphoresEXT, "glDeleteSemaphoresEXT");
        load(S().real.interop.glImportSemaphoreFdEXT, "glImportSemaphoreFdEXT");
        load(S().real.interop.glSignalSemaphoreEXT, "glSignalSemaphoreEXT");
        load(S().real.interop.glWaitSemaphoreEXT, "glWaitSemaphoreEXT");
        S().glLoaded = true;
    }

    void DestroyVirtualFbos()
    {
        InternalGuard guard;
        if (S().hdrSceneFbo && S().real.glDeleteFramebuffers) S().real.glDeleteFramebuffers(1, &S().hdrSceneFbo);
        if (S().uiOverlayFbo && S().real.glDeleteFramebuffers) S().real.glDeleteFramebuffers(1, &S().uiOverlayFbo);
        if (S().hdrSceneTex && S().real.interop.glDeleteTextures) S().real.interop.glDeleteTextures(1, &S().hdrSceneTex);
        if (S().uiOverlayTex && S().real.interop.glDeleteTextures) S().real.interop.glDeleteTextures(1, &S().uiOverlayTex);
        if (S().depthRbo && S().real.glDeleteRenderbuffers) S().real.glDeleteRenderbuffers(1, &S().depthRbo);
        S().hdrSceneFbo = S().uiOverlayFbo = S().hdrSceneTex = S().uiOverlayTex = S().depthRbo = 0;
        S().fboW = S().fboH = 0;
    }

    bool EnsureVirtualFbos(int w, int h)
    {
        if (w < 64 || h < 64 || !S().glLoaded || !S().real.glGenFramebuffers)
            return false;
        if (S().hdrSceneFbo && S().fboW == w && S().fboH == h)
            return true;

        DestroyVirtualFbos();
        InternalGuard guard;

        GLint prevDraw = 0, prevRead = 0, prevTex = 0, prevRbo = 0;
        S().real.interop.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
        S().real.interop.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
        S().real.interop.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        S().real.interop.glGetIntegerv(GL_RENDERBUFFER_BINDING, &prevRbo);

        S().real.glGenRenderbuffers(1, &S().depthRbo);
        S().real.glBindRenderbuffer(GL_RENDERBUFFER, S().depthRbo);
        S().real.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);

        auto makeTarget = [&](GLenum internalFmt, GLenum type, GLuint& fbo, GLuint& tex) -> bool {
            S().real.interop.glGenTextures(1, &tex);
            S().real.interop.glBindTexture(GL_TEXTURE_2D, tex);
            S().real.glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFmt), w, h, 0, GL_RGBA, type, nullptr);
            S().real.interop.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            S().real.interop.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            S().real.interop.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            S().real.interop.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

            S().real.glGenFramebuffers(1, &fbo);
            S().real.glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            S().real.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
            S().real.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, S().depthRbo);
            return S().real.glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        };

        bool ok = makeTarget(GL_RGBA16F, GL_HALF_FLOAT, S().hdrSceneFbo, S().hdrSceneTex) &&
                  makeTarget(GL_RGBA8, GL_UNSIGNED_BYTE, S().uiOverlayFbo, S().uiOverlayTex);

        S().real.interop.glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));
        S().real.glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(prevRbo));
        S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
        S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevRead));

        if (!ok)
        {
            DestroyVirtualFbos();
            return false;
        }
        S().fboW = w;
        S().fboH = h;
        return true;
    }

    void ActivateContextForVisibleWindow(SDL_Window* visWin)
    {
        EnsureGlExtensions();
        S().activeVisWin = visWin;
        int w = 0, h = 0;
        QueryVisibleDrawableSize(visWin, w, h);
        if (w >= 64 && h >= 64)
        {
            S().width = w;
            S().height = h;
            S().liveW.store(w, std::memory_order_relaxed);
            S().liveH.store(h, std::memory_order_relaxed);
            S().virtualFboActive = EnsureVirtualFbos(w, h);
            if (S().virtualFboActive && S().real.glBindFramebuffer)
            {
                InternalGuard guard;
                S().real.glBindFramebuffer(GL_FRAMEBUFFER, S().hdrSceneFbo);
                S().logicalDrawFbo = 0;
                S().logicalReadFbo = 0;
                if (S().initialViewportDone.insert(visWin).second)
                {
                    if (S().real.glViewport) S().real.glViewport(0, 0, w, h);
                    if (S().real.glScissor) S().real.glScissor(0, 0, w, h);
                }
            }
        }
    }

    void SwitchToUiOverlayFbo()
    {
        if (S().uiOverlayActive || !S().uiOverlayFbo)
            return;
        InternalGuard guard;
        const GLboolean scissor = S().real.interop.glIsEnabled ? S().real.interop.glIsEnabled(GL_SCISSOR_TEST) : GL_FALSE;
        GLboolean mask[4]{ GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
        GLfloat prevClear[4]{};
        S().real.glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        S().real.glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
        if (scissor && S().real.interop.glDisable) S().real.interop.glDisable(GL_SCISSOR_TEST);
        S().real.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().uiOverlayFbo);
        S().real.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        S().real.glClear(GL_COLOR_BUFFER_BIT);
        S().real.glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
        S().real.glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (scissor && S().real.interop.glEnable) S().real.interop.glEnable(GL_SCISSOR_TEST);
        S().uiOverlayActive = true;
    }

    struct UiBlendGuard
    {
        bool active = false;
        GLint prevSrcRgb = 0, prevDstRgb = 0, prevSrcAlpha = 0, prevDstAlpha = 0;

        UiBlendGuard()
        {
            if (!S().real.glBlendFuncSeparate || !S().real.interop.glGetIntegerv)
                return;
            S().real.interop.glGetIntegerv(GL_BLEND_SRC_RGB, &prevSrcRgb);
            S().real.interop.glGetIntegerv(GL_BLEND_DST_RGB, &prevDstRgb);
            S().real.interop.glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevSrcAlpha);
            S().real.interop.glGetIntegerv(GL_BLEND_DST_ALPHA, &prevDstAlpha);

            if (prevSrcRgb == GL_SRC_ALPHA && prevDstRgb == GL_ONE_MINUS_SRC_ALPHA)
            {
                S().real.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                active = true;
            }
            else if (prevDstRgb == GL_ONE)
            {
                S().real.glBlendFuncSeparate(static_cast<GLenum>(prevSrcRgb), GL_ONE, GL_ZERO, GL_ONE);
                active = true;
            }
        }

        ~UiBlendGuard()
        {
            if (active && S().real.glBlendFuncSeparate)
            {
                S().real.glBlendFuncSeparate(
                    static_cast<GLenum>(prevSrcRgb),
                    static_cast<GLenum>(prevDstRgb),
                    static_cast<GLenum>(prevSrcAlpha),
                    static_cast<GLenum>(prevDstAlpha));
            }
        }
    };

    bool ShouldUpgradeRgba8(GLenum fmt, GLsizei w, GLsizei h)
    {
        const auto cfg = omwhdr::GetConfig();
        if (!cfg.enabled || S().vulkanDisabled || !cfg.upgradeSceneFbos)
            return false;
        if (fmt != GL_RGBA && fmt != GL_RGBA8)
            return false;
        if (w < 320 || h < 200)
            return false;
        const int lw = S().liveW.load(std::memory_order_relaxed);
        const int lh = S().liveH.load(std::memory_order_relaxed);
        const bool matchesCached = (S().width > 0 && S().height > 0 && w == S().width && h == S().height);
        const bool matchesLive = (lw > 0 && lh > 0 && w == lw && h == lh);
        if ((S().width > 0 && S().height > 0) || (lw > 0 && lh > 0))
            return matchesCached || matchesLive;
        return true;
    }

    SDL_Window* FindHiddenWindow(SDL_Window* visWin)
    {
        std::lock_guard<std::mutex> lock(S().mutex);
        auto it = S().visToHidden.find(visWin);
        return (it != S().visToHidden.end()) ? it->second : nullptr;
    }

    inline float SrgbToLin(float s)
    {
        s = std::clamp(s, 0.0f, 1.0f);
        return (s <= 0.04045f) ? (s / 12.92f) : std::pow((s + 0.055f) / 1.055f, 2.4f);
    }

    inline float LinToSrgb(float l)
    {
        l = std::clamp(l, 0.0f, 1.0f);
        return (l <= 0.0031308f) ? (l * 12.92f) : (1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f);
    }

    inline uint8_t FloatToU8(float v)
    {
        return static_cast<uint8_t>(std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f));
    }

    bool ParseStaticTrueHdrEmissiveBoost(std::string_view src, bool& outVal)
    {
        // OpenMW compiles non-dynamic .omwfx uniforms as "const bool uHdrEmissiveBoost=true;" or "=false;"
        constexpr std::string_view kPrefix = "const bool uHdrEmissiveBoost";
        const size_t pos = src.find(kPrefix);
        if (pos == std::string_view::npos)
            return false;
        size_t eq = src.find('=', pos + kPrefix.size());
        if (eq == std::string_view::npos || eq - pos > 48)
            return false;
        ++eq;
        while (eq < src.size() && (src[eq] == ' ' || src[eq] == '\t'))
            ++eq;
        auto isBoundary = [&](size_t end) {
            if (end >= src.size()) return true;
            const char c = src[end];
            return c == ';' || c == ' ' || c == '\t' || c == '\r' || c == '\n';
        };
        if (src.substr(eq, 4) == "true" && isBoundary(eq + 4))
        {
            outVal = true;
            return true;
        }
        if (src.substr(eq, 5) == "false" && isBoundary(eq + 5))
        {
            outVal = false;
            return true;
        }
        return false;
    }

    bool PatchEmissiveShaderSource(std::string_view combined, std::string& outPatched)
    {
        if (combined.find("omwHdrEmissiveBoost") != std::string_view::npos)
            return false;

        // Case 1: OpenMW 0.49 - 0.51 (legacy uniform float emissiveMult)
        {
            const size_t declPos = combined.find(kEmissiveDeclLegacy);
            const size_t targetPos = combined.find(kEmissiveTargetLegacy);
            if (declPos != std::string_view::npos && targetPos != std::string_view::npos && declPos < targetPos)
            {
                constexpr std::string_view kDeclRepl = "uniform float emissiveMult;\nuniform float omwHdrEmissiveBoost;";
                constexpr std::string_view kTargetRepl =
                    "(getEmissionColor().xyz * emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(getEmissionColor().r, max(getEmissionColor().g, getEmissionColor().b)))))";
                outPatched.clear();
                outPatched.reserve(combined.size() + 220);
                outPatched.append(combined.substr(0, declPos));
                outPatched.append(kDeclRepl);
                outPatched.append(combined.substr(declPos + kEmissiveDeclLegacy.size(), targetPos - (declPos + kEmissiveDeclLegacy.size())));
                outPatched.append(kTargetRepl);
                outPatched.append(combined.substr(targetPos + kEmissiveTargetLegacy.size()));
                return true;
            }
        }

        // Case 2: OpenMW 0.52+ (Material struct: objects.frag, bs/default.frag, objects.vert)
        const bool hasFrag052 = combined.find(kEmissiveTargetFrag052) != std::string_view::npos;
        const bool hasVert052 = combined.find(kEmissiveTargetVert052) != std::string_view::npos;
        if (!hasFrag052 && !hasVert052)
            return false;

        const size_t mainPos = combined.find("void main(");
        if (mainPos == std::string_view::npos)
            return false;

        outPatched.clear();
        outPatched.reserve(combined.size() + 512);
        outPatched.append(combined.substr(0, mainPos));
        outPatched.append("uniform float omwHdrEmissiveBoost;\n");

        const std::string_view target = hasFrag052 ? kEmissiveTargetFrag052 : kEmissiveTargetVert052;
        const std::string_view repl = hasFrag052
            ? std::string_view("(getEmissionColor(material, passColor).xyz * material.emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(getEmissionColor(material, passColor).r, max(getEmissionColor(material, passColor).g, getEmissionColor(material, passColor).b)))))")
            : std::string_view("(emissionColor * material.emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(emissionColor.r, max(emissionColor.g, emissionColor.b)))))");

        size_t cursor = mainPos;
        bool replacedAny = false;
        while (true)
        {
            const size_t hit = combined.find(target, cursor);
            if (hit == std::string_view::npos)
                break;
            outPatched.append(combined.substr(cursor, hit - cursor));
            outPatched.append(repl);
            cursor = hit + target.size();
            replacedAny = true;
        }
        if (!replacedAny)
            return false;
        outPatched.append(combined.substr(cursor));
        return true;
    }

    __attribute__((constructor)) void OnLoad()
    {
        EnsureBootstrap();
    }
}

// ---- Exported LD_PRELOAD Hooks ----

#pragma GCC visibility push(default)
extern "C"
{
    SDL_Window* SDL_CreateWindow(const char* title, int x, int y, int w, int h, Uint32 flags)
    {
        EnsureBootstrap();
        auto realCreate = ResolveSdl(S().real.SDL_CreateWindow, "SDL_CreateWindow");
        if (!realCreate)
            return nullptr;

        const auto cfg = omwhdr::GetConfig();
        if (!S().isOpenMw || !cfg.enabled || S().vulkanDisabled || !(flags & kSdlWindowOpenGl))
            return realCreate(title, x, y, w, h, flags);

        auto vkGetExts = ResolveSdl(S().real.SDL_Vulkan_GetInstanceExtensions, "SDL_Vulkan_GetInstanceExtensions");
        auto vkCreateSurf = ResolveSdl(S().real.SDL_Vulkan_CreateSurface, "SDL_Vulkan_CreateSurface");
        if (!vkGetExts || !vkCreateSurf)
        {
            S().vulkanDisabled = true;
            omwhdr::LogWarn("[Linux] SDL2 lacks Vulkan WSI symbols; staying on native OpenGL SDR.");
            return realCreate(title, x, y, w, h, flags);
        }

        // Convert visible window to SDL_WINDOW_VULKAN and probe real surface + present + formats before committing (fixes B3).
        const Uint32 visFlags = (flags & ~kSdlWindowOpenGl) | kSdlWindowVulkan;
        SDL_Window* visWin = realCreate(title, x, y, w, h, visFlags);
        if (!visWin)
        {
            S().vulkanDisabled = true;
            omwhdr::LogWarn("[Linux] SDL_CreateWindow(SDL_WINDOW_VULKAN) failed; falling back to native OpenGL SDR.");
            return realCreate(title, x, y, w, h, flags);
        }

        omwhdr::SdlVulkanTarget probeTarget{ visWin, vkGetExts, vkCreateSurf };
        if (!omwhdr::VkHdrPresenter::ProbeVulkanSurfaceSupport(probeTarget, cfg.allowSoftwareVulkan))
        {
            if (auto realDestroy = ResolveSdl(S().real.SDL_DestroyWindow, "SDL_DestroyWindow"))
                realDestroy(visWin);
            S().vulkanDisabled = true;
            omwhdr::LogWarn("[Linux] Vulkan surface/present probe failed; falling back to native OpenGL SDR.");
            return realCreate(title, x, y, w, h, flags);
        }

        SDL_Window* hiddenGl = realCreate("openmw-hdr-gl", 0, 0, 1, 1, kSdlWindowOpenGl | kSdlWindowHidden);
        if (!hiddenGl)
        {
            // Do NOT set vulkanDisabled: OpenMW may be probing an unsupported MSAA sample count and will retry lower (fixes H-b).
            if (auto realDestroy = ResolveSdl(S().real.SDL_DestroyWindow, "SDL_DestroyWindow"))
                realDestroy(visWin);
            omwhdr::LogWarn("[Linux] Hidden OpenGL backing window creation failed (likely unsupported GL attribute/MSAA); letting app retry.");
            return nullptr;
        }

        Uint32 winId = 0;
        if (auto getId = ResolveSdl(S().real.SDL_GetWindowID, "SDL_GetWindowID"))
            winId = getId(visWin);

        {
            std::lock_guard<std::mutex> lock(S().mutex);
            S().visToHidden[visWin] = hiddenGl;
            if (winId != 0)
                S().idToVisWin[winId] = visWin;
            if (!S().eventWatchRegistered)
            {
                if (auto addWatch = ResolveSdl(S().real.SDL_AddEventWatch, "SDL_AddEventWatch"))
                {
                    addWatch(&OnSdlEventWatch, nullptr);
                    S().eventWatchRegistered = true;
                }
            }
        }

        int dw = w, dh = h;
        QueryVisibleDrawableSize(visWin, dw, dh);
        if (dw >= 64 && dh >= 64)
        {
            S().liveW.store(dw, std::memory_order_relaxed);
            S().liveH.store(dh, std::memory_order_relaxed);
        }
        omwhdr::LogInfo("[Linux] Created Vulkan visible window (%dx%d, drawable=%dx%d) + hidden OpenGL backing window.", w, h, dw, dh);
        return visWin;
    }

    void SDL_DestroyWindow(SDL_Window* window)
    {
        EnsureBootstrap();
        SDL_Window* hiddenGl = nullptr;
        if (S().isOpenMw && window)
        {
            {
                std::lock_guard<std::mutex> lock(S().mutex);
                auto it = S().visToHidden.find(window);
                if (it != S().visToHidden.end())
                {
                    hiddenGl = it->second;
                    S().visToHidden.erase(it);
                }
                for (auto idIt = S().idToVisWin.begin(); idIt != S().idToVisWin.end(); )
                {
                    if (idIt->second == window) idIt = S().idToVisWin.erase(idIt);
                    else ++idIt;
                }
            }
            S().initialViewportDone.erase(window);
            if (S().presenter.IsInitialized() && S().presenter.TargetWindow() == window)
                S().presenter.Shutdown(S().glLoaded ? &S().real.interop : nullptr);
            if (S().activeVisWin == window)
                S().activeVisWin = nullptr;
        }

        if (auto realDestroy = ResolveSdl(S().real.SDL_DestroyWindow, "SDL_DestroyWindow"))
        {
            if (hiddenGl)
                realDestroy(hiddenGl);
            realDestroy(window);
        }
    }

    Uint32 SDL_GetWindowFlags(SDL_Window* window)
    {
        EnsureBootstrap();
        auto realFlags = ResolveSdl(S().real.SDL_GetWindowFlags, "SDL_GetWindowFlags");
        if (!realFlags)
            return 0;
        Uint32 f = realFlags(window);
        if (S().isOpenMw && window && FindHiddenWindow(window) != nullptr)
            f = (f & ~kSdlWindowVulkan) | kSdlWindowOpenGl;
        return f;
    }

    void SDL_SetWindowSize(SDL_Window* window, int w, int h)
    {
        EnsureBootstrap();
        if (auto realSetSize = ResolveSdl(S().real.SDL_SetWindowSize, "SDL_SetWindowSize"))
            realSetSize(window, w, h);
        if (S().isOpenMw && window && FindHiddenWindow(window) != nullptr)
        {
            int dw = w, dh = h;
            QueryVisibleDrawableSize(window, dw, dh);
            if (dw >= 64 && dh >= 64)
            {
                S().liveW.store(dw, std::memory_order_relaxed);
                S().liveH.store(dh, std::memory_order_relaxed);
            }
        }
    }

    void SDL_GL_GetDrawableSize(SDL_Window* window, int* w, int* h)
    {
        EnsureBootstrap();
        if (S().isOpenMw && window && FindHiddenWindow(window) != nullptr)
        {
            int dw = 0, dh = 0;
            QueryVisibleDrawableSize(window, dw, dh);
            if (dw >= 64 && dh >= 64)
            {
                S().liveW.store(dw, std::memory_order_relaxed);
                S().liveH.store(dh, std::memory_order_relaxed);
            }
            if (w) *w = dw;
            if (h) *h = dh;
            return;
        }
        if (auto realGet = ResolveSdl(S().real.SDL_GL_GetDrawableSize, "SDL_GL_GetDrawableSize"))
            realGet(window, w, h);
    }

    SDL_GLContext SDL_GL_CreateContext(SDL_Window* window)
    {
        EnsureBootstrap();
        auto realCreateCtx = ResolveSdl(S().real.SDL_GL_CreateContext, "SDL_GL_CreateContext");
        if (!realCreateCtx)
            return nullptr;

        if (S().isOpenMw && window)
        {
            if (SDL_Window* hiddenGl = FindHiddenWindow(window))
            {
                SDL_GLContext ctx = realCreateCtx(hiddenGl);
                if (ctx)
                    ActivateContextForVisibleWindow(window);
                return ctx;
            }
        }
        return realCreateCtx(window);
    }

    void SDL_GL_DeleteContext(SDL_GLContext context)
    {
        EnsureBootstrap();
        if (S().isOpenMw)
        {
            if (S().presenter.IsInitialized())
                S().presenter.Shutdown(S().glLoaded ? &S().real.interop : nullptr);
            DestroyVirtualFbos();
            S().virtualFboActive = false;
        }
        if (auto realDelete = ResolveSdl(S().real.SDL_GL_DeleteContext, "SDL_GL_DeleteContext"))
            realDelete(context);
    }

    int SDL_GL_MakeCurrent(SDL_Window* window, SDL_GLContext context)
    {
        EnsureBootstrap();
        auto realMakeCurrent = ResolveSdl(S().real.SDL_GL_MakeCurrent, "SDL_GL_MakeCurrent");
        if (!realMakeCurrent)
            return -1;

        if (S().isOpenMw && window)
        {
            if (SDL_Window* hiddenGl = FindHiddenWindow(window))
            {
                int rc = realMakeCurrent(hiddenGl, context);
                if (rc == 0 && context != nullptr)
                    ActivateContextForVisibleWindow(window);
                return rc;
            }
        }
        return realMakeCurrent(window, context);
    }

    int SDL_GL_SetSwapInterval(int interval)
    {
        EnsureBootstrap();
        if (S().isOpenMw && !S().vulkanDisabled && omwhdr::GetConfig().enabled)
        {
            bool hasTracked = false;
            {
                std::lock_guard<std::mutex> lock(S().mutex);
                hasTracked = !S().visToHidden.empty();
            }
            if (hasTracked)
            {
                S().swapInterval = interval;
                if (auto realSet = ResolveSdl(S().real.SDL_GL_SetSwapInterval, "SDL_GL_SetSwapInterval"))
                    realSet(0);
                return 0;
            }
        }
        if (auto realSet = ResolveSdl(S().real.SDL_GL_SetSwapInterval, "SDL_GL_SetSwapInterval"))
            return realSet(interval);
        return -1;
    }

    void SDL_GL_SwapWindow(SDL_Window* window)
    {
        EnsureBootstrap();
        if (!S().isOpenMw || S().vulkanDisabled || !omwhdr::GetConfig().enabled || !window || FindHiddenWindow(window) == nullptr)
        {
            if (auto realSwap = ResolveSdl(S().real.SDL_GL_SwapWindow, "SDL_GL_SwapWindow"))
                realSwap(window);
            return;
        }

        EnsureGlExtensions();
        const auto cfg = omwhdr::GetConfig();

        int curW = 0, curH = 0;
        QueryVisibleDrawableSize(window, curW, curH);

        // 1. Present the ALREADY-RENDERED frame at (fboW, fboH) BEFORE resizing virtual FBOs (fixes M7).
        if (S().virtualFboActive && S().hdrSceneFbo && S().fboW >= 64 && S().fboH >= 64)
        {
            InternalGuard guard;

            if (S().presenter.IsInitialized() && S().presenter.TargetWindow() != window)
            {
                S().presenter.Shutdown(&S().real.interop);
                S().initFailures = 0;
                S().consecutiveResizeFailures = 0;
            }

            if (!S().presenter.IsInitialized() && S().initFailures < 2)
            {
                omwhdr::SdlVulkanTarget target{
                    window,
                    ResolveSdl(S().real.SDL_Vulkan_GetInstanceExtensions, "SDL_Vulkan_GetInstanceExtensions"),
                    ResolveSdl(S().real.SDL_Vulkan_CreateSurface, "SDL_Vulkan_CreateSurface")
                };
                if (!S().presenter.Initialize(target, S().fboW, S().fboH, S().swapInterval, S().real.interop, cfg))
                {
                    ++S().initFailures;
                    if (S().initFailures >= 2)
                        omwhdr::LogError("[Linux] Vulkan presenter failed %d times; halting retries.", S().initFailures);
                }
            }
            else if (S().presenter.IsInitialized())
            {
                if (!S().presenter.IsSwapchainValid() ||
                    S().presenter.Width() != S().fboW ||
                    S().presenter.Height() != S().fboH ||
                    S().presenter.SwapInterval() != S().swapInterval)
                {
                    if (curW >= 64 && curH >= 64)
                    {
                        if (S().consecutiveResizeFailures < 5)
                        {
                            if (!S().presenter.Resize(S().fboW, S().fboH, S().swapInterval, S().real.interop, cfg))
                            {
                                ++S().consecutiveResizeFailures;
                                usleep(16000);
                            }
                            else
                            {
                                S().consecutiveResizeFailures = 0;
                            }
                        }
                        else
                        {
                            usleep(16000);
                        }
                    }
                }
            }

            if (S().presenter.IsSwapchainValid())
            {
                if (!S().presenter.Present(
                        S().real.interop, S().hdrSceneFbo, S().uiOverlayFbo,
                        S().sawTrueHdrThisFrame, S().hasUiDrawsThisFrame, cfg))
                {
                    if (curW >= 64 && curH >= 64 && S().consecutiveResizeFailures < 5)
                    {
                        if (!S().presenter.Resize(curW, curH, S().swapInterval, S().real.interop, cfg))
                            ++S().consecutiveResizeFailures;
                        else
                            S().consecutiveResizeFailures = 0;
                    }
                }
                else
                {
                    S().consecutiveResizeFailures = 0;
                }
            }
            else if (S().initFailures >= 2)
            {
                usleep(16000);
            }
        }

        // 2. Prepare virtual FBOs for the NEXT frame.
        S().sawTrueHdrThisFrame = false;
        S().uiOverlayActive = false;
        S().hasUiDrawsThisFrame = false;
        if (curW >= 64 && curH >= 64)
        {
            S().width = curW;
            S().height = curH;
            S().liveW.store(curW, std::memory_order_relaxed);
            S().liveH.store(curH, std::memory_order_relaxed);
            S().virtualFboActive = cfg.enabled && EnsureVirtualFbos(curW, curH);
        }
        if (S().real.glBindFramebuffer)
        {
            InternalGuard guard;
            if (S().logicalDrawFbo == 0)
                S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().virtualFboActive ? S().hdrSceneFbo : 0);
            if (S().logicalReadFbo == 0)
                S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, S().virtualFboActive ? S().hdrSceneFbo : 0);
        }
    }

    // ---- OpenGL hooks ----

    void glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void* pixels)
    {
        EnsureBootstrap();
        auto realFn = ResolveGlCore(S().real.glTexImage2D, "glTexImage2D");
        if (!realFn) return;
        if (S().isOpenMw && !S().inInternal && target == GL_TEXTURE_2D && level == 0 && pixels == nullptr &&
            ShouldUpgradeRgba8(static_cast<GLenum>(internalformat), width, height))
        {
            internalformat = GL_RGBA16F;
            type = GL_HALF_FLOAT;
            if (++S().upgradedCount <= 12)
                omwhdr::LogInfo("[Linux] Upgraded OpenMW FBO texture (%dx%d) RGBA8 -> RGBA16F", width, height);
        }
        realFn(target, level, internalformat, width, height, border, format, type, pixels);
    }

    void glTexStorage2D(GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glTexStorage2D) return;
        bool upgraded = false;
        if (S().isOpenMw && !S().inInternal && target == GL_TEXTURE_2D && levels == 1 &&
            ShouldUpgradeRgba8(internalformat, width, height))
        {
            internalformat = GL_RGBA16F;
            upgraded = true;
        }
        // Upstream OSG 3.6.5 can recycle an immutable TextureObject and re-call glTexStorage2D with identical storage params.
        if (S().isOpenMw && !S().inInternal && target == GL_TEXTURE_2D &&
            S().real.glGetTexParameteriv && S().real.glGetTexLevelParameteriv)
        {
            GLint immutable = 0;
            S().real.glGetTexParameteriv(target, GL_TEXTURE_IMMUTABLE_FORMAT, &immutable);
            if (immutable == GL_TRUE)
            {
                GLint immLevels = 0, curW = 0, curH = 0, curFmt = 0;
                S().real.glGetTexParameteriv(target, GL_TEXTURE_IMMUTABLE_LEVELS, &immLevels);
                S().real.glGetTexLevelParameteriv(target, 0, GL_TEXTURE_WIDTH, &curW);
                S().real.glGetTexLevelParameteriv(target, 0, GL_TEXTURE_HEIGHT, &curH);
                S().real.glGetTexLevelParameteriv(target, 0, GL_TEXTURE_INTERNAL_FORMAT, &curFmt);
                if (immLevels == levels && curW == width && curH == height &&
                    static_cast<GLenum>(curFmt) == internalformat)
                {
                    return;
                }
            }
        }
        if (upgraded && ++S().upgradedCount <= 12)
            omwhdr::LogInfo("[Linux] Upgraded OpenMW FBO storage (%dx%d) RGBA8 -> RGBA16F", width, height);
        S().real.glTexStorage2D(target, levels, internalformat, width, height);
    }

    void glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glRenderbufferStorage) return;
        if (S().isOpenMw && !S().inInternal && ShouldUpgradeRgba8(internalformat, width, height))
            internalformat = GL_RGBA16F;
        S().real.glRenderbufferStorage(target, internalformat, width, height);
    }

    void glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glRenderbufferStorageMultisample) return;
        if (S().isOpenMw && !S().inInternal && ShouldUpgradeRgba8(internalformat, width, height))
            internalformat = GL_RGBA16F;
        S().real.glRenderbufferStorageMultisample(target, samples, internalformat, width, height);
    }

    void glBindFramebuffer(GLenum target, GLuint framebuffer)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glBindFramebuffer) return;
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive)
        {
            if (framebuffer != 0 && (framebuffer == S().hdrSceneFbo || framebuffer == S().uiOverlayFbo))
                framebuffer = 0;

            if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER)
                S().logicalDrawFbo = framebuffer;
            if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER)
                S().logicalReadFbo = framebuffer;

            if (framebuffer == 0)
            {
                // Keep GL_READ_FRAMEBUFFER pointed at hdrSceneFbo (never empty uiOverlayFbo; fixes H-a).
                if (target == GL_FRAMEBUFFER)
                {
                    InternalGuard guard;
                    S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().ActiveVirtualDrawFbo());
                    S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, S().hdrSceneFbo);
                    return;
                }
                if (target == GL_READ_FRAMEBUFFER)
                    framebuffer = S().hdrSceneFbo;
                else
                    framebuffer = S().ActiveVirtualDrawFbo();
            }
        }
        S().real.glBindFramebuffer(target, framebuffer);
    }

    void glDeleteFramebuffers(GLsizei n, const GLuint* framebuffers)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glDeleteFramebuffers) return;
        bool reboundDraw = false;
        bool reboundRead = false;
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && framebuffers && n > 0)
        {
            for (GLsizei i = 0; i < n; ++i)
            {
                if (framebuffers[i] == 0) continue;
                if (framebuffers[i] == S().logicalDrawFbo) { S().logicalDrawFbo = 0; reboundDraw = true; }
                if (framebuffers[i] == S().logicalReadFbo) { S().logicalReadFbo = 0; reboundRead = true; }
            }
        }
        S().real.glDeleteFramebuffers(n, framebuffers);
        if ((reboundDraw || reboundRead) && S().real.glBindFramebuffer)
        {
            InternalGuard guard;
            if (reboundDraw)
                S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().ActiveVirtualDrawFbo());
            if (reboundRead)
                S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, S().hdrSceneFbo);
        }
    }

    void glGetIntegerv(GLenum pname, GLint* data)
    {
        EnsureBootstrap();
        auto realFn = ResolveGlCore(S().real.interop.glGetIntegerv, "glGetIntegerv");
        if (!realFn) return;
        realFn(pname, data);
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && data != nullptr)
        {
            if (pname == GL_DRAW_FRAMEBUFFER_BINDING || pname == GL_READ_FRAMEBUFFER_BINDING)
            {
                const GLuint v = static_cast<GLuint>(*data);
                if (v != 0 && (v == S().hdrSceneFbo || v == S().uiOverlayFbo))
                    *data = 0;
            }
        }
    }

    void glDrawBuffer(GLenum buf)
    {
        EnsureBootstrap();
        auto realFn = ResolveGlCore(S().real.glDrawBuffer, "glDrawBuffer");
        if (!realFn) return;
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && S().logicalDrawFbo == 0)
        {
            if (buf == GL_BACK || buf == GL_BACK_LEFT || buf == GL_FRONT_AND_BACK)
                buf = GL_COLOR_ATTACHMENT0;
        }
        realFn(buf);
    }

    void glReadBuffer(GLenum src)
    {
        EnsureBootstrap();
        auto realFn = ResolveGlCore(S().real.glReadBuffer, "glReadBuffer");
        if (!realFn) return;
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && S().logicalReadFbo == 0)
        {
            if (src == GL_BACK || src == GL_BACK_LEFT || src == GL_FRONT_AND_BACK)
                src = GL_COLOR_ATTACHMENT0;
        }
        realFn(src);
    }

    void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height, GLenum format, GLenum type, void* pixels)
    {
        EnsureBootstrap();
        auto realRead = ResolveGlCore(S().real.interop.glReadPixels, "glReadPixels");
        if (!realRead) return;

        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && S().logicalReadFbo == 0 &&
            pixels != nullptr && width > 0 && height > 0 &&
            (format == GL_RGBA || format == GL_RGB) && type == GL_UNSIGNED_BYTE &&
            S().real.interop.glGetIntegerv && S().real.interop.glPixelStorei && S().real.glBindFramebuffer)
        {
            InternalGuard guard;
            GLint packPbo = 0;
            S().real.interop.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &packPbo);
            if (packPbo == 0 && (S().sawTrueHdrThisFrame || S().hasUiDrawsThisFrame))
            {
                // Composite hdrSceneFbo (linear->sRGB if HDR) + uiOverlayFbo into caller's buffer (fixes H-a).
                GLint prevRead = 0;
                GLint packAlign = 4, packRowLen = 0, packSkipRows = 0, packSkipPix = 0, packSwap = 0;
                S().real.interop.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
                S().real.interop.glGetIntegerv(GL_PACK_ALIGNMENT, &packAlign);
                S().real.interop.glGetIntegerv(GL_PACK_ROW_LENGTH, &packRowLen);
                S().real.interop.glGetIntegerv(GL_PACK_SKIP_ROWS, &packSkipRows);
                S().real.interop.glGetIntegerv(GL_PACK_SKIP_PIXELS, &packSkipPix);
                S().real.interop.glGetIntegerv(GL_PACK_SWAP_BYTES, &packSwap);

                S().real.interop.glPixelStorei(GL_PACK_ALIGNMENT, 1);
                S().real.interop.glPixelStorei(GL_PACK_ROW_LENGTH, 0);
                S().real.interop.glPixelStorei(GL_PACK_SKIP_ROWS, 0);
                S().real.interop.glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
                S().real.interop.glPixelStorei(GL_PACK_SWAP_BYTES, 0);

                const size_t npix = static_cast<size_t>(width) * static_cast<size_t>(height);
                std::vector<float> sceneF;
                std::vector<uint8_t> sceneU8;
                std::vector<uint8_t> uiU8;

                S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, S().hdrSceneFbo);
                if (S().sawTrueHdrThisFrame)
                {
                    sceneF.resize(npix * 4);
                    realRead(x, y, width, height, GL_RGBA, GL_FLOAT, sceneF.data());
                }
                else
                {
                    sceneU8.resize(npix * 4);
                    realRead(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, sceneU8.data());
                }

                const bool blendUi = S().hasUiDrawsThisFrame && S().uiOverlayFbo != 0;
                if (blendUi)
                {
                    uiU8.resize(npix * 4);
                    S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, S().uiOverlayFbo);
                    realRead(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, uiU8.data());
                }

                S().real.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevRead));
                S().real.interop.glPixelStorei(GL_PACK_ALIGNMENT, packAlign);
                S().real.interop.glPixelStorei(GL_PACK_ROW_LENGTH, packRowLen);
                S().real.interop.glPixelStorei(GL_PACK_SKIP_ROWS, packSkipRows);
                S().real.interop.glPixelStorei(GL_PACK_SKIP_PIXELS, packSkipPix);
                S().real.interop.glPixelStorei(GL_PACK_SWAP_BYTES, packSwap);

                const int comps = (format == GL_RGBA) ? 4 : 3;
                const int rowPixels = (packRowLen > 0) ? packRowLen : width;
                const int align = std::max(1, packAlign);
                const size_t rawRowBytes = static_cast<size_t>(rowPixels) * comps;
                const size_t rowStride = ((rawRowBytes + align - 1) / align) * align;
                auto* dstBase = static_cast<uint8_t*>(pixels);

                const float invPaper = 80.0f / 203.0f;
                for (int row = 0; row < height; ++row)
                {
                    uint8_t* dstRow = dstBase + static_cast<size_t>(row + packSkipRows) * rowStride +
                                      static_cast<size_t>(packSkipPix) * comps;
                    for (int col = 0; col < width; ++col)
                    {
                        const size_t idx = (static_cast<size_t>(row) * width + col) * 4;
                        float r = 0.0f, g = 0.0f, b = 0.0f;
                        if (S().sawTrueHdrThisFrame)
                        {
                            r = std::max(0.0f, sceneF[idx + 0]) * invPaper;
                            g = std::max(0.0f, sceneF[idx + 1]) * invPaper;
                            b = std::max(0.0f, sceneF[idx + 2]) * invPaper;
                            const float peak = std::max(r, std::max(g, b));
                            constexpr float shoulder = 0.85f;
                            if (peak > shoulder)
                            {
                                const float ex = peak - shoulder;
                                const float comp = shoulder + (1.0f - shoulder) * (ex / (ex + (1.0f - shoulder)));
                                const float sc = comp / peak;
                                r *= sc; g *= sc; b *= sc;
                            }
                        }
                        else
                        {
                            r = SrgbToLin(sceneU8[idx + 0] / 255.0f);
                            g = SrgbToLin(sceneU8[idx + 1] / 255.0f);
                            b = SrgbToLin(sceneU8[idx + 2] / 255.0f);
                        }

                        if (blendUi)
                        {
                            const float a = uiU8[idx + 3] / 255.0f;
                            if (a > 0.001f)
                            {
                                const float ur = SrgbToLin(std::clamp((uiU8[idx + 0] / 255.0f) / a, 0.0f, 1.0f));
                                const float ug = SrgbToLin(std::clamp((uiU8[idx + 1] / 255.0f) / a, 0.0f, 1.0f));
                                const float ub = SrgbToLin(std::clamp((uiU8[idx + 2] / 255.0f) / a, 0.0f, 1.0f));
                                r = r * (1.0f - a) + ur * a;
                                g = g * (1.0f - a) + ug * a;
                                b = b * (1.0f - a) + ub * a;
                            }
                            else if (uiU8[idx + 0] || uiU8[idx + 1] || uiU8[idx + 2])
                            {
                                r += SrgbToLin(uiU8[idx + 0] / 255.0f);
                                g += SrgbToLin(uiU8[idx + 1] / 255.0f);
                                b += SrgbToLin(uiU8[idx + 2] / 255.0f);
                            }
                        }

                        uint8_t* dst = dstRow + static_cast<size_t>(col) * comps;
                        dst[0] = FloatToU8(LinToSrgb(r));
                        dst[1] = FloatToU8(LinToSrgb(g));
                        dst[2] = FloatToU8(LinToSrgb(b));
                        if (comps == 4)
                            dst[3] = 255;
                    }
                }
                return;
            }
        }
        realRead(x, y, width, height, format, type, pixels);
    }

    void glShaderSource(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glShaderSource) return;
        const auto cfg = omwhdr::GetConfig();
        if (S().isOpenMw && cfg.enabled && !S().vulkanDisabled && string && count > 0)
        {
            std::string combined;
            for (GLsizei i = 0; i < count; ++i)
            {
                if (!string[i]) continue;
                if (length && length[i] >= 0) combined.append(string[i], static_cast<size_t>(length[i]));
                else combined.append(string[i]);
            }

            if (combined.find(kTrueHdrMarker) != std::string::npos)
            {
                S().trueHdrShaders.insert(shader);
                bool staticBoost = false;
                if (ParseStaticTrueHdrEmissiveBoost(combined, staticBoost))
                    S().trueHdrShaderStaticEmissive[shader] = staticBoost;
                else
                    S().trueHdrShaderStaticEmissive.erase(shader);
            }

            const float boost = cfg.emissiveHdrBoost;
            if (boost > 1.001f)
            {
                std::string patched;
                if (PatchEmissiveShaderSource(combined, patched))
                {
                    if (++S().patchedEmissiveCount <= 6)
                        omwhdr::LogInfo("[Linux] Patched OpenMW emissive shader (live F2 toggle, boost=%.2fx)", boost);
                    const GLchar* ptr = patched.c_str();
                    const GLint len = static_cast<GLint>(patched.size());
                    S().real.glShaderSource(shader, 1, &ptr, &len);
                    return;
                }
            }
        }
        S().real.glShaderSource(shader, count, string, length);
    }

    void glAttachShader(GLuint program, GLuint shader)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glAttachShader) return;
        if (S().isOpenMw && S().trueHdrShaders.count(shader) > 0)
        {
            S().trueHdrPrograms.insert(program);
            auto stIt = S().trueHdrShaderStaticEmissive.find(shader);
            if (stIt != S().trueHdrShaderStaticEmissive.end())
                S().trueHdrProgramStaticEmissive[program] = stIt->second;
            else
                S().trueHdrProgramStaticEmissive.erase(program);
        }
        S().real.glAttachShader(program, shader);
    }

    void glLinkProgram(GLuint program)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glLinkProgram) return;
        S().real.glLinkProgram(program);
        if (S().isOpenMw && S().real.glGetUniformLocation && program != 0)
        {
            const GLint eLoc = S().real.glGetUniformLocation(program, "omwHdrEmissiveBoost");
            if (eLoc >= 0)
                S().emissiveBoostUniformLoc[program] = eLoc;
            else
                S().emissiveBoostUniformLoc.erase(program);

            if (S().trueHdrPrograms.count(program) > 0)
            {
                const GLint tLoc = S().real.glGetUniformLocation(program, "uHdrEmissiveBoost");
                if (tLoc >= 0)
                    S().trueHdrEmissiveToggleLoc[program] = tLoc;
                else
                    S().trueHdrEmissiveToggleLoc.erase(program);

                auto stIt = S().trueHdrProgramStaticEmissive.find(program);
                if (stIt != S().trueHdrProgramStaticEmissive.end())
                    S().emissiveBoostEnabled = stIt->second;
            }
        }
    }

    void glUseProgram(GLuint program)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glUseProgram) return;
        S().real.glUseProgram(program);
        if (S().isOpenMw && !S().inInternal)
        {
            S().currentProgram = program;
            auto it = S().emissiveBoostUniformLoc.find(program);
            if (it != S().emissiveBoostUniformLoc.end() && S().real.glUniform1f)
            {
                const float val = S().emissiveBoostEnabled ? omwhdr::GetConfig().emissiveHdrBoost : 1.0f;
                S().real.glUniform1f(it->second, val);
            }
        }
    }

    void glDeleteProgram(GLuint program)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glDeleteProgram) return;
        if (S().isOpenMw)
        {
            S().trueHdrPrograms.erase(program);
            S().trueHdrProgramStaticEmissive.erase(program);
            S().trueHdrEmissiveToggleLoc.erase(program);
            S().emissiveBoostUniformLoc.erase(program);
            if (S().currentProgram == program) S().currentProgram = 0;
        }
        S().real.glDeleteProgram(program);
    }

    void glDeleteShader(GLuint shader)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (!S().real.glDeleteShader) return;
        if (S().isOpenMw)
        {
            S().trueHdrShaders.erase(shader);
            S().trueHdrShaderStaticEmissive.erase(shader);
        }
        S().real.glDeleteShader(shader);
    }

    void glDrawArrays(GLenum mode, GLint first, GLsizei count)
    {
        EnsureBootstrap();
        auto realFn = ResolveGlCore(S().real.glDrawArrays, "glDrawArrays");
        if (!realFn) return;
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive)
        {
            if (!S().uiOverlayActive && S().currentProgram != 0 && S().trueHdrPrograms.count(S().currentProgram) > 0)
            {
                auto it = S().trueHdrEmissiveToggleLoc.find(S().currentProgram);
                if (it != S().trueHdrEmissiveToggleLoc.end() && S().real.glGetUniformiv)
                {
                    GLint tv = 0;
                    S().real.glGetUniformiv(S().currentProgram, it->second, &tv);
                    S().emissiveBoostEnabled = (tv != 0);
                }
                else
                {
                    auto stIt = S().trueHdrProgramStaticEmissive.find(S().currentProgram);
                    if (stIt != S().trueHdrProgramStaticEmissive.end())
                        S().emissiveBoostEnabled = stIt->second;
                }
                S().sawTrueHdrThisFrame = true;
                if (S().logicalDrawFbo == 0)
                {
                    InternalGuard guard;
                    S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().hdrSceneFbo);
                    realFn(mode, first, count);
                    SwitchToUiOverlayFbo();
                    return;
                }
            }
            else if (S().uiOverlayActive && S().logicalDrawFbo == 0)
            {
                InternalGuard guard;
                S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().uiOverlayFbo);
                UiBlendGuard blendGuard;
                S().hasUiDrawsThisFrame = true;
                realFn(mode, first, count);
                return;
            }
        }
        realFn(mode, first, count);
    }

    void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices)
    {
        EnsureBootstrap();
        auto realFn = ResolveGlCore(S().real.glDrawElements, "glDrawElements");
        if (!realFn) return;
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && S().uiOverlayActive && S().logicalDrawFbo == 0)
        {
            InternalGuard guard;
            S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().uiOverlayFbo);
            UiBlendGuard blendGuard;
            S().hasUiDrawsThisFrame = true;
            realFn(mode, count, type, indices);
            return;
        }
        realFn(mode, count, type, indices);
    }

    static void* LookupHookedProc(const char* name)
    {
        if (!name || !S().isOpenMw) return nullptr;
        if (std::strcmp(name, "glTexImage2D") == 0) return reinterpret_cast<void*>(&glTexImage2D);
        if (std::strcmp(name, "glTexStorage2D") == 0) return reinterpret_cast<void*>(&glTexStorage2D);
        if (std::strcmp(name, "glRenderbufferStorage") == 0 || std::strcmp(name, "glRenderbufferStorageEXT") == 0) return reinterpret_cast<void*>(&glRenderbufferStorage);
        if (std::strcmp(name, "glRenderbufferStorageMultisample") == 0 || std::strcmp(name, "glRenderbufferStorageMultisampleEXT") == 0) return reinterpret_cast<void*>(&glRenderbufferStorageMultisample);
        if (std::strcmp(name, "glBindFramebuffer") == 0 || std::strcmp(name, "glBindFramebufferEXT") == 0) return reinterpret_cast<void*>(&glBindFramebuffer);
        if (std::strcmp(name, "glDeleteFramebuffers") == 0 || std::strcmp(name, "glDeleteFramebuffersEXT") == 0) return reinterpret_cast<void*>(&glDeleteFramebuffers);
        if (std::strcmp(name, "glGetIntegerv") == 0) return reinterpret_cast<void*>(&glGetIntegerv);
        if (std::strcmp(name, "glDrawBuffer") == 0) return reinterpret_cast<void*>(&glDrawBuffer);
        if (std::strcmp(name, "glReadBuffer") == 0) return reinterpret_cast<void*>(&glReadBuffer);
        if (std::strcmp(name, "glReadPixels") == 0) return reinterpret_cast<void*>(&glReadPixels);
        if (std::strcmp(name, "glShaderSource") == 0) return reinterpret_cast<void*>(&glShaderSource);
        if (std::strcmp(name, "glAttachShader") == 0) return reinterpret_cast<void*>(&glAttachShader);
        if (std::strcmp(name, "glLinkProgram") == 0) return reinterpret_cast<void*>(&glLinkProgram);
        if (std::strcmp(name, "glUseProgram") == 0) return reinterpret_cast<void*>(&glUseProgram);
        if (std::strcmp(name, "glDeleteProgram") == 0) return reinterpret_cast<void*>(&glDeleteProgram);
        if (std::strcmp(name, "glDeleteShader") == 0) return reinterpret_cast<void*>(&glDeleteShader);
        if (std::strcmp(name, "glDrawArrays") == 0) return reinterpret_cast<void*>(&glDrawArrays);
        if (std::strcmp(name, "glDrawElements") == 0) return reinterpret_cast<void*>(&glDrawElements);
        return nullptr;
    }

    void* SDL_GL_GetProcAddress(const char* proc)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(proc))
            return hooked;
        if (auto realGet = ResolveSdl(S().real.SDL_GL_GetProcAddress, "SDL_GL_GetProcAddress"))
            return realGet(proc);
        return nullptr;
    }

    void* glXGetProcAddress(const GLubyte* procName)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(reinterpret_cast<const char*>(procName)))
            return hooked;
        if (auto realFn = ResolveNextOrLib(S().real.glXGetProcAddress, "glXGetProcAddress", "libGLX.so.0", "libGL.so.1"))
            return realFn(procName);
        return nullptr;
    }

    void* glXGetProcAddressARB(const GLubyte* procName)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(reinterpret_cast<const char*>(procName)))
            return hooked;
        if (auto realFn = ResolveNextOrLib(S().real.glXGetProcAddressARB, "glXGetProcAddressARB", "libGLX.so.0", "libGL.so.1"))
            return realFn(procName);
        return nullptr;
    }

    void* eglGetProcAddress(const char* procname)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(procname))
            return hooked;
        if (auto realFn = ResolveNextOrLib(S().real.eglGetProcAddress, "eglGetProcAddress", "libEGL.so.1", nullptr))
            return realFn(procname);
        return nullptr;
    }
}
#pragma GCC visibility pop
