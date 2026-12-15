# Linux hardware compatibility

## Verification levels

| Status | Anlam |
| --- | --- |
| IMPLEMENTED | The specified data or control path is in the source code. |
| FIXTURE VERIFIED | The test passed with controlled source or service data. |
| VM VERIFIED | The specified path was observed with real core and virtual device. |
| PHYSICAL VERIFIED | The corresponding function was observed on the physical device known as ID. |
| PARTIAL | Feature, platform or model coverage limited. |
| UNSUPPORTED | The specified ro-Control function has not been applied or is clearly excluded. |
| BLOCKED | Not accessible to the required hardware, service or permission. |
| NOT TESTED | The road under this task was not run. |

## Source code inspection

| Field | Current application, data and error behavior | Test |
| --- | --- | --- |
| CPU/topoloji | [CpuMonitor](../src/backend/monitor/cpumonitor.cpp) per-CPU and total rate removes from `/proc/stat` differences. It does not produce the first sample and counter-back ratio. [Linux measurements](../src/backend/system/linuxhardwaremetrics.cpp) sysfs topology, cpufreq, ARM and x86 accessible core ABIs and independent Linux counters from model. For power, RAPL package area is required. | [Advanced Metrics](../tests/test_advanced_metrics.cpp), [Monitor](../tests/test_monitor.cpp) |
| GPU | [GpuMonitor](../src/backend/monitor/gpumonitor.cpp) , [HardwareProbe](../src/backend/system/hardwareprobe.cpp) , [ProviderRegistry](../src/backend/system/providercontract.cpp) . PCI and DRM discovery, NVIDIA SMI UUID/BDF, AMD and Intel DRM/hwmon, general DRM. The measurement area may be missing, hanger or bypass when the sample is not received. | [Advanced Metrics](../tests/test_advanced_metrics.cpp), [D-Bus Service](../tests/test_dbus_service.cpp) |
| Memory | [RamMonitor](../src/backend/monitor/rammonitor.cpp), meminfo, swaps, zram, zswap, PSI. If necessary areas for capacity and proportion are missing, the measurement is invalid. | [Monitor](../tests/test_monitor.cpp), [Advanced Metrics](../tests/test_advanced_metrics.cpp) |
| Storage | [DiskMonitor](../src/backend/monitor/diskmonitor.cpp) reads proc mount and counter data and block-device major/minor numbers from sysfs. [Device Management](../src/backend/monitor/devicemanagement.cpp) uses lsblk, udisksctl, and optional SMART data. Device and mount state are checked again before an action. | [Disk Monitor](../tests/test_diskmonitor.cpp), [System Integration](../tests/test_system_integration.cpp) |
| Home | [NetworkMonitor](../src/backend/monitor/networkmonitor.cpp), proc net/dev, net sysfs, interface ID and connection status. The meter resets and makes the lifting speed samples invalid. The visibility of addresses is user choice. | [Network Monitor](../tests/test_networkmonitor.cpp), [QML monitoring](../tests/qml/tst_monitoring_experience.qml) |
| Batarya | [Linux measurements](../src/backend/system/linuxhardwaremetrics.cpp) and [Device Management](../src/backend/monitor/devicemanagement.cpp), power_supply and desktop information. System and peripheral batteries are separated. The measurement is not produced for the time without verifying. The data coverage of two reading ways is different. | [Advanced Metrics](../tests/test_advanced_metrics.cpp), [System Integration](../tests/test_system_integration.cpp), [QML Power](../tests/qml/tst_resource_metrics.qml) |
| Power Profile | [Desktop Controls](../src/backend/monitor/desktopcontrols.cpp) and [OEM Center](../src/backend/oem/oemcenter.cpp), existing power-profiles D-Bus contracts and ACPI platform profile proof. We do not notify the undisable service process success. GPU power limit is separate [PowerController](../src/backend/power/powercontroller.cpp) goal. | [System Integration](../tests/test_system_integration.cpp), [Power Controller](../tests/test_power_controller.cpp), [OEM Providers](../tests/test_oem_providers.cpp) |
| Thermal sensors | hwmon/thermal and platform-based auxiliary tools for CPU, hwmon or SMI connected to the device for the GPU. [ HealthGuard ](../src/backend/system/healthguard.cpp) uses time and validity controls. | [Monitor](../tests/test_monitor.cpp), [D-Bus Service](../tests/test_dbus_service.cpp), [Health Guard](../tests/test_health_guard.cpp) |
| Fan | [ FanController ](../src/backend/fan/fancontroller.cpp), verified NVIDIA/hwmon targets, separate thermal source and automatic return. It is part of the target verification and watchdog control path. | [Fan Controller](../tests/test_fan_controller.cpp), [Health Guard](../tests/test_health_guard.cpp), [D-Bus Service](../tests/test_dbus_service.cpp) |
| Homeboard and firmware | [HardwareProbe](../src/backend/system/hardwareprobe.cpp), DMI/SMBIOS sysfs, DeviceTree, EFI and Secure Boot proof. The missing information may not be known. | [OEM Providers](../tests/test_oem_providers.cpp), [Kernel Ecosystem](../tests/test_kernel_ecosystem.cpp) |
| OEM | [OEM Center](../src/backend/oem/oemcenter.cpp) DMI and device proof, ASUS provider, read-only and external vehicle conditions. The authorization to control from brand match is not derived. | [OEM Providers](../tests/test_oem_providers.cpp), [QML OEM](../tests/qml/tst_vendor_device.qml) |
| Driver | [Driver Center](../src/backend/drivers/drivercenter.cpp), PCI, module bond and package/repository proof. The NVIDIA trading engine enters architectural and distribution control. | [Driver Center](../tests/test_driver_center.cpp), [Driver Transaction](../tests/test_driver_transaction.cpp), [Detector](../tests/test_detector.cpp) |
| Kernel | [HardwareProbe](../src/backend/system/hardwareprobe.cpp), active and subsequent kernel, RPM, modinfo, kernel-devel and signature/Secure Boot. It doesn’t cut/next kernel compatibility running with missing evidence. | [Kernel Ecosystem](../tests/test_kernel_ecosystem.cpp) |
| Local AI | [AI Runtime Center](../src/backend/ai/airuntimecenter.cpp), CUDA, ROCm/KFD, Level Zero and Vulkan vehicle/coholic proof, [Sentinel IPC](../src/backend/ai/sentinelclient.cpp) . The vehicle presence can not provide proof of inference or device compatibility. | [AI Runtime](../tests/test_ai_runtime.cpp), [Sentinel](../tests/test_sentinel_integration.cpp) |
| Service and IPC | [ControlClient](../src/backend/system/controlclient.cpp) D-Bus monitors service owner. [ Control1 and session bridge](../src/backend/system/dbusservice.cpp) implement separate call policies. [SystemdProvider](../src/backend/services/systemdprovider.cpp) separates system and user scopes. | [D-Bus Service](../tests/test_dbus_service.cpp), [Services](../tests/test_services.cpp), [Architecture](../tests/test_architecture.cpp) |
| Polkit | [PolkitAuthorizer](../src/backend/system/polkitauthorizer.cpp), unsynchronous CheckAuthorization, D-Bus sender and transaction action. [Politic tank](../src/backend/system/policystore.cpp) and service target verification apply separate audits. When not allowed, mutation is rejected. | [D-Bus Service](../tests/test_dbus_service.cpp), [System Integration](../tests/test_system_integration.cpp) |

