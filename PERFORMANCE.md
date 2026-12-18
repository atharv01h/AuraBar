# AuraBar 3.0.0 performance report • 18 December 2026

Created by Atharv Hatwar

## Normal startup (`scripts/normal.ps1`)

Windows 11 Home build 26300 x64, Ryzen 5 4600H, 8 GB RAM (`7,916,032,000` bytes visible memory), integrated AMD Radeon and NVIDIA GTX 1650. One live desktop, MSVC x64 Release, 177 catalog items. These are point measurements and 5-second CPU samples with isolated portable settings, normal notification icon, `AuraNotch`, `MenuBar`, and desktop registration (`docs/normal.txt`).

| Configuration | Tree working set KiB | MiB | Private commit KiB | CPU % of one logical core | Processes |
|---|---:|---:|---:|---:|---:|
| Efficiency / Ultra Lightweight (`lite`) | 58,504 | 57.1 | 29,820 | 0.313 | 1 |
| Balanced (`balanced`) | 95,652 | 93.4 | 55,160 | 0.000 | 1 |
| Premium (`premium`) | 77,968 | 76.1 | 41,756 | 0.000 | 1 |
| Balanced, tools & extras off (`lean`) | 77,544 | 75.7 | 41,468 | 0.000 | 1 |
| Balanced, tools & widgets on (`widgets`) | 78,420 | 76.6 | 44,128 | 1.558 | 1 |

`Balanced`, `Premium`, and `Balanced (lean)` recorded **0.000%** 5-second single-core idle CPU while hosting `AuraDock`, `AuraNotch`, and the translucent `MenuBar`. Full live-desktop process tree working sets (`57.1–93.4 MiB`, `29.1–53.9 MiB` private commit) exceed the aspirational `30 MiB` total working set target because Win32, Direct2D, DirectComposition, DirectWrite, WinRT SMTC/Toast providers, and cached shell icons map shared system pages across all desktop surfaces at launch. Enabling active widget telemetry sampling (`widgets`) raises single-core idle CPU to `1.558%`.

## Isolated UI run (`scripts/measure.ps1` & `--benchmark-perf` — v2.2 vs 3.0.0)

Isolated benchmarks (`--benchmark-lite`, `--benchmark-perf`, `--benchmark`, `--benchmark-premium`) measure idle footprint and UI response without global hotkeys, tray registration, or Explorer hooks (`docs/lite.txt`, `docs/perf.txt`, `docs/balanced.txt`, `docs/premium.txt`).

| Measurement | Efficiency (`lite`) | Performance (`perf`) | Balanced (`balanced`) | Premium (`premium`) |
|---|---:|---:|---:|---:|
| Startup to first bar, ms | 213.060 | 216.609 | 246.506 | 223.442 |
| MenuBar visible (`1920x29`), glass flag | 1 / `glass=0` | 1 / `glass=1` | 1 / `glass=1` | 1 / `glass=1` |
| Hover zoom lift / neighbour | n/a | 1.021 / 0.083 | 1.023 / 0.083 | 1.024 / 0.083 |
| Idle private working set, KiB | 6,628 (`6.5 MiB`) | 13,740 (`13.4 MiB`) | 13,776 (`13.5 MiB`) | 13,596 (`13.3 MiB`) |
| Idle total working set, KiB | 38,648 | 49,848 | 49,880 | 49,716 |
| Idle private commit, KiB | 12,348 | 28,540 | 28,684 | 28,468 |
| Five-second idle CPU, % of one core | 0.312 | 0.000 | 0.000 | 0.000 |
| Idle GPU dedicated / shared bytes | 225,280 / 20,480 | unqueried (`perf`) | 9,109,504 / 5,246,976 | 13,836,288 / 5,251,072 |
| First search open, ms | 155.922 | 155.835 | 173.149 | 147.072 |
| Catalog ready (177 apps), ms | 591.575 | 593.826 | 637.042 | 602.985 |
| Six cached edit changes, ms | 3.953 | 3.853 | 3.984 | 4.119 |
| Typing + index CPU wait, ms | 93.750 | 62.500 | 93.750 | 78.125 |
| Search active working set, KiB | 62,860 | 75,096 | 75,092 | 75,024 |
| Warm median over 25 opens, ms | 17.319 | 19.274 | 17.345 | 19.608 |
| Warm p95, ms | 20.703 | 25.636 | 22.940 | 28.440 |
| Control Center working set, KiB | 72,808 | 85,992 | 86,152 | 85,916 |
| Health page working set, KiB | 78,808 | 93,180 | 93,288 | 92,940 |
| After panels close, KiB | 78,876 | 93,196 | 93,296 | 92,948 |
| Process peak, KiB | 79,268 | 94,564 | 93,916 | 93,620 |
| GDI / USER handles (idle -> 25 cycles -> end) | 59/27 -> 103/53 -> 126/61 | 58/40 -> 103/66 -> 126/74 | 58/40 -> 103/66 -> 126/74 | 58/40 -> 103/66 -> 126/74 |

### Target Assessment (v2.2 vs v3.0.0)
- **Targets met**: Startup stays fast at `213.060–246.506 ms` (`< 1,000 ms` goal), warm Search latency improved (`17.319–19.608 ms` median vs `21.244–23.960 ms` in v2.2), isolated idle private working set stays between `6.5 MiB` and `13.5 MiB` (`< 30 MiB`), and 5-second idle CPU is `0.000%` on `Performance`, `Balanced`, and `Premium`.
- **Targets missed / hardware cost**: Real-time `HostBackdropBrush` DirectComposition surfaces, `AuraNotch`, `MenuBar`, and Command Center subsystems raise isolated idle total WS (`49.7–49.9 MiB` in glass modes, up from `36.7–42.0 MiB` in v2.2), idle GPU allocation (`8.69–13.20 MiB` dedicated + `~5.00 MiB` shared), and live `normal.ps1` total working set (`57.1–93.4 MiB`, private commit `29.1–53.9 MiB`). Sustained gaming-mode, sleep/wake soak, and multi-monitor frame pacing remain unmeasured on a physical multi-display lab host.

Raw logs are in [docs/normal.txt](docs/normal.txt), [docs/lite.txt](docs/lite.txt), [docs/perf.txt](docs/perf.txt), [docs/balanced.txt](docs/balanced.txt), and [docs/premium.txt](docs/premium.txt).
