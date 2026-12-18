# Windows release checklist • 3.0.0

Created by Atharv Hatwar • 18 December 2026

- [x] Verify all 15 theme contrast ratios, light-mode glass polarity, search prioritization, clipboard matching, LayerManager Z-order/visibility policies, AuraGlass/AuraMotion engines, battery classification, and schema v1–v5 migration.
- [x] Build clean x64 Release (0 warnings) and record 26/26 passing CTest results ([docs/ctest.txt](ctest.txt)).
- [x] Visually inspect rendered Dark & Light screenshots across desktop, dock hover zoom & previews, MenuBar, AuraNotch (`Compact`, `Expanded`, `Focus`, `System`), Control Center, Wi-Fi, Bluetooth, Display, Sound/Mixer, Power, Search, Start, and Studio.
- [x] Record final performance benchmarks (`scripts/normal.ps1`, `scripts/measure.ps1`) and live stress telemetry in [PERFORMANCE.md](../PERFORMANCE.md).
- [x] Test isolated DPAPI shelf, schema 1–5 migration, battery classification, clean `--exit`, 5-mode visibility matrix (`AlwaysOnTop`, `DesktopOnly`, `Intelligent`, `AutoHide`, `ReservedSpace`), and 25-cycle handle soak.
- [ ] Verify physical radio writes (Wi-Fi/Bluetooth pairing, Hotspot, VPN), AC charging cycle transitions, external DDC/CI / HDR / refresh writes, sleep/wake endurance, and `Win+Ctrl+V` audio workflows interactively.
- [ ] Test multi-monitor mixed DPI (`100%`–`200%`), physical Explorer restart, prolonged fullscreen game WPR trace soak, and active restore-marker recovery in an isolated VM.
- [ ] Re-run `scripts/smoke.ps1` including `-PreviousInstaller` upgrade regression and Authenticode signing before public distribution.

Run `scripts/verify.ps1` after packaging. Do not ship local `*.bmp`, `settings.json`, or `workspace.dat` captures.
