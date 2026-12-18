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
        return 1; // Performance
    if (ramGiB >= 12.0 && vramGiB >= 3.0)
        return 3; // Ultra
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
    float dev_ = 16.0f;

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
    float sat_ = 1.25f;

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
    RECT cachedScreenRect{};
    float cachedRefraction = -1.0f, cachedBlur = -1.0f;
    wstring cachedWpPath;
    int width = 0, height = 0, radius = -1;
    GlassShape shape = GlassShape::Rounded;
    bool liveBackdrop = false;
    bool activeDraw = false;

    void closeAll()
    {
        cachedRefract.Reset();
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

ComPtr<ID2D1PathGeometry> createSignaturePath(ID2D1Factory* fac, float fw, float fh, float fr,
                                              GlassShape shape)
{
    ComPtr<ID2D1PathGeometry> geo;
    if (!fac || fw < 2.0f || fh < 2.0f || FAILED(fac->CreatePathGeometry(&geo)))
        return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(&sink)))
        return nullptr;

    float r = std::clamp(fr, 0.0f, std::min(fw, fh) * 0.45f);
    if (shape == GlassShape::SculptedNotch)
    {
        float wing = std::clamp(fh * 0.25f, 12.0f, fw * 0.085f);
        float dip = std::clamp(fh * 0.08f, 3.0f, 6.0f);
        float botY = std::max(8.0f, fh - dip);
        sink->BeginFigure({0.0f, 0.0f}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({fw, 0.0f});
        sink->AddBezier({{fw - wing * 0.28f, 0.0f}, {fw - wing * 0.36f, botY * 0.88f}, {fw - wing, botY}});
        sink->AddBezier({{fw * 0.5f + wing * 1.1f, botY}, {fw * 0.5f + 22.0f, fh - 0.5f}, {fw * 0.5f, fh}});
        sink->AddBezier({{fw * 0.5f - 22.0f, fh - 0.5f}, {fw * 0.5f - wing * 1.1f, botY}, {wing, botY}});
        sink->AddBezier({{wing * 0.36f, botY * 0.88f}, {wing * 0.28f, 0.0f}, {0.0f, 0.0f}});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    else if (shape == GlassShape::SculptedCrown)
    {
        float crown = std::clamp(fh * 0.02f, 5.0f, 8.0f);
        float cr = std::clamp(r, 14.0f, std::min(fw, fh) * 0.12f);
        float midX = fw * 0.5f;
        sink->BeginFigure({0.0f, crown + cr}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddQuadraticBezier({{0.0f, crown}, {cr, crown}});
        sink->AddLine({std::max(cr, midX - 66.0f), crown});
        sink->AddBezier({{midX - 36.0f, crown}, {midX - 16.0f, crown * 0.22f}, {midX, 0.0f}});
        sink->AddBezier({{midX + 16.0f, crown * 0.22f}, {midX + 36.0f, crown}, {std::min(fw - cr, midX + 66.0f), crown}});
        sink->AddLine({fw - cr, crown});
        sink->AddQuadraticBezier({{fw, crown}, {fw, crown + cr}});
        sink->AddLine({fw, fh - cr});
        sink->AddQuadraticBezier({{fw, fh}, {fw - cr, fh}});
        sink->AddLine({cr, fh});
        sink->AddQuadraticBezier({{0.0f, fh}, {0.0f, fh - cr}});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    else if (shape == GlassShape::SculptedDock)
    {
        float dip = std::clamp(fh * 0.08f, 3.0f, 6.0f);
        float ear = std::clamp(fh * 0.36f, 12.0f, fw * 0.08f);
        float topY = 2.0f;
        float shoulder = std::clamp(r, 14.0f, fh * 0.42f);
        float bodyB = fh - dip;
        float midX = fw * 0.5f;
        sink->BeginFigure({0.0f, fh * 0.36f}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddBezier({{ear * 0.25f, topY}, {ear * 0.65f, topY}, {ear + shoulder * 0.35f, topY}});
        sink->AddLine({fw - ear - shoulder * 0.35f, topY});
        sink->AddBezier({{fw - ear * 0.65f, topY}, {fw - ear * 0.25f, topY}, {fw, fh * 0.36f}});
        sink->AddBezier({{fw - ear * 0.15f, bodyB * 0.90f}, {fw - ear * 0.55f, bodyB}, {fw - ear * 1.15f, bodyB}});
        sink->AddBezier({{midX + 44.0f, bodyB}, {midX + 16.0f, fh - 0.5f}, {midX, fh}});
        sink->AddBezier({{midX - 16.0f, fh - 0.5f}, {midX - 44.0f, bodyB}, {ear * 1.15f, bodyB}});
        sink->AddBezier({{ear * 0.55f, bodyB}, {ear * 0.15f, bodyB * 0.90f}, {0.0f, fh * 0.36f}});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    else
    {
        sink->BeginFigure({r, 0.0f}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine({fw - r, 0.0f});
        sink->AddQuadraticBezier({{fw, 0.0f}, {fw, r}});
        sink->AddLine({fw, fh - r});
        sink->AddQuadraticBezier({{fw, fh}, {fw - r, fh}});
        sink->AddLine({r, fh});
        sink->AddQuadraticBezier({{0.0f, fh}, {0.0f, fh - r}});
        sink->AddLine({0.0f, r});
        sink->AddQuadraticBezier({{0.0f, 0.0f}, {r, 0.0f}});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    if (FAILED(sink->Close()))
        return nullptr;
    return geo;
}

void drawAuraDiamond(ID2D1DeviceContext* dc, ID2D1Factory* fac, float cx, float cy, float rad,
                     unsigned coreCol, unsigned glowCol, float alpha = 1.0f)
{
    if (!dc || !fac || rad < 2.0f || alpha <= 0.02f)
        return;
    D2D1_GRADIENT_STOP haloStops[] = {
        {0.0f, D2D1::ColorF(glowCol, 0.55f * alpha)},
        {0.48f, D2D1::ColorF(0x8b5cf6, 0.22f * alpha)},
        {1.0f, D2D1::ColorF(0x8b5cf6, 0.0f)}};
    ComPtr<ID2D1GradientStopCollection> hCols;
    ComPtr<ID2D1RadialGradientBrush> hGrad;
    if (SUCCEEDED(dc->CreateGradientStopCollection(haloStops, 3, &hCols)) &&
        SUCCEEDED(dc->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties({cx, cy}, {0, 0}, rad * 2.8f, rad * 2.8f), hCols.Get(), &hGrad)))
    {
        dc->FillEllipse(D2D1::Ellipse({cx, cy}, rad * 2.8f, rad * 2.8f), hGrad.Get());
    }

    ComPtr<ID2D1PathGeometry> star;
    ComPtr<ID2D1GeometrySink> sink;
    if (SUCCEEDED(fac->CreatePathGeometry(&star)) && SUCCEEDED(star->Open(&sink)))
    {
        float inner = rad * 0.28f;
        sink->BeginFigure({cx, cy - rad}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddQuadraticBezier({{cx + inner * 0.65f, cy - inner * 0.65f}, {cx + rad, cy}});
        sink->AddQuadraticBezier({{cx + inner * 0.65f, cy + inner * 0.65f}, {cx, cy + rad}});
        sink->AddQuadraticBezier({{cx - inner * 0.65f, cy + inner * 0.65f}, {cx - rad, cy}});
        sink->AddQuadraticBezier({{cx - inner * 0.65f, cy - inner * 0.65f}, {cx, cy - rad}});
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(sink->Close()))
        {
            ComPtr<ID2D1SolidColorBrush> br;
            if (SUCCEEDED(dc->CreateSolidColorBrush(D2D1::ColorF(coreCol, 0.96f * alpha), &br)))
                dc->FillGeometry(star.Get(), br.Get());
        }
    }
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
                    auto blur = winrt::make<BlurInteropEffect>(srcParam, 18.0f);
                    auto sat = winrt::make<SaturationInteropEffect>(blur, 1.3f);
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
    int lw = std::clamp(fullW / 4, 24, 160);
    int lh = std::clamp(fullH / 4, 12, 120);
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
    float bezel = std::clamp(std::min(float(lw), float(lh)) * 0.28f, 3.0f, 8.0f);
    float dispStrength = (refraction / 100.0f) * 0.085f;
    float chroma = dispStrength * 0.22f;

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
        float ay = std::abs(py);
        float qy = std::max(ay - cy, 0.0f);
        float vBase = v0 + (v1 - v0) * ((y + 0.5f) / float(lh));
        for (int x = 0; x < lw; ++x)
        {
            float px = (x + 0.5f) - hw;
            float ax = std::abs(px);
            float qx = std::max(ax - cx, 0.0f);
            float dOut = std::sqrt(qx * qx + qy * qy) - r;
            float distInside = -dOut;
            float nx = (px / std::max(1.0f, hw)) * 0.14f;
            float ny = (py / std::max(1.0f, hh)) * 0.14f;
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
                else if (ax - cx > ay - cy)
                    nx += (px >= 0 ? 1.0f : -1.0f) * strength;
                else
                    ny += (py >= 0 ? 1.0f : -1.0f) * strength;
            }
            float uBase = u0 + (u1 - u0) * ((x + 0.5f) / float(lw));
            unsigned rr = sampleWp(uBase + nx * (dispStrength + chroma), vBase + ny * (dispStrength + chroma), 16);
            unsigned gg = sampleWp(uBase + nx * dispStrength, vBase + ny * dispStrength, 8);
            unsigned bb = sampleWp(uBase + nx * (dispStrength - chroma), vBase + ny * (dispStrength - chroma), 0);
            pixels[size_t(y) * size_t(lw) + size_t(x)] = 0xff000000u | (rr << 16) | (gg << 8) | bb;
        }
    }

    int passes = std::clamp(int(std::lround(blurStdDev * 0.18f)), 0, 3);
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
        float fr = float(std::clamp(radius, 0, std::min(w, ht) / 2));
        host.root.Size({fw, fh});
        if (shape == GlassShape::Rounded)
        {
            host.clipGeo.Size({fw, fh});
            host.clipGeo.CornerRadius({fr, fr});
            host.clip.Geometry(host.clipGeo);
        }
        else if (host.width != w || host.height != ht || host.radius != radius || host.shape != shape)
        {
            if (auto pGeo = createSignaturePath(e.d2dFactory.Get(), fw, fh, fr, shape))
            {
                auto src = winrt::make<D2DPathSource>(std::move(pGeo));
                WUC::CompositionPath compPath(src.as<winrt::Windows::Graphics::IGeometrySource2D>());
                host.pathGeo = e.compositor.CreatePathGeometry(compPath);
                host.clip.Geometry(host.pathGeo);
            }
        }
        host.shape = shape;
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
        }
        if (host.radius != radius)
        {
            host.radius = radius;
            host.cachedRefract.Reset();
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
    m.blurStdDev = 18.0f * blurScale;
    m.tintAlpha = 0.48f * opacityScale;
    m.refraction = 16.0f * refScale;
    m.specular = 0.72f * specScale;
    m.glowStrength = (redTrans || saver || s.profile == 0) ? 0.0f : (std::clamp(s.glow, 0, 100) / 100.0f);
    m.violetGlow = s.highlight >= 0 ? p.accent : 0x8b5cf6;
    m.cyanGlow = 0x22d3ee;
    m.saturation = 1.32f;
    m.liveHostBackdrop = !redTrans && !saver && s.profile >= 2;
    m.darkInk = p.fg < 0x808080;

    switch (m.mode)
    {
    case GlassMode::Clear:
        m.blurStdDev = 8.0f * blurScale;
        m.tintAlpha = (0.11f + 0.14f * tintUser) * opacityScale;
        m.refraction = 22.0f * refScale;
        m.specular = 0.88f * specScale;
        m.saturation = 1.24f;
        m.darkInk = wpLum > 0.56;
        m.bg = m.darkInk ? blend(0xf4f8ff, wpAvg, 18) : blend(0x0c121e, wpAvg, 16);
        m.end = blend(m.bg, m.accent, 14);
        m.textHalo = true;
        break;
    case GlassMode::Frosted:
        m.blurStdDev = 22.0f * blurScale;
        m.tintAlpha = (0.34f + 0.30f * tintUser) * opacityScale;
        m.refraction = 15.0f * refScale;
        m.specular = 0.75f * specScale;
        m.saturation = 1.36f;
        break;
    case GlassMode::Dark:
        m.darkInk = false;
        m.bg = blend(0x0b0f18, p.bg, 35);
        m.end = blend(0x171d2c, p.end, 35);
        m.blurStdDev = 18.0f * blurScale;
        m.tintAlpha = (0.58f + 0.24f * tintUser) * opacityScale;
        m.refraction = 14.0f * refScale;
        m.specular = 0.70f * specScale;
        break;
    case GlassMode::Light:
        m.darkInk = true;
        m.bg = blend(0xf4f7fc, wpAvg, 10);
        m.end = blend(0xe4ecf8, p.accent, 12);
        m.blurStdDev = 20.0f * blurScale;
        m.tintAlpha = (0.62f + 0.22f * tintUser) * opacityScale;
        m.refraction = 14.0f * refScale;
        m.specular = 0.84f * specScale;
        m.accent = blend(p.accent, 0x0b4c92, 48);
        break;
    case GlassMode::Adaptive: {
        bool lightEnv = s.syncTheme ? windowsLight : (p.fg < 0x808080 || wpLum > 0.68);
        m.darkInk = lightEnv;
        unsigned baseDark = blend(0x0c1320, wpAvg, 28);
        unsigned baseLight = blend(0xf1f6fd, wpAvg, 12);
        m.bg = lightEnv ? baseLight : baseDark;
        m.end = lightEnv ? blend(m.bg, p.accent, 14) : blend(m.bg, p.accent, 18);
        m.blurStdDev = 18.0f * blurScale;
        m.tintAlpha = (lightEnv ? std::max(0.72f, 0.56f + 0.28f * tintUser) : (0.36f + 0.28f * tintUser)) * opacityScale;
        m.refraction = 16.0f * refScale;
        m.specular = 0.76f * specScale;
        m.accent = lightEnv ? blend(p.accent, 0x0c4f96, 45) : blend(wpAvg, p.accent, 65);
        break;
    }
    case GlassMode::Tinted:
        m.blurStdDev = 18.0f * blurScale;
        m.tintAlpha = (0.44f + 0.34f * tintUser) * opacityScale;
        m.refraction = 16.0f * refScale;
        m.specular = 0.78f * specScale;
        m.saturation = 1.58f;
        m.bg = blend(p.bg, p.accent, int(25 + 35 * tintUser));
        m.end = blend(p.end, p.accent, int(20 + 30 * tintUser));
        m.darkInk = colorLuminance(m.bg) > 0.52;
        break;
    case GlassMode::Performance:
        m.liveHostBackdrop = false;
        m.blurStdDev = 4.0f;
        m.refraction = 0.0f;
        m.tintAlpha = std::max(0.86f, opacityScale);
        m.specular = 0.36f * specScale;
        break;
    case GlassMode::Transparent:
        m.blurStdDev = 0.0f;
        m.tintAlpha = 0.04f;
        m.refraction = 24.0f * refScale;
        m.specular = 0.92f * specScale;
        m.saturation = 1.15f;
        m.darkInk = wpLum > 0.56;
        m.bg = m.darkInk ? blend(0xf4f8ff, wpAvg, 18) : blend(0x0c121e, wpAvg, 16);
        m.end = blend(m.bg, m.accent, 14);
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

    // Enforce WCAG >= 4.5:1 foreground readability against both the composited backdrop and glass fill.
    unsigned effBg = blend(wpAvg, m.bg, int(std::clamp(m.tintAlpha, 0.0f, 1.0f) * 100.0f));
    m.fg = m.darkInk ? 0x0e1523 : 0xf5f8ff;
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
    m.rimTop = m.darkInk ? 0xffffff : blend(0xffffff, m.accent, 22);
    m.rimBottom = m.darkInk ? blend(0x6c7fa3, m.accent, 20) : blend(m.cyanGlow, m.violetGlow, 45);
    if (m.darkInk)
        m.cyanGlow = 0x0284c7;
    m.cardBg = m.darkInk ? blend(m.bg, 0xffffff, 28) : blend(m.bg, 0xffffff, 10);
    m.line = m.darkInk ? blend(m.bg, 0x1e2c44, 18) : blend(m.bg, 0xffffff, 18);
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

void glassReleaseTransient(HWND h)
{
    glassDetach(h);
}

void glassClearGpuCaches()
{
    auto& e = engine();
    for (auto& [h, host] : e.hosts)
        host.cachedRefract.Reset();
}

ID2D1DeviceContext* glassBeginDraw(HWND h, int widthPx, int heightPx, int radiusPx, const GlassMaterial& mat,
                                   POINT pointerClient, HMONITOR mon, RECT screenRect,
                                   bool& outUsedGpuSurface, GlassShape shape)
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

    float fw = float(widthPx), fh = float(heightPx);
    float fr = float(std::clamp(radiusPx, 0, std::min(widthPx, heightPx) / 2));
    auto fillGeo = createSignaturePath(engine().d2dFactory.Get(), fw, fh, fr, shape);
    if (!fillGeo)
        return dc.Detach();

    // 1. Prismatic Optical Edge Refraction & Chromatic Dispersion Wallpaper Lens
    if (mat.refraction > 0.5f)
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
                host->cachedRefract = buildRefractedWallpaper(dc.Get(), *reg, screenRect, widthPx, heightPx,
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
                    bmpBrush->SetTransform(D2D1::Matrix3x2F::Scale(
                        fw / std::max(1u, sz.width), fh / std::max(1u, sz.height)));
                    bmpBrush->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
                    float refAlpha = host->liveBackdrop
                                         ? (mat.mode == GlassMode::Transparent ? 0.22f : 0.28f)
                                         : 0.72f;
                    bmpBrush->SetOpacity(refAlpha);
                    dc->FillGeometry(fillGeo.Get(), bmpBrush.Get());
                }
            }
        }
    }

    // 2. Translucent Glass Tint & Signature Sapphire/Layered Body
    D2D1_GRADIENT_STOP bodyStops[] = {
        {0.0f, D2D1::ColorF(mat.bg, std::clamp(mat.tintAlpha * 1.06f, 0.0f, 1.0f))},
        {0.55f, D2D1::ColorF(blend(mat.bg, mat.end, 52), std::clamp(mat.tintAlpha * 0.94f, 0.0f, 1.0f))},
        {1.0f, D2D1::ColorF(mat.end, std::clamp(mat.tintAlpha * 0.98f, 0.0f, 1.0f))}};
    ComPtr<ID2D1GradientStopCollection> bodyCols;
    ComPtr<ID2D1LinearGradientBrush> bodyGrad;
    if (SUCCEEDED(dc->CreateGradientStopCollection(bodyStops, 3, &bodyCols)) &&
        SUCCEEDED(dc->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({0.0f, 0.0f}, {fw * 0.35f, fh}), bodyCols.Get(), &bodyGrad)))
    {
        dc->FillGeometry(fillGeo.Get(), bodyGrad.Get());
    }

    // 2b. Subtle Purple & Cyan Ambient Lighting Inside the Glass Volume
    if (mat.glowStrength > 0.05f && !mat.darkInk && widthPx > 32 && heightPx > 24)
    {
        float gx = fw * 0.26f, gy = fh * 0.16f, gr = std::max(fw, fh) * 0.55f;
        D2D1_GRADIENT_STOP vStops[] = {{0.0f, D2D1::ColorF(mat.violetGlow, 0.16f * mat.glowStrength)},
                                       {1.0f, D2D1::ColorF(mat.violetGlow, 0.0f)}};
        ComPtr<ID2D1GradientStopCollection> vc;
        ComPtr<ID2D1RadialGradientBrush> vb;
        if (SUCCEEDED(dc->CreateGradientStopCollection(vStops, 2, &vc)) &&
            SUCCEEDED(dc->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties({gx, gy}, {0, 0}, gr, gr), vc.Get(), &vb)))
            dc->FillGeometry(fillGeo.Get(), vb.Get());

        D2D1_GRADIENT_STOP cStops[] = {{0.0f, D2D1::ColorF(mat.cyanGlow, 0.11f * mat.glowStrength)},
                                       {1.0f, D2D1::ColorF(mat.cyanGlow, 0.0f)}};
        ComPtr<ID2D1GradientStopCollection> cc;
        ComPtr<ID2D1RadialGradientBrush> cb;
        if (SUCCEEDED(dc->CreateGradientStopCollection(cStops, 2, &cc)) &&
            SUCCEEDED(dc->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties({fw * 0.80f, fh * 0.24f}, {0, 0}, gr * 0.85f, gr * 0.85f),
                cc.Get(), &cb)))
            dc->FillGeometry(fillGeo.Get(), cb.Get());
    }

    // 3. Responsive Cursor Specular Sheen
    if (pointerClient.x >= 0 && pointerClient.y >= 0 && mat.specular > 0.05f)
    {
        float rad = std::clamp(std::max(fw, fh) * 0.28f, 75.0f, 220.0f);
        D2D1_GRADIENT_STOP glowStops[] = {
            {0.0f, D2D1::ColorF(mat.rimTop, 0.14f * mat.specular)},
            {0.45f, D2D1::ColorF(mat.accent, 0.06f * mat.specular)},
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

    // 4. Signature Purple-Cyan Luminous Fresnel Rim & Top Caustic Gleam
    if (mat.specular > 0.05f && widthPx > 8 && heightPx > 8)
    {
        unsigned rimA = mat.glowStrength > 0.1f && !mat.darkInk ? mat.violetGlow : mat.rimTop;
        unsigned rimB = mat.glowStrength > 0.1f && !mat.darkInk ? mat.cyanGlow : mat.rimBottom;
        D2D1_GRADIENT_STOP rimStops[] = {
            {0.0f, D2D1::ColorF(rimA, (0.48f + 0.22f * mat.glowStrength) * mat.specular)},
            {0.38f, D2D1::ColorF(rimB, (0.34f + 0.18f * mat.glowStrength) * mat.specular)},
            {0.72f, D2D1::ColorF(mat.rimBottom, 0.26f * mat.specular)},
            {1.0f, D2D1::ColorF(rimA, 0.44f * mat.specular)}};
        ComPtr<ID2D1GradientStopCollection> rCols;
        ComPtr<ID2D1LinearGradientBrush> rGrad;
        if (SUCCEEDED(dc->CreateGradientStopCollection(rimStops, 4, &rCols)) &&
            SUCCEEDED(dc->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({0.0f, 0.0f}, {fw, fh * 0.65f}), rCols.Get(), &rGrad)))
        {
            dc->DrawGeometry(fillGeo.Get(), rGrad.Get(), 2.2f);
        }

        if (shape == GlassShape::Rounded || shape == GlassShape::SculptedDock)
        {
            float edgeInset = std::clamp(fr * 0.65f, 8.0f, fw * 0.24f);
            if (fw > 2.0f * edgeInset + 8.0f)
            {
                float topY = shape == GlassShape::SculptedDock ? 2.5f : 1.25f;
                D2D1_GRADIENT_STOP topStops[] = {
                    {0.0f, D2D1::ColorF(mat.rimTop, 0.0f)},
                    {0.25f, D2D1::ColorF(mat.rimTop, 0.50f * mat.specular)},
                    {0.50f, D2D1::ColorF(0xffffff, 0.68f * mat.specular)},
                    {0.75f, D2D1::ColorF(mat.cyanGlow, 0.42f * mat.specular)},
                    {1.0f, D2D1::ColorF(mat.rimTop, 0.0f)}};
                ComPtr<ID2D1GradientStopCollection> tCols;
                ComPtr<ID2D1LinearGradientBrush> tGrad;
                if (SUCCEEDED(dc->CreateGradientStopCollection(topStops, 5, &tCols)) &&
                    SUCCEEDED(dc->CreateLinearGradientBrush(
                        D2D1::LinearGradientBrushProperties({edgeInset, topY}, {fw - edgeInset, topY}),
                        tCols.Get(), &tGrad)))
                {
                    dc->DrawLine({edgeInset, topY}, {fw - edgeInset, topY}, tGrad.Get(), 1.15f);
                }
            }
        }
    }

    // 5. Signature 4-Pointed Aura Diamond Emblem on Sculpted Apex
    if (shape != GlassShape::Rounded && mat.glowStrength > 0.05f && widthPx > 64)
    {
        float ay = shape == GlassShape::SculptedCrown ? 5.5f : (fh - 5.0f);
        float ar = (shape == GlassShape::SculptedNotch || shape == GlassShape::SculptedDock) && heightPx < 48 ? 4.2f : 5.8f;
        drawAuraDiamond(dc.Get(), engine().d2dFactory.Get(), fw * 0.5f, ay, ar, 0xeef6ff, mat.cyanGlow,
                        std::clamp(0.65f + 0.35f * mat.glowStrength, 0.0f, 1.0f));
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
