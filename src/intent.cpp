#include "search.h"
#include <format>
#include <sstream>

namespace
{
std::optional<double> convert(const wstring& q)
{
    auto percent = q.find(L"% of ");
    if (percent != wstring::npos)
    {
        auto a = calculate(q.substr(0, percent)), b = calculate(q.substr(percent + 5));
        if (a && b && std::isfinite(*a / 100 * *b))
            return *a / 100 * *b;
        return {};
    }
    std::wistringstream in(q);
    double value = 0;
    wstring a, op, b, tail;
    if (!(in >> value >> a >> op >> b) || in >> tail || (op != L"to" && op != L"in"))
        return {};
    struct Unit
    {
        const wchar_t* name;
        int dim;
        double scale;
        double bias = 0;
    };
    constexpr Unit units[] = {{L"mm", 1, .001},
                              {L"cm", 1, .01},
                              {L"m", 1, 1},
                              {L"km", 1, 1000},
                              {L"mi", 1, 1609.344},
                              {L"in", 1, .0254},
                              {L"ft", 1, .3048},
                              {L"kg", 2, 1},
                              {L"g", 2, .001},
                              {L"lb", 2, .45359237},
                              {L"lbs", 2, .45359237},
                              {L"oz", 2, .028349523125},
                              {L"s", 3, 1},
                              {L"min", 3, 60},
                              {L"h", 3, 3600},
                              {L"hours", 3, 3600},
                              {L"minutes", 3, 60},
                              {L"c", 4, 1},
                              {L"f", 4, 5. / 9., -32.},
                              {L"k", 4, 1, -273.15},
                              {L"kb", 5, 1},
                              {L"mb", 5, 1000},
                              {L"gb", 5, 1000000},
                              {L"kib", 6, 1},
                              {L"mib", 6, 1024},
                              {L"gib", 6, 1048576}};
    for (auto& src : units)
        for (auto& dst : units)
            if (a == src.name && b == dst.name && src.dim == dst.dim)
            {
                auto result = (value + src.bias) * src.scale / dst.scale - dst.bias;
                if (std::isfinite(result))
                    return result;
            }
    return {};
}
} // namespace
void intents(const wstring& raw, vector<Item>& items)
{
    auto q = lower(raw);
    if (q.size() > 256)
        return;
    if (auto value = convert(q))
        items.emplace_back(std::format(L"{:.12g}", *value), L"", L"Conversion · copy", Kind::Answer);
    if (q.starts_with(L"open "))
        q.erase(0, 5);
    struct Command
    {
        const wchar_t* phrase;
        const wchar_t* name;
        const wchar_t* key;
    };
    static constexpr Command commands[] = {
        {L"bluetooth settings", L"Bluetooth", L"ms-settings:bluetooth"},
        {L"wifi settings", L"Wi-Fi", L"ms-settings:network-wifi"},
        {L"wi-fi settings", L"Wi-Fi", L"ms-settings:network-wifi"},
        {L"show battery information", L"Battery information", L"ms-settings:batterysaver-usagedetails"},
        {L"internet not working", L"Network status and troubleshooting", L"ms-settings:network-status"},
        {L"startup apps", L"Startup apps", L"ms-settings:startupapps"},
        {L"restart computer", L"Restart computer", L"restart"},
        {L"clear clipboard", L"Clear current clipboard", L"clearclip"},
        {L"screenshot", L"Take a screenshot", L"snip"},
        {L"task manager", L"Task Manager", L"tasks"},
        {L"downloads", L"Downloads", L"downloads"},
        {L"find recently downloaded files", L"Open Downloads in Explorer", L"downloads"},
        {L"laptop slow", L"Run system diagnostics", L"hub:5"},
        {L"show cpu usage", L"CPU usage", L"hub:5"},
        {L"show ram usage", L"Memory usage", L"hub:5"},
        {L"aurahealth", L"AuraHealth", L"hub:5"},
        {L"aurashield", L"AuraShield", L"hub:4"},
        {L"aurapocket", L"AuraPocket", L"hub:3"},
        {L"create qr code", L"Create QR code in AuraDrop", L"hub:0"},
        {L"auradrop", L"AuraDrop", L"hub:0"},
        {L"auraundo", L"AuraUndo", L"hub:1"},
        {L"auraresume", L"AuraResume", L"hub:2"},
        {L"auraactions", L"AuraActions", L"hub:6"},
        {L"command center", L"Command Center", L"hub:7"},
        {L"cancel shutdown", L"Cancel AuraBar shutdown reminder", L"cancelpower"}};
    for (auto& c : commands)
        if (q == c.phrase)
        {
            bool settings = wstring(c.key).starts_with(L"ms-settings:");
            items.emplace_back(c.name, c.key, settings ? L"Windows Settings" : L"Quick action",
                               settings ? Kind::Setting : Kind::Action);
            return;
        }
    if (q.starts_with(L"shutdown in "))
    {
        std::wistringstream in(q.substr(12));
        int minutes = 0;
        wstring unit, extra;
        if (in >> minutes >> unit && !(in >> extra) && (unit == L"minutes" || unit == L"minute") &&
            minutes >= 1 && minutes <= 1440)
            items.emplace_back(L"Confirm shutdown in " + to_wstring(minutes) + L" min",
                               L"power:" + to_wstring(minutes), L"Requires confirmation again when due",
                               Kind::Action);
    }
}
