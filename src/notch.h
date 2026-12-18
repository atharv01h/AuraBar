#pragma once
#include "app.h"

enum NotchFeature : int
{
    NotchMedia = 1 << 0,
    NotchPower = 1 << 1,
    NotchOsd = 1 << 2,
    NotchTimer = 1 << 3,
    NotchCalendar = 1 << 4,
    NotchDownloads = 1 << 5,
    NotchPrivacy = 1 << 6,
    NotchDrop = 1 << 7,
    NotchTelemetry = 1 << 8,
    NotchClip = 1 << 9
};

enum class NotchMode
{
    Compact = 0,
    Peek = 1,
    Expanded = 2
};

void syncNotches();
void clearNotches();
void redrawNotches();
void suppressNotches(HWND fg, bool locked);
void notchRefreshPrivacy();

void notchNotifyOsd(const wchar_t* glyph, const wstring& label, int percent = -1, unsigned tint = 0);
void notchNotifyBattery(int percent, bool charging, bool acOnline, bool low, bool critical);
void notchNotifyEvent(const wstring& title, const wstring& subtitle, unsigned accentColor = 0, bool urgent = false);
void notchNotifyDevice(const wstring& title, const wstring& detail);

void notchSetMode(NotchMode mode);
NotchMode notchMode();
HWND primaryNotchHandle();
int notchClearanceHalfDip(HMONITOR mon = nullptr);
void notchShutdownWatchers();
