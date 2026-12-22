# Security & Thermal Safety Risk Register

250 ms daemon target while a GPU fan can be controlled (through NVML on NVIDIA cards), 375 ms fixture acceptance, 60 s D-Bus and 30 s QML limit is valid. HealthGuard Invalid and distinguishes the sample of the bay. The worker pool separates the sampling path from authorization and provider waiting. FanController and PowerController is dependent on identity and recall contracts. These execution paths depend on operating system timing. SEC · [PWR](../POWER-COMPATIBILITY.md) · [STAB](LONG-RUNNING-STABILITY-REPORT.md)

| Kimlik | Risk and software proof | Status | Responsible and close |
| --- | --- | --- | --- |
| P0-01 | Stall, SIGKILL and unforeseen outlet can be cut automatically in the user area. | BLOCKED | Safe protection in each supported combination with Provider/EC/firmware, independent temperature and RPM. |
| P0-02 | Fan Auto feedback is open in fixture, physical RPM and external provider change. | BLOCKED | OEM/GPU and FanController, independent RPM, Auto and provider patrol, write and reverse reading loss. |
| P1-01 | pidfd directly connects the signal to the process object. With the numerical PID, it remains race between the influence of control and the call of some and privileged helper. | BLOCKED | Process provider/helper closure of interface or risky way connected to the same object. |
| P1-02 | PCI/DRM/GPU/hwmon/storage identifier reuse. The fixture exercises device generation and delayed authorization. | BLOCKED | After a physical hot-plug or suspend/resume, verify that the daemon and provider reject a changed target and leave the wrong device untouched. |
| P1-03 | The setting can be applied and the policy record fails. The profile fixture informs the active value, persistent error and unapproved rollback separately. | PASS | Software error notification. Physical return is within P0-02 and P1-04. |
| P1-04 | Physical feedback loss, external control change, loss of false generation or provider. | BLOCKED | Fan/power provider, return to safe state without writing incorrect success and old policy. |
| P1-05 | Bayat/valid sample, delay inventory and authorization fixture. | PASS | HealthGuard. P0-01 is applied in actual sensor loss. |
| P1-06 | SIGTERM and suspend/resume behavior depend on the provider and authorization state. | BLOCKED | Verify actual Auto mode and sample generation on physical hardware and under daemon/systemd after termination and suspend. |
| P1-07 | Service patrol and old IPC responses, special D-Bus test. | PASS | ControlClient/daemon. The board systemd pass is open in the package acceptance. |
| P1-08 | 375 ms was exceeded in the long run. | FAIL | Daemon and VM operator, common timeline and comparable 30/120 minute runs. |
| P1-09 | Production Polkit, SELinux, Secure Boot. | BLOCKED | Package/image, isolated Fedora 44 enforcing and signature chain acceptance. |


SIGTERM initiates normal output through its self-pipe and Qt notification. The requests awaited in Daemon closure are canceled. FanController detects Auto return if it has its own manual writing attempt. Physical feedback and standalone RPM within P0-02. The logind sleeping signal advances the control target revision and voids the GPU cache that fits with the power profile. Physical sleep pass is within the scope of P1-06.

## The final candidate decision

Hardware and privilege gate for preview is structure level. Separate target, Control1 and legacy D-Bus, Polkit, helper, system service, profile and automatic restore code apart from assembly/payload. The P1 risks of the full product are open in its own acceptance. D-Bus tests 60 s, related QML tests 30 s and fixture thermal sampling limit is run with 375 ms. The fixed capacity record in the goal of 250 ms daemon does not change the production flow or device contract.

Priority change with numerical PID and privileged fallback transactions remain open as P1. The pidfd supported direct signal path is its own scope. The control that requires physical identity evidence for GPU/PCI/DRM/hwmon and storage is clear in the same way. The current fixture cannot be removed from the result of physical feedback or independent safe status. [Physical protocol](PHYSICAL-HARDWARE-TEST-PLAN.md) · [Payment](READ-ONLY-PREVIEW-CHECKLIST.md)

The final candidate’s 12 short run-through of artificial temperature threshold injection was measured at the conclusion of PWM **204–262 ms**. The maximum load of all sample ranges is **287 ms**. Records under `build/roc-rc-001/closure/regression/thermal-*.log`. Independent measurement is valid on the P0 physical gate.
