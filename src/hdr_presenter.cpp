#include "hdr_presenter.hpp"

#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>
#include <string>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dcomp.lib")

namespace omwhdr
{
    namespace
    {
        struct alignas(16) CompositeConstants
        {
            float uiPaperWhiteScale;       // uiPaperWhiteNits / 80.0 (used when true_hdr.omwfx is not running)
            float fallbackSdrScale;        // fallbackSdrPaperWhiteNits / 80.0
            uint32_t sceneIsLinearHdr;     // 1 if true_hdr.omwfx wrote linear scRGB, 0 if the frame is plain SDR
            uint32_t hasUiOverlay;         // 1 if UI overlay FBO has draws to composite
            uint32_t outputMode;           // 0 = scRGB FP16, 1 = HDR10 PQ Rec.2020
            uint32_t uiColorKeyBlack;      // 1 when compositing ReShade's overlay from RGB-only FBO 0
            float pad[2];
        };

        const char* const kCompositeHlsl = R"HLSL(
cbuffer CompositeCB : register(b0)
{
    float    cUiPaperWhiteScale;
    float    cFallbackSdrScale;
    uint     cSceneIsLinearHdr;
    uint     cHasUiOverlay;
    uint     cOutputMode;
    uint     cUiColorKeyBlack;
    float2   cPad;
};

Texture2D<float4> gSceneTex : register(t0);
Texture2D<float4> gUiTex    : register(t1);
SamplerState      gSampler  : register(s0);

struct VSOut
{
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID)
{
    VSOut o;
    float2 p = float2((vid == 2) ? 3.0 : -1.0, (vid == 1) ? 3.0 : -1.0);
    o.pos = float4(p, 0.0, 1.0);
    // OpenGL FBO origin is bottom-left; flip V to match D3D11 top-left
    o.uv = float2(p.x * 0.5 + 0.5, 0.5 + p.y * 0.5);
    return o;
}

// Display transfer shared by the scene and the UI: pure gamma 2.2 or piecewise sRGB. Sign-preserving and
// continued past 1.0, so an HDR scene survives the round trip through display-encoded space.
float3 DecodeDisplay(float3 v, bool gamma22)
{
    float3 a = abs(v);
    float3 lin = gamma22
        ? pow(a, 2.2)
        : lerp(a / 12.92, pow((a + 0.055) / 1.055, 2.4), step(0.04045, a));
    return sign(v) * lin;
}

float3 EncodeDisplay(float3 v, bool gamma22)
{
    float3 a = abs(v);
    float3 enc = gamma22
        ? pow(a, 1.0 / 2.2)
        : lerp(a * 12.92, 1.055 * pow(a, 1.0 / 2.4) - 0.055, step(0.0031308, a));
    return sign(v) * enc;
}

// Replaces NaN with 0 and bounds everything else to +-10,000 nits, which also catches infinities. Finite colours
// inside that range, including negative scRGB components, pass through unchanged.
float3 SanitizeScRgb(float3 v)
{
    bool3 isNan = (asuint(v) & 0x7FFFFFFF) > 0x7F800000;
    return isNan ? 0.0 : clamp(v, -125.0, 125.0);
}

float3 Rec709ToRec2020(float3 c)
{
    static const float3x3 m = float3x3(
        0.6274039, 0.3292830, 0.0433131,
        0.0690973, 0.9195404, 0.0113623,
        0.0163914, 0.0880133, 0.8955953
    );
    return mul(m, c);
}

float3 LinearToPQ(float3 nitsNormalized)
{
    // ST.2084 PQ OETF (input in [0, 1] where 1.0 = 10,000 nits)
    float3 x = saturate(nitsNormalized);
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;
    float3 xm1 = pow(x, m1);
    return pow((c1 + c2 * xm1) / (1.0 + c3 * xm1), m2);
}

float4 PSMain(VSOut inp) : SV_Target0
{
    float4 rawScene = gSceneTex.SampleLevel(gSampler, inp.uv, 0);

    // Scene and UI in linear Rec.709 scRGB (1.0 = 80 nits).
    float3 scRgb;
    float uiScale = cUiPaperWhiteScale;
    bool gamma22 = true;

    if (cSceneIsLinearHdr != 0)
    {
        scRgb = SanitizeScRgb(rawScene.rgb);
        // true_hdr.omwfx alpha: magnitude = UI brightness in nits, sign = decode (negative: piecewise sRGB).
        float uiNits = abs(rawScene.a);
        if (uiNits >= 10.0 && uiNits <= 2000.0)
        {
            uiScale = uiNits / 80.0;
            gamma22 = rawScene.a > 0.0;
        }
    }
    else
    {
        // true_hdr.omwfx is not running (menus, loading screens): the frame is plain SDR.
        scRgb = DecodeDisplay(saturate(rawScene.rgb), gamma22) * cFallbackSdrScale;
    }

    if (cHasUiOverlay != 0)
    {
        // The overlay holds the UI as it was blended in SDR: premultiplied, display-encoded.
        float4 ui = gUiTex.SampleLevel(gSampler, inp.uv, 0);
        if (cUiColorKeyBlack != 0)
        {
            // ReShade's overlay comes from RGB-only FBO 0: derive coverage from brightness.
            float m = max(ui.r, max(ui.g, ui.b));
            float a = smoothstep(0.002, 0.012, m);
            ui = float4(saturate(ui.rgb) * a, a);
        }

        if (ui.a > 0.0 || any(ui.rgb > 0.0))
        {
            // Blend over the scene in the same encoded space, with UI white as 1.0, so translucent panels
            // cover what they do in SDR.
            float3 sceneEncoded = EncodeDisplay(scRgb / uiScale, gamma22);
            float3 blended = ui.rgb + sceneEncoded * (1.0 - saturate(ui.a));
            scRgb = DecodeDisplay(blended, gamma22) * uiScale;
        }
    }

    if (cOutputMode == 1)
    {
        // Convert linear Rec.709 scRGB (1.0 = 80 nits) -> linear Rec.2020 (1.0 = 10,000 nits) -> ST.2084 PQ
        float3 rec2020 = max(Rec709ToRec2020(scRgb), 0.0);
        float3 pq = LinearToPQ(rec2020 * (80.0 / 10000.0));
        return float4(pq, 1.0);
    }

    // scRGB FP16 linear output (1.0 = 80 nits)
    return float4(scRgb, 1.0);
}
)HLSL";

        constexpr wchar_t kOverlayClassName[] = L"OpenMWTrueHdrOverlayWindow";

        LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
        {
            switch (msg)
            {
            case WM_NCHITTEST:
                return HTTRANSPARENT;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            case WM_ERASEBKGND:
                return 1;
            default:
                return DefWindowProcW(hwnd, msg, wp, lp);
            }
        }

        void EnsureOverlayClassRegistered()
        {
            static bool registered = false;
            if (registered)
                return;
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = OverlayWndProc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = kOverlayClassName;
            RegisterClassExW(&wc);
            registered = true;
        }

        std::string ToLowerStr(const char* s)
        {
            if (!s) return {};
            std::string r(s);
            for (char& c : r)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return r;
        }

        std::string WideToUtf8(const wchar_t* ws)
        {
            if (!ws) return {};
            int len = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
            if (len <= 1) return {};
            std::string out(len - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), len, nullptr, nullptr);
            return out;
        }
    }

    HdrPresenter::~HdrPresenter()
    {
        Shutdown(nullptr);
    }

    const char* HdrPresenter::BackendName() const
    {
        switch (mBackend)
        {
        case ActiveTransferBackend::WglInterop: return "WGL_NV_DX_interop2 (zero-copy)";
        case ActiveTransferBackend::ExtMemory:  return "GL_EXT_memory_object_win32 (zero-copy)";
        case ActiveTransferBackend::Pbo:        return "Async double-buffered PBO (universal)";
        default:                                return "None";
        }
    }

    bool HdrPresenter::IsDisplayHdrActive(HWND hwnd)
    {
        // Use a fresh DXGI factory because DXGI caches output color space per factory instance;
        // creating a fresh factory reliably detects live Win+Alt+B HDR toggles.
        Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
        if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory))))
            return true; // Assume HDR if query unavailable

        HMONITOR targetMon = hwnd ? MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST) : nullptr;
        bool foundTarget = false;
        bool anyHdr = false;

        for (UINT aIdx = 0; ; ++aIdx)
        {
            Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
            if (factory->EnumAdapters1(aIdx, &adapter) == DXGI_ERROR_NOT_FOUND)
                break;

            for (UINT oIdx = 0; ; ++oIdx)
            {
                Microsoft::WRL::ComPtr<IDXGIOutput> output;
                if (adapter->EnumOutputs(oIdx, &output) == DXGI_ERROR_NOT_FOUND)
                    break;

                Microsoft::WRL::ComPtr<IDXGIOutput6> out6;
                if (FAILED(output.As(&out6)))
                    continue;

                DXGI_OUTPUT_DESC1 desc{};
                if (FAILED(out6->GetDesc1(&desc)))
                    continue;

                const bool isHdr = (desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 ||
                                    desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709);
                if (isHdr)
                    anyHdr = true;

                if (targetMon && desc.Monitor == targetMon)
                {
                    foundTarget = true;
                    return isHdr;
                }
            }
        }

        return foundTarget ? false : anyHdr;
    }

    bool HdrPresenter::CreateD3DDeviceMatchingGL(const GlProcs& gl)
    {
        HRESULT hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&mDxgiFactory));
        if (FAILED(hr))
        {
            LogError("CreateDXGIFactory2 failed: 0x%08X", static_cast<unsigned>(hr));
            return false;
        }

        // Check tearing support (for child-HWND fallback path)
        Microsoft::WRL::ComPtr<IDXGIFactory5> factory5;
        if (SUCCEEDED(mDxgiFactory.As(&factory5)))
        {
            BOOL allowTearing = FALSE;
            if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing))))
                mAllowTearingSupported = (allowTearing == TRUE);
        }

        const char* glVendor = gl.glGetString ? reinterpret_cast<const char*>(gl.glGetString(GL_VENDOR)) : nullptr;
        const char* glRenderer = gl.glGetString ? reinterpret_cast<const char*>(gl.glGetString(GL_RENDERER)) : nullptr;
        const char* glVersion = gl.glGetString ? reinterpret_cast<const char*>(gl.glGetString(GL_VERSION)) : nullptr;
        LogInfo("OpenGL Context: Vendor='%s', Renderer='%s', Version='%s'",
            glVendor ? glVendor : "?", glRenderer ? glRenderer : "?", glVersion ? glVersion : "?");

        // Try exact LUID matching via GL_EXT_memory_object (supported on NVIDIA, AMD, modern Intel)
        bool hasGlLuid = false;
        LUID glLuid{};
        if (gl.glGetUnsignedBytevEXT)
        {
            // Drain any stale GL error first
            while (gl.glGetError && gl.glGetError() != GL_NO_ERROR) {}
            GLubyte luidBytes[8]{};
            gl.glGetUnsignedBytevEXT(GL_DEVICE_LUID_EXT, luidBytes);
            if (!gl.glGetError || gl.glGetError() == GL_NO_ERROR)
            {
                std::memcpy(&glLuid, luidBytes, sizeof(glLuid));
                if (glLuid.LowPart != 0 || glLuid.HighPart != 0)
                {
                    hasGlLuid = true;
                    LogInfo("Queried OpenGL GL_DEVICE_LUID_EXT: 0x%08X:%08X",
                        static_cast<unsigned>(glLuid.HighPart), static_cast<unsigned>(glLuid.LowPart));
                }
            }
        }

        // Determine expected PCI vendor ID from GL_VENDOR string as fallback
        std::string vLower = ToLowerStr(glVendor);
        std::string rLower = ToLowerStr(glRenderer);
        UINT expectedVendorId = 0;
        if (vLower.find("nvidia") != std::string::npos || rLower.find("nvidia") != std::string::npos)
            expectedVendorId = 0x10DE;
        else if (vLower.find("amd") != std::string::npos || vLower.find("ati") != std::string::npos || rLower.find("radeon") != std::string::npos)
            expectedVendorId = 0x1002;
        else if (vLower.find("intel") != std::string::npos || rLower.find("intel") != std::string::npos)
            expectedVendorId = 0x8086;

        Microsoft::WRL::ComPtr<IDXGIAdapter1> bestVendorAdapter;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> firstHardwareAdapter;

        for (UINT idx = 0; ; ++idx)
        {
            Microsoft::WRL::ComPtr<IDXGIAdapter1> cand;
            if (mDxgiFactory->EnumAdapters1(idx, &cand) == DXGI_ERROR_NOT_FOUND)
                break;

            DXGI_ADAPTER_DESC1 desc{};
            cand->GetDesc1(&desc);
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
                continue;

            if (!firstHardwareAdapter)
                firstHardwareAdapter = cand;

            if (hasGlLuid && desc.AdapterLuid.LowPart == glLuid.LowPart && desc.AdapterLuid.HighPart == glLuid.HighPart)
            {
                mAdapter = cand;
                LogInfo("Matched DXGI adapter by exact LUID: '%s' (VendorId=0x%04X)",
                    WideToUtf8(desc.Description).c_str(), desc.VendorId);
                break;
            }

            if (expectedVendorId != 0 && desc.VendorId == expectedVendorId && !bestVendorAdapter)
            {
                bestVendorAdapter = cand;
            }
        }

        if (!mAdapter)
            mAdapter = bestVendorAdapter ? bestVendorAdapter : firstHardwareAdapter;

        if (!mAdapter)
        {
            LogError("No hardware DXGI adapter found.");
            return false;
        }

        DXGI_ADAPTER_DESC1 chosenDesc{};
        mAdapter->GetDesc1(&chosenDesc);
        LogInfo("Selected D3D11 Adapter: '%s' (VendorId=0x%04X, DeviceId=0x%04X, LUID=0x%08X:%08X)",
            WideToUtf8(chosenDesc.Description).c_str(),
            chosenDesc.VendorId, chosenDesc.DeviceId,
            static_cast<unsigned>(chosenDesc.AdapterLuid.HighPart),
            static_cast<unsigned>(chosenDesc.AdapterLuid.LowPart));

        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D_FEATURE_LEVEL actualLevel{};
        hr = D3D11CreateDevice(
            mAdapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            flags,
            levels,
            static_cast<UINT>(std::size(levels)),
            D3D11_SDK_VERSION,
            &mDevice,
            &actualLevel,
            &mContext);

        if (FAILED(hr))
        {
            LogError("D3D11CreateDevice failed: 0x%08X", static_cast<unsigned>(hr));
            return false;
        }

        return true;
    }

    bool HdrPresenter::CreatePipelineObjects()
    {
        Microsoft::WRL::ComPtr<ID3DBlob> vsBlob, psBlob, errBlob;
        UINT compileFlags = D3DCOMPILE_OPTIMIZATION_LEVEL3;

        HRESULT hr = D3DCompile(kCompositeHlsl, std::strlen(kCompositeHlsl), "CompositeHDR.hlsl",
            nullptr, nullptr, "VSMain", "vs_5_0", compileFlags, 0, &vsBlob, &errBlob);
        if (FAILED(hr))
        {
            LogError("VS compile failed: %s", errBlob ? static_cast<const char*>(errBlob->GetBufferPointer()) : "unknown");
            return false;
        }

        hr = D3DCompile(kCompositeHlsl, std::strlen(kCompositeHlsl), "CompositeHDR.hlsl",
            nullptr, nullptr, "PSMain", "ps_5_0", compileFlags, 0, &psBlob, &errBlob);
        if (FAILED(hr))
        {
            LogError("PS compile failed: %s", errBlob ? static_cast<const char*>(errBlob->GetBufferPointer()) : "unknown");
            return false;
        }

        hr = mDevice->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &mVs);
        if (FAILED(hr)) return false;

        hr = mDevice->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &mPs);
        if (FAILED(hr)) return false;

        D3D11_SAMPLER_DESC samp{};
        samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        samp.MaxLOD = D3D11_FLOAT32_MAX;
        hr = mDevice->CreateSamplerState(&samp, &mSampler);
        if (FAILED(hr)) return false;

        D3D11_BUFFER_DESC cbDesc{};
        cbDesc.ByteWidth = sizeof(CompositeConstants);
        cbDesc.Usage = D3D11_USAGE_DYNAMIC;
        cbDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        hr = mDevice->CreateBuffer(&cbDesc, nullptr, &mConstantBuffer);
        return SUCCEEDED(hr);
    }

    bool HdrPresenter::CreateSwapChainAndSurface(HWND targetHwnd, int width, int height, const Config& cfg)
    {
        mSwapChainOutputMode = cfg.outputMode;
        const DXGI_FORMAT fmt = (cfg.outputMode == OutputMode::HDR10)
            ? DXGI_FORMAT_R10G10B10A2_UNORM
            : DXGI_FORMAT_R16G16B16A16_FLOAT;
        const DXGI_COLOR_SPACE_TYPE colorSpace = (cfg.outputMode == OutputMode::HDR10)
            ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
            : DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709;

        DXGI_SWAP_CHAIN_DESC1 scDesc{};
        scDesc.Width = static_cast<UINT>(width);
        scDesc.Height = static_cast<UINT>(height);
        scDesc.Format = fmt;
        scDesc.SampleDesc.Count = 1;
        scDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        scDesc.BufferCount = 3;
        scDesc.Scaling = DXGI_SCALING_STRETCH;
        scDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        scDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        // Preferred path: DirectComposition visual attached directly to targetHwnd.
        // Works from any thread (including OSG DrawThreadPerContext), zero WGL conflict, zero input interference.
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
        bool created = false;
        if (SUCCEEDED(mDevice.As(&dxgiDevice)))
        {
            HRESULT hr = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&mDcompDevice));
            if (SUCCEEDED(hr))
            {
                hr = mDcompDevice->CreateTargetForHwnd(targetHwnd, TRUE, &mDcompTarget);
                if (SUCCEEDED(hr))
                {
                    hr = mDcompDevice->CreateVisual(&mDcompVisual);
                    if (SUCCEEDED(hr))
                    {
                        Microsoft::WRL::ComPtr<IDXGISwapChain1> sc1;
                        hr = mDxgiFactory->CreateSwapChainForComposition(mDevice.Get(), &scDesc, nullptr, &sc1);
                        if (SUCCEEDED(hr) && SUCCEEDED(sc1.As(&mSwapChain)))
                        {
                            mDcompVisual->SetContent(mSwapChain.Get());
                            mDcompTarget->SetRoot(mDcompVisual.Get());
                            mDcompDevice->Commit();
                            mUseDirectComposition = true;
                            created = true;
                            LogInfo("Created DirectComposition HDR swapchain (%dx%d, mode=%s)",
                                width, height, cfg.outputMode == OutputMode::HDR10 ? "HDR10 PQ" : "scRGB FP16");
                        }
                        else
                        {
                            LogWarn("CreateSwapChainForComposition failed (0x%08X), falling back to child HWND", static_cast<unsigned>(hr));
                        }
                    }
                }
                else
                {
                    LogWarn("IDCompositionDevice::CreateTargetForHwnd failed (0x%08X), falling back to child HWND", static_cast<unsigned>(hr));
                }
            }
            else
            {
                LogWarn("DCompositionCreateDevice failed (0x%08X), falling back to child HWND", static_cast<unsigned>(hr));
            }
        }

        // Fallback path: input-transparent child HWND
        if (!created)
        {
            mDcompVisual.Reset();
            mDcompTarget.Reset();
            mDcompDevice.Reset();
            mUseDirectComposition = false;

            EnsureOverlayClassRegistered();
            mOverlayHwnd = CreateWindowExW(
                WS_EX_TRANSPARENT | WS_EX_NOPARENTNOTIFY | WS_EX_NOACTIVATE,
                kOverlayClassName, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                0, 0, width, height,
                targetHwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!mOverlayHwnd)
            {
                LogError("Failed to create fallback child overlay HWND (err=%lu)", GetLastError());
                return false;
            }

            if (cfg.allowTearing && mAllowTearingSupported)
                scDesc.Flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

            Microsoft::WRL::ComPtr<IDXGISwapChain1> sc1;
            HRESULT hr = mDxgiFactory->CreateSwapChainForHwnd(mDevice.Get(), mOverlayHwnd, &scDesc, nullptr, nullptr, &sc1);
            if (FAILED(hr) || FAILED(sc1.As(&mSwapChain)))
            {
                LogError("CreateSwapChainForHwnd failed: 0x%08X", static_cast<unsigned>(hr));
                return false;
            }

            mDxgiFactory->MakeWindowAssociation(mOverlayHwnd, DXGI_MWA_NO_ALT_ENTER);
            LogInfo("Created Child-HWND HDR swapchain (%dx%d, mode=%s, tearing=%d)",
                width, height,
                cfg.outputMode == OutputMode::HDR10 ? "HDR10 PQ" : "scRGB FP16",
                (scDesc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) ? 1 : 0);
        }

        // Set HDR color space
        UINT csSupport = 0;
        if (SUCCEEDED(mSwapChain->CheckColorSpaceSupport(colorSpace, &csSupport)) &&
            (csSupport & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))
        {
            HRESULT hr = mSwapChain->SetColorSpace1(colorSpace);
            if (SUCCEEDED(hr))
                LogInfo("DXGI HDR color space set successfully (%s).",
                    cfg.outputMode == OutputMode::HDR10 ? "G2084_NONE_P2020 (HDR10)" : "G10_NONE_P709 (scRGB)");
            else
                LogWarn("SetColorSpace1 failed: 0x%08X", static_cast<unsigned>(hr));
        }
        else
        {
            LogWarn("Display/swapchain reports HDR color space not currently active (enable Windows HDR in Display Settings!). Attempting SetColorSpace1 anyway.");
            mSwapChain->SetColorSpace1(colorSpace);
        }

        // Create backbuffer RTV
        Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuf;
        HRESULT hr = mSwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuf));
        if (FAILED(hr))
            return false;
        hr = mDevice->CreateRenderTargetView(backBuf.Get(), nullptr, &mBackBufferRtv);
        return SUCCEEDED(hr);
    }

    bool HdrPresenter::InitWglInteropTransfer(int width, int height, const GlProcs& gl)
    {
        if (!gl.wglDXOpenDeviceNV || !gl.wglDXCloseDeviceNV ||
            !gl.wglDXRegisterObjectNV || !gl.wglDXUnregisterObjectNV ||
            !gl.wglDXLockObjectsNV || !gl.wglDXUnlockObjectsNV)
        {
            LogInfo("WGL_NV_DX_interop2 functions unavailable on this GL driver.");
            return false;
        }

        // Create offscreen D3D11 textures (NOT swapchain backbuffers — works across NVIDIA, AMD, and Intel!)
        D3D11_TEXTURE2D_DESC sceneDesc{};
        sceneDesc.Width = static_cast<UINT>(width);
        sceneDesc.Height = static_cast<UINT>(height);
        sceneDesc.MipLevels = 1;
        sceneDesc.ArraySize = 1;
        sceneDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        sceneDesc.SampleDesc.Count = 1;
        sceneDesc.Usage = D3D11_USAGE_DEFAULT;
        sceneDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;

        D3D11_TEXTURE2D_DESC uiDesc = sceneDesc;
        uiDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

        if (FAILED(mDevice->CreateTexture2D(&sceneDesc, nullptr, &mD3dSceneTex)) ||
            FAILED(mDevice->CreateShaderResourceView(mD3dSceneTex.Get(), nullptr, &mD3dSceneSrv)) ||
            FAILED(mDevice->CreateTexture2D(&uiDesc, nullptr, &mD3dUiTex)) ||
            FAILED(mDevice->CreateShaderResourceView(mD3dUiTex.Get(), nullptr, &mD3dUiSrv)))
        {
            LogWarn("WGL_NV_DX_interop2: Failed to create D3D11 textures.");
            return false;
        }

        if (!mWglInteropDevice)
        {
            mWglInteropDevice = gl.wglDXOpenDeviceNV(mDevice.Get());
            if (!mWglInteropDevice)
            {
                LogWarn("wglDXOpenDeviceNV failed (err=%lu).", GetLastError());
                return false;
            }
        }

        gl.glGenTextures(1, &mGlInteropSceneTex);
        gl.glGenTextures(1, &mGlInteropUiTex);

        mWglSceneObj = gl.wglDXRegisterObjectNV(mWglInteropDevice, mD3dSceneTex.Get(), mGlInteropSceneTex, GL_TEXTURE_2D, WGL_ACCESS_WRITE_DISCARD_NV);
        mWglUiObj = gl.wglDXRegisterObjectNV(mWglInteropDevice, mD3dUiTex.Get(), mGlInteropUiTex, GL_TEXTURE_2D, WGL_ACCESS_WRITE_DISCARD_NV);
        if (!mWglSceneObj || !mWglUiObj)
        {
            // Retry with WGL_ACCESS_READ_WRITE_NV (some AMD/Intel drivers prefer READ_WRITE over WRITE_DISCARD)
            if (mWglSceneObj) { gl.wglDXUnregisterObjectNV(mWglInteropDevice, mWglSceneObj); mWglSceneObj = nullptr; }
            if (mWglUiObj) { gl.wglDXUnregisterObjectNV(mWglInteropDevice, mWglUiObj); mWglUiObj = nullptr; }
            mWglSceneObj = gl.wglDXRegisterObjectNV(mWglInteropDevice, mD3dSceneTex.Get(), mGlInteropSceneTex, GL_TEXTURE_2D, WGL_ACCESS_READ_WRITE_NV);
            mWglUiObj = gl.wglDXRegisterObjectNV(mWglInteropDevice, mD3dUiTex.Get(), mGlInteropUiTex, GL_TEXTURE_2D, WGL_ACCESS_READ_WRITE_NV);
        }

        if (!mWglSceneObj || !mWglUiObj)
        {
            LogWarn("wglDXRegisterObjectNV failed (err=%lu).", GetLastError());
            DestroyTransferResources(&gl);
            return false;
        }

        // Validate FBO completeness while locked
        HANDLE objs[2] = { mWglSceneObj, mWglUiObj };
        if (!gl.wglDXLockObjectsNV(mWglInteropDevice, 2, objs))
        {
            LogWarn("wglDXLockObjectsNV validation failed (err=%lu).", GetLastError());
            DestroyTransferResources(&gl);
            return false;
        }

        GLint prevDrawFbo = 0;
        gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFbo);

        gl.glGenFramebuffers(1, &mGlInteropSceneFbo);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mGlInteropSceneFbo);
        gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mGlInteropSceneTex, 0);
        GLenum statusScene = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);

        gl.glGenFramebuffers(1, &mGlInteropUiFbo);
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mGlInteropUiFbo);
        gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mGlInteropUiTex, 0);
        GLenum statusUi = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);

        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFbo));
        gl.wglDXUnlockObjectsNV(mWglInteropDevice, 2, objs);

        if (statusScene != GL_FRAMEBUFFER_COMPLETE || statusUi != GL_FRAMEBUFFER_COMPLETE)
        {
            LogWarn("WGL_NV_DX_interop2 FBO incomplete (scene=0x%X, ui=0x%X).", statusScene, statusUi);
            DestroyTransferResources(&gl);
            return false;
        }

        mBackend = ActiveTransferBackend::WglInterop;
        LogInfo("Initialized transfer backend: %s (%dx%d)", BackendName(), width, height);
        return true;
    }

    bool HdrPresenter::InitExtMemoryTransfer(int width, int height, const GlProcs& gl)
    {
        if (!gl.glCreateMemoryObjectsEXT || !gl.glDeleteMemoryObjectsEXT ||
            !gl.glImportMemoryWin32HandleEXT || !gl.glTexStorageMem2DEXT)
        {
            LogInfo("GL_EXT_memory_object_win32 functions unavailable on this GL driver.");
            return false;
        }

        D3D11_TEXTURE2D_DESC sceneDesc{};
        sceneDesc.Width = static_cast<UINT>(width);
        sceneDesc.Height = static_cast<UINT>(height);
        sceneDesc.MipLevels = 1;
        sceneDesc.ArraySize = 1;
        sceneDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        sceneDesc.SampleDesc.Count = 1;
        sceneDesc.Usage = D3D11_USAGE_DEFAULT;
        sceneDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        sceneDesc.MiscFlags = D3D11_RESOURCE_MISC_SHARED;

        D3D11_TEXTURE2D_DESC uiDesc = sceneDesc;
        uiDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

        HRESULT hr1 = mDevice->CreateTexture2D(&sceneDesc, nullptr, &mD3dSceneTex);
        HRESULT hr2 = SUCCEEDED(hr1) ? mDevice->CreateShaderResourceView(mD3dSceneTex.Get(), nullptr, &mD3dSceneSrv) : hr1;
        HRESULT hr3 = SUCCEEDED(hr2) ? mDevice->CreateTexture2D(&uiDesc, nullptr, &mD3dUiTex) : hr2;
        HRESULT hr4 = SUCCEEDED(hr3) ? mDevice->CreateShaderResourceView(mD3dUiTex.Get(), nullptr, &mD3dUiSrv) : hr3;
        if (FAILED(hr4))
        {
            LogWarn("GL_EXT_memory_object_win32: CreateTexture2D/SRV failed (0x%08X).", static_cast<unsigned>(hr4));
            DestroyTransferResources(&gl);
            return false;
        }

        Microsoft::WRL::ComPtr<IDXGIResource> resScene, resUi;
        HANDLE kmtScene = nullptr, kmtUi = nullptr;
        if (FAILED(mD3dSceneTex.As(&resScene)) || FAILED(mD3dUiTex.As(&resUi)) ||
            FAILED(resScene->GetSharedHandle(&kmtScene)) || FAILED(resUi->GetSharedHandle(&kmtUi)) ||
            !kmtScene || !kmtUi)
        {
            LogWarn("GL_EXT_memory_object_win32: GetSharedHandle failed.");
            DestroyTransferResources(&gl);
            return false;
        }

        while (gl.glGetError && gl.glGetError() != GL_NO_ERROR) {}

        auto importTex = [&](HANDLE sharedHandle, GLenum internalFmt, GLuint64 approxSize, GLuint& memObj, GLuint& texObj, GLuint& fboObj) -> bool {
            gl.glCreateMemoryObjectsEXT(1, &memObj);
            if (gl.glMemoryObjectParameterivEXT)
            {
                GLint dedicated = GL_TRUE;
                gl.glMemoryObjectParameterivEXT(memObj, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);
            }
            gl.glImportMemoryWin32HandleEXT(memObj, approxSize, GL_HANDLE_TYPE_D3D11_IMAGE_KMT_EXT, sharedHandle);
            GLenum err = gl.glGetError();
            if (err != GL_NO_ERROR)
            {
                LogWarn("glImportMemoryWin32HandleEXT failed: GL error 0x%X", err);
                return false;
            }

            GLint prevTex = 0;
            gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
            gl.glGenTextures(1, &texObj);
            gl.glBindTexture(GL_TEXTURE_2D, texObj);
            gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_TILING_EXT, GL_OPTIMAL_TILING_EXT);
            gl.glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, internalFmt, width, height, memObj, 0);
            gl.glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTex));
            err = gl.glGetError();
            if (err != GL_NO_ERROR)
            {
                LogWarn("glTexStorageMem2DEXT failed: GL error 0x%X", err);
                return false;
            }

            GLint prevFbo = 0;
            gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
            gl.glGenFramebuffers(1, &fboObj);
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fboObj);
            gl.glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texObj, 0);
            GLenum status = gl.glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
            return status == GL_FRAMEBUFFER_COMPLETE;
        };

        // For dedicated D3D11 image handles, pass size = 0 per EXT_memory_object_win32 (driver queries exact tiled allocation size)
        if (!importTex(kmtScene, GL_RGBA16F, 0, mGlExtSceneMem, mGlInteropSceneTex, mGlInteropSceneFbo) ||
            !importTex(kmtUi, GL_RGBA8, 0, mGlExtUiMem, mGlInteropUiTex, mGlInteropUiFbo))
        {
            LogWarn("GL_EXT_memory_object_win32 import failed.");
            DestroyTransferResources(&gl);
            return false;
        }

        mBackend = ActiveTransferBackend::ExtMemory;
        LogInfo("Initialized transfer backend: %s (%dx%d)", BackendName(), width, height);
        return true;
    }

    bool HdrPresenter::InitPboTransfer(int width, int height, const GlProcs& gl)
    {
        if (!gl.glGenBuffers || !gl.glBindBuffer || !gl.glBufferData || !gl.glMapBuffer || !gl.glUnmapBuffer)
        {
            LogError("OpenGL PBO functions unavailable!");
            return false;
        }

        D3D11_TEXTURE2D_DESC sceneDesc{};
        sceneDesc.Width = static_cast<UINT>(width);
        sceneDesc.Height = static_cast<UINT>(height);
        sceneDesc.MipLevels = 1;
        sceneDesc.ArraySize = 1;
        sceneDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
        sceneDesc.SampleDesc.Count = 1;
        sceneDesc.Usage = D3D11_USAGE_DYNAMIC;
        sceneDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        sceneDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

        D3D11_TEXTURE2D_DESC uiDesc = sceneDesc;
        uiDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

        if (FAILED(mDevice->CreateTexture2D(&sceneDesc, nullptr, &mD3dSceneTex)) ||
            FAILED(mDevice->CreateShaderResourceView(mD3dSceneTex.Get(), nullptr, &mD3dSceneSrv)) ||
            FAILED(mDevice->CreateTexture2D(&uiDesc, nullptr, &mD3dUiTex)) ||
            FAILED(mDevice->CreateShaderResourceView(mD3dUiTex.Get(), nullptr, &mD3dUiSrv)))
        {
            DestroyTransferResources(&gl);
            return false;
        }

        GLint prevPbo = 0;
        gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPbo);

        gl.glGenBuffers(2, mScenePbos);
        gl.glGenBuffers(2, mUiPbos);

        const GLsizeiptr sceneSize = static_cast<GLsizeiptr>(width) * static_cast<GLsizeiptr>(height) * 8;
        const GLsizeiptr uiSize = static_cast<GLsizeiptr>(width) * static_cast<GLsizeiptr>(height) * 4;
        for (int i = 0; i < 2; ++i)
        {
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mScenePbos[i]);
            gl.glBufferData(GL_PIXEL_PACK_BUFFER, sceneSize, nullptr, GL_STREAM_READ);
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mUiPbos[i]);
            gl.glBufferData(GL_PIXEL_PACK_BUFFER, uiSize, nullptr, GL_STREAM_READ);
        }
        gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(prevPbo));

        mPboIndex = 0;
        mPboPrimed = false;
        mBackend = ActiveTransferBackend::Pbo;
        LogInfo("Initialized transfer backend: %s (%dx%d)", BackendName(), width, height);
        return true;
    }

    bool HdrPresenter::CreateTransferResources(int width, int height, const GlProcs& gl, const Config& cfg)
    {
        DestroyTransferResources(&gl);

        if (cfg.transferMode == TransferMode::WglInterop)
            return InitWglInteropTransfer(width, height, gl);
        if (cfg.transferMode == TransferMode::ExtMemory)
            return InitExtMemoryTransfer(width, height, gl);
        if (cfg.transferMode == TransferMode::Pbo)
            return InitPboTransfer(width, height, gl);

        // Auto: Tier 1 -> Tier 2 -> Tier 3
        if (InitWglInteropTransfer(width, height, gl))
            return true;
        if (InitExtMemoryTransfer(width, height, gl))
            return true;
        return InitPboTransfer(width, height, gl);
    }

    void HdrPresenter::DestroyTransferResources(const GlProcs* gl)
    {
        if (gl)
        {
            if (mWglInteropDevice)
            {
                if (mWglSceneObj) { gl->wglDXUnregisterObjectNV(mWglInteropDevice, mWglSceneObj); mWglSceneObj = nullptr; }
                if (mWglUiObj) { gl->wglDXUnregisterObjectNV(mWglInteropDevice, mWglUiObj); mWglUiObj = nullptr; }
            }
            if (mGlInteropSceneFbo) { gl->glDeleteFramebuffers(1, &mGlInteropSceneFbo); mGlInteropSceneFbo = 0; }
            if (mGlInteropUiFbo) { gl->glDeleteFramebuffers(1, &mGlInteropUiFbo); mGlInteropUiFbo = 0; }
            if (mGlInteropSceneTex) { gl->glDeleteTextures(1, &mGlInteropSceneTex); mGlInteropSceneTex = 0; }
            if (mGlInteropUiTex) { gl->glDeleteTextures(1, &mGlInteropUiTex); mGlInteropUiTex = 0; }
            if (mGlExtSceneMem && gl->glDeleteMemoryObjectsEXT) { gl->glDeleteMemoryObjectsEXT(1, &mGlExtSceneMem); mGlExtSceneMem = 0; }
            if (mGlExtUiMem && gl->glDeleteMemoryObjectsEXT) { gl->glDeleteMemoryObjectsEXT(1, &mGlExtUiMem); mGlExtUiMem = 0; }
            if (mScenePbos[0] && gl->glDeleteBuffers) { gl->glDeleteBuffers(2, mScenePbos); mScenePbos[0] = mScenePbos[1] = 0; }
            if (mUiPbos[0] && gl->glDeleteBuffers) { gl->glDeleteBuffers(2, mUiPbos); mUiPbos[0] = mUiPbos[1] = 0; }
        }
        else
        {
            mWglSceneObj = mWglUiObj = nullptr;
            mGlInteropSceneFbo = mGlInteropUiFbo = 0;
            mGlInteropSceneTex = mGlInteropUiTex = 0;
            mGlExtSceneMem = mGlExtUiMem = 0;
            mScenePbos[0] = mScenePbos[1] = mUiPbos[0] = mUiPbos[1] = 0;
        }

        mD3dSceneSrv.Reset();
        mD3dSceneTex.Reset();
        mD3dUiSrv.Reset();
        mD3dUiTex.Reset();
        mBackend = ActiveTransferBackend::None;
    }

    bool HdrPresenter::Initialize(HWND targetHwnd, int width, int height, const GlProcs& gl, const Config& cfg)
    {
        if (width <= 0 || height <= 0 || !targetHwnd)
            return false;

        mTargetHwnd = targetHwnd;
        mWidth = width;
        mHeight = height;

        if (!CreateD3DDeviceMatchingGL(gl))
            return false;
        if (!CreatePipelineObjects())
            return false;
        if (!CreateSwapChainAndSurface(targetHwnd, width, height, cfg))
            return false;
        if (!CreateTransferResources(width, height, gl, cfg))
            return false;

        mVisible = true;
        mInitialized = true;
        return true;
    }

    bool HdrPresenter::Resize(int width, int height, const GlProcs& gl, const Config& cfg)
    {
        if (!mInitialized || width <= 0 || height <= 0)
            return false;

        // If OutputMode changed on config reload, recreate swapchain cleanly
        if (cfg.outputMode != mSwapChainOutputMode)
        {
            HWND hwnd = mTargetHwnd;
            Shutdown(&gl);
            return Initialize(hwnd, width, height, gl, cfg);
        }

        if (width == mWidth && height == mHeight)
            return true;

        LogInfo("Resizing HDR presenter: %dx%d -> %dx%d", mWidth, mHeight, width, height);

        if (mOverlayHwnd)
        {
            SetWindowPos(mOverlayHwnd, HWND_TOP, 0, 0, width, height, SWP_NOACTIVATE | SWP_NOZORDER);
        }

        mContext->OMSetRenderTargets(0, nullptr, nullptr);
        mBackBufferRtv.Reset();

        UINT flags = 0;
        if (!mUseDirectComposition && cfg.allowTearing && mAllowTearingSupported)
            flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

        HRESULT hr = mSwapChain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height), DXGI_FORMAT_UNKNOWN, flags);
        if (FAILED(hr))
        {
            LogError("SwapChain::ResizeBuffers failed: 0x%08X", static_cast<unsigned>(hr));
            return false;
        }

        Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuf;
        hr = mSwapChain->GetBuffer(0, IID_PPV_ARGS(&backBuf));
        if (FAILED(hr)) return false;
        hr = mDevice->CreateRenderTargetView(backBuf.Get(), nullptr, &mBackBufferRtv);
        if (FAILED(hr)) return false;

        mWidth = width;
        mHeight = height;
        return CreateTransferResources(width, height, gl, cfg);
    }

    void HdrPresenter::SetVisible(bool visible)
    {
        if (!mInitialized || mVisible == visible)
            return;
        mVisible = visible;
        if (mUseDirectComposition && mDcompDevice)
        {
            if (visible)
            {
                if (!mDcompTarget && mTargetHwnd)
                    mDcompDevice->CreateTargetForHwnd(mTargetHwnd, TRUE, &mDcompTarget);
                if (mDcompTarget && mDcompVisual)
                    mDcompTarget->SetRoot(mDcompVisual.Get());
                mDcompDevice->Commit();
            }
            else
            {
                if (mDcompTarget)
                {
                    mDcompTarget->SetRoot(nullptr);
                    mDcompDevice->Commit();
                    mDcompTarget.Reset();
                }
            }
        }
        else if (mOverlayHwnd)
        {
            ShowWindow(mOverlayHwnd, visible ? SW_SHOWNA : SW_HIDE);
        }
    }

    bool HdrPresenter::TransferFrame(const GlProcs& gl, GLuint sceneFbo, GLuint uiFbo, bool hasUiOverlay, bool uploadUiOverlay)
    {
        // Save GL FBO/scissor state we touch
        GLint prevReadFbo = 0, prevDrawFbo = 0;
        gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevReadFbo);
        gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDrawFbo);
        const GLboolean scissorWasEnabled = gl.glIsEnabled(GL_SCISSOR_TEST);
        if (scissorWasEnabled)
            gl.glDisable(GL_SCISSOR_TEST);

        bool ok = false;

        if (mBackend == ActiveTransferBackend::WglInterop)
        {
            HANDLE objs[2] = { mWglSceneObj, mWglUiObj };
            int count = hasUiOverlay ? 2 : 1;
            if (gl.wglDXLockObjectsNV(mWglInteropDevice, count, objs))
            {
                gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mGlInteropSceneFbo);
                gl.glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);

                if (hasUiOverlay)
                {
                    gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, uiFbo);
                    gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mGlInteropUiFbo);
                    gl.glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                }

                gl.wglDXUnlockObjectsNV(mWglInteropDevice, count, objs);
                ok = true;
            }
            else
            {
                LogWarn("wglDXLockObjectsNV failed during frame transfer.");
            }
        }
        else if (mBackend == ActiveTransferBackend::ExtMemory)
        {
            gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
            gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mGlInteropSceneFbo);
            gl.glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);

            if (hasUiOverlay)
            {
                gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, uiFbo);
                gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mGlInteropUiFbo);
                gl.glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }
            gl.glFinish();
            ok = true;
        }
        else if (mBackend == ActiveTransferBackend::Pbo)
        {
            GLint prevPbo = 0;
            gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPbo);

            int writeIdx = mPboIndex;
            int readIdx = mPboPrimed ? (1 - mPboIndex) : mPboIndex;

            // Async readback current frame into writeIdx
            gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mScenePbos[writeIdx]);
            gl.glReadPixels(0, 0, mWidth, mHeight, GL_RGBA, GL_HALF_FLOAT, nullptr);

            if (hasUiOverlay)
            {
                gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, uiFbo);
                gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mUiPbos[writeIdx]);
                gl.glReadPixels(0, 0, mWidth, mHeight, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            }

            // Upload readIdx to D3D11 dynamic texture
            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mScenePbos[readIdx]);
            if (void* src = gl.glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY))
            {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                if (SUCCEEDED(mContext->Map(mD3dSceneTex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                {
                    const size_t rowBytes = static_cast<size_t>(mWidth) * 8;
                    const uint8_t* srcBytes = static_cast<const uint8_t*>(src);
                    uint8_t* dstBytes = static_cast<uint8_t*>(mapped.pData);
                    for (int y = 0; y < mHeight; ++y)
                        std::memcpy(dstBytes + y * mapped.RowPitch, srcBytes + y * rowBytes, rowBytes);
                    mContext->Unmap(mD3dSceneTex.Get(), 0);
                }
                gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            }

            if (uploadUiOverlay)
            {
                gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, mUiPbos[readIdx]);
                if (void* src = gl.glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY))
                {
                    D3D11_MAPPED_SUBRESOURCE mapped{};
                    if (SUCCEEDED(mContext->Map(mD3dUiTex.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                    {
                        const size_t rowBytes = static_cast<size_t>(mWidth) * 4;
                        const uint8_t* srcBytes = static_cast<const uint8_t*>(src);
                        uint8_t* dstBytes = static_cast<uint8_t*>(mapped.pData);
                        for (int y = 0; y < mHeight; ++y)
                            std::memcpy(dstBytes + y * mapped.RowPitch, srcBytes + y * rowBytes, rowBytes);
                        mContext->Unmap(mD3dUiTex.Get(), 0);
                    }
                    gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
                }
            }

            gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, static_cast<GLuint>(prevPbo));
            mPboIndex = 1 - mPboIndex;
            mPboPrimed = true;
            ok = true;
        }

        if (scissorWasEnabled)
            gl.glEnable(GL_SCISSOR_TEST);
        gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prevReadFbo));
        gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(prevDrawFbo));
        return ok;
    }

    bool HdrPresenter::RenderAndPresentD3D(bool sceneIsLinearHdr, bool hasUiOverlay, int syncInterval, const Config& cfg, bool uiColorKeyBlack)
    {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(mContext->Map(mConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            CompositeConstants cb{};
            cb.uiPaperWhiteScale = cfg.uiPaperWhiteNits / 80.0f;
            cb.fallbackSdrScale = cfg.fallbackSdrPaperWhiteNits / 80.0f;
            cb.sceneIsLinearHdr = sceneIsLinearHdr ? 1u : 0u;
            cb.hasUiOverlay = hasUiOverlay ? 1u : 0u;
            cb.outputMode = (cfg.outputMode == OutputMode::HDR10) ? 1u : 0u;
            cb.uiColorKeyBlack = uiColorKeyBlack ? 1u : 0u;
            std::memcpy(mapped.pData, &cb, sizeof(cb));
            mContext->Unmap(mConstantBuffer.Get(), 0);
        }

        D3D11_VIEWPORT vp{};
        vp.Width = static_cast<float>(mWidth);
        vp.Height = static_cast<float>(mHeight);
        vp.MaxDepth = 1.0f;

        ID3D11RenderTargetView* rtv = mBackBufferRtv.Get();
        mContext->OMSetRenderTargets(1, &rtv, nullptr);
        mContext->RSSetViewports(1, &vp);
        mContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        mContext->IASetInputLayout(nullptr);
        mContext->VSSetShader(mVs.Get(), nullptr, 0);
        mContext->PSSetShader(mPs.Get(), nullptr, 0);

        ID3D11Buffer* cbs[] = { mConstantBuffer.Get() };
        mContext->PSSetConstantBuffers(0, 1, cbs);
        ID3D11SamplerState* samps[] = { mSampler.Get() };
        mContext->PSSetSamplers(0, 1, samps);
        ID3D11ShaderResourceView* srvs[] = { mD3dSceneSrv.Get(), mD3dUiSrv.Get() };
        mContext->PSSetShaderResources(0, 2, srvs);

        mContext->Draw(3, 0);

        ID3D11ShaderResourceView* nullSrvs[] = { nullptr, nullptr };
        mContext->PSSetShaderResources(0, 2, nullSrvs);

        UINT presentInterval = (syncInterval > 0) ? 1u : 0u;
        UINT presentFlags = 0;
        if (!mUseDirectComposition && presentInterval == 0 && cfg.allowTearing && mAllowTearingSupported)
            presentFlags |= DXGI_PRESENT_ALLOW_TEARING;

        HRESULT hr = mSwapChain->Present(presentInterval, presentFlags);
        if (FAILED(hr) && hr != DXGI_STATUS_OCCLUDED)
        {
            LogWarn("SwapChain::Present failed: 0x%08X", static_cast<unsigned>(hr));
            return false;
        }
        return true;
    }

    bool HdrPresenter::Present(
        const GlProcs& gl,
        GLuint sceneFbo,
        GLuint uiFbo,
        bool sceneIsLinearHdr,
        bool hasUiOverlay,
        int syncInterval,
        const Config& cfg,
        bool uiColorKeyBlack)
    {
        if (!mInitialized)
            return false;

        // With the PBO backend the pixels on screen are the previous frame's, so composite them with its flags.
        const bool lagged = (mBackend == ActiveTransferBackend::Pbo && mPboPrimed);
        const bool shownSceneIsLinearHdr = lagged ? mPboPrevSceneIsLinearHdr : sceneIsLinearHdr;
        const bool shownHasUiOverlay = lagged ? mPboPrevHasUiOverlay : hasUiOverlay;
        const bool shownUiColorKeyBlack = lagged ? mPboPrevUiColorKeyBlack : uiColorKeyBlack;
        mPboPrevSceneIsLinearHdr = sceneIsLinearHdr;
        mPboPrevHasUiOverlay = hasUiOverlay;
        mPboPrevUiColorKeyBlack = uiColorKeyBlack;

        if (!TransferFrame(gl, sceneFbo, uiFbo, hasUiOverlay, shownHasUiOverlay))
            return false;

        return RenderAndPresentD3D(shownSceneIsLinearHdr, shownHasUiOverlay, syncInterval, cfg, shownUiColorKeyBlack);
    }

    void HdrPresenter::Shutdown(const GlProcs* gl)
    {
        if (!mInitialized && !mDevice && !mOverlayHwnd)
            return;

        DestroyTransferResources(gl);

        if (gl && mWglInteropDevice)
        {
            gl->wglDXCloseDeviceNV(mWglInteropDevice);
            mWglInteropDevice = nullptr;
        }
        else
        {
            mWglInteropDevice = nullptr;
        }

        if (mDcompTarget)
        {
            mDcompTarget->SetRoot(nullptr);
            if (mDcompDevice) mDcompDevice->Commit();
        }
        mDcompVisual.Reset();
        mDcompTarget.Reset();
        mDcompDevice.Reset();

        mBackBufferRtv.Reset();
        mSwapChain.Reset();
        mConstantBuffer.Reset();
        mSampler.Reset();
        mPs.Reset();
        mVs.Reset();
        mContext.Reset();
        mDevice.Reset();
        mAdapter.Reset();
        mDxgiFactory.Reset();

        if (mOverlayHwnd)
        {
            DestroyWindow(mOverlayHwnd);
            mOverlayHwnd = nullptr;
        }

        mTargetHwnd = nullptr;
        mWidth = 0;
        mHeight = 0;
        mInitialized = false;
    }
}
