# RC Handoff Checklist

R2 source base `7d936eb`, PERF-001 `28e5e88`, R4 `4296b66`. [R3 technical report](../roc-rc-001/FINAL-PERFORMANCE-COMPARISON.md)

| Accepted gate | Status | Proof or subsequent verification |
| --- | --- | --- |
| R4, PERF-001 and R2 source chain | **PASS** | R4 was reconstituted from the source archive. PERF-001 and R2 paired abstracts with previous records. R3 working tree and the last double summary are registered in the report. |
| Local application performance | **KABUL BATH** | The first square, CPU and full inventory in ten matched round improved according to R2. 9,63 ms from the first square PERF-001 gradually. Some routes and report delays have increased RSS and daemon CPU in idle. Measureable borrowers in R3 report. |
| Nihai otomatik regresyon | **PASS** | R3 Release and leak control open ASan/UBSan CTest 32/32. QML and DriverPage on four scale, CoolingDialogs 7/7, Python 16/16. EN/TR/DE/ES catalogs 1.739/1.739. |
| 30-minute GUI stability | **OPEN** | R3 ran for 1,800.1 s and completed 59/59 routes and reports. The maximum GUI interval was 2,918.07 ms. The root cause of the earlier 653.72 ms interval remains unresolved. |
| 30 minute daemon continuity | **FAIL** | In R3, 1.800,06 s, 7.183/7.186 was observed in the generation. The sample ranges of 601/918/2,919 ms exceeded 375 ms acceptance limit. The pause of Daemon and GUI together was transferred to ROC-RC-001. |
| 375 ms thermal fixture matrix | **PASS** | R3 Release and ASan/UBSan 12/12 running, largest broadcast range 278 ms. |
| Cold file cache, multi-hour durability | **NOT TESTED** | Verification in separate conditions. |
| Application ID, preference and profile life cycle | **PASS** | D-Bus and pidfd fixture. Includes the patrol and thermal priority with Daemon. |
| Live GameMode, TuneD PPD and automatic profile application | **BLOCKED** | The actual service and the process of the same user. Observation mode before physical acceptance. External hold and GameMode can not be touched to the records. |
| True NVIDIA, AMD, Intel and OEM | **BLOCKED** | Reread and repeatable control acceptance for each provider and hardware/firmware combination. |
| Physical AC/battery, Polkit/SELinux and Secure Boot | **BLOCKED** | Separate acceptance of the board production image and policy. |
| P0 independent physical thermal protection | **BLOCKED** | Daemon stall and kill, firmware/EC/kernel control, automatic fashion switch, temperature and RPM. Stop production distribution, which includes manual control. |
| Thermal sensor, device and provider life cycle | **BLOCKED** | Physical bypass/losing sensor, wrong device, external provider exchange and suspended/resume. |
| Live Sentinel runtime and inference | **BLOCKED** | IPC 1.1 compatibility in fixture. Independent application and its hardware discovery current architecture. RO-ASD add-on API, metadata contract and live add-on test is expected. At the end of the SEN-MDL-002 road map. |
| Plasma Wayland, physical GPU, KNoteification and accessibility | **BLOCKED** | Save with minimum two refresh speeds and real screen reader. |
| GameMode open/closed for Native/Proton | **BLOCKED** | The same driver/game, stage, resolution, power supply and warming. Frame time with FPS, temperature, load and separate power meters. |
| General RC and product acceptance | **BLOCKED** | P0 is open to accept physical acceptance, long run deviations, live ecosystem integration, and the adoption of local performance consignments. |

250 ms daemon study goal is 375 ms fixture acceptance, 60 s D-Bus and 30 s QML limits are monitored separately. 500 ms in ROC-STAB-001 for example, slow query. The exact reasons for historical 552 and 603 ms deviations are obvious. Risky physical verification is carried out by the user with approved procedure and independent safety observation.

## ROC-RC-001 distribution doors

| Strateji | Karar | Closing evidence |
| --- | --- | --- |
| Complete version of physical control acceptance | **BLOCKED** | P0 independent thermal protection. Daemon stall/kill and suspended/resume during firmware/EC/kernel protection, sensor loss and wrong device, automatic fashion turn, independent temperature and RPM measurement. Recover physical feedback and operator under the supervision of the device, driver and firmware combination. Production Polkit/SELinux/Secure Boot verification. |
| Read-only preview | **BLOCKED** | Separate package and service configuration. Control1 and legacy D-Bus, CLI, daemon start, and GUI close mutation entries directly in calls. The auxiliary program takes mutation actions and corresponding Polkit permissions from the package. Prevent permanent/legacy policy, profiles and timed processes to produce device writing. |

Use the board package and upgrade path in preview verification. With authorized and unauthorized callers, fan/PWM, curve, power limit, clock offset, power profile and driver/firmware, privileged actions like all inputs. Monitor sysfs and auxiliary commands calls in the old manual setting and restart tests. After passing, the former daemon, legacy service and helper remains are also supervised. Auto fashion return ROC-RC-001 for a device that is up in manual mode is not visible to the device ID and real RPM in physical acceptance and is not a positive test for the GUI.

## ROC-RC-001 tracking record

Source R3 in local d26e575 commit and active RC branch. [ROC-RC-001 result report](../roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md) contains current regression records and decisions. [Nihai matrix](../roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md) · [Open broadcast obstacles](../roc-rc-001/KNOWN-ISSUES-AND-RELEASE-BLOCKERS.md)