PCI inventory uses existing pciutils and sysfs ways. The type of USB storage is visible via lsblk and udisks. The general USB capability inventory and udev event subscription has not been included in the scope of application. The battery data is read via power_supply. UPower is also used for OEM keyboard backlight and compatible PowerProfiles D-Bus ends.

## OEM Matrix

Linux infrastructure shows candidate data sources. The models of the same brand can use different ACPI methods, firmware and drivers. For each control, model, active driver, core ABI, must be verified target and authorization.

| OEM | Linux infrastructure and possible features | ro-Control scope | Physical |
| --- | --- | --- | --- |
| ASUS | `asus-wmi`, `asus-nb-wmi`, platform profile and supported models battery threshold. ASUS Linux tools can also be evaluated. [Linux platform drivers](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | IMPLEMENTED · FIXTURE VERIFIED. ASUS provider, features with model and resource proof. | BLOCKED |
| Lenovo | `thinkpad_acpi` and `ideapad_laptop`, model based battery threshold and platform profile. [ThinkPad ACPI](https://docs.kernel.org/admin-guide/laptops/thinkpad-acpi.html) | PARTIAL. Identity/vehicle catalog and general Linux resources. | BLOCKED |
| HP | `hp-wmi`, platform profile in selected models. [Linux HP drivers](https://github.com/torvalds/linux/blob/master/drivers/platform/x86/hp/hp-wmi.c) | PARTIAL. Identity and general Linux resources. | BLOCKED |
| Dell | `dell-laptop` is limited hwmon in Dell WMI and supported systems. [Linux dell-smm-hwmon](https://docs.kernel.org/6.7/hwmon/dell-smm-hwmon.html) | PARTIAL. Identity and general Linux resources. | BLOCKED |
| MSI | `msi-wmi-platform`, `msi-ec`, model and firmware addicted features. [Linux platform drivers](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | PARTIAL. Identity/vehicle catalog and general Linux resources. | BLOCKED |
| Acer | `acer-wmi`, model based WMI and profile resources. [Linux platform drivers](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | PARTIAL. Identity and general Linux resources. | BLOCKED |
| Framework | `cros_ec` on model and firmware basis, `cros_charge_control` and power_supply thresholds. [Framework Linux model and firmware example](https://community.frame.work/t/bios-battery-charging-limit-ignored/69610) | PARTIAL. Identity and general Linux resources. | BLOCKED |
| Samsung | `samsung-laptop` and model add-on firmware features in x86 family. [Linux platform drivers](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | PARTIAL. General Linux resources, OEM control UNSUPPORTED. | BLOCKED |
| Microsoft Surface | Surface System Aggregator, model-based battery and platform drivers. [Linux Surface Aggregator](https://kernel.org/doc/html/v6.1/driver-api/surface_aggregator/overview.html) | PARTIAL. General Linux resources, OEM control UNSUPPORTED. | BLOCKED |
| Apple | Intel and Apple Silicon separate drive lines. The status of GPU, battery and other functions on SoC/model basis for Apple Silicon is monitored by Asahi. [Asahi Linux](https://asahilinux.org/docs/platform/feature-support/m1/) | PARTIAL. General Linux resources, OEM control UNSUPPORTED. | BLOCKED |
| Genel Linux | hwmon, thermal, DRM, power_supply, cpufreq and platform profile. [Linux platform profile ABI](https://www.kernel.org/doc/html/next/userspace-api/sysfs-platform_profile.html) | IMPLEMENTED · PARTIAL. Each data source is connected to the device and drive. | BLOCKED |

## Platform and CPU matrix

| Platform / Feature | Uygulama | Verification and Limit |
| --- | --- | --- |
| Intel x86-64 | IMPLEMENTED. read through proc, cpufreq, kernel topology, hwmon and RAPL. | FIXTURE VERIFIED general reading and RAPL. Intel BLOCKED with physical, hybrid and very socket. |
| AMD x86-64 | IMPLEMENTED. AMD RAPL if you have the same general Linux paths and there. | FIXTURE VERIFIED general counter and topology. Physical AMD and AMD RAPL NOT TESTED. |
| ARM64 / AArch64 | IMPLEMENTED. Architectural normalization, core ABI if there is CPU capacity, DeviceTree and PCI non-DRM. | VM VERIFIED aarch64 QEMU/virtio observation. Physical ARM/SoC and heterogeneous cluster BLOCKED. |
| Hybrid CPU | PARTIAL. Core scheduler capacity and cpufreq if you have per Logical processor. | FIXTURE VERIFIED capacity and missing topology. No digital capacity, P/E label or architectural grade. Physical hybrid CPU BLOCKED. |
| Multi socket and SMT | IMPLEMENTED. The number of packages and the number of cores are independent, the core switch package/die/core composition. | FIXTURE VERIFIED two packages, repeated core number, missing topology and offline CPU. Physical NUMA/SMT combination BLOCKED. |
| VM | IMPLEMENTED. Positive VM proof is also kept. Virtual GPU ID is assessed by DRM/PCI proof. | VM VERIFIED QEMU and virtio. Other hypervizors NOT TESTED. |
| Container | IMPLEMENTED. The type of container and the type of VM in the eyelet is independent areas. | FIXTURE VERIFIED internal environment, only VM and unstable environment. Real container observation `container-other` and `qemu`. Namespaced host metrics PARTIAL. |
| Automatic verification of physical environment | PARTIAL. If the positive VM/container does not have proof, the situation is `unknown`. | PHYSICAL VERIFIED level was not given in this study. DMI and DeviceTree can not prove physical working environment alone. |
| RISC-V | PARTIAL. General Linux resources and QSysInfo architecture text can be expanded. | NOT TESTED compilation and work. Ro-ASD NVIDIA installation flow for this architecture UNSUPPORTED. |

## GPU provider matrix

| Provider | Identity, driver and class | Usage, temperature, memory and power | Fan, control and compute | Verification |
| --- | --- | --- | --- | --- |
| NVIDIA `nvidia.smi` | UUID, PCI address, name. Card name from matched DRM recording and kernel module if there is. | Use, temperature, framebuffer total/user, power and clock speeds separate areas. | SMI fan percentage and connected hwmon RPM are just read. The existing fan and power controllers use separate targets. The CUDA proof is assessed at the AI Runtime Center. | IMPLEMENTED · FIXTURE VERIFIED. Physical GPU, NVML/SMI version matrix and inference BLOCKED. |
| AMD `amd.amdgpu` | PCI/DRM, vendor/device ID, active driver and module. Model can determine proof grade. | busy %, hwmon edge/junction/VRAM, drive VRAM coverage, power, clock. It is ejected on the basis of unvalid value area. | RPM read only. New power/fan control for AMD UNSUPPORTED. ROCm/KFD proof separate. | IMPLEMENTED · FIXTURE VERIFIED. Physical APU/dGPU and ROCm BLOCKED. [AMDGPU sysfs and hwmon](https://www.kernel.org/doc/html/v6.18/gpu/amdgpu/thermal.html) |
| Intel `intel.i915` | PCI/DRM and drive/modul. Depends on integrated or external grade evidence. | Proper GT frequency and hwmon. Energy-conscious power can be achieved. The usage rate of all motors and the common RAM capacity is not distributed by the provider. | If there is hwmon RPM, read only. Power/fan write UNSUPPORTED. Level Zero is evaluated separately. | IMPLEMENTED · PARTIAL · FIXTURE VERIFIED. Physical verification BLOCKED. |
| Intel `intel.xe` | PCI/DRM and drive/modul. | GT0 RC6 is a separate measurement of the activity that is aware of. The total of local memory is calculated if all existing items apply. The use of the UK engine and VRAM use PARTIAL. | General hwmon conditions, write UNSUPPORTED. Per-GPU compute verification BLOCKED. | IMPLEMENTED · PARTIAL · FIXTURE VERIFIED. Physical verification BLOCKED. |
| `linux.drm` / `linux.pci` | PCI address or kanonik DRM device way. `cardN` information area. No connection image control via PCI class detection. | General DRM reads only available areas. PCI-only is a record inventory. | Telemetry does not produce control authority. Vulkan device mapping PARTIAL. | IMPLEMENTED · FIXTURE VERIFIED. Single virtio inventory VM VERIFIED. Non- PCI real GPU BLOCKED. |

External GPU physical connection type and device serial ID is not verified in this contract. In the same PCI slot, it is necessary to detect the physical change of the same model. DRM card number may vary. The PCI address is the core device way of topology ID, NVIDIA UUID provider ID, PCI non-DRM ID.

## Talent and measurement

The `ProviderDescriptor` device publishes the type of provider and access. The additional `evidence` area is added by preserving the previous JSON fields. The former `supported` area informs that the GPU is value-added for telemetry. Consumers should read the `evidence` area for the current and technical situation.

- `supportState=reported` specifies the corresponding measurement interface or for example. `unsupported` is the open response of the source. `unknown` specifies that there is no evidence to verify the support status.
- `measurementState=valid` measurement is valid and fresh, `stale` sample exceeded age limit, `unavailable` valid sample has not been received at present or in GPU sleep, `unauthorized` has rejected reading access, `invalid` has not been decomposed or deported, `unsupported` provider has clearly reported that it is not supported, `unknown` measurement status has not been detected.
- The source, device ID and sample time are maintained when it is possible in the provider measurement proof. The unit capability is in the `unit` field. The source of hwmon measurements matched to the NVIDIA card is kept separately. Some derived and sensor array values are sourced at the provider level.
- GPU telemetry providers are read only. Fan and power control have self-descriptor field, target ID and transaction time authorization. `controlVerified` reflects the support control of existing control. Physical control acceptance and user authorization are separate verification. External vehicle requirement for OEM is transported in existing OEM condition contract.
- The AI runtime proof protects the distinction of the compute device connected to the device related to the detected loader/package. The independent GPU compute verification in the inventory remains `unknown`.
