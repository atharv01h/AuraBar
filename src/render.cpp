#include <algorithm>
#include <array>
#include <d2d1_1.h>
#include <deque>
#include <dwrite.h>
#include <windows.h>
#include <wincodec.h>
#include "app.h"
#include "devices.h"
#include "glass.h"
#include "layers.h"

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWA_BORDER_COLOR 34
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif

std::optional<unsigned> wallpaper();
bool windowsLight = false;
Palette palette(const Settings& s)
{
    auto p = themes[s.syncTheme ? (windowsLight ? 3 : 0) : s.theme];
    DWORD c;
    BOOL opaque;
    if ((s.accent || s.theme == 10) && SUCCEEDED(DwmGetColorizationColor(&c, &opaque)))
    {
        p.accent = blend(c, p.fg, 45);
        if (s.theme == 10 && !s.syncTheme)
        {
            extern std::optional<unsigned> wallpaperColor;
            auto color = wallpaperColor.value_or(c & 0xffffff);
            p.end = blend(0x131626, color, 33);
            p.bg = blend(0x080d18, color, 15);
            p.accent = blend(color, p.fg, 60);
        }
    }
    if (s.tint >= 0)
        p.bg = blend(p.bg, s.tint, 24);
    if (s.tintEnd >= 0)
        p.end = blend(p.end, s.tintEnd, 24);
    if (s.highlight >= 0)
        p.accent = blend(s.highlight, p.fg, 45);
    if (!s.profile)
        p.end = p.bg;
    return p;
}

