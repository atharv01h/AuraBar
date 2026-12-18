#pragma once
#include "base.h"
#include <array>

struct ID2D1DeviceContext;

enum class GlassMode
{
    Clear = 0,
    Frosted = 1,
    Dark = 2,
    Light = 3,
    Adaptive = 4,
    Tinted = 5,
    Performance = 6,
    Transparent = 7
};

struct GlassMaterial
{
    GlassMode mode = GlassMode::Adaptive;
    unsigned bg = 0x101319;
    unsigned end = 0x202432;
    unsigned fg = 0xf5f7ff;
    unsigned accent = 0xb1baff;
    unsigned muted = 0xaeb6c8;
    unsigned rimTop = 0xffffff;
    unsigned rimBottom = 0x8ea4d2;
    unsigned cardBg = 0x1e2433;
    unsigned line = 0x384158;
    unsigned violetGlow = 0x8b5cf6;
    unsigned cyanGlow = 0x22d3ee;
    float blurStdDev = 16.0f;
    float tintAlpha = 0.48f;
    float refraction = 14.0f;
    float specular = 0.65f;
    float glowStrength = 0.82f;
    float saturation = 1.32f;
    bool liveHostBackdrop = true;
    bool darkInk = false;
    bool textHalo = false;
};

struct WallpaperRegion
{
    HMONITOR mon = nullptr;
    RECT monRect{};
    unsigned dominantColor = 0x182234;
    double avgLuminance = 0.22;
    std::array<unsigned, 192 * 108> pixels{};
    FILETIME stamp{};
    wstring path;
    bool valid = false;
};

const WallpaperRegion* wallpaperForMonitor(HMONITOR mon);
double wallpaperLuminanceAt(HMONITOR mon, RECT screenRect, unsigned* outAvgColor = nullptr);
void invalidateWallpapers();

bool glassInitThread();
void glassShutdownThread();
bool glassAvailable();

GlassMaterial resolveGlass(const Settings& s, HMONITOR mon = nullptr, RECT screenRect = {});

void glassAttach(HWND h, int radiusPx, const GlassMaterial& mat, GlassShape shape = GlassShape::Rounded);
void glassDetach(HWND h);
ID2D1DeviceContext* glassBeginDraw(HWND h, int widthPx, int heightPx, int radiusPx, const GlassMaterial& mat,
                                   POINT pointerClient, HMONITOR mon, RECT screenRect,
                                   bool& outUsedGpuSurface, GlassShape shape = GlassShape::Rounded);
void glassEndDraw(HWND h);
void glassReleaseTransient(HWND h);
void glassClearGpuCaches();
bool glassIsAttached(HWND h);
void glassSetOpacity(HWND h, float opacity, int animateMs = 0);
