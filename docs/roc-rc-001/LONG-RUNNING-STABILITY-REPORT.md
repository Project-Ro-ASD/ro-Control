# Long-Running Stability Report

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

The sampleIntervalMs on daemon D-Bus in the measurement contract is the difference of the source monotonic capture stamps of the last samples released by GpuMonitor. The response range of the client and delivery moment of the couple are separate measurements. The telemetry query can not be taken back to a sample range jumped as it returns to the last generation. StaleSamples count the results that exceed the last delivery time of the workers. LastValidSampleUtcMs may indicate the previous valid sample.

## R3 raw record verification

The R3 run **FAIL** result is recorded under build/roc-perf-001-r3/final. The old fixture runner names the binary r2 in its soak input. The r2 and r3 copies in that directory share the same R3 Release SHA-256 checksum. The actual R2 comparison binary has a different SHA-256 checksum and resides at build/roc-perf-001-r2/final/r2.

| Olay | Raw evidence | Status |
| --- | --- | --- |
| Daemon 601 ms | Generation 5.140, daemon client from start to 1.285,198 s, timer 352 ms, query 2 ms | FAIL |
| Daemon 918 ms | Generation 5.492, daemon client from start to 1.374,005 s, timer 662 ms, query 7 ms | FAIL |
| Daemon, 2,919 ms | Generation 6,916 at 1,732.577 s after daemon client startup. Timer interval: 2,671 ms. Query time: 9 ms. | FAIL |
| GUI 2.918,07 ms | Main thread 3,112 ms CPU, QTimer delivery 2.918,001 ms wall and 2,801 ms CPU | BLOCKED |
| System observer | Ardlight monotonic records 4.074,276887 and 4.077,203024 s, range 2,926137 s | PASS, measurement available |

GUI probu process origin 2.344,612267652 s. The longest GUI range is approximately 4.074,264619–4.077,182693 s. Observatory gap is covered by GUI gap 2.906 s. The historical daemon client is not enough calibration to position the old daemon end in the common monotonic axis because it writes only relative elapsed. The close-time working context is compatible with common timing effect, with 2,671 ms timer delay and 9 ms query. The exact reason is **BLOCKED**.

After the event, guest CPU, memory, and I/O PSI some avg10 were 16.38%, 4.34%, and 4.34%. The GUI had no major page faults. A separate 889.29 ms GUI gap included about 0.33 ms of main-thread CPU time. Another 157.21 ms gap included 124.60 ms of GUI CPU time. One worker delivery took 25.16 ms of wall time and 5.80 ms of CPU time. The monitored Qt path saw no synchronous IPC call, and the daemon client recorded one NoReply. The additional 330 s R3 run used less instrumentation alongside a different load and provider. Instrumentation overhead was not measured in isolation. [R3 performance comparison](FINAL-PERFORMANCE-COMPARISON.md)

| Historical separate registration | Status | Evil |
| --- | --- | --- |
| 500 ms | FAIL | ROC-STAB-001 over load, slow provider query was measured. |
| 552 ms | FAIL | Parallel Debug authorization scenario. The exact cause remains unresolved. |
| 603 ms | FAIL | UI R2 authorization scenario. The exact cause remains unresolved. |
| 653,72 ms GUI | BLOCKED | R2 GUI, Control1 before reconnection. Event-based CPU/PSI missing. |

## R2 comparison window

R2 Release fixture 1.800 s, 7.200/7.200 generation, missing and quest sample zero. Sample range median/p95/max 250/257/362 ms. GUI 1.809,70 s, 60/60 route/rapor and maximum timer range 653,72 ms. R2 controlled daemon matrix applies, it is clear because of the GUI event. There were 423 ms authorization and 457 ms inventory violations in the previous Debug run, which is crotched with the compilation of R2.

## Controlled RC environment

New fixture operation Fedora 45 AArch64 QEMUCPU 0–1, offscreen software drawing, custom session data paths, read-only power fixture and fake 54 °C sensor. Guest cgroup starts for example, CPU jeans unlimited, throttling zero. This example does not determine the cgroup status of historical R3 run. The main machine CPU jeans, QEMU vCPU thread affinity/operable tail, host memory/I/O print and vCPU pauses do not have data. VM holder for reasoning at the same time host plan/QEMU allowed to collect the guest CPU/cgroup time series, PSI and process work/extinguishing time. Repeatable 30 minutes and at least two-hour additional window, 375 ms above each range, missing generation and bypass sample are stored. 250 ms daemon goal and independent physical security decision are monitored separately.

## Events from the Shared RC Monotonic Trace

The new daemon client record D-Bus observation moment monotonic. After this stamp daemonial broadcast instantly. GUI probu process origin 6.336,753601031 s.

