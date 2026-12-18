#pragma once
#include "base.h"

enum class LayerBand : int
{
    MenuBar = 0,
    Dock = 1,
    CornerPill = 2,
    Notch = 3,
    Panel = 4,
    Preview = 5,
    Overlay = 6
};

enum class VisibilityMode : int
{
    AlwaysOnTop = 0,
    DesktopOnly = 1,
    Intelligent = 2,
    AutoHide = 3,
    ReservedSpace = 4
};

enum class LayerPlacement : int
{
    Hidden = 0,
    Bottom = 1,
    TopmostCollapsed = 2,
    TopmostVisible = 3
};

struct WindowSnapshot
{
    bool sessionLocked = false;
    bool secureDesktop = false;
    bool foregroundIsDesktop = false;
    bool foregroundIsOwn = false;
    bool foregroundIsFullscreen = false;
    bool foregroundOverlapsRect = false;
    bool foregroundIsMaximizedOrSnapped = false;
    bool edgeHovered = false;
    bool interactiveActive = false;
    bool yieldFullscreenSetting = true;
};

LayerPlacement evaluateVisibility(VisibilityMode mode, const WindowSnapshot& snap);

bool isSecureDesktopActive();
bool isDesktopShellWindow(HWND hwnd);
bool isWindowOnCurrentVirtualDesktop(HWND hwnd);
RECT extendedFrameBounds(HWND hwnd);
bool isFullscreenWindowOnMonitor(HWND fg, HMONITOR mon);
WindowSnapshot captureMonitorSnapshot(HMONITOR mon, RECT targetRect, bool edgeHovered, bool interactiveActive,
                                      bool yieldFullscreen);

void layerRegister(HWND h, LayerBand band, HMONITOR mon = nullptr);
void layerUpdateMonitor(HWND h, HMONITOR mon);
void layerUnregister(HWND h);
void layerSetState(HWND h, bool visible, bool bottomBand);
void layerRestack(HMONITOR mon = nullptr);
void layerShutdown();

bool pointInGlassGeometry(POINT ptClient, RECT rectClient, int radiusPx, GlassShape shape);
LRESULT layerHitTest(HWND h, LPARAM lp, int radiusPx, GlassShape shape, const RECT* activeClientRect = nullptr);

