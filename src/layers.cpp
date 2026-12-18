#include "layers.h"
#include "app.h"
#include <shobjidl.h>

namespace
{
struct LayerEntry
{
    HWND h = nullptr;
    LayerBand band = LayerBand::Dock;
    HMONITOR mon = nullptr;
    bool visible = true;
    bool bottomBand = false;
};

vector<LayerEntry> entries;
bool restackBusy = false;
ComPtr<IVirtualDesktopManager> vdm;
bool vdmTried = false;

IVirtualDesktopManager* virtualDesktopMgr()
{
    if (!vdmTried)
    {
        vdmTried = true;
        CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&vdm));
    }
    return vdm.Get();
}

bool isCloaked(HWND hwnd)
{
    DWORD cloak = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloak, sizeof cloak)) && cloak != 0;
}

bool isAppWindowCandidate(HWND w)
{
    if (!w || !IsWindowVisible(w) || IsIconic(w))
        return false;
    if (w == GetShellWindow() || isDesktopShellWindow(w))
        return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId())
        return false;
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if (ex & WS_EX_TOOLWINDOW)
        return false;
    if (ex & WS_EX_NOACTIVATE)
        return false;
    if (isCloaked(w))
        return false;
    if (!isWindowOnCurrentVirtualDesktop(w))
        return false;
    RECT rc = extendedFrameBounds(w);
    return width(rc) > 20 && height(rc) > 20;
}
} // namespace

LayerPlacement evaluateVisibility(VisibilityMode mode, const WindowSnapshot& snap)
{
    if (snap.sessionLocked || snap.secureDesktop)
        return LayerPlacement::Hidden;

    if (snap.foregroundIsFullscreen && snap.yieldFullscreenSetting && !snap.foregroundIsOwn)
        return LayerPlacement::Hidden;

    switch (mode)
    {
    case VisibilityMode::AlwaysOnTop:
        return LayerPlacement::TopmostVisible;

    case VisibilityMode::ReservedSpace:
        return LayerPlacement::TopmostVisible;

    case VisibilityMode::DesktopOnly:
        if (snap.interactiveActive || snap.foregroundIsDesktop || !snap.foregroundOverlapsRect)
            return LayerPlacement::TopmostVisible;
        return LayerPlacement::Hidden;

    case VisibilityMode::Intelligent:
        if (snap.interactiveActive || snap.edgeHovered || snap.foregroundIsDesktop)
            return LayerPlacement::TopmostVisible;
        if (snap.foregroundIsMaximizedOrSnapped && snap.foregroundOverlapsRect)
            return LayerPlacement::TopmostCollapsed;
        return LayerPlacement::TopmostVisible;

    case VisibilityMode::AutoHide:
        if (snap.interactiveActive || snap.edgeHovered)
            return LayerPlacement::TopmostVisible;
        return LayerPlacement::TopmostCollapsed;
    }
    return LayerPlacement::TopmostVisible;
}

bool isSecureDesktopActive()
{
    HDESK desk = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!desk)
        return true;
    wchar_t name[64]{};
    DWORD needed = 0;
    bool isDefault = GetUserObjectInformationW(desk, UOI_NAME, name, sizeof(name), &needed) &&
                     _wcsicmp(name, L"Default") == 0;
    CloseDesktop(desk);
    return !isDefault;
}

bool isDesktopShellWindow(HWND hwnd)
{
    if (!hwnd)
        return true;
    if (hwnd == GetShellWindow() || hwnd == GetDesktopWindow())
        return true;
    wchar_t cls[64]{};
    if (!GetClassNameW(hwnd, cls, 64))
        return false;
    return _wcsicmp(cls, L"Progman") == 0 || _wcsicmp(cls, L"WorkerW") == 0;
}

bool isWindowOnCurrentVirtualDesktop(HWND hwnd)
{
    if (!hwnd)
        return true;
    if (auto* mgr = virtualDesktopMgr())
    {
        BOOL onCurrent = TRUE;
        if (SUCCEEDED(mgr->IsWindowOnCurrentVirtualDesktop(hwnd, &onCurrent)))
            return onCurrent != FALSE;
    }
    return true;
}

