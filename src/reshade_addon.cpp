#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <reshade.hpp>

#include <cstdio>
#include <cwctype>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "config.hpp"
#include "fullscreen_guard.hpp"
#include "hdr_presenter.hpp"
#include "omw_shader_patch.hpp"

#ifndef GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME
#define GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME 0x8CD1
#endif

using PFNGLGETFRAMEBUFFERATTACHMENTPARAMETERIVPROC = void(APIENTRY*)(GLenum, GLenum, GLenum, GLint*);

HMODULE g_selfModule = nullptr;

extern "C" __declspec(dllexport) const char* NAME = "OpenMW True HDR";
extern "C" __declspec(dllexport) const char* DESCRIPTION =
    "Native scRGB/HDR10 presentation and RGBA16F framebuffer upgrades for OpenMW 0.49 - 0.52.";

namespace
{

    struct AddonState
    {
        omwhdr::GlProcs gl{};
        PFNGLGETFRAMEBUFFERATTACHMENTPARAMETERIVPROC glGetFramebufferAttachmentParameteriv = nullptr;
        PFNGLDRAWBUFFERSPROC glDrawBuffers = nullptr;
        omwhdr::HdrPresenter presenter;
        reshade::api::effect_runtime* runtime = nullptr;

        HWND hwnd = nullptr;
        int width = 0;
        int height = 0;

        bool glLoaded = false;
        bool userHdrEnabled = true;
        bool displayHdrActive = true;
        bool virtualFboActiveThisFrame = false;
        bool logicalBackbufferBound = false;
        bool sawTrueHdrThisFrame = false;
        bool sawTrueHdrLastFrame = false;
        bool uiOverlayActive = false;
        bool hasUiDrawsThisFrame = false;
        bool reshadeOverlayOpen = false;
        bool ranReshadeTechniqueThisFrame = false;
        bool inInternalCall = false;

        bool prevToggleKey = false;
        bool prevReloadKey = false;

        uint64_t frameCounter = 0;
        uint64_t upgradedCount = 0;
        uint64_t patchedEmissiveCount = 0;
        uint64_t patchedNightSkyCount = 0;
        uint64_t patchedPostCompatCount = 0;

        uint64_t currentPipeline = 0;
        bool emissiveBoostEnabled = false;
        std::unordered_set<uint64_t> trueHdrPipelines;
        std::unordered_map<uint64_t, bool> trueHdrStaticEmissive;
        std::unordered_map<uint64_t, GLint> trueHdrEmissiveToggleLoc;
        std::unordered_map<uint64_t, GLint> trueHdrSdrOutputLoc;
        std::unordered_map<uint64_t, GLint> emissiveBoostUniformLoc;
        std::unordered_map<uint64_t, GLint> starGainUniformLoc;

        GLuint hdrSceneFbo = 0;
        GLuint hdrSceneTex = 0;
        GLuint uiOverlayFbo = 0;
        GLuint uiOverlayTex = 0;
        GLuint depthStencilRbo = 0;
        // SDR copy of the scene: second colour attachment of hdrSceneFbo, written by true_hdr.omwfx's final pass.
        // sdrReadFbo is bound as the read framebuffer so OpenMW's screenshots and save thumbnails read it.
        GLuint sdrCopyTex = 0;
        GLuint sdrReadFbo = 0;
        int fboW = 0;
        int fboH = 0;

        // ReShade-managed RGBA16F target so ReShade .fx effects run directly on our 16-bit HDR scene.
        reshade::api::resource reshadeEffectRes = { 0 };
        reshade::api::resource_view reshadeEffectRtv = { 0 };
        GLuint reshadeEffectFbo = 0;
        int reshadeEffectW = 0;
        int reshadeEffectH = 0;

        // Full-screen guard: what has been logged so far, and until when the display's HDR state is polled faster.
        uint32_t guardClearsLogged = 0;
        uint32_t guardRestoresLogged = 0;
        uint64_t hdrFastPollUntilFrame = 0;

        bool IsHdrEffectivelyEnabled() const { return userHdrEnabled && displayHdrActive; }

        GLuint ActiveVirtualBackbuffer() const
        {
            if (!virtualFboActiveThisFrame || hdrSceneFbo == 0)
                return 0;
            return (uiOverlayActive && uiOverlayFbo != 0) ? uiOverlayFbo : hdrSceneFbo;
        }
    };

    AddonState g_state;

    bool IsOpenMwProcess()
    {
        wchar_t exePath[MAX_PATH * 2]{};
        GetModuleFileNameW(nullptr, exePath, static_cast<DWORD>(std::size(exePath)));
        std::wstring name = std::filesystem::path(exePath).filename().wstring();
        for (auto& ch : name)
            ch = static_cast<wchar_t>(towlower(ch));
        return name == L"openmw.exe";
    }

