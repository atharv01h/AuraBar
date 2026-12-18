#pragma once
#include "base.h"
enum class Kind
{
    App,
    Exe,
    File,
    Setting,
    Folder,
    Answer,
    Cmd,
    Power,
    Action
};
struct Item
{
    wstring name, id, category;
    Kind kind = Kind::App;
    wstring key;
    Item(wstring n, wstring i, wstring c = L"Application", Kind k = Kind::App, wstring match = {})
        : name(std::move(n)), id(std::move(i)), category(std::move(c)), kind(k), key(std::move(match))
    {
    }
};
struct Group
{
    Item item;
    vector<HWND> windows;
    vector<wstring> titles;
    Icon icon;
};
enum class Cell
{
    Start,
    Search,
    App,
    Overflow,
    Tray,
    Battery,
    Clock,
    Studio,
    Hub,
    Desktop,
    Media,
    Status,
    Peek,
    Island,
    Folder,
    Recent,
    Recycle
};
struct Slot
{
    Cell type;
    RECT r;
    int index = -1;
    wstring title;
};
struct Bar
{
    HWND h = nullptr, pillLeft = nullptr, pillRight = nullptr;
    HMONITOR monitor = nullptr;
    vector<Slot> slots;
    int hover = -1, down = -1, dpi = 96;
    POINT pointer{-1, -1};
    bool hidden = false, vertical = false, suppressed = false;
    ULONGLONG since = 0;
    struct Spring { double lift=0,speed=0; };
    vector<Spring> springs;
    vector<RECT> animSlots;
    ULONGLONG frame=0, travel=0;
    RECT origin{},goal{};
    void advance();
    void arrange(RECT);
    RECT shown{};
    HWND previous = nullptr;
    void layout();
    void paint();
    void activate(int, bool);
    void collapse(bool);
    int hit(POINT);
};
struct State
{
    Settings cfg;
    HWND fly = nullptr, popup = nullptr;
    HWND main = nullptr, panel = nullptr, studio = nullptr, tip = nullptr, activeExternal = nullptr;
    vector<std::unique_ptr<Bar>> bars;
    vector<HWND> menuBars;
    vector<Item> apps, history;
    vector<wstring> recentQueries;
    std::map<wstring, int> launches;
    vector<Group> groups;
    std::map<wstring, Icon> icons;
    HWND active = nullptr;
    bool testing = false, locked = false, ready = false, replacing = false, menu = false, quitting = false;
    UINT taskbarCreated = 0;
};
inline State app;
void updateEdge(Bar&);
void releaseEdge(HWND);
RECT available(const Bar&);
void syncTheme();
void syncMenuBars();
void clearMenuBars();
void redrawMenuBars();
void suppressMenuBars(HWND fg, bool locked);
int menuBarHeightPx(HMONITOR mon);
bool anyBarSuppressed();
void applyVisuals();
constexpr UINT refreshMsg = WM_APP + 1, readyMsg = WM_APP + 2, shellMsg = WM_APP + 3, notifyMsg = WM_APP + 4,
               monitorMsg = WM_APP + 5;
constexpr UINT timerRefresh = 11, timerMonitor = 12, timerStats = 13, timerClock = 14;
inline void redraw(HWND h)
{
    if (h)
        InvalidateRect(h, nullptr, FALSE);
}
inline bool lite()
{
    return app.cfg.profile == 0 || app.cfg.highContrast != 0;
}
void registerClass(const wchar_t*, WNDPROC, HBRUSH = nullptr);
void refresh();
void monitors();
void startEvents();
void stopEvents();
bool foreground(HWND);
void switchTo(HWND, bool);
LRESULT CALLBACK previewProc(HWND,UINT,WPARAM,LPARAM);
void thumbnail(Bar*, int);
Icon itemIcon(const Item&);
Icon itemThumbnail(const Item&);
void pin(const Item&);
void movePin(int, int);
void appMenu(HWND, const Item&, const Group* group = nullptr);
void openItem(HWND, Item);
void showPanel(bool start = false);
void searchStop();
void searchRefresh();
void queryReady();
void showStudio();
void quick(HWND, bool clock = false);
void aboutMenu(HWND);
void keys(WORD, WORD = 0);
void apply();
void restore();
bool replace(HWND);
void recoveryOnStartup();
wstring stats();
void updateStats();
void runBenchmark();
LRESULT CALLBACK barProc(HWND, UINT, WPARAM, LPARAM);
inline wstring title(HWND h)
{
    wchar_t t[512]{};
    GetWindowTextW(h, t, 512);
    return t;
}
inline bool pinned(const wstring& id)
{
    auto& v = app.cfg.pins;
    return std::find(v.begin(), v.end(), id) != v.end();
}
inline wstring safeMenu(wstring s)
{
    for (auto& c : s)
        if (c == L'&' || c == L'\t')
            c = L' ';
    return s;
}
