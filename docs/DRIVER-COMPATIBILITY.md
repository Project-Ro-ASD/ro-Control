# Driver and firmware compatibility matrix

The PASS column covers the specified fixture or VM observation. For physical acceptance, the device and subsystem ID, distribution/mimari, running and target kernel, module and user space version should be recorded together with the Secure Boot status and applicative verification.

| Device or layer | Reviewed evidence | Local verification scope | Physical / kurulu RPM |
| --- | --- | --- | --- |
| NVIDIA, Nouveau | PCI/DRM device ID, sysfs drive bond and module | PASS · `test_driver_center`, `test_detector` | BLOCKED |
| NVIDIA, GTX 16 / RTX 20 and newer | PCI device ID, installed branch, module version and license | PASS · `test_nvidia_support`, `test_detector`. `akmod-nvidia` 620.85.02 installed and built in a Fedora 44 container. | BLOCKED |
| NVIDIA, Maxwell / Pascal / Volta | PCI device ID, installed branch, module version and license | PASS · `test_nvidia_support`. `akmod-nvidia-580xx` 580.196.07 installed and built in a Fedora 44 container. | BLOCKED |
| NVIDIA, Kepler and older | PCI device ID | PASS · `test_nvidia_support`. ro-Control installs nothing on these cards; they stay on nouveau. | BLOCKED |
| CUDA | AI Runtime/Sentinel, package availability, device nodes and separate evidence of drive bond | PASS · Local model and Sentinel fixture. CUDA workload NOT TESTED. | BLOCKED |
| AMD GPU/APU | `amdgpu`, legacy `radeon`, module and bond proof | PASS · Radeon fixture. APU and legacy hardware NOT TESTED. | BLOCKED |
| AMD graphics user space | Linux firmware package availability with Mesa and Vulkan RPM/EVR candidates | PASS · Mesa candidate and TTL fixture. Vulkan graphic operation NOT TESTED. | BLOCKED |
| AMD ROCm/HIP | Runtime and `/dev/kfd` evidence, the manufacturer's GPU/OS/kernel version matrix | PASS · Model level distinction. ROCm workload NOT TESTED. | BLOCKED |
| Intel iGPU / Arc | `i915` and `xe` sysfs bond, module, Mesa/Vulkan and firmware RPM | PASS · Separate i915 and xe/Arc fixture. | BLOCKED |
| Intel compute | Level Zero, oneAPI and runtime proof, platform terms of version | PASS · Model level distinction. Level Zero/oneAPI workload NOT TESTED. | BLOCKED |
| General DRM/PCI and virtual hardware | Class, PCI address, DRM mapping and driver bond | PASS · QEMU inventory presentation and multiple GPU fixture. | BLOCKED |
| ARM64, USB, network, Bluetooth, audio, NVMe/SATA | PCI/platform/USB records and sysfs bond of class devices. Firmware installation version requires additional evidence to the device specific. | PASS · QEMU AArch64 and existing inventory fixtures. All environmental unit classes NOT TESTED. | BLOCKED |
| ASUS, Lenovo, HP, Dell, MSI, Acer, Framework and general OEM | DMI, provider status, platform module, external vehicle, control capability and field verification | PASS · `test_oem_providers`. Manufacturer and model per actual control NOT TESTED. | BLOCKED |
| Fedora kernel / RO-Kernel | Employee version, board versions, kernel-devel, module dependency and vermagic | PASS · Kernel and local package fixture. Target kernel boot result NOT TESTED. | BLOCKED |
| Secure Boot | Open/closed/Notibility, signature reading, installed module and trust chain separate evidence areas | PASS · Local preflight. Key chain and physical reload NOT TESTED. | BLOCKED |
| fwupd / LVFS | Daemon status and version, device, current version, candidate and remote, AC/batarya, re-start status of the prepared update | PASS · Power condition, missing candidate data, daemon absence and reboot fixture. Isolated D-Bus response was confirmed by fixture. Real fwupd/LVFS discovery NOT TESTED. | BLOCKED |

ro-Control picks the NVIDIA branch from the card's PCI device ID:

| Cards | Packages | Kernel module |
| --- | --- | --- |
| GTX 16, RTX 20 and newer | `akmod-nvidia` | NVIDIA's open source module |
| Maxwell, Pascal, Volta (GTX 745 to GTX 10, Titan V) | `akmod-nvidia-580xx` | Closed source; the open source module does not support them |
| Kepler and older | none, nouveau stays | The last NVIDIA driver does not work with Wayland desktops |

`tools/update-nvidia-support.py` generates the ID table (`nvidiasupporttable.h`) from the supported chip list NVIDIA ships with the driver.

The manufacturer scopes are saved with the corresponding version in the physical acceptance matrix. [NVIDIA open kernel modules](https://github.com/NVIDIA/open-gpu-kernel-modules/) · [AMD ROCm system gereksinimleri](https://rocm.docs.amd.com/projects/install-on-linux/en/latest/reference/system-requirements.html) · [Intel Compute Runtime](https://github.com/intel/compute-runtime) · [fwupd D-Bus 1.9.31](https://github.com/fwupd/fwupd/blob/1.9.31/src/org.freedesktop.fwupd.xml) · [fwupd up to date D-Bus description](https://github.com/fwupd/fwupd/blob/main/src/org.freedesktop.fwupd.xml)
