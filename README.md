<div align="center">

<img src="docs/images/logo.png" alt="AuraBar Logo" width="92"/>

# AuraBar — Signature Glass Edition

**A native, lightweight macOS-inspired desktop companion, AuraNotch productivity hub, Control Center, and Spotlight launcher for Windows 11.**

*Created and developed by Atharv Hatwar*

[![Platform](https://img.shields.io/badge/Windows-11%20x64%20(22000%2B)-0078D4?style=flat-square&logo=windows)](KNOWN_LIMITATIONS.md)
[![Language](https://img.shields.io/badge/C%2B%2B20-Win32%20%C2%B7%20D2D%20%C2%B7%20DComp%20%C2%B7%20WinRT-00599C?style=flat-square&logo=cplusplus)](ARCHITECTURE.md)
[![Version](https://img.shields.io/badge/Release-3.0.0-7C3AED?style=flat-square)](CHANGELOG.md)
[![Tests](https://img.shields.io/badge/CTest-26%2F26%20Passing-16A34A?style=flat-square)](docs/ctest.txt)
[![License](https://img.shields.io/badge/License-All%20Rights%20Reserved-52525B?style=flat-square)](LICENSE)

<br/>

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/desktop-dark.png" alt="AuraBar Full Desktop in Moonstone Dark theme" width="100%"/>
      <br/><sub><b>Moonstone Dark Desktop — MenuBar, Compact AuraNotch &amp; AuraDock</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/desktop-light.png" alt="AuraBar Full Desktop in Frosted Light theme" width="100%"/>
      <br/><sub><b>Frosted Light Desktop — Adaptive Luminance Glass &amp; Active App Menu</b></sub>
    </td>
  </tr>
</table>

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

- **Single Native Binary (`2.15 MiB`)**: Zero external runtimes or cloud telemetry. Static CRT linkage with per-user Setup (`Inno Setup`) and `portable.flag` portable ZIP support.
- **AuraGlass, LayerManager & AuraMotion**: Hardware `Windows.UI.Composition` `HostBackdropBrush` + Direct2D `ID2D1DeviceContext` (`WS_EX_NOREDIRECTIONBITMAP`) without wallpaper paint-over, explicit Z-order band stacking (`MenuBar < Dock < CornerPill < Notch < Panel < Preview < Overlay`), five visibility policies (`AlwaysOnTop`, `DesktopOnly`, `Intelligent`, `AutoHide`, `ReservedSpace`), tangent-continuous `SculptedNotch` geometry, 8 appearance modes, Aura Diamond emblem, and **0.000% settled idle CPU** across `Balanced` and `Ultra Premium`.
- **AuraNotch Hub**: Top-edge interactive notch (`Compact`, `Peek`, 6-tab `Expanded`: SMTC album art & seekable waveform, Focus Pomodoro & Stopwatch, `AuraVault` drag-in/out file shelf, opt-in RAM Clipboard history, live CPU/RAM/Net/GPU telemetry, Alerts & Quick Actions) with fullscreen Gaming Mode pause.
- **Event-Driven Windows Integration**: `RegisterPowerSettingNotification`, Windows WLAN + `Hotspot`/`rasapi32` VPN trigger, `DeviceWatcher` Bluetooth discovery, `IMMDeviceEnumerator` + live mic peak meter, Display HDR/refresh/DDC/CI controls, and `UserNotificationListener` toast capture.
- **App-First Spotlight Search & Command Center**: Offline ranking prioritizing apps ahead of settings/files + seven built-in utilities (`AuraDrop`, `AuraUndo`, `AuraResume`, DPAPI `AuraPocket`, `AuraShield`, `AuraHealth`, `AuraActions`).

---

## Visual Showcase

### AuraDock Interactions & Context Menu

<div align="center">
<table>
  <tr>
    <td align="center" width="66%">
      <img src="docs/images/dock-hover.png" alt="Magnetic dock icon magnification and floating tooltip pill" width="100%"/>
      <br/><sub><b>Continuous Cursor Magnification &amp; Floating Tooltip Pill</b></sub>
    </td>
    <td align="center" width="34%">
      <img src="docs/images/dock-menu.png" alt="AuraDock right-click context menu and taskbar recovery" width="100%"/>
      <br/><sub><b>Dock Context Menu &amp; Safe Recovery</b></sub>
    </td>
  </tr>
</table>
</div>

### AuraNotch Interactive Productivity Hub

<div align="center">
<img src="docs/images/notch-compact.png" alt="AuraNotch compact 28 DIP SculptedNotch integrated into Menu Bar" width="52%"/>
<br/><sub><b>Compact AuraNotch — Tangent-Continuous 28 DIP MenuBar Cutout</b></sub>
<br/><br/>
<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/notch-expanded.png" alt="AuraNotch expanded Media hub" width="100%"/>
      <br/><sub><b>Media Controls, Progress &amp; Quick Charge Pill</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/notch-focus.png" alt="AuraNotch Focus Pomodoro timer and Stopwatch" width="100%"/>
      <br/><sub><b>Focus Pomodoro Timer &amp; Precision Stopwatch</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/notch-vault.png" alt="AuraNotch AuraVault drag-in file shelf" width="100%"/>
      <br/><sub><b>AuraVault File Shelf (Non-Destructive Drag &amp; Drop)</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/notch-clips.png" alt="AuraNotch opt-in Clipboard history" width="100%"/>
      <br/><sub><b>Opt-In RAM Clipboard History</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="docs/images/notch-system.png" alt="AuraNotch live System telemetry tab" width="100%"/>
      <br/><sub><b>Live CPU / GPU / RAM / Network Telemetry</b></sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/images/notch-alerts.png" alt="AuraNotch Alerts and Quick Actions" width="100%"/>
      <br/><sub><b>Alerts Inbox &amp; Instant Quick Actions</b></sub>
    </td>
  </tr>
</table>
</div>

---

### Control Center, Power & Live Connectivity

<div align="center">
<table>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/control-center.png" alt="AuraBar Control Center in Moonstone Dark" width="100%"/>
      <br/><sub><b>Control Center (Dark)</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/control-center-light.png" alt="AuraBar Control Center in Frosted Light" width="100%"/>
      <br/><sub><b>Control Center (Light)</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/battery-popover.png" alt="Real-time Battery & Power Popover" width="100%"/>
      <br/><sub><b>Battery &amp; Power Health</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/wifi-panel.png" alt="Wi-Fi, Mobile Hotspot and VPN panel" width="100%"/>
      <br/><sub><b>Wi-Fi, Hotspot &amp; VPN</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/bluetooth-panel.png" alt="Live Bluetooth Paired and Nearby Discovery" width="100%"/>
      <br/><sub><b>Bluetooth Devices &amp; Battery</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/display-panel.png" alt="Display brightness, HDR, refresh rate and Windows theme" width="100%"/>
      <br/><sub><b>Display, HDR &amp; Night Light</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/mixer-panel.png" alt="Audio output, input and session mixer" width="100%"/>
      <br/><sub><b>Volume Mixer &amp; Mic Peak</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/inbox-panel.png" alt="Notification Inbox" width="100%"/>
      <br/><sub><b>Notification Inbox</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/calendar-panel.png" alt="Monthly Calendar Popover" width="100%"/>
      <br/><sub><b>Calendar &amp; Timers</b></sub>
    </td>
  </tr>
</table>
</div>

---

### Spotlight Search & Aura Start

<div align="center">
<table>
  <tr>
    <td align="center" width="34%">
      <img src="docs/images/search-spotlight.png" alt="AuraBar Spotlight Search in Moonstone Dark" width="100%"/>
      <br/><sub><b>Spotlight Search (Dark)</b></sub>
    </td>
    <td align="center" width="34%">
      <img src="docs/images/search-light.png" alt="AuraBar Spotlight Search in Frosted Light" width="100%"/>
      <br/><sub><b>Spotlight Search (Light)</b></sub>
    </td>
    <td align="center" width="32%">
      <img src="docs/images/start-menu.png" alt="Aura Start Pinned Launcher" width="100%"/>
      <br/><sub><b>Aura Start Launcher</b></sub>
    </td>
  </tr>
</table>
</div>

---

### Aura Studio

<div align="center">
<table>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/studio-dark.png" alt="Aura Studio Themes in Moonstone Dark" width="100%"/>
      <br/><sub><b>15 Curated Themes (Dark)</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/studio-themes.png" alt="Aura Studio Themes in Frosted Light" width="100%"/>
      <br/><sub><b>Frosted Light Appearance</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/studio-glass.png" alt="Aura Studio Liquid Glass Controls" width="100%"/>
      <br/><sub><b>Liquid Glass Engine Controls</b></sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/images/studio-notch.png" alt="Aura Studio AuraNotch settings and capability chips" width="100%"/>
      <br/><sub><b>AuraNotch Visibility &amp; Modules</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/studio-menubar.png" alt="Aura Studio Menu Bar preferences" width="100%"/>
      <br/><sub><b>Adaptive Menu Bar Settings</b></sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/images/studio-about.png" alt="Aura Studio About 3.0 Signature Glass Edition" width="100%"/>
      <br/><sub><b>About &amp; Emergency Recovery</b></sub>
    </td>
  </tr>
</table>
</div>

---

## Core Capabilities

| Area | Details |
|---|---|
| **AuraGlass & Dock** | Hybrid `Windows.UI.Composition` `HostBackdropBrush` + Direct2D `ID2D1DeviceContext` (`WS_EX_NOREDIRECTIONBITMAP`), floating glass capsule with `24 DIP` transparent zoom headroom (`backdropOnly` clip), upward baseline-aligned magnification (`1.0x–1.56x`), 8 glass appearance modes, Aura Diamond emblem, `Cell::Recycle` (`SHQueryRecycleBinW`), `64×64` bounded shell icons, and seamless Light/Dark polarity adaptation. |
| **LayerManager & Physics** | Atomic `DeferWindowPos` band hierarchy (`MenuBar < Dock < CornerPill < Notch < Panel < Preview < Overlay`), five visibility modes (`AlwaysOnTop`, `DesktopOnly`, `Intelligent`, `AutoHide`, `ReservedSpace`), `IVirtualDesktopManager` & `OpenInputDesktop` guards, critically-damped `Spring`/`SpringRect` motion (`src/motion.cpp`), fixed-host 120 FPS animation, and fullscreen Gaming Mode suppression. |
| **AuraNotch & MenuBar** | Top adaptive `28 DIP` Menu Bar integrated with `AuraNotch` (`Compact`, `Peek`, and 6-tab `Expanded`: SMTC artwork accent/waveform/seek, Focus Pomodoro & Stopwatch, `IDropTarget` `AuraVault` file shelf, opt-in RAM Clipboard history, `System` CPU/GPU/NVML/RAM/Net/Disk telemetry, and `Alerts` + Quick Actions). |
| **Battery Monitor** | Event-driven via `RegisterPowerSettingNotification`, `CallNtPowerInformation(SystemBatteryState)`, and battery IOCTLs: charging lightning-bolt gauge + pulse, distinct AC-idle badge, critical red / low+saver amber indicators, desktop no-battery fallback, wattage, Wh capacity & cycle health, Windows power modes, and Energy Saver control. |
| **Control Center** | Clean rounded translucent modules without edge protrusions, frame-0 invalidation & deferred WMI brightness preventing black-frame stalls, green `Connected` badges, gradient sliders, live throughput footer, **Wi-Fi** (`Hotspot`, `rasapi32` VPN trigger, WPA2/WPA3 join), **Bluetooth** (`DeviceWatcher` discovery + battery %), **Display** (WMI + DDC/CI brightness, DisplayConfig **HDR**, **Refresh Rate**, High Contrast, warm gamma filter), **Audio** (`Apps`/`Outputs`/`Inputs`, live 16-segment Mic peak meter, `Win+Ctrl+V` handoff), **Focus**, **Airplane**, and **SMTC Media**. |
| **Notification Center** | Real Windows toast capture via `UserNotificationListener` grouped by application with app icons, timestamps, individual/group/clear-all dismissal, DND filtering, Calendar focus summary strip, stopwatch/timer, and preserved `Win+N` fallback. |
| **Spotlight Search** | Strict tiering: **1. Exact app matches → 2. Relevant apps → 3. Frequent apps → 4. Settings & commands → 5. Indexed files & folders → 6. Local HTML/URL shortcuts**. Includes recent query chips, `Tab`/`Shift+Tab` category cycling, instant math (`=(18+7)*4`), unit conversions (`5 km to mi`), `%ENV%` expansion, and explicitly confirmed `cmd` / `ps` triggers. |
| **Command Center** | **AuraDrop** (checksums, bounded ZIP archive/extract, WIC image conversion, WARP image-only PDF merge/split/extract, offline QR export), **AuraUndo** (session rollback), **AuraResume** (window workspace snapshots), **AuraPocket** (Windows DPAPI account-encrypted shelf), **AuraShield** (mic/IPv4/Windows Security snapshot), **AuraHealth**, and **AuraActions**. |

---

## Performance Benchmarks

Measured on **Windows 11 Home x64 (Build 26300), Ryzen 5 4600H, GTX 1650, 8 GB RAM, 1920×1080 @ 120 Hz, 177 catalog apps** ([PERFORMANCE.md](PERFORMANCE.md)):

| Profile | Normal Tree Working Set (`scripts/normal.ps1`) | Isolated Private WS (`scripts/measure.ps1`) | 5s Idle CPU (Settled / Normal) | Warm Search Median | Idle GPU Memory |
|---|---:|---:|---:|---:|---:|
| **Efficiency (`lite`)** | `64,064 KiB` (`62.6 MiB`) | `6,708 KiB` (`6.6 MiB`) | `0.000%` / `0.312%` | `10.755 ms` | `225 KB` ded. / `20 KB` shr. |
| **Balanced** *(Default)* | `99,292 KiB` (`97.0 MiB`) | `14,052 KiB` (`13.7 MiB`) | `0.000%` / `0.000%` | `9.931 ms` | `7.96 MiB` ded. / `5.01 MiB` shr. |
| **Ultra Premium** | `78,828 KiB` (`77.0 MiB`) | `14,000 KiB` (`13.7 MiB`) | `0.000%` / `0.000%` | `9.649 ms` | `12.07 MiB` ded. / `5.00 MiB` shr. |

*Note: Isolated private WS (`6.6–13.7 MiB`), startup latency (`239.9–307.1 ms`), warm search (`9.649–10.755 ms`, `p95 <= 11.859 ms`), live working set (`62.6–97.0 MiB`), and settled idle CPU (`0.000%` in `Balanced` & `Ultra Premium`) meet the revised Windows 11 hardware budget. See [PERFORMANCE.md](PERFORMANCE.md) for all raw logs including `lean` (`78,744 KiB`) and active `widgets` (`78,976 KiB`, `0.312%`).*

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
# Clean x64 Release build + 26 CTest regression tests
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
