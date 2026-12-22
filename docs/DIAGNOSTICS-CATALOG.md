# Diagnostic catalog

## Data contract

`DiagnosticsCenter` takes only read snapshots that are broadcast from existing providers. Local line switch consists of the rules code and the target ID within the source. The first and last observation time, measurement time, the provider is generation, importance, validity, verification level and control proof are separate fields. The measurement fields are united in their names. The resulting generations are represented by zero. With reading and delay controls UTC, the GPU security end use and GPU timing intervals are evaluated with existing monotonic clock.

| Status | Anlam |
| --- | --- |
| `normal` | Related, valid control within its limits. |
| `informational` | The current observation or expected provider status. |
| `warning` | It requires a clear observation, policy or device limit review. |
| `critical` | The critical limit of sensor, HealthGuard critical policy, effective fan security intervention or SMART failure. |
| `unknown` | Measurement or proof are not enough to achieve a precise assessment. |

`missing`, `invalid`, `stale`, `unsupported`, `suspended`, `disconnected`, `access_denied`, `error`, `unavailable` and `valid` are valid/status codes. Specific support and observation are kept separately to the provider for Nitelik. The zero is displayed only when the measurement area is really published. The Bayat value will not be updated. The history will not be valid for example.

## Hardware and resource rules

| Stable rule | Source and border | Comment and subsequent review |
| --- | --- | --- |
| `cpu.temperature` | CpuMonitor CPU grade hwmon, thermal zone or external sensor return. 15 s. `_max` and `_crit` first can put the local policy earlier limit. 4 °C output hysteresis is used for CPU/GPU policy alert. | Sensor reading and HealthGuard policy. Physical fan action is not counted. Review measurement and cooling status. |
| `cpu.usage`, `cpu.topology` | `/proc/stat` and CPU sysfs. Usage uses 3 sampling intervals and topology uses 15 s. Usage at or above 95% for 30 s produces an informational entry. The entry clears below 85%. | Usage alone does not indicate a fault. Frequency and topology describe the visible logical processors. |
| `cpu.pressure`, `cpu.throttle` | `/proc/pressure/cpu` some avg10/60/300 and `core_throttle_count` in the current CPU sysfs collection. Only the same key set is compared to increased sample time and un resetted counters. | Printing and customised counter increase is evidence. Since the meter can be reproduced on the core, the processor events are not collected. Thermal cause is not removed from the frequency drop. |
| `memory.usage`, `memory.pressure` | RamMonitor reads `/proc/meminfo`, swap, zram, zswap, and `/proc/pressure/memory`. It uses 3 sampling intervals. Memory usage has informational thresholds of 95% and 85% with a 30 s window. PSI full avg60 warns at or above 10% for 30 s and clears below 5%. | The threshold does not score memory capacity or faults. PSI measures the share of time spent stalled. OOM records are reviewed separately. |
| `gpu.inventory`, `gpu.telemetry` | GpuMonitor is available UUID/DRM ID, ProviderRegistry and measurement evidence. 1.5 sampling range and delivery of the provider. NVIDIA SMI, AMD amdgpu, Intel i915/xe and general DRM. Temperature, VRAM, memory rate, fan and power measurement are processed only with the proof of support/transmittance. The `_max` and `_crit` limits of the appropriate hwmon channel are read from the same channel. | The VRAM rate is measured and based on total capacity. The memory shared by the driver is shown in separate scope. The fan telemetry does not mean the ability to control. The suspension does not produce the loss provider or the sample malfunction result. |
| `gpu.policy`, `gpu.safety` | Selected GPU's existing core example and HealthGuard setting. Successful Control1 status response or service notification for fan security intervention. | Local policy and service notice are separate observations. The actual physical control ability remain untrue. Even if the user hides the event, the fan lock and the HealthGuard notification rule works. |
| `storage.inventory`, `storage.filesystem` | DiscMonitor `/proc/diskstats`, available mount record and `statvfs`. 3 sampling range. 95% full warning, output under 90%. Only the transition to readonly in observation is alert. | The file system that is limited to the first example remains as information. The file system failure can not be distinguished from here with a muscular reconnection. |
| `storage.smart` | Open SMART reading on the current Storage Devices interface. DeviceManagement fixed `smartctl --json --all` call and last SMART proof, 5 min. Verified `smart_status.passed=false` critical. NVMe `critical_warning` alert if the bits are unfolded. Information on media error and endurance values. | The lack of vehicle/food is the unknown scope of the unrestrained ID or unreadable disc. The general score of the private SATA/SAS fields is not removed. Review the spare and driver details. |
| `battery.inventory`, `battery.capacity` | `power_supply` snapshot available from CpuMonitor. Separate battery IDs, AC, charging status, cycle, power and full and design capacity in the same energy/charge type. 15 s. | The ratio is aging observation. There is no universal battery thresholds. The absence of batteries is separate observations of unaccessible source and missing area. The provider policy on power/OEM displays can be seen. |
| `network.inventory`, `network.link` | The available NetworkMonitor `/proc/net/dev` and sysfs. 3 sampling range. Local counters have accumulation, the speed is displayed only if there is valid delta. Local target switch interface name and contains ifindex if known. | Link down and cumulative package losses are not the only service failure. The special address does not enter the MAC and link profile diagnostic report. The active network traffic is not generated. |

