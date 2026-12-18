# Test and compatibility report • 3.0.0

Created by Atharv Hatwar • 18 December 2026

Windows 11 x64 build 26300. Current interactive user, MSVC 19.51, Release, 64-bit Ninja. The Release build completed with zero compiler warnings. All **24 CTest cases passed in 11.16 seconds** ([docs/ctest.txt](ctest.txt)), including interactive `desktop` and `--exit` verification. Automated tests did not mutate Explorer, radio state, pairing, power mode, Windows auto-hide or desktop reservation.

## Executed checks

| Area | Evidence and limits |
|---|---|
| Glass & Motion Engines | `glass_engine` (`ctest` #17), `motion_engine` (`ctest` #18), `contrast` (`ctest` #14), and `modules_v4` (`ctest` #20) verified AuraGlass materials, 8 glass modes, light/dark polarity lock on dark wallpapers, Signature Bezier curves, critically-damped springs, and schema v4 migration (`glow`, `signatureCurve`, `notchSize`, `splitDesktop`, `dockRecycle`, `gamingAutoPause`). |
| Battery & Power | `battery` (`ctest` #2) verified `classifyBattery` across charging, plugged-in-not-charging, full, critical/saver and desktop no-battery cases. Real host telemetry verified `56% · Plugged in · Not charging`, `Health 84% (38.3 / 45.5 Wh) · 238 cycles` and active custom plan display. Live charging/discharging transitions remain excluded from automation. |
| Search & Clipboard | `search_priority`, `search_clip`, `catalog_ranking`, `catalog`, `index`, `scopes`, `intent`, `ranking`, `commands_natural`, `commands` and `calculator` verified strict Apps > Settings/Commands > Files/Folders > Local Web ordering across 177 registered titles, live file index hits, opt-in RAM clipboard history matching, recent chips, Tab filter cycling, unit conversions and safe gating. |
| Settings | `configuration`, `migration`, `malformed`, `contrast` and `modules_v4` verified schema 1/2/3/4 import, backup restore and WCAG contrast across all 15 themes. |
| Local operations & Storage | `file_operations` and `encrypted_shelf` verified temporary Unicode paths, SHA-256, bounded ZIP, image export, WARP image-only PDF handling, DPAPI encryption and untouched corrupted files. |
| Desktop & Watch | `experience`, `desktop` (`tests/integration.cpp`), `recovery_watch`, and `AuraBar.exe --exit` (`exit 0`) verified startup, CLI trimmed flag parsing, pin persistence, grouped navigation, watcher readiness without writing a real restore marker, and clean shutdown. |
| Native UI | Inspected 44 rendered captures across dark/light Signature Dock (`bar`, `light`, `hover`), MenuBar (`menubar`), AuraNotch (`compact`, `expanded`, `focus`, `vault`, `clips`, `system`, `alerts`), Control Center (`center`, `day`, `wifi`, `bluetooth`, `display`, `mixer`, `power`, `focus`, `inbox`, `calendar`), Spotlight Search, Start, and Studio (`studio`, `studio_glass`, `studio_notch`, `studio_menubar`); copied 24 non-PII PNG screenshots into [docs/images/](images). |
| Performance | Measured `scripts/normal.ps1`, `scripts/measure.ps1`, and `--benchmark-perf` across `Efficiency/Lite`, `Performance`, `Balanced`, and `Premium` (`0.000%` idle CPU in glass profiles; `hover_lift=1.021–1.024`; isolated idle private WS `6.5–13.5 MiB`). See [PERFORMANCE.md](../PERFORMANCE.md). |
| Distribution | Packaged Setup, Portable ZIP and Source ZIP via `scripts/package.ps1` and verified SHA-256 digests and clean archive contents via `scripts/verify.ps1`. |

## Unexecuted acceptance tests

1. Verify physical laptop AC plug/unplug transitions, charging pulse, lightning bolt animation, charging chime, Bluetooth pairing/unpairing/GATT battery, Wi-Fi secured credential join/forget, DDC/CI brightness writes, HDR/refresh changes, default audio routing (`Win+Ctrl+V`), and Night Light toggles on hardware.
2. Verify multi-monitor layouts, `100%`–`200%` DPI scaling, fullscreen gaming GPU soak, sleep/wake endurance, Explorer restarts and active `restore.pending` uninstall/recovery in an isolated Windows 11 25H2 VM.
3. Complete `-PreviousInstaller` upgrade validation, long-duration memory/handle soak and Authenticode code signing prior to public release.

For local screenshot capture, set `AURABAR_CAPTURE=1` only during `--benchmark` runs (`*.bmp` files are deleted immediately and excluded from release archives).
