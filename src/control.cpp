#include "devices.h"
#include "experience.h"
#include "hub.h"
#include "clip.h"
#include "layers.h"
#include "search.h"
#include "notch.h"
#include "telemetry.h"
#include <array>
#include <wincodec.h>
#include <powrprof.h>
void checkBrightness();
namespace
{
constexpr int InlineCalc = 13;
constexpr int InlineClip = 14;
struct Tile
{
    const wchar_t* name;
    const wchar_t* symbol;
    const wchar_t* page;
};
constexpr Tile tiles[] = {{L"Wi-Fi", L"\uE701", L"network-wifi"},
                          {L"Bluetooth", L"\uE702", L"bluetooth"},
                          {L"Night light", L"\uE708", L"nightlight"},
                          {L"Project", L"\uEBC6", L""},
                          {L"Volume mixer", L"\uE9E9", L"apps-volume"},
                          {L"Focus", L"\uE708", L"notifications"},
                          {L"Airplane", L"\uE709", L"network-airplanemode"},
                          {L"Hotspot", L"\uE88A", L"network-mobilehotspot"},
                          {L"VPN", L"\uE705", L"network-vpn"},
                          {L"Ethernet", L"\uE839", L"network-ethernet"},
                          {L"Display", L"\uE7F4", L"display"},
                          {L"Audio devices", L"\uE995", L"sound"},
                          {L"Power mode", L"\uE945", L"powersleep"},
                          {L"Accessibility", L"\uE776", L"easeofaccess-display"},
                          {L"Alerts & DND", L"\uEA8F", L"notifications"},
                          {L"Screenshot", L"\uE722", L""},
                          {L"Record screen", L"\uE714", L""},
                          {L"Cast", L"\uEC15", L""},
                          {L"Nearby share", L"\uE72D", L"crossdevice"},
                          {L"Battery saver", L"\uEBA4", L"batterysaver"},
                          {L"Microphone", L"\uE720", L"privacy-microphone"},
                          {L"System tray", L"\uE74A", L""},
                          {L"Task View", L"\uE7C4", L""},
                          {L"Desktop", L"\uE770", L""},
                          {L"Settings", L"\uE713", L""},
                          {L"Windows panel", L"\uE713", L""},
                          {L"Notifications", L"\uE7F4", L""},
                          {L"Windows Start", L"\uE80F", L""},
                          {L"Device list", L"\uE772", L"connecteddevices"},
                          {L"Battery use", L"\uE945", L"batterysaver-usagedetails"},
                          {L"Clipboard", L"\uE77F", L""},
                          {L"AuraHealth", L"\uE9D9", L""},
                          {L"AuraShield", L"\uEA18", L""},
                          {L"AuraPocket", L"\uE8B7", L""},
                          {L"AuraResume", L"\uE80A", L""},
                          {L"Calculator", L"\uE8EF", L""},
                          {L"Quick timer", L"\uE916", L""}};
int detailFor(int);
void captureScreenAction(HWND h)
{
    if (app.testing)
        return;
    HWND prevFly = app.fly;
    if (prevFly)
        ShowWindow(prevFly, SW_HIDE);
    Sleep(90);

    HMONITOR mon = MonitorFromPoint(cursor(), MONITOR_DEFAULTTONEAREST);
    RECT mr = work(mon, true);
    int w = std::max(1, width(mr)), ht = std::max(1, height(mr));
    HDC scr = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(scr);
    HBITMAP bmp = CreateCompatibleBitmap(scr, w, ht);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, w, ht, scr, mr.left, mr.top, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(nullptr, scr);

    bool copied = false;
    if (OpenClipboard(app.main))
    {
        EmptyClipboard();
        if (SetClipboardData(CF_BITMAP, bmp))
            copied = true;
        CloseClipboard();
    }

    wstring savedPath;
    wstring dir = known(FOLDERID_Pictures);
    if (local(dir))
    {
        dir += L"\\Screenshots";
        CreateDirectoryW(dir.c_str(), nullptr);
        SYSTEMTIME st{};
        GetLocalTime(&st);
        wchar_t fname[96]{};
        swprintf_s(fname, L"\\AuraBar_%04d%02d%02d_%02d%02d%02d.png", st.wYear, st.wMonth, st.wDay, st.wHour,
                   st.wMinute, st.wSecond);
        savedPath = dir + fname;
        ComPtr<IWICImagingFactory> fac;
        ComPtr<IWICBitmap> wb;
        ComPtr<IWICStream> ws;
        ComPtr<IWICBitmapEncoder> enc;
        ComPtr<IWICBitmapFrameEncode> frm;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&fac))) &&
            SUCCEEDED(fac->CreateBitmapFromHBITMAP(bmp, nullptr, WICBitmapIgnoreAlpha, &wb)) &&
            SUCCEEDED(fac->CreateStream(&ws)) &&
            SUCCEEDED(ws->InitializeFromFilename(savedPath.c_str(), GENERIC_WRITE)) &&
            SUCCEEDED(fac->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) &&
            SUCCEEDED(enc->Initialize(ws.Get(), WICBitmapEncoderNoCache)) &&
            SUCCEEDED(enc->CreateNewFrame(&frm, nullptr)) && SUCCEEDED(frm->Initialize(nullptr)) &&
            SUCCEEDED(frm->WriteSource(wb.Get(), nullptr)) && SUCCEEDED(frm->Commit()) &&
            SUCCEEDED(enc->Commit()))
        {
        }
        else
            savedPath.clear();
    }

    if (!copied)
        DeleteObject(bmp);
    if (prevFly && IsWindow(prevFly))
        ShowWindow(prevFly, SW_SHOWNA);
    playCue(ShotTone);
    pushEvent(Time, L"Screenshot captured",
              savedPath.empty() ? L"Copied to clipboard" : L"Saved & copied to clipboard", ShotTone, false);
    if (app.cfg.notch)
        notchNotifyEvent(L"Screenshot Captured", savedPath.empty() ? L"Copied to clipboard" : savedPath,
                         0x38bdf8, false);
    (void)h;
}
void page(const wchar_t* target)
{
    if (app.fly)
        DestroyWindow(app.fly);
    openItem(app.main, Item(L"Settings", L"ms-settings:" + wstring(target), L"Settings", Kind::Setting));
}
void tileAction(int n)
{
    if (n < 0 || n >= int(std::size(tiles)))
        return;
    if (n == 7)
    {
        toggleHotspot(app.fly);
        redraw(app.fly);
        return;
    }
    if (n == 15)
    {
        captureScreenAction(app.fly);
        return;
    }
    if (detailFor(n) >= 0)
        return showDetail(detailFor(n));
    if (n == 6)
    {
        toggleAirplane(app.fly);
        redraw(app.fly);
        return;
    }
    if (n == 19)
    {
        auto b = queryBattery(false);
        if (!b.present)
            return warn(app.fly, L"No battery detected.");
        if (b.acOnline)
            return showDetail(Power);
        if (!setBatterySaver(!b.saver) && !app.testing)
            page(L"batterysaver");
        for (auto& bar : app.bars)
            redraw(bar->h);
        redraw(app.fly);
        return;
    }
    if (n == 2)
        return showDetail(Display);
    if (n == 13 && !app.testing)
    {
        Menu m;
        m.add(1, L"Magnifier  (Win + +)");
        m.add(2, L"Toggle High Contrast");
        m.add(3, L"Accessibility display settings  ↗");
        app.menu = true;
        int c = m.show(app.fly);
        app.menu = false;
        if (c == 1)
            systemShortcut(VK_OEM_PLUS);
        else if (c == 2)
            toggleHighContrast(app.fly);
        else if (c == 3)
            page(L"easeofaccess-display");
        return;
    }
    if (app.fly)
        DestroyWindow(app.fly);
    if (app.testing)
        return;
    if (n >= 31 && n <= 34)
    {
        hub::open(n == 31 ? hub::Health : n == 32 ? hub::Shield : n == 33 ? hub::Pocket : hub::Resume);
        return;
    }
    if (n == 30)
        return keys(VK_LWIN, 'V');
    switch (n)
    {
    case 3:
        keys(VK_LWIN, 'P');
        break;
    case 15:
        playCue(ShotTone);
        systemShortcut('S');
        break;
    case 16:
        systemShortcut('R');
        break;
    case 17:
        keys(VK_LWIN, 'K');
        break;
    case 21:
        keys(VK_LWIN, 'B');
        break;
    case 22:
        keys(VK_LWIN, VK_TAB);
        break;
    case 23:
        keys(VK_LWIN, 'D');
        break;
    case 25:
        keys(VK_LWIN, 'A');
        break;
    case 26:
        keys(VK_LWIN, 'N');
        break;
    case 27:
        keys(VK_CONTROL, VK_ESCAPE);
        break;
    default:
        page(tiles[n].page);
    }
}
int mode = 0, month = 0, press = -1, brightnessDraft = -1, displaySlideIdx = -1;
bool editing = false;
HitMap map;
wstring notice;
wstring calcExpr;
int clipScrollPos = 0;

