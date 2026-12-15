# Driver and firmware compatibility matrix

The PASS column covers the specified fixture or VM observation. For physical acceptance, the device and subsystem ID, distribution/mimari, running and target kernel, module and user space version should be recorded together with the Secure Boot status and applicative verification.

| Device or layer | Reviewed evidence | Local verification scope | Physical / kurulu RPM |
| --- | --- | --- | --- |
| NVIDIA, Nouveau | PCI/DRM device ID, sysfs drive bond and module | PASS · `test_driver_center`, `test_detector` | BLOCKED |
| NVIDIA, open modules | manufacturer coverage for Turing and subsequent families, module type and package candidates in the local | PASS · RTX 4070 fixture. The combination of product, branch and distribution should be verified on site. | BLOCKED |
| NVIDIA, indoor modules | Active bond, module version, RPM and user area comparison | PASS · Version and process fixture. Old branch and new core combinations NOT TESTED. | BLOCKED |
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

The manufacturer scopes are saved with the corresponding version in the physical acceptance matrix. [NVIDIA open kernel modules](https://github.com/NVIDIA/open-gpu-kernel-modules/) · [AMD ROCm system gereksinimleri](https://rocm.docs.amd.com/projects/install-on-linux/en/latest/reference/system-requirements.html) · [Intel Compute Runtime](https://github.com/intel/compute-runtime) · [fwupd D-Bus 1.9.31](https://github.com/fwupd/fwupd/blob/1.9.31/src/org.freedesktop.fwupd.xml) · [fwupd up to date D-Bus description](https://github.com/fwupd/fwupd/blob/main/src/org.freedesktop.fwupd.xml)
