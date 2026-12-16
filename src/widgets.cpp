#include <ws2tcpip.h>
#include <iphlpapi.h>
#include "app.h"
#include "devices.h"
namespace
{
wstring summary;
unsigned long long ticks(FILETIME t)
{
    return (ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}
} // namespace
wstring stats()
{
    return summary;
}
void updateStats()
{
    auto& s = app.cfg;
    summary.clear();
    auto append = [](const wstring& item) {
        if (!summary.empty())
            summary += L"   ";
        summary += item;
    };
    if (s.battery)
    {
        auto b = queryBattery(false);
        if (b.present)
            append(L"BAT " + to_wstring(b.percent) + L"%" + (b.charging ? L"⚡" : b.acOnline ? L"•" : L""));
    }
    if (s.ram)
    {
        MEMORYSTATUSEX m{sizeof m};
        if (GlobalMemoryStatusEx(&m))
            append(L"RAM " + to_wstring(m.dwMemoryLoad) + L"%");
    }
    if (s.cpu)
    {
        static ULONGLONG total = 0, idle = 0;
        FILETIME i, k, u;
        if (GetSystemTimes(&i, &k, &u))
        {
            auto now = ticks(k) + ticks(u);
            if (total && now > total)
                append(L"CPU " + to_wstring(100 - std::min(100ull, 100 * (ticks(i) - idle) / (now - total))) +
                       L"%");
            total = now;
            idle = ticks(i);
        }
    }
    if (s.network)
    {
        static ULONGLONG prev = 0, last = 0;
        PMIB_IF_TABLE2 table = nullptr;
        if (GetIfTable2(&table) == NO_ERROR)
        {
            ULONGLONG n = 0;
            for (ULONG i = 0; i < table->NumEntries; ++i)
            {
                auto& row = table->Table[i];
                if (row.InterfaceAndOperStatusFlags.HardwareInterface && row.OperStatus == IfOperStatusUp)
                    n += row.InOctets;
            }
            FreeMibTable(table);
            auto now = GetTickCount64();
            if (last && now > last && n >= prev)
                append(L"↓ " + to_wstring((n - prev) * 1000 / (now - last) / 1024) + L" KiB/s");
            prev = n;
            last = now;
        }
    }
}

namespace
{
HANDLE changeHandle = nullptr;
const wchar_t* networkGlyph = L"\uE774";
void CALLBACK networkChanged(void* context, PMIB_IPINTERFACE_ROW, MIB_NOTIFICATION_TYPE)
{
    PostMessageW(HWND(context), WM_APP + 76, 0, 0);
}
} // namespace
const wchar_t* networkIcon()
{
    return networkGlyph;
}
void readNetwork()
{
    PMIB_IF_TABLE2 table = nullptr;
    networkGlyph = L"\uE774";
    if (GetIfTable2(&table) != NO_ERROR)
        return;
    for (ULONG i = 0; i < table->NumEntries; i++)
    {
        auto& row = table->Table[i];
        if (row.OperStatus != IfOperStatusUp || !row.InterfaceAndOperStatusFlags.HardwareInterface)
            continue;
        if (row.Type == IF_TYPE_IEEE80211)
            networkGlyph = L"\uE701";
        if (row.Type == IF_TYPE_ETHERNET_CSMACD)
        {
            networkGlyph = L"\uE839";
            break;
        }
    }
    FreeMibTable(table);
}
void watchNetwork(HWND h)
{
    if (changeHandle)
    {
        CancelMibChangeNotify2(changeHandle);
        changeHandle = nullptr;
    }
    if (!h)
        return;
    readNetwork();
    NotifyIpInterfaceChange(AF_UNSPEC, networkChanged, h, FALSE, &changeHandle);
}
