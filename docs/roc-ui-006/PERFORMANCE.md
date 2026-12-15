# Performance verification

Fedora 45 aarch64, Qt 6.11.2, offscreen software drawing. Previous ROC-AI-001 Release duo was stored at the beginning of work and verified with SHA-256. The application is up to the first `frameSwapped` event from the start measurement process. The idle CPU measurement 3 s warming after 7 s processing meter difference. The statm sample at the end of the same window. The default window 1280×800 logical pixels and 100% scale.

| Measurement area | Home |
| --- | --- |
| First square, idle CPU/RSS, peer sample comparison | PASS |
| The first square and square range in 36 routes change | PASS |
| Reduced Motion square measurement and resize | PASS |
| Short work on live CPU drawing | PASS |
| Physical GPU, natural refresh rate, Wayland and long-term energy | BLOCKED |
| Kurulu daemon CPU, RSS, GPU maliyeti | BLOCKED |

Thermal fixture with privilege is independent of GUI drawing performance. 250 ms target, 375 ms fixture threshold and 60 s D-Bus CTest limit is maintained.


| Empty Comparison (three alternate pairs) | ROC-AI-001 | ROC-UI-006 |
| --- | ---: | ---: |
| First square media (interference) | 311 ms (251–379) | 289 ms (258–429) |
| Empty CPU media | %0,57 | %0,71 |
| Empty RSS media | 113,54 MiB | 114,76 MiB |

RSS difference about 1.22 MiB. CPU difference is about one meter step of this measurement. The first square spacings are overlapped. Three running is insufficient for statistical performance recovery decision. The tests were alternately in the same session.

## Routing and Rendering

Each binary has three times the same 12 routes. There are 300 ms between the passages. The width in each sixth selection changed between 1024 and 1280. The first square has been between the route request and swap. The square range includes consecutive swap events observed in 240 ms from the choice alone. The first swap is kept separately. The faces were calculated by the nearest top row method.

| Measurements | ROC-AI-001 | ROC-UI-006 |
| --- | ---: | ---: |
| Rota ilk kare, n | 36 | 36 |
| Rota ilk kare ortalama / p95 / p99 | 19,77 / 103,16 / 162,80 ms | 22,14 / 92,26 / 191,93 ms |
| Ardlight swap range, n | 182 | 538 |
| Ardlight swap average / p95 / p99 | 11,71 / 33,78 / 183,92 ms | 12,05 / 19,66 / 25,71 ms |
| Range on 16.7 ms | 15 | 120 |
| Range on 33,3 ms | 10 | 0 |
| Longest consecutive range | 192,69 ms | 29,63 ms |

The motion has produced more squares added. The changing number of squares directly blocks interpretation like GPU times. The first Drivers opening went from 162,80 ms to 191,93 ms. The hardware media outputs from 12,70 ms to 28,23 ms, and each hardware selection is in the same step with resize. These differences did not be decomposed until the stage chart is allowed. Examine the route and resize is covered by ROC-PERF-001.

| Live CPU chart (about 20 s running) | ROC-AI-001 | ROC-UI-006 |
| --- | ---: | ---: |
| Current CPU example | 19/20 | 19/20 |
| Eyesed square | 82 | 102 |
| Ortalama CPU | %0,70 | %0,86 |
| Latest RSS | 119,86 MiB | 121,41 MiB |

Live sampling acceptance **PASS**. Long-term operation and separate animation CPU/GPU cost **NOT TESTED**. Local CPU samples were protected when system bus holder changed. Daemon fixture max under 375 ms limit.

Raw logs are under `build/roc-ui-006/*-frames.log`, `*-live.log` and `same-*-idle-*.log`.


The Reduced Motion run captured first frames for 36 routes. The mean first-frame time was 21.45 ms, p95 was 125.95 ms, and p99 was 194.01 ms. The 179 consecutive swaps had a mean interval of 11.52 ms, a p95 of 41.70 ms, and a p99 of 190.65 ms. Nine intervals exceeded 33.3 ms. The 179 intervals, compared with 538 in the run with motion enabled, indicate that transitions produced fewer intermediate frames. Fixed-refresh-rate and screen-recording acceptance remains open.

Numerical performance runs were made with the LTR GUI duo before the last change, which corrects the only RTL time tag settlement. Separate visual and automatic verification were executed for the final RTL correction.

## ROC-UI-006-R2

Reference `b90e350` Release duo, candidate second round Release duo. Fedora 45 aarch64, Qt 6.11.2, offscreen software drawing and 100% scale. The first frame measurement from Qt starting call to the `frameSwapped` event. The first frame available is located with visible window, and the size is the first swap that carries large active page from scratch. This measure does not contain live telemetry waiting time. The timing of the item is available from the selection to the same conditions of the active item. It can also be seen before the initial modification.

| Five-recycled simultaneous sample | First round reference | R2 |
| --- | ---: | ---: |
| First swap media and range | 263 ms, 261–438 ms | 273 ms, 259–305 ms |
| First available swap media | 263 ms | 273 ms |
| Empty CPU media, 3 s warming and 7 s window | %1,43 | %2,00 |
| Empty RSS media | 114,38 MiB | 114,63 MiB |

The route workload selected 12 routes five times in a fixed 1280 × 800 window. The resize workload applied 60 transitions between widths of 1024 and 1280 with Overview open. Swap events were collected for 240 ms after each event. The first swap was tracked separately and percentiles used the nearest-rank method.

