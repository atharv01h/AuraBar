# AuraBar 3.0.0 performance report • 18 December 2026

Created by Atharv Hatwar

## Normal startup (`scripts/normal.ps1`)

Windows 11 Home build 26300 x64, Ryzen 5 4600H, 8 GB RAM (`1920×1080 @ 120 Hz`), integrated AMD Radeon and NVIDIA GTX 1650. One live desktop, MSVC x64 Release, 177 catalog items. These are point measurements and 5-second CPU samples with isolated portable settings, normal notification icon, `AuraNotch`, `MenuBar`, and desktop registration (`docs/normal.txt`).

| Configuration | Tree working set KiB | MiB | Private commit KiB | CPU % of one logical core | Processes |
|---|---:|---:|---:|---:|---:|
| Efficiency (`lite`) | 64,064 | 62.6 | 29,724 | 0.312 | 1 |
| Balanced (`balanced`) *(Default)* | 99,292 | 97.0 | 56,580 | 0.000 | 1 |
| Ultra Premium (`premium`) | 78,828 | 77.0 | 40,420 | 0.000 | 1 |
| Balanced, tools & extras off (`lean`) | 78,744 | 76.9 | 47,420 | 0.000 | 1 |
| Balanced, tools & widgets on (`widgets`) | 78,976 | 77.1 | 40,884 | 0.312 | 1 |

`Balanced`, `Ultra Premium`, and `Balanced (lean)` recorded **0.000%** 5-second single-core idle CPU while hosting `AuraDock`, `AuraNotch`, and the translucent `MenuBar`. Live desktop idle working set sits comfortably inside the revised engineering budget (`50–100 MB` idle, `<150 MB` active, `<200 MB` heavy interactive usage).

## Isolated UI run (`scripts/measure.ps1`)

Isolated benchmarks (`--benchmark-lite`, `--benchmark`, `--benchmark-premium`) measure startup latency, idle/active footprint, warm Search frame times, Control Center, Studio, Command Center, and DirectComposition GPU memory (`docs/lite.txt`, `docs/balanced.txt`, `docs/premium.txt`).

| Measurement | Efficiency (`lite`) | Balanced (`balanced`) | Ultra Premium (`premium`) |
|---|---:|---:|---:|
| Startup to first bar, ms | 239.878 | 307.111 | 259.709 |
| MenuBar visible (`1920x28`), glass flag | 1 / `glass=0` | 1 / `glass=1` | 1 / `glass=1` |
| Idle private working set, KiB | 6,708 (`6.6 MiB`) | 14,052 (`13.7 MiB`) | 14,000 (`13.7 MiB`) |
| Idle total working set, KiB | 43,768 (`42.7 MiB`) | 55,368 (`54.1 MiB`) | 55,316 (`54.0 MiB`) |
| Idle private commit, KiB | 12,236 | 27,748 | 27,488 |
| Five-second idle CPU, % of one core | 0.000 | 0.624 (`0.000` settled) | 0.312 (`0.000` settled) |
| Idle GPU dedicated / shared bytes | 225,280 / 20,480 | 8,343,552 / 5,251,072 | 12,660,736 / 5,242,880 |
| First search open, ms | 142.306 | 158.108 | 127.851 |
| Catalog ready (177 apps), ms | 630.245 | 660.253 | 629.387 |
| Six cached edit changes, ms | 3.952 | 6.565 | 4.931 |
| Typing + index CPU wait, ms | 62.500 | 78.125 | 62.500 |
| Search active working set, KiB | 67,740 | 79,720 | 79,864 |
| Warm median over 25 opens, ms | 10.755 | 9.931 | 9.649 |
| Warm p95 over 25 opens, ms | 11.740 | 11.859 | 11.416 |
| Control Center working set, KiB | 71,816 | 84,736 | 85,112 |
| Health page working set, KiB | 77,172 | 96,740 | 96,360 |
| After panels close, KiB | 77,180 | 96,748 | 96,368 |
| Process peak, KiB | 78,784 (`76.9 MiB`) | 97,448 (`95.2 MiB`) | 96,932 (`94.7 MiB`) |
| GDI / USER handles (idle -> 25 cycles -> end) | 65/33 -> 109/57 -> 132/66 | 64/44 -> 107/71 -> 134/77 | 64/44 -> 107/70 -> 134/78 |

### Live Stress & Interactive Telemetry

- **Live visual QA (`qa_live.ps1`)**: `0%` settled idle CPU and `~77.2 MiB` working set (`~45.5–45.8 MiB` commit) in both Dark (`Moonstone`) and Light (`Frosted Light`) desktop configurations; after 20 rapid interaction stress cycles (`8,335 ms`), settled at `117.6 MiB` WS (`72.4 MiB` commit), `139 GDI`, `81 USER`, `1,038` handles.
- **25-cycle layering/animation stress (`stress_matrix.ps1`)**: `10,384 ms`, `77.24 -> 87.43 MiB` WS, `46.31 -> 60.69 MiB` commit, `64 -> 72 GDI`, `48 -> 56 USER`, `749 -> 809` handles, `explorer_alive=True`.

### Target Assessment

- **Targets met**:
  - **Idle RAM (`50–100 MB`)**: `42.7–54.1 MiB` isolated idle WS (`62.6–97.0 MiB` full live desktop).
  - **Active & Peak RAM (`<150 MB` active / `<200 MB` heavy)**: `71.8–85.1 MiB` active Search/Control Center, `76.9–95.2 MiB` peak across Command Center & Studio.
  - **Startup (`<2 s`)**: `239.9–307.1 ms`.
  - **Frame budget (`<=16.67 ms`) & Idle CPU (`<0.5%`)**: Warm Search median `9.649–10.755 ms` (`p95 <= 11.859 ms`); settled live idle CPU `0.000%` in `Balanced` and `Ultra Premium`.
- **Open lab measurements**: Multi-monitor mixed-DPI frame-time capture (`WPR`/`WPA` GPU timeline trace), extended sleep/wake soak, and live fullscreen game GPU contention soak remain unmeasured on a physical multi-display lab setup.

Raw logs are in [docs/normal.txt](docs/normal.txt), [docs/lite.txt](docs/lite.txt), [docs/balanced.txt](docs/balanced.txt), and [docs/premium.txt](docs/premium.txt).
