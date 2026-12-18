# Windows release checklist • 3.0.0

Created by Atharv Hatwar • 18 December 2026

- [x] Verify all 15 theme contrast ratios, light-mode glass polarity, search prioritization, clipboard matching, AuraGlass/AuraMotion engines, battery classification, and schema v4 migration.
- [x] Build clean x64 Release (0 warnings) and record 24/24 passing CTest results ([docs/ctest.txt](ctest.txt)).
- [x] Visually inspect rendered Signature Glass captures across dark/light dock, hover zoom, MenuBar, AuraNotch (`Compact`, `Expanded`, `Focus`, `Vault`, `Clips`, `System`, `Alerts`), Control Center, Wi-Fi, Bluetooth, Display, Sound/Mixer, Power, Calendar, Search, Start, and Studio.
- [x] Record final performance benchmarks (`scripts/normal.ps1`, `scripts/measure.ps1`, `--benchmark-perf`) and document targets met/missed in [PERFORMANCE.md](../PERFORMANCE.md).
- [x] Test isolated DPAPI shelf, schema 1–4 migration, battery classification, clean `--exit`, and search priority regressions.
- [ ] Verify physical radio writes (Wi-Fi/Bluetooth pairing, Hotspot, VPN), AC charging cycle transitions, external DDC/CI / HDR / refresh writes, sleep/wake endurance, and `Win+Ctrl+V` audio workflows interactively.
- [ ] Test multi-monitor work-area reservation, `100%`–`200%` DPI scaling, Explorer restart, fullscreen Gaming Mode soak, and active restore-marker recovery in an isolated VM.
- [ ] Re-run `scripts/smoke.ps1` including `-PreviousInstaller` upgrade regression, prolonged soak tests, and Authenticode signing before public distribution.

Run `scripts/verify.ps1` after packaging. Do not ship local `*.bmp`, `settings.json`, or `workspace.dat` captures.
