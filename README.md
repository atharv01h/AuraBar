<div align="center">

<img src="docs/images/logo.png" alt="AuraBar Logo" width="92"/>

# AuraBar — Signature Glass Edition

**A native, lightweight macOS-inspired desktop companion, AuraNotch productivity hub, Control Center, and Spotlight launcher for Windows 11.**

*Created and developed by Atharv Hatwar*

[![Platform](https://img.shields.io/badge/Windows-11%20x64%20(22000%2B)-0078D4?style=flat-square&logo=windows)](KNOWN_LIMITATIONS.md)
[![Language](https://img.shields.io/badge/C%2B%2B20-Win32%20%C2%B7%20D2D%20%C2%B7%20DComp%20%C2%B7%20WinRT-00599C?style=flat-square&logo=cplusplus)](ARCHITECTURE.md)
[![Version](https://img.shields.io/badge/Release-3.0.0-7C3AED?style=flat-square)](CHANGELOG.md)
[![Tests](https://img.shields.io/badge/CTest-24%2F24%20Passing-16A34A?style=flat-square)](docs/ctest.txt)
[![License](https://img.shields.io/badge/License-All%20Rights%20Reserved-52525B?style=flat-square)](LICENSE)

<br/>

<img src="docs/images/menubar.png" alt="AuraBar adaptive translucent top Menu Bar" width="88%"/>

<br/><br/>

<img src="docs/images/dock-dark.png" alt="AuraBar Signature floating dock in Moonstone Dark theme" width="88%"/>

<br/><br/>

<img src="docs/images/dock-light.png" alt="AuraBar Signature floating dock in Frosted Light theme" width="88%"/>

</div>

---

## Overview

**AuraBar** brings macOS-inspired Signature Glass aesthetics, critically-damped **AuraMotion** physics, the interactive **AuraNotch** productivity hub, real-time system controls, and instant local Spotlight search to **Windows 11 x64**—written entirely in pure **C++20 / Win32 / Direct2D / DirectComposition / DirectWrite / WIC / C++/WinRT** with zero Electron, Chromium, or WebView2 runtime overhead.

By default, AuraBar runs safely in **Companion mode** alongside the native Windows taskbar (`Explorer` stays intact and reachable). An opt-in, session-only taskbar auto-hide replacement mode includes an isolated background recovery watchdog and an emergency restore hotkey (`Ctrl+Alt+Shift+R`).

### Highlights

- **Single Native Binary (`2.12 MiB`)**: Zero external runtimes or cloud telemetry. Static CRT linkage with per-user Setup (`Inno Setup`) and `portable.flag` portable ZIP support.
- **AuraGlass & AuraMotion**: Hardware `Windows.UI.Composition` `HostBackdropBrush` + Direct2D `IGeometrySource2DInterop` sculpted Bezier masks (`SculptedNotch`, `SculptedCrown`, `SculptedDock`), 8 glass appearance modes, Aura Diamond emblem, and **0.000% idle CPU** across `Balanced`, `Performance`, and `Premium` glass presets.
- **AuraNotch Hub**: Top-edge interactive notch (`Compact`, `Peek`, 6-tab `Expanded`: SMTC album art & seekable waveform, Focus Pomodoro & Stopwatch, `AuraVault` drag-in/out file shelf, opt-in RAM Clipboard history, live CPU/RAM/Net/GPU telemetry, Alerts & Quick Actions) with fullscreen Gaming Mode pause.
- **Event-Driven Windows Integration**: `RegisterPowerSettingNotification`, Windows WLAN + `Hotspot`/`rasapi32` VPN trigger, `DeviceWatcher` Bluetooth discovery, `IMMDeviceEnumerator` + live mic peak meter, Display HDR/refresh/DDC/CI controls, and `UserNotificationListener` toast capture.
- **App-First Spotlight Search & Command Center**: Offline ranking prioritizing apps ahead of settings/files + seven built-in utilities (`AuraDrop`, `AuraUndo`, `AuraResume`, DPAPI `AuraPocket`, `AuraShield`, `AuraHealth`, `AuraActions`).

---

## Visual Showcase

### AuraNotch, Dock Magnification & Studio

<div align="center">
<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/notch-expanded.png" alt="AuraNotch expanded Media hub" width="100%"/>
      <br/><sub><b>AuraNotch Expanded Hub (Media, Focus, Vault, Clips, System, Alerts)</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/notch-system.png" alt="AuraNotch live System telemetry tab" width="100%"/>
      <br/><sub><b>AuraNotch Live CPU / GPU / RAM / Network Telemetry</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/notch-vault.png" alt="AuraNotch AuraVault drag-in file shelf" width="100%"/>
      <br/><sub><b>AuraVault File Shelf (Non-Destructive Drag &amp; Drop)</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/dock-hover.png" alt="Magnetic dock icon magnification" width="100%"/>
      <br/><sub><b>Magnetic Gaussian Zoom &amp; Recycle Bin Dock Cell</b></sub>
    </td>
  </tr>
</table>
<img src="docs/images/studio-themes.png" alt="Aura Studio with 15 curated themes" width="78%"/>
<br/><sub><b>Aura Studio</b> — Live preview across 15 themes, 8 AuraGlass modes, Menu Bar, and AuraNotch controls</sub>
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
| **AuraGlass & Dock** | Hybrid `Windows.UI.Composition` `HostBackdropBrush` + Direct2D `IGeometrySource2DInterop` Bezier contours (`SculptedDock`, `SculptedCrown`, `SculptedNotch`), 8 glass appearance modes, purple-cyan Fresnel highlights, Aura Diamond emblem, `Cell::Recycle` (`SHQueryRecycleBinW`), `64×64` shell icons, and seamless Light/Dark polarity lock on dark wallpapers. |
| **AuraMotion Physics** | Critically-damped springs (`src/motion.cpp`), pointer-tracking Gaussian magnification (`exp(-d²/1.45)`), clamped hover zoom, damped launch bounce, display-refresh-aware pacing, automatic hide/reveal, and fullscreen Gaming Mode suspension. |
| **AuraNotch & MenuBar** | Top adaptive Menu Bar (Aura Diamond mark, foreground app shortcuts, charger symbol, quick indicators) integrated with `AuraNotch` (`Compact`, `Peek`, and 6-tab `Expanded`: SMTC artwork accent/waveform/seek, Focus Pomodoro & Stopwatch, `AuraVault` file shelf, opt-in RAM Clipboard history, `System` CPU/GPU/NVML/RAM/Net/Disk telemetry, and `Alerts` + Quick Actions). |
| **Battery Monitor** | Event-driven via `RegisterPowerSettingNotification`, `CallNtPowerInformation(SystemBatteryState)`, and battery IOCTLs: charging lightning-bolt gauge + pulse, distinct AC-idle badge, critical red / low+saver amber indicators, desktop no-battery fallback, wattage, Wh capacity & cycle health, Windows power modes, and Energy Saver control. |
| **Control Center** | `SculptedCrown` glass layout with green `Connected` badges, gradient sliders, live throughput footer, **Wi-Fi** (`Hotspot`, `rasapi32` VPN trigger, WPA2/WPA3 join), **Bluetooth** (`DeviceWatcher` discovery + battery %), **Display** (WMI + DDC/CI brightness, DisplayConfig **HDR**, **Refresh Rate**, High Contrast, warm gamma filter), **Audio** (`Apps`/`Outputs`/`Inputs`, live 16-segment Mic peak meter, `Win+Ctrl+V` handoff), **Focus**, **Airplane**, and **SMTC Media**. |
| **Notification Center** | Real Windows toast capture via `UserNotificationListener` grouped by application with app icons, timestamps, individual/group/clear-all dismissal, DND filtering, Calendar focus summary strip, stopwatch/timer, and preserved `Win+N` fallback. |
| **Spotlight Search** | Strict tiering: **1. Exact app matches → 2. Relevant apps → 3. Frequent apps → 4. Settings & commands → 5. Indexed files & folders → 6. Local HTML/URL shortcuts**. Includes recent query chips, `Tab`/`Shift+Tab` category cycling, instant math (`=(18+7)*4`), unit conversions (`5 km to mi`), `%ENV%` expansion, and explicitly confirmed `cmd` / `ps` triggers. |
| **Command Center** | **AuraDrop** (checksums, bounded ZIP archive/extract, WIC image conversion, WARP image-only PDF merge/split/extract, offline QR export), **AuraUndo** (session rollback), **AuraResume** (window workspace snapshots), **AuraPocket** (Windows DPAPI account-encrypted shelf), **AuraShield** (mic/IPv4/Windows Security snapshot), **AuraHealth**, and **AuraActions**. |

---

## Performance Benchmarks

Measured on **Windows 11 Home x64 (Build 26300), Ryzen 5 4600H, GTX 1650, 8 GB RAM, 177 catalog apps** ([PERFORMANCE.md](PERFORMANCE.md)):

| Profile | Normal Tree Working Set (`scripts/normal.ps1`) | Isolated Private WS (`scripts/measure.ps1`) | 5s Idle CPU (Isolated / Normal) | Warm Search Median | Idle GPU Memory |
|---|---:|---:|---:|---:|---:|
| **Efficiency (`lite`)** | `58,504 KiB` (`57.1 MiB`) | `6,628 KiB` (`6.5 MiB`) | `0.312%` / `0.313%` | `17.319 ms` | `225 KB` ded. / `20 KB` shr. |
| **Performance** | `—` | `13,740 KiB` (`13.4 MiB`) | `0.000%` | `19.274 ms` | `—` (`--benchmark-perf`) |
| **Balanced** *(Default)* | `95,652 KiB` (`93.4 MiB`) | `13,776 KiB` (`13.5 MiB`) | `0.000%` / `0.000%` | `17.345 ms` | `8.69 MiB` ded. / `5.00 MiB` shr. |
| **Premium** | `77,968 KiB` (`76.1 MiB`) | `13,596 KiB` (`13.3 MiB`) | `0.000%` / `0.000%` | `19.608 ms` | `13.20 MiB` ded. / `5.01 MiB` shr. |

*Note: Isolated private WS (`6.5–13.5 MiB`), startup latency (`213–247 ms`), warm search (`17.3–19.6 ms`), and idle glass CPU (`0.000%`) meet target budgets, while live desktop total WS (`57.1–93.4 MiB` across Dock + Notch + MenuBar + shell caches) exceeds the aspirational `30 MiB` combined target. See [PERFORMANCE.md](PERFORMANCE.md) for all raw numbers including active widget telemetry (`1.558%`).*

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
# Clean x64 Release build + 24 CTest regression tests
.\scripts\build.cmd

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
| [CHANGELOG.md](CHANGELOG.md) | Version history (`0.1.0` → `2.0.0` → `2.1.0` → `2.2.0` → `3.0.0`) |
| [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md) | Third-party attributions & licenses (`zlib`, `QR-Code-generator`, `Inno Setup`, Windows SDK) |
| [LICENSE](LICENSE) | Copyright & preview licensing terms (`Created by Atharv Hatwar`) |