RECT extendedFrameBounds(HWND hwnd)
{
    RECT rc{};
    if (!hwnd)
        return rc;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof rc)) &&
        !IsRectEmpty(&rc))
        return rc;
    GetWindowRect(hwnd, &rc);
    return rc;
}

bool isFullscreenWindowOnMonitor(HWND fg, HMONITOR mon)
{
    if (!fg || !mon || !IsWindow(fg) || !IsWindowVisible(fg) || IsIconic(fg))
        return false;
    if (isDesktopShellWindow(fg))
        return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == GetCurrentProcessId())
        return false;
    if (isCloaked(fg) || !isWindowOnCurrentVirtualDesktop(fg))
        return false;

    HMONITOR fgMon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    if (fgMon != mon)
        return false;

    RECT monRc = work(mon, true);
    RECT winRc = extendedFrameBounds(fg);
    RECT rawRc = bounds(fg);
    RECT usedRc = IsRectEmpty(&winRc) ? rawRc : winRc;

    bool coversMonitor = usedRc.left <= monRc.left + 1 && usedRc.top <= monRc.top + 1 &&
                         usedRc.right >= monRc.right - 1 && usedRc.bottom >= monRc.bottom - 1;
    if (!coversMonitor)
    {
        coversMonitor = rawRc.left <= monRc.left + 1 && rawRc.top <= monRc.top + 1 &&
                        rawRc.right >= monRc.right - 1 && rawRc.bottom >= monRc.bottom - 1;
    }
    if (!coversMonitor)
        return false;

    LONG_PTR style = GetWindowLongPtrW(fg, GWL_STYLE);
    if (!(style & WS_CAPTION))
        return true;

    // Catch browser/video/Direct3D fullscreen apps that retain WS_CAPTION while expanding client to full monitor.
    RECT cr{};
    if (GetClientRect(fg, &cr))
    {
        POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
        ClientToScreen(fg, &tl);
        ClientToScreen(fg, &br);
        if (tl.x <= monRc.left + 1 && tl.y <= monRc.top + 1 && br.x >= monRc.right - 1 &&
            br.y >= monRc.bottom - 1)
            return true;
    }

    QUERY_USER_NOTIFICATION_STATE quns{};
    if (SUCCEEDED(SHQueryUserNotificationState(&quns)) &&
        (quns == QUNS_RUNNING_D3D_FULL_SCREEN || quns == QUNS_PRESENTATION_MODE || quns == QUNS_BUSY))
        return true;

    return false;
}