vector<ControlModule>& ensuredModules()
{
    if (app.cfg.modules.empty())
    {
        for (int tid : app.cfg.tiles)
            app.cfg.modules.push_back({tid, (tid == 0 || tid == 1) ? 2 : 1});
    }
    return app.cfg.modules;
}

void saveModules(vector<ControlModule> next)
{
    auto prevM = app.cfg.modules;
    auto prevT = app.cfg.tiles;
    app.cfg.modules = std::move(next);
    app.cfg.tiles.clear();
    for (const auto& m : app.cfg.modules)
        app.cfg.tiles.push_back(m.id);
    if (!app.studio && !app.testing && !saveSettings(config(), app.cfg))
    {
        app.cfg.modules = prevM;
        app.cfg.tiles = prevT;
        warn(app.fly, L"Unable to save Control Center layout.");
    }
    redraw(app.fly);
}

struct PackedMod
{
    int index = 0;
    int col = 0, row = 0, wCols = 1, hRows = 1;
};

int packModules(const vector<ControlModule>& mods, vector<PackedMod>& out)
{
    out.clear();
    vector<std::array<bool, 4>> grid;
    auto ensureRows = [&](int rCount) {
        while (int(grid.size()) < rCount)
            grid.push_back({false, false, false, false});
    };
    int maxRow = 1;
    for (int i = 0; i < int(mods.size()); ++i)
    {
        int wc = mods[i].span >= 2 ? 2 : 1;
        int hr = mods[i].span == 4 ? 2 : 1;
        bool placed = false;
        for (int r = 0; !placed; ++r)
        {
            ensureRows(r + hr);
            for (int c = 0; c <= 4 - wc; ++c)
            {
                bool freeCell = true;
                for (int dr = 0; dr < hr && freeCell; ++dr)
                    for (int dc = 0; dc < wc && freeCell; ++dc)
                        if (grid[r + dr][c + dc])
                            freeCell = false;
                if (freeCell)
                {
                    for (int dr = 0; dr < hr; ++dr)
                        for (int dc = 0; dc < wc; ++dc)
                            grid[r + dr][c + dc] = true;
                    out.push_back({i, c, r, wc, hr});
                    maxRow = std::max(maxRow, r + hr);
                    placed = true;
                    break;
                }
            }
        }
    }
    return maxRow;
}

