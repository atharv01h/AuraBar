#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include "app.h"
#include "telemetry.h"
#include <pdh.h>
#include <pdhmsg.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
ULONGLONG ft64(const FILETIME& f)
{
    return (ULONGLONG(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}

ULONGLONG prevIdle = 0, prevKern = 0, prevUser = 0;
bool cpuWarm = false;

ULONGLONG prevInOctets = 0, prevOutOctets = 0, prevNetTick = 0;
double lastDownMbps = 0.0, lastUpMbps = 0.0;

PDH_HQUERY pdhQuery = nullptr;
PDH_HCOUNTER pdhDisk = nullptr;
PDH_HCOUNTER pdhGpu = nullptr;
bool pdhInitDone = false;
bool pdhPrimed = false;

HMODULE nvmlDll = nullptr;
void* nvmlDev = nullptr;
using NvmlInitFn = int (*)();
using NvmlShutFn = int (*)();
using NvmlHandleFn = int (*)(unsigned, void**);
using NvmlTempFn = int (*)(void*, unsigned, unsigned*);
NvmlShutFn nvmlShut = nullptr;
NvmlTempFn nvmlTemp = nullptr;
bool nvmlChecked = false;
bool nvmlReady = false;

void ensureNvml()
{
    if (nvmlChecked)
        return;
    nvmlChecked = true;
    nvmlDll = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!nvmlDll)
        return;
    auto initFn = reinterpret_cast<NvmlInitFn>(GetProcAddress(nvmlDll, "nvmlInit_v2"));
    auto handleFn = reinterpret_cast<NvmlHandleFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetHandleByIndex_v2"));
    nvmlShut = reinterpret_cast<NvmlShutFn>(GetProcAddress(nvmlDll, "nvmlShutdown"));
    nvmlTemp = reinterpret_cast<NvmlTempFn>(GetProcAddress(nvmlDll, "nvmlDeviceGetTemperature"));
    if (initFn && handleFn && nvmlTemp && initFn() == 0 && handleFn(0, &nvmlDev) == 0 && nvmlDev)
        nvmlReady = true;
}

void ensurePdh()
{
    if (pdhInitDone)
        return;
    pdhInitDone = true;
    if (PdhOpenQueryW(nullptr, 0, &pdhQuery) == ERROR_SUCCESS && pdhQuery)
    {
        if (PdhAddEnglishCounterW(pdhQuery, L"\\PhysicalDisk(_Total)\\% Disk Time", 0, &pdhDisk) != ERROR_SUCCESS)
            pdhDisk = nullptr;
        if (PdhAddEnglishCounterW(pdhQuery, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &pdhGpu) !=
            ERROR_SUCCESS)
            pdhGpu = nullptr;
        if (pdhDisk || pdhGpu)
            PdhCollectQueryData(pdhQuery);
    }
}

void sampleNetRates(double& outDownMbps, double& outUpMbps)
{
    PMIB_IF_TABLE2 tbl = nullptr;
    if (GetIfTable2(&tbl) != NO_ERROR || !tbl)
    {
        outDownMbps = lastDownMbps;
        outUpMbps = lastUpMbps;
        return;
    }
    ULONGLONG inSum = 0, outSum = 0;
    for (ULONG i = 0; i < tbl->NumEntries; ++i)
    {
        const auto& r = tbl->Table[i];
        if ((r.Type == IF_TYPE_ETHERNET_CSMACD || r.Type == IF_TYPE_IEEE80211) &&
            r.OperStatus == IfOperStatusUp && !r.InterfaceAndOperStatusFlags.FilterInterface &&
            r.MediaConnectState == MediaConnectStateConnected)
        {
            inSum += r.InOctets;
            outSum += r.OutOctets;
        }
    }
    FreeMibTable(tbl);

    ULONGLONG now = GetTickCount64();
    if (prevNetTick > 0 && now > prevNetTick && inSum >= prevInOctets && outSum >= prevOutOctets)
    {
        double dt = double(now - prevNetTick) / 1000.0;
        lastDownMbps = double(inSum - prevInOctets) * 8.0 / (dt * 1000000.0);
        lastUpMbps = double(outSum - prevOutOctets) * 8.0 / (dt * 1000000.0);
    }
    prevInOctets = inSum;
    prevOutOctets = outSum;
    prevNetTick = now;
    outDownMbps = lastDownMbps;
    outUpMbps = lastUpMbps;
}
} // namespace

