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
    unsigned accent = 0x7c8cff;
    unsigned muted = 0xaeb6c8;
    unsigned rimTop = 0xffffff;
    unsigned rimBottom = 0x94a3b8;
    unsigned cardBg = 0x1e2433;
    unsigned line = 0x384158;
    unsigned violetGlow = 0x7c8cff;
    unsigned cyanGlow = 0x38bdf8;
    float blurStdDev = 20.0f;
    float tintAlpha = 0.40f;
    float refraction = 12.0f;
    float specular = 0.68f;
    float glowStrength = 0.55f;
    float saturation = 1.36f;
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
bool glassShouldUseNoRedirection();

GlassMaterial resolveGlass(const Settings& s, HMONITOR mon = nullptr, RECT screenRect = {});

void glassAttach(HWND h, int radiusPx, const GlassMaterial& mat, GlassShape shape = GlassShape::Rounded);
void glassDetach(HWND h);
void glassSetAnimatedClip(HWND h, RECT clipRectPx, int radiusPx, GlassShape shape = GlassShape::Rounded,
                          bool backdropOnly = false);
void glassClearAnimatedClip(HWND h);
ID2D1DeviceContext* glassBeginDraw(HWND h, int widthPx, int heightPx, int radiusPx, const GlassMaterial& mat,
                                   POINT pointerClient, HMONITOR mon, RECT screenRect,
                                   bool& outUsedGpuSurface, GlassShape shape = GlassShape::Rounded,
                                   const RECT* activeShapeRectPx = nullptr);
void glassEndDraw(HWND h);
void glassReleaseTransient(HWND h);
void glassClearGpuCaches();
bool glassIsAttached(HWND h);
void glassSetOpacity(HWND h, float opacity, int animateMs = 0);
