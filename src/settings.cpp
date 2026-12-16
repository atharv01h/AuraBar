#include "base.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt::Windows::Data::Json;
#define WIDE2(k) L##k
#define WIDEN(k) WIDE2(k)
#define OPT(k, l, h, p, n, c) {WIDEN(#k), &Settings::k, l, h, p, L##n, L##c}
#define FLAG(k, p, n) OPT(k, 0, 1, p, n, "Off|On")
const vector<Option> settingsSchema = {
    OPT(blur,0,3,9,"Wallpaper blur","Off|Soft|Medium|Strong"),
    OPT(lift,0,60,11,"Magnification (%)",""),
    OPT(stiffness,10,100,11,"Spring stiffness",""),
    OPT(easing,0,1,11,"Animation","Glide|Spring"),
    OPT(shade,0,3,11,"Tile shadow","None|Low|Medium|High"),
    OPT(centerWidth,420,540,12,"Control Center width",""),
    FLAG(dense,-1,"Compact tiles"),
    OPT(sounds,0,3,-1,"Sound theme",""),OPT(volume,0,100,-1,"Cue volume",""),OPT(cues,0,4095,-1,"Events",""),
    OPT(popupTime,0,15,-1,"Popup duration",""),OPT(corner,0,3,-1,"Corner",""),
    OPT(sources,0,31,-1,"Sources",""),FLAG(urgent,-1,"Priority"),
    FLAG(quiet,-1,"Quiet"),OPT(focusLength,1,180,-1,"Focus minutes",""),
    FLAG(schedule,-1,"Schedule"),OPT(beginHour,0,23,-1,"Start",""),OPT(endHour,0,23,-1,"End",""),
    OPT(exceptions,0,31,-1,"Exceptions",""),OPT(activity,0,2,-1,"Activity",""),
    OPT(tools, 0, 127, -1, "Tools", ""),
    FLAG(privacy, -1, "Private mode"),
    OPT(capacity, 8, 64, -1, "History limit", ""),
    OPT(ttl, 1, 24, -1, "Retention", ""),
    FLAG(snapshot, -1, "Safety snapshot"),
    FLAG(hubButton, -1, "Command Center"),
    OPT(actionMask, 0, 65535, -1, "Actions", ""),
    OPT(actionFirst, 0, 15, -1, "First action", ""),
    OPT(theme, 0, 14, 0, "Palette", ""),
    OPT(accent, 0, 1, 0, "Accent", "Theme|Windows"),
    OPT(radius, 0, 36, 0, "Corner radius", ""),
    OPT(opacity, 75, 100, 0, "Opacity (%)", ""),
    FLAG(border, 0, "Hairline border"),
    OPT(font, 11, 19, 0, "Text size", ""),
    OPT(indicator, 0, 2, 0, "Running mark", "Line|Dot|Underline"),
    OPT(layout, 0, 7, 1, "Style", "Full width|Floating|Dock|Compact|Island|Segmented|Icon only|Transparent"),
    OPT(edge, 0, 3, 1, "Edge", "Bottom|Top|Left|Right"),
    OPT(align, 0, 1, 1, "Alignment", "Leading|Center"),
    OPT(barHeight, 36, 96, 1, "Thickness", ""),
    OPT(icon, 16, 56, 1, "Icon size", ""),
    OPT(gap, 4, 36, 1, "Spacing", ""),
    OPT(margin, 0, 48, 1, "Outer margin", ""),
    OPT(start, 0, 2, 2, "Start", "Off|Aura Start|Windows Start"),
    FLAG(search, 2, "Search"),
    FLAG(pinned, 2, "Pins"),
    FLAG(running, 2, "Running apps"),
    FLAG(tray, 2, "Quick settings"),
    FLAG(clock, 2, "Clock"),
    OPT(format, 0, 1, 2, "Time", "24 hour|12 hour"),
    FLAG(syncTheme, 3, "Follow Windows light / dark"),
    FLAG(reserveSpace, 3, "Reserve space when visible"),
    FLAG(hide, 3, "Auto-hide"),
    FLAG(fullscreen, 3, "Yield to fullscreen"),
    FLAG(allMonitors, 3, "All monitors"),
    FLAG(preview, 3, "Window thumbnails"),
    FLAG(zoom, 3, "Magnification"),
    OPT(motion, 0, 320, 3, "Motion duration (ms)", ""),
    OPT(hotkey, 0, 3, 4, "Search shortcut",
        "Ctrl + Alt + Space|Ctrl + Shift + Space|Ctrl + Shift + Alt + Space|Disabled"),
    OPT(searchWidth, 440, 1000, 4, "Width", ""),
    OPT(rows, 4, 12, 4, "Visible results", ""),
    OPT(searchOpacity, 80, 100, 4, "Opacity (%)", ""),
    FLAG(files, 4, "File results"),
    FLAG(recent, 4, "Recent items"),
    FLAG(commands, 4, "Enable CMD / PowerShell"),
    FLAG(battery, 5, "Battery"),
    FLAG(ram, 5, "Memory"),
    FLAG(cpu, 5, "Processor"),
    FLAG(network, 5, "Download rate"),
    FLAG(media, 5, "Media controls"),
    FLAG(desktop, 5, "Task View"),
    OPT(profile, 0, 2, 6, "Performance", "Ultra Lightweight|Balanced|Ultra Premium"),
    OPT(tint, -1, 16777215, -1, "Background", ""),
    OPT(tintEnd, -1, 16777215, -1, "Gradient", ""),
    OPT(highlight, -1, 16777215, -1, "Accent", ""),
    OPT(fontFamily, 0, 4, 9, "Typeface", "Segoe UI Variable|Segoe UI|Calibri|Arial|Consolas"),
    OPT(length, 0, 100, 9, "Min. width (%)", ""),
    OPT(searchRadius, 0, 40, 9, "Search corners", ""),
    FLAG(priority, 10, "Prioritize applications"),
    FLAG(folders, 10, "Folder results"),
    FLAG(contents, 10, "Match file contents"),
    OPT(perGroup, 1, 10, 10, "Results per group", ""),
    OPT(ordering, 0, 2, 10, "After Best Match", "Apps first|Settings first|Files first"),
    OPT(category, 0, 8, 10, "Default tab", "All|Apps|Files|Folders|Settings|Documents|Images|Commands|Web"),
    FLAG(compact, 11, "Compact search"),
    OPT(placement, 0, 2, 11, "Search position", "Center|Top|Bottom"),
    OPT(columns, 4, 6, 11, "Start columns", ""),
    FLAG(peek, 11, "Show desktop"),
    FLAG(island, 5, "Status island"),
    OPT(date, 0, 2, 12, "Date format", "Weekday|Day / month|Month / day"),
    FLAG(seconds, 12, "Show seconds"),
    FLAG(showDate, 12, "Show date"),
    OPT(zone, 0, 3, 12, "Second clock", "Off|UTC|India|Japan"),
    FLAG(skin, 12, "Search label")};
