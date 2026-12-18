# 3.0.0 • 2026-12-18

Created by Atharv Hatwar

- Introduced the **AuraGlass Engine** (`src/glass.h`, `src/glass.cpp`, `src/render.cpp`) & **LayerManager** (`src/layers.h`, `src/layers.cpp`): GPU-accelerated `Windows.UI.Composition` `HostBackdropBrush` + `ID2D1DeviceContext` (`WS_EX_NOREDIRECTIONBITMAP`) without static wallpaper paint-over hiding live blur, explicit band hierarchy (`MenuBar < Dock < CornerPill < Notch < Panel < Preview < Overlay`), five per-surface visibility policies (`AlwaysOnTop`, `DesktopOnly`, `Intelligent`, `AutoHide`, `ReservedSpace`), `IVirtualDesktopManager` filtering, `OpenInputDesktop` secure-desktop suppression, shape-exact `HTTRANSPARENT` pass-through, and Direct2D native Search rendering eliminating GDI `EDIT` alpha bleed (`panel.cpp`).
- Added the **AuraMotion** centralized spring physics engine (`src/motion.h`, `src/motion.cpp`): critically-damped frame-rate-independent springs (`SpringRect`), interruptible/reversible transitions, and fixed-host `glassSetAnimatedClip` 120 FPS animation without mid-flight DXGI reallocations.
- Redesigned **AuraDock** (`src/bar.cpp`, `src/preview.cpp`, `src/menu.cpp`): Floating rounded capsule without bottom cutaways or dark square icon mattes, `24 DIP` transparent magnification headroom (`backdropOnly` clip), upward baseline-aligned Gaussian zoom (`1.0x–1.56x`) with dynamic capsule width expansion, `dockShouldAutoHide` across `Intelligent` & `Auto-hide`, live `Cell::Recycle` (`SHQueryRecycleBinW`), centered tooltips, and split corner capsules.
- Redesigned **AuraNotch** (`src/notch.h`, `src/notch.cpp`) & **MenuBar** (`src/menubar.cpp`): Tangent-continuous concave `28 DIP` `SculptedNotch` flush with `MenuBar`, clean compact state, explicit fullscreen restore guard (`SW_SHOWNA`), `IDropTarget` `AuraVault` drag-and-drop, and 6-tab `Expanded` hub (SMTC media, Focus Pomodoro/Stopwatch, Vault, Clipboard, `System` telemetry, `Alerts` + Quick Actions).
- Redesigned **Control Center** & **Studio** (`src/control.cpp`, `src/wireless.cpp`, `src/mixer.cpp`, `src/audio.cpp`, `src/devices.cpp`, `src/studio.cpp`): Clean rounded panels without `SculptedCrown` protrusion or 1px outer borders, frame-0 invalidation & deferred WMI brightness reads preventing startup black flashes, matching Frosted Light DWM captions (`DWMWA_CAPTION_COLOR`/`DWMWA_TEXT_COLOR`), and schema v5 migration.
- Added `layer_manager` and `visibility_v5` CTest suites (`26/26` passing in `11.02 s`, `docs/ctest.txt`), refreshed visual captures (`docs/images/`), recorded `3.0.0` benchmarks (`PERFORMANCE.md`), verified live 5-mode visibility & 25-cycle stress checks (`explorer_alive=True`), and packaged/verified release archives (`scripts/verify.ps1`).

# 2.2.0 • 2026-12-16

Created by Atharv Hatwar

