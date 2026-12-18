#include "experience.h"

#include "app.h"
#include "hub.h"
#include "layers.h"
#include "notch.h"
#include <appmodel.h>
#include <propkey.h>
#include <propvarutil.h>
namespace
{
vector<HWINEVENTHOOK> hooks;

struct Proc
{
    wstring exe, aid;
};
std::map<DWORD, Proc> cache;
Proc process(DWORD pid)
{
    if (auto it = cache.find(pid); it != cache.end())
        return it->second;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h)
        return {};
    wchar_t buf[2049];
    DWORD n = 2048;
    Proc r;
    if (QueryFullProcessImageNameW(h, 0, buf, &n))
        r.exe = buf;
    UINT32 len = 2048;
    if (GetApplicationUserModelId(h, &len, buf) == ERROR_SUCCESS)
        r.aid = buf;
    CloseHandle(h);
    return cache[pid] = r;
}
wstring windowId(HWND h)
{
    ComPtr<IPropertyStore> store;
    if (FAILED(SHGetPropertyStoreForWindow(h, IID_PPV_ARGS(&store))))
        return {};
    PROPVARIANT v{};
    wstring id;
    if (SUCCEEDED(store->GetValue(PKEY_AppUserModel_ID, &v)) && v.vt == VT_LPWSTR && v.pwszVal)
        id = v.pwszVal;
    PropVariantClear(&v);
    return id;
}
BOOL CALLBACK collect(HWND w, LPARAM data)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() || !IsWindowVisible(w) || w == GetShellWindow())
        return TRUE;
    auto style = GetWindowLongPtrW(w, GWL_EXSTYLE);
    if ((style & WS_EX_TOOLWINDOW) || (!(style & WS_EX_APPWINDOW) && GetWindow(w, GW_OWNER)))
        return TRUE;
    DWORD cloak = 0;
    DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloak, sizeof cloak);
    auto name = title(w);
    if (cloak || name.empty() || !isWindowOnCurrentVirtualDesktop(w))
        return TRUE;
    auto p = process(pid);
    if (p.aid.empty() && (!lite() || !app.apps.empty()))
        p.aid = windowId(w);
    auto key = !p.aid.empty() ? p.aid : lower(p.exe);
    auto found = std::find_if(app.apps.begin(), app.apps.end(), [&](auto& a) {
        return !key.empty() && (a.key == key || a.id == L"app:" + key);
    });
    Item item(found != app.apps.end() ? *found
                                      : Item(p.exe.empty() ? name : fs::path(p.exe).stem().wstring(),
                                             p.exe.empty() ? L"window:" + to_wstring(pid) : L"exe:" + p.exe,
                                             L"Desktop app", Kind::Exe, key));
    auto& groups = *reinterpret_cast<vector<Group>*>(data);
    auto it = std::find_if(groups.begin(), groups.end(), [&](auto& g) {
        return item.id == g.item.id || (!key.empty() && key == g.item.key);
    });
    if (it == groups.end())
    {
        groups.push_back({item});
        it = groups.end() - 1;
    }
    it->windows.push_back(w);
    it->titles.push_back(name);
    return TRUE;
}
void CALLBACK changed(HWINEVENTHOOK, DWORD event, HWND w, LONG obj, LONG child, DWORD, DWORD)
{
    if (!w || obj != OBJID_WINDOW || child != CHILDID_SELF)
        return;
    if (event == EVENT_OBJECT_DESTROY || event == EVENT_OBJECT_HIDE || event == EVENT_OBJECT_NAMECHANGE)
    {
        bool tracked = false;
        for (auto& group : app.groups)
            if (std::find(group.windows.begin(), group.windows.end(), w) != group.windows.end())
            {
                tracked = true;
                break;
            }
        if (!tracked && event != EVENT_OBJECT_NAMECHANGE)
            return;
        if (!tracked && !IsWindowVisible(w))
            return;
    }
    if (event != EVENT_OBJECT_DESTROY && GetAncestor(w, GA_ROOT) != w)
        return;
    if (event == EVENT_OBJECT_SHOW && (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        return;
    if (event == EVENT_OBJECT_LOCATIONCHANGE && GetForegroundWindow() != w)
        return;
    if (app.main)
        PostMessageW(app.main, refreshMsg, 0, 0);
}
} // namespace
static Icon iconFromBitmap(HBITMAP bmp)
{
    if (!bmp)
        return {};
    BITMAP bm{};
    if (!GetObjectW(bmp, sizeof bm, &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0)
    {
        DeleteObject(bmp);
        return {};
    }
    const size_t stride = ((size_t(bm.bmWidth) + 15) / 16) * 2;
    std::vector<BYTE> maskBits(stride * size_t(bm.bmHeight), 0);
    HBITMAP mask = CreateBitmap(bm.bmWidth, bm.bmHeight, 1, 1, maskBits.data());
    ICONINFO ii{TRUE, 0, 0, mask, bmp};
    HICON hi = mask ? CreateIconIndirect(&ii) : nullptr;
    if (mask)
        DeleteObject(mask);
    DeleteObject(bmp);
    return hi ? owned(hi) : Icon{};
}
Icon itemIcon(const Item& item)
{
    if (auto it = app.icons.find(item.id); it != app.icons.end())
        return it->second;
    Icon result;
    if (item.kind == Kind::App && item.id.starts_with(L"app:"))
    {
        ComPtr<IShellItemImageFactory> factory;
        if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + item.id.substr(4)).c_str(), nullptr,
                                                  IID_PPV_ARGS(&factory))))
        {
            HBITMAP bmp = nullptr;
            if (SUCCEEDED(factory->GetImage(SIZE{64, 64}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bmp)))
                result = iconFromBitmap(bmp);
        }
        if (!result)
        {
            SHFILEINFOW s{};
            PIDLIST_ABSOLUTE id = nullptr;
            if (SUCCEEDED(SHParseDisplayName((L"shell:AppsFolder\\" + item.id.substr(4)).c_str(), nullptr,
                                             &id, 0, nullptr)))
            {
                SHGetFileInfoW(reinterpret_cast<LPCWSTR>(id), 0, &s, sizeof s, SHGFI_PIDL | SHGFI_ICON);
                CoTaskMemFree(id);
                if (s.hIcon)
                    result = owned(s.hIcon);
            }
        }
    }
    else if (item.kind == Kind::Exe || item.kind == Kind::File || item.kind == Kind::Folder)
    {
        auto path = item.kind == Kind::Exe ? item.id.substr(4) : item.id;
        if (local(path))
        {
            ComPtr<IShellItemImageFactory> factory;
            if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory))))
            {
                HBITMAP bmp = nullptr;
                if (SUCCEEDED(factory->GetImage(SIZE{64, 64}, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bmp)))
                    result = iconFromBitmap(bmp);
            }
            if (!result)
            {
                SHFILEINFOW s{};
                SHGetFileInfoW(path.c_str(), 0, &s, sizeof s, SHGFI_ICON);
                if (s.hIcon)
                    result = owned(s.hIcon);
            }
        }
    }
    if (!result)
        return {};
    if (app.icons.size() >= 96)
    {
        app.icons.erase(app.icons.begin());
        clearIconBitmaps();
    }
    return app.icons[item.id] = result;
}
Icon itemThumbnail(const Item& item)
{
    if (item.kind != Kind::File && item.kind != Kind::Folder && item.kind != Kind::Exe)
        return {};
    auto path = item.kind == Kind::Exe ? item.id.substr(4) : item.id;
    if (!local(path))
        return {};
    ComPtr<IShellItemImageFactory> factory;
    if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory))))
    {
        HBITMAP bmp = nullptr;
        if (SUCCEEDED(factory->GetImage(SIZE{144, 144}, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &bmp)))
            return iconFromBitmap(bmp);
    }
    return {};
}
void startEvents()
{
    for (DWORD e : {EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND,
                    EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND, EVENT_OBJECT_SHOW,
                    EVENT_OBJECT_HIDE, EVENT_OBJECT_DESTROY, EVENT_OBJECT_NAMECHANGE,
                    EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED})
    {
        if (auto h = SetWinEventHook(e, e, nullptr, changed, 0, 0,
                                     WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS))
            hooks.push_back(h);
    }
}
void stopEvents()
{
    for (auto h : hooks)
        UnhookWinEvent(h);
    hooks.clear();
}
bool foreground(HWND h)
{
    if (!IsWindow(h))
        return false;
    if (IsIconic(h))
        ShowWindowAsync(h, SW_RESTORE);
    if (SetForegroundWindow(h))
        return true;
    FLASHWINFO f{sizeof(f), h, FLASHW_TRAY, 2, 0};
    FlashWindowEx(&f);
    return false;
}
void switchTo(HWND h, bool minimize)
{
    if (minimize && h == GetForegroundWindow() && !IsIconic(h))
        ShowWindowAsync(h, SW_MINIMIZE);
    else
        foreground(h);
}
void refresh()
{
    if (app.menu)
        return;
    vector<Group> next;
    if (app.cfg.pinned)
        for (auto& id : app.cfg.pins)
        {
            auto it = std::find_if(app.apps.begin(), app.apps.end(), [&](auto& a) { return a.id == id; });
            if (it != app.apps.end())
                next.push_back({*it});
            else if (id.starts_with(L"exe:"))
                next.push_back({Item(fs::path(id.substr(4)).stem().wstring(), id, L"Desktop app", Kind::Exe,
                                     lower(id.substr(4)))});
            else
                next.push_back({Item(app.ready ? L"Unavailable pin" : L"Loading…", id)});
        }
    cache.clear();
    if (app.cfg.running)
        EnumWindows(collect, reinterpret_cast<LPARAM>(&next));
    for (auto& g : next)
    {
        if (auto it = app.icons.find(g.item.id); it != app.icons.end())
            g.icon = it->second;
        if (!g.icon)
            g.icon = itemIcon(g.item);
        if (!g.icon && !g.windows.empty())
        {
            auto w = g.windows.front();
            DWORD_PTR handle = 0;
            if (!SendMessageTimeoutW(w, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 20,
                                     &handle) ||
                !handle)
                handle = GetClassLongPtrW(w, GCLP_HICON);
            if (handle)
            {
                g.icon = owned(CopyIcon(HICON(handle)));
                if (g.icon && app.icons.size() < 96)
                    app.icons.emplace(g.item.id, g.icon);
            }
        }
    }
    hub::rememberClosed(app.groups, next);
    app.groups = std::move(next);
    HWND h = GetForegroundWindow();
    app.active = h;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (h && pid != GetCurrentProcessId() && !(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        app.activeExternal = (h == GetShellWindow()) ? nullptr : h;
    bool secureDesktop = isSecureDesktopActive();
    for (auto& b : app.bars)
    {
        RECT dockTarget = IsRectEmpty(&b->shown) ? work(b->monitor, false) : b->shown;
        auto snap = captureMonitorSnapshot(b->monitor, dockTarget, b->hover >= 0,
                                           b->hover >= 0 || app.popup != nullptr || app.fly != nullptr,
                                           app.cfg.fullscreen != 0);
        snap.sessionLocked = app.locked;
        snap.secureDesktop = secureDesktop;
        auto placement = evaluateVisibility(VisibilityMode(std::clamp(app.cfg.dockVisibility, 0, 4)), snap);
        b->suppressed = (placement == LayerPlacement::Hidden);
        layerSetState(b->h, placement != LayerPlacement::Hidden, placement == LayerPlacement::Bottom);
        b->layout();
    }
    suppressMenuBars(h, app.locked || secureDesktop);
    redrawMenuBars();
    suppressNotches(h, app.locked || secureDesktop);
    redrawNotches();
    layerRestack();
}
void pin(const Item& item)
{
    if (app.studio)
        return warn(app.studio, L"Apply or cancel your preview before changing pins.");
    auto& v = app.cfg.pins;
    auto old = v;
    if (pinned(item.id))
        std::erase(v, item.id);
    else if (v.size() < 32 && item.id.size() <= 512 &&
             (item.kind == Kind::App ||
              (item.kind == Kind::Exe && local(item.id.substr(4)) && lower(item.id).ends_with(L".exe"))))
        v.push_back(item.id);
    else
        return warn(app.main, L"This item cannot be pinned. AuraBar supports up to 32 local app pins.");
    if (!saveSettings(config(), app.cfg))
    {
        v = old;
        warn(app.main, L"Unable to save pins.");
    }else pushEvent(Dock,pinned(item.id)?L"Application pinned":L"Pin removed",item.name,PinTone);
    PostMessageW(app.main, refreshMsg, 0, 0);
}
void movePin(int from, int to)
{
    if (app.studio)
        return;
    auto& v = app.cfg.pins;
    if (from < 0 || to < 0 || std::max(from, to) >= int(v.size()) || from == to)
        return;
    auto old = v;
    auto s = v[from];
    v.erase(v.begin() + from);
    v.insert(v.begin() + to, s);
    if (!saveSettings(config(), app.cfg))
    {
        v = old;
        warn(app.main, L"Unable to save pin order.");
    }
    refresh();
}
void appMenu(HWND h, const Item& item, const Group* group)
{
    Menu m;
    if (group)
        for (size_t i = 0; i < group->windows.size() && i < 256; i++)
            m.add(UINT(100 + i), safeMenu(group->titles[i]));
    if (group && !group->windows.empty())
        m.sep();
    bool exe = item.kind == Kind::Exe && item.id.starts_with(L"exe:");
    if (exe || item.kind == Kind::App)
        m.add(1, L"Open new");
    if (item.kind == Kind::App || exe)
        m.add(2, pinned(item.id) ? L"Unpin" : L"Pin to AuraBar");
    if (exe || item.kind == Kind::File || local(item.key))
        m.add(3, L"Open file location");
    auto executable = exe ? item.id.substr(4) : item.key;
    bool canElevate = (exe || item.kind == Kind::App) && local(executable) &&
                      lower(executable).ends_with(L".exe") &&
                      GetFileAttributesW(executable.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (canElevate)
        m.add(5, L"Run as administrator…");
    if (group && !group->windows.empty())
        m.add(4, L"Close first window");
    app.menu = true;
    int id = m.show(h);
    app.menu = false;
    auto copy = item;
    if (id >= 100 && group)
        foreground(group->windows[id - 100]);
    if (id == 4 && group)
        PostMessageW(group->windows[0], WM_CLOSE, 0, 0);
    if (id == 1)
        openItem(h, copy);
    if (id == 2)
        pin(copy);
    if (id == 5 && canElevate &&
        confirm(h, L"Request administrator access for this desktop application?\n\n" + executable))
    {
        SHELLEXECUTEINFOW request{sizeof request};
        request.hwnd = h;
        request.lpVerb = L"runas";
        request.lpFile = executable.c_str();
        request.nShow = SW_SHOWNORMAL;
        if (!ShellExecuteExW(&request) && GetLastError() != ERROR_CANCELLED)
            warn(h, L"Windows could not start the app.");
    }
    if (id == 3)
    {
        auto file = exe ? item.id.substr(4) : item.kind == Kind::File ? item.id : item.key;
        if (local(file))
            openItem(h, Item(L"Location", fs::path(file).parent_path().wstring(), L"Folder", Kind::Folder));
    }
    searchRefresh();
    PostMessageW(app.main, refreshMsg, 0, 0);
}
