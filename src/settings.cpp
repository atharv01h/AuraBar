#include "base.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt::Windows::Data::Json;
#define WIDE2(k) L##k
#define WIDEN(k) WIDE2(k)
#define OPT(k, l, h, p, n, c) {WIDEN(#k), &Settings::k, l, h, p, L##n, L##c}
#define FLAG(k, p, n) OPT(k, 0, 1, p, n, "Off|On")
const vector<Option> settingsSchema = {
    OPT(glassMode, 0, 7, 0, "Glass mode",
        "Clear Glass|Frosted Glass|Dark Glass|Light Glass|Adaptive Glass|Tinted Glass|Performance Glass|Transparent"),
    OPT(blurAmount, 0, 100, 0, "Blur intensity", ""),
    OPT(refraction, 0, 100, 0, "Optical refraction", ""),
    OPT(tintStrength, 0, 100, 0, "Tint strength", ""),
    OPT(specular, 0, 100, 0, "Specular highlights", ""),
    OPT(glow, 0, 100, 0, "Signature glow", ""),
    FLAG(signatureCurve, 0, "Sculpted glass contour"),
    OPT(blur, 0, 3, 9, "Wallpaper sampling", "Off|Soft|Medium|Strong"),
    OPT(lift, 0, 60, 11, "Magnification (%)", ""),
    OPT(stiffness, 10, 100, 11, "Spring stiffness", ""),
    OPT(easing, 0, 1, 11, "Animation", "Glide|Spring"),
    OPT(shade, 0, 3, 11, "Glass shadow", "None|Low|Medium|High"),
    OPT(centerWidth, 420, 560, 12, "Control Center width", ""),
    FLAG(dense, -1, "Compact tiles"),
    OPT(sounds, 0, 4, -1, "Sound theme", ""),
    OPT(volume, 0, 100, -1, "Cue volume", ""),
    OPT(cues, 0, 4095, -1, "Events", ""),
    OPT(popupTime, 0, 15, -1, "Popup duration", ""),
    OPT(corner, 0, 3, -1, "Corner", ""),
    OPT(sources, 0, 31, -1, "Sources", ""),
    FLAG(urgent, -1, "Priority"),
    FLAG(quiet, -1, "Quiet"),
    OPT(focusLength, 1, 180, -1, "Focus minutes", ""),
    FLAG(schedule, -1, "Schedule"),
    OPT(beginHour, 0, 23, -1, "Start", ""),
    OPT(endHour, 0, 23, -1, "End", ""),
    OPT(exceptions, 0, 31, -1, "Exceptions", ""),
    OPT(activity, 0, 2, -1, "Activity", ""),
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
    OPT(opacity, 45, 100, 0, "Opacity (%)", ""),
    FLAG(border, 0, "Glass rim border"),
    OPT(font, 11, 19, 0, "Text size", ""),
    OPT(indicator, 0, 2, 0, "Running mark", "Line|Dot|Underline"),
    OPT(layout, 0, 7, 1, "Style", "Full width|Floating|Dock|Compact|Island|Segmented|Icon only|Transparent"),
    OPT(edge, 0, 3, 1, "Edge", "Bottom|Top|Left|Right"),
    OPT(align, 0, 1, 1, "Alignment", "Leading|Center"),
    OPT(barHeight, 36, 96, 1, "Thickness", ""),
    OPT(icon, 16, 56, 1, "Icon size", ""),
    OPT(gap, 4, 36, 1, "Spacing", ""),
    OPT(margin, 0, 48, 1, "Outer margin", ""),
    FLAG(dockRecents, 1, "Recent apps in dock"),
    FLAG(dockFolders, 1, "Folder shortcuts in dock"),
    FLAG(dockRecycle, 1, "Recycle Bin in dock"),
    OPT(splitDesktop, 0, 1, 1, "Desktop layout", "Unified Dock|Split Signature"),
    OPT(start, 0, 2, 2, "Start", "Off|Aura Start|Windows Start"),
    FLAG(search, 2, "Search"),
    FLAG(pinned, 2, "Pins"),
    FLAG(running, 2, "Running apps"),
    FLAG(tray, 2, "Quick settings"),
    FLAG(clock, 2, "Clock"),
    OPT(format, 0, 1, 2, "Time", "24 hour|12 hour"),
    FLAG(menuBar, 15, "Top menu bar"),
    FLAG(menuAppActions, 15, "Active app menus"),
    FLAG(notch, 16, "Enable AuraNotch"),
    OPT(notchStyle, 0, 2, 16, "Notch style", "Adaptive|Floating Pill|Camera Bezel"),
    OPT(notchSize, 0, 2, 16, "Notch size", "Compact|Standard|Wide"),
    OPT(notchMonitors, 0, 1, 16, "Notch displays", "Primary|All monitors"),
    OPT(notchVisibility, 0, 4, 16, "Notch visibility",
        "Always on top|Desktop only|Intelligent|Auto-hide|Reserved space"),
    OPT(notchFeatures, 0, 1023, -1, "Notch modules", ""),
    FLAG(syncTheme, 3, "Follow Windows light / dark"),
    OPT(dockVisibility, 0, 4, 3, "Dock visibility",
        "Always on top|Desktop only|Intelligent|Auto-hide|Reserved space"),
    FLAG(reserveSpace, -1, "Reserve space when visible"),
    FLAG(hide, -1, "Auto-hide"),
    FLAG(fullscreen, 3, "Yield to fullscreen"),
    FLAG(allMonitors, 3, "All monitors"),
    FLAG(preview, 3, "Window thumbnails"),
    FLAG(zoom, 3, "Magnification"),
    OPT(motion, 0, 320, 3, "Motion duration (ms)", ""),
    OPT(hotkey, 0, 3, 4, "Search shortcut",
        "Ctrl + Alt + Space|Ctrl + Shift + Space|Ctrl + Shift + Alt + Space|Disabled"),
    OPT(searchWidth, 440, 1000, 4, "Width", ""),
    OPT(rows, 4, 12, 4, "Visible results", ""),
    OPT(searchOpacity, 60, 100, 4, "Opacity (%)", ""),
    FLAG(files, 4, "File results"),
    FLAG(recent, 4, "Recent items"),
    FLAG(commands, 4, "Enable CMD / PowerShell"),
    FLAG(clipHistory, 4, "Local clipboard history"),
    FLAG(battery, 5, "Battery"),
    FLAG(ram, 5, "Memory"),
    FLAG(cpu, 5, "Processor"),
    FLAG(network, 5, "Download rate"),
    FLAG(media, 5, "Media controls"),
    FLAG(desktop, 5, "Task View"),
    OPT(profile, 0, 3, 6, "Performance mode", "Efficiency|Low Power|Balanced|Ultra"),
    FLAG(gamingAutoPause, 6, "Gaming Mode auto-pause"),
    FLAG(reducedMotion, 6, "Reduced motion"),
    FLAG(reducedTransparency, 6, "Reduced transparency"),
    FLAG(highContrast, 6, "High contrast mode"),
    OPT(nightWarmth, 0, 100, -1, "Night warmth", ""),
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
        if ((version != 1 && version != 2 && version != 3 && version != 4 && version != 5) ||
            j.Size() > settingsSchema.size() + 8)
            return false;
        Settings s;
        unsigned count = 1;
        bool sawProfile = false;
        for (auto& o : settingsSchema)
            if (j.HasKey(o.key))
            {
                double v = j.GetNamedNumber(o.key);
                if (!std::isfinite(v) || v < o.lo || v > o.hi || floor(v) != v)
                    return false;
                if (version <= 3 && o.field == &Settings::profile && v > 2)
                    return false;
                s.*o.field = int(v);
                if (o.field == &Settings::profile)
                    sawProfile = true;
                ++count;
            }
        if (version <= 3 && sawProfile)
        {
            // Map legacy 0..2 profiles (Ultra Lite, Balanced, Ultra Premium) into 0..3
            s.profile = s.profile == 0 ? 0 : s.profile == 1 ? 2 : 3;
        }
        if (!j.HasKey(L"dockVisibility"))
        {
            if (s.reserveSpace)
                s.dockVisibility = 4;
            else if (s.hide)
                s.dockVisibility = 3;
        }
        else
        {
            s.hide = s.dockVisibility == 3 ? 1 : 0;
            s.reserveSpace = s.dockVisibility == 4 ? 1 : 0;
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
        bool sawTiles = false;
        if (j.HasKey(L"tiles"))
        {
            ++count;
            sawTiles = true;
            s.tiles.clear();
            auto a = j.GetNamedArray(L"tiles");
            if (a.Size() > 12 || !a.Size())
                return false;
            for (unsigned i = 0; i < a.Size(); ++i)
            {
                auto tileId = a.GetNumberAt(i);
                if (tileId < 0 || tileId > 36 || tileId != floor(tileId) ||
                    std::find(s.tiles.begin(), s.tiles.end(), int(tileId)) != s.tiles.end())
                    return false;
                s.tiles.push_back(int(tileId));
            }
        }
        if (j.HasKey(L"modules"))
        {
            ++count;
            s.modules.clear();
            auto a = j.GetNamedArray(L"modules");
            if (a.Size() > 12 || !a.Size())
                return false;
            for (unsigned i = 0; i < a.Size(); ++i)
            {
                auto obj = a.GetObjectAt(i);
                if (obj.Size() != 2)
                    return false;
                double id = obj.GetNamedNumber(L"id");
                double sp = obj.GetNamedNumber(L"span");
                if (!std::isfinite(id) || id < 0 || id > 36 || floor(id) != id ||
                    (sp != 1 && sp != 2 && sp != 4) ||
                    std::any_of(s.modules.begin(), s.modules.end(),
                                [&](const ControlModule& m) { return m.id == int(id); }))
                    return false;
                s.modules.push_back({int(id), int(sp)});
            }
            if (!sawTiles)
            {
                s.tiles.clear();
                for (auto& m : s.modules)
                    s.tiles.push_back(m.id);
            }
        }
        else if (sawTiles)
        {
            s.modules.clear();
            for (int tid : s.tiles)
                s.modules.push_back({tid, (tid == 0 || tid == 1) ? 2 : 1});
        }
        if (j.HasKey(L"wave"))
        {
            ++count;
            s.wave = j.GetNamedString(L"wave");
            if (!s.wave.empty() && (!local(s.wave) || !lower(s.wave).ends_with(L".wav")))
                return false;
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
        if (version <= 3 && s.sounds == 3 && !s.wave.empty())
            s.sounds = 4;
        if (importing)
        {
            s.commands = 0;
            s.clipHistory = dest.clipHistory;
            s.wave = dest.wave;
            s.sounds = dest.sounds;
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
        j.SetNamedValue(L"version", JsonValue::CreateNumberValue(4));
        JsonArray tiles, modules, aliases;
        for (auto id : s.tiles)
            tiles.Append(JsonValue::CreateNumberValue(id));
        j.SetNamedValue(L"tiles", tiles);
        for (auto& m : s.modules)
        {
            JsonObject mo;
            mo.SetNamedValue(L"id", JsonValue::CreateNumberValue(m.id));
            mo.SetNamedValue(L"span", JsonValue::CreateNumberValue(m.span));
            modules.Append(mo);
        }
        j.SetNamedValue(L"modules", modules);
        for (auto& [id, name] : s.aliases)
        {
            JsonObject a;
            a.SetNamedValue(L"id", JsonValue::CreateStringValue(id));
            a.SetNamedValue(L"alias", JsonValue::CreateStringValue(name));
            aliases.Append(a);
        }
        j.SetNamedValue(L"aliases", aliases);
        j.SetNamedValue(L"wave", JsonValue::CreateStringValue(s.wave));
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
