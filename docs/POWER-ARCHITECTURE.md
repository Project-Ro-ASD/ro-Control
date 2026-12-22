# Power and thermal management architecture

## Component inspection

| Component | Data and responsibility | Transaction authorization, limit and error behavior |
| --- | --- | --- |
| PowerController | PowerProfiles instant status, ro-Control local preset selection, available NVIDIA power telemetry and limits. GUI example ControlClient vekili. | The profile is replaced only through the provider API. The GPU limit is the ongoing mode and time of the clock. The open limit request is subject to existing authorization and target controls. The former NVIDIA index and the readback is monitored as P1. |
| FanController | hwmon RPM/PWM, NVIDIA and existing OEM ways, fan ID, automatic/manual mode, curve, ramps and hysteresis. | Current target, authorization and feedback contract. It stops producing manual commands at the unpassed GPU temperature, automatic fashion return for the influential manual adjustment. Reading/write adaptability remain error. |
| HealthGuard | Current thermal measurement, threshold and security events connected to CPU temperature and GPU ID. | Security intervention walks from the current FanController connection. Profile selection, user alert preferences and diagnostic appearance do not change the settings of this protection. |
| GpuMonitor | NVIDIA provider, DRM/sysfs and hwmon. Multiple cards, UUID/PCI, telemetry validity, time and generation. | Measurement and proof of choice. In the hanger, the verification drops for the missing or changing device. The GPU frequency does not give thermal restriction evidence alone. |
| CpuMonitor | procfs, cpufreq policy/topology, hwmon/thermal and powercap energy fields. | Measurement. Package strength is estimated with the difference and sample time of the meter. Non-stop counter remains as a missing evidence of missing topology or policy information. |
| HardwareProbe and ProviderRegistry | PCI/DRM, DMI, sysfs ties, modules, tools and provider’s ability/stop level. | Read-only discovery. Hardware ID, drive bond, telemetry, control ability and physical verification are kept independently. |
| OEM Device Center | DMI model match, available ASUS provider, sysfs and provider D-Bus features. | Verification per product and feature. Charging threshold and fan features are limited to OEM proof and current user authority. |
| Desktop Controls and Device Management | Logind/backlight, desktop audio provider, PowerProfiles and readable power_supply/hwmon observations. | The system service under the desktop applies its own authorization. Provider timeout, readback error and missing telemetry separate situations. |
| ControlClient and Control1 | The version D-Bus vekili, the current situation is JSON and the structured process result. Legacy bridge is maintained. | The Polkit action is required to control. The connection loss goal is invalid. The profile process responds to delay from existing interface. |
| PolkitAuthorizer and PolicyStore | D-Bus caller ID, authority, target generation, machine policy settings. | Authorization rejection is cut before transportation. The policy spell goes through the single row workers and atomic file verification available. |
| DiagnosticsCenter | Validity, time, generation, importance, event history and privacy eligibility. | Provider access for PowerProfiles is processed as batch evidence of option count and unaffirmable feedback. The name, raw error and user request are not exported. |
| Power view | Power section inside `SystemPage.qml`. Profiles, component power, batteries and hwmon. Monitor and tray monitors verified profile. | The provider shows the options it offers. Fan and OEM audits are subject to their own authorization on their pages. Feedback and return alerts are textarily. |
| systemd units | The system service uses `Type=dbus`, `Restart=on-failure`, and a 3 s restart delay. The user service is a graphical-session bridge with `Type=simple` and a 5 s restart delay. | SIGTERM is forwarded to Qt shutdown. Returning to automatic hardware control after service loss, a kill, or an event-loop stall requires verification on physical hardware. |

For Linux interfaces and product scope [conventional matrix](POWER-COMPATIBILITY.md). [ROC-SEC-001](AUTHORIZATION.md) for existing privilege and target controls.

## Common data contract

