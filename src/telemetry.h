#pragma once
#include "base.h"

struct SystemTelemetry
{
    int cpuPct = 0;
    int ramPct = 0;
    int diskPct = -1;
    int gpuPct = -1;
    int gpuTempC = -1;
    double ramUsedGb = 0.0;
    double ramTotalGb = 0.0;
    double downMbps = 0.0;
    double upMbps = 0.0;
};

SystemTelemetry readTelemetry(bool includeHeavyCounters = true);
void shutdownTelemetry();