SystemTelemetry readTelemetry(bool includeHeavyCounters)
{
    SystemTelemetry out;
    MEMORYSTATUSEX m{sizeof m};
    if (GlobalMemoryStatusEx(&m))
    {
        out.ramPct = int(m.dwMemoryLoad);
        out.ramTotalGb = double(m.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0);
        out.ramUsedGb = double(m.ullTotalPhys - m.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
    }

    FILETIME id{}, kr{}, us{};
    if (GetSystemTimes(&id, &kr, &us))
    {
        ULONGLONG ci = ft64(id), ck = ft64(kr), cu = ft64(us);
        if (cpuWarm)
        {
            ULONGLONG tot = (ck - prevKern) + (cu - prevUser);
            ULONGLONG difIdle = ci - prevIdle;
            if (tot > 0)
                out.cpuPct = int(std::clamp(100.0 * double(tot - std::min(tot, difIdle)) / double(tot), 0.0, 100.0));
        }
        prevIdle = ci;
        prevKern = ck;
        prevUser = cu;
        cpuWarm = true;
    }

    sampleNetRates(out.downMbps, out.upMbps);

    if (includeHeavyCounters && !app.testing)
    {
        ensurePdh();
        if (pdhQuery && (pdhDisk || pdhGpu))
        {
            if (PdhCollectQueryData(pdhQuery) == ERROR_SUCCESS)
            {
                if (pdhPrimed && pdhDisk)
                {
                    PDH_FMT_COUNTERVALUE v{};
                    if (PdhGetFormattedCounterValue(pdhDisk, PDH_FMT_DOUBLE, nullptr, &v) == ERROR_SUCCESS)
                        out.diskPct = std::clamp(int(std::lround(v.doubleValue)), 0, 100);
                }
                if (pdhPrimed && pdhGpu)
                {
                    DWORD bufSz = 0, itemCnt = 0;
                    if (PdhGetFormattedCounterArrayW(pdhGpu, PDH_FMT_DOUBLE, &bufSz, &itemCnt, nullptr) ==
                            PDH_MORE_DATA &&
                        bufSz > 0 && bufSz < 262144)
                    {
                        std::vector<BYTE> buf(bufSz);
                        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
                        if (PdhGetFormattedCounterArrayW(pdhGpu, PDH_FMT_DOUBLE, &bufSz, &itemCnt, items) ==
                            ERROR_SUCCESS)
                        {
                            double sum = 0.0;
                            for (DWORD i = 0; i < itemCnt; ++i)
                                if (items[i].FmtValue.CStatus == ERROR_SUCCESS)
                                    sum += items[i].FmtValue.doubleValue;
                            out.gpuPct = std::clamp(int(std::lround(sum)), 0, 100);
                        }
                    }
                }
                pdhPrimed = true;
            }
        }
        ensureNvml();
        if (nvmlReady && nvmlDev && nvmlTemp)
        {
            unsigned temp = 0;
            if (nvmlTemp(nvmlDev, 0, &temp) == 0 && temp > 0 && temp < 130)
                out.gpuTempC = int(temp);
        }
    }
    return out;
}

void shutdownTelemetry()
{
    if (pdhQuery)
    {
        PdhCloseQuery(pdhQuery);
        pdhQuery = nullptr;
        pdhDisk = pdhGpu = nullptr;
        pdhInitDone = pdhPrimed = false;
    }
    if (nvmlReady && nvmlShut)
        nvmlShut();
    if (nvmlDll)
        FreeLibrary(nvmlDll);
    nvmlDll = nullptr;
    nvmlDev = nullptr;
    nvmlShut = nullptr;
    nvmlTemp = nullptr;
    nvmlChecked = nvmlReady = false;
}

