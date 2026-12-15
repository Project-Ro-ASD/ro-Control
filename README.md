# ro-Control

**Linux hardware diagnostics, monitoring, and device management for Ro-ASD.**

ro-Control combines a C++ backend, a Qt 6/QML desktop, a scriptable CLI, and
the system-bus Control1 service. The desktop shows provider availability and
puts hardware controls behind the applicable service and Polkit checks.

## Features

- **System Health and monitoring** cover hardware diagnostics, exportable
  reports, CPU, memory, disk, network, GPU and per-process signals. Available
  measurements depend on the Linux provider and device.
- **Hardware** uses Linux procfs, sysfs, DRM and hwmon, vendor-specific providers
  where available, and evidence from OEM and hybrid GPU discovery.
- **Drivers and firmware** show detected driver and firmware inventory,
  compatibility information and available handoffs. The full product includes
  NVIDIA driver lifecycle operations and Secure Boot checks.
- **Power and cooling** combine power-profile support, battery and thermal
  views, and device-dependent fan controls. The system service owns machine
  policy and thermal sampling.
- **AI Runtime Center** shows local runtime capabilities and Sentinel IPC 1.1
  status and handoffs when a compatible service is available.
- **RO-ASD ecosystem** includes Ro-Repo and RO-Kernel compatibility evidence
  and Ro-Store Navigation1 package/search handoffs. Manual search guidance is
  available when the store handoff fails.
- **System tray** uses the desktop context menu for System Health, System
  Monitor, Live Telemetry, Cooling, Power and Settings. The tooltip reflects
  Control1 connection status. Minimize keeps the desktop process running.
  Closing the main window or choosing **Quit** exits the desktop client. Thermal
  notifications use the desktop notification service while the client runs.

![ro-Control native Plasma tray menu](docs/roc-rc-001/tray-evidence/plasma-menu-dark.png)

Native Plasma Wayland tray capture from RC validation at `765b9f1`.
[Capture and test context](docs/roc-rc-001/TRAY-AND-RELEASE-CLOSURE.md).

