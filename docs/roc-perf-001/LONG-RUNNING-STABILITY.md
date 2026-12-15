# Long-Running Stability Report

| Running | Conclusion | Evil |
| --- | --- | --- |
| 30 minutes visible → hidden → visible telemetry | **PASS** (divided binary) | 1.809,7 s,out 0. History is the most 300 lines. The last 30/60/300 s window is 30/60/300 valid sample. |
| Hidden View | **PASS** | 2.684 swap. The same number remained until it is shown again. In the first record after the return 1, 10 current CPU examples in the next record. |
| Number of RSS and workers | **PASS** (bu iz) | Visible measurements 126,31–129,25 MiB. Latest RSS 126,80 MiB. It was not observed to be constantly rising in hidden and recent visible sections. 8 process threads in the last example. |
| Process CPU | Measurement **PASS** | The full-run average was 1.71%. Visible live telemetry is a separate workload from the idle CPU comparison. |
| CPU competition and 512 MiB memory load | **PASS** (375 ms fixture) | Release/Debug passed thermal continuity and 900 ms power provider delay tests on each load. Memory load is assigned to the touched resident, cgroup reclaim guarantee. |
| Multi-hour soak, real-opening and model inventory change | **NOT TESTED** | There are no separate results for these scenarios. |
| Rebuild with the last profile write gate for 30 minutes | **NOT TESTED** | 30 minute dual, last application profile and hardware cache changes were compiled before. |

The trial for the first long time was cut in about 630 s when the script ends. The current 1.809,7 s running is completed in separate process. The candidate SHA-256 `637e706a9bdfa88fcaefddd546af1757d1a88c17d130cfc3d4f8cab4532b5e9e`. Raw track `build/roc-perf-001/verified-soak/candidate-soak.log`. Pressure samples `*-cpu-psi.log` and `*-memory-psi.log`, thermal max `*-thermal.log` files.