| Field | Source and meaning |
| --- | --- |
| Hardware ID and physical verification | ProviderRegistry, HardwareProbe, corresponding GPU or fan target. System profile machine is a provider action. Physical acceptance is kept separately from existing device evidence. |
| Provider ID | Profile observation `providerId` and Control1’de `systemPowerProvider`. Benzersiz D-Bus The connection name is kept in memory during the process. |
| Measurement and control capability | `providerAvailable`, `profiles` and `selectableSystemPresets`. Telemetry capability remain in separate contract based on source. The list of profiles contains actions that only advertise the provider. |
| Current system policy | `ActiveProfile` area `activeProfile` and `systemPowerProfile`. Previous local `powerPreset` is separate selection record. |
| User request and provider acceptance | `operation.requestedProfile` saves `providerAccepted`. D-Bus response. |
| Applied profile and feedback | `appliedProfile` is produced only if the same owner is matched with the target to read back. `readback` carries out evidence of match, dispute, invalidation and unaccessibility. If the process remains uncertain, success is not dried with the adjustment of the new owner. |
| Competence, transaction and persistence | `authorization` is `result` and `persistence`. If the user comes from Control1, ro-Control Polkit result is separate IPC layer. At the end of local policy writing, `policyPersistence` is added. |
| Secure return | `rollback=unverified` when it cannot be returned. A second Set call to the same profile or write to another goal is not produced. |
| Sample time and generation | The power snapshot exposes `sampledAtUtcMs` and `generation`. Control1 exposes `systemPowerProfileSampledAtUtcMs` and `systemPowerProfileGeneration`. Diagnostics treats the profile as stale after 60 s. Time and generation describe the observation within a process. |

The profile discovery evaluates the modern D-Bus name first and examines the old API if it does not have modern name. When it responds incorrectly, there is no other island redirect. Preliminary review does support control with `Profiles`. Writing and reading goes on the unique name of the starter. After IPC authorization control, this profile path does not run the NVIDIA command specific to hardware. The third party may change the profile too. So the successful Set and matching feedback is only verification for observation moment.

## Thermal safety and life cycle

- GPU thermal target 250 ms while a GPU fan can be controlled (NVIDIA cards are asked through NVML, not `nvidia-smi`), fixture ceiling 375 ms and D-Bus CTest limit 60 s. Profile D-Bus calls are walking in separate workers from the daemon event cycle. Periodic NVIDIA power query also walks in the worker and the result starting before writing a power is not applied later. In the daemon this query follows a GPU sample, at most every 3 s, so that nothing disturbs the card between two samples.
- Daemon D-Bus does not invalidate the profile observation in the logind sleep/sleeping events. The wake up protects the current `handleSystemResume()` path and GPU measurement renewal. The transaction in the flight is invalidating the success observed in the generation change. A transaction delivered to the external service cannot be taken back.
- Battery and adapter examples are read on page opening and open renewing. Adapter, separate batteries and environmental unit filters are separate data. The missing sensor or battery information does not create critical malfunctions per itself. Bayat data does not produce automatic profile decision.
- FanController destructive in SIGTERM has previously tried manual writing, deleting the current automatic control return. SIGKILL may not work destructive in power loss or event cycle lock. Restart delay and should be verified on the model basis of what physical adjustment is during re-extinguishing.
- `WatchdogSec` and `sd_notify` available service is liveness options. Available unit `WATCHDOG=1` does not feed. The system can terminate and restart the watchdog process. For the safe physical return, firmware/EC auto control, independent kernel or platform protection, and malfunction injection on model. Physical fan and power risks are open as P1. [systemd service life cycle](https://www.freedesktop.org/software/systemd/man/latest/systemd.service.html) · [logind D-Bus](https://www.freedesktop.org/software/systemd/man/latest/org.freedesktop.login1.html)

## Persistent, partial result and safe return

ROC-SEC-001’s partial result can fail to local typing after applying the provider setting for example. Control1 is now validated next to the error code, `appliedValue` carries `policyPersistence=failed` and `rollback=unverified`. Local policy spell does not verify the setting tank of the external provider. It requires a separate step to prove that the setting is applied physically by the drive or platform. The provider has to write the old value again when it does not provide secure conditional return, can breach the target or simultaneous policy.

The old NVIDIA control way of direct hardware limit transactions remains separate. After accepting the provider command, the continuity of the hardware actually applies and the same PCI/DRM/hwmon target is within the scope of P1 physical acceptance. D-Bus provider and Polkit authentication do not close this open physical risk.

## Energy and policy

CPU package power is derived from the difference and sample range of energy meter. The GPU watts and battery is the measurements of `power_now` provider. The battery is based on energy with instant speed and can be slipped in load change. The package has different scope and time of GPU and battery measurements. The socket consumption needs physical AC and battery measurements for long-term savings percentage or battery life increase. The game and AI automation ROC-PERF-001 and ROC-AI-001 remain within the scope.
