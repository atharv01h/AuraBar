# Windows release checklist • 2.2.0

Created by Atharv Hatwar • 16 December 2026

- [x] Verify all 15 theme contrast ratios, search prioritization, battery classification, and archive integrity.
- [x] Build clean x64 Release (0 warnings) and record 20/20 passing CTest results ([docs/ctest.txt](ctest.txt)).
- [x] Visually inspect native dark/light dock, hover zoom, battery popover, Control Center, Notification Center, Calendar, Spotlight Search and Studio captures.
- [x] Record AFTER performance benchmarks (`scripts/normal.ps1`, `scripts/measure.ps1`) and compare BEFORE vs AFTER in [PERFORMANCE.md](../PERFORMANCE.md).
- [x] Test isolated DPAPI shelf, schema 1/2/3 migration, battery classification and search priority regressions.
- [x] Package Setup, Portable ZIP, Source ZIP, standalone EXE and SHA256SUMS.txt via `scripts/package.ps1`, verify archive integrity via `scripts/verify.ps1` and pass `scripts/smoke.ps1` portable launch, install, reinstall and uninstall.
- [ ] Verify physical radio writes (Wi-Fi/Bluetooth pairing), AC charging cycle transitions, external DDC/CI writes and `Win+Ctrl+V` audio workflows interactively.
- [ ] Test multi-monitor work-area reservation, Explorer restart, sleep/wake and active restore-marker recovery in an isolated VM.
- [ ] Run `-PreviousInstaller` upgrade regression, Windows 11 25H2 soak and Authenticode signing before public distribution.

Run `scripts/verify.ps1` after packaging. Do not ship local `*.bmp`, `*.bmp.png`, `settings.json`, or `workspace.dat` captures.
