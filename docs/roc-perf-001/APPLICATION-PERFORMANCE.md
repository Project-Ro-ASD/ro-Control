# Application Performance Report

## Comparison

Referans `4296b66f597bfb85de956c3875b9a12e3ba26d0b` From the tree `git archive` with a separate array. This commit R4 resource commit `345b880` and includes separate visual delivery. Report changes do not enter the source code of the duo. The work tree candidate with reference is the same Fedora 45 AArch64 uses GCC, Qt 6.12.1, Release and LTO configuration. Latest Release candidate SHA-256 `a5d6edfc912135857ff412d940a4a30c10d86ea01ac0007d8652cb65ab71f955`. Referans SHA-256 `121a8a28a5e21e8e3e2771ab505961d5c2a03ccb45176feb0a9aca1813a6c7ff`. Compilation and running records `build/roc-perf-001/` under.

Measurement 1280×800 route window, Qt scale 1, Basic controls, offscreen software drawing, CPU 2–3 and insulated XDG directories. System and session bus addresses are deliberately inaccessible. The main route pairs are alternately operated after heat the file page cache. The use of the cold route first Loader refers to the second visit in the same process of the hot route. Controlled cold **file** caching **** caching **NOT TESTED**. Dependent and delayed D-Bus matched GUI measurement under**NOT TESTED**.

`qt-startup-hook-process` The application of Qt with monoton time in Python is the starting hook. The lower process and `taskset` The initial swap contains the cost of start. The first swap is the swap of the visible and sized page and the platform information is separate events. The first available square size is based on the visible root page available. The platform ready signal in the candidate `hardwareReady` With the platform feature that is ready when the start is completed in the reference, it is also monitored, and the result of the full provider preparation from the early shell appearance. The route is ready-made size of the active page and settlement. The condition of being ready for heavy driver inventory is also not measured. `arrival-complete` The first full opacity is swap and the page monitors the development animation. The command for the system report is saved separately to be ready for the next swap and output text. The previous first swap and report result will not pop up the format without being seen.