namespace
{
struct Renderer
{
    ComPtr<ID2D1Factory> d2;
    ComPtr<IDWriteFactory> dw;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<ID2D1DCRenderTarget> target;
    std::map<int, ComPtr<IDWriteTextFormat>> fonts;
    std::map<std::pair<int, HICON>, ComPtr<ID2D1Bitmap>> bitmaps;
    bool hardware = false;
    std::deque<std::pair<int, HICON>> bitmapOrder;
    Renderer()
    {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2.GetAddressOf());
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                            reinterpret_cast<IUnknown**>(dw.GetAddressOf()));
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    }
    ID2D1DCRenderTarget* bind(HDC dc, RECT r)
    {
        if (!d2 || !dw)
            return nullptr;
        bool wantHw = app.cfg.profile >= 2;
        if (hardware != wantHw)
        {
            target.Reset();
            bitmaps.clear();
            hardware = wantHw;
        }
        if (!target)
        {
            auto props = D2D1::RenderTargetProperties(
                hardware ? D2D1_RENDER_TARGET_TYPE_DEFAULT : D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
            d2->CreateDCRenderTarget(&props, &target);
        }
        if (target && SUCCEEDED(target->BindDC(dc, &r)))
            return target.Get();
        target.Reset();
        bitmaps.clear();
        bitmapOrder.clear();
        return nullptr;
    }
    ID2D1Bitmap* iconBitmap(ID2D1RenderTarget* t, bool isGpuSurface, HICON h)
    {
        if (!t || !wic || !h)
            return nullptr;
        int domain = isGpuSurface ? 2 : (hardware ? 1 : 0);
        auto key = std::make_pair(domain, h);
        if (auto it = bitmaps.find(key); it != bitmaps.end())
            return it->second.Get();
        while (bitmaps.size() >= 256 && !bitmapOrder.empty())
        {
            auto oldKey = bitmapOrder.front();
            bitmapOrder.pop_front();
            bitmaps.erase(oldKey);
        }
        ComPtr<IWICBitmap> wicBmp;
        ComPtr<IWICFormatConverter> conv;
        ComPtr<ID2D1Bitmap> d2Bmp;
        if (SUCCEEDED(wic->CreateBitmapFromHICON(h, &wicBmp)) &&
            SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
            SUCCEEDED(conv->Initialize(wicBmp.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                       nullptr, 0, WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(t->CreateBitmapFromWicBitmap(conv.Get(), &d2Bmp)))
        {
            bitmapOrder.push_back(key);
            return (bitmaps[key] = d2Bmp).Get();
        }
        return nullptr;
    }
};
Renderer& renderer()
{
    static Renderer r;
    return r;
}
auto area(RECT r)
{
    return D2D1::RectF(float(r.left), float(r.top), float(r.right), float(r.bottom));
}
} // namespace

struct Canvas::Impl
{
    HWND h;
    PAINTSTRUCT ps{};
    RECT r{};
    HDC out = nullptr, dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    ID2D1RenderTarget* t = nullptr;
    ComPtr<ID2D1DeviceContext> dc2;
    ComPtr<ID2D1SolidColorBrush> brush;
    GlassMaterial mat;
    bool usedGpuSurface = false;
    vector<std::pair<RECT, HICON>> icons;

    Impl(HWND w) : h(w), r(client(w)), out(BeginPaint(w, &ps)) {}
};

Canvas::Canvas(HWND h, Palette c, int quality, int cornerRadius, POINT pointer, GlassShape glassShape,
               const RECT* activeShapeRectPx)
    : p(std::make_unique<Impl>(h))
{
    auto& a = *p;
    HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    RECT scr = bounds(h);
    a.mat = resolveGlass(app.cfg, mon, scr);
    int dpi = GetDpiForWindow(h);
    int rad = cornerRadius >= 0 ? cornerRadius : scale(app.cfg.radius, dpi);

    // 1. Try GPU AuraGlass Composition Surface (D3D11 + Direct2D DeviceContext + HostBackdropBrush)
    if (quality >= 1 && !app.cfg.highContrast && !app.cfg.reducedTransparency && width(a.r) > 0 &&
        height(a.r) > 0 && glassAvailable() && !(GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION))
    {
        if (auto* rawDc2 = glassBeginDraw(h, width(a.r), height(a.r), rad, a.mat, pointer, mon, scr,
                                          a.usedGpuSurface, glassShape, activeShapeRectPx))
        {
            a.dc2.Attach(rawDc2);
            a.t = a.dc2.Get();
            if (FAILED(a.t->CreateSolidColorBrush(D2D1::ColorF(a.mat.bg), &a.brush)))
            {
                a.dc2->PopAxisAlignedClip();
                a.dc2->SetTransform(D2D1::Matrix3x2F::Identity());
                a.dc2.Reset();
                a.t = nullptr;
                a.usedGpuSurface = false;
                glassEndDraw(h);
            }
            else
            {
                // If HWND uses redirection surface (e.g., hosts child EDIT), clear GDI alpha to 0 so DComp shows
                if (!(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP))
                    FillRect(a.out, &a.r, HBRUSH(GetStockObject(BLACK_BRUSH)));
                return;
            }
        }
    }

    // 2. Software / DC Fallback (Battery Saver, RDP, or headless fallback)
    a.dc = CreateCompatibleDC(a.out);
    a.bmp = CreateCompatibleBitmap(a.out, std::max(1, width(a.r)), std::max(1, height(a.r)));
    a.old = SelectObject(a.dc, a.bmp);
    SetBkMode(a.dc, TRANSPARENT);
    if (quality)
        a.t = renderer().bind(a.dc, a.r);
    if (a.t && FAILED(a.t->CreateSolidColorBrush(D2D1::ColorF(c.bg), &a.brush)))
        a.t = nullptr;
    if (!a.t)
    {
        rect(a.r, c.bg);
        return;
    }
    auto t = a.t;
    t->BeginDraw();
    t->Clear(D2D1::ColorF(a.mat.bg));
    D2D1_GRADIENT_STOP stops[] = {{0, D2D1::ColorF(a.mat.bg)}, {1, D2D1::ColorF(a.mat.end)}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> gradient;
    if (SUCCEEDED(t->CreateGradientStopCollection(stops, 2, &collection)) &&
        SUCCEEDED(t->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({float(a.r.right), 0},
                                                {float(a.r.right) * 0.28f, float(a.r.bottom)}),
            collection.Get(), &gradient)))
        t->FillRectangle(area(a.r), gradient.Get());

    extern std::array<unsigned, 576> backdrop;
    extern std::optional<unsigned> wallpaperColor;
    bool batterySaver = queryBattery(false).saver;
    if (app.cfg.blur && wallpaperColor && !lite() && !batterySaver && !app.cfg.reducedTransparency)
    {
        ComPtr<ID2D1Bitmap> image;
        auto props = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        float blurAlpha = app.cfg.theme == 10 ? 0.22f : 0.12f;
        if (SUCCEEDED(t->CreateBitmap({24, 24}, backdrop.data(), 96, props, &image)))
            t->DrawBitmap(image.Get(), area(a.r), blurAlpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    if (quality && !batterySaver)
    {
        p->brush->SetColor(D2D1::ColorF(a.mat.rimTop, a.mat.darkInk ? 0.35f : 0.14f));
        t->DrawLine(D2D1::Point2F(float(a.r.left + 8), float(a.r.top + 1)),
                    D2D1::Point2F(float(a.r.right - 8), float(a.r.top + 1)), p->brush.Get(), 1.0f);
    }
}

Canvas::~Canvas()
{
    auto& a = *p;
    vector<std::pair<RECT, HICON>> fallback;
    if (a.t)
    {
        for (auto [r, i] : a.icons)
        {
            if (auto bmp = renderer().iconBitmap(a.t, a.usedGpuSurface, i))
                a.t->DrawBitmap(bmp, area(r), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            else
                fallback.push_back({r, i});
        }
        if (a.usedGpuSurface)
        {
            a.dc2->PopAxisAlignedClip();
            a.dc2->SetTransform(D2D1::Matrix3x2F::Identity());
            a.brush.Reset();
            a.dc2.Reset();
            a.t = nullptr;
            glassEndDraw(a.h);
        }
        else if (FAILED(a.t->EndDraw()))
        {
            renderer().target.Reset();
            renderer().bitmaps.clear();
            InvalidateRect(a.h, nullptr, FALSE);
        }
    }
    else
        fallback = std::move(a.icons);

    if (!a.usedGpuSurface)
    {
        for (auto [r, i] : fallback)
            DrawIconEx(a.dc, r.left, r.top, i, width(r), height(r), 0, nullptr, DI_NORMAL);
        auto r = a.ps.rcPaint;
        BitBlt(a.out, r.left, r.top, width(r), height(r), a.dc, r.left, r.top, SRCCOPY);
        SelectObject(a.dc, a.old);
        DeleteObject(a.bmp);
        DeleteDC(a.dc);
    }
    else if (!fallback.empty())
    {
        for (auto [r, i] : fallback)
            DrawIconEx(a.out, r.left, r.top, i, width(r), height(r), 0, nullptr, DI_NORMAL);
    }
    EndPaint(a.h, &a.ps);
}

void Canvas::icon(RECT r, HICON i)
{
    if (i)
        p->icons.emplace_back(r, i);
}

void Canvas::rect(RECT r, unsigned color, int radius, int outline, int alpha)
{
    if (auto t = p->t)
    {
        p->brush->SetColor(D2D1::ColorF(color, std::clamp(alpha, 0, 255) / 255.f));
        auto shape = D2D1::RoundedRect(area(r), float(radius), float(radius));
        if (outline)
            t->DrawRoundedRectangle(shape, p->brush.Get(), float(outline));
        else
            t->FillRoundedRectangle(shape, p->brush.Get());
    }
    else
    {
        auto dc = p->dc;
        auto b = SelectObject(dc, GetStockObject(outline ? NULL_BRUSH : DC_BRUSH));
        auto pen = SelectObject(dc, GetStockObject(outline ? DC_PEN : NULL_PEN));
        SetDCBrushColor(dc, rgb(color));
        SetDCPenColor(dc, rgb(color));
        RoundRect(dc, r.left, r.top, r.right, r.bottom, 2 * radius, 2 * radius);
        SelectObject(dc, b);
        SelectObject(dc, pen);
    }
}

void Canvas::glassCard(RECT r, unsigned tint, int radius, int elevation, bool active, bool interactive,
                       bool hovered)
{
    if (width(r) <= 0 || height(r) <= 0)
        return;
    if (auto t = p->t)
    {
        if (elevation > 0 && !lite())
        {
            for (int layer = 0; layer < std::min(2, elevation); ++layer)
            {
                RECT sr = r;
                OffsetRect(&sr, 0, 1 + layer * 2);
                InflateRect(&sr, layer, layer);
                p->brush->SetColor(D2D1::ColorF(0x000000, active ? 0.14f : 0.08f / (layer + 1)));
                t->FillRoundedRectangle(D2D1::RoundedRect(area(sr), float(radius + layer),
                                                          float(radius + layer)),
                                        p->brush.Get());
            }
        }
        int baseAlpha = 255;
        if (p->usedGpuSurface)
        {
            if (p->mat.darkInk)
                baseAlpha = hovered ? 214 : active ? 228 : 186;
            else
                baseAlpha = hovered ? 128 : active ? 152 : 92;
            if (p->mat.mode == GlassMode::Clear || p->mat.mode == GlassMode::Transparent)
                baseAlpha = std::max(54, baseAlpha * 68 / 100);
        }
        unsigned topCol = blend(tint, p->mat.rimTop, hovered ? 14 : active ? 10 : 6);
        unsigned botCol = blend(tint, p->mat.bg, 14);
        D2D1_GRADIENT_STOP stops[] = {
            {0.0f, D2D1::ColorF(topCol, baseAlpha / 255.0f)},
            {1.0f, D2D1::ColorF(botCol, std::max(0, baseAlpha - 12) / 255.0f)}};
        ComPtr<ID2D1GradientStopCollection> cols;
        ComPtr<ID2D1LinearGradientBrush> grad;
        auto rr = D2D1::RoundedRect(area(r), float(radius), float(radius));
        if (SUCCEEDED(t->CreateGradientStopCollection(stops, 2, &cols)) &&
            SUCCEEDED(t->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({float(r.left), float(r.top)},
                                                    {float(r.left), float(r.bottom)}),
                cols.Get(), &grad)))
        {
            t->FillRoundedRectangle(rr, grad.Get());
        }
        else
            rect(r, tint, radius, 0, baseAlpha);

        if (!lite())
        {
            unsigned rimCol = active ? (p->mat.darkInk ? p->mat.accent : p->mat.rimTop) : p->mat.rimTop;
            int rimAlpha = active ? (p->mat.darkInk ? 132 : 98) : hovered ? 76 : 30;
            if (interactive || active || hovered || p->mat.specular > 0.25f)
            {
                D2D1_ROUNDED_RECT inset = D2D1::RoundedRect(
                    D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f),
                    std::max(0.0f, float(radius) - 0.5f), std::max(0.0f, float(radius) - 0.5f));
                p->brush->SetColor(D2D1::ColorF(rimCol, rimAlpha / 255.0f));
                t->DrawRoundedRectangle(inset, p->brush.Get(), active ? 1.15f : 0.75f);
            }
        }
    }
    else
        rect(r, tint, radius);
}

void Canvas::pill(RECT r, unsigned topCol, unsigned botCol, int radius, int outlineAlpha, int fillAlpha)
{
    if (width(r) <= 0 || height(r) <= 0)
        return;
    if (auto t = p->t)
    {
        int effAlpha = p->usedGpuSurface ? fillAlpha : 255;
        D2D1_GRADIENT_STOP stops[] = {
            {0.0f, D2D1::ColorF(topCol, effAlpha / 255.0f)},
            {1.0f, D2D1::ColorF(botCol, effAlpha / 255.0f)}};
        ComPtr<ID2D1GradientStopCollection> cols;
        ComPtr<ID2D1LinearGradientBrush> grad;
        auto rr = D2D1::RoundedRect(area(r), float(radius), float(radius));
        if (SUCCEEDED(t->CreateGradientStopCollection(stops, 2, &cols)) &&
            SUCCEEDED(t->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({float(r.left), float(r.top)},
                                                    {float(r.left), float(r.bottom)}),
                cols.Get(), &grad)))
            t->FillRoundedRectangle(rr, grad.Get());
        else
            rect(r, topCol, radius, 0, effAlpha);
        if (outlineAlpha > 0)
        {
            p->brush->SetColor(D2D1::ColorF(p->mat.rimTop, std::min(96, outlineAlpha) / 255.0f));
            t->DrawRoundedRectangle(
                D2D1::RoundedRect(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f),
                                  std::max(0.0f, float(radius) - 0.5f),
                                  std::max(0.0f, float(radius) - 0.5f)),
                p->brush.Get(), 0.75f);
        }
    }
    else
        rect(r, topCol, radius);
}