    void EnsureGlProcsLoaded()
    {
        if (g_state.glLoaded)
            return;

        // Load core GL 1.1 exports directly from system opengl32.dll to avoid re-entering ReShade hooks.
        wchar_t sysDir[MAX_PATH]{};
        UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
        std::wstring sysGlPath(sysDir, len);
        if (!sysGlPath.empty() && sysGlPath.back() != L'\\')
            sysGlPath.push_back(L'\\');
        sysGlPath += L"opengl32.dll";

        HMODULE sysGl = GetModuleHandleW(sysGlPath.c_str());
        if (!sysGl)
            sysGl = LoadLibraryW(sysGlPath.c_str());
        if (!sysGl)
            sysGl = GetModuleHandleW(L"opengl32.dll");
        if (!sysGl)
            return;

        auto& g = g_state.gl;
        auto loadSys = [&](auto& dst, const char* name) {
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(GetProcAddress(sysGl, name));
        };
        loadSys(g.glBindTexture, "glBindTexture");
        loadSys(g.glGenTextures, "glGenTextures");
        loadSys(g.glDeleteTextures, "glDeleteTextures");
        loadSys(g.glTexImage2D, "glTexImage2D");
        loadSys(g.glTexParameteri, "glTexParameteri");
        loadSys(g.glGetIntegerv, "glGetIntegerv");
        loadSys(g.glGetFloatv, "glGetFloatv");
        loadSys(g.glGetBooleanv, "glGetBooleanv");
        loadSys(g.glGetString, "glGetString");
        loadSys(g.glGetError, "glGetError");
        loadSys(g.glFlush, "glFlush");
        loadSys(g.glFinish, "glFinish");
        loadSys(g.glReadPixels, "glReadPixels");
        loadSys(g.glClear, "glClear");
        loadSys(g.glClearColor, "glClearColor");
        loadSys(g.glDrawBuffer, "glDrawBuffer");
        loadSys(g.glEnable, "glEnable");
        loadSys(g.glDisable, "glDisable");
        loadSys(g.glIsEnabled, "glIsEnabled");
        loadSys(g.glColorMask, "glColorMask");
        loadSys(g.glDrawArrays, "glDrawArrays");
        loadSys(g.glDrawElements, "glDrawElements");
        loadSys(g.wglGetProcAddress, "wglGetProcAddress");

        if (!g.wglGetProcAddress)
            return;

        auto loadExt = [&](auto& dst, const char* primary, const char* fallback = nullptr) {
            void* p = reinterpret_cast<void*>(g.wglGetProcAddress(primary));
            if (!p && fallback)
                p = reinterpret_cast<void*>(g.wglGetProcAddress(fallback));
            dst = reinterpret_cast<std::remove_reference_t<decltype(dst)>>(p);
        };

        loadExt(g.glGenFramebuffers, "glGenFramebuffers", "glGenFramebuffersEXT");
        loadExt(g.glDeleteFramebuffers, "glDeleteFramebuffers", "glDeleteFramebuffersEXT");
        loadExt(g.glBindFramebuffer, "glBindFramebuffer", "glBindFramebufferEXT");
        loadExt(g.glFramebufferTexture2D, "glFramebufferTexture2D", "glFramebufferTexture2DEXT");
        loadExt(g.glFramebufferRenderbuffer, "glFramebufferRenderbuffer", "glFramebufferRenderbufferEXT");
        loadExt(g.glCheckFramebufferStatus, "glCheckFramebufferStatus", "glCheckFramebufferStatusEXT");
        loadExt(g.glBlitFramebuffer, "glBlitFramebuffer", "glBlitFramebufferEXT");
        loadExt(g_state.glGetFramebufferAttachmentParameteriv, "glGetFramebufferAttachmentParameteriv", "glGetFramebufferAttachmentParameterivEXT");
        loadExt(g_state.glDrawBuffers, "glDrawBuffers", "glDrawBuffersARB");
        loadExt(g.glGenRenderbuffers, "glGenRenderbuffers", "glGenRenderbuffersEXT");
        loadExt(g.glDeleteRenderbuffers, "glDeleteRenderbuffers", "glDeleteRenderbuffersEXT");
        loadExt(g.glBindRenderbuffer, "glBindRenderbuffer", "glBindRenderbufferEXT");
        loadExt(g.glRenderbufferStorage, "glRenderbufferStorage", "glRenderbufferStorageEXT");
        loadExt(g.glBlendFuncSeparate, "glBlendFuncSeparate", "glBlendFuncSeparateEXT");
        loadExt(g.glGetUniformLocation, "glGetUniformLocation", "glGetUniformLocationARB");
        loadExt(g.glGetUniformiv, "glGetUniformiv", "glGetUniformivARB");
        loadExt(g.glUniform1f, "glUniform1f", "glUniform1fARB");

        loadExt(g.glGenBuffers, "glGenBuffers", "glGenBuffersARB");
        loadExt(g.glDeleteBuffers, "glDeleteBuffers", "glDeleteBuffersARB");
        loadExt(g.glBindBuffer, "glBindBuffer", "glBindBufferARB");
        loadExt(g.glBufferData, "glBufferData", "glBufferDataARB");
        loadExt(g.glMapBuffer, "glMapBuffer", "glMapBufferARB");
        loadExt(g.glUnmapBuffer, "glUnmapBuffer", "glUnmapBufferARB");

        loadExt(g.wglDXOpenDeviceNV, "wglDXOpenDeviceNV");
        loadExt(g.wglDXCloseDeviceNV, "wglDXCloseDeviceNV");
        loadExt(g.wglDXRegisterObjectNV, "wglDXRegisterObjectNV");
        loadExt(g.wglDXUnregisterObjectNV, "wglDXUnregisterObjectNV");
        loadExt(g.wglDXLockObjectsNV, "wglDXLockObjectsNV");
        loadExt(g.wglDXUnlockObjectsNV, "wglDXUnlockObjectsNV");

        loadExt(g.glGetUnsignedBytevEXT, "glGetUnsignedBytevEXT");
        loadExt(g.glCreateMemoryObjectsEXT, "glCreateMemoryObjectsEXT");
        loadExt(g.glDeleteMemoryObjectsEXT, "glDeleteMemoryObjectsEXT");
        loadExt(g.glImportMemoryWin32HandleEXT, "glImportMemoryWin32HandleEXT");
        loadExt(g.glTexStorageMem2DEXT, "glTexStorageMem2DEXT");
        loadExt(g.glMemoryObjectParameterivEXT, "glMemoryObjectParameterivEXT");

        g_state.glLoaded = true;
    }

    struct InternalCallGuard
    {
        bool prev;
        InternalCallGuard() : prev(g_state.inInternalCall) { g_state.inInternalCall = true; }
        ~InternalCallGuard() { g_state.inInternalCall = prev; }
    };

    void DestroyReshadeEffectTarget(reshade::api::device* device)
    {
        InternalCallGuard guard;
        if (g_state.reshadeEffectFbo && g_state.gl.glDeleteFramebuffers)
        {
            g_state.gl.glDeleteFramebuffers(1, &g_state.reshadeEffectFbo);
            g_state.reshadeEffectFbo = 0;
        }
        if (device)
        {
            if (g_state.reshadeEffectRtv != 0)
            {
                device->destroy_resource_view(g_state.reshadeEffectRtv);
                g_state.reshadeEffectRtv = { 0 };
            }
            if (g_state.reshadeEffectRes != 0)
            {
                device->destroy_resource(g_state.reshadeEffectRes);
                g_state.reshadeEffectRes = { 0 };
            }
        }
        else
        {
            g_state.reshadeEffectRtv = { 0 };
            g_state.reshadeEffectRes = { 0 };
        }
        g_state.reshadeEffectW = 0;
        g_state.reshadeEffectH = 0;
    }

