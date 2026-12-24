#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "linux_config.hpp"
#include "vk_presenter.hpp"

#include <EGL/egl.h>
#include <GL/gl.h>
#include <GL/glx.h>
#include <X11/Xlib.h>
#include <wayland-client.h>

#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER                     0x8D40
#define GL_READ_FRAMEBUFFER                0x8CA8
#define GL_DRAW_FRAMEBUFFER                0x8CA9
#define GL_DRAW_FRAMEBUFFER_BINDING        0x8CA6
#define GL_READ_FRAMEBUFFER_BINDING        0x8CAA
#define GL_RENDERBUFFER                    0x8D41
#define GL_COLOR_ATTACHMENT0               0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT        0x821A
#define GL_DEPTH24_STENCIL8                0x88F0
#define GL_FRAMEBUFFER_COMPLETE            0x8CD5
#define GL_RGBA16F                         0x881A
#define GL_RGBA8                           0x8058
#define GL_HALF_FLOAT                      0x140B
#define GL_CLAMP_TO_EDGE                   0x812F
#define GL_BLEND_SRC_RGB                   0x80C9
#define GL_BLEND_DST_RGB                   0x80C8
#endif

extern "C" {
    struct wl_egl_window;
    wl_egl_window* wl_egl_window_create(struct wl_surface* surface, int width, int height);
    void wl_egl_window_destroy(wl_egl_window* egl_window);
    void wl_egl_window_resize(wl_egl_window* egl_window, int width, int height, int dx, int dy);
}

namespace
{
    constexpr std::string_view kTrueHdrMarker = "OPENMW_TRUE_HDR_OUTPUT_PASS";
    constexpr std::string_view kEmissiveDecl = "uniform float emissiveMult;";
    constexpr std::string_view kEmissiveTarget = "getEmissionColor().xyz * emissiveMult";

    struct RealFuncs
    {
        // GLX
        Bool (*glXMakeCurrent)(Display*, GLXDrawable, GLXContext) = nullptr;
        Bool (*glXMakeContextCurrent)(Display*, GLXDrawable, GLXDrawable, GLXContext) = nullptr;
        void (*glXDestroyContext)(Display*, GLXContext) = nullptr;
        void (*glXSwapBuffers)(Display*, GLXDrawable) = nullptr;
        __GLXextFuncPtr (*glXGetProcAddress)(const GLubyte*) = nullptr;
        __GLXextFuncPtr (*glXGetProcAddressARB)(const GLubyte*) = nullptr;

        // EGL / Wayland
        EGLDisplay (*eglGetDisplay)(EGLNativeDisplayType) = nullptr;
        EGLDisplay (*eglGetPlatformDisplay)(EGLenum, void*, const EGLAttrib*) = nullptr;
        EGLDisplay (*eglGetPlatformDisplayEXT)(EGLenum, void*, const EGLint*) = nullptr;
        EGLSurface (*eglCreateWindowSurface)(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint*) = nullptr;
        EGLSurface (*eglCreatePbufferSurface)(EGLDisplay, EGLConfig, const EGLint*) = nullptr;
        EGLBoolean (*eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext) = nullptr;
        EGLBoolean (*eglDestroyContext)(EGLDisplay, EGLContext) = nullptr;
        EGLBoolean (*eglSwapBuffers)(EGLDisplay, EGLSurface) = nullptr;
        __eglMustCastToProperFunctionPointerType (*eglGetProcAddress)(const char*) = nullptr;
        wl_egl_window* (*wl_egl_window_create)(wl_surface*, int, int) = nullptr;
        void (*wl_egl_window_destroy)(wl_egl_window*) = nullptr;
        void (*wl_egl_window_resize)(wl_egl_window*, int, int, int, int) = nullptr;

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
        void (*glEnable)(GLenum) = nullptr;
        void (*glDisable)(GLenum) = nullptr;
        GLboolean (*glIsEnabled)(GLenum) = nullptr;
        void (*glGetBooleanv)(GLenum, GLboolean*) = nullptr;
        void (*glGetFloatv)(GLenum, GLfloat*) = nullptr;

        omwhdr::GlInteropProcs interop{};
    };

    struct WlWinInfo
    {
        wl_surface* surface = nullptr;
        int w = 0;
        int h = 0;
    };

    struct State
    {
        std::mutex mutex;
        bool initialized = false;
        bool isOpenMw = false;
        bool glLoaded = false;
        bool inInternal = false;

