# Physical Hardware Test Plan

All lines **BLOCKED**. Operator and provider owner model, BIOS/EC, PCI/DRM ID, kernel, driver, Secure Boot, RPM SHA-256 and saves start status. Each column results separately.

| Aile | Detection | Measurements | Provider | Check | Physical geri okuma | Company Name | Secure return |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Intel CPU/iGPU, desktop and laptop | CPU and PCI/DRM | iGPU/CPU temperature and energy | i915/xe, hwmon, PPD | Refrigerated talent | External thermal measurement and energy | User and operator | Auto and suspended/resume post generation |
| AMD CPU/APU/dGPU | APU and card separation | k10temp/amdgpu power and temperature | hwmon/amdgpu | Refrigerated fan/power | Independent RPM and power | Polkit kabul/red | Provider loss and Auto |
| NVIDIA, desktop/laptop | UUID/PCI/DRM and hybrid mode | RPM, power, temperature | Drive, module signature, Secure Boot | Verified PWM and power | Independent RPM and actual adjustment | Yetkili/yetkisiz | Protection under SIGTERM, stall and SIGKILL |
| Multi GPU and device change | ID and generation | Counter on device basis | Mixed manufacturer and OEM | Tek target | Target and other devices are monitored separately | Gecikmeli yetkilendirme | Prevent old request reddet and cross-writing |
| OEM laptop, AC and battery | OEM, ACPI and power supply | Battery and external AC | EC/firmware, TuneD/PPD | Classified profiles | Physical temperature/RPM and power | Protect external provider owner | AC pass, sleep and wake up |
| Fedora 44 x86_64 and supported AArch64 | Kernel, firmware and signature | Boot/sleep post sample | Vendor module and fwupd | Approved reference adjustment | Update/rollback again | Secure Boot and Enforcing | Works kernel and right device |

Save the Auto/default status and stable temperature first. Open approval before physical injection, independent observation, safe recovery tool and stop limit on model basis. Normal termination is stall/kill, bypass or loss sensor, external provider, back-read loss and sleep separate procedures. If the approved limit is exceeded, the operator will stop the test. For closing, it is necessary to work without addicted to the application execution of firmware/EC/kernel protection and not typing to the old device.

## GameMode and game

**BLOCKED**. Save the same drive, stage, resolution, power supply and heat start in Native and Proton, the GameMode open/closed runs alternately. FPS, p95/p99 square time, CPU/GPU load, temperature and energy in the same time axis. GameMode and TuneD with live observation of PPD ownership. Other client hold and GameMode requests are protected. The automatic profile remains off before physical acceptance.

RC local observation **PASS**. Employee TuneD PPD, freedesktop and old hadess interfaces turned ActiveProfile=balanced, power-saver/balanced/performance and tuned provider ID. D-Bus was auto-start off and no profile typing was done. In the same session GameMode D-Bus had no owner. Live game, hold and physical power measurements **BLOCKED**.

Each physical line is run per combination of OEM model, firmware and control provider. ASUS/Lenovo/HP/Dell/MSI/Acer/Framework support is individually decided according to model and driver. The secure range and stop threshold determines the manufacturer document and independent operator. Separate temperature and RPM channel for measurement should be prepared when necessary, power meter and manufacturer approved recovery method. These conditions are done before the right, followed by authorization and target verification, then physical feedback and safe return. In each of the termination and stall experiments, the firmware/EC will be turned off and the external system stamp.