    bool EnsureReshadeEffectTarget(reshade::api::effect_runtime* runtime, int w, int h)
    {
        if (!runtime || w <= 0 || h <= 0 || !g_state.gl.glGenFramebuffers || !g_state.glGetFramebufferAttachmentParameteriv)
            return false;
        if (g_state.reshadeEffectRtv != 0 && g_state.reshadeEffectFbo != 0 &&
            g_state.reshadeEffectW == w && g_state.reshadeEffectH == h)
            return true;

        auto* device = runtime->get_device();
        DestroyReshadeEffectTarget(device);

        InternalCallGuard guard;
        reshade::api::resource_desc desc(
            static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1, 1,
            reshade::api::format::r16g16b16a16_float, 1,
            reshade::api::memory_heap::default_,
            reshade::api::resource_usage::render_target | reshade::api::resource_usage::shader_resource |
            reshade::api::resource_usage::copy_source | reshade::api::resource_usage::copy_dest);

        if (!device->create_resource(desc, nullptr, reshade::api::resource_usage::render_target, &g_state.reshadeEffectRes))
        {
            omwhdr::LogWarn("[ReShade] Failed to create RGBA16F effect target (%dx%d)", w, h);
            return false;
        }

        reshade::api::resource_view_desc viewDesc(reshade::api::format::r16g16b16a16_float);
        if (!device->create_resource_view(g_state.reshadeEffectRes, reshade::api::resource_usage::render_target, viewDesc, &g_state.reshadeEffectRtv))
        {
            DestroyReshadeEffectTarget(device);
            return false;
        }

        // Retrieve underlying GL texture handle via ReShade's bind + GL attachment query (portable across ReShade versions).
        auto& g = g_state.gl;
        GLint prevDrawFbo = 0;
        g.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFbo);

        auto* cmd = runtime->get_command_queue()->get_immediate_command_list();
        cmd->bind_render_targets_and_depth_stencil(1, &g_state.reshadeEffectRtv);
        GLint glTexId = 0;
        g_state.glGetFramebufferAttachmentParameteriv(
            GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &glTexId);