WindowSnapshot captureMonitorSnapshot(HMONITOR mon, RECT targetRect, bool edgeHovered, bool interactiveActive,
                                      bool yieldFullscreen)
{
    WindowSnapshot snap;
    snap.sessionLocked = app.locked;
    snap.secureDesktop = !app.testing && isSecureDesktopActive();
    snap.edgeHovered = edgeHovered;
    snap.interactiveActive = interactiveActive;
    snap.yieldFullscreenSetting = yieldFullscreen;

    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg)
        GetWindowThreadProcessId(fg, &fgPid);
    snap.foregroundIsOwn = fg && fgPid == GetCurrentProcessId();
    snap.foregroundIsDesktop = isDesktopShellWindow(fg);

    if (app.testing)
        return snap;

    snap.foregroundIsFullscreen = isFullscreenWindowOnMonitor(fg, mon);

    RECT monWork = work(mon, false);
    RECT monFull = work(mon, true);
    auto checkWindow = [&](HWND w) {
        if (!isAppWindowCandidate(w))
            return;
        if (MonitorFromWindow(w, MONITOR_DEFAULTTONULL) != mon)
            return;
        RECT rc = extendedFrameBounds(w);
        RECT inter{};
        if (IntersectRect(&inter, &rc, &targetRect))
            snap.foregroundOverlapsRect = true;

        bool zoomed = IsZoomed(w) != FALSE;
        bool snappedTop = rc.top <= monWork.top + 4 && rc.bottom >= monWork.top + height(monWork) / 2;
        bool snappedBottom = rc.bottom >= monWork.bottom - 4 && rc.top <= monWork.bottom - height(monWork) / 2;
        bool nearlyFullWork = width(rc) >= width(monWork) - 16 && height(rc) >= height(monWork) - 16;
        bool coversWorkTop = rc.top <= monFull.top + 2 && width(rc) >= width(monWork) / 2;
        if (zoomed || nearlyFullWork || (snappedTop && targetRect.top <= monWork.top + 48) ||
            (snappedBottom && targetRect.bottom >= monWork.bottom - 48) ||
            (coversWorkTop && targetRect.top <= monWork.top + 48))
        {
            if (IntersectRect(&inter, &rc, &targetRect))
                snap.foregroundIsMaximizedOrSnapped = true;
        }
    };

    if (fg && !snap.foregroundIsOwn && !snap.foregroundIsDesktop)
        checkWindow(fg);

    // Also detect any visible maximized window on this monitor even if a small dialog/own window currently has focus.
    if (!snap.foregroundIsMaximizedOrSnapped)
    {
        struct EnumCtx
        {
            HMONITOR mon;
            RECT target;
            bool maxSnap;
            bool overlaps;
        } ctx{mon, targetRect, false, false};

        EnumWindows(
            [](HWND w, LPARAM lp) -> BOOL {
                auto* c = reinterpret_cast<EnumCtx*>(lp);
                if (!isAppWindowCandidate(w))
                    return TRUE;
                if (MonitorFromWindow(w, MONITOR_DEFAULTTONULL) != c->mon)
                    return TRUE;
                RECT rc = extendedFrameBounds(w);
                RECT inter{};
                if (!IntersectRect(&inter, &rc, &c->target))
                    return TRUE;
                c->overlaps = true;
                RECT mw = work(c->mon, false);
                if (IsZoomed(w) || (width(rc) >= width(mw) - 16 && height(rc) >= height(mw) - 16))
                {
                    c->maxSnap = true;
                    return FALSE;
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&ctx));

        snap.foregroundOverlapsRect = snap.foregroundOverlapsRect || ctx.overlaps;
        snap.foregroundIsMaximizedOrSnapped = snap.foregroundIsMaximizedOrSnapped || ctx.maxSnap;
    }

    return snap;
}

void layerRegister(HWND h, LayerBand band, HMONITOR mon)
{
    if (!h)
        return;
    for (auto& e : entries)
    {
        if (e.h == h)
        {
            e.band = band;
            if (mon)
                e.mon = mon;
            return;
        }
    }
    entries.push_back({h, band, mon ? mon : MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST),
                       IsWindowVisible(h) != FALSE, false});
}

void layerUpdateMonitor(HWND h, HMONITOR mon)
{
    for (auto& e : entries)
        if (e.h == h)
        {
            e.mon = mon;
            return;
        }
}

void layerUnregister(HWND h)
{
    std::erase_if(entries, [h](const LayerEntry& e) { return e.h == h || !IsWindow(e.h); });
}

void layerSetState(HWND h, bool visible, bool bottomBand)
{
    for (auto& e : entries)
    {
        if (e.h == h)
        {
            e.visible = visible;
            e.bottomBand = bottomBand;
            return;
        }
    }
}