| Workload | Media to be prepared | First swap median/p95 | Ardlight swap n | Ardlight swap p95/p99 |
| --- | ---: | ---: | ---: | ---: |
| Referans, hareketli rota | 7,59 ms | 29,12 / 49,56 ms | 803 | 19,41 / 27,17 ms |
| R2, hareketli rota | 7,57 ms | 27,72 / 51,03 ms | 799 | 19,95 / 26,22 ms |
| R2, Reduced Motion rota | 7,60 ms | 25,54 / 58,02 ms | 251 | 60,37 / 181,54 ms |
| R2, movable size change | 0,24 ms | 20,37 / 29,28 ms | 920 | 21,11 / 75,66 ms |
| R2, Reduced Motion size change | 0,24 ms | 22,86 / 29,60 ms | 160 | 113,09 / 173,40 ms |

| Route measurement | Referans | R2 |
| --- | ---: | ---: |
| Drivers cold first swap | 185,51 ms | 183,99 ms |
| Drivers hot first swap media (four choice) | 20,07 ms | 18,58 ms |
| Hardware cold first swap | 123,14 ms | 137,31 ms |
| Hardware hot first swap media (four choice) | 47,86 ms | 48,45 ms |

162,80 → 191,93 ms Drivers in the first round and 12,70 → 28,23 ms Hardware numbers belong to different workloads. The R2 fixed-sized peer workload was measured similar to drivers cold opening. In the single cold sample for hardware, 14,17 ms was noticed. Hot samples are close. Drivers cold R2 call 177,26 ms and first swap 183,99 ms lasted. 129,56 ms for hardware and 137,31 ms were measured. Most of the delay in this run was selected in the previous synchronous route selection and page preparation. One sample and four-forward recovery.

The first route and resize swap medians in Reduced Motion close to the open condition, the number of consecutive swaps was marked. Some subsequent swap events came with 195,00 ms. The similar length ranges seem to be seen only in window sizing, the former finder could not be explained by the creation of the lonely page. Due to the reduced number of squares, these ranges can not be interpreted as the rendering time. On offscreen software operation, these lines can not be interpreted as the rendering time. `QSG_RENDER_TIMING=1` detailed scene did not produce graph phase times. QML Profile print and GUI/render thread horsef **NOT TESTED**. Physical GPU, natural refresh rate and 60 FPS **BLOCKED**.

## ROC-UI-006-R3

The reference was reconstituted as the local Release from the `origin/main` tree (`2765d7e`) verified with ROC-STAB-001. The historical STAB duo was not available in this working tree. Reference SHA-256 `aec1ac6e6aac1f772df42e61d6102d4d8597781e6109c5270a3f9700c65b7fd4`, R3 SHA-256 `5121b5aadebc44b1096be5a362f22248fe7d0fa43b4c0c0d27adca0191410875`. Qt 6.12.1, software drawing, CPU 2–3, separate XDG directories. Starting threeer examples, seven seconds sample window in idle. No reference and different slices of charge could be measured for the machine.

| Measurements | Referans | R3 | Karar |
| --- | ---: | ---: | --- |
| First square and first available square, median | 375 / 375 ms | 428 / 428 ms | PASS (moulder) |
| Empty CPU / RSS, median | %1,29 / 120,41 MiB | %2,00 / 120,98 MiB | PASS (moulder) |
| 60 routes pass, command / first swap median | 1,36 / 9,32 ms | 5,34 / 16,66 ms | PASS (moulder) |
| 60 Reduced Motion route pass, command / first swap | 1,29 / 8,76 ms | 6,82 / 18,97 ms | PASS (moulder) |
| 60 window sizing, first swap | 4,74 ms | 14,10 ms | PASS (moulder) |
| 60 Reduced Motion sizing, first swap | 4,91 ms | 15,95 ms | PASS (moulder) |
| Live CPU telemetry, approximately 20 s | 19 valid samples, 0.61% CPU | 20 valid samples, 1.95% CPU | PASS (sample flow and measurement) |
| Specific dialog/popup square times and GUI thread pulse | OEM sample frames and QML status times | OEM opening/off clips | NOT TESTED (infused monitoring) |
| Physical 60 FPS | Softwareal swap samples | Softwareal swap samples | BLOCKED |

The route command measurement is the synchronous part of the `requestedPageId` adjustment. The first available route view, loaded and positive size confirms the active element. The telemetry sampling and physical fluidity have separate criteria.

| Rota | Referans ilk komut / ilk swap | R3 ilk komut / ilk swap | Hot first swap media, reference → R3 |
| --- | ---: | ---: | ---: |
| Hardware | 132,78 / 138,43 ms | 157,80 / 163,56 ms | 14,46 → 24,48 ms |
| Drivers | exceeded 249,37/measure window | exceeded 258,25 / measuring window | 9,18 → 13,22 ms |
| Live Telemetry | 26,66 / 32,58 ms | 22,79 / 28,23 ms | 9,63 → 16,83 ms |

The big part of the hardware first swap time comes to the synchronous part of the route adjustment. Drivers first command exceeds 240 ms swap sample window in both pairs. As ROC-PERF-001 input `src/backend/system/controlclient.cpp` in `m_bus.call(..., QDBus::Block, timeoutMs)` and the first route load chain can be monitored synchronous QML/provider work. This measurement did not separate the GUI thread block time per call. The difference caused by R3 sources**NOT TESTED**. Raw measurements under `build/roc-ui-006-r3/perf/`.