void choices()
{
    Menu m;
    const auto& mods = ensuredModules();
    for (size_t i = 0; i < std::size(tiles); i++)
    {
        bool present = std::any_of(mods.begin(), mods.end(), [&](const ControlModule& cm) { return cm.id == int(i); });
        m.add(UINT(i) + 1, safeMenu(tiles[i].name), editing && present);
    }
    vector<Item> shortcuts;
    if (!editing)
    {
        for (auto& group : app.groups)
            if (pinned(group.item.id))
            {
                shortcuts.push_back(group.item);
                if (shortcuts.size() == 1)
                    m.sep();
                m.add(UINT(100 + shortcuts.size()), safeMenu(group.item.name));
            }
    }
    app.menu = true;
    int n = m.show(app.fly) - 1;
    app.menu = false;
    if (n < 0)
        return;
    if (!editing)
    {
        if (n >= 100 && n - 100 < int(shortcuts.size()))
        {
            if (app.fly)
                DestroyWindow(app.fly);
            openItem(app.main, shortcuts[n - 100]);
        }
        else
            tileAction(n);
        return;
    }
    auto next = mods;
    auto it = std::find_if(next.begin(), next.end(), [&](const ControlModule& cm) { return cm.id == n; });
    if (it != next.end())
    {
        if (next.size() == 1)
            return;
        next.erase(it);
    }
    else if (next.size() < 12)
        next.push_back({n, (n == 0 || n == 1 || n == 7) ? 2 : 1});
    else
        return warn(app.fly, L"Remove a module before adding another. Up to 12 modules are supported.");
    saveModules(std::move(next));
}
int stride() { return app.cfg.dense ? 58 : 68; }
int centerHeight()
{
    vector<PackedMod> packed;
    int rows = packModules(ensuredModules(), packed);
    return std::clamp(376 + stride() * rows, 440, 720);
}
int detailFor(int n)
{
    switch (n)
    {
    case 0:
        return Wifi;
    case 1:
        return Bluetooth;
    case 4:
    case 11:
    case 20:
        return Mixer;
    case 5:
        return Focus;
    case 10:
        return Display;
    case 12:
        return Power;
    case 14:
        return Inbox;
    case 30:
        return InlineClip;
    case 35:
        return InlineCalc;
    case 36:
        return Clocks;
    default:
        return -1;
    }
}
void levelBar(Surface& d,int id,int y,int value,const wchar_t* icon,unsigned ink){
    int w=d.w;
    if(value<0){
        d.label(37,y,w-74,41,id==20?L"Audio endpoint unavailable":L"Display brightness unavailable",13,d.muted);
        return;
    }
    int len=w-155;
    d.hit.add(id+10,d.r(23,y,46,44));
    d.glyph(25,y,44,icon,18,d.hit.hover==id+10?ink:d.c.fg);
    d.hit.add(id,d.r(71,y,len+12,44));
    d.g.gradientSlider(d.r(77,y+12,len,20), value / 100.0, d.mat.violetGlow, d.mat.cyanGlow, 0x34d399, 0xffffff);
    d.label(w-72,y,51,44,to_wstring(value)+L"%",12,d.c.fg,true,true);
}
void paintCenter(Surface& d)
{
    auto c = d.c;
    auto s = devices();
    auto tel = readTelemetry(false);
    int w = d.w;
    d.label(22, 18, w - 280, 32, editing ? L"Edit modules" : L"Control Center", 21, c.fg, true);
    d.label(23, 49, w - 220, 18,
            editing ? L"Drag to reorder · Tap size badge (1×1 / 2×1 / 2×2)"
                    : (clockText(false) + L" · " + dateText() + L"   ·   " + s.link),
            11, d.muted);
    d.button(nav + InlineCalc, w - 194, 22, 36, 32, L"\uE8EF", false, true, 15);
    d.button(nav + Inbox, w - 150, 22, 38, 32, L"\uEA8F", unread() > 0, true, 16);
    d.button(1, w - 104, 22, 38, 32, L"\uE70F", editing, true, 15);
    d.button(nav + Chimes, w - 58, 22, 38, 32, L"\uE8D6", false, true, 16);

    const auto& mods = ensuredModules();
    vector<PackedMod> packed;
    int totalRows = packModules(mods, packed);
    int gridW = w - 38;
    int colW = gridW / 4;
    int step = stride();

    bool air = airplaneModeActive();
    auto bat = queryBattery(false);
    auto nl = nightLightState();
    auto hs = queryHotspot();

    for (const auto& pm : packed)
    {
        const auto& mod = mods[pm.index];
        int id = std::clamp(mod.id, 0, int(std::size(tiles)) - 1);
        auto t = tiles[id];
        int x = 19 + pm.col * colW;
        int y = 78 + pm.row * step;
        int cw = pm.wCols * colW - 8;
        int ch = pm.hRows * step - 8;
        int code = 100 + pm.index;

        auto color = d.tone(id == 0 ? 0 : id == 1 ? 1 : id == 5 ? 2 : id == 10 ? 3 : id == 14 ? 4 : id % 5);
        bool active = id == 0    ? s.radio == L"On"
                      : id == 1  ? s.bluetooth == L"On"
                      : id == 5  ? focused()
                      : id == 7  ? hs.active
                      : id == 14 ? unread() != 0
                      : id == 6  ? air
                      : id == 19 ? bat.saver
                      : id == 2  ? (nl.value_or(false) || warmFilterLevel() > 0)
                      : id == 4  ? !s.muted
                      : id == 20 ? !s.micMuted
                      : id == 30 ? (app.cfg.clipHistory != 0)
                                 : false;

        auto fill = blend(d.tile, color, (active ? 22 : 3) + (d.hit.hover == code ? 9 : 0));
        d.hit.add(code, d.r(x, y, cw, ch));
        d.card(x, y, cw, ch, fill, 17, active, d.hit.hover == code);

        wstring state = id == 0    ? s.radio
                        : id == 1  ? s.bluetooth
                        : id == 5  ? (active ? L"On" : L"Off")
                        : id == 7  ? hs.detail
                        : id == 14 ? (to_wstring(unread()) + L" unread")
                        : id == 6  ? (air ? L"On" : L"Off")
                        : id == 19 ? (bat.saver ? L"On" : L"Off")
                        : id == 2  ? (warmFilterLevel() > 0 ? L"Warm " + to_wstring(warmFilterLevel()) + L"%"
                                                            : (nl ? (nl.value() ? L"On" : L"Off") : L"Windows"))
                        : id == 4  ? (s.volume >= 0 ? to_wstring(s.volume) + L"%" : L"")
                        : id == 20 ? (s.micAvailable ? (s.micMuted ? L"Muted" : L"Live") : L"")
                        : id == 30 ? (app.cfg.clipHistory ? to_wstring(clipEntries().size()) + L" saved" : L"Off")
                                   : L"";

        if (editing)
        {
            d.rect(x + 8, y + 8, 26, 26, blend(fill, color, 18), 13);
            d.glyph(x + 8, y + 8, 26, t.symbol, 14, color);
            const wchar_t* szTag = mod.span == 4 ? L"2×2" : mod.span == 2 ? L"2×1" : L"1×1";
            d.button(2000 + pm.index, x + cw - 54, y + 6, 30, 20, szTag, false, false, 9);
            d.button(2100 + pm.index, x + cw - 22, y + 6, 18, 20, L"\uE711", false, true, 9);
            d.label(x + 8, y + ch - 24, cw - 16, 20, t.name, 11, c.fg, true);
        }
        else if (pm.hRows == 2 && pm.wCols == 2)
        {
            d.rect(x + 12, y + 12, 38, 38, active ? color : blend(fill, color, 16), 19);
            d.glyph(x + 12, y + 12, 38, t.symbol, 19, active ? c.bg : color);
            d.glyph(x + cw - 30, y + 14, 24, detailFor(id) >= 0 ? L"\uE76C" : L"\uE8A7", 11, d.muted);
            d.label(x + 12, y + 58, cw - 24, 24, t.name, 15, c.fg, true);
            d.label(x + 12, y + 82, cw - 24, 22, state.empty() ? L"Tap to open" : state, 12, active ? color : d.muted);
        }
        else if (pm.wCols == 2)
        {
            int cy = y + (ch - 32) / 2;
            d.rect(x + 10, cy, 32, 32, active ? blend(d.mat.violetGlow, d.mat.cyanGlow, 40) : blend(fill, color, 16), 16);
            d.glyph(x + 10, cy, 32, t.symbol, 16, active ? 0xffffff : color);
            d.label(x + 48, cy, cw - 76, 18, t.name, 13, c.fg, true);
            if (active && (id == 0 || id == 1))
            {
                d.rect(x + 48, cy + 19, 68, 15, blend(0x34d399, c.bg, 72), 7, 0, 185);
                d.label(x + 48, cy + 19, 68, 15, L"Connected", 9, 0x34d399, true, true);
            }
            else
                d.label(x + 48, cy + 17, cw - 76, 16, state.empty() ? L"Ready" : state, 11,
                        active ? color : d.muted);
            d.glyph(x + cw - 26, cy + 4, 22, detailFor(id) >= 0 ? L"\uE76C" : L"\uE8A7", 10, d.muted);
        }
        else
        {
            int cy = app.cfg.dense ? 6 : 8;
            d.rect(x + (cw - 28) / 2, y + cy, 28, 28, active ? color : blend(fill, color, 16), 14);
            d.glyph(x + (cw - 28) / 2, y + cy, 28, t.symbol, 15, active ? c.bg : color);
            d.label(x + 4, y + ch - 23, cw - 8, 20, t.name, 11, c.fg, true, true);
        }
    }

    int y = 78 + totalRows * step;
    d.button(3, 20, y, (w - 48) / 2, 33, editing ? L"Add / remove module" : L"All controls   ›");
    d.button(editing ? 33 : nav + Mixer, (w + 8) / 2, y, (w - 48) / 2, 33,
             editing ? (app.cfg.dense ? L"Roomy grid" : L"Compact grid") : L"Sound & input   ›");
    y += 44;
    d.card(20, y, w - 40, 101, d.tile, 20);
    levelBar(d, 20, y + 5, s.volume, s.muted ? L"\uE74F" : L"\uE995", d.tone(1));
    levelBar(d, 21, y + 51, brightnessDraft < 0 ? s.brightness : brightnessDraft, L"\uE706", d.tone(3));
    y += 111;
    d.card(20, y, w - 40, 73, blend(d.tile, d.tone(2), 6), 18);
    if (auto art = albumArt())
    {
        d.keep.push_back(art);
        d.g.icon(d.r(32, y + 12, 48, 48), art.get());
    }
    else
    {
        d.rect(33, y + 13, 46, 46, blend(d.tile, d.tone(2), 18), 15);
        d.glyph(33, y + 13, 46, L"\uE8D6", 21, d.tone(2));
    }
    d.label(91, y + 10, w - 252, 25, s.title.empty() ? L"Media" : s.title, 14, c.fg, true);
    d.label(91, y + 34, w - 252, 22,
            s.artist.empty() ? (s.title.empty() ? L"No active track" : L"System session") : s.artist, 12,
            d.muted);
    if (s.progress >= 0)
        d.rect(91, y + 60, (w - 255) * s.progress / 100, 3, d.mat.cyanGlow, 2);
    d.button(7, w - 153, y + 18, 37, 37, L"\uE892", false, true, 15);
    d.button(8, w - 112, y + 17, 40, 40, s.playing ? L"\uE769" : L"\uE768", true, true, 16);
    d.button(9, w - 68, y + 18, 37, 37, L"\uE893", false, true, 15);
    y += 86;
    wchar_t netStr[48]{};
    swprintf_s(netStr, L"↓%.1f ↑%.1f Mbps", tel.downMbps, tel.upMbps);
    int leftBW = s.micAvailable ? 124 : w - 210;
    d.button(4, 20, y, leftBW, 33, batteryText(), false, false, 11);
    if (s.micAvailable)
        d.button(6, 150, y, w - 348, 33, s.micMuted ? L"Mic Muted" : L"Mic Live", s.micMuted, false, 11);
    d.label(w - 194, y, 82, 33, netStr, 10, 0x34d399, true, true);
    d.button(2, w - 108, y, 39, 33, L"\uE713", false, true, 15);
    d.button(5, w - 61, y, 41, 33, L"\uE7E8", false, true, 15);
}
void paintDetail(Surface& d)
{
    int w = d.w;
    const wchar_t* headings[] = {L"",        L"",      L"",       L"Wi-Fi",       L"Bluetooth",
                                 L"Sound & input", L"Display", L"Power",     L"Focus",       L"Notifications",
                                 L"Sound themes",  L"Clock tools", L"Notifications", L"Calculator",
                                 L"Clipboard"};
    d.button(nav, 20, 20, 37, 37, L"\uE72B", false, true, 16);
    d.label(70, 15, w - 138, 46, headings[std::clamp(mode, 0, InlineClip)], 21, d.c.fg, true);
    d.button(39, w - 56, 20, 36, 36, L"\uE711", false, true, 13);
    if (mode == Wifi || mode == Bluetooth)
        wirelessPaint(d, mode);
    else if (mode == Mixer)
        soundPaint(d);
    else if (mode == InlineCalc)
    {
        d.card(20, 76, w - 40, 88, d.tile, 18);
        d.label(34, 84, w - 68, 26, calcExpr.empty() ? L"0" : calcExpr, 18, d.c.fg, true);
        auto res = calcExpr.empty() ? std::optional<double>{} : calculate(calcExpr);
        wstring ans = res ? ([&] {
            wchar_t b[64]{};
            swprintf_s(b, L"= %.6g", *res);
            return wstring(b);
        }())
                          : L"Type expression or tap keys";
        d.label(34, 118, w - 170, 28, ans, 15, res ? d.c.accent : d.muted, bool(res));
        d.button(2240, w - 130, 116, 94, 34, L"Copy", bool(res), false, 12);

        const wchar_t* ckeys[] = {L"7", L"8", L"9", L"/", L"4", L"5", L"6", L"*",
                                  L"1", L"2", L"3", L"-", L"C", L"0", L".", L"+"};
        int kw = (w - 40 - 24) / 4;
        for (int i = 0; i < 16; ++i)
        {
            int kx = 20 + (i % 4) * (kw + 8), ky = 180 + (i / 4) * 58;
            bool op = (i % 4 == 3) || i == 12;
            d.button(2200 + i, kx, ky, kw, 50, ckeys[i], op, false, 16);
        }
        d.button(2220, 20, 418, (w - 48) / 2, 48, L"\uE750  Backspace", false, false, 13);
        d.button(2221, (w + 8) / 2, 418, (w - 48) / 2, 48, L"=  Evaluate", true, false, 14);
        d.button(2222, 20, 478, w - 40, 42, L"Open full calculator in Search  ↗", false, false, 12);
    }
    else if (mode == InlineClip)
    {
        d.button(2300, 20, 76, w - 136, 38,
                 app.cfg.clipHistory ? L"Clipboard history: On (Local RAM)" : L"Enable local clipboard history",
                 app.cfg.clipHistory != 0, false, 12);
        d.button(2301, w - 108, 76, 88, 38, L"Clear all");
        const auto& entries = clipEntries();
        if (!app.cfg.clipHistory)
        {
            d.card(20, 130, w - 40, 110, d.tile);
            d.label(34, 148, w - 68, 72,
                    L"Disabled by default for privacy.\nTurn on to capture plain-text clips locally in RAM while AuraBar runs.",
                    13, d.muted);
        }
        else if (entries.empty())
        {
            d.card(20, 130, w - 40, 96, d.tile);
            d.label(34, 152, w - 68, 48, L"Copy any text to save it here. Concealed password-manager clips are skipped.",
                    13, d.muted);
        }
        else
        {
            for (int i = clipScrollPos; i < std::min(int(entries.size()), clipScrollPos + 6); ++i)
            {
                int y = 130 + (i - clipScrollPos) * 58;
                d.card(20, y, w - 40, 50, d.tile, 14);
                wstring snippet = entries[i].text;
                for (auto& ch : snippet)
                    if (ch == L'\r' || ch == L'\n')
                        ch = L' ';
                if (snippet.size() > 64)
                    snippet = snippet.substr(0, 64) + L"…";
                d.label(34, y + 6, w - 140, 22, snippet, 12, d.c.fg, true);
                d.label(34, y + 27, 90, 16, entries[i].stamp, 10, d.muted);
                d.button(2310 + i, w - 98, y + 9, 64, 32, L"Copy", false, false, 11);
            }
        }
        d.button(2302, 20, 496, w - 40, 40, L"Open Windows Clipboard (Win + V)", false, false, 12);
    }
    else if (mode == Display)
    {
        auto displays = enumerateDisplays();
        auto s = devices();
        bool winLight = isWindowsLight();
        auto nl = nightLightState();

        int y = 76;
        int showCount = std::min<int>(2, std::max<int>(1, int(displays.size())));
        d.card(20, y, w - 40, 48 + showCount * 62, d.tile);
        d.label(35, y + 8, w - 170, 26, L"Display brightness & screens", 15, d.c.fg, true);
        if (!displays.empty())
            d.button(270, w - 134, y + 8, 102, 26, L"Rotate 90°", false, false, 11);
        int sy = y + 38;
        if (displays.empty())
            levelBar(d, 21, sy, brightnessDraft < 0 ? s.brightness : brightnessDraft, L"\uE706", d.tone(3));
        else
            for (int di = 0; di < showCount; ++di)
            {
                const auto& disp = displays[di];
                wstring spec = disp.name + L" · " + to_wstring(disp.width) + L"×" + to_wstring(disp.height) +
                               L" @ " + to_wstring(disp.hz) + L"Hz";
                d.label(35, sy, w - 70, 18, spec, 11, d.muted, true);
                int lv = (displaySlideIdx == di && brightnessDraft >= 0) ? brightnessDraft : disp.brightness;
                if (lv >= 0)
                    levelBar(d, 250 + di, sy + 16, lv, L"\uE706", d.tone(3));
                else
                    d.label(35, sy + 22, w - 70, 22, L"External panel did not report DDC/CI brightness", 11, d.muted);
                sy += 62;
            }
        y += 56 + showCount * 62;

        d.label(24, y, w - 48, 22, L"Warm display filter (reversible) & Windows theme", 13, d.muted, true);
        y += 24;
        const int warmVals[] = {0, 25, 45, 65};
        int curWarm = warmFilterLevel();
        for (int wi = 0; wi < 4; ++wi)
        {
            int bw = (w - 58) / 4;
            d.button(280 + wi, 20 + wi * (bw + 6), y, bw, 34,
                     wi == 0 ? L"Normal" : to_wstring(warmVals[wi]) + L"% Warm", curWarm == warmVals[wi], false, 11);
        }
        y += 42;
        if (!displays.empty())
        {
            const auto& d0 = displays[0];
            wstring hdrLbl = d0.hdrSupported ? (d0.hdrEnabled ? L"HDR: On" : L"HDR: Off") : L"HDR: Unsupported";
            wstring hzLbl = L"Refresh: " + to_wstring(d0.hz) + L" Hz  ›";
            d.button(285, 20, y, (w - 48) / 2, 34, hdrLbl, d0.hdrEnabled, false, 11);
            d.button(286, (w + 8) / 2, y, (w - 48) / 2, 34, hzLbl, false, false, 11);
            y += 40;
        }
        d.button(42, 20, y, (w - 48) / 2, 38, L"Light mode", winLight && app.cfg.syncTheme, false, 12);
        d.button(43, (w + 8) / 2, y, (w - 48) / 2, 38, L"Dark mode", !winLight && app.cfg.syncTheme, false, 12);
        y += 44;
        d.button(82, 20, y, (w - 48) / 2, 34, L"Frosted Light", app.cfg.theme == 12 && !app.cfg.syncTheme, false, 12);
        d.button(83, (w + 8) / 2, y, (w - 48) / 2, 34, L"Moonstone Dark", app.cfg.theme == 0 && !app.cfg.syncTheme, false, 12);
        y += 40;
        d.button(24, 20, y, (w - 48) / 2, 38, L"Display settings  ↗", false, false, 12);
        wstring nlText = nl ? (nl.value() ? L"Night light: On  ↗" : L"Night light: Off  ↗") : L"Night light  ↗";
        d.button(44, (w + 8) / 2, y, (w - 48) / 2, 38, nlText, nl.value_or(false), false, 12);
    }
    else if(mode==Power){
        auto b=queryBattery(false);
        bool light=d.c.fg<0x808080;
        unsigned chgCol=light?0x1ea34a:0x34c759,critCol=light?0xd93025:0xff453a,warnCol=light?0xd97706:0xff9f0a;
        unsigned ink=!b.present?d.c.accent:b.charging?chgCol:b.critical?critCol:(b.low||b.saver)?warnCol:d.tone(0);
        d.card(20,76,w-40,142,d.tile,20);
        // Vector battery hero icon in popover header
        int bx=36,by=98;
        if(b.present){
            d.rect(bx,by,38,20,b.charging?blend(d.c.bg,ink,20):d.line,5);
            d.rect(bx,by,38,20,ink,5,1);
            d.rect(bx+39,by+6,3,8,ink,1);
            if(b.percent>0)d.rect(bx+3,by+3,std::max(3,32*b.percent/100),14,ink,3);
            if(b.charging){
                POINT halo[6]={{bx+20,by+1},{bx+13,by+11},{bx+18,by+11},{bx+17,by+19},{bx+24,by+9},{bx+19,by+9}};
                POINT bolt[6]={{bx+20,by+2},{bx+14,by+11},{bx+19,by+11},{bx+18,by+18},{bx+23,by+9},{bx+18,by+9}};
                d.polygon(halo,6,d.c.bg,220);d.polygon(bolt,6,light?0x052e16:0xffffff);
            }
        }else d.glyph(34,90,42,L"\uE83E",24,ink);
        wstring head=b.present?(to_wstring(b.percent)+L"%  ·  "+b.statusLabel):b.statusLabel;
        d.label(86,91,w-120,30,head,18,d.c.fg,true);
        wstring sub=b.timeLabel;
        if(b.rateMw!=0){
            double watts=abs(b.rateMw)/1000.0;
            wchar_t wb[32]{};swprintf_s(wb,L"  ·  %c%.1f W",b.rateMw>0?L'+':L'-',watts);
            sub+=wb;
        }
        d.label(86,120,w-120,24,sub,13,b.charging?ink:d.muted,b.charging);
        if(b.present){
            d.rect(36,154,w-72,8,d.line,4);
            d.rect(36,154,std::max(4,(w-72)*b.percent/100),8,ink,4);
        }
        wstring health=b.present?(b.healthPercent>0?L"Health "+to_wstring(b.healthPercent)+L"% ("+to_wstring(b.fullMwh/1000)+L"."+to_wstring((b.fullMwh%1000)/100)+L" / "+to_wstring(b.designedMwh/1000)+L"."+to_wstring((b.designedMwh%1000)/100)+L" Wh)"+(b.cycleCount>0?L" · "+to_wstring(b.cycleCount)+L" cycles":L""):L"Battery health not reported by hardware"):L"Powered directly from AC outlet";
        d.label(36,174,w-72,26,health,12,d.muted);

        // Energy Saver + Power Mode section
        d.label(24,228,150,26,L"Power mode",13,d.muted,true);
        if(b.overlaySupported&&b.balancedPlanActive){
            const wchar_t* modes[]={L"Efficiency",L"Balanced",L"Performance"};
            int span=(w-34)/3;
            for(int i=0;i<3;i++)d.button(64+i,20+i*span,256,span-6,36,modes[i],b.powerMode==i,false,12);
        }else{
            d.button(55,20,256,w-40,36,L"Plan: "+(b.planName.empty()?L"Windows default":b.planName)+L"   ›");
        }
        d.button(67,20,304,(w-48)/2,40,b.saver?L"Energy saver: On":L"Energy saver: Off",b.saver,false,12);
        d.button(55,(w+8)/2,304,(w-48)/2,40,L"Power plans   ›",false,false,12);
        d.button(57,20,354,(w-48)/2,38,L"Battery settings   ↗",false,false,12);
        d.button(56,(w+8)/2,354,(w-48)/2,38,L"Usage & details   ↗",false,false,12);
        for(int i=0;i<4;i++)d.button(60+i,20+i%2*(w-32)/2,411+i/2*60,(w-48)/2,50,i==0?L"Lock":i==1?L"Sleep":i==2?L"Restart":L"Shut down");
    }
    else activityPaint(d,mode);
}
void powerPlans(HWND h){
    if(app.testing)return;
    GUID* active=nullptr;
    if(PowerGetActiveScheme(nullptr,&active)!=ERROR_SUCCESS)return warn(h,L"Windows power plans unavailable.");
    Menu m;vector<GUID> plans;
    for(DWORD i=0;i<32;i++){
        GUID id{};DWORD size=sizeof id;
        if(PowerEnumerate(nullptr,nullptr,nullptr,ACCESS_SCHEME,i,reinterpret_cast<BYTE*>(&id),&size))break;
        wchar_t name[256]{};size=sizeof name;
        if(!PowerReadFriendlyName(nullptr,&id,nullptr,nullptr,reinterpret_cast<BYTE*>(name),&size)){
            plans.push_back(id);m.add(UINT(plans.size()),safeMenu(name),IsEqualGUID(*active,id));
        }
    }
    LocalFree(active);
    if(plans.empty())return warn(h,L"No accessible power plans.");
    app.menu=true;int n=m.show(h);app.menu=false;
    if(n>0&&n<=int(plans.size())&&confirm(h,L"Activate the selected Windows power plan?")&&PowerSetActiveScheme(nullptr,&plans[n-1]))
        warn(h,L"Windows declined the power plan change.");
}
void paintIsland(Surface& d)
{
    auto c = d.c;
    auto s = devices();
    d.rect(18, 18, 58, 58, d.fill, c.curve);
    if (auto art = albumArt())
    {
        d.keep.push_back(art);
        d.g.icon(d.r(18, 18, 58, 58), art.get());
    }
    else
        d.glyph(19, 19, 56, L"\uE8D6", 27, c.accent);
    d.label(90, 16, d.w - 112, 32,
            !notice.empty()   ? notice
            : s.title.empty() ? L"Media controls"
                              : s.title,
            18, c.fg, true);
    d.label(90, 46, d.w - 112, 24,
            !notice.empty()    ? (notice == L"Network changed" ? s.link : batteryText())
            : s.artist.empty() ? (s.title.empty() ? L"No track information" : L"System media session")
                               : s.artist,
            13, d.muted);
    d.button(7, 21, 95, 50, 40, L"\uE892", false, true, 17);
    d.button(8, 78, 95, 50, 40, s.playing ? L"\uE769" : L"\uE768", true, true, 17);
    d.button(9, 135, 95, 50, 40, L"\uE893", false, true, 17);
    d.button(4, 204, 95, d.w - 225, 40, batteryText());
    MEMORYSTATUSEX memory{sizeof memory};
    if (GlobalMemoryStatusEx(&memory))
        d.label(24, 143, d.w - 48, 28,
                L"RAM   " + to_wstring(memory.dwMemoryLoad) + L"%      ·      " + s.link, 12, d.muted, true);
}
int detailHeightDip(int kind)
{
    if (kind == Calendar)
        return 488;
    if (kind == Island)
        return 184;
    if (kind == Home)
        return centerHeight();
    if (kind == Power)
        return 534;
    if (kind == Display)
    {
        auto displays = enumerateDisplays();
        return displays.size() > 1 ? 544 : 486;
    }
    return 548;
}
void resizeCenter(HWND h, int kind, bool initial)
{
    HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    auto r = work(mon);
    int dpi = GetDpiForWindow(h);
    int w = scale(kind == 1 ? 402 : kind == 2 ? 378 : app.cfg.centerWidth, dpi);
    int ht = std::min<int>(height(r) - scale(16, dpi), scale(detailHeightDip(kind), dpi));
    int gap = scale(app.cfg.barHeight + app.cfg.margin + 10, dpi);
    int x = kind == 2 ? r.left + (width(r) - w) / 2 : r.right - w - scale(16, dpi);
    int y = app.cfg.edge == 1 ? r.top + gap : r.bottom - ht - gap;
    if (app.cfg.edge == 2)
        x = r.left + gap;
    if (app.cfg.edge == 3)
        x = r.right - w - gap;
    x = std::clamp<int>(x, r.left + scale(8, dpi), std::max<int>(r.left, r.right - w - scale(8, dpi)));
    y = std::clamp<int>(y, r.top + scale(8, dpi), std::max<int>(r.top, r.bottom - ht - scale(8, dpi)));
    SetWindowPos(h, nullptr, x, y, w, ht, SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    layerRegister(h, kind == Island ? LayerBand::Overlay : LayerBand::Panel, mon);
    shape(h, scale(kind == 2 ? 32 : 22, dpi), lite() ? 100 : 98, GlassShape::Rounded);
    if (initial)
        reveal(h, lite() ? 100 : 98, !notice.empty());
    else
        layerRestack(mon);
}
void action(HWND h, int id, int old)
{
    if (id < 0)
        return;
    if (id >= 2000 && id < 2100)
    {
        int i = id - 2000;
        auto next = ensuredModules();
        if (i >= 0 && i < int(next.size()))
        {
            next[i].span = next[i].span == 1 ? 2 : next[i].span == 2 ? 4 : 1;
            saveModules(std::move(next));
            resizeCenter(h, 0, false);
        }
        return;
    }
    if (id >= 2100 && id < 2200)
    {
        int i = id - 2100;
        auto next = ensuredModules();
        if (next.size() > 1 && i >= 0 && i < int(next.size()))
        {
            next.erase(next.begin() + i);
            saveModules(std::move(next));
            resizeCenter(h, 0, false);
        }
        return;
    }
    if (id >= 2200 && id < 2225)
    {
        const wchar_t* ckeys[] = {L"7", L"8", L"9", L"/", L"4", L"5", L"6", L"*",
                                  L"1", L"2", L"3", L"-", L"C", L"0", L".", L"+"};
        int k = id - 2200;
        if (k == 12)
            calcExpr.clear();
        else if (k < 16)
            calcExpr += ckeys[k];
        else if (id == 2220 && !calcExpr.empty())
            calcExpr.pop_back();
        else if (id == 2221)
        {
            if (auto r = calculate(calcExpr))
            {
                wchar_t b[64]{};
                swprintf_s(b, L"%.6g", *r);
                calcExpr = b;
            }
        }
        else if (id == 2222)
        {
            wstring q = calcExpr;
            DestroyWindow(h);
            showPanel(false);
            if (app.panel && !q.empty())
                if (auto ed = FindWindowExW(app.panel, nullptr, L"Edit", nullptr))
                    SetWindowTextW(ed, q.c_str());
            return;
        }
        redraw(h);
        return;
    }
    if (id == 2240)
    {
        if (auto r = calculate(calcExpr))
        {
            wchar_t b[64]{};
            swprintf_s(b, L"%.6g", *r);
            wstring s = b;
            if (!app.testing && OpenClipboard(app.main))
            {
                EmptyClipboard();
                size_t bytes = (s.size() + 1) * sizeof(wchar_t);
                if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes))
                {
                    if (void* dst = GlobalLock(mem))
                    {
                        memcpy(dst, s.c_str(), bytes);
                        GlobalUnlock(mem);
                        SetClipboardData(CF_UNICODETEXT, mem);
                    }
                    else
                        GlobalFree(mem);
                }
                CloseClipboard();
            }
        }
        return;
    }
    if (id >= 2300 && id < 2400)
    {
        if (id == 2300)
        {
            saveChoice(&Settings::clipHistory, app.cfg.clipHistory ? 0 : 1);
            clipSyncListener(app.main);
        }
        else if (id == 2301)
            clipClear();
        else if (id == 2302 && !app.testing)
        {
            DestroyWindow(h);
            keys(VK_LWIN, 'V');
            return;
        }
        else if (id >= 2310)
            clipRestore(size_t(id - 2310));
        redraw(h);
        return;
    }
    if (id >= 270 && id < 278)
    {
        rotateDisplay90(h, id - 270);
        redraw(h);
        return;
    }
    if (id >= 280 && id < 284)
    {
        const int warmVals[] = {0, 25, 45, 65};
        if (!setWarmFilter(warmVals[id - 280]) && !app.testing)
            warn(h, L"Hardware gamma warm filter unavailable on this display; use Windows Night Light.");
        redraw(h);
        return;
    }
    if (id == 285 && !app.testing)
    {
        auto disps = enumerateDisplays();
        if (disps.empty() || !disps[0].hdrSupported)
            warn(h, L"This display does not report Windows HDR support.");
        else if (!setHdrEnabled(0, !disps[0].hdrEnabled))
            warn(h, L"Windows could not toggle HDR directly. Use Display settings.");
        redraw(h);
        return;
    }
    if (id == 286 && !app.testing)
    {
        auto disps = enumerateDisplays();
        if (!disps.empty() && disps[0].refreshRates.size() > 1)
        {
            Menu m;
            for (size_t ri = 0; ri < disps[0].refreshRates.size(); ++ri)
                m.add(UINT(ri + 1), to_wstring(disps[0].refreshRates[ri]) + L" Hz",
                      disps[0].refreshRates[ri] == disps[0].hz);
            app.menu = true;
            int pick = m.show(h);
            app.menu = false;
            if (pick > 0 && size_t(pick) <= disps[0].refreshRates.size())
                setRefreshRate(h, 0, disps[0].refreshRates[pick - 1]);
            redraw(h);
        }
        return;
    }
    if (id >= 1500)
        return activityAction(h, mode, id);
    if (id >= 1100)
        return wirelessAction(h, mode, id);
    if (id >= 1000)
    {
        if (!sessionLevel(id - 1000, -1) && !app.testing)
            warn(h, L"This audio session is no longer available.");
        redraw(h);
        return;
    }
    if (id >= 900)
        return;
    if (id >= 400)
        return activityAction(h, mode, id);
    if (id >= nav)
        return showDetail(id - nav);
    if (id >= 60 && id <= 63)
    {
        if (app.testing)
            return;
        DestroyWindow(h);
        const wchar_t* names[] = {L"Lock", L"Sleep", L"Restart", L"Shut down"};
        const wchar_t* ops[] = {L"lock", L"sleep", L"restart", L"off"};
        return openItem(app.main, Item(names[id - 60], ops[id - 60], L"Power", Kind::Action));
    }
    if (id >= 100)
    {
        int i = id % 100;
        auto next = ensuredModules();
        if (i >= int(next.size()))
            return;
        int n = next[i].id;
        if (editing)
        {
            if (old < 100 || old >= 100 + int(next.size()))
                return;
            if (old == id)
            {
                if (next.size() > 1)
                    next.erase(next.begin() + i);
            }
            else
                std::swap(next[old - 100], next[i]);
            saveModules(std::move(next));
            resizeCenter(h, 0, false);
            return;
        }
        tileAction(n);
        return;
    }
    switch (id)
    {
    case 1:
        editing = !editing;
        redraw(h);
        break;
    case 2:
        page(L"");
        break;
    case 3:
        choices();
        if (app.fly&&mode==Home)resizeCenter(h,0,false);
        break;
    case 4:case 5:return showDetail(Power);
    case 33:saveChoice(&Settings::dense,!app.cfg.dense);resizeCenter(h,Home,false);break;
    case 39:DestroyWindow(h);return;
    case 40:return page(L"network-wifi");
    case 41:return page(L"bluetooth");
    case 42:case 43:
        setWindowsLight(id==42);
        redraw(h);
        for(auto& b:app.bars)redraw(b->h);break;
    case 82:case 83:
        saveChoice(&Settings::syncTheme,0);saveChoice(&Settings::theme,id==82?12:0);
        for(auto& b:app.bars)redraw(b->h);break;
    case 85:case 86:case 87:
        mixerUpdate(id-85);redraw(h);break;
    case 44:return page(L"nightlight");
    case 46:return page(L"sound");
    case 47:mixerUpdate();break;
    case 48:case 49:mixerScroll(id==48?-1:1);break;
    case 55:return powerPlans(h);
    case 56:return page(L"batterysaver-usagedetails");
    case 57:return page(L"powersleep");
    case 64:case 65:case 66:
        if(!setPowerOverlayMode(id-64)&&!app.testing)warn(h,L"Windows power mode requires the Balanced power plan.");
        redraw(h);return;
    case 67:{
        auto b=queryBattery(false);
        if(!b.present)return warn(h,L"No battery detected on this system.");
        if(b.acOnline)return warn(h,L"Windows only activates Energy Saver while running on battery. Opening settings if you want to adjust charging limits.");
        if(!setBatterySaver(!b.saver)&&!app.testing)page(L"batterysaver");
        for(auto& bar:app.bars)redraw(bar->h);
        redraw(h);return;
    }
    case 6:
    case 30:
        if (!setAudio(-1, id == 6))
            page(L"sound");
        else
        {
            pollAudio();
            redraw(h);
        }
        break;
    case 7:
    case 8:
    case 9:
        mediaCommand(id == 7 ? -1 : id == 8 ? 0 : 1);
        break;
    case 23:
        if(!app.testing){DestroyWindow(h);INPUT in[6]{};WORD codes[]={VK_LWIN,VK_CONTROL,'V','V',VK_CONTROL,VK_LWIN};for(int n=0;n<6;n++){in[n].type=INPUT_KEYBOARD;in[n].ki.wVk=codes[n];in[n].ki.dwFlags=(n>=3?KEYEVENTF_KEYUP:0)|(codes[n]==VK_LWIN?KEYEVENTF_EXTENDEDKEY:0);}SendInput(6,in,sizeof(INPUT));}
        break;
    case 31:if(mode!=Display)return showDetail(Display);checkBrightness();redraw(h);break;
    case 24:
        page(L"display");
        break;
    case 51:
    case 52:
    case 53:
        if(motionEnabled())reveal(h,98);
        month = id == 53 ? 0 : std::clamp(month + (id == 51 ? -1 : 1), -1200, 1200);
        redraw(h);
        break;
    case 54:
        tileAction(26);
        break;
    }
}
bool isSlider(int p) { return p == 20 || p == 21 || p == 22 || (p >= 250 && p < 258) || (p >= 900 && p < 964); }
void slider(HWND h, int x, bool commit)
{
    auto w = MulDiv(width(client(h)), 96, GetDpiForWindow(h));
    if (app.testing)
        return;
    int value = std::clamp(
        MulDiv(MulDiv(x, 96, GetDpiForWindow(h)) - (mode == Mixer ? 191 : 77), 100, w - (mode == Mixer ? 260 : 155)),
        0, 100);
    if (press >= 900)
    {
        if (!sessionLevel(press - 900, value) && commit)
            warn(h, L"Session unavailable.");
    }
    else if (press == 20 || press == 22)
    {
        if (!setAudio(value, press == 22) && commit)
            warn(h, L"Audio endpoint unavailable.");
        pollAudio();
    }
    else if (press >= 250 && press < 258)
    {
        displaySlideIdx = press - 250;
        brightnessDraft = std::max(1, value);
        if (commit)
        {
            if (!setMonitorBrightness(displaySlideIdx, brightnessDraft))
                warn(h, L"Windows could not change brightness on this display.");
            brightnessDraft = -1;
            displaySlideIdx = -1;
            checkBrightness();
        }
    }
    else
    {
        brightnessDraft = std::max(1, value);
        if (commit)
        {
            if (!setLight(brightnessDraft))
                warn(h, L"Windows could not change brightness. Use Display settings.");
            brightnessDraft = -1;
            checkBrightness();
        }
    }
    redraw(h);
}
LRESULT CALLBACK flyProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg)
    {
    case WM_MOUSEACTIVATE:
        return !notice.empty() ? MA_NOACTIVATE : DefWindowProcW(h, msg, wp, lp);
    case WM_NCHITTEST:
        return layerHitTest(h, lp, scale(mode == 2 ? 32 : 22, GetDpiForWindow(h)), GlassShape::Rounded);
    case WM_PAINT: {
        Surface d(h, map, mode == 2 ? 32 : 22, {-1, -1}, GlassShape::Rounded);
        if (mode == 1)
            calendarPaint(d, month);
        else if (mode == 2)
            paintIsland(d);
        else if(mode>=Wifi)paintDetail(d);
        else paintCenter(d);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_APP + 91:
        editing = true;
        redraw(h);
        return 0;
    case WM_APP + 87:
        deviceNotice(h, wp, lp);
        return 0;
    case WM_APP + 88:
        if(mode==Home||mode==Island||mode==Wifi||mode==Bluetooth||mode==Display||mode==Mixer)readDevices(h,mode==Island);

        return 0;
    case WM_APP + 94:
        pollAudio();
        redraw(h);
        return 0;
    case WM_TIMER:
        if (wp == 42)
            fade(h);
        else if(wp==5){
        if(mode==Mixer)pollAudio();
        redraw(h);
        }
        else if (wp == 6 && (!notice.empty() || !inside(bounds(h), cursor())))
            DestroyWindow(h);
        else if (wp == 7)
        {
            KillTimer(h, 7);
            if (!app.testing && !lite())
            {
                checkBrightness();
                redraw(h);
            }
        }
        return 0;
    case WM_POWERBROADCAST:
        queryBattery(mode==Power);
        redraw(h);
        return TRUE;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            DestroyWindow(h);
        else if (mode == 1 && (wp == VK_LEFT || wp == VK_RIGHT))
            action(h, wp == VK_LEFT ? 51 : 52, -1);
        else if (mode == InlineCalc)
        {
            if (wp == VK_BACK && !calcExpr.empty())
            {
                calcExpr.pop_back();
                redraw(h);
            }
            else if (wp == VK_RETURN)
                action(h, 2221, -1);
        }
        return 0;
    case WM_CHAR:
        if (mode == InlineCalc && ((wp >= L'0' && wp <= L'9') || wp == L'+' || wp == L'-' || wp == L'*' ||
                                   wp == L'/' || wp == L'.' || wp == L'(' || wp == L')'))
        {
            if (calcExpr.size() < 48)
                calcExpr.push_back(wchar_t(wp));
            redraw(h);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp) < 0 ? 1 : -1;
        if (mode == Wifi || mode == Bluetooth)
            wirelessScroll(delta);
        if (mode == Mixer)
            mixerScroll(delta);
        if (mode == Inbox)
            activityScroll(delta);
        if (mode == InlineClip)
        {
            clipScrollPos = std::clamp(clipScrollPos + delta, 0, std::max(0, int(clipEntries().size()) - 6));
            redraw(h);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
    case WM_MOUSEMOVE:
        map.track(h, lp, msg == WM_MOUSELEAVE);
        if (msg == WM_MOUSEMOVE && (wp & MK_LBUTTON) && (isSlider(press)))
            slider(h, p.x, false);
        return 0;
    case WM_LBUTTONDOWN:
        press = map.hit(p);
        SetCapture(h);
        return 0;
    case WM_LBUTTONUP: {
        int id = map.hit(p);
        int old = press;
        if (isSlider(press))
            slider(h, p.x, true);
        ReleaseCapture();
        press = -1;
        if (!isSlider(old)&&(old == id || editing))
            action(h, id, old);
        return 0;
    }
    case WM_CAPTURECHANGED:
        press = -1;
        brightnessDraft = -1;
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && !app.menu && !app.testing && IsWindowEnabled(h) && HIWORD(wp) == 0)
            PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    case WM_DESTROY:
        layerUnregister(h);
        if(mode==Home)playCue(Closed);
        wirelessClose();mixerClose();closeDevices();
        notice.clear();
        app.fly = nullptr;
        map = HitMap{};
        glassReleaseTransient(h);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
} // namespace
void captureDesktopScreenshot(HWND h)
{
    captureScreenAction(h);
}
void saveChoice(int Settings::*field,int value){
    int old=app.cfg.*field;
    app.cfg.*field=value;
    if(!app.testing&&!app.studio&&!saveSettings(config(),app.cfg)){
        app.cfg.*field=old;warn(app.fly,L"Could not save preferences.");
    }
    redraw(app.fly);
}
void showDetail(int kind)
{
    if (kind < 0 || kind > InlineClip)
        return;
    if(!app.fly){openFly(kind);return;}
    if(mode==kind)return;
    auto h=app.fly;
    wirelessClose();mixerClose();
    if(mode==Island||mode==Calendar||mode>=Power)closeDevices();
    mode=kind;editing=false;press=-1;map={};
    KillTimer(h,5);KillTimer(h,6);
    if(kind==Wifi||kind==Bluetooth)wirelessOpen(h,kind);
    if(kind==Mixer)mixerUpdate();
    if(kind==Power)queryBattery(true);
    if(kind==Inbox){refreshNotifications(true);clearBanners();for(auto& b:app.bars)redraw(b->h);}
    if(kind==Calendar||kind==Focus||kind==Clocks||kind==Mixer)SetTimer(h,5,kind==Mixer?220:kind==Calendar&&!app.cfg.seconds?60000:1000,nullptr);
    if(kind==Home||kind==Wifi||kind==Bluetooth||kind==Display||kind==Mixer){
        closeDevices();
        PostMessageW(h,WM_APP+88,0,0);
    }else closeDevices();
    resizeCenter(h,kind,true);redraw(h);
}
void openFly(int kind)
{
    if (app.fly)
    {
        bool same = kind == mode;
        DestroyWindow(app.fly);
        if (same)
            return;
    }
    if (app.panel)
        DestroyWindow(app.panel);
    registerClass(L"AuraFly", flyProc);
    mode = kind;
    month = 0;
    editing = false;
    press = -1;
    auto p = cursor();
    DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | (notice.empty() ? 0 : WS_EX_NOACTIVATE);
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    auto h = app.fly = CreateWindowExW(
        ex, L"AuraFly",
        kind == 1   ? L"Calendar"
        : kind == 2 ? L"Aura Island"
                    : L"Aura Control Center",
        WS_POPUP, p.x, p.y, 1, 1, nullptr, nullptr, module(), nullptr);
    if (!h)
        return;
    if(kind>=Wifi){mode=Calendar;showDetail(kind);return;}
    resizeCenter(h,kind,true);
    if(kind==Home)playCue(Opened);
    if (kind != 1)
    {
        PostMessageW(h, WM_APP + 88, 0, 0);
        if (kind == Home || kind == Display)
            SetTimer(h, 7, 45, nullptr);
    }
    else
        SetTimer(h, 5, app.cfg.seconds ? 1000 : 60000, nullptr);
    if (kind == 2)
        SetTimer(h, 6, notice.empty() ? 7500 : 3500, nullptr);
}
void islandNotice(const wchar_t* title)
{
    if (!app.cfg.island || app.locked || app.quitting || app.fly || app.studio || app.menu || app.panel ||
        app.bars.empty() ||
        std::any_of(app.bars.begin(), app.bars.end(), [](auto& b) { return b->suppressed; }))
        return;
    notice = title;
    openFly(2);
    if (!app.fly)
        notice.clear();
}
void quick(HWND, bool clock)
{
    openFly(clock ? 1 : 0);
}
void systemShortcut(WORD key)
{
    INPUT in[6]{};
    WORD codes[] = {VK_LWIN, VK_SHIFT, key, key, VK_SHIFT, VK_LWIN};
    for (int n = 0; n < 6; n++)
    {
        in[n].type = INPUT_KEYBOARD;
        in[n].ki.wVk = codes[n];
        in[n].ki.dwFlags = (n >= 3 ? KEYEVENTF_KEYUP : 0) | (codes[n] == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    SendInput(6, in, sizeof(INPUT));
}
