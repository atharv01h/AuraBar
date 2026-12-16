#include "experience.h"

#include "devices.h"
#include "ui.h"
namespace
{
wstring formatted(const SYSTEMTIME* st, bool seconds)
{
    wchar_t s[64]{};
    auto pattern =
        app.cfg.format ? (seconds ? L"h:mm:ss tt" : L"h:mm tt") : (seconds ? L"HH:mm:ss" : L"HH:mm");
    GetTimeFormatEx(nullptr, 0, st, pattern, s, 64);
    return s;
}
} // namespace
wstring clockText(bool seconds)
{
    return formatted(nullptr, seconds);
}
wstring dateText()
{
    wchar_t s[64]{};
    GetDateFormatEx(nullptr, 0, nullptr,
                    app.cfg.date == 1   ? L"dd/MM/yyyy"
                    : app.cfg.date == 2 ? L"MM/dd/yyyy"
                                        : L"ddd, d MMM",
                    s, 64, nullptr);
    return s;
}
void calendarPaint(Surface& d, int offset)
{
    auto c = d.c;
    SYSTEMTIME t;
    GetLocalTime(&t);
    int month = t.wYear * 12 + t.wMonth - 1 + offset;
    SYSTEMTIME first{};
    first.wDay = 1;
    first.wMonth = WORD(month % 12 + 1);
    first.wYear = WORD(month / 12);
    FILETIME file{};
    SystemTimeToFileTime(&first, &file);
    FileTimeToSystemTime(&file, &first);
    wchar_t text[100]{};
    GetDateFormatEx(nullptr, 0, &first, L"MMMM yyyy", text, 100, nullptr);
    d.label(24, 14, 252, 44, clockText(app.cfg.seconds != 0), 28, c.fg, true);
    d.label(26, 56, 216, 22, dateText(), 13, c.accent, true);
    if (auto zone = app.cfg.zone)
    {
        TIME_ZONE_INFORMATION info{};
        info.Bias = zone == 2 ? -330 : zone == 3 ? -540 : 0;
        SYSTEMTIME utc, localTime;
        GetSystemTime(&utc);
        SystemTimeToTzSpecificLocalTime(&info, &utc, &localTime);
        d.label(d.w - 131, 18, 112, 25,
                zone == 1   ? L"UTC"
                : zone == 2 ? L"India"
                            : L"Japan",
                12, d.muted, true, true);
        d.label(d.w - 131, 42, 112, 28, formatted(&localTime, false), 15, c.fg, true, true);
    }
    if(!app.cfg.zone){d.button(nav+Inbox,d.w-143,27,120,40,L"Inbox   "+to_wstring(unread()),unread()!=0);}
    d.card(13,93,d.w-26,310,d.tile,21);
    d.label(25, 103, 204, 34, text, 17, c.fg, true);
    d.button(51, d.w - 100, 103, 34, 32, L"\uE76B", false, true);
    d.button(52, d.w - 60, 103, 34, 32, L"\uE76C", false, true);
    int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int y = first.wYear;
    if (!(y % 4) && (y % 100 || !(y % 400)))
        days[1]++;
    int span = (d.w - 40) / 7;
    const wchar_t* names[] = {L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa", L"Su"};
    for (int j = 0; j < 7; j++)
        d.label(20 + span * j, 149, span, 25, names[j], 12, d.muted, true, true);
    for (int n = 1; n <= days[first.wMonth - 1]; ++n)
    {
        int index = (first.wDayOfWeek + 6) % 7 + n - 1, x = 20 + span * (index % 7),
            top = 179 + (index / 7) * 37;
        bool today = !offset && n == t.wDay;
        if (today)
            d.rect(x + (span - 32) / 2, top, 32, 32, c.accent, 16);
        d.label(x, top, span, 32, to_wstring(n), 14,
                today           ? c.bg
                : index % 7 > 4 ? d.muted
                                : c.fg,
                today, true);
    }
    d.button(53, 22, d.ht - 61, 78, 38, L"Today");
    d.button(nav+Clocks,108,d.ht-61,d.w-249,38,L"Stopwatch & timer");
    d.button(app.cfg.zone?nav+Inbox:54,d.w-133,d.ht-61,111,38,app.cfg.zone?L"Inbox "+to_wstring(unread()):L"Windows  ↗");
    d.label(22, 405, d.w - 44, 22,
            focused() ? L"Focus / Do Not Disturb is active"
            : unread() ? to_wstring(unread()) + L" unread notifications in Inbox"
                       : L"No unread notifications",
            12, focused() || unread() ? c.accent : d.muted, focused() || unread() > 0, true);
}