void Canvas::radialGlow(POINT center, int radius, unsigned color, int alpha)
{
    if (!p->t || radius <= 0 || alpha <= 0)
        return;
    D2D1_GRADIENT_STOP stops[] = {
        {0.0f, D2D1::ColorF(color, std::clamp(alpha, 0, 255) / 255.0f)},
        {1.0f, D2D1::ColorF(color, 0.0f)}};
    ComPtr<ID2D1GradientStopCollection> cols;
    ComPtr<ID2D1RadialGradientBrush> rad;
    if (SUCCEEDED(p->t->CreateGradientStopCollection(stops, 2, &cols)) &&
        SUCCEEDED(p->t->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(float(center.x), float(center.y)), {0, 0},
                                                float(radius), float(radius)),
            cols.Get(), &rad)))
    {
        p->t->FillEllipse(D2D1::Ellipse({float(center.x), float(center.y)}, float(radius), float(radius)),
                          rad.Get());
    }
}

void Canvas::gradientSlider(RECT r, double frac, unsigned leftCol, unsigned midCol, unsigned rightCol,
                            unsigned knobCol)
{
    int tw = width(r), th = height(r);
    if (tw < 12 || th < 4)
        return;
    double cl = std::clamp(frac, 0.0, 1.0);
    int trackH = std::clamp(th / 3, 5, 7);
    int ty = (r.top + r.bottom - trackH) / 2;
    RECT track{r.left, ty, r.right, ty + trackH};
    int tr = trackH / 2;
    rect(track, p->mat.line, tr, 0, p->mat.darkInk ? 185 : 140);

    int fillW = std::max(trackH, int(std::lround(tw * cl)));
    RECT fillR{r.left, ty, std::min(r.right, r.left + fillW), ty + trackH};
    if (auto t = p->t)
    {
        unsigned c0 = blend(leftCol, midCol, 35);
        unsigned c1 = midCol;
        unsigned c2 = blend(midCol, rightCol, 45);
        D2D1_GRADIENT_STOP stops[] = {
            {0.0f, D2D1::ColorF(c0, 0.94f)},
            {0.58f, D2D1::ColorF(c1, 0.96f)},
            {1.0f, D2D1::ColorF(c2, 0.98f)}};
        ComPtr<ID2D1GradientStopCollection> cols;
        ComPtr<ID2D1LinearGradientBrush> grad;
        if (SUCCEEDED(t->CreateGradientStopCollection(stops, 3, &cols)) &&
            SUCCEEDED(t->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties({float(r.left), float(ty)}, {float(r.right), float(ty)}),
                cols.Get(), &grad)))
        {
            t->FillRoundedRectangle(D2D1::RoundedRect(area(fillR), float(tr), float(tr)), grad.Get());
        }
        else
            rect(fillR, midCol, tr);
    }
    else
        rect(fillR, midCol, tr);

    int kr = std::clamp(th / 2, 6, 8);
    int kx = std::clamp(r.left + fillW, r.left + kr, r.right - kr);
    int ky = (r.top + r.bottom) / 2;
    ellipse({kx - kr - 1, ky - kr, kx + kr + 1, ky + kr + 2}, 0x000000, 0, 48);
    ellipse({kx - kr, ky - kr, kx + kr, ky + kr}, knobCol, 0, 252);
}

