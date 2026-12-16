#pragma once
#include "app.h"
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
    Palette c;
    int dpi, w, ht;
    HitMap& hit;
    unsigned muted, line, tile, fill;
    vector<Icon> keep;
    Canvas g;
    Surface(HWND h, HitMap& map)
        : c(palette(app.cfg)), dpi(GetDpiForWindow(h)), w(MulDiv(client(h).right, 96, dpi)),
          ht(MulDiv(client(h).bottom, 96, dpi)), hit(map), muted(blend(c.fg, c.end, 34)),
          line(blend(c.end, c.fg, 14)), tile(blend(c.bg, c.fg, 6)), fill(blend(c.end, c.accent, 19)),
          g(h, c, app.cfg.profile)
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
    unsigned tone(int n)const {
        constexpr unsigned colors[]={0x80dccc,0x91bcff,0xe0acff,0xffcf89,0xff9dac};
        return blend(colors[n%5],c.fg,c.fg<0x808080?54:4);
    }
    void card(int x,int y,int width,int height,unsigned color,int radius=17){
        if(app.cfg.shade && !lite()){
            rect(x,y+2,width,height,blend(c.end,0,app.cfg.shade*5),radius);
        }
        rect(x,y,width,height,color,radius);
        if(!lite()) rect(x+1,y+1,width-2,height-2,blend(color,c.fg,6),radius-1,1);
    }
    void button(int id, int x, int y, int width, int height, const wstring& name, bool on = false,
                bool symbol = false, int size = 13)
    {
        hit.add(id, r(x, y, width, height));
        rect(x, y, width, height,
             on                ? c.accent
             : hit.hover == id ? fill
                               : tile,
             std::min({c.curve, height / 2, width==height ? 22:11}));
        g.label(r(x, y, width, height), name, px(size), on ? c.bg : c.fg, true, symbol, true);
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
    return !lite() && app.cfg.motion && !(app.cfg.profile == 1 && batterySavingMode()) &&
           SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0) && on;
}
inline UINT frameMs(HWND h = nullptr)
{
    if (app.cfg.profile != 2)
        return 16;
    DEVMODEW dm{sizeof dm};
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency >= 60)
        return UINT(std::clamp(1000 / int(std::min<DWORD>(144, dm.dmDisplayFrequency)), 7, 16));
    (void)h;
    return 10;
}
void showOsd(const wchar_t* glyph, const wstring& label, int percent = -1, unsigned tint = 0);
inline void darkTitle(HWND h)
{
    BOOL dark = palette(app.cfg).fg > 0x808080;
    DwmSetWindowAttribute(h, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
}
inline void reveal(HWND h, int opacity = 100, bool passive = false)
{
    darkTitle(h);
    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | (passive ? SWP_NOACTIVATE : 0));
    if (!passive)
        SetForegroundWindow(h);
    UpdateWindow(h);
    if (motionEnabled())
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
    auto t = GetTickCount64() - ULONG_PTR(GetPropW(h, L"AuraFade"));
    auto opacity = ULONG_PTR(GetPropW(h, L"AuraOpacity"));
    double a = std::min(1.,double(t)/std::max(75,app.cfg.motion));
    SetLayeredWindowAttributes(h,0,BYTE((200+55*(1-std::pow(1-a,3)))*opacity/100),LWA_ALPHA);
    if(a>=1)
    {
        KillTimer(h, 42);
        RemovePropW(h, L"AuraFade");
        RemovePropW(h, L"AuraOpacity");
    }
}
