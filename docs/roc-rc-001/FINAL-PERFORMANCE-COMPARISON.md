# Final Performance Comparison

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Candidates `d0ebf74` and R3 `d26e575`. Fedora 45 AArch64 QEMU, Qt 6.12.1, hot file cache, 1×, offscreen and software drawing. The first available square, the first valid CPU sample bearing square, inventory, route and report times separate from each other. Physical GPU and cold file cache **NOT TESTED**.

| R3 reference media | Measurements |
| --- | ---: |
| First available square | 175,30 ms |
| Square with the first valid CPU example | 696,03 ms |
| Tam statik envanter | 192,78 ms |
| Hardware ilk ziyaret | 58,16 ms |
| Drivers ilk ziyaret | 38,98 ms |
| Reporting command | 1,39 ms |
| Report data preparation | 133,91 ms |
| Log in RSS | 121,51 MiB |
| Daemon empty RSS | 45,56 MiB |

The logs of local mapping are stored under `build/roc-rc-001/closure/performance`. Daemon 30 minutes timeline [long running report](LONG-RUNNING-STABILITY-REPORT.md) . The hot route run is separate from the result of actual presentation lag and physical energy/square speed.

## R3 and candidate in the same session

On hot file cache match, CPU 2–3 and the same rendering probu. Empty GUI RSS three matches. Visual capture in the first matches was also working in the guest. The distribution of that run was stored. The new medians are limited to direct reasoning to the historical base.

| Measurements | Re-adaptive R3 | Aday |
| --- | ---: | ---: |
| First available square | 190,34 ms | 184,81 ms |
| First CPU sample square | 695,78 ms | 699,04 ms |
| Hardware ilk rota karesi | 76,50 ms | 75,83 ms |
| Drivers ilk rota karesi | 55,17 ms | 60,02 ms |
| Reporting command | 2,75 ms | 2,76 ms |
| Report ready | 181,30 ms | 150,30 ms |
| Log in | 121,16 MiB | 120,17 MiB |

Drivers were extended to 4,85 ms in the same session, measured p95 88,94 → 64,91 ms. According to the frozen reference recorded, both binary start and the initial route distributions are different. Matched distributions ( `../../build/roc-rc-001/closure/performance/summary.json`)

Static inventory and idle daemon measurement were evaluated in its own additional run. 30 minutes fixture RSS belongs to different load condition. The overall gate of the application performance is open due to long time and physical presentation.

Three startup matches fixed to CPU 0–1 in additional phase measurement, Qt process clock, static inventory delivery media**205 → 186 ms**. Phase record was stored as separate run. 20 seconds RSS values in the separate idle daemon sampling**44,93 → 45,00 MiB** and the number of threads 6. Raw records in both pairs `build/roc-rc-001/closure/performance-phases/` and `daemon-idle/` under. These additional measurements Fedora 44 bundles were taken when the solutionr is working on other CPU pair.