bool loadSettings(const fs::path& path, Settings& dest, bool importing)
{
    try
    {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        char bytes[65537];
        DWORD n = 0;
        bool ok = ReadFile(h, bytes, sizeof bytes, &n, nullptr) != 0;
        CloseHandle(h);
        if (!ok || !n || n >= sizeof bytes || memchr(bytes, 0, n))
            return false;
        auto j = JsonObject::Parse(winrt::to_hstring(std::string_view(bytes, n)));
        auto version = j.GetNamedNumber(L"version");
        if ((version != 1 && version != 2 && version != 3) || j.Size() > settingsSchema.size() + 6)
            return false;
        Settings s;
        unsigned count = 1;
        for (auto& o : settingsSchema)
            if (j.HasKey(o.key))
            {
                double v = j.GetNamedNumber(o.key);
                if (!std::isfinite(v) || v < o.lo || v > o.hi || floor(v) != v)
                    return false;
                s.*o.field = int(v);
                ++count;
            }
        if (j.HasKey(L"pins"))
        {
            auto a = j.GetNamedArray(L"pins");
            ++count;
            if (a.Size() > 32)
                return false;
            for (unsigned i = 0; i < a.Size(); ++i)
            {
                wstring id(a.GetStringAt(i));
                if (id.empty() || id.size() > 512 || id.find_first_of(L"\r\n\t") != wstring::npos ||
                    id.find(L'\0') != wstring::npos)
                    return false;
                if (id.starts_with(L"exe:") && (!local(id.substr(4)) || !lower(id).ends_with(L".exe")))
                    return false;
                if (!id.starts_with(L"exe:") && !id.starts_with(L"app:"))
                    return false;
                if (std::find(s.pins.begin(), s.pins.end(), id) != s.pins.end())
                    return false;
                s.pins.push_back(id);
            }
        }
        if (j.HasKey(L"tiles"))
        {
            ++count;
            s.tiles.clear();
            auto a = j.GetNamedArray(L"tiles");
            if (a.Size() > 9 || !a.Size())
                return false;
            for (unsigned i = 0; i < a.Size(); ++i)
            {
                auto tileId = a.GetNumberAt(i);
                if (tileId < 0 || tileId > 34 || tileId != floor(tileId) ||
                    std::find(s.tiles.begin(), s.tiles.end(), int(tileId)) != s.tiles.end())
                    return false;
                s.tiles.push_back(int(tileId));
            }
        }
        if(j.HasKey(L"wave")){
            ++count;
            s.wave=j.GetNamedString(L"wave");
            if(!s.wave.empty() && (!local(s.wave)||!lower(s.wave).ends_with(L".wav"))) return false;
        }
        if (j.HasKey(L"portable"))
        {
            ++count;
            s.portable = j.GetNamedString(L"portable");
            if (!s.portable.empty() && !local(s.portable))
                return false;
        }
        if (j.HasKey(L"aliases"))
        {
            ++count;
            auto a = j.GetNamedArray(L"aliases");
            if (a.Size() > 32)
                return false;
            for (unsigned i = 0; i < a.Size(); ++i)
            {
                auto obj = a.GetObjectAt(i);
                wstring id(obj.GetNamedString(L"id")), name(obj.GetNamedString(L"alias"));
                if (obj.Size() != 2 || name.empty() || name.size() > 48 || id.size() > 512 ||
                    (!id.starts_with(L"app:") && !id.starts_with(L"exe:")) ||
                    name.find_first_of(L":\r\n\t") != wstring::npos || name.find(L'\0') != wstring::npos ||
                    !s.aliases.emplace(id, name).second)
                    return false;
            }
        }
        if ((version == 1 && s.theme >= 12) || j.Size() != count)
            return false;
        if (importing)
        {
            s.commands = 0;
            s.wave=dest.wave; s.sounds=dest.sounds;
            s.privacy = dest.privacy;
            s.reserveSpace = dest.reserveSpace;
            s.pins = dest.pins;
            s.aliases = dest.aliases;
            s.portable = dest.portable;
        }
        dest = std::move(s);
        return true;
    }
    catch (...)
    {
        return false;
    }
}
bool saveSettings(const fs::path& path, const Settings& s, bool backup)
{
    try
    {
        JsonObject j;
        j.SetNamedValue(L"version", JsonValue::CreateNumberValue(3));
        JsonArray tiles, aliases;
        for (auto id : s.tiles)
            tiles.Append(JsonValue::CreateNumberValue(id));
        j.SetNamedValue(L"tiles", tiles);
        for (auto& [id, name] : s.aliases)
        {
            JsonObject a;
            a.SetNamedValue(L"id", JsonValue::CreateStringValue(id));
            a.SetNamedValue(L"alias", JsonValue::CreateStringValue(name));
            aliases.Append(a);
        }
        j.SetNamedValue(L"aliases", aliases);
        j.SetNamedValue(L"wave",JsonValue::CreateStringValue(s.wave));
        j.SetNamedValue(L"portable", JsonValue::CreateStringValue(s.portable));
        for (auto& o : settingsSchema)
            j.SetNamedValue(o.key, JsonValue::CreateNumberValue(s.*o.field));
        JsonArray pins;
        for (auto& id : s.pins)
            pins.Append(JsonValue::CreateStringValue(id));
        j.SetNamedValue(L"pins", pins);
        auto raw = winrt::to_string(j.Stringify());
        if (raw.size() > 65536)
            return false;
        fs::create_directories(path.parent_path());
        auto tmp = path.wstring() + L"." + to_wstring(GetCurrentProcessId()) + L"." +
                   to_wstring(GetTickCount64()) + L".tmp";
        auto h =
            CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        DWORD n = 0;
        bool ok = WriteFile(h, raw.data(), DWORD(raw.size()), &n, nullptr) && n == raw.size() &&
                  FlushFileBuffers(h);
        CloseHandle(h);
        if (ok && backup && fs::exists(path))
        {
            Settings prev;
            if (loadSettings(path, prev))
                ok = saveSettings(path.wstring() + L".bak", prev, false);
        }
        if (ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileW(tmp.c_str());
    }
    catch (...)
    {
    }
    return false;
}
