#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <wscapi.h>
#include <psapi.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <pdh.h>
#include <pdhmsg.h>
#include "hub.h"
#include "devices.h"
#include <set>

namespace hub
{
namespace
{
ULONGLONG total = 0, idle = 0, received = 0, at = 0;
int usage = -1;
wstring throughput;
PDH_HQUERY query = nullptr;
PDH_HCOUNTER gpu = nullptr, disk = nullptr;
wstring graphics, storage;
ULONGLONG value(FILETIME t)
{
    return ULONGLONG(t.dwHighDateTime) << 32 | t.dwLowDateTime;
}
ULONGLONG bytesIn()
{
    PMIB_IF_TABLE2 t = nullptr;
    ULONGLONG n = 0;
    if (GetIfTable2(&t) != NO_ERROR)
        return 0;
    for (ULONG i = 0; i < t->NumEntries; i++)
        if (t->Table[i].InterfaceAndOperStatusFlags.HardwareInterface)
            n += t->Table[i].InOctets;
    FreeMibTable(t);
    return n;
}
ULONGLONG ticksNow(ULONGLONG& freeTime)
{
    FILETIME i, k, u;
    if (!GetSystemTimes(&i, &k, &u))
        return 0;
    freeTime = value(i);
    return value(k) + value(u);
}
void releaseCounters()
{
    if (query)
        PdhCloseQuery(query);
    gpu = disk = query = nullptr;
}
wstring gpuPeak()
{
    DWORD size = 0, n = 0;
    if (!gpu || PdhGetFormattedCounterArrayW(gpu, PDH_FMT_DOUBLE, &size, &n, nullptr) != PDH_MORE_DATA ||
        size > 4194304)
        return L"Unknown";
    vector<BYTE> bytes(size);
    auto data = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(bytes.data());
    if (PdhGetFormattedCounterArrayW(gpu, PDH_FMT_DOUBLE, &size, &n, data) != ERROR_SUCCESS)
        return L"Unknown";
    double peak = -1;
    for (DWORD i = 0; i < n; i++)
        if (data[i].FmtValue.CStatus <= 1)
            peak = std::max(peak, data[i].FmtValue.doubleValue);
    return peak < 0 ? L"Unknown" : to_wstring(int(std::round(peak))) + L"%";
}
void CALLBACK complete(HWND h, UINT, UINT_PTR id, DWORD)
{
    KillTimer(h, id);
    if (h != window || page != Health)
    {
        releaseCounters();
        return;
    }
    ULONGLONG nowIdle = 0, now = ticksNow(nowIdle), n = bytesIn(), elapsed = GetTickCount64() - at;
    if (total && now > total && nowIdle >= idle)
        usage = int(100 - std::min(100ull, (nowIdle - idle) * 100 / (now - total)));
    if (received && n >= received && elapsed)
        throughput = to_wstring((n - received) * 1000 / elapsed / 1024) + L" KiB/s";
    PDH_FMT_COUNTERVALUE v{};
    if (query && PdhCollectQueryData(query) == ERROR_SUCCESS)
    {
        graphics = gpuPeak();
        if (disk && PdhGetFormattedCounterValue(disk, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS &&
            v.CStatus <= 1)
            storage = to_wstring(int(std::clamp(std::round(100. - v.doubleValue), 0., 100.))) + L"% busy";
    }
    releaseCounters();
    rebuild();
}
wstring processLabel(DWORD pid)
{
    auto h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    wchar_t name[2048]{};
    DWORD n = 2048;
    bool ok = h && QueryFullProcessImageNameW(h, 0, name, &n);
    if (h)
        CloseHandle(h);
    return ok ? fs::path(name).filename().wstring() : L"PID " + to_wstring(pid);
}
wstring security(WSC_SECURITY_PROVIDER which)
{
    WSC_SECURITY_PROVIDER_HEALTH status{};
    if (WscGetSecurityProviderHealth(which, &status) != S_OK)
        return L"Unknown";
    switch (status)
    {
    case WSC_SECURITY_PROVIDER_HEALTH_GOOD:
        return L"Good";
    case WSC_SECURITY_PROVIDER_HEALTH_POOR:
        return L"Needs attention";
    case WSC_SECURITY_PROVIDER_HEALTH_SNOOZE:
        return L"Snoozed";
    default:
        return L"Unknown";
    }
}
wstring capture()
{
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioSessionManager2> manager;
    ComPtr<IAudioSessionEnumerator> list;
    int count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&enumerator))) ||
        FAILED(enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device)) ||
        FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                reinterpret_cast<void**>(manager.GetAddressOf()))) ||
        FAILED(manager->GetSessionEnumerator(&list)) || FAILED(list->GetCount(&count)))
        return L"Unknown";
    wstring s;
    for (int i = 0; i < std::min(128, count); i++)
    {
        ComPtr<IAudioSessionControl> session;
        ComPtr<IAudioSessionControl2> ext;
        AudioSessionState status;
        DWORD pid = 0;
        if (SUCCEEDED(list->GetSession(i, &session)) && SUCCEEDED(session->GetState(&status)) &&
            status == AudioSessionStateActive && SUCCEEDED(session.As(&ext)) &&
            ext->GetProcessId(&pid) == S_OK && pid)
            s += processLabel(pid) + L"  ";
    }
    return s.empty() ? L"No active app identified on default input" : s;
}
} // namespace
void stopHealth()
{
    if (window)
        KillTimer(window, 83);
    releaseCounters();
}
void refreshHealth()
{
    stopHealth();
    usage = -1;
    graphics = storage = throughput = L"Unknown";
    if (PdhOpenQueryW(nullptr, 0, &query) == ERROR_SUCCESS)
    {
        PdhAddEnglishCounterW(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &gpu);
        PdhAddEnglishCounterW(query, L"\\PhysicalDisk(_Total)\\% Idle Time", 0, &disk);
        PdhCollectQueryData(query);
    }
    received = bytesIn();
    total = ticksNow(idle);
    at = GetTickCount64();
    SetTimer(window, 83, 1000, complete);
}
void healthRows()
{
    MEMORYSTATUSEX m{sizeof m};
    bool mem = GlobalMemoryStatusEx(&m);
    wchar_t sys[MAX_PATH]{};
    GetWindowsDirectoryW(sys, MAX_PATH);
    ULARGE_INTEGER avail{}, size{};
    bool drive = GetDiskFreeSpaceExW(sys, &avail, &size, nullptr) != 0;
    auto hours = GetTickCount64() / 3600000;
    wstring note = usage < 0                     ? L"Sampling CPU, disk, network and GPU…"
                   : mem && m.dwMemoryLoad >= 85 ? L"High RAM use. Review large apps and save work."
                   : usage >= 85                 ? L"High CPU sample. Review Task Manager."
                   : drive && avail.QuadPart < size.QuadPart / 10
                       ? L"Low free space. Review Storage settings."
                       : L"No high CPU, memory or storage pressure in this sample.";
    row(L"Diagnostics   ·   " + to_wstring(hours) + L" h uptime", note, L"Scan again", refreshHealth);
    row(L"CPU   " + (usage < 0 ? wstring(L"—") : to_wstring(usage) + L"%") + L"       RAM   " +
            (mem ? to_wstring(m.dwMemoryLoad) + L"%" : L"Unknown") + L"       GPU   " + graphics,
        L"CPU average and busiest GPU process engine over one second", L"Task Manager",
        [] { openItem(window, Item(L"Task Manager", L"tasks", L"", Kind::Action)); });
    row(L"Storage   ·   " + storage,
        drive ? to_wstring(avail.QuadPart >> 30) + L" GiB available on the Windows drive" : L"Unknown",
        L"Windows ↗", [] { navigate(L"Storage", L"storagesense"); });
    row(L"Network   ·   " + throughput, L"Received on physical interfaces. Review network status in Windows.",
        L"Windows ↗", [] { navigate(L"Network", L"network-status"); });
    auto bat = queryBattery(true);
    wstring batDetail = !bat.present ? L"Desktop or AC power source · No battery installed"
                        : bat.healthPercent > 0
                            ? bat.statusLabel + L" · Health " + to_wstring(bat.healthPercent) + L"% (" +
                                  to_wstring(bat.fullMwh / 1000) + L"." + to_wstring((bat.fullMwh % 1000) / 100) +
                                  L" / " + to_wstring(bat.designedMwh / 1000) + L"." +
                                  to_wstring((bat.designedMwh % 1000) / 100) + L" Wh)" +
                                  (bat.cycleCount > 0 ? L" · " + to_wstring(bat.cycleCount) + L" cycles" : L"")
                            : bat.statusLabel + L" · Battery health not reported by hardware";
    row(batteryText(), batDetail, L"Windows ↗", [] { navigate(L"Battery", L"powersleep"); });
    row(L"Startup apps", L"Review high-impact startup applications.", L"Windows ↗",
        [] { navigate(L"Startup", L"startupapps"); });
    vector<std::pair<SIZE_T, wstring>> largest;
    std::set<DWORD> seen;
    for (auto& g : app.groups)
        for (auto h : g.windows)
        {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (!pid || seen.size() >= 128 || !seen.insert(pid).second)
                continue;
            auto p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
            PROCESS_MEMORY_COUNTERS pm{sizeof pm};
            if (p && GetProcessMemoryInfo(p, &pm, sizeof pm))
                largest.emplace_back(pm.WorkingSetSize, g.item.name);
            if (p)
                CloseHandle(p);
            DWORD_PTR result = 0;
            if (seen.size() <= 12 &&
                !SendMessageTimeoutW(h, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 40, &result) &&
                GetLastError() == ERROR_TIMEOUT)
                row(g.item.name, L"Window appears unresponsive. Check before closing.");
        }
    std::sort(largest.rbegin(), largest.rend());
    for (size_t i = 0; i < std::min<size_t>(5, largest.size()); i++)
        row(largest[i].second, to_wstring(largest[i].first >> 20) + L" MiB resident   /   visible process");
}
void shieldRows()
{
    row(L"Microphone   ·   active sessions", capture(), L"Permissions",
        [] { navigate(L"Microphone", L"privacy-microphone"); });
    row(L"Camera   ·   unknown", L"Review camera access and recent activity in Windows.", L"Permissions",
        [] { navigate(L"Camera", L"privacy-webcam"); });
    row(L"Firewall   ·   " + security(WSC_SECURITY_PROVIDER_FIREWALL),
        L"Antivirus   ·   " + security(WSC_SECURITY_PROVIDER_ANTIVIRUS), L"Security ↗",
        [] { navigate(L"Security", L"windowsdefender"); });
    DWORD n = 0;
    std::map<DWORD, int> owners;
    bool ok = false;
    int connections = 0;
    if (GetExtendedTcpTable(nullptr, &n, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0) ==
            ERROR_INSUFFICIENT_BUFFER &&
        n <= 4194304)
    {
        vector<BYTE> data(n);
        if (GetExtendedTcpTable(data.data(), &n, FALSE, AF_INET, TCP_TABLE_OWNER_PID_CONNECTIONS, 0) ==
            NO_ERROR)
        {
            ok = true;
            auto t = reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(data.data());
            for (DWORD i = 0; i < t->dwNumEntries; i++)
                if (t->table[i].dwState == MIB_TCP_STATE_ESTAB)
                {
                    ++owners[t->table[i].dwOwningPid];
                    ++connections;
                }
        }
    }
    row(L"Established IPv4 TCP sessions   ·   " + (ok ? to_wstring(connections) : L"Unknown"),
        L"Includes local connections. No traffic contents recorded.", L"Network ↗",
        [] { navigate(L"Network", L"network-status"); });
    row(L"Refresh activity", L"One-time snapshot. Some protected apps only report a process ID.", L"Refresh",
        [] {});
    for (auto [pid, count] : owners)
    {
        if (rows.size() >= 69)
            break;
        row(processLabel(pid), to_wstring(count) + L" established");
    }
}
} // namespace hub
