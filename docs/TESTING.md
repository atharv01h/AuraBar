# Test and compatibility report • 3.0.0

Created by Atharv Hatwar • 18 December 2026

Windows 11 x64 build 26300 (`1920×1080 @ 120 Hz`). Current interactive user, MSVC 19.51, Release, 64-bit Ninja. The Release build completed with zero compiler warnings (`AuraBar.exe` = `2,250,752` B). All **26 CTest cases passed in 12.49 seconds** ([docs/ctest.txt](ctest.txt)), including `layer_manager` and `visibility_v5`. Automated tests did not mutate Explorer, radio state, pairing, power mode, Windows auto-hide, or permanent user settings.

## Executed checks

| Area | Evidence and limits |
|---|---|
| Window Layering & Visibility | `layer_manager` (`ctest` #21), `visibility_v5` (`ctest` #22), and live `stress_matrix.ps1` verified `Notch > Dock > MenuBar` atomic Z-order, schema v5 migration (`notchVisibility`, `dockVisibility`), `DesktopOnly`, `Intelligent` (`3 px` dock collapse over maximized windows), `AutoHide` (`5 px`/`3 px`), `ReservedSpace` (`0,28,1920,950` restoring cleanly to `0,0,1920,1032`), and fullscreen suppression + restoration. |
| Glass & Motion Engines | `glass_engine` (`ctest` #17), `motion_engine` (`ctest` #18), `contrast` (`ctest` #14), and `modules_v4` (`ctest` #20) verified AuraGlass materials, 8 glass modes, pure backdrop translucency (`WS_EX_NOREDIRECTIONBITMAP`), animated `backdropOnly` clip, critically-damped `Spring` / `SpringRect` motion, and theme contrast. |
| Battery & Power | `battery` (`ctest` #2) verified `classifyBattery` across charging, plugged-in-not-charging, full, critical/saver, and desktop no-battery cases. Real host telemetry verified `56% · Plugged in · Not charging`, `Health 84% (38.3 / 45.5 Wh) · 238 cycles`, and plan display. Live charging/discharging transitions remain excluded from automation. |
| Search & Clipboard | `search_priority`, `search_clip`, `catalog_ranking`, `catalog`, `index`, `scopes`, `intent`, `ranking`, `commands_natural`, `commands`, and `calculator` verified strict Apps > Settings/Commands > Files/Folders > Local Web ordering across 177 registered titles, live file index hits, opt-in RAM clipboard history matching, recent chips, Tab filter cycling, unit conversions, and Direct2D native text rendering. |
| Settings & Storage | `configuration`, `migration`, `malformed`, `file_operations`, and `encrypted_shelf` verified schema v1–v5 import, backup restore, DPAPI encryption, bounded ZIP/image/WARP-PDF pipelines, and SHA-256 checksums. |
| Desktop & Watch | `experience`, `desktop` (`tests/integration.cpp`), `recovery_watch`, and `AuraBar.exe --exit` (`exit 0`) verified startup, CLI trimmed flag parsing, pin persistence, grouped navigation, watcher readiness without writing a real restore marker, and clean shutdown. Under background automation when a third-party app actively holds Windows foreground focus, `desktop` can fail at `GetForegroundWindow() == h` due to `ForegroundLockTimeout`. |
| Live Visual QA & Stress | Inspected live rendered Dark (`Moonstone`) & Light (`Frosted Light`) screenshots across Desktop, compact/expanded/system/focus `AuraNotch`, `AuraDock` upward hover zoom & preview, `AuraMenu`, Control Center Home/Wi-Fi/Bluetooth/Mixer/Display/Power, Spotlight Search, Start, and Studio; updated non-PII PNG captures in [docs/images/](images). Verified 25-cycle handle soak (`749 -> 809` handles, `77.24 -> 87.43 MiB` WS, `explorer_alive=True`). |
| Performance | Measured `scripts/normal.ps1` (`lite`, `balanced`, `premium`, `lean`, `widgets`) and `scripts/measure.ps1` (`balanced`, `lite`, `premium`) verifying `0.000%` settled idle CPU in `Balanced`/`Ultra Premium`, `239.9–307.1 ms` startup, `9.649–10.755 ms` warm Search median (`p95 <= 11.859 ms`), and `42.7–97.0 MiB` working sets. See [PERFORMANCE.md](../PERFORMANCE.md). |
| Distribution | Packaged Setup EXE, Portable ZIP, and Source ZIP via `scripts/package.ps1` and verified SHA-256 digests and archive entries via `scripts/verify.ps1`. |

## Unexecuted acceptance tests

1. Verify physical laptop AC plug/unplug transitions, charging pulse, lightning bolt animation, charging chime, Bluetooth pairing/unpairing/GATT battery, Wi-Fi secured credential join/forget, DDC/CI brightness writes, HDR/refresh changes, default audio routing (`Win+Ctrl+V`), and Night Light toggles on hardware.
2. Verify physical multi-monitor layouts (`100%`–`200%` mixed DPI), prolonged fullscreen game GPU/WPR timeline soak, sleep/wake endurance, live Explorer restart with active `restore.pending`, and `-PreviousInstaller` upgrade validation on an isolated VM.
3. Complete Authenticode code signing prior to public distribution.
