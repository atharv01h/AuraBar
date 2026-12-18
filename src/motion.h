#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>

namespace motion
{
struct Spring
{
    double value = 0.0;
    double target = 0.0;
    double velocity = 0.0;
    double stiffness = 280.0;
    double damping = 24.0;
    double mass = 1.0;

    void snap(double v)
    {
        value = target = v;
        velocity = 0.0;
    }

    void setTarget(double t, double impulse = 0.0)
    {
        target = t;
        velocity += impulse;
    }

    // Sub-stepped semi-implicit Euler integration preserves stability across 60-240 Hz steps.
    bool step(double dt)
    {
        if (settled())
        {
            value = target;
            velocity = 0.0;
            return false;
        }
        dt = std::clamp(dt, 0.0005, 0.033);
        constexpr int substeps = 4;
        double h = dt / substeps;
        double invM = 1.0 / std::max(0.1, mass);
        for (int i = 0; i < substeps; ++i)
        {
            double force = (target - value) * stiffness - velocity * damping;
            velocity += force * invM * h;
            value += velocity * h;
        }
        if (settled())
        {
            value = target;
            velocity = 0.0;
            return false;
        }
        return true;
    }

    bool settled() const
    {
        return std::abs(target - value) < 0.002 && std::abs(velocity) < 0.02;
    }
};

struct SpringRect
{
    Spring x, y, w, h, radius;

    void snap(double left, double top, double width, double height, double r)
    {
        x.snap(left);
        y.snap(top);
        w.snap(width);
        h.snap(height);
        radius.snap(r);
    }

    void setTarget(double left, double top, double width, double height, double r, double stiffness = 320.0,
                   double damping = 26.0)
    {
        for (auto* s : {&x, &y, &w, &h, &radius})
        {
            s->stiffness = stiffness;
            s->damping = damping;
        }
        x.target = left;
        y.target = top;
        w.target = width;
        h.target = height;
        radius.target = r;
    }

    bool step(double dt)
    {
        bool a = x.step(dt);
        bool b = y.step(dt);
        bool c = w.step(dt);
        bool d = h.step(dt);
        bool e = radius.step(dt);
        return a || b || c || d || e;
    }

    bool settled() const
    {
        return x.settled() && y.settled() && w.settled() && h.settled() && radius.settled();
    }

    RECT rect() const
    {
        return {LONG(std::lround(x.value)), LONG(std::lround(y.value)),
                LONG(std::lround(x.value + w.value)), LONG(std::lround(y.value + h.value))};
    }
};

class Clock
{
  public:
    Clock();
    double tick();
    void reset();

  private:
    LARGE_INTEGER freq_{};
    LARGE_INTEGER prev_{};
    bool primed_ = false;
};

inline double easeOutCubic(double t)
{
    t = std::clamp(t, 0.0, 1.0);
    double inv = 1.0 - t;
    return 1.0 - inv * inv * inv;
}

inline double easeOutBack(double t, double overshoot = 1.15)
{
    t = std::clamp(t, 0.0, 1.0) - 1.0;
    return 1.0 + (overshoot + 1.0) * t * t * t + overshoot * t * t;
}

inline double stagger(int index, double elapsedSec, double stepSec = 0.032, double durationSec = 0.22)
{
    double local = (elapsedSec - index * stepSec) / std::max(0.05, durationSec);
    return easeOutCubic(local);
}

UINT displayIntervalMs(HWND h = nullptr, int profile = 2);
void springParams(int stiffnessSetting, int motionMs, int easing, double& outStiffness, double& outDamping);
} // namespace motion