        RealFuncs real{};
        omwhdr::VkHdrPresenter presenter;
        omwhdr::LinuxWindowTarget winTarget{};

        // X11 dummy unmapped 1x1 window so GLX never owns the visible X11 Window
        Display* xDummyDpy = nullptr;
        Window xDummyWin = 0;
        Window xRealWin = 0;

        // Wayland / EGL tracking
        std::unordered_map<EGLDisplay, wl_display*> eglToWlDisplay;
        std::unordered_map<wl_egl_window*, WlWinInfo> wlWinMap;
        std::unordered_map<EGLSurface, wl_egl_window*> eglSurfToWlWin;
        std::unordered_map<EGLSurface, EGLSurface> eglRealToDummy;

        int width = 0;
        int height = 0;
        GLuint hdrSceneFbo = 0;
        GLuint hdrSceneTex = 0;
        GLuint uiOverlayFbo = 0;
        GLuint uiOverlayTex = 0;
        GLuint depthRbo = 0;
        int fboW = 0;
        int fboH = 0;

        GLuint logicalDrawFbo = 0;
        GLuint currentProgram = 0;
        bool virtualFboActive = false;
        bool sawTrueHdrThisFrame = false;
        bool uiOverlayActive = false;
        bool hasUiDrawsThisFrame = false;
        bool emissiveBoostEnabled = false;
        uint64_t upgradedCount = 0;
        uint64_t patchedEmissiveCount = 0;

        std::unordered_set<GLuint> trueHdrShaders;
        std::unordered_set<GLuint> trueHdrPrograms;
        std::unordered_map<GLuint, GLint> trueHdrEmissiveToggleLoc;
        std::unordered_map<GLuint, GLint> emissiveBoostUniformLoc;

        GLuint ActiveVirtualFbo() const
        {
            if (!virtualFboActive || hdrSceneFbo == 0)
                return 0;
            return (uiOverlayActive && uiOverlayFbo != 0) ? uiOverlayFbo : hdrSceneFbo;
        }
    };

    State& S()
    {
        // Intentionally leaked on exit so teardown never touches already-closed X11/Wayland displays.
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
        char buf[4096]{};
        ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
        if (n <= 0)
            return false;
        buf[n] = '\0';
        std::string name = std::filesystem::path(buf).filename().string();
        return name == "openmw" || name == "test_linux_hdr";
    }

    template <typename T>
    void LoadNext(T& dst, const char* name)
    {
        if (!dst)
            dst = reinterpret_cast<T>(dlsym(RTLD_NEXT, name));
    }

    void EnsureBootstrap()
    {
        if (S().initialized)
            return;
        S().initialized = true;
        S().isOpenMw = CheckIsOpenMwProcess();

        LoadNext(S().real.glXMakeCurrent, "glXMakeCurrent");
        LoadNext(S().real.glXMakeContextCurrent, "glXMakeContextCurrent");
        LoadNext(S().real.glXDestroyContext, "glXDestroyContext");
        LoadNext(S().real.glXSwapBuffers, "glXSwapBuffers");
        LoadNext(S().real.glXGetProcAddress, "glXGetProcAddress");
        LoadNext(S().real.glXGetProcAddressARB, "glXGetProcAddressARB");
        LoadNext(S().real.eglGetDisplay, "eglGetDisplay");
        LoadNext(S().real.eglGetPlatformDisplay, "eglGetPlatformDisplay");
        LoadNext(S().real.eglGetPlatformDisplayEXT, "eglGetPlatformDisplayEXT");
        LoadNext(S().real.eglCreateWindowSurface, "eglCreateWindowSurface");
        LoadNext(S().real.eglCreatePbufferSurface, "eglCreatePbufferSurface");
        LoadNext(S().real.eglMakeCurrent, "eglMakeCurrent");
        LoadNext(S().real.eglDestroyContext, "eglDestroyContext");
        LoadNext(S().real.eglSwapBuffers, "eglSwapBuffers");
        LoadNext(S().real.eglGetProcAddress, "eglGetProcAddress");
        LoadNext(S().real.wl_egl_window_create, "wl_egl_window_create");
        LoadNext(S().real.wl_egl_window_destroy, "wl_egl_window_destroy");
        LoadNext(S().real.wl_egl_window_resize, "wl_egl_window_resize");

        LoadNext(S().real.glTexImage2D, "glTexImage2D");
        LoadNext(S().real.glDrawArrays, "glDrawArrays");
        LoadNext(S().real.glDrawElements, "glDrawElements");
        LoadNext(S().real.glClear, "glClear");
        LoadNext(S().real.glClearColor, "glClearColor");
        LoadNext(S().real.glColorMask, "glColorMask");
        LoadNext(S().real.glEnable, "glEnable");
        LoadNext(S().real.glDisable, "glDisable");
        LoadNext(S().real.glIsEnabled, "glIsEnabled");
        LoadNext(S().real.glGetBooleanv, "glGetBooleanv");
        LoadNext(S().real.glGetFloatv, "glGetFloatv");

        LoadNext(S().real.interop.glGenTextures, "glGenTextures");
        LoadNext(S().real.interop.glDeleteTextures, "glDeleteTextures");
        LoadNext(S().real.interop.glBindTexture, "glBindTexture");
        LoadNext(S().real.interop.glTexParameteri, "glTexParameteri");
        LoadNext(S().real.interop.glGetIntegerv, "glGetIntegerv");
        LoadNext(S().real.interop.glGetString, "glGetString");
        LoadNext(S().real.interop.glGetError, "glGetError");
        LoadNext(S().real.interop.glFlush, "glFlush");
        LoadNext(S().real.interop.glFinish, "glFinish");
        LoadNext(S().real.interop.glReadPixels, "glReadPixels");

        if (S().isOpenMw)
        {
            auto cfg = omwhdr::LoadOrCreateConfig();
            omwhdr::LogInfo("OpenMW True HDR Linux LD_PRELOAD loaded (v1.4.0-exp, Enabled=%d, EmissiveBoost=%.2fx)",
                cfg.enabled ? 1 : 0, cfg.emissiveHdrBoost);
        }
    }

