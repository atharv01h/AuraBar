#pragma once
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <windowsx.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <vector>
#include <string>
#include <memory>
#include <map>
#include <optional>
#include <cmath>
#include <filesystem>
using Microsoft::WRL::ComPtr;
using std::to_wstring;
using std::vector;
using std::wstring;
namespace fs = std::filesystem;
using Icon = std::shared_ptr<HICON__>;
inline Icon owned(HICON i)
{
    return Icon(i, DestroyIcon);
}
inline HINSTANCE module()
{
    return GetModuleHandleW(nullptr);
}
inline fs::path binary()
{
    wchar_t v[32768]{};
    GetModuleFileNameW(nullptr, v, 32768);
    return v;
}
inline wstring known(REFKNOWNFOLDERID id)
{
    PWSTR p = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &p)))
        return {};
    wstring r = p;
    CoTaskMemFree(p);
    return r;
}
inline fs::path dataDir()
{
    auto p = binary().parent_path();
    if (GetFileAttributesW((p / L"portable.flag").c_str()) != INVALID_FILE_ATTRIBUTES)
        return p / L"Data";
    return fs::path(known(FOLDERID_LocalAppData)) / L"AuraBar";
}
inline int scale(int v, int dpi)
{
    return MulDiv(v, dpi, 96);
}
inline RECT work(HMONITOR mon, bool full = false)
{
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    return full ? mi.rcMonitor : mi.rcWork;
}
inline RECT bounds(HWND h)
{
    RECT r{};
    GetWindowRect(h, &r);
    return r;
}
inline RECT client(HWND h)
{
    RECT r{};
    GetClientRect(h, &r);
    return r;
}
inline RECT box(int x, int y, int w, int h)
{
    return {x, y, x + w, y + h};
}
inline int width(RECT r)
{
    return r.right - r.left;
}
inline int height(RECT r)
{
    return r.bottom - r.top;
}
inline POINT cursor()
{
    POINT p{};
    GetCursorPos(&p);
    return p;
}
inline bool inside(RECT r, POINT p)
{
    return PtInRect(&r, p) != 0;
}
inline wstring lower(wstring v)
{
    CharLowerBuffW(v.data(), DWORD(v.size()));
    return v;
}
inline bool confirm(HWND h, const wstring& s)
{
    return MessageBoxW(h, s.c_str(), L"AuraBar", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
}
inline void warn(HWND h, const wstring& s)
{
    MessageBoxW(h, s.c_str(), L"AuraBar", MB_OK | MB_ICONWARNING);
}
inline bool local(const wstring& s)
{
    if (s.size() < 4 || s.size() > 2048 || !iswalpha(s[0]) || s[1] != L':' || s[2] != L'\\' ||
        s.find_first_of(L"\"<>|:*?/", 2) != wstring::npos || s.find(L"\\..") != wstring::npos ||
        s.find_first_of(L"\r\n\t") != wstring::npos || s.find(L'\0') != wstring::npos)
        return false;
    return GetDriveTypeW(s.substr(0, 3).c_str()) == DRIVE_FIXED;
}
struct Menu
{
    HMENU h = CreatePopupMenu();
    ~Menu() { DestroyMenu(h); }
    void add(UINT id, const wstring& name, bool check = false)
    {
        AppendMenuW(h, MF_STRING | (check ? MF_CHECKED : 0), id, name.c_str());
    }
    void sep() { AppendMenuW(h, MF_SEPARATOR, 0, nullptr); }
    int show(HWND owner, POINT* anchor = nullptr);
};
struct ControlModule
{
    int id = 0;
    int span = 1; // 1 = 1x1 compact, 2 = 2x1 wide, 4 = 2x2 hero
    bool operator==(const ControlModule&) const = default;
};
struct Settings
{
    int blur=2, lift=32, stiffness=60, easing=1, shade=2, centerWidth=468, dense=0;
    int sounds=0, volume=32, cues=4095, popupTime=5, corner=0, sources=31, urgent=1;
    int quiet=0, focusLength=25, schedule=0, beginHour=9, endHour=17, exceptions=0, activity=0;
    wstring wave;
    int syncTheme = 0, reserveSpace = 0;
    int tools = 127, privacy = 0, capacity = 32, ttl = 8, snapshot = 1, hubButton = 1, actionMask = 65535,
        actionFirst = 0;
    int tint = -1, tintEnd = -1, highlight = -1, fontFamily = 0, length = 0, searchRadius = 22;
    int theme = 0, profile = 2, layout = 1, edge = 0, align = 1, margin = 10, barHeight = 62, icon = 34,
        gap = 16, radius = 24, opacity = 92, border = 1;
    int clock = 1, tray = 1, start = 1, search = 1, running = 1, pinned = 1, desktop = 0, media = 0,
        battery = 0, ram = 0, cpu = 0, network = 0;
    int zoom = 1, motion = 150, preview = 1, hide = 0, fullscreen = 1, allMonitors = 1, format = 0,
        hotkey = 0;
    int searchWidth = 740, rows = 8, searchOpacity = 96, files = 1, recent = 1, commands = 0, font = 14,
        accent = 0, indicator = 0;
    int priority = 1, folders = 1, contents = 0, category = 0, perGroup = 3, ordering = 0, compact = 0,
        placement = 0;
    int date = 0, seconds = 0, zone = 0, island = 0, peek = 1, showDate = 1, skin = 1, columns = 5;
    // AuraBar 3.0 Liquid Glass, Menu Bar, AuraNotch, Dock, and Accessibility
    int glassMode = 4;             // 0..7: Clear, Frosted, Dark, Light, Adaptive, Tinted, Performance, Transparent
    int blurAmount = 68;           // 0..100
    int refraction = 58;           // 0..100
    int tintStrength = 42;         // 0..100
    int specular = 74;             // 0..100
    int menuBar = 1;               // 0..1 Top translucent menu bar
    int menuAppActions = 1;        // 0..1 Active app quick actions in menu bar
    int notch = 1;                 // 0..1 AuraNotch top assistant
    int notchStyle = 0;            // 0=Adaptive, 1=Floating Pill, 2=Camera Bezel
    int notchMonitors = 0;         // 0=Primary monitor, 1=All monitors
    int notchFeatures = 1023;      // Bitmask of notch modules
    int dockRecents = 1;           // 0..1 Recent apps divider on dock
    int dockFolders = 1;           // 0..1 Folder shortcuts on dock
    int clipHistory = 0;           // 0..1 Opt-in local clipboard history (disabled by default)
    int reducedMotion = 0;         // 0..1
    int reducedTransparency = 0;   // 0..1
    int highContrast = 0;          // 0..1
    int nightWarmth = 0;           // 0..100 Optional reversible warm display filter
    int glow = 82;                 // 0..100 Signature purple/cyan ambient rim glow
    int signatureCurve = 1;        // 0..1 Sculpted curved silhouettes + Aura diamond
    int notchSize = 1;             // 0=Compact, 1=Standard, 2=Wide
    int splitDesktop = 0;          // 0=Unified Dock, 1=Signature Split (Search + Center Dock + Status Pill)
    int dockRecycle = 1;           // 0..1 Recycle Bin shortcut on dock
    int gamingAutoPause = 1;       // 0..1 Pause monitoring/animations during fullscreen apps
    int notchVisibility = 2;       // 0=Always on top, 1=Desktop only, 2=Intelligent, 3=Auto-hide, 4=Reserved space
    int dockVisibility = 2;        // 0=Always on top, 1=Desktop only, 2=Intelligent, 3=Auto-hide, 4=Reserved space
    wstring portable;
    std::map<wstring, wstring> aliases;
    vector<int> tiles{0, 1, 5, 10, 4, 14};
    vector<ControlModule> modules{{0, 2}, {1, 2}, {5, 1}, {10, 1}, {4, 1}, {12, 1}};
    vector<wstring> pins;
};
struct Option
{
    const wchar_t* key;
    int Settings::* field;
    int lo, hi, page;
    const wchar_t* title;
    const wchar_t* choices;
};
extern const vector<Option> settingsSchema;
bool loadSettings(const fs::path&, Settings&, bool importing = false);
bool saveSettings(const fs::path&, const Settings&, bool backup = true);
inline fs::path testConfig;
inline fs::path config()
{
    return testConfig.empty() ? dataDir() / L"settings.json" : testConfig;
}
struct Palette
{
    const wchar_t* name;
    unsigned bg, end, fg, accent;
    int curve = 14, inset = 6, weight = 0;
};
// Existing indices retain their closest visual family across upgrades.
inline constexpr Palette themes[] = {
    {L"Moonstone", 0x0a0d1c, 0x161a36, 0xf6f8ff, 0x8b5cf6, 18, 6, 0},
    {L"Obsidian", 0x141319, 0x24222e, 0xf6f3ff, 0xc8baff, 9, 5, 1},
    {L"Liquid Crystal", 0xdaf4fb, 0xf3f5ff, 0x132742, 0x075392, 20, 7, 0},
    {L"Minimal", 0xffffff, 0xf6f7f8, 0x192025, 0x17585a, 9, 5, 0},
    {L"Midnight", 0, 0, 0xffffff, 0x65ffd4, 12, 4, 1},
    {L"Cyberpunk", 0x190d28, 0x301438, 0xffedff, 0xff88d6, 5, 4, 1},
    {L"Aurora Glass", 0x0d2730, 0x2d214e, 0xeaffff, 0x71f1d2, 18, 7, 0},
    {L"Liquid Motion", 0xeeeaf4, 0xdce6ff, 0x26243a, 0x5040ac, 16, 7, 1},
    {L"Ocean", 0x062747, 0x044060, 0xf2fbff, 0x83f0ff, 15, 6, 0},
    {L"Classic", 0x202020, 0x30302f, 0xfff7ed, 0xffb873, 6, 4, 1},
    {L"Wallpaper Adaptive", 0x142131, 0x213e44, 0xffffff, 0x98f7db, 16, 6, 0},
    {L"Ultra Lightweight", 0x191b20, 0x191b20, 0xf3f3f4, 0xe2e6f1, 5, 3, 0},
    {L"Frosted Light", 0xe7f3ff, 0xdbe5ee, 0x13283f, 0x164e90, 12, 6, 1},
    {L"Dynamic Island", 0x07080b, 0x101119, 0xfffffe, 0xaeed79, 24, 8, 1},
    {L"Soft Lavender", 0xf6f0fe, 0xece3ff, 0x2c213d, 0x623499, 18, 7, 0}};
inline COLORREF rgb(unsigned c)
{
    return RGB(c >> 16, (c >> 8) & 255, c & 255);
}
inline unsigned blend(unsigned a, unsigned b, int t)
{
    unsigned r = 0;
    for (int i = 0; i < 24; i += 8)
        r |= ((((a >> i) & 255) * (100 - t) + ((b >> i) & 255) * t) / 100) << i;
    return r;
}
Palette palette(const Settings&);
inline const wchar_t* face(int i)
{
    constexpr const wchar_t* list[] = {L"Segoe UI Variable Text", L"Segoe UI", L"Calibri", L"Arial",
                                       L"Consolas"};
    return list[i];
}
enum class GlassShape
{
    Rounded = 0,
    SculptedNotch = 1,
    SculptedCrown = 2,
    SculptedDock = 3
};
struct Canvas
{
    struct Impl;
    std::unique_ptr<Impl> p;
    Canvas(HWND, Palette, int, int cornerRadius = -1, POINT pointer = {-1, -1},
           GlassShape glassShape = GlassShape::Rounded, const RECT* activeShapeRectPx = nullptr);
    ~Canvas();
    void rect(RECT, unsigned, int radius = 0, int outline = 0, int alpha = 255);
    void glassCard(RECT, unsigned tint, int radius = 16, int elevation = 1, bool active = false,
                   bool interactive = false, bool hovered = false);
    void pill(RECT, unsigned topCol, unsigned botCol, int radius = 16, int outlineAlpha = 40,
              int fillAlpha = 225);
    void gradientSlider(RECT r, double frac, unsigned leftCol = 0x7c3aed, unsigned midCol = 0x22d3ee,
                        unsigned rightCol = 0x34d399, unsigned knobCol = 0xffffff);
    void switchPill(RECT r, bool on, unsigned accent, unsigned fg);
    void waveform(RECT r, const float* levels, int count, unsigned leftCol, unsigned rightCol, bool active);
    void diamond(POINT center, int radius, unsigned coreCol, unsigned glowCol);
    void radialGlow(POINT center, int radius, unsigned color, int alpha = 32);
    void line(POINT a, POINT b, unsigned color, int thickness = 1, int alpha = 255);
    void polygon(const POINT* pts, int count, unsigned color, int alpha = 255);
    void ellipse(RECT, unsigned color, int outline = 0, int alpha = 255);
    void label(RECT, const wstring&, int size, unsigned color, bool center = false, bool glyph = false,
               bool bold = false, int alpha = 255);
    void icon(RECT, HICON);
};
void clearIconBitmaps();
void shape(HWND, int, int, GlassShape = GlassShape::Rounded);
double contrastRatio(unsigned a, unsigned b);
double colorLuminance(unsigned c);
int recommendProfile();
