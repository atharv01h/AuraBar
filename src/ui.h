#pragma once
#include "app.h"
#include "glass.h"
#include "layers.h"
#include "motion.h"
struct HitMap
{
    vector<std::pair<int, RECT>> boxes;
    int hover = -1;
    void add(int id, RECT area) { boxes.emplace_back(id, area); }
    int hit(POINT p) const
    {
        for (auto it = boxes.rbegin(); it != boxes.rend(); ++it)
            if (inside(it->second, p))
                return it->first;
        return -1;
    }
    void track(HWND h, LPARAM lp, bool leave = false)
    {
        int i = leave ? -1 : hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        if (!leave)
        {
            TRACKMOUSEEVENT e{sizeof e, TME_LEAVE, h, 0};
            TrackMouseEvent(&e);
        }
        if (hover != i)
        {
            hover = i;
            redraw(h);
        }
    }
};
struct Surface
{
    GlassMaterial mat;
    Palette c;
    int dpi, w, ht;
    HitMap& hit;
    unsigned muted, line, tile, fill;
    vector<Icon> keep;
    Canvas g;
    Surface(HWND h, HitMap& map, int cornerRadius = -1, POINT pointer = {-1, -1},
            GlassShape glassShape = GlassShape::Rounded, const RECT* activeShapeRectPx = nullptr)
        : mat(resolveGlass(app.cfg, MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), bounds(h))),
          c([&] {
              auto p = palette(app.cfg);
              p.bg = mat.bg;
              p.end = mat.end;
              p.fg = mat.fg;
              p.accent = mat.accent;
              return p;
          }()),
          dpi(GetDpiForWindow(h)), w(MulDiv(client(h).right, 96, dpi)),
          ht(MulDiv(client(h).bottom, 96, dpi)), hit(map), muted(mat.muted), line(mat.line),
          tile(mat.cardBg), fill(blend(mat.cardBg, mat.accent, 22)),
          g(h, c, app.cfg.profile, cornerRadius >= 0 ? scale(cornerRadius, dpi) : -1, pointer, glassShape,
            activeShapeRectPx)
    {
        hit.boxes.clear();
    }
    int px(int x) const { return scale(x, dpi); }
    RECT r(int x, int y, int width, int height) const
    {
        return {px(x), px(y), px(x + width), px(y + height)};
    }
    void rect(int x, int y, int width, int height, unsigned color, int curve = 0, int outline = 0,
              int alpha = 255)
    {
        if (width > 0 && height > 0)
            g.rect(r(x, y, width, height), color, px(curve), px(outline), alpha);
    }
    void stroke(int x1, int y1, int x2, int y2, unsigned color, int thickness = 1, int alpha = 255)
    {
        g.line({px(x1), px(y1)}, {px(x2), px(y2)}, color, std::max(1, px(thickness)), alpha);
    }
    void polygon(const POINT* pts, int count, unsigned color, int alpha = 255)
    {
        vector<POINT> scaled(count);
        for (int i = 0; i < count; ++i)
            scaled[i] = {px(pts[i].x), px(pts[i].y)};
        g.polygon(scaled.data(), count, color, alpha);
    }
    void ellipse(int x, int y, int width, int height, unsigned color, int outline = 0, int alpha = 255)
    {
        if (width > 0 && height > 0)
            g.ellipse(r(x, y, width, height), color, px(outline), alpha);
    }
    void label(int x, int y, int width, int height, const wstring& text, int size, unsigned color,
               bool bold = false, bool center = false, int alpha = 255)
    {
        if (width > 0)
            g.label(r(x, y, width, height), text, px(size), color, center, false,
                    bold || (c.weight && size >= 14), alpha);
    }
    void glyph(int x, int y, int size, const wstring& mark, int font, unsigned color)
    {
        g.label(r(x, y, size, size), mark, px(font), color, true, true);
    }
    unsigned tone(int n) const
    {
        constexpr unsigned colors[] = {0x80dccc, 0x91bcff, 0xe0acff, 0xffcf89, 0xff9dac};
        return blend(colors[n % 5], c.fg, c.fg < 0x808080 ? 54 : 4);
    }
    void card(int x, int y, int width, int height, unsigned color, int radius = 17, bool active = false,
              bool hovered = false)
    {
        if (width <= 0 || height <= 0)
            return;
        g.glassCard(r(x, y, width, height), color, px(radius), lite() ? 0 : app.cfg.shade, active,
                    hovered || active, hovered);
    }
    void button(int id, int x, int y, int width, int height, const wstring& name, bool on = false,
                bool symbol = false, int size = 13)
    {
        hit.add(id, r(x, y, width, height));
        bool hovered = hit.hover == id;
        int rad = std::min({c.curve, height / 2, width == height ? 22 : 12});
        if (on)
            g.pill(r(x, y, width, height), blend(c.accent, mat.rimTop, hovered ? 18 : 8), c.accent, px(rad),
                   120, 240);
        else
            g.glassCard(r(x, y, width, height), hovered ? fill : tile, px(rad), 0, false, true, hovered);
        g.label(r(x, y, width, height), name, px(size), on ? (colorLuminance(c.accent) > 0.48 ? 0x090d16 : 0xffffff) : c.fg,
                true, symbol, true);
    }
    void gradientSlider(int x, int y, int width, int height, double frac)
    {
        g.gradientSlider(r(x, y, width, height), frac, mat.violetGlow, mat.cyanGlow, 0x34d399, 0xffffff);
    }
    void switchPill(int x, int y, int width, int height, bool on)
    {
        g.switchPill(r(x, y, width, height), on, mat.cyanGlow, c.fg);
    }
    void waveform(int x, int y, int width, int height, const float* levels, int count, bool active)
    {
        g.waveform(r(x, y, width, height), levels, count, mat.cyanGlow, mat.violetGlow, active);
    }
    void diamond(int cx, int cy, int radius)
    {
        g.diamond({px(cx), px(cy)}, px(radius), mat.darkInk ? c.fg : 0xeef6ff, mat.cyanGlow);
    }
    void image(const Item& item, int x, int y, int size)
    {
        if (auto i = itemIcon(item))
        {
            keep.push_back(i);
            g.icon(r(x, y, size, size), i.get());
        }
        else if (item.id == L"studio")
            g.icon(r(x, y, size, size), LoadIconW(module(), MAKEINTRESOURCEW(1)));
        else
            glyph(x, y, size,
                  item.kind == Kind::Setting  ? L"\uE713"
                  : item.kind == Kind::Folder ? L"\uE8B7"
                  : item.kind == Kind::Action ? L"\uE7E8"
                                              : L"\uE8A5",
                  size * 3 / 4, c.accent);
    }
};
#include "devices.h"
inline bool batterySavingMode()
{
    return queryBattery(false).saver;
}
inline bool motionEnabled()
{
    BOOL on = FALSE;
    return !lite() && app.cfg.motion && !app.cfg.reducedMotion &&
           !(app.cfg.profile == 1 && batterySavingMode()) &&
           SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0) && on;
}
inline UINT frameMs(HWND h = nullptr)
{
    return motion::displayIntervalMs(h, app.cfg.profile);
}
void showOsd(const wchar_t* glyph, const wstring& label, int percent = -1, unsigned tint = 0);
inline void darkTitle(HWND h)
{
    auto mat = resolveGlass(app.cfg);
    BOOL dark = !mat.darkInk;
    DwmSetWindowAttribute(h, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    if (GetWindowLongPtrW(h, GWL_STYLE) & WS_CAPTION)
    {
        COLORREF cap = rgb(mat.darkInk ? blend(mat.bg, 0xe8eef6, 48) : blend(mat.bg, 0x050811, 24));
        COLORREF txt = rgb(mat.fg);
        DwmSetWindowAttribute(h, 35, &cap, sizeof cap);
        DwmSetWindowAttribute(h, 36, &txt, sizeof txt);
    }
}
inline void reveal(HWND h, int opacity = 100, bool passive = false)
{
    darkTitle(h);
    SetWindowPos(h, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_SHOWWINDOW |
                     (passive ? SWP_NOACTIVATE : 0));
    layerSetState(h, true, false);
    layerRestack();
    if (!passive)
        SetForegroundWindow(h);
    InvalidateRect(h, nullptr, FALSE);
    UpdateWindow(h);
    if (glassIsAttached(h))
    {
        glassSetOpacity(h, 1.0f, motionEnabled() ? app.cfg.motion : 0);
        return;
    }
    if (motionEnabled() && !(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP))
    {
        SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) | WS_EX_LAYERED);
        SetPropW(h, L"AuraFade", HANDLE(ULONG_PTR(GetTickCount64())));
        SetPropW(h, L"AuraOpacity", HANDLE(ULONG_PTR(opacity)));
        SetLayeredWindowAttributes(h, 0, BYTE(opacity * 2), LWA_ALPHA);
        SetTimer(h, 42, frameMs(h), nullptr);
    }
}
inline void fade(HWND h)
{
    if (glassIsAttached(h))
    {
        KillTimer(h, 42);
        return;
    }
    auto t = GetTickCount64() - ULONG_PTR(GetPropW(h, L"AuraFade"));
    auto opacity = ULONG_PTR(GetPropW(h, L"AuraOpacity"));
    double a = std::min(1., double(t) / std::max(75, app.cfg.motion));
    SetLayeredWindowAttributes(h, 0, BYTE((200 + 55 * (1 - std::pow(1 - a, 3))) * opacity / 100), LWA_ALPHA);
    if (a >= 1)
    {
        KillTimer(h, 42);
        RemovePropW(h, L"AuraFade");
        RemovePropW(h, L"AuraOpacity");
    }
}