Qt input points on ELF are measured by a separate starting tool. QApplication organization, backend preparation range, QML engine body, context preparation and QML module installation are separate times. Backend range is not covered by the termination of workers launched. QML Profiler also has been tracked through loopback for the first candidate and reference. Traces contain inter-incoming events and have not collected as independent periods. Cold disk cost, real input-to-present and physical GPU duration **NOT TESTED**. Swap ranges are not used as GPU drawing time or game FPS measure. The past R3/R4 numbers do not enter the new admission account. [R4 performance rev](../roc-rc-001/UI-UX-ACCESSIBILITY-REPORT.md) · [Qt QML Profiler](https://doc.qt.io/qt-6/qtquick-profiling.html) · [QQuickWindow frameSwapped](https://doc.qt.io/qt-6/qquickwindow.html#frameSwapped)

## Repeat operation

```bash
mkdir -p build/roc-perf-001
g++ -shared -fPIC -O2 tools/roc-perf/probe.cpp tools/roc-perf/qt-phases.cpp $(pkg-config --cflags --libs Qt6Quick Qt6Qml Qt6Gui Qt6Core) -ldl -o build/roc-perf-001/probe.so
python3 tools/roc-perf/run.py /path/to/reference build/ro-control build/roc-perf-001/probe.so build/roc-perf-001/paired-final
python3 tools/roc-perf/summarize.py build/roc-perf-001/paired-final
```

Each application sample should be run in a environment where local single sample socket can open. Physical D-Bus and provider interaction is disabled in this measurement. The number of examples in the distribution summary is arithmetic average, median, nearest row p95/p99, maximum and order examples. P95/p99 in small sample often comes to the maximum.

## New paired measurement

Periods are in mss. Cell order median / average / p95 / p99 / maximum (n).

| Stages | R4 referans | Aday |
| --- | ---: | ---: |
| Call for QApplication from Python sub-process mark | 32,21 / 33,54 / 44,53 / 44,53 / 44,53 (10) | 32,57 / 33,08 / 35,43 / 35,43 / 35,43 (10) |
| QApplication kurulumu | 0,96 / 1,01 / 1,40 / 1,40 / 1,40 (10) | 0,95 / 1,01 / 1,27 / 1,27 / 1,27 (10) |
| Backend preparation after Qt | 215,74 / 226,24 / 336,35 / 336,35 / 336,35 (10) | 3,26 / 3,32 / 4,07 / 4,07 / 4,07 (10) |
| QML engine body | 1,26 / 1,26 / 1,40 / 1,40 / 1,40 (10) | 1,34 / 1,40 / 1,87 / 1,87 / 1,87 (10) |
| QML context preparation | 0,36 / 0,69 / 1,77 / 1,77 / 1,77 (10) | 0,30 / 0,30 / 0,39 / 0,39 / 0,39 (10) |
| QML module loading | 153,35 / 161,99 / 237,98 / 237,98 / 237,98 (10) | 117,41 / 132,15 / 200,52 / 200,52 / 200,52 (10) |
| First swap | 414,26 / 432,29 / 542,38 / 542,38 / 542,38 (10) | 161,52 / 177,06 / 247,39 / 247,39 / 247,39 (10) |
| First available shell | 414,29 / 432,31 / 542,40 / 542,40 / 542,40 (10) | 161,53 / 177,07 / 247,41 / 247,41 / 247,41 (10) |
| First Overview ID and basic CPU/RAM providers | 414,31 / 432,34 / 542,43 / 542,43 / 542,43 (10) | 161,56 / 177,10 / 247,43 / 247,43 / 247,43 (10) |
| Swap following the first CPU usage data | 2028,01 / 1969,39 / 2258,95 / 2258,95 / 2258,95 (10) | 1405,91 / 1431,92 / 1691,96 / 1691,96 / 1691,96 (10) |
| Tam platform envanteri | 414,79 / 432,80 / 542,91 / 542,91 / 542,91 (10) | 627,18 / 630,09 / 694,92 / 694,92 / 694,92 (10) |
| Drivers cold command | 258,87 / 258,57 / 267,88 / 267,88 / 267,88 (10) | 45,32 / 42,18 / 53,81 / 53,81 / 53,81 (10) |
| Drivers cold first swap | 263,72 / 263,35 / 272,51 / 272,51 / 272,51 (10) | 50,77 / 47,92 / 59,44 / 59,44 / 59,44 (10) |
| Drivers hot first swap | 11,72 / 11,55 / 14,47 / 14,47 / 14,47 (10) | 10,77 / 11,86 / 19,59 / 19,59 / 19,59 (10) |
| Hardware cold first swap | 158,92 / 154,76 / 170,81 / 170,81 / 170,81 (10) | 74,53 / 74,98 / 88,88 / 88,88 / 88,88 (10) |
| Live Telemetry hot first swap | 15,23 / 16,74 / 24,78 / 24,78 / 24,78 (10) | 18,37 / 18,94 / 28,57 / 28,57 / 28,57 (10) |
| Reporting command | 488,12 / 488,41 / 517,37 / 517,37 / 517,37 (10) | 2,77 / 3,92 / 8,03 / 8,03 / 8,03 (10) |
| Report first visible swap | 500,35 / 501,08 / 537,59 / 537,59 / 537,59 (10) | 15,30 / 15,52 / 20,48 / 20,48 / 20,48 (10) |
| Report data ready | 488,46 / 488,75 / 517,82 / 517,82 / 517,82 (10) | 432,75 / 433,81 / 447,56 / 447,56 / 447,56 (10) |
| Format popup first swap | 10,52 / 9,60 / 12,25 / 12,25 / 12,25 (10) | 7,20 / 7,22 / 7,51 / 7,51 / 7,51 (10) |

### Route and animation

Cells reference → in candidate media and ms. Cold status visit the first route. Ecosystem uses common Loader with Hardware.

| Rota | Cold first swap | Hot first swap | Cold development animation |
| --- | ---: | ---: | ---: |
| hardware | 158,92 → 74,53 | 14,79 → 36,21 | 354,68 → 270,08 |
| drivers | 263,72 → 50,77 | 11,72 → 10,77 | 463,41 → 251,35 |
| telemetry | 40,58 → 27,50 | 15,23 → 18,37 | 241,14 → 192,68 |
| cooling | 51,60 → 52,82 | 9,70 → 10,87 | 51,60 → 52,82 |
| monitor | 31,03 → 35,93 | 16,51 → 16,73 | 225,45 → 232,81 |
| diagnostics | 33,20 → 23,50 | 19,26 → 18,87 | 33,20 → 23,50 |
| local-ai | 27,45 → 23,15 | 15,69 → 12,81 | 192,73 → 192,84 |
| ecosystem | 25,37 → 33,56 | 31,48 → 28,16 | 192,36 → 198,51 |

| Toplu swap serisi | R4 referans | Aday |
| --- | ---: | ---: |
| Hot first swap | 14,60 / 17,50 / 34,60 / 38,78 / 38,78 (90) | 19,00 / 22,15 / 53,30 / 62,97 / 62,97 (90) |
| Reduced Motion hot first swap | 11,29 / 12,51 / 22,84 / 22,84 / 22,84 (18) | 13,30 / 15,75 / 33,79 / 33,79 / 33,79 (18) |
| Route swap ranges | 15,86 / 14,56 / 19,54 / 24,95 / 193,88 (1974) | 15,79 / 14,68 / 19,46 / 36,47 / 161,17 (2238) |

Swap ranges are combined observations of multiple routes. Squares from the same process are not considered independent observation. Reduced Motion measured in two processes pairs.

### Process CPU and RSS

| Measurements | R4 referans | Aday |
| --- | ---: | ---: |
| Empty CPU, % | 0,43 / 0,48 / 0,57 / 0,57 / 0,57 (3) | 0,57 / 0,57 / 0,57 / 0,57 / 0,57 (3) |
| Free RSS, MiB | 119,86 / 119,89 / 120,03 / 120,03 / 120,03 (3) | 120,71 / 120,50 / 120,81 / 120,81 / 120,81 (3) |

Live CPU telemetry single paired running. Reference 29,60 s,0.78 CPU, 127,45 MiB RSS and 28 valid examples in the last 30 seconds. Candidate 29,80 s, 0,74 CPU, 127,53 MiB RSS and 28 valid examples in the last 30 seconds.

Raw logs, binary SHA-256 checksums, and ordered distributions are recorded under `build/roc-perf-001/resume-pairs/`.