- Added event-driven battery monitoring (`src/power.cpp`) using `RegisterPowerSettingNotification`, `SystemBatteryState` and battery IOCTLs with dedicated dock battery cell, green lightning-bolt charging badge, AC-idle indicator, critical/saver states, charging pulse/OSD and a detailed Power popover (`%`, runtime/charge time, hardware Wh & cycle count, Windows power modes, Energy Saver and power plans).
- Upgraded glass styling and dock physics: `24x24` deferred wallpaper blur, Windows 11 corner preference (`DWMWCP_DONOTROUND` + `DWMWA_BORDER_COLOR` + `DWMSBT_NONE` eliminating outer white corner bleed on pill docks), subtle top specular sheen, 64x64 WIC-D2D shell icons, magnetic cursor-following dock magnification, damped launch bounce, active window thumbnail borders, automatic Battery Saver visual throttling and renamed `Ultra Lightweight` / `Balanced` / `Ultra Premium` profiles.
- Expanded Control Center with live Bluetooth paired Classic+BLE enumeration and non-blocking `DeviceWatcher` nearby discovery & refresh (`src/wireless.cpp`, removing invalid `Le.BatteryLevel` property key), DDC/CI monitor brightness fallback (`src/audio.cpp`), SMTC media commands, Airplane mode toggle (`src/devices.cpp`), live Windows Light/Dark switch & Night Light status (`src/edge.cpp`), `Apps` / `Outputs` / `Inputs` audio mixer (`Win+Ctrl+V` switcher handoff, `src/mixer.cpp`), WPA3-SAE Wi-Fi XML connect, 1-click saved network connect and `Win+K` Bluetooth Audio/Cast link.
- Integrated real Windows toast capture/grouping/dismissal via `UserNotificationListener` with app icons and `Win+N` fallback, Spotlight app-first search prioritization with recent chips and `Tab` scope cycling, and fixed CLI trailing-whitespace handling and dock hover tracking.
- Added `battery` and `search_priority` CTest cases (`20/20` passing in `docs/ctest.txt`) and measured BEFORE/AFTER benchmarks (`PERFORMANCE.md`). See `KNOWN_LIMITATIONS.md` for open hardware and release gates.

# 2.1.0 preview • 2026-12-16

Created by Atharv Hatwar

- Added Command Center with seven tools and independent switches. Added offline QR generation, ZIP, checksums, WIC image exports, image-only PDF operations and controlled local file actions.
- Added a DPAPI-protected shelf and workspaces, temporary recovery events, window placement and app shortcut profiles. Clipboard import requires explicit action.
- Added one-shot health and security snapshots, opt-in Windows palette sync, experimental space reservation and deterministic natural-language queries.
- Protected exact app titles including version numbers from late matching files. Added schema 3 and kept v1 and v2 readers. Fixed a PDF renderer shutdown crash on the tested AMD graphics stack using an on-demand WARP device.
- Added file, command and storage regression tests, Command Center captures, process-tree measurements and upgrade checks.

# 2.0.0 preview • 2026-12-15

Created by Atharv Hatwar

- Reworked app-first ranking, deduplication, intent, session usage, indexed file and content results. Added aliases, portable discovery, tabs and Best match actions.
- Redesigned the taskbar, Start, Search, Studio, tooltips and short menus. Added fifteen themes, status indicators, Show desktop and restricted document drop.
- Added Control Center with live device readings, supported radio, audio and brightness controls, editable tiles, Windows handoffs, monthly calendar and optional media island.
- Changed Balanced to software Direct2D, kept the Premium default Direct2D path and reduced Ultra Lite startup work. Added real catalog regression tests, profile measurements and per-user upgrade checks.
- Added version 2 settings with a version 1 reader. Kept the same installer identity and the opt-in recovery workflow. See KNOWN_LIMITATIONS.md for remaining work.

# 0.1.0 preview • 2026-12-15

Created by Atharv Hatwar

- Introduced a Windows 11 x64 companion, grouped window controls, pins, native Aura Search and Aura Start.
- Added Aura Studio, 12 palettes, profiles, opt-in status readings and measured memory counters.
- Added a session-only experimental auto-hide workflow, recovery process and manual restore.
- Added CMake, Ninja, MSVC, CTest, benchmark scripts and per-user and portable packaging.

This is a development preview. See KNOWN_LIMITATIONS.md for release blockers.
