#include "motion.h"

namespace motion
{
Clock::Clock()
{
    QueryPerformanceFrequency(&freq_);
    reset();
}

void Clock::reset()
{
    QueryPerformanceCounter(&prev_);
    primed_ = true;
}

double Clock::tick()
{
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (!primed_ || freq_.QuadPart <= 0)
    {
        prev_ = now;
        primed_ = true;
        return 1.0 / 60.0;
    }
    double dt = double(now.QuadPart - prev_.QuadPart) / double(freq_.QuadPart);
    prev_ = now;
    return std::clamp(dt, 0.001, 0.033);
}

UINT displayIntervalMs(HWND h, int profile)
{
    if (profile <= 0)
        return 33;
    if (profile == 1)
        return 16;
    HMONITOR mon = h ? MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST) : nullptr;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    const wchar_t* dev = (mon && GetMonitorInfoW(mon, &mi)) ? mi.szDevice : nullptr;
    if (EnumDisplaySettingsW(dev, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency >= 60)
    {
        DWORD maxHz = profile >= 3 ? 240u : 144u;
        DWORD hz = std::min<DWORD>(maxHz, dm.dmDisplayFrequency);
        return UINT(std::clamp(int(std::floor(1000.0 / double(hz))), 4, 16));
    }
    return 16;
}

void springParams(int stiffnessSetting, int motionMs, int easing, double& outStiffness, double& outDamping)
{
    double speedScale = 160.0 / std::max(70.0, double(motionMs));
    double baseK = (180.0 + std::clamp(stiffnessSetting, 10, 100) * 3.8) * speedScale;
    outStiffness = std::clamp(baseK, 90.0, 950.0);
    double zeta = easing ? 0.78 : 1.02; // 0.78 = snappy liquid spring, 1.02 = critically damped glide
    outDamping = 2.0 * zeta * std::sqrt(outStiffness);
}
} // namespace motion

