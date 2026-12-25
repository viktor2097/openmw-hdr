#pragma once

#include "config.hpp"
#include "gl_defs.hpp"

#include <wrl/client.h>
#include <d3d11_1.h>
#include <dxgi1_6.h>
#include <dcomp.h>

#include <cstdint>

namespace omwhdr
{
    struct GlProcs
    {
        // System opengl32.dll exports
        decltype(&glBindTexture) glBindTexture = nullptr;
        decltype(&glGenTextures) glGenTextures = nullptr;
        decltype(&glDeleteTextures) glDeleteTextures = nullptr;
        decltype(&glTexImage2D) glTexImage2D = nullptr;
        decltype(&glTexParameteri) glTexParameteri = nullptr;
        decltype(&glGetIntegerv) glGetIntegerv = nullptr;
        decltype(&glGetFloatv) glGetFloatv = nullptr;
        decltype(&glGetBooleanv) glGetBooleanv = nullptr;
        decltype(&glGetString) glGetString = nullptr;
        decltype(&glGetError) glGetError = nullptr;
        decltype(&glFlush) glFlush = nullptr;
        decltype(&glFinish) glFinish = nullptr;
        decltype(&glReadPixels) glReadPixels = nullptr;
        decltype(&glDrawBuffer) glDrawBuffer = nullptr;
        decltype(&glClear) glClear = nullptr;
        decltype(&glClearColor) glClearColor = nullptr;
        decltype(&glEnable) glEnable = nullptr;
        decltype(&glDisable) glDisable = nullptr;
        decltype(&glIsEnabled) glIsEnabled = nullptr;
        decltype(&glColorMask) glColorMask = nullptr;
        decltype(&glDrawArrays) glDrawArrays = nullptr;
        decltype(&glDrawElements) glDrawElements = nullptr;
        decltype(&wglGetProcAddress) wglGetProcAddress = nullptr;

        // Core / extension procs fetched via wglGetProcAddress
        PFNGLGENFRAMEBUFFERSPROC glGenFramebuffers = nullptr;
        PFNGLDELETEFRAMEBUFFERSPROC glDeleteFramebuffers = nullptr;
        PFNGLBINDFRAMEBUFFERPROC glBindFramebuffer = nullptr;
        PFNGLFRAMEBUFFERTEXTURE2DPROC glFramebufferTexture2D = nullptr;
        PFNGLFRAMEBUFFERRENDERBUFFERPROC glFramebufferRenderbuffer = nullptr;
        PFNGLCHECKFRAMEBUFFERSTATUSPROC glCheckFramebufferStatus = nullptr;
        PFNGLBLITFRAMEBUFFERPROC glBlitFramebuffer = nullptr;

        PFNGLGENRENDERBUFFERSPROC glGenRenderbuffers = nullptr;
        PFNGLDELETERENDERBUFFERSPROC glDeleteRenderbuffers = nullptr;
        PFNGLBINDRENDERBUFFERPROC glBindRenderbuffer = nullptr;
        PFNGLRENDERBUFFERSTORAGEPROC glRenderbufferStorage = nullptr;

        PFNGLBLENDFUNCSEPARATEPROC glBlendFuncSeparate = nullptr;
        PFNGLGETUNIFORMLOCATIONPROC glGetUniformLocation = nullptr;
        PFNGLGETUNIFORMIVPROC glGetUniformiv = nullptr;
        PFNGLUNIFORM1FPROC glUniform1f = nullptr;

        PFNGLGENBUFFERSPROC glGenBuffers = nullptr;
        PFNGLDELETEBUFFERSPROC glDeleteBuffers = nullptr;
        PFNGLBINDBUFFERPROC glBindBuffer = nullptr;
        PFNGLBUFFERDATAPROC glBufferData = nullptr;
        PFNGLMAPBUFFERPROC glMapBuffer = nullptr;
        PFNGLUNMAPBUFFERPROC glUnmapBuffer = nullptr;

        PFNWGLDXOPENDEVICENVPROC wglDXOpenDeviceNV = nullptr;
        PFNWGLDXCLOSEDEVICENVPROC wglDXCloseDeviceNV = nullptr;
        PFNWGLDXREGISTEROBJECTNVPROC wglDXRegisterObjectNV = nullptr;
        PFNWGLDXUNREGISTEROBJECTNVPROC wglDXUnregisterObjectNV = nullptr;
        PFNWGLDXLOCKOBJECTSNVPROC wglDXLockObjectsNV = nullptr;
        PFNWGLDXUNLOCKOBJECTSNVPROC wglDXUnlockObjectsNV = nullptr;

        PFNGLGETUNSIGNEDBYTEVEXTPROC glGetUnsignedBytevEXT = nullptr;
        PFNGLCREATEMEMORYOBJECTSEXTPROC glCreateMemoryObjectsEXT = nullptr;
        PFNGLDELETEMEMORYOBJECTSEXTPROC glDeleteMemoryObjectsEXT = nullptr;
        PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC glImportMemoryWin32HandleEXT = nullptr;
        PFNGLTEXSTORAGEMEM2DEXTPROC glTexStorageMem2DEXT = nullptr;
        PFNGLMEMORYOBJECTPARAMETERIVEXTPROC glMemoryObjectParameterivEXT = nullptr;
    };

