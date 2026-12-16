# Test and compatibility report • 2.2.0

Created by Atharv Hatwar • 16 December 2026

Windows 11 x64 build 26300. Current interactive user, MSVC 19.51, Release, 64-bit Ninja. The Release build completed with zero compiler warnings. The 20 CTest cases passed in 11.05 seconds ([docs/ctest.txt](ctest.txt)). Automated tests did not mutate Explorer, radio state, pairing, power mode, Windows auto-hide or desktop reservation. Earlier unattended background runs occasionally hit Windows `ForegroundLockTimeout` at `tests/integration.cpp:173` on `desktop`, which passed cleanly (`1.61 s`).

## Executed checks

| Area | Evidence and limits |
|---|---|
| Battery & Power | `battery` (`ctest` #2) verified `classifyBattery` across charging, plugged-in-not-charging, full, critical/saver and desktop no-battery cases. Real host telemetry (`L19D3PF4` LiP) verified `57% · Plugged in · Not charging`, `Health 84% (38.3 / 45.5 Wh) · 238 cycles` and active custom plan display. Live charging/discharging transitions remain excluded from automation. |
| Search | `search_priority` (`ctest` #3), `catalog_ranking`, `catalog`, `index`, `scopes`, `intent`, `ranking`, `commands_natural`, `commands` and `calculator` verified strict Apps > Settings/Commands > Files/Folders > Local Web ordering across 177 registered titles, live file index hits, recent chips, Tab filter cycling, unit conversions and safe gating. |
| Settings | `configuration`, `migration`, `malformed` and `contrast` verified schema 1/2/3 import (`Ultra Lightweight`, `Balanced`, `Ultra Premium` keeping integer schema values `0..2`), backup restore and WCAG contrast across all 15 themes. |
| Local operations & Storage | `file_operations` and `encrypted_shelf` verified temporary Unicode paths, SHA-256, bounded ZIP, image export, WARP image-only PDF handling, DPAPI encryption and untouched corrupted files. |
| Desktop & Watch | `experience`, `desktop` (`tests/integration.cpp`), and `recovery_watch` verified startup, CLI `--exit`/`--benchmark` trimmed flag parsing, pin persistence, grouped navigation and watcher readiness without writing a real restore marker. |
| Native UI | Inspected live Windows 11 DWM desktop dock capture (confirming zero outer white corners), live Bluetooth Paired (`boAt Rockerz 510`, `OnePlus Nord Buds 4`) and Nearby `DeviceWatcher` UI (`Searching nearby · 4 found`) + Refresh responsiveness, and curated screenshots in [docs/images/](images). |
| Performance | Measured `scripts/normal.ps1` and BEFORE/AFTER `scripts/measure.ps1` across `Ultra Lightweight`, `Balanced`, and `Ultra Premium` (`0.000%` idle CPU across all three profiles; `hover_lift=1.016–1.023`). See [PERFORMANCE.md](../PERFORMANCE.md). |
| Distribution | Packaged Setup, Portable ZIP and Source ZIP via `scripts/package.ps1`, verified hashes and archive contents via `scripts/verify.ps1` and passed `scripts/smoke.ps1` (`Portable smoke passed`, `Install passed`, `Reinstall passed`, `Uninstall passed`). Upgrade from a prior installer binary (`-PreviousInstaller`) was not executed here. |

## Unexecuted acceptance tests

1. Verify physical laptop AC plug/unplug transitions, charging lightning bolt animation, charging chime, Bluetooth pairing/unpairing/GATT battery, Wi-Fi secured credential join/forget, DDC/CI brightness writes, default audio routing (`Win+Ctrl+V`) and Night Light toggles on hardware.
2. Verify multi-monitor layouts, `100%`–`200%` DPI scaling, fullscreen gaming, sleep/wake endurance, Explorer restarts and active `restore.pending` uninstall/recovery in an isolated Windows 11 25H2 VM.
3. Complete `-PreviousInstaller` upgrade validation, long-duration memory/frame soak and Authenticode code signing prior to public release.

For local screenshot capture, set `AURABAR_CAPTURE=1` only during `--benchmark` runs (`*.bmp` files are excluded from release archives).
