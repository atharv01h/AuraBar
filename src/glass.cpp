#include "glass.h"
#include "devices.h"
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <dwrite.h>
#include <wincodec.h>
#include <DispatcherQueue.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <windows.graphics.h>
#include <windows.graphics.effects.interop.h>
#include <windows.graphics.interop.h>
#include <windows.ui.composition.desktop.h>
#include <windows.ui.composition.interop.h>
#include <algorithm>
#include <cmath>
#include <vector>

double colorLuminance(unsigned c)
{
    auto ch = [](unsigned a) {
        double v = (a & 255) / 255.0;
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * ch(c >> 16) + 0.7152 * ch(c >> 8) + 0.0722 * ch(c);
}

double contrastRatio(unsigned a, unsigned b)
{
    double la = colorLuminance(a), lb = colorLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

int recommendProfile()
{
    if (GetSystemMetrics(SM_REMOTESESSION))
        return 1;
    SYSTEM_POWER_STATUS ps{};
    if (GetSystemPowerStatus(&ps) && ps.SystemStatusFlag != 0)
        return 0;

    MEMORYSTATUSEX mem{sizeof(mem)};
    double ramGiB = GlobalMemoryStatusEx(&mem) ? double(mem.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0) : 8.0;

    SIZE_T bestVram = 0;
    ComPtr<IDXGIFactory1> fac;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&fac))))
    {
        ComPtr<IDXGIAdapter1> adp;
        for (UINT i = 0; fac->EnumAdapters1(i, &adp) != DXGI_ERROR_NOT_FOUND; ++i)
        {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adp->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
                bestVram = std::max(bestVram, desc.DedicatedVideoMemory);
            adp.Reset();
        }
    }
    double vramGiB = double(bestVram) / (1024.0 * 1024.0 * 1024.0);
    if (ramGiB < 5.0 || vramGiB < 0.25)
        return 0; // Efficiency
    if (ramGiB >= 12.0 && vramGiB >= 3.0)
        return 3; // Ultra Premium
    return 2;     // Balanced (ideal for 8 GB + Ryzen 5 4600H + GTX 1650)
}

namespace
{
namespace WUC = winrt::Windows::UI::Composition;
namespace WUCD = winrt::Windows::UI::Composition::Desktop;
namespace WGE = winrt::Windows::Graphics::Effects;
namespace WGD = winrt::Windows::Graphics::DirectX;
namespace WF = winrt::Windows::Foundation;
namespace ABI_WGE = ABI::Windows::Graphics::Effects;
namespace ABI_WUC = ABI::Windows::UI::Composition;
namespace ABI_WUCD = ABI::Windows::UI::Composition::Desktop;

class BlurInteropEffect
    : public winrt::implements<BlurInteropEffect, WGE::IGraphicsEffect, WGE::IGraphicsEffectSource,
                               ABI_WGE::IGraphicsEffectD2D1Interop>
{
    winrt::hstring name_{L"Blur"};
    WGE::IGraphicsEffectSource src_{nullptr};
    float dev_ = 20.0f;

  public:
    BlurInteropEffect(WGE::IGraphicsEffectSource src, float dev) : src_(std::move(src)), dev_(dev) {}
    winrt::hstring Name() const { return name_; }
    void Name(winrt::hstring const& v) { name_ = v; }

    IFACEMETHODIMP GetEffectId(GUID* id) noexcept override
    {
        *id = CLSID_D2D1GaussianBlur;
        return S_OK;
    }
    IFACEMETHODIMP GetNamedPropertyMapping(LPCWSTR name, UINT* index,
                                           ABI_WGE::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override
    {
        if (!name || !index || !mapping)
            return E_POINTER;
        if (_wcsicmp(name, L"BlurAmount") == 0 || _wcsicmp(name, L"StandardDeviation") == 0)
        {
            *index = D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION;
            *mapping = ABI_WGE::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
            return S_OK;
        }
        return E_INVALIDARG;
    }
    IFACEMETHODIMP GetPropertyCount(UINT* count) noexcept override
    {
        *count = 3;
        return S_OK;
    }
    IFACEMETHODIMP GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override
    {
        try
        {
            if (index == 0)
                *value = WF::PropertyValue::CreateSingle(dev_).as<ABI::Windows::Foundation::IPropertyValue>().detach();
            else if (index == 1)
                *value = WF::PropertyValue::CreateUInt32(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED)
                             .as<ABI::Windows::Foundation::IPropertyValue>()
                             .detach();
            else if (index == 2)
                *value = WF::PropertyValue::CreateUInt32(D2D1_BORDER_MODE_HARD)
                             .as<ABI::Windows::Foundation::IPropertyValue>()
                             .detach();
            else
                return E_INVALIDARG;
            return S_OK;
        }
        catch (...)
        {
            return winrt::to_hresult();
        }
    }
    IFACEMETHODIMP GetSourceCount(UINT* count) noexcept override
    {
        *count = 1;
        return S_OK;
    }
    IFACEMETHODIMP GetSource(UINT index, ABI_WGE::IGraphicsEffectSource** source) noexcept override
    {
        if (!source)
            return E_POINTER;
        if (index != 0 || !src_)
            return E_INVALIDARG;
        auto abi = src_.as<ABI_WGE::IGraphicsEffectSource>();
        *source = abi.detach();
        return S_OK;
    }
};

class SaturationInteropEffect
    : public winrt::implements<SaturationInteropEffect, WGE::IGraphicsEffect, WGE::IGraphicsEffectSource,
                               ABI_WGE::IGraphicsEffectD2D1Interop>
{
    winrt::hstring name_{L"Sat"};
    WGE::IGraphicsEffectSource src_{nullptr};
    float sat_ = 1.32f;

  public:
    SaturationInteropEffect(WGE::IGraphicsEffectSource src, float sat) : src_(std::move(src)), sat_(sat) {}
    winrt::hstring Name() const { return name_; }
    void Name(winrt::hstring const& v) { name_ = v; }

    IFACEMETHODIMP GetEffectId(GUID* id) noexcept override
    {
        *id = CLSID_D2D1Saturation;
        return S_OK;
    }
    IFACEMETHODIMP GetNamedPropertyMapping(LPCWSTR name, UINT* index,
                                           ABI_WGE::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override
    {
        if (!name || !index || !mapping)
            return E_POINTER;
        if (_wcsicmp(name, L"Saturation") == 0)
        {
            *index = D2D1_SATURATION_PROP_SATURATION;
            *mapping = ABI_WGE::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
            return S_OK;
        }
        return E_INVALIDARG;
    }
    IFACEMETHODIMP GetPropertyCount(UINT* count) noexcept override
    {
        *count = 1;
        return S_OK;
    }
    IFACEMETHODIMP GetProperty(UINT index, ABI::Windows::Foundation::IPropertyValue** value) noexcept override
    {
        try
        {
            if (index != 0)
                return E_INVALIDARG;
            *value = WF::PropertyValue::CreateSingle(sat_).as<ABI::Windows::Foundation::IPropertyValue>().detach();
            return S_OK;
        }
        catch (...)
        {
            return winrt::to_hresult();
        }
    }
    IFACEMETHODIMP GetSourceCount(UINT* count) noexcept override
    {
        *count = 1;
        return S_OK;
    }
    IFACEMETHODIMP GetSource(UINT index, ABI_WGE::IGraphicsEffectSource** source) noexcept override
    {
        if (!source)
            return E_POINTER;
        if (index != 0 || !src_)
            return E_INVALIDARG;
        auto abi = src_.as<ABI_WGE::IGraphicsEffectSource>();
        *source = abi.detach();
        return S_OK;
    }
};

struct HostSurface
{
    WUCD::DesktopWindowTarget target{nullptr};
    WUC::ContainerVisual root{nullptr};
    WUC::CompositionRoundedRectangleGeometry clipGeo{nullptr};
    WUC::CompositionPathGeometry pathGeo{nullptr};
    WUC::CompositionGeometricClip clip{nullptr};
    WUC::SpriteVisual backdropVis{nullptr};
    WUC::SpriteVisual contentVis{nullptr};
    WUC::CompositionEffectBrush backdropBrush{nullptr};
    WUC::CompositionDrawingSurface surface{nullptr};
    ComPtr<ABI_WUC::ICompositionDrawingSurfaceInterop> surfaceInterop;
    ComPtr<ID2D1Bitmap> cachedRefract;
    ComPtr<ID2D1PathGeometry> cachedShapeGeo;
    RECT cachedGeoRect{};
    int cachedGeoRadius = -1;
    GlassShape cachedGeoShape = GlassShape::Rounded;
    RECT cachedScreenRect{};
    float cachedRefraction = -1.0f, cachedBlur = -1.0f;
    wstring cachedWpPath;
    int width = 0, height = 0, radius = -1;
    GlassShape shape = GlassShape::Rounded;
    RECT clipRect{};
    bool hasCustomClip = false;
    bool clipBackdropOnly = false;
    bool liveBackdrop = false;
    bool activeDraw = false;

    void closeAll()
    {
        cachedRefract.Reset();
        cachedShapeGeo.Reset();
        surfaceInterop.Reset();
        auto closeObj = [](auto& obj) {
            if (obj)
            {
                try
                {
                    obj.Close();
                }
                catch (...)
                {
                }
                obj = nullptr;
            }
        };
        if (target)
        {
            try
            {
                target.Root(nullptr);
            }
            catch (...)
            {
            }
        }
        closeObj(contentVis);
        closeObj(backdropVis);
        closeObj(backdropBrush);
        closeObj(surface);
        closeObj(clip);
        closeObj(pathGeo);
        closeObj(clipGeo);
        closeObj(root);
        closeObj(target);
    }
};

class D2DPathSource
    : public winrt::implements<D2DPathSource, winrt::Windows::Graphics::IGeometrySource2D,
                               ABI::Windows::Graphics::IGeometrySource2DInterop>
{
    ComPtr<ID2D1PathGeometry> geo_;

  public:
    explicit D2DPathSource(ComPtr<ID2D1PathGeometry> g) : geo_(std::move(g)) {}
    IFACEMETHODIMP GetGeometry(ID2D1Geometry** value) noexcept override
    {
        if (!value)
            return E_POINTER;
        *value = geo_.Get();
        if (*value)
            (*value)->AddRef();
        return geo_ ? S_OK : E_FAIL;
    }
    IFACEMETHODIMP TryGetGeometryUsingFactory(ID2D1Factory*, ID2D1Geometry** value) noexcept override
    {
        return GetGeometry(value);
    }
};

// Creates exact tangent-continuous geometry for capsules and MacBook-style top-edge curved notch silhouettes.
ComPtr<ID2D1PathGeometry> createSignaturePathRect(ID2D1Factory* fac, float x0, float y0, float fw, float fh,
                                                  float fr, GlassShape shape)
{
    ComPtr<ID2D1PathGeometry> geo;
    if (!fac || fw < 2.0f || fh < 2.0f || FAILED(fac->CreatePathGeometry(&geo)))
        return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink)))
        return nullptr;