| Observation | Monotonic and context | Status |
| --- | --- | --- |
| GUI 635,112 ms | Finish 7.312,331727 s. GUI CPU 156,022 ms and executable tail waiting 394,490 ms. QTimer event 600,500 ms wall and 155,436 ms CPU. | BLOCKED |
| Daemon 422 ms | Generation 3.915, observation 7.316,055729 s. Timer 168 ms, query 6 ms. nearby GUI gap 227,444 ms, finish 7.316,050856 s, GUI CPU 11,302 ms. | FAIL |
| Observer around the 422 ms daemon event | 7,314.713617 to 7,316.046456 s, a 1.332839 s interval. Guest CPU PSI some avg10 rose from 12.50% to 15.49%. Memory and I/O some avg10 were 0%. | PASS, measurement available |
| Daemon 381 ms | Generation 3.974, observation 7.330,773238 s. Timer 3 ms, query 116 ms. Soon GUI gap 100,108 ms, CPU 0,086 ms. System printing samples lasted about 1 s range. | FAIL |

The 635.112 ms GUI interval and the 422 ms daemon event occurred at different times. The separate delayed GUI provider was down from 7,310.911249 to 7,316.915738 s, with no reconnection in that interval. The GUI and observer were also delayed during the 422 ms event. The 381 ms event included a longer fixture query. The records show different sources of delay across events. A confirmed common cause remains **BLOCKED**.

## 30 minutes RC result

**FAIL**. Daemon 1.800,04 s complete. 7.198 neslin 7.194 was observed in the client. The rated generations 2.206, 3.901, 4.354 and 4.427. D-Bus reading error zero, quest sample six, delayed three ticks, discarded and the provider error zero. The measured sample range median/p95/max 250/259/422 ms. The saved threshold violations are 422 and 381 ms. The last generation of the jumped generations are not asked.

The GUI run finished in about 1,810 s. The 143 intervals above 40 ms had a median, p95, and maximum of 53.88, 158.57, and 635.11 ms. The final 30, 60, and 300 s windows contained 25, 50, and 250 CPU observations. Final RSS was approximately 154.33 MiB and final mean CPU usage was 2.38%. All 60 Drivers transitions and all 60 report preparations completed. The delayed provider was stopped and restarted 25 times. The GUI recorded 25 disconnections and 26 connections, including the initial connection. The maximum observer interval was 1.333 s. The process exited with code 0. The daemon timing budget result was **FAIL**.

Evidence build/roc-rc-001/soak-01, source d26e575 and Release SHA-256 cd943cff4369c2d8f2cfc81534f0936f15afe1ade11d628bb8ea6c238d16b29a. Two-hour additional run**NOT TESTED**. In this VM, the threshold was rejoined in 30 minutes. The longer result is a broadcast mark and host/QEMU individually evaluated with correlation. Physical independent protection **BLOCKED**.

## daemon record of the last candidate

`RO_CONTROL_TEST_THERMAL_RECEIPT=1`Starting from daemon installation, the example saves the generation for each post trial. A single record shipping carries monotonic millisecond stamps for workers capture, main cycle delivery, thermal processing return and broadcasting return. The Query and timer times are divided into delayed tick and thrown result meters, thermal validity and stale flag. Thermal processing stamp FanController and HealthGuard measures the return of calls. Physical RPM or device response remain outside this measurement. Separate `GetFanStatus` gives queries IPC observation time.

Maximum number of records 32.768. When it is completely filled, overflow meter increases for new records. There is no intermediate example writing I/O. The output test is taken when daemon is closed with normal SIGTERM. SIGKILL prevents half output, missing generation and complete acceptance of tasting. The analysis tool takes start and finish monotonic milliseconds and implements 375 ms limit. [Analiz tool](../../tools/roc-perf/summarize-thermal-receipt.py)

### Time correlation by VM owner

1. The right libvirt domain on the host, QEMU PID, VM configuration and real vCPU affinity are saved. The main machine for the experiment is lost workload and other VMs. Manual VM stop during the run, snapshot, pause or non-reboot.
2. In the start and end of the run in Host and guest, write UTC, monotonic clock, boottime and boot ID. Host and guest directly synchronise monotonic resets. Take host post/yr stamps of guest measurement message for watch mapping and place the event in the measured delay range.

   ```sh
   python3 -c 'import time; print(time.time_ns(), time.monotonic_ns(), time.clock_gettime_ns(time.CLOCK_BOOTTIME))'
   cat /proc/sys/kernel/random/boot_id
   ```

3. Watch domain lifecycle and task placement in separate readers at Host. `QEMU_PID` is the QEMU process ID of the right domain. Save the outputs of commands to the experiment directory.

   ```sh
   virsh event --domain "$VM" --event lifecycle --loop --timestamp
   virsh vcpupin "$VM"
   ps -T -p "$QEMU_PID" -o pid,tid,psr,stat,comm
   cat "/proc/$QEMU_PID/cgroup"
   cat /proc/pressure/{cpu,memory,io}
   ```

