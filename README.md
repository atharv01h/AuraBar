<div align="center">

<img src="docs/images/logo.png" alt="AuraBar Logo" width="92"/>

# AuraBar

**A native, ultra-lightweight macOS-inspired desktop companion, Spotlight launcher, Control Center, and productivity dock for Windows 11.**

*Created and developed by Atharv Hatwar*

[![Platform](https://img.shields.io/badge/Windows-11%20x64%20(22000%2B)-0078D4?style=flat-square&logo=windows)](KNOWN_LIMITATIONS.md)
[![Language](https://img.shields.io/badge/C%2B%2B20-Win32%20%C2%B7%20Direct2D%20%C2%B7%20WinRT-00599C?style=flat-square&logo=cplusplus)](ARCHITECTURE.md)
[![Version](https://img.shields.io/badge/Release-2.2.0-7C3AED?style=flat-square)](CHANGELOG.md)
[![Tests](https://img.shields.io/badge/CTest-20%2F20%20Passing-16A34A?style=flat-square)](docs/ctest.txt)
[![License](https://img.shields.io/badge/License-All%20Rights%20Reserved-52525B?style=flat-square)](LICENSE)

<br/>

<img src="docs/images/dock-dark.png" alt="AuraBar floating dock in Moonstone Dark theme" width="88%"/>

<br/><br/>

<img src="docs/images/dock-light.png" alt="AuraBar floating dock in Frosted Light theme" width="88%"/>

</div>

---

## Overview

**AuraBar** brings macOS-inspired visual polish, responsive spring physics, event-driven system controls, and instant local Spotlight search to **Windows 11 x64**—written entirely in pure **C++20 / Win32 / Direct2D / DirectWrite / WIC / C++/WinRT** with zero Electron, Chromium, or WebView2 runtime overhead.

By default, AuraBar runs safely in **Companion mode** alongside the native Windows taskbar (`Explorer` stays intact and reachable). An opt-in, session-only taskbar auto-hide replacement mode includes an isolated background recovery watchdog and an emergency restore hotkey (`Ctrl+Alt+Shift+R`).

### Highlights

- **Single Native Binary (`1.79 MiB`)**: No external frameworks, runtimes, or background telemetry. Static CRT linkage with per-user Setup (`Inno Setup`) and `portable.flag` portable ZIP support.
- **Extreme Efficiency**: **0.000% idle CPU** across `Ultra Lightweight` (`27.1 MiB` working set), `Balanced` (`37.6 MiB`), and `Ultra Premium` (`50.4 MiB`), lazy panel initialization, and automatic visual throttling when Battery Saver turns on.
- **Event-Driven Windows Integration**: Subscribes cleanly to `RegisterPowerSettingNotification`, Windows WLAN, `DeviceWatcher` Bluetooth discovery, `IMMDeviceEnumerator` audio endpoints, `UserNotificationListener` toasts, SMTC playback, and WMI/DDC/CI brightness.
- **App-First Spotlight Search**: Strict ranking prioritizes exact & relevant installed applications ahead of Windows settings, commands, and local indexed files—completely offline.
- **Built-In Command Center**: Seven fast local utilities (`AuraDrop`, `AuraUndo`, `AuraResume`, DPAPI-encrypted `AuraPocket`, `AuraShield`, `AuraHealth`, `AuraActions`) built right into the bar.

---

## Visual Showcase

### Dock, Magnetic Magnification & Themes

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/dock-hover.png" alt="Magnetic dock icon magnification" width="100%"/>
      <br/><sub><b>Magnetic Gaussian Hover Zoom &amp; Launch Bounce</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/media-island.png" alt="Status and Media Island" width="60%"/>
      <br/><sub><b>Compact Status &amp; Media Island</b></sub>
    </td>
  </tr>
</table>
<img src="docs/images/studio-themes.png" alt="Aura Studio with 15 curated themes" width="78%"/>
<br/><sub><b>Aura Studio</b> — Live preview across 15 curated light, dark, and wallpaper-adaptive themes</sub>
</div>

---

### Redesigned Control Center, Battery Monitor & Live Connectivity

<div align="center">
<table>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/control-center.png" alt="AuraBar Control Center Home" width="100%"/>
      <br/><sub><b>Control Center</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/battery-popover.png" alt="Real-time Battery & Power Popover" width="100%"/>
      <br/><sub><b>Battery &amp; Power Health Popover</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/bluetooth-panel.png" alt="Live Bluetooth Paired and Nearby Discovery" width="100%"/>
      <br/><sub><b>Bluetooth Paired &amp; Nearby Discovery</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/display-panel.png" alt="Display brightness and Windows theme switch" width="100%"/>
      <br/><sub><b>Display, Theme &amp; Night Light</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/mixer-panel.png" alt="Audio output, input and session mixer" width="100%"/>
      <br/><sub><b>Volume Mixer &amp; Audio Devices</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/inbox-panel.png" alt="Notification Inbox" width="100%"/>
      <br/><sub><b>Notification Inbox</b></sub>
    </td>
  </tr>
</table>
</div>

---

### Spotlight Search, Aura Start & Calendar

<div align="center">
<table>
  <tr>
    <td align="center" width="36%">
      <img src="docs/images/search-spotlight.png" alt="AuraBar Spotlight Search" width="100%"/>
      <br/><sub><b>Spotlight App-First Search</b></sub>
    </td>
    <td align="center" width="36%">
      <img src="docs/images/start-menu.png" alt="Aura Start Pinned Launcher" width="100%"/>
      <br/><sub><b>Aura Start Launcher</b></sub>
    </td>
    <td align="center" width="28%">
      <img src="docs/images/calendar-panel.png" alt="Monthly Calendar Popover" width="100%"/>
      <br/><sub><b>Calendar &amp; Timers</b></sub>
    </td>
  </tr>
</table>
</div>

---

## Core Capabilities

| Area | Details |
|---|---|
| **Floating Dock & Glass** | Smooth `DWMWA_WINDOW_CORNER_PREFERENCE` / region-clipped pill edges (zero backdrop corner bleed), deferred `24×24` adaptive wallpaper blur, subtle specular glass sheen, `64×64` shell icons cached in WIC→Direct2D, active DWM window preview thumbnails, and seamless Light/Dark mode transitions. |
| **Dock Physics** | Continuous pointer-tracking Gaussian magnification (`exp(-d²/1.45)`), clamped to prevent icon clipping, damped 2-bounce launch animation, display-refresh-aware pacing, automatic hide/reveal, and auto-reduced effects on Battery Saver. |
| **Battery Monitor** | Event-driven via `RegisterPowerSettingNotification`, `CallNtPowerInformation(SystemBatteryState)`, and battery IOCTLs: charging lightning-bolt gauge + pulse, distinct AC-idle badge, critical red / low+saver amber indicators, desktop no-battery fallback, wattage, Wh capacity & cycle health, Windows power modes, and Energy Saver control. |
| **Control Center** | Editable 1–9 tile grid. In-panel **Wi-Fi** (WPA2/WPA3 XML join, saved profiles, signal/forget), **Bluetooth** (paired Classic+BLE resolution + non-blocking live `DeviceWatcher` nearby discovery, unpair, battery %, radio toggle, `Win+K` Audio/Cast link), **Display** (WMI + DDC/CI brightness, live Windows/AuraBar theme sync, Night Light status), **Audio** (`Apps`/`Outputs`/`Inputs` enumeration + `Win+Ctrl+V` routing handoff), **Focus** modes, **Airplane**, and **SMTC Media** controls. |
| **Notification Center** | Real Windows toast capture via `UserNotificationListener` grouped by application with app icons, timestamps, individual/group/clear-all dismissal, DND filtering, Calendar focus summary strip, stopwatch/timer, and preserved `Win+N` fallback. |
| **Spotlight Search** | Strict tiering: **1. Exact app matches → 2. Relevant apps → 3. Frequent apps → 4. Settings & commands → 5. Indexed files & folders → 6. Local HTML/URL shortcuts**. Includes recent query chips, `Tab`/`Shift+Tab` category cycling, instant math (`=(18+7)*4`), unit conversions (`5 km to mi`), `%ENV%` expansion, and explicitly confirmed `cmd` / `ps` triggers. |
| **Command Center** | **AuraDrop** (checksums, bounded ZIP archive/extract, WIC image conversion, WARP image-only PDF merge/split/extract, offline QR export), **AuraUndo** (session rollback), **AuraResume** (window workspace snapshots), **AuraPocket** (Windows DPAPI account-encrypted shelf), **AuraShield** (mic/IPv4/Windows Security snapshot), **AuraHealth**, and **AuraActions**. |

---

## Performance Benchmarks

Measured on **Windows 11 Home x64 (Build 26300), Ryzen 5 4600H, 8 GB RAM, 177 catalog apps** ([PERFORMANCE.md](PERFORMANCE.md)):

| Profile | Normal Tree Working Set (`scripts/normal.ps1`) | Private Commit | 5s Idle CPU (1 Core) | Warm Search Median (`scripts/measure.ps1`) | Idle GPU Memory |
|---|---:|---:|---:|---:|---:|
| **Ultra Lightweight** | `27,744 KiB` (`27.1 MiB`) | `6,772 KiB` | `0.000%` | `21.244 ms` | `0 B` (software GDI) |
| **Balanced** *(Default)* | `38,496 KiB` (`37.6 MiB`) | `10,696 KiB` | `0.000%` | `22.771 ms` | `0 B` dedicated / shared |
| **Ultra Premium** | `51,648 KiB` (`50.4 MiB`) | `17,776 KiB` | `0.000%` | `23.960 ms` | `1.57 MiB` ded. / `2.71 MiB` shr. |

*See [PERFORMANCE.md](PERFORMANCE.md) for complete BEFORE vs AFTER metrics across startup latency, hover lift telemetry, handle counts, and widget sampling (`0.312%` single-core CPU with all live status widgets active).*

---

## Quick Start & Recovery

### Installation

1. **Per-User Installer**: Run `AuraBar-Setup-x64.exe` from releases under your normal Windows user account (installs per-user under `%LOCALAPPDATA%` without requiring elevation).
2. **Portable Mode**: Extract `AuraBar-Portable-x64.zip` to a writable local folder. Keep `portable.flag` beside `AuraBar.exe` to store `settings.json` and DPAPI `workspace.dat` in `Data\`.
3. **Upgrading from 0.1.0 / 2.0.0 / 2.1.0**: Exit the running instance from its tray icon first, back up `settings.json` / `Data\`, then upgrade in place. Schema 3 preserves existing v1/v2 pins and settings while disabling elevated shell commands by default.

> **Important Note on SmartScreen:** Release executables and Setup are currently unsigned previews. Verify `SHA256SUMS.txt` hashes locally before running; do not weaken Windows security policies.

### Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+Alt+Space` | Open Aura Spotlight Search |
| `Ctrl+1` … `Ctrl+9` | Switch Search category filter (`All` through `Web`) |
| `Tab` / `Shift+Tab` | Cycle Search category filters inside Search |
| `Ctrl+Alt+P` | Open AuraPocket DPAPI shelf |
| `Ctrl+Alt+Shift+R` | Emergency restore Windows taskbar |
| `Win+Ctrl+V` / `Win+K` / `Win+N` / `Win+V` | Explicit Windows Sound Output / Audio Cast / Notifications / Clipboard History handoffs |

### Safe Taskbar Recovery

If you opt into **Enable replacement for this session** from the tray menu and AuraBar closes unexpectedly or hangs:
- Press **`Ctrl+Alt+Shift+R`**, right-click the gear icon → **Restore Windows taskbar**, or run:
  ```powershell
  .\AuraBar.exe --restore
  ```
- Or restore manually via **Win+I → Personalization → Taskbar → Taskbar behaviors → Automatically hide the taskbar**. Explorer and all native Windows shortcuts remain untouched.

---

## Building from Source

### Prerequisites

- **Windows 11 x64** (`SDK 10.0.22000+` with `C++/WinRT` headers)
- **Visual Studio 2022 / Build Tools** (`MSVC C++20`, `Ninja`, `CMake`)
- **Inno Setup 6** *(optional, for `scripts/package.ps1`)*

### Build, Test & Package

```powershell
# Clean x64 Release build (51–62 Ninja steps, 0 warnings) + 20 CTest regression tests
.\scripts\clean-release.cmd

# Measure live desktop resource usage across all 5 presets
.\scripts\normal.ps1

# Run isolated BEFORE/AFTER UI micro-benchmarks + GPU counters
.\scripts\measure.ps1

# Build Setup EXE, Portable ZIP, Source ZIP, and SHA256SUMS.txt
.\scripts\package.ps1

# Independently verify all 4 SHA-256 digests and every archive entry
.\scripts\verify.ps1

# Run clean-profile Portable, Install, Reinstall & Uninstall smoke tests
.\scripts\smoke.ps1
```

---

## Architecture & Documentation

| Document | Purpose |
|---|---|
| [ARCHITECTURE.md](ARCHITECTURE.md) | Translation-unit ownership (`src/`), thread/COM boundaries, Direct2D rendering, and watcher lifecycle |
| [PERFORMANCE.md](PERFORMANCE.md) | Live `normal.ps1` and isolated `measure.ps1` BEFORE/AFTER benchmark tables and raw logs |
| [KNOWN_LIMITATIONS.md](KNOWN_LIMITATIONS.md) | Documented Windows API restrictions (e.g., `IPolicyConfig` audio routing handoff, custom power plans, hardware/VM gates) |
| [SECURITY.md](SECURITY.md) | Threat model, local-only search guarantees, DPAPI shelf protection, and command confirmation gates |
| [docs/TESTING.md](docs/TESTING.md) | CTest suite (`docs/ctest.txt`), UI screenshot checks, and pending physical lab test matrix |
| [CHANGELOG.md](CHANGELOG.md) | Version history (`0.1.0` → `2.0.0` → `2.1.0` → `2.2.0`) |
| [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md) | Third-party attributions & licenses (`zlib`, `QR-Code-generator`, `Inno Setup`, Windows SDK) |
| [LICENSE](LICENSE) | Copyright & preview licensing terms (`Created by Atharv Hatwar`) |