## Build and test

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON
cmake --build build
dbus-run-session -- ctest --test-dir build --output-on-failure
python3 packaging/scripts/run-packaging-tests.py
```

Use `-DCMAKE_BUILD_TYPE=Debug -DENABLE_ASAN=ON -DENABLE_UBSAN=ON` in a separate
build directory for sanitizer testing. See the [build guide](docs/BUILD.md)
for Qt, KDE and system package dependencies.

## Packages and release status

RPM workflows target Fedora 44 and 45 on x86_64 and AArch64. Fedora 44 is the
Ro-Repo V2 producer target. Fedora 45 has a separate compatibility set.
The [deployment guide](docs/INSTALL.md) describes packaging and service setup.

| Package | Scope |
| --- | --- |
| `ro-control` | Desktop, CLI, system service, session bridge and authorized hardware operations |
| `ro-control-preview` | Separate read-only desktop and JSON snapshot of basic inventory and telemetry |

Use `-DBUILD_READ_ONLY_PREVIEW=ON` in a separate directory to build the preview.
It has its own executable and desktop entry and conflicts with the full RPM.
The [preview checklist](docs/roc-rc-001/READ-ONLY-PREVIEW-CHECKLIST.md) records
the package boundary and negative tests.

The [v1.4.0-rc.1 source tag](https://github.com/Project-Ro-ASD/ro-Control/tree/v1.4.0-rc.1) and the [evaluation RPM prerelease](https://github.com/Project-Ro-ASD/ro-Control/releases/tag/rpm-v1.4.0-rc.1-eval) are available for evaluation. The unsigned RPMs are full-product builds with authorized hardware control. The separate read-only preview is outside that bundle. Physical independent thermal
protection, long-running timing, real OEM/GPU cases and installed production
image coverage remain release gates. See the
[release acceptance matrix](docs/roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md).

## CLI Quick Reference

When launched without arguments, `ro-control` opens the graphical desktop interface. For headless administration and scripting, use the CLI commands:

| Command | Description |
| :--- | :--- |
| `ro-control help` | Prints usage information and available commands |
| `ro-control version` | Prints the application version |
| `ro-control status [--json]` | Displays brief hardware, driver, and system status summary |
| `ro-control fan status [--json]` | Displays active fan modes, speeds, RPMs, and temperatures |
| `ro-control fan set-speed <percent>` | Sets fixed manual fan speed percentage (0–100%) |
| `ro-control fan set-mode <profile>` | Sets active fan cooling mode (`auto`, `silent`, `balanced`, `performance`, `manual`, `custom`) |
| `ro-control fan set-smoothing <on\|off> [opts]` | Configures fan ramp rate smoothing and directional hysteresis |
| `ro-control fan reset` | Restores default hardware cooling curve |
| `ro-control power status [--json]` | Displays current GPU power draw, TDP bounds, and persistence state |
| `ro-control power set-limit <watts>` | Sets GPU maximum power draw limit in Watts |
| `ro-control power set-preset <preset>` | Applies predefined power and clock profile (`eco`, `balanced`, `performance`, `custom`) |
| `ro-control power set-clocks <core> <mem>` | Configures GPU core and memory clock offsets in MHz |
| `ro-control power set-persistence <on\|off>` | Toggles NVIDIA driver persistence daemon mode |
| `ro-control processes [--json]` | Lists active applications using GPU VRAM |
| `ro-control kill-process <pid>` | Terminates a running GPU process via Polkit helper |
| `ro-control process-list [--json]` | Lists all system processes with CPU %, RSS, I/O and state |
| `ro-control renice <nice> <pid>` | Adjusts the scheduling priority (nice value) of a process |
| `ro-control disk [--json]` | Lists mounted filesystems with usage % and I/O counters |
| `ro-control network [--json]` | Lists network interfaces with rx/tx throughput and error counters |
| `ro-control resources [--json]` | Consolidated CPU / RAM / disk / network / process overview |
| `ro-control services list [--scope system\|user] [--json]` | List system or user services with runtime and startup states |
| `ro-control services status\|start\|stop\|restart UNIT.service` | Inspect or change the runtime state of a service |
| `ro-control services enable\|disable UNIT.service` | Change and verify persistent service startup settings |
| `ro-control updates status [--refresh] [--json]` | List DNF5 update candidates from the cache or refreshed repositories |
| `ro-control updates preview [--refresh] [--json]` | Show the DNF5 transaction preview with confirmation declined |
| `ro-control gpus [--json]` | Enumerates all detected graphics cards |
| `ro-control select-gpu <index>` | Selects active target GPU for monitoring and tuning |
| `ro-control diagnostics [--json]` | Generates comprehensive hardware, kernel, and driver report |
| `ro-control driver install [opts]` | Triggers driver installation via Polkit (`--proprietary`, `--open-source`) |
| `ro-control driver remove` | Removes installed NVIDIA driver packages |
| `ro-control driver update` | Updates installed NVIDIA driver packages |
| `ro-control driver deep-clean` | Cleans up broken module trees, akmods residues, and leftover artifacts |
| `ro-control --daemon --system` | Runs the machine policy and telemetry service on the system bus |

---

## Documentation

See the [documentation index](docs/README.md) for guides, acceptance evidence, and historical reports.

- 📦 **[Installation & Deployment Guide](docs/INSTALL.md):** System requirements, RPM package deployment, Discover store setup, and systemd service management.
- 🛠️ **[Build & Development Guide](docs/BUILD.md):** Toolchain prerequisites, compiling from source (CMake/Ninja), running CTest suites, and packaging commands.
- 🏗️ **[Architecture & IPC Specification](docs/ARCHITECTURE.md):** Subsystem structure, backend modules, hardware sysfs integration, and D-Bus IPC methods/signals.
- ⚙️ **[Configuration Reference](docs/CONFIGURATION.md):** QSettings keys for thermal thresholds, power, fan curves, and UI preferences.
- 🤝 **[Contributing Guidelines](CONTRIBUTING.md):** Development workflow, pull request guidelines, and code standards.
- 🔒 **[Security Policy](SECURITY.md):** Vulnerability reporting and Polkit privilege boundaries.

---

## License

ro-Control is open-source software licensed under the **GNU General Public License v3.0 or later** (GPL-3.0-or-later). See [LICENSE](LICENSE) for details.

Fedora 44/45 package verification and booted-system qualification: [Fedora 45 readiness](docs/FEDORA-45.md). Fedora 45 compatibility artifacts are separate from the Fedora 44 Ro-Repo V2 release set.

Theme integration and shared token maintenance: [Ro-Theme](docs/RO-THEME.md).
