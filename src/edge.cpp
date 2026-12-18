#include "app.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.ViewManagement.h>
namespace
{
std::map<HWND, RECT> reservations;
}
extern bool windowsLight;
bool isWindowsLight()
{
    DWORD v = 0, sz = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &sz) == ERROR_SUCCESS)
        return v != 0;
    return windowsLight;
}
void setWindowsLight(bool light)
{
    if (app.testing)
        return;
    DWORD v = light ? 1 : 0;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_SET_VALUE, &key) == ERROR_SUCCESS)
    {
        RegSetValueExW(key, L"AppsUseLightTheme", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof v);
        RegSetValueExW(key, L"SystemUsesLightTheme", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof v);
        RegCloseKey(key);
        SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, LPARAM(L"ImmersiveColorSet"),
                            SMTO_ABORTIFHUNG, 150, nullptr);
    }
    windowsLight = light;
    app.cfg.syncTheme = 1;
    saveSettings(config(), app.cfg);
    apply();
}
std::optional<bool> nightLightState()
{
    BYTE data[128]{};
    DWORD sz = sizeof data;
    if (RegGetValueW(HKEY_CURRENT_USER,
                     L"Software\\Microsoft\\Windows\\CurrentVersion\\CloudStore\\Store\\DefaultAccount\\Current\\default$windows.data.bluelightreduction.bluelightreductionstate\\windows.data.bluelightreduction.bluelightreductionstate",
                     L"Data", RRF_RT_REG_BINARY, nullptr, data, &sz) == ERROR_SUCCESS &&
        sz >= 24)
        return data[18] == 0x15;
    return {};
}
void syncTheme()
{
    if (!app.cfg.syncTheme)
        return;
    try
    {
        using namespace winrt::Windows::UI::ViewManagement;
        auto value = UISettings().GetColorValue(UIColorType::Background);
        windowsLight = int(value.R) + value.G + value.B > 382;
    }
    catch (...)
    {
        windowsLight = false;
    }
}
void releaseEdge(HWND h)
{
    if (!reservations.erase(h))
        return;
    APPBARDATA data{sizeof data};
    data.hWnd = h;
    SHAppBarMessage(ABM_REMOVE, &data);
}
void updateEdge(Bar& b)
{
    auto& s = app.cfg;
    bool wantReserve = (s.dockVisibility == 4 || s.reserveSpace) && s.dockVisibility != 1 &&
                       s.dockVisibility != 3 && !s.hide && !b.suppressed;
    if (app.testing || !wantReserve || app.replacing)
    {
        releaseEdge(b.h);
        return;
    }
    APPBARDATA data{sizeof data};
    data.hWnd = b.h;
    data.uCallbackMessage = WM_APP + 117;
    if (!reservations.contains(b.h))
    {
        if (!SHAppBarMessage(ABM_NEW, &data))
            return;
        reservations[b.h] = {};
    }
    UINT edges[] = {ABE_BOTTOM, ABE_TOP, ABE_LEFT, ABE_RIGHT};
    data.uEdge = edges[s.edge];
    int height = s.layout == 3 ? std::min(s.barHeight, 44) : s.layout == 4 ? 48 : s.barHeight;
    int amount = scale(height + (s.layout ? 2 * s.margin : 0), GetDpiForWindow(b.h));
    auto& r = data.rc;
    r = work(b.monitor, true);
    auto fit = [&] {
        switch (data.uEdge)
        {
        case ABE_BOTTOM:
            r.top = r.bottom - amount;
            break;
        case ABE_TOP:
            if (s.menuBar)
                r.top += menuBarHeightPx(b.monitor);
            r.bottom = r.top + amount;
            break;
        case ABE_LEFT:
            r.right = r.left + amount;
            break;
        case ABE_RIGHT:
            r.left = r.right - amount;
            break;
        }
    };
    fit();
    SHAppBarMessage(ABM_QUERYPOS, &data);
    fit();
    if (EqualRect(&reservations[b.h], &r))
        return;
    SHAppBarMessage(ABM_SETPOS, &data);
    reservations[b.h] = r;
}
RECT available(const Bar& b)
{
    if (auto i = reservations.find(b.h); i != reservations.end() && !IsRectEmpty(&i->second))
        return i->second;
    auto r = work(b.monitor);
    if (app.cfg.menuBar && app.cfg.edge == 1)
    {
        auto mr = work(b.monitor, true);
        r.top = std::max(r.top, mr.top + menuBarHeightPx(b.monitor));
    }
    return r;
}