    enum class ActiveTransferBackend
    {
        None,
        WglInterop,
        ExtMemory,
        Pbo
    };

    class HdrPresenter
    {
    public:
        HdrPresenter() = default;
        ~HdrPresenter();

        HdrPresenter(const HdrPresenter&) = delete;
        HdrPresenter& operator=(const HdrPresenter&) = delete;

        bool Initialize(HWND targetHwnd, int width, int height, const GlProcs& gl, const Config& cfg);
        bool Resize(int width, int height, const GlProcs& gl, const Config& cfg);
        void Shutdown(const GlProcs* gl);

        bool Present(
            const GlProcs& gl,
            GLuint sceneFbo,
            GLuint uiFbo,
            bool sceneIsLinearHdr,
            bool hasUiOverlay,
            int syncInterval,
            const Config& cfg,
            bool uiColorKeyBlack = false);

        void SetVisible(bool visible);
        bool IsInitialized() const { return mInitialized; }
        int Width() const { return mWidth; }
        int Height() const { return mHeight; }
        HWND TargetHwnd() const { return mTargetHwnd; }
        ActiveTransferBackend Backend() const { return mBackend; }
        const char* BackendName() const;

        static bool IsDisplayHdrActive(HWND hwnd);

    private:
        bool CreateD3DDeviceMatchingGL(const GlProcs& gl);
        bool CreatePipelineObjects();
        bool CreateSwapChainAndSurface(HWND targetHwnd, int width, int height, const Config& cfg);
        bool CreateTransferResources(int width, int height, const GlProcs& gl, const Config& cfg);
        void DestroyTransferResources(const GlProcs* gl);

        bool InitWglInteropTransfer(int width, int height, const GlProcs& gl);
        bool InitExtMemoryTransfer(int width, int height, const GlProcs& gl);
        bool InitPboTransfer(int width, int height, const GlProcs& gl);

        bool TransferFrame(const GlProcs& gl, GLuint sceneFbo, GLuint uiFbo, bool hasUiOverlay, bool uploadUiOverlay);
        bool RenderAndPresentD3D(bool sceneIsLinearHdr, bool hasUiOverlay, int syncInterval, const Config& cfg, bool uiColorKeyBlack);

        HWND mTargetHwnd = nullptr;
        HWND mOverlayHwnd = nullptr;
        bool mUseDirectComposition = false;
        bool mAllowTearingSupported = false;
        bool mVisible = true;
        bool mInitialized = false;

        int mWidth = 0;
        int mHeight = 0;
        OutputMode mSwapChainOutputMode = OutputMode::ScRGB;
        ActiveTransferBackend mBackend = ActiveTransferBackend::None;

        Microsoft::WRL::ComPtr<IDXGIFactory4> mDxgiFactory;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> mAdapter;
        Microsoft::WRL::ComPtr<ID3D11Device> mDevice;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> mContext;
        Microsoft::WRL::ComPtr<IDXGISwapChain3> mSwapChain;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> mBackBufferRtv;

        Microsoft::WRL::ComPtr<IDCompositionDevice> mDcompDevice;
        Microsoft::WRL::ComPtr<IDCompositionTarget> mDcompTarget;
        Microsoft::WRL::ComPtr<IDCompositionVisual> mDcompVisual;

        Microsoft::WRL::ComPtr<ID3D11VertexShader> mVs;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mPs;
        Microsoft::WRL::ComPtr<ID3D11SamplerState> mSampler;
        Microsoft::WRL::ComPtr<ID3D11Buffer> mConstantBuffer;

        Microsoft::WRL::ComPtr<ID3D11Texture2D> mD3dSceneTex;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> mD3dSceneSrv;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> mD3dUiTex;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> mD3dUiSrv;

        // WGL_NV_DX_interop2
        HANDLE mWglInteropDevice = nullptr;
        HANDLE mWglSceneObj = nullptr;
        HANDLE mWglUiObj = nullptr;
        GLuint mGlInteropSceneTex = 0;
        GLuint mGlInteropUiTex = 0;
        GLuint mGlInteropSceneFbo = 0;
        GLuint mGlInteropUiFbo = 0;

        // GL_EXT_memory_object_win32
        GLuint mGlExtSceneMem = 0;
        GLuint mGlExtUiMem = 0;

        // Async PBO fallback
        GLuint mScenePbos[2] = { 0, 0 };
        GLuint mUiPbos[2] = { 0, 0 };
        int mPboIndex = 0;
        bool mPboPrimed = false;
        // The PBO backend shows the previous frame's pixels, so it also keeps that frame's flags.
        bool mPboPrevSceneIsLinearHdr = false;
        bool mPboPrevHasUiOverlay = false;
        bool mPboPrevUiColorKeyBlack = false;
    };
}