        if (glTexId <= 0)
        {
            g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFbo));
            DestroyReshadeEffectTarget(device);
            return false;
        }

        g.glGenFramebuffers(1, &g_state.reshadeEffectFbo);
        g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.reshadeEffectFbo);
        g.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GLuint>(glTexId), 0);
        GLenum status = g.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFbo));

        if (status != GL_FRAMEBUFFER_COMPLETE)
        {
            DestroyReshadeEffectTarget(device);
            return false;
        }

        g_state.reshadeEffectW = w;
        g_state.reshadeEffectH = h;
        omwhdr::LogInfo("[ReShade] Created RGBA16F ReShade .fx effect target (%dx%d, tex=%d)", w, h, glTexId);
        return true;
    }

    void DestroyVirtualFbos()
    {
        InternalCallGuard guard;
        auto& g = g_state.gl;
        if (g_state.hdrSceneFbo && g.glDeleteFramebuffers) { g.glDeleteFramebuffers(1, &g_state.hdrSceneFbo); g_state.hdrSceneFbo = 0; }
        if (g_state.uiOverlayFbo && g.glDeleteFramebuffers) { g.glDeleteFramebuffers(1, &g_state.uiOverlayFbo); g_state.uiOverlayFbo = 0; }
        if (g_state.sdrReadFbo && g.glDeleteFramebuffers) { g.glDeleteFramebuffers(1, &g_state.sdrReadFbo); g_state.sdrReadFbo = 0; }
        if (g_state.sdrCopyTex && g.glDeleteTextures) { g.glDeleteTextures(1, &g_state.sdrCopyTex); g_state.sdrCopyTex = 0; }
        if (g_state.hdrSceneTex && g.glDeleteTextures) { g.glDeleteTextures(1, &g_state.hdrSceneTex); g_state.hdrSceneTex = 0; }
        if (g_state.uiOverlayTex && g.glDeleteTextures) { g.glDeleteTextures(1, &g_state.uiOverlayTex); g_state.uiOverlayTex = 0; }
        if (g_state.depthStencilRbo && g.glDeleteRenderbuffers) { g.glDeleteRenderbuffers(1, &g_state.depthStencilRbo); g_state.depthStencilRbo = 0; }
        g_state.fboW = 0;
        g_state.fboH = 0;
    }

    bool EnsureVirtualFbos(int w, int h)
    {
        InternalCallGuard guard;
        auto& g = g_state.gl;
        if (w <= 0 || h <= 0 || !g.glGenFramebuffers || !g.glBindFramebuffer || !g.glFramebufferTexture2D)
            return false;
        if (g_state.hdrSceneFbo != 0 && g_state.fboW == w && g_state.fboH == h)
            return true;

        DestroyVirtualFbos();

        GLint prevDraw = 0, prevRead = 0, prevTex = 0, prevRbo = 0;
        g.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
        g.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
        g.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
        g.glGetIntegerv(0x8CA7, &prevRbo);

        g.glGenTextures(1, &g_state.hdrSceneTex);
        g.glBindTexture(GL_TEXTURE_2D, g_state.hdrSceneTex);
        g.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        g.glGenTextures(1, &g_state.uiOverlayTex);
        g.glBindTexture(GL_TEXTURE_2D, g_state.uiOverlayTex);
        g.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        if (g.glGenRenderbuffers && g.glBindRenderbuffer && g.glRenderbufferStorage)
        {
            g.glGenRenderbuffers(1, &g_state.depthStencilRbo);
            g.glBindRenderbuffer(GL_RENDERBUFFER, g_state.depthStencilRbo);
            g.glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
        }

        g.glGenFramebuffers(1, &g_state.hdrSceneFbo);
        g.glBindFramebuffer(GL_FRAMEBUFFER, g_state.hdrSceneFbo);
        g.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_state.hdrSceneTex, 0);
        if (g_state.depthStencilRbo && g.glFramebufferRenderbuffer)
            g.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_state.depthStencilRbo);
        GLenum stScene = g.glCheckFramebufferStatus(GL_FRAMEBUFFER);

        g.glGenFramebuffers(1, &g_state.uiOverlayFbo);
        g.glBindFramebuffer(GL_FRAMEBUFFER, g_state.uiOverlayFbo);
        g.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_state.uiOverlayTex, 0);
        if (g_state.depthStencilRbo && g.glFramebufferRenderbuffer)
            g.glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_state.depthStencilRbo);
        GLenum stUi = g.glCheckFramebufferStatus(GL_FRAMEBUFFER);

        // Optional: without glDrawBuffers the SDR copy is skipped and default-framebuffer reads stay as they were.
        if (g_state.glDrawBuffers && stScene == GL_FRAMEBUFFER_COMPLETE)
        {
            g.glGenTextures(1, &g_state.sdrCopyTex);
            g.glBindTexture(GL_TEXTURE_2D, g_state.sdrCopyTex);
            g.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            g.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

            g.glGenFramebuffers(1, &g_state.sdrReadFbo);
            g.glBindFramebuffer(GL_FRAMEBUFFER, g_state.sdrReadFbo);
            g.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_state.sdrCopyTex, 0);
            const GLenum stRead = g.glCheckFramebufferStatus(GL_FRAMEBUFFER);

            // hdrSceneFbo keeps drawing to attachment 0 only; attachment 1 is enabled just for the final pass.
            g.glBindFramebuffer(GL_FRAMEBUFFER, g_state.hdrSceneFbo);
            g.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, g_state.sdrCopyTex, 0);
            if (stRead != GL_FRAMEBUFFER_COMPLETE || g.glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            {
                g.glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
                g.glDeleteFramebuffers(1, &g_state.sdrReadFbo);
                g.glDeleteTextures(1, &g_state.sdrCopyTex);
                g_state.sdrReadFbo = 0;
                g_state.sdrCopyTex = 0;
            }
        }

        g.glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));
        if (g.glBindRenderbuffer)
            g.glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(prevRbo));
        g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
        g.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevRead));

        if (stScene != GL_FRAMEBUFFER_COMPLETE || stUi != GL_FRAMEBUFFER_COMPLETE)
        {
            DestroyVirtualFbos();
            return false;
        }

        g_state.fboW = w;
        g_state.fboH = h;
        return true;
    }

    void SwitchToUiOverlayFbo()
    {
        if (g_state.uiOverlayActive || !g_state.uiOverlayFbo || !g_state.virtualFboActiveThisFrame)
            return;

        InternalCallGuard guard;
        auto& g = g_state.gl;
        g_state.uiOverlayActive = true;
        g_state.hasUiDrawsThisFrame = false;

        g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.uiOverlayFbo);

        GLfloat prevClear[4]{};
        GLboolean prevMask[4]{ GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
        const GLboolean prevScissor = g.glIsEnabled(GL_SCISSOR_TEST);
        g.glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
        g.glGetBooleanv(GL_COLOR_WRITEMASK, prevMask);

        if (prevScissor) g.glDisable(GL_SCISSOR_TEST);
        g.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        g.glClear(GL_COLOR_BUFFER_BIT);

        g.glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
        g.glColorMask(prevMask[0], prevMask[1], prevMask[2], prevMask[3]);
        if (prevScissor) g.glEnable(GL_SCISSOR_TEST);
    }

    void FixUiAlphaBlend()
    {
        auto& g = g_state.gl;
        if (!g.glBlendFuncSeparate)
            return;
        GLint sRgb = 0, dRgb = 0;
        g.glGetIntegerv(GL_BLEND_SRC_RGB, &sRgb);
        g.glGetIntegerv(GL_BLEND_DST_RGB, &dRgb);
        if (sRgb == GL_SRC_ALPHA && dRgb == GL_ONE_MINUS_SRC_ALPHA)
            g.glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        else if (dRgb == GL_ONE)
            g.glBlendFuncSeparate(static_cast<GLenum>(sRgb), GL_ONE, GL_ZERO, GL_ONE);
    }

    // ---- ReShade Add-on Callbacks ----

    void OnInitEffectRuntime(reshade::api::effect_runtime* runtime)
    {
        if (runtime->get_device()->get_api() != reshade::api::device_api::opengl)
            return;
        g_state.runtime = runtime;
        runtime->set_color_space(reshade::api::color_space::scrgb);
        // Inform Lilium's HDR shaders that our offscreen ReShade effect target is RGBA16F scRGB.
        runtime->set_preprocessor_definition("MANUAL_OVERRIDE_MODE_ENABLE", "1337");
        runtime->set_preprocessor_definition("SURFACE_FORMAT_OVERRIDE", "10");
        runtime->set_preprocessor_definition("SURFACE_CSP_OVERRIDE", "2");
    }

    void OnDestroyEffectRuntime(reshade::api::effect_runtime* runtime)
    {
        if (g_state.runtime == runtime)
        {
            DestroyReshadeEffectTarget(runtime->get_device());
            g_state.runtime = nullptr;
        }
    }

    // Keeps the game's full-screen window composited for as long as the user has HDR switched on. Whether the
    // display reports HDR right now is deliberately not asked: it stops reporting it exactly when this is needed.
    void UpdateFullscreenGuard(HWND hwnd)
    {
        namespace guard = omwhdr::fullscreen_guard;
        // Switched off in the INI: nothing is changed, and anything changed before the reload is put back.
        guard::Update(hwnd, g_state.userHdrEnabled && omwhdr::GetConfig().fullscreenHdrGuard);

        const uint32_t clears = guard::ClearCount();
        if (clears != g_state.guardClearsLogged)
        {
            // The display may have dropped out of HDR before this took effect; look again soon and often.
            g_state.hdrFastPollUntilFrame = g_state.frameCounter + 600;
            if (g_state.guardClearsLogged < 8)
                omwhdr::LogInfo("[HDR] Full-screen window: removed WS_POPUP so the OpenGL driver leaves it in desktop composition and Windows HDR stays on (%u)", clears);
            g_state.guardClearsLogged = clears;
        }
        const uint32_t restores = guard::RestoreCount();
        if (restores != g_state.guardRestoresLogged)
        {
            if (g_state.guardRestoresLogged < 8)
                omwhdr::LogInfo("[HDR] Full-screen window: HDR is switched off, WS_POPUP restored (%u)", restores);
            g_state.guardRestoresLogged = restores;
        }
    }

    void OnInitSwapchain(reshade::api::swapchain* swapchain, bool /*resize*/)
    {
        if (swapchain->get_device()->get_api() != reshade::api::device_api::opengl)
            return;

        EnsureGlProcsLoaded();

        HWND hwnd = static_cast<HWND>(swapchain->get_hwnd());
        auto desc = swapchain->get_device()->get_resource_desc(swapchain->get_back_buffer(0));
        g_state.hwnd = hwnd;
        g_state.width = static_cast<int>(desc.texture.width);
        g_state.height = static_cast<int>(desc.texture.height);
        // Before anything is presented: once a full-screen frame has gone out past the compositor, the display
        // has already left HDR and takes a moment to come back.
        UpdateFullscreenGuard(hwnd);
        g_state.displayHdrActive = omwhdr::HdrPresenter::IsDisplayHdrActive(hwnd);

        if (g_state.IsHdrEffectivelyEnabled() && g_state.width >= 160 && g_state.height >= 120)
            g_state.virtualFboActiveThisFrame = EnsureVirtualFbos(g_state.width, g_state.height);
    }

    void OnDestroySwapchain(reshade::api::swapchain* swapchain, bool resize)
    {
        if (swapchain->get_device()->get_api() != reshade::api::device_api::opengl)
            return;
        if (!resize)
        {
            DestroyReshadeEffectTarget(swapchain->get_device());
            g_state.presenter.Shutdown(g_state.glLoaded ? &g_state.gl : nullptr);
            DestroyVirtualFbos();
            omwhdr::fullscreen_guard::Shutdown();
        }
    }

    bool OnCreateResource(
        reshade::api::device* device,
        reshade::api::resource_desc& desc,
        reshade::api::subresource_data* initial_data,
        reshade::api::resource_usage /*initial_state*/)
    {
        if (device->get_api() != reshade::api::device_api::opengl)
            return false;
        if (!omwhdr::GetConfig().upgradeSceneFbos)
            return false;
        const bool isTargetType =
            desc.type == reshade::api::resource_type::texture_2d ||
            desc.type == reshade::api::resource_type::surface;
        if (initial_data != nullptr || !isTargetType || desc.texture.levels > 1)
            return false;

        const bool isRgba8 =
            desc.texture.format == reshade::api::format::r8g8b8a8_unorm ||
            desc.texture.format == reshade::api::format::r8g8b8a8_typeless;
        if (!isRgba8)
            return false;

        const int w = static_cast<int>(desc.texture.width);
        const int h = static_cast<int>(desc.texture.height);
        if (w < 320 || h < 200)
            return false;
        if (g_state.width > 0 && g_state.height > 0 && !(w == g_state.width && h == g_state.height))
            return false;

        desc.texture.format = reshade::api::format::r16g16b16a16_float;
        if (++g_state.upgradedCount <= 12)
            omwhdr::LogInfo("[ReShade] Upgraded OpenMW FBO texture (%dx%d) RGBA8 -> RGBA16F", w, h);
        return true;
    }

    bool OnCreatePipeline(
        reshade::api::device* device,
        reshade::api::pipeline_layout /*layout*/,
        uint32_t subobject_count,
        const reshade::api::pipeline_subobject* subobjects)
    {
        if (device->get_api() != reshade::api::device_api::opengl)
            return false;
        const omwhdr::Config cfg = omwhdr::GetConfig();
        const float boost = cfg.emissiveHdrBoost;
        const float starBoost = cfg.starHdrBoost;

        thread_local std::string patchedVertSrc;
        thread_local std::string patchedFragSrc;
        bool modified = false;

        for (uint32_t i = 0; i < subobject_count; ++i)
        {
            if (subobjects[i].type != reshade::api::pipeline_subobject_type::vertex_shader &&
                subobjects[i].type != reshade::api::pipeline_subobject_type::pixel_shader)
                continue;
            auto* sh = static_cast<reshade::api::shader_desc*>(subobjects[i].data);
            if (!sh || !sh->code || sh->code_size == 0)
                continue;

            const bool isVert = (subobjects[i].type == reshade::api::pipeline_subobject_type::vertex_shader);
            std::string& dst = isVert ? patchedVertSrc : patchedFragSrc;
            const std::string_view src(static_cast<const char*>(sh->code), sh->code_size);

            std::string patched;
            bool changed = false;
            if (boost > 1.001f && omwhdr::PatchEmissiveShaderSource(src, patched))
            {
                changed = true;
                if (++g_state.patchedEmissiveCount <= 6)
                {
                    omwhdr::LogInfo("[ReShade] Patched OpenMW %s emissive shader (live F2 toggle, boost=%.2fx)",
                        isVert ? "vertex" : "fragment", boost);
                }
            }
            if (!isVert && starBoost > 1.001f)
            {
                const std::string_view current = changed ? std::string_view(patched) : src;
                std::string withStars;
                if (omwhdr::PatchNightSkyShaderSource(current, withStars))
                {
                    patched = std::move(withStars);
                    changed = true;
                    if (++g_state.patchedNightSkyCount <= 4)
                        omwhdr::LogInfo("[ReShade] Patched OpenMW night sky shader (StarHdrBoost=%.2fx)", starBoost);
                }
            }
            if (!isVert)
            {
                const std::string_view current = changed ? std::string_view(patched) : src;
                std::string withCompat;
                const char* compatTag = nullptr;
                if (omwhdr::PatchThirdPartyPostShaderSource(current, withCompat, &compatTag))
                {
                    patched = std::move(withCompat);
                    changed = true;
                    if (++g_state.patchedPostCompatCount <= 12)
                        omwhdr::LogInfo("[ReShade] Patched third-party post shader for FP16 HDR (%s)", compatTag ? compatTag : "compat");
                }
            }
            if (!changed)
                continue;

            dst = std::move(patched);
            sh->code = dst.data();
            sh->code_size = dst.size();
            modified = true;
        }
        return modified;
    }

    void OnInitPipeline(
        reshade::api::device* device,
        reshade::api::pipeline_layout /*layout*/,
        uint32_t subobject_count,
        const reshade::api::pipeline_subobject* subobjects,
        reshade::api::pipeline pipeline)
    {
        if (device->get_api() != reshade::api::device_api::opengl)
            return;

        // ReShade also reports vertex array objects through this event; only programs carry shaders.
        constexpr uint64_t kGlProgramObjectType = 0x82E2ull;
        if ((pipeline.handle >> 40) != kGlProgramObjectType)
            return;

        EnsureGlProcsLoaded();
        const GLuint glProg = static_cast<GLuint>(pipeline.handle & 0xFFFFFFFFu);
        if (g_state.glLoaded && g_state.gl.glGetUniformLocation && glProg != 0)
        {
            const GLint eLoc = g_state.gl.glGetUniformLocation(glProg, "omwHdrEmissiveBoost");
            if (eLoc >= 0)
                g_state.emissiveBoostUniformLoc[pipeline.handle] = eLoc;
            const GLint sLoc = g_state.gl.glGetUniformLocation(glProg, "omwHdrStarGain");
            if (sLoc >= 0)
                g_state.starGainUniformLoc[pipeline.handle] = sLoc;
        }

        for (uint32_t i = 0; i < subobject_count; ++i)
        {
            if (subobjects[i].type != reshade::api::pipeline_subobject_type::pixel_shader)
                continue;
            const auto* sh = static_cast<const reshade::api::shader_desc*>(subobjects[i].data);
            if (!sh || !sh->code || sh->code_size == 0)
                continue;
            std::string_view src(static_cast<const char*>(sh->code), sh->code_size);
            if (src.find(omwhdr::kTrueHdrMarker) != std::string_view::npos)
            {
                g_state.trueHdrPipelines.insert(pipeline.handle);
                if (g_state.glLoaded && g_state.gl.glGetUniformLocation && glProg != 0)
                {
                    const GLint tLoc = g_state.gl.glGetUniformLocation(glProg, "uHdrEmissiveBoost");
                    if (tLoc >= 0)
                        g_state.trueHdrEmissiveToggleLoc[pipeline.handle] = tLoc;
                    const GLint sLoc = g_state.gl.glGetUniformLocation(glProg, "omwHdrSdrOutput");
                    if (sLoc >= 0)
                        g_state.trueHdrSdrOutputLoc[pipeline.handle] = sLoc;
                }
                const omwhdr::TrueHdrStatics statics = omwhdr::ParseTrueHdrStatics(src);
                if (statics.emissiveBoost)
                {
                    g_state.trueHdrStaticEmissive[pipeline.handle] = *statics.emissiveBoost;
                    g_state.emissiveBoostEnabled = *statics.emissiveBoost;
                }
                else
                {
                    g_state.trueHdrStaticEmissive.erase(pipeline.handle);
                }
                omwhdr::LogInfo("[ReShade] Identified true_hdr.omwfx pipeline (0x%llX).",
                    static_cast<unsigned long long>(pipeline.handle));
                break;
            }
        }
    }

    void OnDestroyPipeline(reshade::api::device* /*device*/, reshade::api::pipeline pipeline)
    {
        g_state.trueHdrPipelines.erase(pipeline.handle);
        g_state.trueHdrStaticEmissive.erase(pipeline.handle);
        g_state.trueHdrEmissiveToggleLoc.erase(pipeline.handle);
        g_state.trueHdrSdrOutputLoc.erase(pipeline.handle);
        g_state.emissiveBoostUniformLoc.erase(pipeline.handle);
        g_state.starGainUniformLoc.erase(pipeline.handle);
        if (g_state.currentPipeline == pipeline.handle)
            g_state.currentPipeline = 0;
    }

    void OnBindPipeline(reshade::api::command_list* /*cmd_list*/, reshade::api::pipeline_stage stages, reshade::api::pipeline pipeline)
    {
        if ((stages & reshade::api::pipeline_stage::pixel_shader) != static_cast<reshade::api::pipeline_stage>(0))
            g_state.currentPipeline = pipeline.handle;

        if (!g_state.inInternalCall && g_state.glLoaded && g_state.gl.glUniform1f && pipeline.handle != 0)
        {
            auto it = g_state.emissiveBoostUniformLoc.find(pipeline.handle);
            if (it != g_state.emissiveBoostUniformLoc.end())
            {
                const float val = g_state.emissiveBoostEnabled ? omwhdr::GetConfig().emissiveHdrBoost : 1.0f;
                g_state.gl.glUniform1f(it->second, val);
            }
            auto sit = g_state.starGainUniformLoc.find(pipeline.handle);
            if (sit != g_state.starGainUniformLoc.end())
            {
                const bool active = g_state.IsHdrEffectivelyEnabled() && g_state.sawTrueHdrLastFrame;
                const float gain = active ? std::max(0.0f, omwhdr::GetConfig().starHdrBoost - 1.0f) : 0.0f;
                g_state.gl.glUniform1f(sit->second, gain);
            }
        }
    }

    void OnBindRenderTargets(
        reshade::api::command_list* cmd_list,
        uint32_t count,
        const reshade::api::resource_view* /*rtvs*/,
        reshade::api::resource_view /*dsv*/)
    {
        if (g_state.inInternalCall || !g_state.glLoaded || !g_state.virtualFboActiveThisFrame || cmd_list->get_device()->get_api() != reshade::api::device_api::opengl)
            return;

        GLint curDrawFbo = 0;
        g_state.gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &curDrawFbo);
        if (curDrawFbo == 0 && count > 0)
        {
            g_state.logicalBackbufferBound = true;
            g_state.gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.ActiveVirtualBackbuffer());
        }
        else if (curDrawFbo != static_cast<GLint>(g_state.hdrSceneFbo) &&
                 curDrawFbo != static_cast<GLint>(g_state.uiOverlayFbo))
        {
            g_state.logicalBackbufferBound = false;
        }
    }

    bool OnDraw(
        reshade::api::command_list* cmd_list,
        uint32_t vertex_count,
        uint32_t instance_count,
        uint32_t first_vertex,
        uint32_t /*first_instance*/)
    {
        if (g_state.inInternalCall || !g_state.glLoaded || cmd_list->get_device()->get_api() != reshade::api::device_api::opengl)
            return false;

        if (!g_state.uiOverlayActive && g_state.currentPipeline != 0 &&
            g_state.trueHdrPipelines.count(g_state.currentPipeline) > 0)
        {
            const GLuint glProg = static_cast<GLuint>(g_state.currentPipeline & 0xFFFFFFFFu);
            auto it = g_state.trueHdrEmissiveToggleLoc.find(g_state.currentPipeline);
            if (it != g_state.trueHdrEmissiveToggleLoc.end() && g_state.gl.glGetUniformiv)
            {
                GLint toggleVal = 0;
                g_state.gl.glGetUniformiv(glProg, it->second, &toggleVal);
                g_state.emissiveBoostEnabled = (toggleVal != 0);
            }
            else
            {
                auto stIt = g_state.trueHdrStaticEmissive.find(g_state.currentPipeline);
                if (stIt != g_state.trueHdrStaticEmissive.end())
                    g_state.emissiveBoostEnabled = stIt->second;
            }

            // Frames that are not going to the HDR presenter get SDR straight from the pass.
            auto sdrIt = g_state.trueHdrSdrOutputLoc.find(g_state.currentPipeline);
            GLint boundProg = 0;
            g_state.gl.glGetIntegerv(GL_CURRENT_PROGRAM, &boundProg);
            if (sdrIt != g_state.trueHdrSdrOutputLoc.end() && g_state.gl.glUniform1f && static_cast<GLuint>(boundProg) == glProg)
                g_state.gl.glUniform1f(sdrIt->second, g_state.virtualFboActiveThisFrame ? 0.0f : 1.0f);

            if (!g_state.virtualFboActiveThisFrame)
                return false;

            g_state.sawTrueHdrThisFrame = true;
            if (g_state.logicalBackbufferBound && instance_count <= 1)
            {
                // Execute true_hdr.omwfx's final fullscreen triangle into hdrSceneFbo (plus its SDR copy), then
                // switch to uiOverlayFbo.
                InternalCallGuard guard;
                auto& g = g_state.gl;
                const bool writeSdrCopy = g_state.sdrReadFbo != 0;
                g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.hdrSceneFbo);
                if (writeSdrCopy)
                {
                    const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
                    g_state.glDrawBuffers(2, both);
                }
                g.glDrawArrays(GL_TRIANGLES, static_cast<GLint>(first_vertex), static_cast<GLsizei>(vertex_count));
                if (writeSdrCopy)
                {
                    const GLenum sceneOnly = GL_COLOR_ATTACHMENT0;
                    g_state.glDrawBuffers(1, &sceneOnly);
                    g.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_state.sdrReadFbo);
                }
                SwitchToUiOverlayFbo();
                return true;
            }
        }
        else if (g_state.virtualFboActiveThisFrame && g_state.uiOverlayActive && g_state.logicalBackbufferBound)
        {
            InternalCallGuard guard;
            g_state.gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.uiOverlayFbo);
            FixUiAlphaBlend();
            g_state.hasUiDrawsThisFrame = true;
        }

        return false;
    }

    bool OnOpenOverlay(reshade::api::effect_runtime* /*runtime*/, bool open, reshade::api::input_source /*source*/)
    {
        g_state.reshadeOverlayOpen = open;
        return false;
    }

    template <typename F>
    void WithFullClearState(F&& clear)
    {
        InternalCallGuard guard;
        auto& g = g_state.gl;
        const GLboolean scissor = g.glIsEnabled(GL_SCISSOR_TEST);
        GLboolean mask[4]{ GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
        g.glGetBooleanv(GL_COLOR_WRITEMASK, mask);
        if (scissor) g.glDisable(GL_SCISSOR_TEST);
        g.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        clear();
        g.glColorMask(mask[0], mask[1], mask[2], mask[3]);
        if (scissor) g.glEnable(GL_SCISSOR_TEST);
    }

    void OnRenderTechnique(
        reshade::api::effect_runtime* /*runtime*/,
        reshade::api::effect_technique /*technique*/,
        reshade::api::command_list* /*cmd_list*/,
        reshade::api::resource_view rtv,
        reshade::api::resource_view /*rtv_srgb*/)
    {
        if (rtv == g_state.reshadeEffectRtv && g_state.reshadeEffectRtv != 0)
            g_state.ranReshadeTechniqueThisFrame = true;
    }

    // Run ReShade .fx effects directly on our 16-bit float HDR scene, then clear physical FBO 0 for ReShade's Home overlay.
    void OnPresent(
        reshade::api::command_queue* /*queue*/,
        reshade::api::swapchain* swapchain,
        const reshade::api::rect* /*source_rect*/,
        const reshade::api::rect* /*dest_rect*/,
        uint32_t /*dirty_rect_count*/,
        const reshade::api::rect* /*dirty_rects*/)
    {
        if (!g_state.glLoaded || !g_state.virtualFboActiveThisFrame ||
            swapchain->get_device()->get_api() != reshade::api::device_api::opengl)
            return;

        // 1. Execute user-enabled ReShade .fx effects directly on our RGBA16F HDR scene buffer.
        if (g_state.runtime && g_state.hdrSceneFbo != 0 && g_state.fboW > 0 && g_state.fboH > 0 &&
            EnsureReshadeEffectTarget(g_state.runtime, g_state.fboW, g_state.fboH))
        {
            InternalCallGuard guard;
            auto& g = g_state.gl;
            GLint prevRead = 0, prevDraw = 0;
            g.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
            g.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
            const GLboolean scissor = g.glIsEnabled(GL_SCISSOR_TEST);
            if (scissor) g.glDisable(GL_SCISSOR_TEST);

            // Flip Y between OpenGL's bottom-up hdrSceneFbo and ReShade's top-down FX coordinate system.
            g.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_state.hdrSceneFbo);
            g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.reshadeEffectFbo);
            g.glBlitFramebuffer(0, 0, g_state.fboW, g_state.fboH, 0, g_state.fboH, g_state.fboW, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);

            g_state.ranReshadeTechniqueThisFrame = false;
            auto* cmd = g_state.runtime->get_command_queue()->get_immediate_command_list();
            g_state.runtime->render_effects(cmd, g_state.reshadeEffectRtv, g_state.reshadeEffectRtv);

            if (g_state.ranReshadeTechniqueThisFrame)
            {
                g.glBindFramebuffer(GL_READ_FRAMEBUFFER, g_state.reshadeEffectFbo);
                g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_state.hdrSceneFbo);
                g.glBlitFramebuffer(0, 0, g_state.fboW, g_state.fboH, 0, g_state.fboH, g_state.fboW, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }

            if (scissor) g.glEnable(GL_SCISSOR_TEST);
            g.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevRead));
            g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDraw));
        }

        // 2. Clear physical FBO 0 before ReShade copies it into _back_buffer_resolved for its Home overlay.
        WithFullClearState([] {
            auto& g = g_state.gl;
            GLint prevFbo = 0;
            GLfloat prevClear[4]{};
            g.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
            g.glGetFloatv(GL_COLOR_CLEAR_VALUE, prevClear);
            g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            if (g.glDrawBuffer) g.glDrawBuffer(GL_BACK);
            g.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
            g.glClear(GL_COLOR_BUFFER_BIT);
            g.glClearColor(prevClear[0], prevClear[1], prevClear[2], prevClear[3]);
            g.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        });
    }

    // Clear ReShade's _back_buffer_resolved target if ReShade ran its own fallback effects pass (never clear our HDR effect target).
    void OnReshadeFinishEffects(
        reshade::api::effect_runtime* runtime,
        reshade::api::command_list* cmd,
        reshade::api::resource_view rtv,
        reshade::api::resource_view /*rtv_srgb*/)
    {
        if (!g_state.glLoaded || !g_state.virtualFboActiveThisFrame || rtv == 0 ||
            rtv == g_state.reshadeEffectRtv ||
            runtime->get_device()->get_api() != reshade::api::device_api::opengl)
            return;

        WithFullClearState([&] {
            const float zero[4]{ 0.0f, 0.0f, 0.0f, 0.0f };
            cmd->clear_render_target_view(rtv, zero);
        });
    }

    void OnReshadePresent(reshade::api::effect_runtime* runtime)
    {
        if (!g_state.glLoaded || runtime->get_device()->get_api() != reshade::api::device_api::opengl)
            return;

        InternalCallGuard guard;

        // Poll hotkeys
        const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
        const bool hDown = ctrl && alt && ((GetAsyncKeyState('H') & 0x8000) != 0);
        const bool rDown = ctrl && alt && ((GetAsyncKeyState('R') & 0x8000) != 0);

        if (hDown && !g_state.prevToggleKey)
        {
            g_state.userHdrEnabled = !g_state.userHdrEnabled;
            omwhdr::LogInfo("[ReShade] Hotkey Ctrl+Alt+H: True HDR %s", g_state.userHdrEnabled ? "ENABLED" : "DISABLED");
        }
        g_state.prevToggleKey = hDown;

        if (rDown && !g_state.prevReloadKey)
        {
            omwhdr::Config newCfg = omwhdr::LoadOrCreateConfig();
            g_state.userHdrEnabled = newCfg.enabled;
            if (g_state.hwnd)
                g_state.displayHdrActive = omwhdr::HdrPresenter::IsDisplayHdrActive(g_state.hwnd);
            if (g_state.presenter.IsInitialized())
                g_state.presenter.Resize(g_state.width, g_state.height, g_state.gl, newCfg);
        }
        g_state.prevReloadKey = rDown;

        HWND hwnd = static_cast<HWND>(runtime->get_hwnd());
        if (hwnd)
            UpdateFullscreenGuard(hwnd);
        RECT rc{};
        if (!hwnd || !GetClientRect(hwnd, &rc))
            return;
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w < 160 || h < 120)
            return;

        g_state.hwnd = hwnd;
        g_state.width = w;
        g_state.height = h;
        const omwhdr::Config cfg = omwhdr::GetConfig();

        // Once a second, and six times as often for a while after the full-screen guard has acted.
        const uint64_t hdrPollInterval = (g_state.frameCounter < g_state.hdrFastPollUntilFrame) ? 10 : 60;
        if (g_state.frameCounter == 0 || (g_state.frameCounter % hdrPollInterval) == 0)
        {
            bool nowHdr = omwhdr::HdrPresenter::IsDisplayHdrActive(hwnd);
            if (nowHdr != g_state.displayHdrActive || g_state.frameCounter == 0)
            {
                g_state.displayHdrActive = nowHdr;
                omwhdr::LogInfo("[ReShade] Windows Display HDR state: %s", nowHdr ? "ON" : "OFF (SDR passthrough)");
            }
        }

        // A frame drawn into the virtual FBOs holds linear scRGB, so it goes to the presenter even when HDR was
        // switched off during it; the switch takes effect with the next frame, which is drawn as SDR.
        const bool renderedToVirtual = g_state.virtualFboActiveThisFrame;
        const bool sawTrueHdr = g_state.sawTrueHdrThisFrame;
        bool presentedHdr = false;

        if (renderedToVirtual && EnsureVirtualFbos(w, h))
        {
            if (!g_state.presenter.IsInitialized())
            {
                if (!g_state.presenter.Initialize(hwnd, w, h, g_state.gl, cfg))
                    g_state.userHdrEnabled = false;
            }
            else if (g_state.presenter.Width() != w || g_state.presenter.Height() != h)
            {
                g_state.presenter.Resize(w, h, g_state.gl, cfg);
            }

            if (g_state.presenter.IsInitialized())
            {
                g_state.presenter.SetVisible(true);
                const bool useReshadeOverlay = g_state.reshadeOverlayOpen;
                presentedHdr = g_state.presenter.Present(
                    g_state.gl,
                    g_state.hdrSceneFbo,
                    useReshadeOverlay ? 0 : g_state.uiOverlayFbo,
                    g_state.sawTrueHdrThisFrame,
                    useReshadeOverlay ? true : g_state.hasUiDrawsThisFrame,
                    0,
                    cfg,
                    useReshadeOverlay);
            }
        }

        ++g_state.frameCounter;
        g_state.sawTrueHdrLastFrame = g_state.sawTrueHdrThisFrame;
        g_state.sawTrueHdrThisFrame = false;
        g_state.uiOverlayActive = false;
        g_state.hasUiDrawsThisFrame = false;
        g_state.logicalBackbufferBound = false;

        const bool nextVirtual = g_state.IsHdrEffectivelyEnabled() && EnsureVirtualFbos(w, h);
        g_state.virtualFboActiveThisFrame = nextVirtual;

        if (!presentedHdr)
        {
            if (g_state.presenter.IsInitialized())
                g_state.presenter.SetVisible(false);
            if (renderedToVirtual && g_state.hdrSceneFbo && g_state.gl.glBlitFramebuffer)
            {
                // The presenter is unavailable: show the frame's SDR copy if true_hdr.omwfx wrote one, otherwise
                // the scene buffer, which then holds a plain SDR frame.
                const GLuint source = (sawTrueHdr && g_state.sdrReadFbo) ? g_state.sdrReadFbo : g_state.hdrSceneFbo;
                g_state.gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
                g_state.gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
                g_state.gl.glBlitFramebuffer(0, 0, g_state.fboW, g_state.fboH, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }
        }

        g_state.gl.glBindFramebuffer(GL_FRAMEBUFFER, nextVirtual ? g_state.hdrSceneFbo : 0);
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        g_selfModule = hModule;
        DisableThreadLibraryCalls(hModule);

        if (!IsOpenMwProcess())
            return TRUE;

        if (!reshade::register_addon(hModule))
            return FALSE;

        auto cfg = omwhdr::LoadOrCreateConfig();
        g_state.userHdrEnabled = cfg.enabled;
        omwhdr::LogInfo("OpenMW True HDR ReShade Add-on loaded (v" OMW_HDR_VERSION ")");

        reshade::register_event<reshade::addon_event::init_effect_runtime>(OnInitEffectRuntime);
        reshade::register_event<reshade::addon_event::destroy_effect_runtime>(OnDestroyEffectRuntime);
        reshade::register_event<reshade::addon_event::init_swapchain>(OnInitSwapchain);
        reshade::register_event<reshade::addon_event::destroy_swapchain>(OnDestroySwapchain);
        reshade::register_event<reshade::addon_event::create_resource>(OnCreateResource);
        reshade::register_event<reshade::addon_event::create_pipeline>(OnCreatePipeline);
        reshade::register_event<reshade::addon_event::init_pipeline>(OnInitPipeline);
        reshade::register_event<reshade::addon_event::destroy_pipeline>(OnDestroyPipeline);
        reshade::register_event<reshade::addon_event::bind_pipeline>(OnBindPipeline);
        reshade::register_event<reshade::addon_event::bind_render_targets_and_depth_stencil>(OnBindRenderTargets);
        reshade::register_event<reshade::addon_event::draw>(OnDraw);
        reshade::register_event<reshade::addon_event::present>(OnPresent);
        reshade::register_event<reshade::addon_event::reshade_render_technique>(OnRenderTechnique);
        reshade::register_event<reshade::addon_event::reshade_finish_effects>(OnReshadeFinishEffects);
        reshade::register_event<reshade::addon_event::reshade_open_overlay>(OnOpenOverlay);
        reshade::register_event<reshade::addon_event::reshade_present>(OnReshadePresent);
    }
    else if (fdwReason == DLL_PROCESS_DETACH)
    {
        // Only when the add-on is being unloaded from a running game. At process exit the window dies anyway.
        if (lpvReserved == nullptr)
            omwhdr::fullscreen_guard::Shutdown();
        g_state.presenter.Shutdown(nullptr);
        reshade::unregister_addon(hModule);
    }
    return TRUE;
}