void layerRestack(HMONITOR mon)
{
    if (restackBusy)
        return;
    restackBusy = true;
    std::erase_if(entries, [](const LayerEntry& e) { return !IsWindow(e.h); });

    vector<LayerEntry*> topmostList;
    vector<LayerEntry*> bottomList;
    for (auto& e : entries)
    {
        if (mon && e.mon && e.mon != mon)
            continue;
        if (!e.visible || !IsWindowVisible(e.h))
            continue;
        if (e.bottomBand)
            bottomList.push_back(&e);
        else
            topmostList.push_back(&e);
    }

    // Sort highest band first so chaining with insertAfter guarantees monotonic Z-order:
    // Overlay > Preview > Panel > Notch > CornerPill > Dock > MenuBar.
    auto byBandDesc = [](const LayerEntry* a, const LayerEntry* b) {
        return int(a->band) > int(b->band);
    };
    std::stable_sort(topmostList.begin(), topmostList.end(), byBandDesc);
    std::stable_sort(bottomList.begin(), bottomList.end(), byBandDesc);

    constexpr UINT kFlags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;

    if (!topmostList.empty())
    {
        // Note: On Windows, SetWindowPos sequentially top->bottom keeps each window strictly below its predecessor.
        HWND prev = HWND_TOPMOST;
        for (size_t i = 0; i < topmostList.size(); ++i)
        {
            HWND h = topmostList[i]->h;
            SetWindowPos(h, prev, 0, 0, 0, 0, kFlags);
            prev = h;
        }
    }

    if (!bottomList.empty())
    {
        HWND shell = GetShellWindow();
        HWND anchor = shell ? GetWindow(shell, GW_HWNDPREV) : HWND_NOTOPMOST;
        if (!anchor)
            anchor = HWND_NOTOPMOST;
        for (size_t i = 0; i < bottomList.size(); ++i)
        {
            HWND h = bottomList[i]->h;
            if (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST)
                SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, kFlags);
            HWND after = (i == 0) ? anchor : bottomList[i - 1]->h;
            if (after != h)
                SetWindowPos(h, after, 0, 0, 0, 0, kFlags);
        }
    }

    restackBusy = false;
}

void layerShutdown()
{
    entries.clear();
    vdm.Reset();
    vdmTried = false;
}

bool pointInGlassGeometry(POINT ptClient, RECT rectClient, int radiusPx, GlassShape shape)
{
    if (!inside(rectClient, ptClient))
        return false;
    int rw = width(rectClient);
    int rh = height(rectClient);
    if (rw <= 0 || rh <= 0)
        return false;

    float px = float(ptClient.x - rectClient.left);
    float py = float(ptClient.y - rectClient.top);
    float fw = float(rw);
    float fh = float(rh);

    if (shape == GlassShape::SculptedNotch)
    {
        float ear = std::clamp(fh * 0.24f, 8.0f, 13.0f);
        float r = std::clamp(float(radiusPx), 6.0f, std::min((fw - 2.0f * ear) * 0.45f, fh * 0.72f));
        if (py < ear)
        {
            float dy = ear - py;
            float inset = std::sqrt(std::max(0.0f, ear * ear - dy * dy));
            return px >= inset && px <= fw - inset;
        }
        float bx0 = ear, bx1 = fw - ear;
        if (px < bx0 || px > bx1)
            return false;
        if (py > fh - r)
        {
            if (px < bx0 + r)
            {
                float dx = (bx0 + r) - px, dy = py - (fh - r);
                return dx * dx + dy * dy <= r * r + 1.0f;
            }
            if (px > bx1 - r)
            {
                float dx = px - (bx1 - r), dy = py - (fh - r);
                return dx * dx + dy * dy <= r * r + 1.0f;
            }
        }
        return true;
    }

    float r = float(std::clamp(radiusPx, 0, std::min(rw, rh) / 2));
    if (r <= 1.0f)
        return true;
    float cx = (px < r) ? r : (px > fw - r) ? (fw - r) : px;
    float cy = (py < r) ? r : (py > fh - r) ? (fh - r) : py;
    float dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy <= r * r + 1.0f;
}

LRESULT layerHitTest(HWND h, LPARAM lp, int radiusPx, GlassShape shape, const RECT* activeClientRect)
{
    POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(h, &pt);
    RECT rc = activeClientRect ? *activeClientRect : client(h);
    return pointInGlassGeometry(pt, rc, radiusPx, shape) ? HTCLIENT : HTTRANSPARENT;
}