void Canvas::switchPill(RECT r, bool on, unsigned accent, unsigned fg)
{
    int h0 = height(r), w0 = width(r);
    if (w0 < 20 || h0 < 12)
        return;
    int rad = h0 / 2;
    if (on)
        pill(r, blend(accent, 0x22d3ee, 45), blend(accent, 0x7c3aed, 45), rad, 195, 215);
    else
        rect(r, p->mat.line, rad, 1, 200);
    int pad = std::max(2, h0 / 6);
    int kd = h0 - 2 * pad;
    int kx = on ? (r.right - pad - kd) : (r.left + pad);
    ellipse({kx, r.top + pad, kx + kd, r.top + pad + kd}, on ? 0xffffff : blend(fg, p->mat.bg, 25), 0, 245);
}

void Canvas::waveform(RECT r, const float* levels, int count, unsigned leftCol, unsigned rightCol, bool active)
{
    if (!levels || count <= 0 || width(r) < 8 || height(r) < 6)
        return;
    int n = std::min(count, 24);
    int slot = std::max(3, width(r) / n);
    int bw = std::max(2, slot - std::max(1, slot / 3));
    int x0 = r.left + (width(r) - n * slot + (slot - bw)) / 2;
    int midY = (r.top + r.bottom) / 2;
    int maxH = std::max(4, height(r) - 2);
    for (int i = 0; i < n; ++i)
    {
        float lv = active ? std::clamp(levels[i], 0.14f, 1.0f) : 0.16f;
        int bh = std::max(3, int(std::lround(maxH * lv)));
        unsigned col = blend(leftCol, rightCol, n > 1 ? (i * 100) / (n - 1) : 50);
        rect({x0 + i * slot, midY - bh / 2, x0 + i * slot + bw, midY + (bh + 1) / 2}, col, bw / 2, 0,
             active ? 235 : 140);
    }
}

