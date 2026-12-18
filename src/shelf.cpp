#include "experience.h"

#include "hub.h"
#include "search.h"
#include <wincrypt.h>
#include <exdisp.h>
#include <sstream>
#include <iomanip>
#include <set>

namespace hub
{
namespace
{
struct Note
{
    wstring data;
    bool path = false, pin = false;
    ULONGLONG when = 0;
    int group = 0;
};
struct Frame
{
    wstring id, label, key;
    RECT rect{};
    bool maximized = false;
};
struct Space
{
    wstring name;
    vector<Frame> frames;
};
struct Event
{
    wstring name, detail;
    std::function<bool()> restore;
    ULONGLONG when;
};
vector<Note> shelf;
vector<Space> spaces;
vector<Event> history;
Space safety;
bool loaded = false, invalid = false;
ULONGLONG age()
{
    return ULONGLONG(app.cfg.ttl) * 3600000;
}
bool allowed()
{
    return !app.cfg.privacy && !app.testing;
}
bool validRect(RECT r)
{
    return r.left >= -100000 && r.top >= -100000 && r.right <= 100000 && r.bottom <= 100000 &&
           r.right > r.left && r.bottom > r.top;
}
void prune()
{
    auto now = GetTickCount64();
    std::erase_if(shelf, [&](auto& n) { return !n.pin && now - n.when >= age(); });
    std::erase_if(history, [&](auto& n) { return now - n.when >= age(); });
    while (history.size() > size_t(app.cfg.capacity))
        history.pop_back();
}
fs::path vault()
{
    return config().parent_path() / L"workspace.dat";
}
bool persist()
{
    if (invalid || app.cfg.privacy)
        return false;
    std::wostringstream out;
    out << L"AB1 ";
    for (auto& n : shelf)
        if (n.pin)
            out << L"N " << n.path << L' ' << n.group << L' ' << std::quoted(n.data) << L' ';
    for (auto& s : spaces)
    {
        out << L"W " << std::quoted(s.name) << L' ' << s.frames.size() << L' ';
        for (auto& a : s.frames)
            out << std::quoted(a.id) << L' ' << std::quoted(a.label) << L' ' << std::quoted(a.key) << L' '
                << a.rect.left << L' ' << a.rect.top << L' ' << a.rect.right << L' ' << a.rect.bottom << L' '
                << a.maximized << L' ';
    }
    auto raw = out.str();
    if (raw.size() > 1000000)
        return false;
    DATA_BLOB src{DWORD(raw.size() * 2), reinterpret_cast<BYTE*>(raw.data())}, dst{};
    if (!CryptProtectData(&src, L"AuraBar", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst))
        return false;
    SecureZeroMemory(raw.data(), raw.size() * 2);
    std::error_code ec;
    auto path = vault();
    fs::create_directories(path.parent_path(), ec);
    auto tmp = path.wstring() + L"." + to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE file =
        CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    bool ok = file != INVALID_HANDLE_VALUE && WriteFile(file, dst.pbData, dst.cbData, &written, nullptr) &&
              written == dst.cbData && FlushFileBuffers(file);
    LocalFree(dst.pbData);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(file);
    if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH | MOVEFILE_REPLACE_EXISTING))
        return true;
    DeleteFileW(tmp.c_str());
    return false;
}
bool readData()
{
    auto file = CreateFileW(vault().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 1 || size.QuadPart > 2100000)
    {
        CloseHandle(file);
        return false;
    }
    vector<BYTE> data(size.LowPart);
    DWORD count = 0;
    bool ok = ReadFile(file, data.data(), size.LowPart, &count, nullptr) && count == size.LowPart;
    CloseHandle(file);
    DATA_BLOB src{count, data.data()}, dst{};
    if (!ok || !CryptUnprotectData(&src, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &dst))
        return false;
    wstring raw(reinterpret_cast<wchar_t*>(dst.pbData), dst.cbData / 2);
    SecureZeroMemory(dst.pbData, dst.cbData);
    LocalFree(dst.pbData);
    if (raw.find(L'\0') != wstring::npos)
        return false;
    std::wistringstream in(raw);
    wstring type;
    if (!(in >> type) || type != L"AB1")
        return false;
    while (in >> type)
    {
        if (type == L"N")
        {
            Note a;
            a.pin = true;
            if (!(in >> a.path >> a.group >> std::quoted(a.data)) || a.data.empty() || a.data.size() > 4096 ||
                a.group < 0 || a.group > 3 || (a.path && !local(a.data)) || shelf.size() >= 64)
                return false;
            shelf.push_back(a);
        }
        else if (type == L"W")
        {
            Space s;
            int n = 0;
            if (!(in >> std::quoted(s.name) >> n) || s.name.empty() || s.name.size() > 64 || n < 1 ||
                n > 32 || spaces.size() >= 16)
                return false;
            while (n--)
            {
                Frame f;
                auto& r = f.rect;
                if (!(in >> std::quoted(f.id) >> std::quoted(f.label) >> std::quoted(f.key) >> r.left >>
                      r.top >> r.right >> r.bottom >> f.maximized) ||
                    !validRect(r) || f.id.size() > 2056 || f.label.size() > 512 || f.key.size() > 2048 ||
                    !(f.id.starts_with(L"app:") ||
                      (f.id.starts_with(L"exe:") && local(f.id.substr(4)) &&
                       lower(f.id).ends_with(L".exe")) ||
                      (f.id.starts_with(L"dir:") && local(f.id.substr(4)))))
                    return false;
                s.frames.push_back(f);
            }
            spaces.push_back(s);
        }
        else
            return false;
    }
    return true;
}
void commit()
{
    if (!persist())
    {
        loaded = false;
        spaces.clear();
        std::erase_if(shelf, [](auto& n) { return n.pin; });
        loadShelf();
        speak(L"Could not save. Check access and available storage.");
    }
    else
        speak(L"Saved for this Windows account");
}
void addEvent(wstring name, wstring detail, std::function<bool()> op)
{
    if (!allowed() || !enabled(Undo))
        return;
    history.insert(history.begin(), {name, detail, std::move(op), GetTickCount64()});
    prune();
}
std::map<HWND, wstring> folders()
{
    std::map<HWND, wstring> result;
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&windows))))
        return result;
    long count = 0;
    windows->get_Count(&count);
    for (long i = 0; i < std::min(count, 64L); i++)
    {
        VARIANT index{};
        index.vt = VT_I4;
        index.lVal = i;
        ComPtr<IDispatch> disp;
        ComPtr<IWebBrowserApp> browser;
        if (FAILED(windows->Item(index, &disp)) || !disp || FAILED(disp.As(&browser)))
            continue;
        SHANDLE_PTR h = 0;
        BSTR url = nullptr;
        if (SUCCEEDED(browser->get_HWND(&h)) && SUCCEEDED(browser->get_LocationURL(&url)) && url)
        {
            wchar_t path[2049]{};
            DWORD length = 2049;
            if (SUCCEEDED(PathCreateFromUrlW(url, path, &length, 0)) && local(path) && PathIsDirectoryW(path))
                result[HWND(h)] = path;
        }
        SysFreeString(url);
    }
    return result;
}
Space captureSpace(wstring name)
{
    Space space{name, {}};
    auto paths = folders();
    for (auto& g : app.groups)
        for (auto h : g.windows)
        {
            if (space.frames.size() >= 32 || !IsWindow(h))
                continue;
            Frame f{g.item.id, g.item.name, g.item.key, bounds(h), IsZoomed(h) != FALSE};
            if (auto it = paths.find(h); it != paths.end())
            {
                f.id = L"dir:" + it->second;
                f.key.clear();
                f.label = L"Explorer";
            }
            if (!f.id.starts_with(L"app:") && !f.id.starts_with(L"dir:") &&
                !(f.id.starts_with(L"exe:") && local(f.id.substr(4)) && lower(f.id).ends_with(L".exe")))
                continue;
            if (f.label.size() > 512 || f.key.size() > 2048 || f.id.size() > 2056)
                continue;
            if (IsIconic(h) || f.maximized)
            {
                WINDOWPLACEMENT wp{sizeof wp};
                if (GetWindowPlacement(h, &wp))
                    f.rect = wp.rcNormalPosition;
            }
            if (validRect(f.rect))
                space.frames.push_back(f);
        }
    return space;
}
bool matches(const Frame& f, const Item& a)
{
    return a.id == f.id || (!f.key.empty() && lower(f.key) == lower(a.key)) ||
           (f.id.starts_with(L"exe:") && lower(f.id.substr(4)) == lower(a.key));
}
Space pending;
unsigned tries = 0;
std::set<HWND> placed;
bool arrange(const Frame& f, const std::map<HWND, wstring>& paths)
{
    for (auto& g : app.groups)
        for (auto h : g.windows)
        {
            if (placed.contains(h) || !IsWindow(h))
                continue;
            bool match = f.id.starts_with(L"dir:")
                             ? paths.contains(h) && lower(paths.at(h)) == lower(f.id.substr(4))
                             : matches(f, g.item);
            if (!match)
                continue;
            auto r = f.rect;
            auto screen = work(MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST));
            int w = std::min(width(screen), width(r)), ht = std::min(height(screen), height(r));
            if (w <= 0 || ht <= 0)
                continue;
            if (IsZoomed(h) || IsIconic(h))
                ShowWindowAsync(h, SW_RESTORE);
            if (!SetWindowPos(h, nullptr, std::clamp(r.left, screen.left, screen.right - w),
                              std::clamp(r.top, screen.top, screen.bottom - ht), w, ht,
                              SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS))
                continue;
            if (f.maximized)
                ShowWindowAsync(h, SW_SHOWMAXIMIZED);
            placed.insert(h);
            return true;
        }
    return false;
}
void restoreSpace(Space space)
{
    if (!app.ready)
        return speak(L"Open Search to load the app catalog first.");
    if (!allowed() || !enabled(Resume) || !pending.frames.empty())
        return speak(L"Restore unavailable or already running.");
    wstring review = L"Reposition matching windows and open missing registered apps or local folders? "
                     L"Unsaved data and tabs cannot be restored.\n";
    for (auto& a : space.frames)
        review += L"\n" + (a.id.starts_with(L"dir:") ? a.id.substr(4) : a.label);
    if (!confirm(window, review))
        return;
    if (app.cfg.snapshot)
        safety = captureSpace(L"Before restore");
    pending = space;
    placed.clear();
    tries = 0;
    restorePending();
}
} // namespace
void restorePending()
{
    KillTimer(app.main, 71);
    if (!allowed() || !enabled(Resume))
    {
        pending = {};
        return;
    }
    auto paths = std::any_of(pending.frames.begin(), pending.frames.end(),
                             [](auto& a) { return a.id.starts_with(L"dir:"); })
                     ? folders()
                     : std::map<HWND, wstring>{};
    std::erase_if(pending.frames, [&](auto& f) { return arrange(f, paths); });
    if (!tries)
    {
        std::set<wstring> launched;
        for (auto& f : pending.frames)
        {
            if (!launched.insert(f.id).second)
                continue;
            if (f.id.starts_with(L"dir:"))
            {
                auto path = f.id.substr(4);
                if (local(path) && PathIsDirectoryW(path.c_str()))
                    openItem(window, Item(L"Explorer", path, L"Folder", Kind::Folder));
                continue;
            }
            if (std::any_of(app.groups.begin(), app.groups.end(),
                            [&](auto& g) { return !g.windows.empty() && matches(f, g.item); }))
                continue;
            auto it = std::find_if(app.apps.begin(), app.apps.end(), [&](auto& a) { return matches(f, a); });
            if (it != app.apps.end())
                openItem(window, *it);
        }
    }
    if (!pending.frames.empty() && ++tries < 8)
    {
        SetTimer(app.main, 71, 650, nullptr);
        speak(L"Waiting for supported windows…");
        return;
    }
    speak(pending.frames.empty()
              ? L"Placement requests sent"
              : to_wstring(pending.frames.size()) + L" windows unavailable. Check installed apps.");
    pushEvent(Workspace,L"Workspace restoration",pending.frames.empty()?L"Placement requests sent":L"Some windows were unavailable",pending.frames.empty()?RestoreTone:ErrorTone,!pending.frames.empty());
    placed.clear();
    pending = {};
}
void loadShelf()
{
    if (loaded || app.cfg.privacy || app.testing)
        return;
    loaded = true;
    invalid = !readData();
    if (invalid)
    {
        shelf.clear();
        spaces.clear();
        speak(L"Saved data unavailable. Original file preserved.");
    }
}
void clearSession()
{
    shelf.clear();
    history.clear();
    spaces.clear();
    safety = {};
    loaded = false;
    pending = {};
    placed.clear();
}
void pocketAdd(const wstring& data, bool path)
{
    if (!allowed() || !enabled(Pocket) || data.empty() || data.size() > 4096 || (path && !local(data)))
        return speak(L"Cannot store this item.");
    loadShelf();
    prune();
    if (shelf.size() >= size_t(app.cfg.capacity))
        return speak(L"Shelf full. Remove an item or raise the limit.");
    shelf.insert(shelf.begin(), {data, path, false, GetTickCount64()});
    speak(L"Added to this session");
}
vector<ShelfEntry> shelfSnapshot()
{
    loadShelf();
    prune();
    vector<ShelfEntry> out;
    out.reserve(shelf.size());
    for (const auto& n : shelf)
        out.push_back({n.data, n.path, n.pin, n.when});
    return out;
}
void shelfOpenAt(size_t index)
{
    if (index >= shelf.size() || app.testing)
        return;
    const auto& n = shelf[index];
    if (n.path && local(n.data))
        openItem(app.main, Item(L"Vault", n.data, L"", PathIsDirectoryW(n.data.c_str()) ? Kind::Folder : Kind::File));
    else if (n.data.starts_with(L"https://") || n.data.starts_with(L"http://"))
        openItem(app.main, Item(L"Link", n.data, L"", Kind::Cmd));
    else
        copy(n.data);
}
void shelfRemoveAt(size_t index)
{
    if (index >= shelf.size())
        return;
    bool wasPinned = shelf[index].pin;
    shelf.erase(shelf.begin() + index);
    if (wasPinned)
        commit();
}
void shelfDragAt(size_t index)
{
    if (index >= shelf.size() || app.testing)
        return;
    dragOut(shelf[index].data, shelf[index].path);
}
void rememberClosed(const vector<Group>& before, const vector<Group>& after)
{
    if (!allowed() || !enabled(Undo) || !app.cfg.recent)
        return;
    for (auto& g : before)
        if (!g.windows.empty() &&
            std::none_of(g.windows.begin(), g.windows.end(), [](auto w) { return IsWindow(w); }) &&
            std::none_of(after.begin(), after.end(),
                         [&](auto& a) { return !a.windows.empty() && a.item.id == g.item.id; }))
        {
            auto a = g.item;
            if (a.kind != Kind::App && !(a.id.starts_with(L"exe:") && local(a.id.substr(4))))
                continue;
            addEvent(a.name, L"Last tracked window closed", [a] {
                if (!confirm(window, L"Reopen " + a.name + L"?\n" + a.id))
                    return false;
                openItem(window, a);
                return true;
            });
        }
}
void rememberFolder(const wstring& path)
{
    if (app.cfg.recent && local(path))
        addEvent(L"Reopen folder", path, [path] {
            if (!PathIsDirectoryW(path.c_str()))
                return false;
            openItem(window, Item(L"Folder", path, L"", Kind::Folder));
            return true;
        });
}
void trackUndo(wstring from, wstring to)
{
    WIN32_FILE_ATTRIBUTE_DATA saved{};
    if (!GetFileAttributesExW(to.c_str(), GetFileExInfoStandard, &saved))
        return;
    addEvent(L"Reverse move or rename", to, [=] {
        WIN32_FILE_ATTRIBUTE_DATA now{};
        if (!GetFileAttributesExW(to.c_str(), GetFileExInfoStandard, &now) ||
            now.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT || now.nFileSizeHigh != saved.nFileSizeHigh ||
            now.nFileSizeLow != saved.nFileSizeLow ||
            CompareFileTime(&now.ftLastWriteTime, &saved.ftLastWriteTime) ||
            !confirm(window,
                     L"Move this item back without replacing an existing file?\n" + to + L"\n→ " + from))
            return false;
        return MoveFileExW(to.c_str(), from.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
    });
}
void undoRows()
{
    if (app.cfg.privacy)
    {
        row(L"Private mode", L"History recording is paused.");
        return;
    }
    prune();
    row(L"Clipboard history",
        L"Windows controls retention and exclusions. AuraBar does not record the clipboard.", L"Win + V", [] {
            DestroyWindow(window);
            keys(VK_LWIN, 'V');
        });
    if (enabled(Resume) && !safety.frames.empty())
        row(L"Before last restore", L"Reapply the preceding layout.", L"Restore",
            [] { restoreSpace(safety); });
    if (history.empty())
        row(L"No session history", L"Closed applications, opened folders and reversible moves appear here.");
    else
        row(L"Clear recovery history", L"Remove records only. Original files stay in place.", L"Clear", [] {
            if (confirm(window, L"Clear session history?"))
            {
                history.clear();
                safety = {};
            }
        });
    for (size_t i = 0; i < history.size(); i++)
    {
        auto a = history[i];
        row(a.name, to_wstring((GetTickCount64() - a.when) / 60000) + L" min ago   ·   " + a.detail,
            L"Options", [i, a] {
                Menu m;
                m.add(1, L"Restore");
                m.add(2, L"Forget");
                int n = m.show(window);
                if (n == 1 && !a.restore())
                    speak(L"Cancelled, changed, missing or access denied.");
                if (n == 2 && i < history.size() && history[i].when == a.when)
                    history.erase(history.begin() + i);
            });
    }
}
void togglePin(size_t i)
{
    if (app.cfg.privacy || i >= shelf.size())
        return;
    shelf[i].pin = !shelf[i].pin;
    shelf[i].when = GetTickCount64();
    commit();
}
void pocketRows()
{
    if (app.cfg.privacy)
    {
        row(L"Private mode", L"Items hidden. No new entries will be stored.");
        return;
    }
    prune();
    auto q = input();
    if (!q.empty())
        row(L"Save this note", q, L"Add", [q] {
            pocketAdd(q, false);
            SetWindowTextW(edit, L"");
        });
    row(L"Paste from clipboard", L"Explicit import only   ·   files are references, text is copied", L"Paste",
        [] {
            ComPtr<IDataObject> d;
            if (SUCCEEDED(OleGetClipboard(&d)))
                consumeData(d.Get(), true);
        });
    row(L"Clear temporary items", L"Keep pinned items and original files.", L"Clear", [] {
        if (confirm(window, L"Remove unpinned entries?"))
            std::erase_if(shelf, [](auto& n) { return !n.pin; });
    });
    constexpr const wchar_t* groups[] = {L"Unsorted", L"Work", L"Study", L"Personal"};
    for (int group = 0; group < 4; group++)
        for (size_t i = 0; i < shelf.size(); i++)
        {
            auto a = shelf[i];
            if (a.group != group || lower(a.data).find(lower(q)) == wstring::npos)
                continue;
            drags[int(rows.size())] = {a.data, a.path};
            row((a.pin ? wstring(L"★  ") : L"") + a.data,
                wstring(groups[group]) + (a.path ? L"   ·   File reference" : L"   ·   Text copy"),
                L"Options", [a, i] {
                    Menu m;
                    m.add(1, L"Copy text or path");
                    m.add(2, a.pin ? L"Unpin" : L"Pin across restarts");
                    m.add(3, L"Move to next group");
                    m.add(4, L"View details");
                    m.add(5, L"Remove reference or note");
                    if (a.path)
                        m.add(6, L"Open with Windows");
                    int n = m.show(window);
                    if (i >= shelf.size() || shelf[i].data != a.data)
                        return;
                    if (n == 1)
                        copy(a.data);
                    if (n == 2)
                        togglePin(i);
                    if (n == 3)
                    {
                        shelf[i].group = (a.group + 1) % 4;
                        if (a.pin)
                            commit();
                    }
                    if (n == 4)
                        MessageBoxW(window, a.data.c_str(), L"AuraPocket", MB_OK);
                    if (n == 5 && confirm(window, L"Remove this entry from AuraPocket?"))
                    {
                        shelf.erase(shelf.begin() + i);
                        if (a.pin)
                            commit();
                    }
                    if (n == 6 && a.path)
                        openItem(window, Item(L"Pocket", a.data, L"",
                                              PathIsDirectoryW(a.data.c_str()) ? Kind::Folder : Kind::File));
                });
        }
}
void resumeRows()
{
    if (app.cfg.privacy)
    {
        row(L"Private mode", L"Workspaces hidden. Snapshots are paused.");
        return;
    }
    if (!app.ready)
    {
        row(L"Refresh application catalog", L"Load registered identities before restoring.", L"Load", [] {
            submit({}, false, true);
            speak(L"Refresh this page once loaded.");
        });
    }
    row(L"Save current workspace", L"Enter a name or choose a preset. Up to 32 visible windows.", L"Capture",
        [] {
            if (spaces.size() >= 16)
                return speak(L"Remove a workspace first.");
            wstring name = input().substr(0, 64);
            if (name.empty())
            {
                Menu m;
                const wchar_t* presets[] = {L"Coding", L"Office", L"Study", L"Gaming", L"Personal"};
                for (int i = 0; i < 5; i++)
                    m.add(i + 1, presets[i]);
                int n = m.show(window);
                if (!n)
                    return;
                name = presets[n - 1];
            }
            auto s = captureSpace(name);
            if (s.frames.empty())
                return speak(L"No supported windows to capture.");
            spaces.insert(spaces.begin(), s);
            commit();
        });
    for (size_t i = 0; i < spaces.size(); i++)
    {
        auto a = spaces[i];
        row(a.name,
            to_wstring(a.frames.size()) + L" windows   ·   app identities, positions and supported folders",
            L"Manage", [i, a] {
                Menu m;
                m.add(1, L"Restore");
                m.add(2, L"Rename from text field");
                m.add(3, L"Duplicate");
                m.add(4, L"Replace with current layout");
                m.add(5, L"Remove workspace");
                int n = m.show(window);
                if (i >= spaces.size())
                    return;
                if (n == 1)
                    return restoreSpace(a);
                if (n == 2 && !input().empty())
                    spaces[i].name = input().substr(0, 64);
                else if (n == 3 && spaces.size() < 16)
                {
                    spaces.push_back(a);
                    spaces.back().name = a.name.substr(0, 57) + L" (copy)";
                }
                else if (n == 4 && confirm(window, L"Replace saved positions with the current layout?"))
                {
                    auto next = captureSpace(a.name);
                    if (next.frames.empty())
                        return;
                    spaces[i] = next;
                }
                else if (n == 5 && confirm(window, L"Remove this saved workspace?"))
                    spaces.erase(spaces.begin() + i);
                else
                    return;
                commit();
            });
    }
}
} // namespace hub