    constexpr float kKappa = 0.55228475f;
    float x1 = x0 + fw, y1 = y0 + fh;

    if (shape == GlassShape::SculptedNotch)
    {
        // Tangent-continuous top-edge notch: concave circular ear fillets flowing into smooth bottom corners.
        float ear = std::clamp(fh * 0.24f, 8.0f, 13.0f);
        float bx0 = x0 + ear, bx1 = x1 - ear;
        float bw = std::max(4.0f, bx1 - bx0);
        float r = std::clamp(fr, 6.0f, std::min(bw * 0.45f, fh * 0.72f));
        float ke = ear * kKappa;
        float kr = r * kKappa;

        sink->BeginFigure({x0, y0}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({x1, y0});
        sink->AddBezier({{x1 - ke, y0}, {bx1, y0 + ear - ke}, {bx1, y0 + ear}});
        sink->AddLine({bx1, y1 - r});
        sink->AddBezier({{bx1, y1 - r + kr}, {bx1 - r + kr, y1}, {bx1 - r, y1}});
        sink->AddLine({bx0 + r, y1});
        sink->AddBezier({{bx0 + r - kr, y1}, {bx0, y1 - r + kr}, {bx0, y1 - r}});
        sink->AddLine({bx0, y0 + ear});
        sink->AddBezier({{bx0, y0 + ear - ke}, {x0 + ke, y0}, {x0, y0}});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    else
    {
        float r = std::clamp(fr, 0.0f, std::min(fw, fh) * 0.5f);
        if (r <= 0.5f)
        {
            sink->BeginFigure({x0, y0}, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine({x1, y0});
            sink->AddLine({x1, y1});
            sink->AddLine({x0, y1});
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        else
        {
            float k = r * kKappa;
            sink->BeginFigure({x0 + r, y0}, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine({x1 - r, y0});
            sink->AddBezier({{x1 - r + k, y0}, {x1, y0 + r - k}, {x1, y0 + r}});
            sink->AddLine({x1, y1 - r});
            sink->AddBezier({{x1, y1 - r + k}, {x1 - r + k, y1}, {x1 - r, y1}});
            sink->AddLine({x0 + r, y1});
            sink->AddBezier({{x0 + r - k, y1}, {x0, y1 - r + k}, {x0, y1 - r}});
            sink->AddLine({x0, y0 + r});
            sink->AddBezier({{x0, y0 + r - k}, {x0 + r - k, y0}, {x0 + r, y0}});
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
    }
    if (FAILED(sink->Close()))
        return nullptr;
    return geo;
}

struct Engine
{
    bool initialized = false;
    bool failed = false;
    winrt::Windows::System::DispatcherQueueController dq{nullptr};
    ComPtr<ID3D11Device> d3d;
    ComPtr<ID2D1Factory1> d2dFactory;
    ComPtr<ID2D1Device> d2dDevice;
    WUC::Compositor compositor{nullptr};
    WUC::CompositionGraphicsDevice gfxDevice{nullptr};
    WUC::CompositionEffectFactory backdropFactory{nullptr};
    WUC::CompositionBackdropBrush hostBackdrop{nullptr};
    std::map<HWND, HostSurface> hosts;

    bool init()
    {
        if (initialized)
            return true;
        if (failed)
            return false;
        try
        {
            if (!winrt::Windows::System::DispatcherQueue::GetForCurrentThread())
            {
                auto coreMsg = LoadLibraryExW(L"CoreMessaging.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                using CreateDQFn = HRESULT(WINAPI*)(DispatcherQueueOptions, PDISPATCHERQUEUECONTROLLER*);
                auto fn = coreMsg ? reinterpret_cast<CreateDQFn>(
                                        GetProcAddress(coreMsg, "CreateDispatcherQueueController"))
                                  : nullptr;
                if (!fn)
                {
                    failed = true;
                    return false;
                }
                DispatcherQueueOptions opts{sizeof(opts), DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
                PDISPATCHERQUEUECONTROLLER raw = nullptr;
                if (FAILED(fn(opts, &raw)) || !raw)
                {
                    failed = true;
                    return false;
                }
                winrt::copy_from_abi(dq, raw);
                raw->Release();
            }

            auto d3dDll = LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto d3dFn = d3dDll ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(
                                      GetProcAddress(d3dDll, "D3D11CreateDevice"))
                                : nullptr;
            if (!d3dFn)
            {
                failed = true;
                return false;
            }
            const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                                D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
            UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
            HRESULT hr = d3dFn(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
                               UINT(std::size(levels)), D3D11_SDK_VERSION, &d3d, nullptr, nullptr);
            if (FAILED(hr))
                hr = d3dFn(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, UINT(std::size(levels)),
                           D3D11_SDK_VERSION, &d3d, nullptr, nullptr);
            if (FAILED(hr) || !d3d)
            {
                failed = true;
                return false;
            }

            ComPtr<IDXGIDevice> dxgi;
            if (FAILED(d3d.As(&dxgi)) ||
                FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1),
                                         reinterpret_cast<void**>(d2dFactory.GetAddressOf()))) ||
                FAILED(d2dFactory->CreateDevice(dxgi.Get(), &d2dDevice)))
            {
                failed = true;
                return false;
            }

            compositor = WUC::Compositor();
            auto compInterop = compositor.as<ABI_WUC::ICompositorInterop>();
            ComPtr<ABI_WUC::ICompositionGraphicsDevice> abiGfx;
            if (FAILED(compInterop->CreateGraphicsDevice(d2dDevice.Get(), &abiGfx)) || !abiGfx)
            {
                failed = true;
                return false;
            }
            winrt::copy_from_abi(gfxDevice, abiGfx.Get());

            try
            {
                hostBackdrop = compositor.CreateHostBackdropBrush();
                if (hostBackdrop)
                {
                    WUC::CompositionEffectSourceParameter srcParam(L"Backdrop");
                    auto blur = winrt::make<BlurInteropEffect>(srcParam, 20.0f);
                    auto sat = winrt::make<SaturationInteropEffect>(blur, 1.34f);
                    backdropFactory = compositor.CreateEffectFactory(
                        sat, {L"Blur.BlurAmount", L"Sat.Saturation"});
                }
            }
            catch (...)
            {
                hostBackdrop = nullptr;
                backdropFactory = nullptr;
            }
            initialized = true;
            return true;
        }
        catch (...)
        {
            failed = true;
            return false;
        }
    }

    void resetDevice()
    {
        for (auto& [h, host] : hosts)
        {
            host.cachedRefract.Reset();
            host.cachedShapeGeo.Reset();
            host.surface = nullptr;
            host.surfaceInterop.Reset();
            if (host.contentVis)
                host.contentVis.Brush(nullptr);
            host.width = host.height = 0;
        }
        d2dDevice.Reset();
        d3d.Reset();
        initialized = false;
        failed = false;
        if (init() && gfxDevice)
        {
            try
            {
                auto gfxInterop = gfxDevice.as<ABI_WUC::ICompositionGraphicsDeviceInterop>();
                gfxInterop->SetRenderingDevice(d2dDevice.Get());
            }
            catch (...)
            {
            }
        }
    }

    void shutdown()
    {
        for (auto& [h, host] : hosts)
        {
            if (host.target)
                host.target.Root(nullptr);
        }
        hosts.clear();
        backdropFactory = nullptr;
        hostBackdrop = nullptr;
        gfxDevice = nullptr;
        compositor = nullptr;
        d2dDevice.Reset();
        d2dFactory.Reset();
        d3d.Reset();
        if (dq)
        {
            try
            {
                auto action = dq.ShutdownQueueAsync();
                MSG msg{};
                ULONGLONG until = GetTickCount64() + 500;
                while (action.Status() == WF::AsyncStatus::Started && GetTickCount64() < until)
                {
                    if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
                    {
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                    else
                        Sleep(2);
                }
            }
            catch (...)
            {
            }
            dq = nullptr;
        }
        initialized = false;
        failed = false;
    }
};

Engine& engine()
{
    static Engine e;
    return e;
}

ComPtr<ID2D1Bitmap> buildRefractedWallpaper(ID2D1DeviceContext* dc, const WallpaperRegion& reg,
                                             RECT screenRect, int fullW, int fullH, int radius,
                                             float refraction, float blurStdDev)
{
    int lw = std::clamp(fullW / 6, 16, 128);
    int lh = std::clamp(fullH / 6, 12, 96);
    float monW = float(std::max<int>(1, width(reg.monRect)));
    float monH = float(std::max<int>(1, height(reg.monRect)));
    float u0 = float(screenRect.left - reg.monRect.left) / monW;
    float v0 = float(screenRect.top - reg.monRect.top) / monH;
    float u1 = float(screenRect.right - reg.monRect.left) / monW;
    float v1 = float(screenRect.bottom - reg.monRect.top) / monH;

    float sx = float(lw) / std::max(1, fullW);
    float sy = float(lh) / std::max(1, fullH);
    float r = std::clamp(float(radius) * (sx + sy) * 0.5f, 1.5f, std::min(float(lw), float(lh)) * 0.5f);
    float hw = lw * 0.5f, hh = lh * 0.5f;
    float cx = hw - r, cy = hh - r;
    float bezel = std::clamp(std::min(float(lw), float(lh)) * 0.25f, 2.5f, 6.0f);
    float dispStrength = (refraction / 100.0f) * 0.065f;

    auto sampleWp = [&](float u, float v, int shift) -> unsigned {
        float fx = std::clamp(u, 0.0f, 1.0f) * 191.0f;
        float fy = std::clamp(v, 0.0f, 1.0f) * 107.0f;
        int x0 = std::clamp(int(fx), 0, 190), y0 = std::clamp(int(fy), 0, 106);
        float tx = fx - x0, ty = fy - y0;
        auto ch = [&](int x, int y) { return double((reg.pixels[y * 192 + x] >> shift) & 255); };
        double c00 = ch(x0, y0), c10 = ch(x0 + 1, y0), c01 = ch(x0, y0 + 1), c11 = ch(x0 + 1, y0 + 1);
        double val = (c00 * (1.0 - tx) + c10 * tx) * (1.0 - ty) + (c01 * (1.0 - tx) + c11 * tx) * ty;
        return unsigned(std::clamp(int(std::lround(val)), 0, 255));
    };

    std::vector<unsigned> pixels(size_t(lw) * size_t(lh), 0);
    for (int y = 0; y < lh; ++y)
    {
        float py = (y + 0.5f) - hh;
        float qy = std::max(std::abs(py) - cy, 0.0f);
        float vBase = v0 + (v1 - v0) * ((y + 0.5f) / float(lh));
        for (int x = 0; x < lw; ++x)
        {
            float px = (x + 0.5f) - hw;
            float qx = std::max(std::abs(px) - cx, 0.0f);
            float distInside = r - std::sqrt(qx * qx + qy * qy);
            float nx = (px / std::max(1.0f, hw)) * 0.1f;
            float ny = (py / std::max(1.0f, hh)) * 0.1f;
            if (distInside > 0.0f && distInside < bezel)
            {
                float t = 1.0f - (distInside / bezel);
                float strength = std::sin(t * 1.5707963f);
                if (qx > 0.001f || qy > 0.001f)
                {
                    float len = std::sqrt(qx * qx + qy * qy);
                    nx += (px >= 0 ? 1.0f : -1.0f) * (qx / len) * strength;
                    ny += (py >= 0 ? 1.0f : -1.0f) * (qy / len) * strength;
                }
            }
            float uBase = u0 + (u1 - u0) * ((x + 0.5f) / float(lw));
            unsigned rr = sampleWp(uBase + nx * dispStrength, vBase + ny * dispStrength, 16);
            unsigned gg = sampleWp(uBase + nx * dispStrength, vBase + ny * dispStrength, 8);
            unsigned bb = sampleWp(uBase + nx * dispStrength, vBase + ny * dispStrength, 0);
            pixels[size_t(y) * size_t(lw) + size_t(x)] = 0xff000000u | (rr << 16) | (gg << 8) | bb;
        }
    }

    int passes = std::clamp(int(std::lround(blurStdDev * 0.14f)), 0, 2);
    for (int pass = 0; pass < passes; ++pass)
    {
        auto copy = pixels;
        for (int y = 0; y < lh; ++y)
            for (int x = 0; x < lw; ++x)
            {
                auto at = [&](int ix, int iy) {
                    return copy[size_t(std::clamp(iy, 0, lh - 1)) * size_t(lw) +
                                size_t(std::clamp(ix, 0, lw - 1))];
                };
                pixels[size_t(y) * size_t(lw) + size_t(x)] =
                    0xff000000u |
                    blend(at(x, y),
                          blend(blend(at(x - 1, y), at(x + 1, y), 50),
                                blend(at(x, y - 1), at(x, y + 1), 50), 50),
                          62);
            }
    }

    ComPtr<ID2D1Bitmap> bmp;
    auto props = D2D1::BitmapProperties(
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    dc->CreateBitmap(D2D1::SizeU(UINT32(lw), UINT32(lh)), pixels.data(), UINT32(lw * 4), props, &bmp);
    return bmp;
}

void updateHostClip(Engine& e, HostSurface& host, RECT clipRect, int radius, GlassShape shape)
{
    int cw = std::max(1, width(clipRect));
    int ch = std::max(1, height(clipRect));
    float fr = float(std::clamp(radius, 0, std::min(cw, ch) / 2));

    if (shape == GlassShape::Rounded)
    {
        host.clipGeo.Offset({float(clipRect.left), float(clipRect.top)});
        host.clipGeo.Size({float(cw), float(ch)});
        host.clipGeo.CornerRadius({fr, fr});
        host.clip.Geometry(host.clipGeo);
    }
    else
    {
        bool dirty = !host.pathGeo || !EqualRect(&host.clipRect, &clipRect) || host.radius != radius ||
                     host.shape != shape;
        if (dirty)
        {
            if (auto pGeo = createSignaturePathRect(e.d2dFactory.Get(), float(clipRect.left), float(clipRect.top),
                                                    float(cw), float(ch), fr, shape))
            {
                auto src = winrt::make<D2DPathSource>(std::move(pGeo));
                WUC::CompositionPath compPath(src.as<winrt::Windows::Graphics::IGeometrySource2D>());
                host.pathGeo = e.compositor.CreatePathGeometry(compPath);
                host.clip.Geometry(host.pathGeo);
            }
        }
    }
    host.clipRect = clipRect;
    host.shape = shape;
}

HostSurface* ensureHost(HWND h, int w, int ht, int radius, const GlassMaterial& mat,
                        GlassShape shape = GlassShape::Rounded)
{
    auto& e = engine();
    if (!e.init() || !e.compositor || !e.gfxDevice)
        return nullptr;

    auto& host = e.hosts[h];
    try
    {
        if (!host.target)
        {
            auto desktopInterop = e.compositor.as<ABI_WUCD::ICompositorDesktopInterop>();
            ComPtr<ABI_WUCD::IDesktopWindowTarget> abiTarget;
            if (FAILED(desktopInterop->CreateDesktopWindowTarget(h, FALSE, &abiTarget)) || !abiTarget)
                return nullptr;
            winrt::copy_from_abi(host.target, abiTarget.Get());
            host.root = e.compositor.CreateContainerVisual();
            host.clipGeo = e.compositor.CreateRoundedRectangleGeometry();
            host.clip = e.compositor.CreateGeometricClip(host.clipGeo);
            host.root.Clip(host.clip);
            host.backdropVis = e.compositor.CreateSpriteVisual();
            host.contentVis = e.compositor.CreateSpriteVisual();
            host.root.Children().InsertAtBottom(host.backdropVis);
            host.root.Children().InsertAtTop(host.contentVis);
            host.target.Root(host.root);
        }

        float fw = float(std::max(1, w)), fh = float(std::max(1, ht));
        host.root.Size({fw, fh});

        RECT activeClip = host.hasCustomClip ? host.clipRect : RECT{0, 0, w, ht};
        if (host.clipBackdropOnly)
        {
            host.root.Clip(nullptr);
            host.backdropVis.Clip(host.clip);
        }
        else
        {
            host.backdropVis.Clip(nullptr);
            host.root.Clip(host.clip);
        }
        updateHostClip(e, host, activeClip, radius, shape);

        host.backdropVis.Size({fw, fh});
        host.contentVis.Size({fw, fh});

        bool wantLive = mat.liveHostBackdrop && e.hostBackdrop && e.backdropFactory;
        if (wantLive)
        {
            if (!host.backdropBrush)
            {
                host.backdropBrush = e.backdropFactory.CreateBrush();
                host.backdropBrush.SetSourceParameter(L"Backdrop", e.hostBackdrop);
            }
            host.backdropBrush.Properties().InsertScalar(L"Blur.BlurAmount",
                                                         std::clamp(mat.blurStdDev, 0.0f, 36.0f));
            host.backdropBrush.Properties().InsertScalar(L"Sat.Saturation",
                                                         std::clamp(mat.saturation, 0.5f, 1.8f));
            host.backdropVis.Brush(host.backdropBrush);
            host.backdropVis.Opacity(1.0f);
        }
        else
        {
            host.backdropVis.Brush(nullptr);
            host.backdropVis.Opacity(0.0f);
        }
        host.liveBackdrop = wantLive;

        if (!host.surface)
        {
            host.surface = e.gfxDevice.CreateDrawingSurface(
                {fw, fh}, WGD::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                WGD::DirectXAlphaMode::Premultiplied);
            host.surfaceInterop.Attach(
                host.surface.as<ABI_WUC::ICompositionDrawingSurfaceInterop>().detach());
            auto surfaceBrush = e.compositor.CreateSurfaceBrush(host.surface);
            surfaceBrush.Stretch(WUC::CompositionStretch::Fill);
            host.contentVis.Brush(surfaceBrush);
            host.width = w;
            host.height = ht;
            host.radius = -1;
        }
        else if (host.width != w || host.height != ht)
        {
            host.surfaceInterop->Resize({w, ht});
            host.width = w;
            host.height = ht;
            host.radius = -1;
            host.cachedRefract.Reset();
            host.cachedShapeGeo.Reset();
        }
        if (host.radius != radius)
        {
            host.radius = radius;
            host.cachedRefract.Reset();
            host.cachedShapeGeo.Reset();
        }
        return &host;
    }
    catch (...)
    {
        return nullptr;
    }
}
} // namespace

bool glassInitThread()
{
    return engine().init();
}

void glassShutdownThread()
{
    engine().shutdown();
}

bool glassAvailable()
{
    return !GetSystemMetrics(SM_REMOTESESSION) && engine().init();
}

bool glassShouldUseNoRedirection()
{
    return !lite() && !app.cfg.highContrast && !app.cfg.reducedTransparency && glassAvailable();
}

GlassMaterial resolveGlass(const Settings& s, HMONITOR mon, RECT screenRect)
{
    extern bool windowsLight;
    GlassMaterial m;
    auto p = palette(s);
    m.mode = GlassMode(std::clamp(s.glassMode, 0, 7));

    unsigned wpAvg = p.bg;
    double wpLum = wallpaperLuminanceAt(mon, screenRect, &wpAvg);
    bool hc = s.highContrast != 0;
    bool redTrans = s.reducedTransparency != 0 || hc || s.profile == 0;
    bool saver = queryBattery(false).saver;

    float blurScale = std::clamp(s.blurAmount, 0, 100) / 100.0f;
    float refScale = std::clamp(s.refraction, 0, 100) / 100.0f;
    float tintUser = std::clamp(s.tintStrength, 0, 100) / 100.0f;
    float specScale = std::clamp(s.specular, 0, 100) / 100.0f;
    float opacityScale = std::clamp(s.opacity, 45, 100) / 100.0f;

    m.bg = p.bg;
    m.end = p.end;
    m.fg = p.fg;
    m.accent = p.accent;
    m.blurStdDev = 22.0f * blurScale;
    m.tintAlpha = 0.36f * opacityScale;
    m.refraction = 14.0f * refScale;
    m.specular = 0.72f * specScale;
    m.glowStrength = (redTrans || saver || s.profile == 0) ? 0.0f : (std::clamp(s.glow, 0, 100) / 100.0f);
    m.violetGlow = s.highlight >= 0 ? p.accent : p.accent;
    m.cyanGlow = blend(p.accent, 0x38bdf8, 50);
    m.saturation = 1.38f;
    m.liveHostBackdrop = !redTrans && !saver && s.profile >= 1;
    m.darkInk = p.fg < 0x808080;

    switch (m.mode)
    {
    case GlassMode::Clear:
        m.blurStdDev = 10.0f * blurScale;
        m.tintAlpha = (0.12f + 0.14f * tintUser) * opacityScale;
        m.refraction = 20.0f * refScale;
        m.specular = 0.85f * specScale;
        m.saturation = 1.28f;
        m.darkInk = wpLum > 0.56;
        m.bg = m.darkInk ? blend(0xf6f9ff, wpAvg, 14) : blend(0x0c111d, wpAvg, 14);
        m.end = blend(m.bg, m.accent, 10);
        m.textHalo = true;
        break;
    case GlassMode::Frosted:
        m.blurStdDev = 26.0f * blurScale;
        m.tintAlpha = (0.28f + 0.24f * tintUser) * opacityScale;
        m.refraction = 14.0f * refScale;
        m.specular = 0.78f * specScale;
        m.saturation = 1.44f;
        break;
    case GlassMode::Dark:
        m.darkInk = false;
        m.bg = blend(0x0b0f18, p.bg, 35);
        m.end = blend(0x161c2a, p.end, 35);
        m.blurStdDev = 20.0f * blurScale;
        m.tintAlpha = (0.44f + 0.22f * tintUser) * opacityScale;
        m.refraction = 12.0f * refScale;
        m.specular = 0.72f * specScale;
        break;
    case GlassMode::Light:
        m.darkInk = true;
        m.bg = blend(0xf6f9ff, wpAvg, 8);
        m.end = blend(0xe9f0fb, p.accent, 10);
        m.blurStdDev = 24.0f * blurScale;
        m.tintAlpha = (0.54f + 0.20f * tintUser) * opacityScale;
        m.refraction = 14.0f * refScale;
        m.specular = 0.84f * specScale;
        m.accent = blend(p.accent, 0x0b4c92, 48);
        break;
    case GlassMode::Adaptive: {
        bool lightEnv = s.syncTheme ? windowsLight : (p.fg < 0x808080 || wpLum > 0.68);
        m.darkInk = lightEnv;
        unsigned baseDark = blend(0x0d121f, wpAvg, 20);
        unsigned baseLight = blend(0xf4f8ff, wpAvg, 10);
        m.bg = lightEnv ? baseLight : baseDark;
        m.end = lightEnv ? blend(m.bg, p.accent, 10) : blend(m.bg, p.accent, 14);
        m.blurStdDev = 22.0f * blurScale;
        m.tintAlpha = (lightEnv ? std::max(0.58f, 0.46f + 0.24f * tintUser) : (0.30f + 0.24f * tintUser)) * opacityScale;
        m.refraction = 14.0f * refScale;
        m.specular = 0.76f * specScale;
        m.accent = lightEnv ? blend(p.accent, 0x0c4f96, 42) : blend(p.accent, 0x60a5fa, 30);
        break;
    }
    case GlassMode::Tinted:
        m.blurStdDev = 20.0f * blurScale;
        m.tintAlpha = (0.36f + 0.28f * tintUser) * opacityScale;
        m.refraction = 14.0f * refScale;
        m.specular = 0.78f * specScale;
        m.saturation = 1.56f;
        m.bg = blend(p.bg, p.accent, int(22 + 30 * tintUser));
        m.end = blend(p.end, p.accent, int(18 + 26 * tintUser));
        m.darkInk = colorLuminance(m.bg) > 0.52;
        break;
    case GlassMode::Performance:
        m.liveHostBackdrop = false;
        m.blurStdDev = 4.0f;
        m.refraction = 0.0f;
        m.tintAlpha = std::max(0.88f, opacityScale);
        m.specular = 0.36f * specScale;
        break;
    case GlassMode::Transparent:
        m.blurStdDev = 4.0f;
        m.tintAlpha = 0.06f;
        m.refraction = 22.0f * refScale;
        m.specular = 0.90f * specScale;
        m.saturation = 1.18f;
        m.darkInk = wpLum > 0.56;
        m.bg = m.darkInk ? blend(0xf6f9ff, wpAvg, 14) : blend(0x0c111d, wpAvg, 14);
        m.end = blend(m.bg, m.accent, 10);
        m.textHalo = true;
        break;
    }

    if (s.profile <= 1 || saver)
    {
        m.liveHostBackdrop = (s.profile == 1 && !redTrans && !saver);
        m.refraction = s.profile >= 2 && !saver ? m.refraction * 0.65f : 0.0f;
        if (s.profile == 0)
        {
            m.blurStdDev = 0.0f;
            m.tintAlpha = 1.0f;
            m.specular = 0.0f;
        }
    }
    if (redTrans)
    {
        m.liveHostBackdrop = false;
        m.refraction = 0.0f;
        m.blurStdDev = 0.0f;
        m.tintAlpha = 0.97f;
        if (hc)
        {
            m.bg = m.darkInk ? 0xffffff : 0x05070b;
            m.end = m.bg;
            m.fg = m.darkInk ? 0x000000 : 0xffffff;
            m.accent = m.darkInk ? 0x003399 : 0x6ef3ff;
        }
    }

    // Enforce WCAG >= 4.5:1 foreground readability against composited backdrop and glass fill.
    unsigned effBg = blend(wpAvg, m.bg, int(std::clamp(m.tintAlpha, 0.0f, 1.0f) * 100.0f));
    m.fg = m.darkInk ? 0x0f172a : 0xf5f8ff;
    if (contrastRatio(effBg, m.fg) < 4.5)
    {
        unsigned darkPick = contrastRatio(effBg, 0x0b101b) >= 4.5 ? 0x0b101b : 0x070a10;
        unsigned lightPick = contrastRatio(effBg, 0xf7faff) >= 4.5 ? 0xf7faff : 0xffffff;
        m.darkInk = contrastRatio(effBg, darkPick) >= contrastRatio(effBg, lightPick);
        m.fg = m.darkInk ? darkPick : lightPick;
    }
    if (contrastRatio(m.bg, m.fg) < 4.5)
    {
        unsigned pole = m.darkInk ? 0xf4f7fc : 0x0b101b;
        m.bg = blend(m.bg, pole, 72);
        if (contrastRatio(m.bg, m.fg) < 4.5)
            m.bg = pole;
        m.end = blend(m.end, pole, 64);
        effBg = blend(wpAvg, m.bg, int(std::clamp(m.tintAlpha, 0.0f, 1.0f) * 100.0f));
    }
    if (contrastRatio(effBg, m.accent) < 3.2)
        m.accent = blend(m.accent, m.fg, 48);

    m.muted = blend(m.fg, effBg, 34);
    m.rimTop = m.darkInk ? 0xffffff : blend(0xffffff, m.accent, 14);
    m.rimBottom = m.darkInk ? blend(0x94a3b8, m.accent, 14) : blend(0x94a3b8, m.accent, 22);
    if (m.darkInk)
        m.cyanGlow = 0x0284c7;
    m.cardBg = m.darkInk ? blend(m.bg, 0xffffff, 48) : blend(m.bg, 0xffffff, 9);
    m.line = m.darkInk ? blend(m.bg, 0x1e2c44, 16) : blend(m.bg, 0xffffff, 16);
    return m;
}

void glassAttach(HWND h, int radiusPx, const GlassMaterial& mat, GlassShape shape)
{
    if (!h)
        return;
    RECT rc = client(h);
    if (width(rc) <= 0 || height(rc) <= 0)
        return;
    ensureHost(h, width(rc), height(rc), radiusPx, mat, shape);
}

void glassDetach(HWND h)
{
    auto& e = engine();
    auto it = e.hosts.find(h);
    if (it == e.hosts.end())
        return;
    it->second.closeAll();
    e.hosts.erase(it);
}

void glassSetAnimatedClip(HWND h, RECT clipRectPx, int radiusPx, GlassShape shape, bool backdropOnly)
{
    auto& e = engine();
    auto it = e.hosts.find(h);
    if (it == e.hosts.end() || !it->second.target)
        return;
    it->second.hasCustomClip = true;
    it->second.clipBackdropOnly = backdropOnly;
    if (backdropOnly)
    {
        it->second.root.Clip(nullptr);
        it->second.backdropVis.Clip(it->second.clip);
    }
    else
    {
        it->second.backdropVis.Clip(nullptr);
        it->second.root.Clip(it->second.clip);
    }
    updateHostClip(e, it->second, clipRectPx, radiusPx, shape);
}

void glassClearAnimatedClip(HWND h)
{
    auto& e = engine();
    auto it = e.hosts.find(h);
    if (it == e.hosts.end())
        return;
    it->second.hasCustomClip = false;
    it->second.clipBackdropOnly = false;
    it->second.backdropVis.Clip(nullptr);
    it->second.root.Clip(it->second.clip);
    if (it->second.width > 0 && it->second.height > 0)
        updateHostClip(e, it->second, {0, 0, it->second.width, it->second.height}, it->second.radius, it->second.shape);
}

void glassReleaseTransient(HWND h)
{
    glassDetach(h);
}

void glassClearGpuCaches()
{
    auto& e = engine();
    for (auto& [h, host] : e.hosts)
    {
        host.cachedRefract.Reset();
        host.cachedShapeGeo.Reset();
    }
}

ID2D1DeviceContext* glassBeginDraw(HWND h, int widthPx, int heightPx, int radiusPx, const GlassMaterial& mat,
                                   POINT pointerClient, HMONITOR mon, RECT screenRect,
                                   bool& outUsedGpuSurface, GlassShape shape,
                                   const RECT* activeShapeRectPx)
{
    outUsedGpuSurface = false;
    if (widthPx <= 0 || heightPx <= 0 || GetSystemMetrics(SM_REMOTESESSION))
        return nullptr;
    auto* host = ensureHost(h, widthPx, heightPx, radiusPx, mat, shape);
    if (!host || !host->surfaceInterop)
        return nullptr;

    ID2D1DeviceContext* rawDc = nullptr;
    POINT offset{};
    HRESULT hr = host->surfaceInterop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext),
                                                 reinterpret_cast<void**>(&rawDc), &offset);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == D2DERR_RECREATE_TARGET)
    {
        clearIconBitmaps();
        engine().resetDevice();
        host = ensureHost(h, widthPx, heightPx, radiusPx, mat, shape);
        if (!host || !host->surfaceInterop)
            return nullptr;
        hr = host->surfaceInterop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext),
                                             reinterpret_cast<void**>(&rawDc), &offset);
    }
    if (FAILED(hr) || !rawDc)
        return nullptr;

    ComPtr<ID2D1DeviceContext> dc;
    dc.Attach(rawDc);
    host->activeDraw = true;
    outUsedGpuSurface = true;

    dc->SetDpi(96.0f, 96.0f);
    dc->SetTransform(D2D1::Matrix3x2F::Translation(float(offset.x), float(offset.y)));
    dc->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, float(widthPx), float(heightPx)),
                            D2D1_ANTIALIAS_MODE_ALIASED);
    dc->Clear(D2D1::ColorF(0, 0, 0, 0));

    RECT shapeRect = activeShapeRectPx ? *activeShapeRectPx : RECT{0, 0, widthPx, heightPx};
    float sx0 = float(shapeRect.left), sy0 = float(shapeRect.top);
    float fw = float(std::max(1, width(shapeRect))), fh = float(std::max(1, height(shapeRect)));
    float fr = float(std::clamp(radiusPx, 0, int(std::min(fw, fh)) / 2));

    if (!host->cachedShapeGeo || !EqualRect(&host->cachedGeoRect, &shapeRect) ||
        host->cachedGeoRadius != int(fr) || host->cachedGeoShape != shape)
    {
        host->cachedShapeGeo = createSignaturePathRect(engine().d2dFactory.Get(), sx0, sy0, fw, fh, fr, shape);
        host->cachedGeoRect = shapeRect;
        host->cachedGeoRadius = int(fr);
        host->cachedGeoShape = shape;
    }
    auto fillGeo = host->cachedShapeGeo;
    if (!fillGeo)
        return dc.Detach();

    // 1. Offline wallpaper refraction ONLY when live HostBackdropBrush is inactive (Performance mode / fallback).
    if (!host->liveBackdrop && mat.refraction > 0.5f)
    {
        auto* reg = wallpaperForMonitor(mon);
        if (reg && reg->valid && width(reg->monRect) > 0 && height(reg->monRect) > 0)
        {
            bool dirtyRefract = !host->cachedRefract || !EqualRect(&host->cachedScreenRect, &screenRect) ||
                                std::abs(host->cachedRefraction - mat.refraction) > 0.5f ||
                                std::abs(host->cachedBlur - mat.blurStdDev) > 0.5f ||
                                host->cachedWpPath != reg->path;
            if (dirtyRefract)
            {
                host->cachedRefract = buildRefractedWallpaper(dc.Get(), *reg, screenRect, int(fw), int(fh),
                                                              int(fr), mat.refraction, mat.blurStdDev);
                host->cachedScreenRect = screenRect;
                host->cachedRefraction = mat.refraction;
                host->cachedBlur = mat.blurStdDev;
                host->cachedWpPath = reg->path;
            }
            if (host->cachedRefract)
            {
                ComPtr<ID2D1BitmapBrush> bmpBrush;
                auto sz = host->cachedRefract->GetPixelSize();
                if (SUCCEEDED(dc->CreateBitmapBrush(host->cachedRefract.Get(), &bmpBrush)))
                {
                    bmpBrush->SetTransform(D2D1::Matrix3x2F::Translation(sx0, sy0) *
                                           D2D1::Matrix3x2F::Scale(fw / std::max(1u, sz.width),
                                                                   fh / std::max(1u, sz.height)));
                    bmpBrush->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    bmpBrush->SetOpacity(0.45f);
                    dc->FillGeometry(fillGeo.Get(), bmpBrush.Get());
                }
            }
        }
    }

    // 2. Translucent Optical Glass Tint + Subtle Depth Gradient
    D2D1_GRADIENT_STOP bodyStops[] = {
        {0.0f, D2D1::ColorF(blend(mat.bg, mat.rimTop, mat.darkInk ? 25 : 6),
                            std::clamp(mat.tintAlpha * 1.04f, 0.0f, 1.0f))},
        {0.55f, D2D1::ColorF(mat.bg, std::clamp(mat.tintAlpha * 0.94f, 0.0f, 1.0f))},
        {1.0f, D2D1::ColorF(mat.end, std::clamp(mat.tintAlpha * 1.02f, 0.0f, 1.0f))}};
    ComPtr<ID2D1GradientStopCollection> bodyCols;
    ComPtr<ID2D1LinearGradientBrush> bodyGrad;
    if (SUCCEEDED(dc->CreateGradientStopCollection(bodyStops, 3, &bodyCols)) &&
        SUCCEEDED(dc->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({sx0, sy0}, {sx0, sy0 + fh}), bodyCols.Get(), &bodyGrad)))
    {
        dc->FillGeometry(fillGeo.Get(), bodyGrad.Get());
    }

    // 2b. Subtle internal lens depth sheen (light top bloom, never garish neon blobs)
    if (mat.specular > 0.05f && fw > 24 && fh > 16)
    {
        D2D1_GRADIENT_STOP lensStops[] = {
            {0.0f, D2D1::ColorF(0xffffff, (mat.darkInk ? 0.22f : 0.065f) * mat.specular)},
            {0.35f, D2D1::ColorF(0xffffff, 0.0f)},
            {1.0f, D2D1::ColorF(0x000000, (mat.darkInk ? 0.03f : 0.10f) * mat.specular)}};
        ComPtr<ID2D1GradientStopCollection> lCols;
        ComPtr<ID2D1LinearGradientBrush> lGrad;
        if (SUCCEEDED(dc->CreateGradientStopCollection(lensStops, 3, &lCols)) &&
            SUCCEEDED(dc->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({sx0, sy0}, {sx0, sy0 + fh}), lCols.Get(), &lGrad)))
            dc->FillGeometry(fillGeo.Get(), lGrad.Get());
    }

    // 3. Gentle Pointer Specular Sheen
    if (pointerClient.x >= shapeRect.left && pointerClient.x <= shapeRect.right &&
        pointerClient.y >= shapeRect.top && pointerClient.y <= shapeRect.bottom && mat.specular > 0.05f)
    {
        float rad = std::clamp(std::max(fw, fh) * 0.24f, 64.0f, 180.0f);
        D2D1_GRADIENT_STOP glowStops[] = {
            {0.0f, D2D1::ColorF(mat.rimTop, 0.09f * mat.specular)},
            {0.55f, D2D1::ColorF(mat.accent, 0.035f * mat.specular)},
            {1.0f, D2D1::ColorF(mat.rimTop, 0.0f)}};
        ComPtr<ID2D1GradientStopCollection> gCols;
        ComPtr<ID2D1RadialGradientBrush> rBrush;
        if (SUCCEEDED(dc->CreateGradientStopCollection(glowStops, 3, &gCols)) &&
            SUCCEEDED(dc->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(
                    D2D1::Point2F(float(pointerClient.x), float(pointerClient.y)), {0.0f, 0.0f}, rad, rad),
                gCols.Get(), &rBrush)))
        {
            dc->FillGeometry(fillGeo.Get(), rBrush.Get());
        }
    }

    // 4. Refined Physical Fresnel Rim Stroke (subtle specular edge, zero cheap neon border)
    if (mat.specular > 0.05f && fw > 8 && fh > 8)
    {
        float topRimA = (mat.darkInk ? 0.72f : 0.24f) * mat.specular;
        float midRimA = (mat.darkInk ? 0.30f : 0.10f) * mat.specular;
        float botRimA = (mat.darkInk ? 0.18f : 0.07f) * mat.specular;
        D2D1_GRADIENT_STOP rimStops[] = {
            {0.0f, D2D1::ColorF(mat.rimTop, topRimA)},
            {0.35f, D2D1::ColorF(mat.rimTop, midRimA)},
            {1.0f, D2D1::ColorF(mat.rimBottom, botRimA)}};
        ComPtr<ID2D1GradientStopCollection> rCols;
        ComPtr<ID2D1LinearGradientBrush> rGrad;
        if (SUCCEEDED(dc->CreateGradientStopCollection(rimStops, 3, &rCols)) &&
            SUCCEEDED(dc->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({sx0, sy0}, {sx0, sy0 + fh}), rCols.Get(), &rGrad)))
        {
            dc->DrawGeometry(fillGeo.Get(), rGrad.Get(), 1.25f);
        }

        // Subtle inner caustic edge gleam along top horizontal edge
        if (shape == GlassShape::Rounded && fw > 2.0f * fr + 16.0f)
        {
            float edgeInset = std::clamp(fr * 0.75f, 8.0f, fw * 0.22f);
            float topY = sy0 + 1.0f;
            D2D1_GRADIENT_STOP topStops[] = {
                {0.0f, D2D1::ColorF(0xffffff, 0.0f)},
                {0.25f, D2D1::ColorF(0xffffff, (mat.darkInk ? 0.50f : 0.18f) * mat.specular)},
                {0.50f, D2D1::ColorF(0xffffff, (mat.darkInk ? 0.65f : 0.28f) * mat.specular)},
                {0.75f, D2D1::ColorF(0xffffff, (mat.darkInk ? 0.50f : 0.18f) * mat.specular)},
                {1.0f, D2D1::ColorF(0xffffff, 0.0f)}};
            ComPtr<ID2D1GradientStopCollection> tCols;
            ComPtr<ID2D1LinearGradientBrush> tGrad;
            if (SUCCEEDED(dc->CreateGradientStopCollection(topStops, 5, &tCols)) &&
                SUCCEEDED(dc->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties({sx0 + edgeInset, topY}, {sx0 + fw - edgeInset, topY}),
                    tCols.Get(), &tGrad)))
            {
                dc->DrawLine({sx0 + edgeInset, topY}, {sx0 + fw - edgeInset, topY}, tGrad.Get(), 0.85f);
            }
        }
    }

    return dc.Detach();
}