## System, service and platform rules

| Stable rule | Source and review |
| --- | --- |
| `system.environment` | HardwareProbe and SystemInfoProvider ambient class. VM or container observation information. `/proc` and sysfs weld visibility does not mean cgroup jeans. If physical system proof is not missing, the environment may remain unknown. |
| `service.inventory`, `service.unit` | Current SystemdProvider inventory. User and system requests are separate. Failed units produce warnings and `auto-restart` states are informational. `loadState`, `activeState`, `subState`, and `unitFileState` are observed locally. The validity window is 60 s. Loss of inventory access does not assign fault severity. |
| `service.restart` | The application is already conducted as a result of the provider of the systemd restart work. The diagnostic center does not start new business. |
| `kernel.compatibility`, `driver.module` | Driver Center up-to-date snapshot. Employee/next core, Secure Boot, module availability and signature counters. Passive Secure Boot or missing verification is not malfunction alone. Only pre-review evidence for the next core. |
| `kernel.journal` | JournalProvider local system journal, current boot, 24 hours and priority is up to 200 records in 0–4. Priority counts 0–3 and the OOM termination line of the core. Access is evaluated separately from the sample completeness and historical OOM. 5 min sample validity. The output does not contain raw message. |
| `ecosystem.sentinel`, `ecosystem.ro-store`, `ecosystem.ro-kernel`, `ecosystem.ro-repo`, `ecosystem.oem` | EcosystemCenter, AiRuntimeCenter and OEM snapshots. The installation, operation, accessibility and provider status is separate and information-oriented. The archiving plan of RO-Repo resource store is independent of local RPM repository IDs. The Ro-Infrastructure is broadcasting infrastructure. Ro-Infrastructure observation channel configuration and unapproved distribution status, Ro-Store carries navigation link in separate measurement areas. Local setting or IPC does not prove the trust of signature/jury. |

## Internal timing and control

- The `control.sampling` uses the existing GPU timer. The question time of the provider worker is separate measurements, according to the expected wake of the monotonic sample range of completed work and Qt timer. The published generation is separate from the last valid core GPU thermal sample UTC time, the observed sample last uses and the number of NVIDIA provider errors. GUI and daemon proof are in separate lines. Daemon value comes from a single-readed map added to the existing `GetFanStatus` response. The counters belong to the corresponding length.
- The `control.connection` is disconnected and reconnected through the current ControlClient connection. The first offline situation is unknown, eye-catching warning.
- `control.results` counts fixed result codes of existing client mutation results. `control.audit` refused authorization via up to 200 records with open user request and current `read-audit` authority, collects provider error and policy persistent error. Raw audit value does not enter the report. The service can be disconnected and reconnected. Client observation meters are not miss by daemon registration window.
- Daemon goal 250 ms while a GPU fan can be controlled, thermal fixture threshold 375 ms and D-Bus CTest duration is maintained as 60 s. Without such a fan, and for an NVIDIA card whose driver answers the 250 ms questions, the daemon runs `nvidia-smi` every second for a connected client and every 15 s otherwise, so a longer `sampleIntervalMs` is not a fault there. The root cause of the historical 552 ms event remains clear.

## Events and export

Warning and critical examples for the same rule/target are merged in one event. The current normal or information example solves the event. The missing evidence incident is unaffirmed. The separation of the target in full inventory is separate. If the level rises to the critique, the user interface is seen again. It is the local choice of session. The system does not look at whether the notification server reads and reads the message.

200 events per previous session are limited to 128 lines per source group. The external transfer preview prepares a snapshot. JSON and Markdown are written with local, atomic and user permissions from the same snapshot. narrow format values are used for the product and core version. The actual goals are replaced by the nicknames specific to the report. Local technical details, device paths, raw journal, audit details, user/host IDs, UUID, serial number and special addresses do not move to the file.

## Example exports

The fixture includes an anonymized [JSON report](roc-diag-001/example-report.json)
and [Markdown report](roc-diag-001/example-report.md).
