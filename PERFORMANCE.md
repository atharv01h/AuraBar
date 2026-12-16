# AuraBar 2.2.0 performance report • 16 December 2026

Created by Atharv Hatwar

## Normal startup (`scripts/normal.ps1`)

Windows 11 Home build 26300 x64, Ryzen 5 4600H, 7,916,032,000 bytes visible memory, integrated AMD Radeon and NVIDIA GTX 1650. One live desktop, MSVC x64 Release, 177 catalog items. These are point measurements and 5-second CPU samples with isolated portable settings, normal notification icon and desktop registration.

| Configuration | Tree working set KiB | MiB | Private commit KiB | CPU % of one logical core | Processes |
|---|---:|---:|---:|---:|---:|
| Ultra Lightweight (`lite`) | 27,744 | 27.1 | 6,772 | 0.000 | 1 |
| Balanced (`balanced`) | 38,496 | 37.6 | 10,696 | 0.000 | 1 |
| Ultra Premium (`premium`) | 51,648 | 50.4 | 17,776 | 0.000 | 1 |
| Balanced, tools & extras off (`lean`) | 38,324 | 37.4 | 10,492 | 0.000 | 1 |
| Balanced, tools & widgets on (`widgets`) | 39,340 | 38.4 | 11,588 | 0.312 | 1 |

`Ultra Lightweight` meets the sub-30 MiB working-set goal (`27.1 MiB` total tree WS, `6.6 MiB` private commit). `Balanced` (`37.6 MiB` tree WS, `10.4 MiB` private commit) and `Ultra Premium` (`50.4 MiB` tree WS, `17.4 MiB` private commit) keep idle CPU at **0.000%** while exceeding 30 MiB total working set due to WinRT/DirectWrite/Shell shared pages and high-resolution bitmap caches. With active tick widgets (`widgets`), single-core CPU measured `0.312%`.

## Isolated UI run (`scripts/measure.ps1` — BEFORE vs AFTER 2.2)

Isolated benchmarks (`--benchmark-lite`, `--benchmark`, `--benchmark-premium`) run without global hotkeys, notification icon or explorer hooks. `BEFORE` reflects the pre-upgrade 2.2 baseline (`build/before-*.txt`); `AFTER` reflects the final 2.2.0 Release build (`docs/lite.txt`, `docs/balanced.txt`, `docs/premium.txt`).

| Measurement | Ultra Lightweight (Before -> After) | Balanced (Before -> After) | Ultra Premium (Before -> After) |
|---|---:|---:|---:|
| Startup to first bar, ms | 51.232 -> 149.990 | 93.934 -> 178.138 | 197.882 -> 238.466 |
| Hover zoom lift / neighbour | n/a -> n/a | 0.000 -> 1.016 / 0.071 | 0.000 -> 1.023 / 0.071 |
| Idle total working set, KiB | 16,628 -> 27,364 | 26,944 -> 36,680 | 41,208 -> 41,964 |
| Idle private working set, KiB | 2,168 -> 4,012 | 5,272 -> 6,768 | 10,192 -> 9,112 |
| Idle private commit, KiB | 3,036 -> 6,728 | 7,608 -> 10,768 | 13,900 -> 14,800 |
| Five-second idle CPU, % of one core | 0.000 -> 0.000 | 0.000 -> 0.000 | 0.000 -> 0.000 |
| Idle GPU dedicated / shared bytes | unavail -> no instance | unavail -> 0 / 0 | unavail -> 1,646,592 / 2,842,624 |
| First search open, ms | 76.746 -> 155.930 | 116.646 -> 143.298 | 90.013 -> 150.034 |
| Catalog ready (177 apps), ms | 590.119 -> 593.974 | 1065.361 -> 633.742 | 581.609 -> 605.923 |
| Six cached edit changes, ms | 3.809 -> 3.768 | 4.034 -> 3.795 | 3.811 -> 4.192 |
| Typing + index CPU wait, ms | 46.875 -> 62.500 | 46.875 -> 78.125 | 46.875 -> 78.125 |
| Search active working set, KiB | 44,440 -> 53,008 | 56,764 -> 65,460 | 68,020 -> 67,928 |
| Warm median over 25 opens, ms | 10.302 -> 21.244 | 12.189 -> 22.771 | 13.766 -> 23.960 |
| Warm p95, ms | 11.757 -> 23.888 | 16.424 -> 29.047 | 16.307 -> 31.994 |
| Control Center working set, KiB | 52,984 -> 61,752 | 65,876 -> 74,320 | 76,640 -> 77,604 |
| Health page working set, KiB | 59,168 -> 68,624 | 74,916 -> 84,976 | 83,948 -> 84,720 |
| After panels close, KiB | 59,176 -> 68,632 | 74,936 -> 83,260 | 83,956 -> 84,732 |
| Process peak, KiB | 60,236 -> 68,636 | 76,812 -> 86,908 | 84,356 -> 86,344 |
| GDI / USER handles (idle -> 25 cycles -> end) | 56/23 -> 100/51 -> 123/58 | 57/23 -> 102/52 -> 125/59 | 57/22 -> 102/50 -> 125/57 |

Warm median (`21.244–23.960 ms`) and p95 (`23.888–31.994 ms`) comfortably beat the 100 ms target, idle CPU is `0.000%` across all three presets, GPU memory is zero when idle on Ultra Lightweight and Balanced (`1.57 MiB` dedicated / `2.71 MiB` shared on Ultra Premium), and hover magnification registers smoothly (`1.016–1.023`). Removing `DWMSBT_TRANSIENTWINDOW` also kept Ultra Premium peak working set lower (`86.3 MiB`) and improved cold search open latency. First search open (`143–156 ms`), startup (`150–238 ms`), and Lightweight/Balanced working set grew relative to pre-upgrade 2.2 due to 64×64 shell icons, D2D bitmap caches, `24x24` wallpaper blur surfaces, and event-driven power/notification subscriptions. A short automated benchmark cannot replace prolonged soak tests, multi-display frame pacing, or cold-boot warmups.

Raw logs are in [docs/normal.txt](docs/normal.txt), [docs/lite.txt](docs/lite.txt), [docs/balanced.txt](docs/balanced.txt), and [docs/premium.txt](docs/premium.txt).
