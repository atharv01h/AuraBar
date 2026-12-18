#include "experience.h"
#include "devices.h"
#include "hub.h"
#include "layers.h"
#include "notch.h"
#include <set>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.UI.Notifications.Management.h>
#include <winrt/Windows.Storage.Streams.h>

Icon decodeCover(IUnknown*);

namespace
{
using namespace winrt::Windows::UI::Notifications;
using namespace winrt::Windows::UI::Notifications::Management;
using Tick = ULONGLONG;

struct Note
{
    int source = 0;
    wstring heading, body, stamp, appName;
    Tick when = 0;
    bool priority = false, seen = false;
    int id = 0;
    uint32_t winId = 0;
    Icon icon;
};
vector<Note> notes;
struct Banner
{
    HWND h;
    Note note;
    Tick start, end;
    HitMap hits;
};
vector<std::unique_ptr<Banner>> stack;
int serial = 0, collapsed = 0, scrollPos = 0, expanded = -1;
std::set<wstring> collapsedApps;
vector<wstring> winGroups;
Tick focusEnd = 0, alarm = 0, started = 0, accumulated = 0;
int minutes = 5;

UserNotificationListener listener{nullptr};
UserNotificationListener::NotificationChanged_revoker notifToken;
std::map<wstring, Icon> appIcons;
unsigned notifGen = 0;
int notifAccess = -1; // -1=unknown, 0=denied/unsupported, 1=allowed

void repaint()
{
    redraw(app.fly);
    for (auto& b : app.bars)
        redraw(b->h);
    redrawMenuBars();
    redrawNotches();
}
wstring duration(Tick t)
{
    wchar_t v[48];
    t /= 1000;
    swprintf_s(v, L"%02llu:%02llu:%02llu", t / 3600, t / 60 % 60, t % 60);
    return v;
}
wstring formatWinTime(winrt::Windows::Foundation::DateTime dt)
{
    // WinRT DateTime epoch is 1601-01-01 in 100ns ticks (identical to FILETIME).
    LONGLONG ticks = dt.time_since_epoch().count();
    if (ticks <= 0)
        return clockText();
    FILETIME ft{DWORD(ticks & 0xffffffff), DWORD(ticks >> 32)}, lft{};
    SYSTEMTIME st{};
    if (!FileTimeToLocalFileTime(&ft, &lft) || !FileTimeToSystemTime(&lft, &st))
        return clockText();
    wchar_t buf[32]{};
    GetTimeFormatEx(nullptr, 0, &st, app.cfg.format ? L"h:mm tt" : L"HH:mm", buf, 32);
    return buf;
}
void moveBanners()
{
    int i = 0;
    for (auto& b : stack)
    {
        auto r = work(MonitorFromWindow(b->h, MONITOR_DEFAULTTONEAREST));
        int dpi = GetDpiForWindow(b->h), w = scale(354, dpi), height = scale(102, dpi);
        int gap = scale(18, dpi), margin = scale(app.cfg.margin + app.cfg.barHeight, dpi);
        bool left = app.cfg.corner & 1, bottom = app.cfg.corner & 2;
        int x = left ? r.left + gap : r.right - w - gap;
        int y = bottom ? r.bottom - gap - height : r.top + gap;
        if (app.cfg.edge == int(!bottom))
            y += bottom ? -margin : margin;
        if (app.cfg.edge == (left ? 2 : 3))
            x += left ? margin : -margin;
        y += i++ * (height + scale(9, dpi)) * (bottom ? -1 : 1);
        double intro = motionEnabled() ? std::min(1.0, double(GetTickCount64() - b->start) / 180.0) : 1.0;
        double ease = 1.0 - pow(1.0 - intro, 3);
        int slideOffset = int(std::lround((1.0 - ease) * scale(26, dpi))) * (bottom ? 1 : -1);
        SetWindowPos(b->h, nullptr, x, y + slideOffset, w, height,
                     SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    }
    layerRestack();
}
LRESULT CALLBACK bannerProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    auto b = reinterpret_cast<Banner*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!b)
        return DefWindowProcW(h, msg, wp, lp);
    auto& a = b->note;
    switch (msg)
    {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_TIMER: {
        Tick now = GetTickCount64();
        if (now >= b->end || app.locked || quietNow(a.source))
        {
            DestroyWindow(h);
            return 0;
        }
        Tick t = std::min(now - b->start, b->end - now);
        double f = motionEnabled() ? std::min(1., t / 180.) : 1.;
        if (now - b->start < 200)
            moveBanners();
        SetLayeredWindowAttributes(h, 0, BYTE(249 * (1. - pow(1 - f, 3))), LWA_ALPHA);
        SetTimer(h, 1, f < 1 ? 16 : UINT(std::max(16ll, LONGLONG(b->end - now) - 180)), nullptr);
        return 0;
    }
    case WM_PAINT: {
        Surface d(h, b->hits, 20);
        auto color = d.tone(a.priority ? 4 : a.source);
        d.rect(14, 15, 40, 40, blend(d.c.bg, color, 19), 18, 0, 215);
        if (a.icon)
        {
            d.keep.push_back(a.icon);
            d.g.icon(d.r(18, 19, 32, 32), a.icon.get());
        }
        else
            d.glyph(14, 15, 40, marks[a.source % 5], 19, color);
        d.label(65, 10, 220, 22, a.appName.empty() ? wstring(providers[a.source]) : a.appName, 12, color,
                true);
        d.label(65, 31, 264, 25, a.heading, 15, d.c.fg, true);
        d.label(19, 62, d.w - 38, 26, a.body, 13, d.muted);
        d.button(1, d.w - 44, 10, 32, 30, L"\uE711", false, true, 12);
        return 0;
    }
    case WM_LBUTTONUP: {
        bool close = b->hits.hit({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}) == 1;
        DestroyWindow(h);
        if (!close)
            showDetail(Inbox);
        return 0;
    }
    case WM_DESTROY:
        layerUnregister(h);
        SetWindowLongPtrW(h, GWLP_USERDATA, 0);
        std::erase_if(stack, [&](auto& v) { return v.get() == b; });
        glassReleaseTransient(h);
        moveBanners();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
void toast(const Note& a)
{
    if (!app.cfg.popupTime || app.testing || app.bars.empty() || app.cfg.privacy || app.locked ||
        std::any_of(app.bars.begin(), app.bars.end(), [](auto& b) { return b->suppressed; }))
        return;
    if (stack.size() >= 3)
        DestroyWindow(stack.front()->h);
    registerClass(L"AuraBanner", bannerProc);
    auto p = cursor();
    HMONITOR mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    DWORD ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (glassShouldUseNoRedirection())
        ex |= WS_EX_NOREDIRECTIONBITMAP;
    else
        ex |= WS_EX_LAYERED;
    HWND h = CreateWindowExW(ex, L"AuraBanner", L"AuraBar", WS_POPUP, p.x, p.y, 1, 1, nullptr, nullptr,
                             module(), nullptr);
    if (!h)
        return;
    layerRegister(h, LayerBand::Overlay, mon);
    layerSetState(h, true, false);
    auto now = GetTickCount64();
    stack.emplace_back(new Banner{h, a, now, now + 1000 * app.cfg.popupTime, {}});
    SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(stack.back().get()));
    moveBanners();
    shape(h, scale(20, GetDpiForWindow(h)), 98);
    if (!glassIsAttached(h) && (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_LAYERED))
        SetLayeredWindowAttributes(h, 0, motionEnabled() ? 0 : 249, LWA_ALPHA);
    ShowWindow(h, SW_SHOWNOACTIVATE);
    SetTimer(h, 1, 16, nullptr);
}
winrt::fire_and_forget syncWindowsToasts(unsigned gen, bool requestAccess)
{
    try
    {
        if (!listener)
            listener = UserNotificationListener::Current();
        if (!listener)
        {
            notifAccess = 0;
            co_return;
        }
        auto status = listener.GetAccessStatus();
        if (status == UserNotificationListenerAccessStatus::Unspecified && requestAccess)
            status = co_await listener.RequestAccessAsync();
        if (gen != notifGen || app.quitting)
            co_return;
        if (status != UserNotificationListenerAccessStatus::Allowed)
        {
            notifAccess = 0;
            redraw(app.fly);
            co_return;
        }
        notifAccess = 1;
        if (!notifToken)
        {
            notifToken = listener.NotificationChanged(winrt::auto_revoke, [gen](auto&&, auto&&) {
                if (app.main && !app.quitting && gen == notifGen)
                    PostMessageW(app.main, WM_APP + 95, 0, 0);
            });
        }
        auto list = co_await listener.GetNotificationsAsync(NotificationKinds::Toast);
        if (gen != notifGen || app.quitting)
            co_return;

        vector<Note> winNotes;
        std::set<uint32_t> existingIds;
        for (auto& existing : notes)
            if (existing.winId)
                existingIds.insert(existing.winId);

        int count = 0;
        for (uint32_t idx = list.Size(); idx > 0 && count < 48; --idx)
        {
            auto n = list.GetAt(idx - 1);
            wstring appName = L"Windows";
            try
            {
                auto dn = n.AppInfo().DisplayInfo().DisplayName();
                if (!dn.empty())
                    appName = wstring(dn).substr(0, 64);
            }
            catch (...)
            {
            }
            wstring heading, body;
            try
            {
                auto vis = n.Notification().Visual();
                auto bind = vis.GetBinding(KnownNotificationBindings::ToastGeneric());
                if (bind)
                {
                    auto texts = bind.GetTextElements();
                    for (uint32_t ti = 0; ti < texts.Size(); ++ti)
                    {
                        wstring line(texts.GetAt(ti).Text());
                        if (line.empty())
                            continue;
                        if (heading.empty())
                            heading = line.substr(0, 96);
                        else
                        {
                            if (!body.empty())
                                body += L" · ";
                            body += line;
                        }
                    }
                }
            }
            catch (...)
            {
            }
            if (heading.empty() && body.empty())
                heading = appName + L" notification";
            if (body.size() > 240)
                body.resize(240);

            Icon appIc;
            if (auto icIt = appIcons.find(appName); icIt != appIcons.end())
                appIc = icIt->second;
            else if (appIcons.size() < 24 && !lite())
            {
                try
                {
                    auto logo = n.AppInfo().DisplayInfo().GetLogo(winrt::Windows::Foundation::Size{48, 48});
                    if (logo)
                    {
                        auto stream = co_await logo.OpenReadAsync();
                        if (gen != notifGen || app.quitting)
                            co_return;
                        if (stream && stream.Size() <= 512 * 1024)
                        {
                            appIc = decodeCover(reinterpret_cast<IUnknown*>(winrt::get_abi(stream)));
                            if (appIc)
                                appIcons[appName] = appIc;
                        }
                    }
                }
                catch (...)
                {
                }
            }
            Note wn;
            wn.source = System;
            wn.winId = n.Id();
            wn.appName = appName;
            wn.heading = heading;
            wn.body = body;
            wn.stamp = formatWinTime(n.CreationTime());
            wn.when = GetTickCount64();
            wn.seen = existingIds.contains(wn.winId);
            wn.id = ++serial;
            wn.icon = appIc;
            winNotes.push_back(std::move(wn));
            ++count;
        }

        // Preserve AuraBar local notes (winId == 0) and replace Windows notes with fresh snapshot.
        std::erase_if(notes, [](const Note& x) { return x.winId != 0; });
        notes.insert(notes.end(), std::make_move_iterator(winNotes.begin()),
                     std::make_move_iterator(winNotes.end()));
        repaint();
    }
    catch (...)
    {
    }
}
void paintInbox(Surface& d)
{
    int w = d.w;
    d.button(410, 20, 74, 108, 32, L"Windows  ↗", false, false, 12);
    d.button(nav + Rules, 134, 74, w - 270, 32, L"Preferences", false, false, 12);
    if (!notes.empty())
        d.button(411, w - 130, 74, 110, 32, L"Clear all", false, false, 12);
    else if (notifAccess != 1)
        d.button(415, w - 130, 74, 110, 32, L"Allow toasts", true, false, 11);

    // Compact Interactive Widgets Strip
    auto act = activitySummary();
    d.card(20, 114, (w - 48) / 2, 54, d.tile, 14);
    d.hit.add(nav + Calendar, d.r(20, 114, (w - 48) / 2, 54));
    d.glyph(28, 123, 36, L"\uE787", 17, d.tone(1));
    d.label(66, 120, (w - 48) / 2 - 74, 20, dateText(), 12, d.c.fg, true);
    d.label(66, 141, (w - 48) / 2 - 74, 18, clockText(app.cfg.seconds) + L" · Calendar ↗", 10, d.muted);

    int wx = (w + 8) / 2;
    d.card(wx, 114, (w - 48) / 2, 54, act.focusActive ? d.fill : d.tile, 14);
    d.hit.add(450, d.r(wx, 114, (w - 48) / 2, 54));
    d.glyph(wx + 8, 123, 36, act.timerRunning ? L"\uE916" : L"\uE708", 17, d.tone(2));
    d.label(wx + 46, 120, (w - 48) / 2 - 54, 20,
            act.timerRunning ? L"Timer running" : (act.focusActive ? L"Focus Active" : L"Do Not Disturb"), 12,
            d.c.fg, true);
    d.label(wx + 46, 141, (w - 48) / 2 - 54, 18,
            act.timerRunning ? duration(Tick(act.timerSecondsLeft) * 1000)
                             : (act.focusActive ? L"Tap to end" : L"Tap to quiet alerts"),
            10, act.focusActive ? d.c.accent : d.muted);

    for (auto& a : notes)
        a.seen = true;
    if (notes.empty())
    {
        d.glyph(w / 2 - 32, 214, 64, L"\uEA8F", 32, d.c.accent);
        d.label(24, 286, w - 48, 34, L"All caught up", 20, d.c.fg, true, true);
        d.label(24, 322, w - 48, 30,
                notifAccess == 1 ? L"Windows toasts and AuraBar alerts appear here."
                                 : L"AuraBar alerts appear here. Grant access to mirror Windows toasts.",
                12, d.muted, false, true);
        if (notifAccess != 1)
            d.button(415, w / 2 - 105, 364, 210, 34, L"Grant notification access", true, false, 12);
    }
    int k = 0, y = 178;
    winGroups.clear();
    std::set<wstring> done;
    for (auto& a : notes)
    {
        wstring gkey = a.winId ? a.appName : providers[a.source];
        if (!done.insert(gkey).second)
            continue;
        int j = a.source;
        auto ink = d.tone(a.winId ? int(winGroups.size() + 2) : j);
        int wgIdx = -1;
        if (a.winId)
        {
            wgIdx = int(winGroups.size());
            winGroups.push_back(gkey);
        }
        bool isCollapsed = a.winId ? collapsedApps.contains(gkey) : ((collapsed & (1 << j)) != 0);
        if (k++ >= scrollPos && y + 40 < d.ht - 54)
        {
            if (a.icon)
            {
                d.keep.push_back(a.icon);
                d.g.icon(d.r(22, y + 6, 22, 22), a.icon.get());
            }
            else
                d.glyph(18, y, 34, marks[j], 16, ink);
            int count = int(std::count_if(notes.begin(), notes.end(), [&](auto& n) {
                return (n.winId ? n.appName : providers[n.source]) == gkey;
            }));
            d.label(54, y, 174, 34, gkey + L"   ·   " + to_wstring(count), 13, d.c.fg, true);
            d.hit.add(a.winId ? 1500 + wgIdx : 420 + j, d.r(20, y, w - 154, 35));
            d.glyph(w - 178, y, 34, isCollapsed ? L"\uE76C" : L"\uE70D", 12, ink);
            d.button(a.winId ? 1600 + wgIdx : 430 + j, w - 131, y + 2, 109, 30, L"Clear group", false, false,
                     12);
            y += 39;
        }
        if (isCollapsed)
            continue;
        for (size_t idx = 0; idx < notes.size(); ++idx)
        {
            auto& n = notes[idx];
            wstring nkey = n.winId ? n.appName : providers[n.source];
            if (nkey != gkey || k++ < scrollPos)
                continue;
            bool big = expanded == n.id;
            int h = big ? 112 : 68;
            if (y + h > d.ht - 53)
            {
                y = d.ht;
                break;
            }
            int index = int(idx);
            d.hit.add(500 + index, d.r(20, y, w - 40, h));
            d.card(20, y, w - 40, h, d.hit.hover == 500 + index ? d.fill : d.tile);
            d.label(35, y + 6, w - 208, 26, n.heading, 14, n.priority ? d.tone(4) : d.c.fg, true);
            d.label(w - 149, y + 7, 84, 23, n.stamp, 12, d.muted, false, true);
            d.label(35, y + 31, w - 85, big ? 42 : 26, n.body, 13, d.muted);
            d.button(600 + index, w - 61, y + 7, 30, 28, L"\uE711", false, true, 11);
            if (big)
                d.button(700 + index, 35, y + 72, 178, 30,
                         n.winId ? L"Open Windows alerts ↗" : L"Open " + wstring(providers[j]));
            y += h + 8;
        }
    }
    if (scrollPos)
        d.button(412, 20, d.ht - 46, 76, 32, L"Earlier");
    if (y >= d.ht - 53 || k > scrollPos + 5)
        d.button(413, w - 97, d.ht - 46, 76, 32, L"More");
    d.label(100, d.ht - 46, w - 200, 32, notifAccess == 1 ? L"Windows & session" : L"This session", 12,
            d.muted, false, true);
}
void step(Surface& d, int y, int id, const wstring& name, const wstring& value)
{
    d.label(25, y, d.w - 210, 35, name, 14, d.c.fg, true);
    d.button(id, d.w - 196, y, 34, 34, L"−");
    d.label(d.w - 161, y, 98, 34, value, 14, d.c.accent, true, true);
    d.button(id + 1, d.w - 61, y, 34, 34, L"+");
}
} // namespace
void clearBanners()
{
    while (!stack.empty())
        DestroyWindow(stack.back()->h);
}
void startNotifications(HWND h)
{
    (void)h;
    if (app.testing)
        return;
    ++notifGen;
    syncWindowsToasts(notifGen, false);
}
void stopNotifications()
{
    ++notifGen;
    notifToken.revoke();
    listener = nullptr;
    appIcons.clear();
}
void refreshNotifications(bool requestAccess)
{
    if (app.testing)
        return;
    syncWindowsToasts(notifGen, requestAccess);
}
ActivitySummary activitySummary()
{
    ActivitySummary out;
    Tick now = GetTickCount64();
    out.timerRunning = alarm > now;
    out.timerSecondsLeft = out.timerRunning ? int((alarm - now + 999) / 1000) : 0;
    out.watchRunning = started != 0;
    out.watchMs = accumulated + (started ? now - started : 0);
    out.focusActive = focused();
    out.unreadNotes = unread();
    if (!notes.empty())
    {
        out.lastHeading = notes.front().heading;
        out.lastBody = notes.front().body;
        out.lastStamp = notes.front().stamp;
    }
    return out;
}
void toggleTimerQuick()
{
    Tick now = GetTickCount64();
    alarm = alarm ? 0 : now + minutes * 60000;
    checkTimers();
}
void toggleWatchQuick()
{
    Tick now = GetTickCount64();
    if (started)
    {
        accumulated += now - started;
        started = 0;
    }
    else
        started = now;
    repaint();
}
void resetWatchQuick()
{
    accumulated = started = 0;
    repaint();
}
void dismissLatestNote()
{
    if (!notes.empty())
        notes.front().seen = true;
    repaint();
    redrawMenuBars();
}
int unread()
{
    return int(std::count_if(notes.begin(), notes.end(), [](auto& a) { return !a.seen; }));
}
bool focused()
{
    auto& c = app.cfg;
    SYSTEMTIME t;
    GetLocalTime(&t);
    int hr = t.wHour;
    bool scheduled =
        c.schedule && (c.beginHour < c.endHour ? hr >= c.beginHour && hr < c.endHour
                                               : hr >= c.beginHour || hr < c.endHour);
    return c.quiet || focusEnd > GetTickCount64() || scheduled;
}
bool quietNow(int source)
{
    if (app.locked || app.quitting)
        return true;
    QUERY_USER_NOTIFICATION_STATE state{};
    if (SUCCEEDED(SHQueryUserNotificationState(&state)) && state != QUNS_ACCEPTS_NOTIFICATIONS)
        return true;
    return focused() && !(app.cfg.exceptions & (1 << source));
}
void pushEvent(int source, wstring heading, wstring body, int cue, bool priority)
{
    if (app.quitting || source < 0 || source > 4 || !(app.cfg.sources & (1 << source)))
        return;
    if (app.cfg.privacy && source != Time)
        return;
    Tick now = GetTickCount64();
    if (std::any_of(notes.begin(), notes.end(), [&](auto& n) {
            return !n.winId && n.source == source && n.heading == heading && n.body == body &&
                   now - n.when < 3000;
        }))
        return;
    notes.insert(notes.begin(),
                 {source, heading.substr(0, 96), body.substr(0, 240), clockText(), L"", now, priority,
                  false, ++serial, 0, {}});
    size_t localCount = std::count_if(notes.begin(), notes.end(), [](const Note& x) { return !x.winId; });
    while (localCount > 64)
    {
        auto it = std::find_if(notes.rbegin(), notes.rend(), [](const Note& x) { return !x.winId; });
        if (it == notes.rend())
            break;
        notes.erase(std::next(it).base());
        --localCount;
    }
    scrollPos = 0;
    if (!quietNow(source))
    {
        if (!app.cfg.urgent || priority || source != Dock)
        {
            if (app.cfg.notch && primaryNotchHandle())
                notchNotifyEvent(heading, body, 0, priority);
            else
                toast(notes.front());
        }
        playCue(cue);
    }
    repaint();
}
void checkTimers()
{
    Tick now = GetTickCount64();
    KillTimer(app.main, 89);
    for (Tick* due : {&alarm, &focusEnd})
        if (*due && now >= *due)
        {
            *due = 0;
            pushEvent(Time, due == &alarm ? L"Timer finished" : L"Focus complete",
                      due == &alarm ? L"Your countdown has ended." : L"Time for a short break.", Alert, true);
        }
    Tick next = alarm && focusEnd ? std::min(alarm, focusEnd) : std::max(alarm, focusEnd);
    if (next)
        SetTimer(app.main, 89, UINT(next - now), nullptr);
    repaint();
}
void activityScroll(int delta)
{
    scrollPos = std::clamp(scrollPos + delta, 0, std::max(0, int(notes.size()) - 1));
    redraw(app.fly);
}
void activityPaint(Surface& d, int mode)
{
    auto& c = app.cfg;
    int w = d.w;
    auto now = GetTickCount64();
    if (mode == Inbox)
        return paintInbox(d);
    if (mode == Clocks)
    {
        d.card(20, 78, w - 40, 136, d.tile);
        d.label(39, 92, 180, 25, L"STOPWATCH", 12, d.tone(0), true);
        d.label(38, 120, w - 174, 65, duration(accumulated + (started ? now - started : 0)), 30, d.c.fg,
                true);
        d.button(440, w - 133, 96, 94, 38, started ? L"Pause" : L"Start", true);
        d.button(441, w - 133, 146, 94, 38, L"Reset");
        d.card(20, 228, w - 40, 145, d.tile);
        d.label(39, 241, w - 80, 24, L"COUNTDOWN", 12, d.tone(3), true);
        if (!alarm)
            step(d, 269, 442, L"    Duration", to_wstring(minutes) + L" min");
        else
            d.label(38, 264, w - 76, 48, duration(alarm > now ? alarm - now + 999 : 0), 26, d.c.fg, true);
        d.button(444, 39, 318, w - 78, 38, alarm ? L"Cancel timer" : L"Start timer", !alarm);
        for (int i = 0; i < 3; i++)
        {
            int span = (w - 34) / 3, x = 20 + span * i;
            d.card(x, 391, span - 7, 87, d.tile);
            d.label(x, 400, span - 7, 24, i == 0 ? L"UTC" : i == 1 ? L"India" : L"Japan", 13, d.muted, true,
                    true);
            SYSTEMTIME utc, t;
            GetSystemTime(&utc);
            TIME_ZONE_INFORMATION z{};
            z.Bias = i == 0 ? 0 : i == 1 ? -330 : -540;
            SystemTimeToTzSpecificLocalTime(&z, &utc, &t);
            wchar_t s[32]{};
            GetTimeFormatEx(nullptr, 0, &t, c.format ? L"h:mm tt" : L"HH:mm", s, 32);
            d.label(x, 427, span - 7, 32, s, 17, d.c.fg, true, true);
        }
        d.button(nav + Calendar, 20, 499, w - 40, 38, L"Calendar");
    }
    if (mode == Focus)
    {
        d.card(20, 78, w - 40, 100, blend(d.c.bg, d.tone(2), 15));
        d.glyph(32, 94, 50, L"\uE708", 24, d.tone(2));
        d.label(86, 97, w - 235, 25, focused() ? L"Focus active" : L"Available", 16, d.c.fg, true);
        d.label(86, 122, w - 235, 30, focusEnd > now ? duration(focusEnd - now + 999) : L"AuraBar only", 13,
                d.muted);
        d.button(450, w - 139, 107, 97, 39, focusEnd ? L"End session" : L"Start", true);
        for (int i = 0; i < 3; i++)
        {
            int span = (w - 34) / 3;
            d.button(451 + i, 20 + i * span, 196, span - 6, 36,
                     i == 0 ? L"Study" : i == 1 ? L"Work" : L"Gaming", c.activity == i);
        }
        step(d, 249, 454, L"Session length", to_wstring(c.focusLength) + L" min");
        d.button(456, 20, 303, (w - 47) / 2, 40, c.quiet ? L"Unmute AuraBar" : L"Mute AuraBar", c.quiet);
        d.button(457, (w + 7) / 2, 303, (w - 47) / 2, 40,
                 c.schedule ? L"Daily schedule on" : L"Daily schedule off", c.schedule);
        step(d, 362, 458, L"From", to_wstring(c.beginHour) + L":00");
        step(d, 411, 460, L"Until", to_wstring(c.endHour) + L":00");
        d.button(nav + Rules, 20, 483, (w - 48) / 2, 42, L"Exceptions");
        d.button(462, (w + 8) / 2, 483, (w - 48) / 2, 42, L"Windows focus  ↗");
    }
    if (mode == Rules)
    {
        d.label(25, 79, w - 50, 31, L"Source", 13, d.muted, true);
        d.label(w - 212, 79, 90, 31, L"History", 12, d.muted, true, true);
        d.label(w - 119, 79, 98, 31, L"In focus", 12, d.muted, true, true);
        for (int i = 0; i < 5; i++)
        {
            int y = 111 + i * 43;
            d.glyph(23, y, 34, marks[i], 16, d.tone(i));
            d.label(64, y, w - 276, 35, providers[i], 14, d.c.fg, true);
            d.button(470 + i, w - 212, y, 90, 34, c.sources & (1 << i) ? L"On" : L"Off",
                     c.sources & (1 << i));
            d.button(475 + i, w - 115, y, 90, 34, c.exceptions & (1 << i) ? L"Allow" : L"Quiet",
                     c.exceptions & (1 << i));
        }
        step(d, 338, 480, L"Popup duration", c.popupTime ? to_wstring(c.popupTime) + L" sec" : L"Off");
        const wchar_t* corners[] = {L"Top right", L"Top left", L"Bottom right", L"Bottom left"};
        d.button(482, 20, 389, (w - 48) / 2, 38, corners[c.corner]);
        d.button(483, (w + 8) / 2, 389, (w - 48) / 2, 38,
                 c.urgent ? L"Quiet pin changes" : L"Show pin changes", c.urgent);
        d.button(nav + Chimes, 20, 445, w - 40, 40, L"Sounds");
        d.button(nav + Focus, 20, 497, w - 40, 40, L"Focus & schedule");
    }
    if (mode == Chimes)
    {
        const wchar_t* themesList[] = {L"Silent", L"Prism", L"Felt", L"Glass", L"WAV…"};
        for (int i = 0; i < 5; i++)
        {
            int span = (w - 32) / 5;
            d.button(800 + i, 20 + i * span, 78, span - 6, 36, themesList[i], c.sounds == i, false, 12);
        }
        step(d, 130, 806, L"Sound volume", to_wstring(c.volume) + L"%");
        for (int i = 0; i < 12; i++)
        {
            int x = 20 + (i % 2) * (w - 32) / 2, y = 185 + (i / 2) * 52, len = (w - 48) / 2;
            bool on = c.cues & (1 << i);
            d.button(810 + i, x, y, len - 41, 44, events[i], on, false, 12);
            d.button(830 + i, x + len - 37, y, 37, 44, L"\uE768", false, true);
        }
        d.label(20, 507, w - 40, 33,
                c.sounds == 4 ? fs::path(c.wave).filename().wstring()
                              : L"Select events to enable. Use ▷ to preview.",
                12, d.muted, false, true);
    }
}
void activityAction(HWND h, int mode, int id)
{
    auto& c = app.cfg;
    auto now = GetTickCount64();
    auto toggle = [&](int Settings::* f) { saveChoice(f, !(c.*f)); };
    if (id == 410 && !app.testing)
    {
        DestroyWindow(h);
        keys(VK_LWIN, 'N');
        return;
    }
    if (id == 415 && !app.testing)
    {
        refreshNotifications(true);
        if (notifAccess == 0)
            openItem(app.main, Item(L"Windows notifications", L"ms-settings:notifications", L"Settings", Kind::Setting));
        redraw(h);
        return;
    }
    if (id == 414 && !app.testing)
    {
        DestroyWindow(h);
        openItem(app.main, Item(L"Windows notifications", L"ms-settings:notifications", L"Settings", Kind::Setting));
        return;
    }
    if (id == 411)
    {
        if (listener && notifAccess == 1 && !app.testing)
        {
            try
            {
                listener.ClearNotifications();
            }
            catch (...)
            {
            }
        }
        notes.clear();
        clearBanners();
        scrollPos = 0;
    }
    if (id == 412 || id == 413)
        activityScroll(id == 412 ? -1 : 1);
    if (id >= 420 && id < 425)
    {
        collapsed ^= 1 << (id - 420);
        scrollPos = 0;
    }
    if (id >= 430 && id < 435)
    {
        std::erase_if(notes, [&](auto& n) { return !n.winId && n.source == id - 430; });
        scrollPos = 0;
    }
    if (id >= 1500 && id < 1600 && id - 1500 < int(winGroups.size()))
    {
        const auto& g = winGroups[id - 1500];
        if (!collapsedApps.erase(g))
            collapsedApps.insert(g);
        scrollPos = 0;
    }
    if (id >= 1600 && id < 1700 && id - 1600 < int(winGroups.size()))
    {
        const auto& g = winGroups[id - 1600];
        for (auto& n : notes)
            if (n.winId && n.appName == g && listener && notifAccess == 1 && !app.testing)
                try
                {
                    listener.RemoveNotification(n.winId);
                }
                catch (...)
                {
                }
        std::erase_if(notes, [&](auto& n) { return n.winId && n.appName == g; });
        scrollPos = 0;
    }
    if (id >= 500 && id < 800 && id % 100 < int(notes.size()))
    {
        auto a = notes[id % 100];
        if (id < 600)
            expanded = expanded == a.id ? -1 : a.id;
        else if (id < 700)
        {
            if (a.winId && listener && notifAccess == 1 && !app.testing)
                try
                {
                    listener.RemoveNotification(a.winId);
                }
                catch (...)
                {
                }
            notes.erase(notes.begin() + id % 100);
            activityScroll(0);
        }
        else if (a.winId && !app.testing)
        {
            DestroyWindow(h);
            keys(VK_LWIN, 'N');
            return;
        }
        else if (a.source == Transfer || a.source == Workspace)
        {
            DestroyWindow(h);
            hub::open(a.source == Transfer ? hub::Drop : hub::Resume);
            return;
        }
        else
            return showDetail(a.source == Time ? Clocks : Home);
    }
    if (id == 440)
    {
        if (started)
        {
            accumulated += now - started;
            started = 0;
        }
        else
            started = now;
    }
    if (id == 441)
        accumulated = started = 0;
    if (id == 442 || id == 443)
        minutes = std::clamp(minutes + (id == 442 ? -1 : 1), 1, 180);
    if (id == 444)
        alarm = alarm ? 0 : now + minutes * 60000;
    if (id == 450)
        focusEnd = focusEnd ? 0 : now + c.focusLength * 60000;
    if (id >= 451 && id <= 453)
    {
        saveChoice(&Settings::activity, id - 451);
        saveChoice(&Settings::focusLength, id == 451 ? 25 : id == 452 ? 50 : 90);
    }
    if (id == 454 || id == 455)
        saveChoice(&Settings::focusLength, std::clamp(c.focusLength + (id == 454 ? -1 : 1), 1, 180));
    if (id == 456)
        toggle(&Settings::quiet);
    if (id == 457)
        toggle(&Settings::schedule);
    if (id == 458 || id == 459)
        saveChoice(&Settings::beginHour, (c.beginHour + (id == 458 ? 23 : 1)) % 24);
    if (id == 460 || id == 461)
        saveChoice(&Settings::endHour, (c.endHour + (id == 460 ? 23 : 1)) % 24);
    if (id == 462 && !app.testing)
    {
        DestroyWindow(h);
        openItem(app.main, Item(L"Windows focus", L"ms-settings:quiethours", L"Settings", Kind::Setting));
        return;
    }
    if (id >= 470 && id < 475)
        saveChoice(&Settings::sources, c.sources ^ (1 << (id - 470)));
    if (id >= 475 && id < 480)
        saveChoice(&Settings::exceptions, c.exceptions ^ (1 << (id - 475)));
    if (id == 480 || id == 481)
        saveChoice(&Settings::popupTime, std::clamp(c.popupTime + (id == 480 ? -1 : 1), 0, 15));
    if (id == 482)
        saveChoice(&Settings::corner, (c.corner + 1) % 4);
    if (id == 483)
        toggle(&Settings::urgent);
    if (id >= 800 && id <= 803)
    {
        saveChoice(&Settings::sounds, id - 800);
        stopCues();
    }
    if (id == 804)
        chooseWave(h);
    if (id == 806 || id == 807)
        saveChoice(&Settings::volume, std::clamp(c.volume + (id == 806 ? -5 : 5), 0, 100));
    if (id >= 810 && id < 822)
        saveChoice(&Settings::cues, c.cues ^ (1 << (id - 810)));
    if (id >= 830 && id < 842)
        playCue(id - 830, true);
    if (mode == Focus || mode == Clocks)
        checkTimers();
    repaint();
}
vector<AlertBrief> recentAlerts(size_t limit)
{
    vector<AlertBrief> out;
    out.reserve(std::min(limit, notes.size()));
    for (const auto& n : notes)
    {
        if (out.size() >= limit)
            break;
        out.push_back({n.id, n.heading, n.body, n.stamp, n.appName, n.icon});
    }
    return out;
}
void dismissAlertById(int id)
{
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.id == id; });
    if (it == notes.end())
        return;
    if (it->winId && listener && notifAccess == 1 && !app.testing)
    {
        try
        {
            listener.RemoveNotification(it->winId);
        }
        catch (...)
        {
        }
    }
    notes.erase(it);
    activityScroll(0);
    repaint();
}
void setFocusTimerMinutes(int mins)
{
    int clamped = std::clamp(mins, 1, 180);
    app.cfg.focusLength = clamped;
    saveSettings(config(), app.cfg);
    focusEnd = GetTickCount64() + ULONGLONG(clamped) * 60000ULL;
    checkTimers();
    repaint();
}
