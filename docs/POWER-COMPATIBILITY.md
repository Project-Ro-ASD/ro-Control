# Provider compatibility matrix

Status refers to the scope of ro-Control. PASS automatic fixture or software proof, BLOCKED means the absence of the necessary hardware or installation environment, the NOT TESTED uptime scenario is not yet measured. OEM brand and driver lists are candidate for inventory match. The control capability is also measured per destination and property.

## Distribution and Linux interfaces

| Source | Version and ability gate | ro-Control road and authorization | Home |
| --- | --- | --- | --- |
| power-profiles-daemon | Added modern `org.freedesktop.UPower.PowerProfiles` with 0.20. It is used as the old `net.hadess.PowerProfiles` compatibility name. The required wire contract is `Properties.GetAll`, `ActiveProfile:s` and `Profiles:aa{sv}`. Optional `PerformanceDegraded`. | The same owner’s profile Set, then the same owner’s feedback. The authority of the provider on the desktop, at Control1, also in `manage-power`. [Update API](https://sources.debian.org/src/power-profiles-daemon/0.30-1.1/NEWS) · [Update API](https://upower.pages.freedesktop.org/power-profiles-daemon/gdbus-org.freedesktop.UPower.PowerProfiles.html) | Modern fixture PASS, old live service NOT TESTED. |
| TuneD and tuned-ppd | Fedora 41 Workstation/KDE pass uses PPD compatibility bridge. Distribution matchings can vary with `ppd.conf`. | The API is used to report the bridge. Directly `tuned-adm` typ and predictive profile mappings were removed from the profile path. [ Fedora change](https://fedoraproject.org/wiki/Changes/TunedAsTheDefaultPowerProfileManagementDaemon) · [ Fedora test contract](https://fedoraproject.org/wiki/QA%3ATestcase_tuned) | API fixture PASS, kurulu TuneD/tuned-ppd BLOCKED. |
| UPower | Operating D-Bus in the service of the device type, system feeding, energy, status and time features. Optional charging threshold is connected to the device support. | SystemInfoProvider observation and sysfs resources. UPower device features separate from PowerProfiles policy. [UPower Device API](https://upower.freedesktop.org/docs/Device.html) | sysfs fixture PASS, live UPower matrix test NOT TESTED. |
| KDE PowerDevil | KDE desktop power and service for their preferences. Fedora KDE can use the same PPD compatible provider. | PowerDevil selections and ro-Control selections can burn the same active profile. If external automation profile changes, the result is determined by new observation. [ KDE PowerDevil guide](https://docs.kde.org/stable_kf6/en/powerdevil/kcontrol/powerdevil/powerdevil.pdf) · [ Fedora KDE provider selection](https://fedoraproject.org/wiki/Changes/TunedAsTheDefaultPowerProfileManagementDaemon) | Real PowerDevil simultaneous NOT TESTED. |
| systemd-logind | `PrepareForSleep(bool)` sleep and hibernate life cycle. API availability is determined on time of operation. | D-Bus signal uses the current brightness authority of the generation exchange and `handleSystemResume()`. Desktop Controls. [logind API](https://www.freedesktop.org/software/systemd/man/latest/org.freedesktop.login1.html) | Wake-up fixture PASS, physical sleep/hibernate BLOCKED. |
| ACPI/platform_profile | System and driver-specific profile options. Multiple platforms depend on common profile list hardware in handler. | Kernel and OEM observation. PPD/TuneD and OEM remain in the external provider when you can manage the same function. [Cernel platform profile](https://docs.kernel.org/userspace-api/sysfs-platform_profile.html) | Inventory PASS, real conflict and physical application BLOCKED. |
| CPUFreq, Intel P-state, AMD P-state | `policy*` is used driver of the platform in EPP. ARM64, if there are corresponding CPUs, frequency/heat, drive, governor and support. AMD data fields vary according to version and active/pasif mode. | CPU observation. Frequency, policy, package energy and throttling separate. [CPUFreq](https://www.kernel.org/doc/html/latest/admin-guide/pm/cpufreq.html) · [Intel P-state](https://www.kernel.org/doc/html/latest/admin-guide/pm/intel_pstate.html) · [AMD P-state 6.5](https://www.kernel.org/doc/html/v6.5/admin-guide/pm/amd-pstate.html) | CPU fixture PASS, Intel/AMD/ARM64 physical variety BLOCKED. |
| Linux power_supply | `capacity`, `energy_*`, `charge_*`, `power_now`, `cycle_count`, `online` and `scope` optional. Different units of energy and electrical load. | System battery and adapter observation. The environmental unit is empty outside, unknown areas. [Power supply class](https://docs.kernel.org/power/power_supply_class.html) | Multi battery and adapter fixture PASS, physical AC pass BLOCKED. |
| hwmon and thermal | Thermal field and channel on drive basis. RPM, PWM, temperature and trip point have different meanings. | FanController authority limited to reading and current goal. [hwmon ABI](https://www.kernel.org/doc/html/latest/hwmon/sysfs-interface.html) · [Thermal sysfs](https://docs.kernel.org/driver-api/thermal/sysfs-api.html) | Validity and fan fixture PASS, physical intervention BLOCKED. |

## Logical profiles

| Profil | Uygulanabilirlik |
| --- | --- |
| System Default | The current system author’s policy is observing. The current GPU limit reset for the ResetToDefault user is separate action. The universal default/reset command on PPD has not been opened. |
| Power Saver | `power-saver` in Provider list; Control1 nickname `eco`. |
| Balanced | `balanced` in Provider list. |
| Performance | In the Provider list `performance`. Degraded proof comes from the provider. |
| Quiet | The provider can be selected if it really offers `quiet` in the power view alone. It is not derived from standard PPD triple or fan curve. |
| Custom | Available ro-Control local selection record. It does not turn to another system profile, CPU or GPU limit. |

## GPU providers

| Source | Observation and target | Control and verification |
| --- | --- | --- |
| NVIDIA | UUID, PCI, provider access, power, current and reported limit areas. The suspension, absence and faulty capacity are separate. | Explicit available control way and available `manage-power`. BLOCKED for physical acceptance of NVML/nvidia-smi and index/chemistry match. |
| AMD | amdgpu/DRM and PCI/hwmon, with power and temperature depending on the platform. | Read-only telemetry. AMD power-limit and voltage controls are unavailable. Physical verification remains BLOCKED. |
| Intel | i915/xe, DRM, and PCI/hwmon evidence for integrated and discrete devices. | Read-only telemetry. Physical verification remains BLOCKED. |
| General and virtual | DRM separation, multiple devices and unknown identification if necessary. The GPU in the hanger can rotate missing measurement. | No authorization to write from general or virtual GPU inventory. Fixture PASS, general physical acceptance BLOCKED. |

## OEM Targets

| OEM and model condition | Kernel and optional tool | Profile / fan / charging threshold | Authorization and physical |
| --- | --- | --- | --- |
| ASUS, matching DMI model and provider | `asus-wmi`, `asus-nb-wmi`. Available asusd/asusctl capability is measured on time of operation. | Profile, fan and charging threshold paths with existing model and feature proof. No missing area can be used. | Available provider D-Bus and open approval. Fixture PASS, physical BLOCKED. |
| Depend on Lenovo, ThinkPad/IdeaPad model | `thinkpad_acpi`, `ideapad_laptop`. Vehicle catalog information. | Kernel profile or peer domain candidate. OEM fan and peer-to-write path did not open. | General PowerProfiles authorization on their limit. OEM physical BLOCKED. [ThinkPad ACPI](https://docs.kernel.org/admin-guide/laptops/thinkpad-acpi.html) |
| HP, matching model | `hp-wmi`, external vehicles lonely discovery. | Platform profile in selected model. No new writing to fan and threshold. | Physical verification BLOCKED. |
| Dell, matching model | `dell-laptop`, Dell WMI, SMM hwmon in some models. | RPM observation and external profile on model basis. OEM fan and peer-to-write path did not open. | Physical verification BLOCKED. [Dell hwmon](https://docs.kernel.org/6.7/hwmon/dell-smm-hwmon.html) |
| MSI, matching model | `msi-wmi-platform`, `msi-ec`; tools require evidence. | Firmware-based observation. No new OEM profile, fan and threshold write. | Physical verification BLOCKED. |
| Acer, matching model | `acer-wmi`; tools require evidence. | Profile and platform measurement based on model. No new fan or charging write. | Physical verification BLOCKED. |
| Framework, motherboard and firmware ID | `cros_ec`, `cros_charge_control` model support. | Kernel threshold/profile area can be observed. No new OEM fan and threshold typing. | Physical verification BLOCKED. |
| Genel Linux | hwmon, thermal, ACPI, cpufreq and power_supply connected to the drive. | Depending on the profile system provider. Fan and charging ability would like model and ABI proof. | Genel telemetri fixture PASS. Physical verification BLOCKED. |

See the [hardware compatibility matrix](HARDWARE-COMPATIBILITY.md) and [driver compatibility matrix](DRIVER-COMPATIBILITY.md) for product and module evidence.