void Canvas::diamond(POINT center, int radius, unsigned coreCol, unsigned glowCol)
{
    if (radius < 2)
        return;
    radialGlow(center, radius + std::max(2, radius / 2), glowCol, 34);
    if (auto t = p->t)
    {
        ComPtr<ID2D1Factory> fac;
        t->GetFactory(&fac);
        ComPtr<ID2D1PathGeometry> star;
        ComPtr<ID2D1GeometrySink> sink;
        float r = float(radius), in = r * 0.28f, cx = float(center.x), cy = float(center.y);
        if (fac && SUCCEEDED(fac->CreatePathGeometry(&star)) && SUCCEEDED(star->Open(&sink)))
        {
            sink->BeginFigure({cx, cy - r}, D2D1_FIGURE_BEGIN_FILLED);
            sink->AddQuadraticBezier({{cx + in * 0.65f, cy - in * 0.65f}, {cx + r, cy}});
            sink->AddQuadraticBezier({{cx + in * 0.65f, cy + in * 0.65f}, {cx, cy + r}});
            sink->AddQuadraticBezier({{cx - in * 0.65f, cy + in * 0.65f}, {cx - r, cy}});
            sink->AddQuadraticBezier({{cx - in * 0.65f, cy - in * 0.65f}, {cx, cy - r}});
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close()))
            {
                p->brush->SetColor(D2D1::ColorF(coreCol, 0.96f));
                t->FillGeometry(star.Get(), p->brush.Get());
            }
        }
    }
    else
    {
        POINT pts[4] = {{center.x, center.y - radius},
                        {center.x + radius, center.y},
                        {center.x, center.y + radius},
                        {center.x - radius, center.y}};
        polygon(pts, 4, coreCol);
    }
}

