#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include "app.h"
#include "devices.h"

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWA_BORDER_COLOR 34
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#endif

std::optional<unsigned> wallpaper();
Palette palette(const Settings& s)
{
    extern bool windowsLight;
    auto p = themes[s.syncTheme ? (windowsLight ? 3 : 0) : s.theme];
    DWORD c;
    BOOL opaque;
    if ((s.accent || s.theme == 10) && SUCCEEDED(DwmGetColorizationColor(&c, &opaque)))
    {
        p.accent = blend(c, p.fg, 45);
        if (s.theme == 10 && !s.syncTheme)
        {
            // Avoid image or file operations on the paint path.
            extern std::optional<unsigned> wallpaperColor;
            auto color = wallpaperColor.value_or(c & 0xffffff);
            p.end = blend(0x131626, color, 33);
            p.bg = blend(0x080d18, color, 15);
            p.accent = blend(color, p.fg, 60);
        }
    }
    // Blend custom colors into the palette to protect foreground contrast.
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
    std::map<HICON, ComPtr<ID2D1Bitmap>> bitmaps;
    bool hardware = false;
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
        if (hardware != (app.cfg.profile == 2))
        {
            target.Reset();
            bitmaps.clear();
            hardware = app.cfg.profile == 2;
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
        return nullptr;
    }
    ID2D1Bitmap* iconBitmap(ID2D1DCRenderTarget* t, HICON h)
    {
        if (!t || !wic || !h)
            return nullptr;
        if (auto it = bitmaps.find(h); it != bitmaps.end())
            return it->second.Get();
        if (bitmaps.size() >= 96)
            bitmaps.clear();
        ComPtr<IWICBitmap> wicBmp;
        ComPtr<IWICFormatConverter> conv;
        ComPtr<ID2D1Bitmap> d2Bmp;
        if (SUCCEEDED(wic->CreateBitmapFromHICON(h, &wicBmp)) &&
            SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
            SUCCEEDED(conv->Initialize(wicBmp.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                       nullptr, 0, WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(t->CreateBitmapFromWicBitmap(conv.Get(), &d2Bmp)))
        {
            return (bitmaps[h] = d2Bmp).Get();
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
    RECT r;
    HDC out, dc;
    HBITMAP bmp;
    HGDIOBJ old;
    ID2D1DCRenderTarget* t = nullptr;
    ComPtr<ID2D1SolidColorBrush> brush;
    vector<std::pair<RECT, HICON>> icons;
    Impl(HWND w)
        : h(w), r(client(w)), out(BeginPaint(w, &ps)), dc(CreateCompatibleDC(out)),
          bmp(CreateCompatibleBitmap(out, width(r), height(r))), old(SelectObject(dc, bmp))
    {
    }
};
Canvas::Canvas(HWND h, Palette c, int quality) : p(std::make_unique<Impl>(h))
{
    auto& a = *p;
    SetBkMode(a.dc, TRANSPARENT);
    if (quality)
        a.t = renderer().bind(a.dc, a.r);
    if (a.t)
    {
        if (FAILED(a.t->CreateSolidColorBrush(D2D1::ColorF(c.bg), &a.brush)))
            a.t = nullptr;
    }
    if (!a.t)
    {
        rect(a.r, c.bg);
        return;
    }
    auto t = a.t;
    t->BeginDraw();
    t->Clear(D2D1::ColorF(c.bg));
    D2D1_GRADIENT_STOP stops[] = {{0, D2D1::ColorF(c.bg)}, {1, D2D1::ColorF(c.end)}};
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> gradient;
    if (SUCCEEDED(t->CreateGradientStopCollection(stops, 2, &collection)) &&
        SUCCEEDED(t->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({float(a.r.right),0}, {float(a.r.right)*.28f, float(a.r.bottom)}),
            collection.Get(), &gradient)))
        t->FillRectangle(area(a.r), gradient.Get());
    extern std::array<unsigned, 576> backdrop;
    extern std::optional<unsigned> wallpaperColor;
    bool batterySaver = queryBattery(false).saver;
    if (app.cfg.blur && wallpaperColor && !lite() && !batterySaver &&
        (app.cfg.theme == 10 || app.cfg.profile == 2 || app.cfg.blur >= 2))
    {
        ComPtr<ID2D1Bitmap> image;
        auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        float blurAlpha = app.cfg.theme == 10 ? (quality == 2 ? .24f : .16f)
                                              : (app.cfg.blur == 3 ? .14f : app.cfg.blur == 2 ? .09f : .05f);
        if (SUCCEEDED(t->CreateBitmap({24, 24}, backdrop.data(), 96, props, &image)))
            t->DrawBitmap(image.Get(), area(a.r), blurAlpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
    if (quality && !batterySaver)
    {
        // Subtle top frosted specular sheen matching macOS glass depth.
        p->brush->SetColor(D2D1::ColorF(c.fg, c.fg < 0x808080 ? 0.25f : 0.06f));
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
            if (auto bmp = renderer().iconBitmap(a.t, i))
                a.t->DrawBitmap(bmp, area(r), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            else
                fallback.push_back({r, i});
        }
        if (FAILED(a.t->EndDraw()))
        {
            renderer().target.Reset();
            renderer().bitmaps.clear();
            InvalidateRect(a.h, nullptr, FALSE);
        }
    }
    else
        fallback = std::move(a.icons);
    for (auto [r, i] : fallback)
        DrawIconEx(a.dc, r.left, r.top, i, width(r), height(r), 0, nullptr, DI_NORMAL);
    auto r = a.ps.rcPaint;
    BitBlt(a.out, r.left, r.top, width(r), height(r), a.dc, r.left, r.top, SRCCOPY);
    SelectObject(a.dc, a.old);
    DeleteObject(a.bmp);
    DeleteDC(a.dc);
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
        ComPtr<ID2D1PathGeometry> geo;
        ComPtr<ID2D1GeometrySink> sink;
        if (SUCCEEDED(renderer().d2->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink)))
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
void Canvas::label(RECT r, const wstring& s, int size, unsigned color, bool center, bool glyph, bool bold, int alpha)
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
void shape(HWND h, int radius, int opacity)
{
    bool pillRgn = radius > 16 && (h != app.panel && h != app.fly && h != app.studio);
    if (pillRgn)
    {
        auto r = bounds(h);
        int d = 2 * radius;
        HRGN region = CreateRoundRectRgn(0, 0, width(r) + 1, height(r) + 1, d, d);
        if (!SetWindowRgn(h, region, TRUE))
            DeleteObject(region);
        // Suppress DWM 8px rounding, bright frame border, and rectangular backdrop sheet behind SetWindowRgn.
        DWORD pref = 1;       // DWMWCP_DONOTROUND
        DWORD border = 0xFFFFFFFEu; // DWMWA_COLOR_NONE
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
        DwmSetWindowAttribute(h, DWMWA_BORDER_COLOR, &border, sizeof border);
    }
    else
    {
        SetWindowRgn(h, nullptr, TRUE);
        DWORD pref = radius <= 0 ? 1 /*DWMWCP_DONOTROUND*/ : radius <= 8 ? 3 /*DWMWCP_ROUNDSMALL*/ : 2 /*DWMWCP_ROUND*/;
        DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
    }
    DWORD backdropType = 1; // DWMSBT_NONE: Canvas paints opaque glass; avoids unclipped Acrylic corner bleed.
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