void glassEndDraw(HWND h)
{
    auto& e = engine();
    auto it = e.hosts.find(h);
    if (it == e.hosts.end() || !it->second.activeDraw)
        return;
    it->second.activeDraw = false;
    if (it->second.surfaceInterop)
    {
        HRESULT hr = it->second.surfaceInterop->EndDraw();
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == D2DERR_RECREATE_TARGET)
            e.resetDevice();
    }
}

bool glassIsAttached(HWND h)
{
    auto& e = engine();
    auto it = e.hosts.find(h);
    return it != e.hosts.end() && it->second.target != nullptr;
}

void glassSetOpacity(HWND h, float opacity, int animateMs)
{
    auto& e = engine();
    auto it = e.hosts.find(h);
    if (it == e.hosts.end() || !it->second.root)
        return;
    float target = std::clamp(opacity, 0.0f, 1.0f);
    if (animateMs <= 0 || !e.compositor)
    {
        it->second.root.StopAnimation(L"Opacity");
        it->second.root.Opacity(target);
        return;
    }
    try
    {
        auto anim = e.compositor.CreateScalarKeyFrameAnimation();
        anim.Duration(std::chrono::milliseconds(std::clamp(animateMs, 40, 400)));
        auto ease = e.compositor.CreateCubicBezierEasingFunction({0.22f, 1.0f}, {0.36f, 1.0f});
        anim.InsertKeyFrame(0.0f, std::min(target, 0.72f));
        anim.InsertKeyFrame(1.0f, target, ease);
        it->second.root.StartAnimation(L"Opacity", anim);
    }
    catch (...)
    {
        it->second.root.Opacity(target);
    }
}