void Canvas::line(POINT a, POINT b, unsigned color, int thickness, int alpha)
{
    if (auto t = p->t)
    {
        p->brush->SetColor(D2D1::ColorF(color, std::clamp(alpha, 0, 255) / 255.f));
        t->DrawLine(D2D1::Point2F(float(a.x), float(a.y)), D2D1::Point2F(float(b.x), float(b.y)),
                    p->brush.Get(), float(std::max(1, thickness)));
    }
    else
    {
        auto pen = CreatePen(PS_SOLID, std::max(1, thickness), rgb(color));
        auto old = SelectObject(p->dc, pen);
        MoveToEx(p->dc, a.x, a.y, nullptr);
        LineTo(p->dc, b.x, b.y);
        SelectObject(p->dc, old);
        DeleteObject(pen);
    }
}

void Canvas::polygon(const POINT* pts, int count, unsigned color, int alpha)
{
    if (!pts || count < 3)
        return;
    if (auto t = p->t)
    {
        ComPtr<ID2D1Factory> fac;
        t->GetFactory(&fac);
        ComPtr<ID2D1PathGeometry> geo;
        ComPtr<ID2D1GeometrySink> sink;
        if (fac && SUCCEEDED(fac->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink)))
        {
            sink->BeginFigure(D2D1::Point2F(float(pts[0].x), float(pts[0].y)), D2D1_FIGURE_BEGIN_FILLED);
            for (int i = 1; i < count; ++i)
                sink->AddLine(D2D1::Point2F(float(pts[i].x), float(pts[i].y)));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            if (SUCCEEDED(sink->Close()))
            {
                p->brush->SetColor(D2D1::ColorF(color, std::clamp(alpha, 0, 255) / 255.f));
                t->FillGeometry(geo.Get(), p->brush.Get());
            }
        }
    }
    else
    {
        auto b = SelectObject(p->dc, GetStockObject(DC_BRUSH));
        auto pen = SelectObject(p->dc, GetStockObject(NULL_PEN));
        SetDCBrushColor(p->dc, rgb(color));
        Polygon(p->dc, pts, count);
        SelectObject(p->dc, b);
        SelectObject(p->dc, pen);
    }
}