4. Host’ta CPU cgroup `cpu.max`, `cpu.stat`, `cpuset.cpus.effective`, `memory.events`, `io.stat` with vCPU thread `schedstat` Save their differences with 1 s range around the event. The authorized host operator collects limited scheduler permission according to affected vCPU TIDs. Raw host traces are compared using UTC anchors with guest GUI, daemon and observer tracks.
5. During Suspend, boottime and monotonic difference, to boot ID for guest recall, look at lifecycle event for QEMUrem, vCPU wait for host planning and throttling difference. The user has no exact UTC or lifecycle record for the previous VM close/drug notification. It stays as possible explanation to about 2,92 s R3 event. 422 ms and 381 ms RC events are not assigned to the same reason.
6. 30 minutes of record is examined with every generation, zero-flow and sample validity within its scope. Historical FAIL records are protected. If the same deviation is observed again without the Host proof, the next experiment goes to the physical Linux and independent sensor plan.

### Additional correlation with R3 guest logs

The 14 December guest boot ID was `473f64c26497454ea7cc3356f06d8f75`. The R3 GUI gap ran from 4,074.264619 to 4,077.182693 s. The observer resumed at 4,077.203024 s. The guest journal recorded the first relevant SPICE agent event at **4,077.223951 s**, the Virtual-1 device information at **4,077.247681 s**, and the PowerDevil DRM change at **4,077.305831 s**. The first SPICE event followed the observer’s return by about **21 ms**. This timing is consistent with the reported virtual display or VM intervention. The same boot contains no kernel suspend/resume or fresh guest boot entry for that interval. Chrony reported forward clock jumps at separate monotonic times, 1,499.431 and 3,750.811 s. Host lifecycle logs are required to distinguish a guest display client reconnect from host scheduling or a QEMU pause/continue event. This correlation does not apply to the later 422 and 381 ms RC events. Evidence record (`../../build/roc-rc-001/closure/r3-vm-guest-correlation.log`).

### Final 30-Minute Run · FAIL

The `d0ebf74` daemon ran for **1,800.08 s** on Fedora 45 AArch64 QEMU, CPU 0–1, with private D-Bus and a simulated sensor. The final record contained **7,195/7,195 generations** and **0** overruns. The measurement window contained 7,194 generations. The D-Bus client observed 7,194 generations and missed 5,709 between reads. The daemon recorded those samples. The median sample interval was **250 ms** and the maximum was **1,088 ms**. All published records were captured. There were 0 invalid publications and 4 expiry counts between samples.

| Generation | December / timer / query | Other observations |
| --- | --- | --- |
| 5.600 | 1.088 / 823 / 13 ms | Worker tail 6 ms. GUI gap 920,649 ms, GUI CPU 0.196 ms and executable tail 3,773 ms. |
| 5.696 | 480 / 221 / 14 ms | GUI 256,208 ms. Observatory maintained approximately 1 s ranges. |
| 5.710 | 780 / 531 / 2 ms | GUI 727,255 ms, observer 1,472 s. |
| 5.771 | 451 / 0 / 208 ms | Queries maximum 208 ms. Worker delivery in the same monotonic milliseconds. Soon GUI 212,100 ms. |

The first three incident timer timer is mainly, the final event provider query. All the running maximums worker queue 12 ms, 10 ms from the end to the main cycle, 2 ms from delivery and 10 ms from the end to the thermal handler return. GUI 1.809,5 s, 60/60 Drivers and 60/60 report preparation. The delayed provider stopped for 25 times and reconnected. GUI last RSS 153,21 MiB, 9 threads, CPU average 2,16. Guest start cgroup jeans `max`CPU throttle meter 0. Common host scheduler and QEMU The trace is not available. Longer than 2 hours again **NOT TESTED**. As the same VM has been reconstituted, it is done on cycle, host correlation or physical Linux.

- Daemon record analysis ( `../../build/roc-rc-001/closure/soak-1800/receipt-summary.json` )
- GUI, client and system observer analysis ( `../../build/roc-rc-001/closure/soak-1800/client-and-gui-summary.txt` )

The cgroup gas meter, which was sampled in the guest observer, 0. GUI RSS in the first example 124,79 MiB, median 151,20, the highest 153,21 MiB. GUI remained in the 8–10 thread range. Daemon RSS 47,06–47,79 MiB, thread count 6. `/proc/<pid>/schedstat` main thread-based work/extinguishing differences GUI about 34,995/16,683 s, daemon 9,304/9,378 s. These guest counters. Two large GUIs leave the role of the CPU with very low-looking CPU, allowing the CPU to be used to be used to beside with a very low range of the CPU and the CPU.