    void* ResolveGlProc(const char* name)
    {
        if (S().real.glXGetProcAddress)
            if (void* p = reinterpret_cast<void*>(S().real.glXGetProcAddress(reinterpret_cast<const GLubyte*>(name))))
                return p;
        if (S().real.eglGetProcAddress)
            if (void* p = reinterpret_cast<void*>(S().real.eglGetProcAddress(name)))
                return p;
        return dlsym(RTLD_NEXT, name);
    }

    void EnsureGlExtensions()
    {
        if (S().glLoaded)
            return;
        auto load = [&](auto& dst, const char* primary, const char* fallback = nullptr) {
            void* p = ResolveGlProc(primary);
            if (!p && fallback) p = ResolveGlProc(fallback);
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(p);
        };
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

        GLint prevDraw = 0, prevTex = 0, prevRbo = 0;
        S().real.interop.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
        S().real.interop.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        S().real.interop.glGetIntegerv(0x8CA7 /*GL_RENDERBUFFER_BINDING*/, &prevRbo);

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
        S().real.glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevDraw));

        if (!ok)
        {
            DestroyVirtualFbos();
            return false;
        }
        S().fboW = w;
        S().fboH = h;
        return true;
    }

    void SwitchToUiOverlayFbo()
    {
        if (S().uiOverlayActive || !S().uiOverlayFbo)
            return;
        InternalGuard guard;
        const GLboolean scissor = S().real.glIsEnabled(GL_SCISSOR_TEST);
        GLboolean mask[4]{ GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
        GLfloat prevClear[4]{};
        S().real.glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        S().real.glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
        if (scissor) S().real.glDisable(GL_SCISSOR_TEST);
        S().real.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().uiOverlayFbo);
        S().real.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        S().real.glClear(GL_COLOR_BUFFER_BIT);
        S().real.glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
        S().real.glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (scissor) S().real.glEnable(GL_SCISSOR_TEST);
        S().uiOverlayActive = true;
    }

    void FixUiAlphaBlend()
    {
        if (!S().real.glBlendFuncSeparate)
            return;
        GLint sRgb = 0, dRgb = 0;
        S().real.interop.glGetIntegerv(GL_BLEND_SRC_RGB, &sRgb);
        S().real.interop.glGetIntegerv(GL_BLEND_DST_RGB, &dRgb);
        if (sRgb == GL_SRC_ALPHA && dRgb == GL_ONE_MINUS_SRC_ALPHA)
            S().real.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        else if (dRgb == GL_ONE)
            S().real.glBlendFuncSeparate(static_cast<GLenum>(sRgb), GL_ONE, GL_ZERO, GL_ONE);
    }

    bool ShouldUpgradeRgba8(GLenum fmt, GLsizei w, GLsizei h)
    {
        if (!omwhdr::GetConfig().upgradeSceneFbos)
            return false;
        if (fmt != GL_RGBA && fmt != GL_RGBA8)
            return false;
        if (w < 320 || h < 200)
            return false;
        if (S().width > 0 && S().height > 0 && !(w == S().width && h == S().height))
            return false;
        return true;
    }

    void PresentFrame(const omwhdr::LinuxWindowTarget& target, int w, int h)
    {
        EnsureGlExtensions();
        if (w < 64 || h < 64)
            return;

        S().width = w;
        S().height = h;
        const auto cfg = omwhdr::GetConfig();

        if (cfg.enabled && S().virtualFboActive && EnsureVirtualFbos(w, h))
        {
            InternalGuard guard;
            if (!S().presenter.IsInitialized())
                S().presenter.Initialize(target, w, h, S().real.interop, cfg);
            else if (S().presenter.Width() != w || S().presenter.Height() != h)
                S().presenter.Resize(w, h, S().real.interop, cfg);

            if (S().presenter.IsInitialized())
            {
                if (!S().presenter.Present(S().real.interop, S().hdrSceneFbo, S().uiOverlayFbo,
                        S().sawTrueHdrThisFrame, S().hasUiDrawsThisFrame, cfg))
                {
                    S().presenter.Resize(w, h, S().real.interop, cfg);
                }
            }
        }

        S().sawTrueHdrThisFrame = false;
        S().uiOverlayActive = false;
        S().hasUiDrawsThisFrame = false;
        S().virtualFboActive = cfg.enabled && EnsureVirtualFbos(w, h);
        if (S().real.glBindFramebuffer)
        {
            InternalGuard guard;
            S().real.glBindFramebuffer(GL_FRAMEBUFFER, S().virtualFboActive ? S().hdrSceneFbo : 0);
        }
    }

    Window EnsureDummyX11Window(Display* dpy, Window realWin)
    {
        if (S().xDummyWin && S().xDummyDpy == dpy)
            return S().xDummyWin;
        XWindowAttributes attrs{};
        if (!XGetWindowAttributes(dpy, realWin, &attrs) || !attrs.visual)
            return realWin;
        XSetWindowAttributes swa{};
        swa.colormap = attrs.colormap;
        swa.border_pixel = 0;
        swa.background_pixel = 0;
        Window root = RootWindowOfScreen(attrs.screen);
        S().xDummyWin = XCreateWindow(
            dpy, root, 0, 0, 1, 1, 0, attrs.depth, InputOutput, attrs.visual,
            CWColormap | CWBorderPixel | CWBackPixel, &swa);
        S().xDummyDpy = dpy;
        return S().xDummyWin ? S().xDummyWin : realWin;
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
    Bool glXMakeCurrent(Display* dpy, GLXDrawable drawable, GLXContext ctx)
    {
        EnsureBootstrap();
        if (!S().isOpenMw || !omwhdr::GetConfig().enabled || drawable == None || ctx == nullptr)
            return S().real.glXMakeCurrent(dpy, drawable, ctx);

        S().xRealWin = static_cast<Window>(drawable);
        S().winTarget = { omwhdr::LinuxWindowType::Xlib, dpy, S().xRealWin, nullptr, nullptr };
        Window dummy = EnsureDummyX11Window(dpy, S().xRealWin);
        Bool ok = S().real.glXMakeCurrent(dpy, dummy, ctx);
        if (ok)
        {
            EnsureGlExtensions();
            Window root{}; int x = 0, y = 0; unsigned int w = 0, h = 0, bw = 0, depth = 0;
            if (XGetGeometry(dpy, S().xRealWin, &root, &x, &y, &w, &h, &bw, &depth) && w >= 64 && h >= 64)
            {
                S().width = static_cast<int>(w);
                S().height = static_cast<int>(h);
                S().virtualFboActive = EnsureVirtualFbos(S().width, S().height);
                if (S().virtualFboActive && S().real.glBindFramebuffer)
                {
                    InternalGuard guard;
                    S().real.glBindFramebuffer(GL_FRAMEBUFFER, S().hdrSceneFbo);
                }
            }
        }
        return ok;
    }

    Bool glXMakeContextCurrent(Display* dpy, GLXDrawable draw, GLXDrawable read, GLXContext ctx)
    {
        EnsureBootstrap();
        if (!S().isOpenMw || !omwhdr::GetConfig().enabled || draw == None || ctx == nullptr)
            return S().real.glXMakeContextCurrent(dpy, draw, read, ctx);

        S().xRealWin = static_cast<Window>(draw);
        S().winTarget = { omwhdr::LinuxWindowType::Xlib, dpy, S().xRealWin, nullptr, nullptr };
        Window dummy = EnsureDummyX11Window(dpy, S().xRealWin);
        Bool ok = S().real.glXMakeContextCurrent(dpy, dummy, dummy, ctx);
        if (ok)
        {
            EnsureGlExtensions();
            Window root{}; int x = 0, y = 0; unsigned int w = 0, h = 0, bw = 0, depth = 0;
            if (XGetGeometry(dpy, S().xRealWin, &root, &x, &y, &w, &h, &bw, &depth) && w >= 64 && h >= 64)
            {
                S().width = static_cast<int>(w);
                S().height = static_cast<int>(h);
                S().virtualFboActive = EnsureVirtualFbos(S().width, S().height);
                if (S().virtualFboActive && S().real.glBindFramebuffer)
                {
                    InternalGuard guard;
                    S().real.glBindFramebuffer(GL_FRAMEBUFFER, S().hdrSceneFbo);
                }
            }
        }
        return ok;
    }

    void glXDestroyContext(Display* dpy, GLXContext ctx)
    {
        EnsureBootstrap();
        if (S().isOpenMw && S().presenter.IsInitialized())
        {
            S().presenter.Shutdown(S().glLoaded ? &S().real.interop : nullptr);
            DestroyVirtualFbos();
        }
        if (S().xDummyWin && S().xDummyDpy == dpy)
        {
            XDestroyWindow(dpy, S().xDummyWin);
            S().xDummyWin = 0;
            S().xDummyDpy = nullptr;
        }
        S().real.glXDestroyContext(dpy, ctx);
    }

    void glXSwapBuffers(Display* dpy, GLXDrawable drawable)
    {
        EnsureBootstrap();
        if (!S().isOpenMw || !omwhdr::GetConfig().enabled)
        {
            S().real.glXSwapBuffers(dpy, drawable);
            return;
        }
        Window targetWin = (drawable != None) ? static_cast<Window>(drawable) : S().xRealWin;
        Window root{}; int x = 0, y = 0; unsigned int w = 0, h = 0, bw = 0, depth = 0;
        if (targetWin && XGetGeometry(dpy, targetWin, &root, &x, &y, &w, &h, &bw, &depth))
        {
            omwhdr::LinuxWindowTarget t{ omwhdr::LinuxWindowType::Xlib, dpy, targetWin, nullptr, nullptr };
            PresentFrame(t, static_cast<int>(w), static_cast<int>(h));
            return;
        }
        S().real.glXSwapBuffers(dpy, drawable);
    }

    // Wayland / EGL hooks
    wl_egl_window* wl_egl_window_create(wl_surface* surface, int width, int height)
    {
        EnsureBootstrap();
        wl_egl_window* win = S().real.wl_egl_window_create(surface, width, height);
        if (S().isOpenMw && win)
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            S().wlWinMap[win] = { surface, width, height };
        }
        return win;
    }

    void wl_egl_window_resize(wl_egl_window* win, int width, int height, int dx, int dy)
    {
        EnsureBootstrap();
        if (S().isOpenMw && win)
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            auto it = S().wlWinMap.find(win);
            if (it != S().wlWinMap.end()) { it->second.w = width; it->second.h = height; }
        }
        S().real.wl_egl_window_resize(win, width, height, dx, dy);
    }

    void wl_egl_window_destroy(wl_egl_window* win)
    {
        EnsureBootstrap();
        if (S().isOpenMw && win)
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            S().wlWinMap.erase(win);
        }
        S().real.wl_egl_window_destroy(win);
    }

    EGLDisplay eglGetDisplay(EGLNativeDisplayType display_id)
    {
        EnsureBootstrap();
        EGLDisplay d = S().real.eglGetDisplay(display_id);
        if (S().isOpenMw && d != EGL_NO_DISPLAY && display_id != EGL_DEFAULT_DISPLAY)
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            S().eglToWlDisplay[d] = reinterpret_cast<wl_display*>(display_id);
        }
        return d;
    }

    EGLDisplay eglGetPlatformDisplay(EGLenum platform, void* native_display, const EGLAttrib* attrib_list)
    {
        EnsureBootstrap();
        EGLDisplay d = S().real.eglGetPlatformDisplay(platform, native_display, attrib_list);
        if (S().isOpenMw && d != EGL_NO_DISPLAY && platform == 0x31D8 /*EGL_PLATFORM_WAYLAND_KHR*/ && native_display)
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            S().eglToWlDisplay[d] = static_cast<wl_display*>(native_display);
        }
        return d;
    }

    EGLSurface eglCreateWindowSurface(EGLDisplay dpy, EGLConfig config, EGLNativeWindowType win, const EGLint* attrib_list)
    {
        EnsureBootstrap();
        EGLSurface surf = S().real.eglCreateWindowSurface(dpy, config, win, attrib_list);
        if (S().isOpenMw && surf != EGL_NO_SURFACE && omwhdr::GetConfig().enabled)
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            auto* wlWin = reinterpret_cast<wl_egl_window*>(win);
            if (S().wlWinMap.count(wlWin) > 0)
            {
                S().eglSurfToWlWin[surf] = wlWin;
                const EGLint pbAttrs[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
                EGLSurface pb = S().real.eglCreatePbufferSurface ? S().real.eglCreatePbufferSurface(dpy, config, pbAttrs) : EGL_NO_SURFACE;
                if (pb != EGL_NO_SURFACE)
                    S().eglRealToDummy[surf] = pb;
            }
        }
        return surf;
    }

    EGLBoolean eglMakeCurrent(EGLDisplay dpy, EGLSurface draw, EGLSurface read, EGLContext ctx)
    {
        EnsureBootstrap();
        if (!S().isOpenMw || !omwhdr::GetConfig().enabled || ctx == EGL_NO_CONTEXT || draw == EGL_NO_SURFACE)
            return S().real.eglMakeCurrent(dpy, draw, read, ctx);

        EGLSurface useSurf = draw;
        int w = 0, h = 0;
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            auto it = S().eglRealToDummy.find(draw);
            if (it != S().eglRealToDummy.end())
                useSurf = it->second;
            auto wit = S().eglSurfToWlWin.find(draw);
            if (wit != S().eglSurfToWlWin.end())
            {
                auto infoIt = S().wlWinMap.find(wit->second);
                if (infoIt != S().wlWinMap.end()) { w = infoIt->second.w; h = infoIt->second.h; }
            }
        }
        EGLBoolean ok = S().real.eglMakeCurrent(dpy, useSurf, useSurf, ctx);
        if (ok && w >= 64 && h >= 64)
        {
            EnsureGlExtensions();
            S().width = w;
            S().height = h;
            S().virtualFboActive = EnsureVirtualFbos(w, h);
            if (S().virtualFboActive && S().real.glBindFramebuffer)
            {
                InternalGuard guard;
                S().real.glBindFramebuffer(GL_FRAMEBUFFER, S().hdrSceneFbo);
            }
        }
        return ok;
    }

    EGLBoolean eglDestroyContext(EGLDisplay dpy, EGLContext ctx)
    {
        EnsureBootstrap();
        if (S().isOpenMw && S().presenter.IsInitialized())
        {
            S().presenter.Shutdown(S().glLoaded ? &S().real.interop : nullptr);
            DestroyVirtualFbos();
        }
        return S().real.eglDestroyContext(dpy, ctx);
    }

    EGLBoolean eglSwapBuffers(EGLDisplay dpy, EGLSurface surface)
    {
        EnsureBootstrap();
        if (!S().isOpenMw || !omwhdr::GetConfig().enabled)
            return S().real.eglSwapBuffers(dpy, surface);

        wl_display* wlDpy = nullptr;
        WlWinInfo info{};
        {
            std::lock_guard<std::mutex> lock(S().mutex);
            auto dit = S().eglToWlDisplay.find(dpy);
            if (dit != S().eglToWlDisplay.end()) wlDpy = dit->second;
            auto sit = S().eglSurfToWlWin.find(surface);
            if (sit != S().eglSurfToWlWin.end())
            {
                auto iit = S().wlWinMap.find(sit->second);
                if (iit != S().wlWinMap.end()) info = iit->second;
            }
        }
        if (wlDpy && info.surface && info.w >= 64 && info.h >= 64)
        {
            omwhdr::LinuxWindowTarget t{ omwhdr::LinuxWindowType::Wayland, nullptr, 0, wlDpy, info.surface };
            PresentFrame(t, info.w, info.h);
            return EGL_TRUE;
        }
        return S().real.eglSwapBuffers(dpy, surface);
    }

    // OpenGL hooks
    void glTexImage2D(GLenum target, GLint level, GLint internalformat, GLsizei width, GLsizei height, GLint border, GLenum format, GLenum type, const void* pixels)
    {
        EnsureBootstrap();
        if (S().isOpenMw && !S().inInternal && target == GL_TEXTURE_2D && level == 0 && pixels == nullptr &&
            ShouldUpgradeRgba8(static_cast<GLenum>(internalformat), width, height))
        {
            internalformat = GL_RGBA16F;
            type = GL_HALF_FLOAT;
            if (++S().upgradedCount <= 12)
                omwhdr::LogInfo("[Linux] Upgraded OpenMW FBO texture (%dx%d) RGBA8 -> RGBA16F", width, height);
        }
        S().real.glTexImage2D(target, level, internalformat, width, height, border, format, type, pixels);
    }

    void glTexStorage2D(GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (S().isOpenMw && !S().inInternal && target == GL_TEXTURE_2D && levels == 1 &&
            ShouldUpgradeRgba8(internalformat, width, height))
        {
            internalformat = GL_RGBA16F;
            if (++S().upgradedCount <= 12)
                omwhdr::LogInfo("[Linux] Upgraded OpenMW FBO storage (%dx%d) RGBA8 -> RGBA16F", width, height);
        }
        S().real.glTexStorage2D(target, levels, internalformat, width, height);
    }

    void glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (S().isOpenMw && !S().inInternal && ShouldUpgradeRgba8(internalformat, width, height))
            internalformat = GL_RGBA16F;
        S().real.glRenderbufferStorage(target, internalformat, width, height);
    }

    void glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (S().isOpenMw && !S().inInternal && ShouldUpgradeRgba8(internalformat, width, height))
            internalformat = GL_RGBA16F;
        S().real.glRenderbufferStorageMultisample(target, samples, internalformat, width, height);
    }

    void glBindFramebuffer(GLenum target, GLuint framebuffer)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive)
        {
            if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER)
                S().logicalDrawFbo = framebuffer;
            if (framebuffer == 0)
                framebuffer = S().ActiveVirtualFbo();
        }
        S().real.glBindFramebuffer(target, framebuffer);
    }

    void glShaderSource(GLuint shader, GLsizei count, const GLchar* const* string, const GLint* length)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        if (S().isOpenMw && string && count > 0)
        {
            std::string combined;
            for (GLsizei i = 0; i < count; ++i)
            {
                if (!string[i]) continue;
                if (length && length[i] >= 0) combined.append(string[i], static_cast<size_t>(length[i]));
                else combined.append(string[i]);
            }

            if (combined.find(kTrueHdrMarker) != std::string::npos)
                S().trueHdrShaders.insert(shader);

            const float boost = omwhdr::GetConfig().emissiveHdrBoost;
            if (boost > 1.001f)
            {
                const size_t declPos = combined.find(kEmissiveDecl);
                const size_t targetPos = combined.find(kEmissiveTarget);
                if (declPos != std::string::npos && targetPos != std::string::npos && declPos < targetPos)
                {
                    constexpr std::string_view kDeclRepl = "uniform float emissiveMult;\nuniform float omwHdrEmissiveBoost;";
                    constexpr std::string_view kTargetRepl =
                        "(getEmissionColor().xyz * emissiveMult * mix(1.0, max(omwHdrEmissiveBoost, 1.0), step(0.85, max(getEmissionColor().r, max(getEmissionColor().g, getEmissionColor().b)))))";
                    std::string patched;
                    patched.reserve(combined.size() + 200);
                    patched.append(combined.substr(0, declPos));
                    patched.append(kDeclRepl);
                    patched.append(combined.substr(declPos + kEmissiveDecl.size(), targetPos - (declPos + kEmissiveDecl.size())));
                    patched.append(kTargetRepl);
                    patched.append(combined.substr(targetPos + kEmissiveTarget.size()));
                    if (++S().patchedEmissiveCount <= 4)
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
        if (S().isOpenMw && S().trueHdrShaders.count(shader) > 0)
            S().trueHdrPrograms.insert(program);
        S().real.glAttachShader(program, shader);
    }

    void glLinkProgram(GLuint program)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
        S().real.glLinkProgram(program);
        if (S().isOpenMw && S().real.glGetUniformLocation && program != 0)
        {
            const GLint eLoc = S().real.glGetUniformLocation(program, "omwHdrEmissiveBoost");
            if (eLoc >= 0)
                S().emissiveBoostUniformLoc[program] = eLoc;
            if (S().trueHdrPrograms.count(program) > 0)
            {
                const GLint tLoc = S().real.glGetUniformLocation(program, "uHdrEmissiveBoost");
                if (tLoc >= 0)
                    S().trueHdrEmissiveToggleLoc[program] = tLoc;
            }
        }
    }

    void glUseProgram(GLuint program)
    {
        EnsureBootstrap();
        EnsureGlExtensions();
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
        if (S().isOpenMw)
        {
            S().trueHdrPrograms.erase(program);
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
        if (S().isOpenMw)
            S().trueHdrShaders.erase(shader);
        S().real.glDeleteShader(shader);
    }

    void glDrawArrays(GLenum mode, GLint first, GLsizei count)
    {
        EnsureBootstrap();
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive)
        {
            if (!S().uiOverlayActive && S().currentProgram != 0 && S().trueHdrPrograms.count(S().currentProgram) > 0)
            {
                if (S().real.glGetUniformiv)
                {
                    auto it = S().trueHdrEmissiveToggleLoc.find(S().currentProgram);
                    if (it != S().trueHdrEmissiveToggleLoc.end())
                    {
                        GLint tv = 0;
                        S().real.glGetUniformiv(S().currentProgram, it->second, &tv);
                        S().emissiveBoostEnabled = (tv != 0);
                    }
                }
                S().sawTrueHdrThisFrame = true;
                if (S().logicalDrawFbo == 0)
                {
                    InternalGuard guard;
                    S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().hdrSceneFbo);
                    S().real.glDrawArrays(mode, first, count);
                    SwitchToUiOverlayFbo();
                    return;
                }
            }
            else if (S().uiOverlayActive && S().logicalDrawFbo == 0)
            {
                InternalGuard guard;
                S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().uiOverlayFbo);
                FixUiAlphaBlend();
                S().hasUiDrawsThisFrame = true;
            }
        }
        S().real.glDrawArrays(mode, first, count);
    }

    void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void* indices)
    {
        EnsureBootstrap();
        if (S().isOpenMw && !S().inInternal && S().virtualFboActive && S().uiOverlayActive && S().logicalDrawFbo == 0)
        {
            InternalGuard guard;
            S().real.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S().uiOverlayFbo);
            FixUiAlphaBlend();
            S().hasUiDrawsThisFrame = true;
        }
        S().real.glDrawElements(mode, count, type, indices);
    }

    static void* LookupHookedProc(const char* name)
    {
        if (!name || !S().isOpenMw) return nullptr;
        if (std::strcmp(name, "glTexImage2D") == 0) return reinterpret_cast<void*>(&glTexImage2D);
        if (std::strcmp(name, "glTexStorage2D") == 0) return reinterpret_cast<void*>(&glTexStorage2D);
        if (std::strcmp(name, "glRenderbufferStorage") == 0 || std::strcmp(name, "glRenderbufferStorageEXT") == 0) return reinterpret_cast<void*>(&glRenderbufferStorage);
        if (std::strcmp(name, "glRenderbufferStorageMultisample") == 0 || std::strcmp(name, "glRenderbufferStorageMultisampleEXT") == 0) return reinterpret_cast<void*>(&glRenderbufferStorageMultisample);
        if (std::strcmp(name, "glBindFramebuffer") == 0 || std::strcmp(name, "glBindFramebufferEXT") == 0) return reinterpret_cast<void*>(&glBindFramebuffer);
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

    __GLXextFuncPtr glXGetProcAddress(const GLubyte* procName)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(reinterpret_cast<const char*>(procName)))
            return reinterpret_cast<__GLXextFuncPtr>(hooked);
        return S().real.glXGetProcAddress(procName);
    }

    __GLXextFuncPtr glXGetProcAddressARB(const GLubyte* procName)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(reinterpret_cast<const char*>(procName)))
            return reinterpret_cast<__GLXextFuncPtr>(hooked);
        return S().real.glXGetProcAddressARB(procName);
    }

    __eglMustCastToProperFunctionPointerType eglGetProcAddress(const char* procname)
    {
        EnsureBootstrap();
        if (void* hooked = LookupHookedProc(procname))
            return reinterpret_cast<__eglMustCastToProperFunctionPointerType>(hooked);
        return S().real.eglGetProcAddress(procname);
    }
}
#pragma GCC visibility pop