void Canvas::ellipse(RECT r, unsigned color, int outline, int alpha)
{
    if (auto t = p->t)
    {
        p->brush->SetColor(D2D1::ColorF(color, std::clamp(alpha, 0, 255) / 255.f));
        D2D1_ELLIPSE e{D2D1::Point2F((r.left + r.right) / 2.f, (r.top + r.bottom) / 2.f),
                       width(r) / 2.f, height(r) / 2.f};
        if (outline)
            t->DrawEllipse(e, p->brush.Get(), float(outline));
        else
            t->FillEllipse(e, p->brush.Get());
    }
    else
    {
        auto b = SelectObject(p->dc, GetStockObject(outline ? NULL_BRUSH : DC_BRUSH));
        auto pen = SelectObject(p->dc, GetStockObject(outline ? DC_PEN : NULL_PEN));
        SetDCBrushColor(p->dc, rgb(color));
        SetDCPenColor(p->dc, rgb(color));
        Ellipse(p->dc, r.left, r.top, r.right, r.bottom);
        SelectObject(p->dc, b);
        SelectObject(p->dc, pen);
    }
}

void Canvas::label(RECT r, const wstring& s, int size, unsigned color, bool center, bool glyph, bool bold,
                   int alpha)
{
    auto family = glyph ? L"Segoe Fluent Icons" : face(app.cfg.fontFamily);
    if (auto t = p->t)
    {
        auto& d = renderer();
        int key = app.cfg.fontFamily * 4096 + size * 8 + glyph * 4 + bold * 2 + center;
        if (d.fonts.size() > 64)
            d.fonts.clear();
        auto& f = d.fonts[key];
        if (!f)
        {
            if (FAILED(d.dw->CreateTextFormat(
                    family, nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                    DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, float(size), L"", &f)))
                return;
            f->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            if (!glyph)
            {
                ComPtr<IDWriteInlineObject> ellipsis;
                DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                if (SUCCEEDED(d.dw->CreateEllipsisTrimmingSign(f.Get(), &ellipsis)))
                    f->SetTrimming(&trim, ellipsis.Get());
            }
        }
        // Subtle contrast shadow halo on Clear / Fully Transparent glass over bright/busy wallpapers
        if (p->mat.textHalo && alpha > 120)
        {
            RECT sr = r;
            OffsetRect(&sr, 0, 1);
            p->brush->SetColor(D2D1::ColorF(p->mat.darkInk ? 0xffffff : 0x000000, 0.36f));
            t->DrawText(s.c_str(), UINT32(s.size()), f.Get(), area(sr), p->brush.Get(),
                        D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        p->brush->SetColor(D2D1::ColorF(color, std::clamp(alpha, 0, 255) / 255.f));
        t->DrawText(s.c_str(), UINT32(s.size()), f.Get(), area(r), p->brush.Get(),
                    D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    else
    {
        auto f = CreateFontW(-size, 0, 0, 0, bold ? 600 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                             CLEARTYPE_QUALITY, 0, family);
        auto old = SelectObject(p->dc, f);
        SetTextColor(p->dc, rgb(color));
        DrawTextW(p->dc, s.c_str(), -1, &r,
                  DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER | DT_NOPREFIX | (center ? DT_CENTER : 0));
        SelectObject(p->dc, old);
        DeleteObject(f);
    }
}

void clearIconBitmaps()
{
    renderer().bitmaps.clear();
}

void shape(HWND h, int radius, int opacity, GlassShape glassShape)
{
    bool isFramed = (GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION) != 0;
    bool useComp =
        !isFramed && !lite() && !app.cfg.highContrast && !app.cfg.reducedTransparency && glassAvailable();
    if (useComp)
    {
        SetWindowRgn(h, nullptr, TRUE);
        if (!(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP))
        {
            MARGINS m{-1, -1, -1, -1};
            DwmExtendFrameIntoClientArea(h, &m);
        }
        DWORD pref = 1; // DWMWCP_DONOTROUND (DComp geometric clip handles subpixel rounded corners)
        DWORD border = 0xFFFFFFFEu; // DWMWA_COLOR_NONE
        DWORD backdropType = 1;     // DWMSBT_NONE
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
        DwmSetWindowAttribute(h, DWMWA_BORDER_COLOR, &border, sizeof border);
        DwmSetWindowAttribute(h, DWMWA_SYSTEMBACKDROP_TYPE, &backdropType, sizeof backdropType);
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        glassAttach(h, radius, resolveGlass(app.cfg, mon, bounds(h)), glassShape);
        glassSetOpacity(h, 1.0f, 0);
        auto ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if (ex & WS_EX_LAYERED)
            SetWindowLongPtrW(h, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        return;
    }
    if (isFramed)
    {
        DWORD pref = 2; // DWMWCP_ROUND
        DWORD backdropType = (app.cfg.highContrast || app.cfg.reducedTransparency) ? 1 : 2; // DWMSBT_MAINWINDOW
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
        DwmSetWindowAttribute(h, DWMWA_SYSTEMBACKDROP_TYPE, &backdropType, sizeof backdropType);
    }

    glassDetach(h);
    bool pillRgn = radius > 16 && (h != app.panel && h != app.fly && h != app.studio);
    if (pillRgn)
    {
        auto r = bounds(h);
        int d = 2 * radius;
        HRGN region = CreateRoundRectRgn(0, 0, width(r) + 1, height(r) + 1, d, d);
        if (!SetWindowRgn(h, region, TRUE))
            DeleteObject(region);
        DWORD pref = 1;
        DWORD border = 0xFFFFFFFEu;
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
        DwmSetWindowAttribute(h, DWMWA_BORDER_COLOR, &border, sizeof border);
    }
    else
    {
        SetWindowRgn(h, nullptr, TRUE);
        DWORD pref = radius <= 0 ? 1 : radius <= 8 ? 3 : 2;
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
    }
    DWORD backdropType = 1;
    DwmSetWindowAttribute(h, DWMWA_SYSTEMBACKDROP_TYPE, &backdropType, sizeof backdropType);
    auto ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if (opacity < 100)
    {
        if (!(ex & WS_EX_LAYERED))
            SetWindowLongPtrW(h, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(h, 0, BYTE(255 * opacity / 100), LWA_ALPHA);
    }
    else if (ex & WS_EX_LAYERED)
        SetWindowLongPtrW(h, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
}
