# System Architecture & IPC Specification

**ro-Control** is architected as an integrated OS hardware subsystem for **Ro-ASD**, providing separation between unprivileged user interfaces, headless background daemons, and privileged hardware management.

---

## 1. Subsystem Architecture

```
┌────────────────────────────────────────────────────────┐
│               User Interaction Layer                   │
├──────────────────────────┬─────────────────────────────┤
│  KDE Plasma Desktop GUI  │        Headless CLI         │
│     (Qt6 / QML / KF6)    │   (JSON & Human Output)     │
└────────────┬─────────────┴──────────────┬──────────────┘
             │                            │
             ▼                            ▼
┌────────────────────────────────────────────────────────┐
│           ro-Control Backend & IPC Engine              │
├────────────────────────────────────────────────────────┤
│ • GpuMonitor       • FanController    • PowerController│
│ • CpuMonitor       • HealthGuard      • SystemInfo     │
│ • RamMonitor       • DBusService      • UiPreferences  │
│ • ProcessMonitor   • DiskMonitor      • NetworkMonitor │
└────────────┬────────────────────────────┬──────────────┘
             │                            │
             ▼                            ▼
┌────────────────────────────┐ ┌─────────────────────────┐
│     Linux Kernel & Sysfs   │ │     Polkit Helper       │
│ • /sys/class/hwmon         │ │ • /usr/libexec/         │
│ • /sys/class/thermal       │ │   ro-control-helper     │
│ • /proc                    │ │ • dnf, akmods, dracut   │
│ • NVIDIA NVML & nvidia-smi │ │                         │
└────────────────────────────┘ └─────────────────────────┘
```

---

## 2. Core Backend Modules

- **`GpuMonitor`:** Reads NVIDIA cards through `nvidia-smi` and other cards through Linux sysfs. Gathers clock frequencies, VRAM allocation, temperature hotspots, and per-process memory maps with non-blocking async timers.
- **`FanController`:** Hardware-aware PWM tachometer discovery across GPU, CPU, and chassis fans. Sets NVIDIA fans through NVML and others through hwmon. Implements 6 cooling modes, dynamic multi-point curve interpolation, directional hysteresis smoothing, and 0dB idle detection.
- **`PowerController`:** Manages GPU TDP power limits, clock offsets (through NVML, within the range that the card reports), and driver persistence state.
- **`NvmlGpu`:** One NVIDIA card in the driver's library. It is loaded at run time, and a sleeping laptop card is only woken up for a change that the user asked for.
- **`HealthGuard`:** Evaluates thermal safety thresholds (GPU warning at 82°C, GPU critical at 88°C; CPU warning at 85°C, CPU critical at 95°C). Dispatches system desktop notifications and triggers emergency 100% cooling overrides.
- **`SystemInfoProvider`:** Collects kernel version, display server (Wayland / X11), CPU model, motherboard, and secure boot status.
- **`ProcessMonitor`:** Reads `/proc/<pid>/stat`, `/proc/<pid>/cmdline`, and `/proc/<pid>/io` to expose live process telemetry (PID, user, CPU %, RSS, VSZ, I/O bytes, state, nice, threads) with Task Manager–style top-N sorting by CPU and memory. For the process page, `processgroups` collects processes into applications, background programs, services and the kernel on the scan's worker thread (systemd unit from `/proc/<pid>/cgroup` first, then desktop entry and parent chain), and `ProcessGroupList` keeps rows in place across refreshes. Ending an application asks its main process first, then what is left; force quit is offered only after that had no effect. Same-user process termination (`pidfd_open` + `pidfd_send_signal`) and priority changes (`setpriority` with a numeric PID) verify `/proc/<pid>/stat` start-time identity, reject protected PIDs (`PID <= 1` and self), and restrict signals to `{1, 2, 9, 15, 18, 19}`; cross-user operations escalate through `ro-control-helper`. A narrow process identity race remains between the priority check and the syscall.
- **`DiskMonitor`:** Enumerates real block-device mount points from `/proc/mounts`, reports capacity/usage via `statvfs`, and reads `/proc/diskstats` sector counters to compute per-device read/write throughput.
- **`NetworkMonitor`:** Parses `/proc/net/dev` counters per interface and computes rx/tx bytes-per-second deltas alongside packet, error, and drop statistics.
- **`DBusService`:** Runs the versioned machine-control interface (`Control1`) and legacy compatibility interface on the system bus with tiered Polkit authorization (`read-status`, `read-processes`, `read-audit`, `manage-fan`, `manage-power`), passive `org.freedesktop.login1.Manager.PrepareForSleep` resume invalidation, and symlink-protected atomic `PolicyStore` persistence (`/var/lib/ro-control/policy.conf`, mode `0600`). A user-session bridge (`--session-bridge`) exposes read-only telemetry and thermal alert relay only; privileged writes are rejected locally on the session bus to prevent authority transfer. The ownership, telemetry tiers, and audit rules are documented in [ADR 001](ADR-001-SERVICE-OWNERSHIP.md) and the full 18-component authorization matrix in [ROC-SEC-001 Security Architecture](AUTHORIZATION.md).

---

## 3. D-Bus IPC Specification

- **Service Name:** `io.github.ProjectRoASD.rocontrol`
- **Object Path:** `/io/github/ProjectRoASD/rocontrol`
- **Interface:** `io.github.ProjectRoASD.rocontrol`

### Methods

| Method | Signature | Access Policy | Description |
| :--- | :--- | :--- | :--- |
| `GetTelemetry` | `() -> (s: json)` | `read-status` (non-interactive) | Returns complete live system, GPU, CPU, and fan telemetry |
| `GetGpuDevices` | `() -> (s: json)` | `read-status` (non-interactive) | Enumerates detected graphics cards |
| `GetGpuProcesses` | `() -> (s: json)` | `read-processes` (admin) | Lists system-wide applications using GPU VRAM |
| `GetThermalStatus` | `() -> (s: json)` | `read-status` (non-interactive) | Returns active thermal zones and temperatures |
| `GetGpuHealth` | `() -> (s: json)` | `read-status` (non-interactive) | Returns GPU health and thermal status snapshot |
| `SelectGpu` | `(i: index) -> (b: success)` | `manage-fan` (system bus only) | Switches active target GPU for monitoring and tuning |
| `SetFanMode` | `(s: mode) -> (b: success)` | `manage-fan` (system bus only) | Sets cooling profile (`auto`, `silent`, `balanced`, `performance`, `manual`, `custom`) |
| `CycleFanMode` | `() -> (s: mode)` | `manage-fan` (system bus only) | Cycles to the next cooling profile and returns the active mode |
| `GetFanModes` | `() -> (as: modes)` | `read-status` (non-interactive) | Lists all available cooling profiles |
| `SetFanSpeed` | `(i: percent) -> (b: success)` | `manage-fan` (system bus only) | Applies fixed manual fan speed (0–100%) |
| `ApplyFanCurvePreset`| `(s: preset) -> (b: success)` | `manage-fan` (system bus only) | Applies curve template (`stealth`/`zero-db`/`quiet`, `balanced`, `aggressive`/`gaming`/`extreme`, `stepped`/`ladder`) |
| `SetFanSmoothing` | `(b: enabled, i: rampUp, i: rampDown, i: hysteresis) -> (b: success)` | `manage-fan` (system bus only) | Configures fan ramp smoothing and directional hysteresis |
| `SetPowerLimit` | `(d: watts) -> (b: success)` | `manage-power` (system bus only) | Sets maximum GPU TDP power limit |
| `SetClockOffsets` | `(i: coreMhz, i: memMhz) -> (b: success)` | `manage-power` (system bus only) | Sets GPU core and memory clock offsets in MHz |
| `SetPersistenceMode`| `(b: enabled) -> (b: success)` | `manage-power` (system bus only) | Toggles NVIDIA driver persistence daemon |

### Control1 Audit & Access Boundaries (Sentinel-Ready)

- **`Control1` (`io.github.ProjectRoASD.rocontrol.Control1`):** General status/capability reads (`GetFanCapabilities`, `GetFanStatus`, `GetPowerStatus`) use `read-status` with `allowUserInteraction = false` so routine monitoring never prompts for admin authentication. `GetAuditLog(int limit)` requires `io.github.ProjectRoASD.rocontrol.read-audit` (`auth_admin` / `auth_admin_keep`).
- **Audit Signal Privacy & Bounds:** `Control1::AuditEvent` is retained in the interface declaration for ABI compatibility but is not broadcast publicly on the system bus (and is explicitly denied to default users in `io.github.ProjectRoASD.rocontrol.conf`). Audit records strip control characters, avoid logging raw untrusted arguments, cap field lengths (`action <= 64`, `target <= 128`, `detail <= 256`), and retain at most `200` entries in memory.
- **Session Bridge Transition Policy:** `RoControlSessionBridge` (`--session-bridge`) verifies session caller identity (unique bus name + matching UID) for read-only telemetry (`GetTelemetry`, `GetThermalStatus`, `GetFanModes`) and rejects all state-mutating calls with `org.freedesktop.DBus.Error.AccessDenied`, directing callers to `Control1` on the system bus.

### Signals

| Signal | Signature | Description |
| :--- | :--- | :--- |
| `TelemetryUpdated` | `()` | Emitted when a measured value has changed. The service only measures when a client reads, or for a GPU fan that it can control |
| `ThermalAlert` | `(s: source, i: temperatureC, i: thresholdC)` | Emitted when hardware temperatures exceed safety thresholds |


## 4. GUI instance ownership

Only one GUI runs per user runtime directory. Before creating hardware backends,
`GuiInstance` takes an atomic `QLockFile` lock and listens on a user-only local socket.
Subsequent GUI launches send an activation request and exit successfully. Requests received
while the window is loading are queued; hidden/minimized windows are restored, raised and
asked to activate (focus remains subject to the compositor's policy).

Only the lock owner removes stale sockets. Qt's PID-based stale-lock recovery permits a new
GUI after a crash; a live GUI's lock never expires based on age. If locking or activation
fails, the new process reports an error rather than starting a duplicate. CLI commands and
the separate daemon mode do not acquire this GUI lock.

`test_gui_instance` covers real subprocess exclusion, simultaneous startup, crash recovery,
early activation, hidden/minimized restoration and unusable lock paths.

---

## 5. Privileged Helper Security Model (`ro-control-helper`)

Privileged administrative operations are executed through `pkexec` targeting `/usr/libexec/ro-control-helper` under the Polkit action `io.github.ProjectRoASD.rocontrol.manage-drivers` (`auth_admin` / `auth_admin_keep`, without `allow_gui` X11 environment exposure).

- **Explicit Action Dispatch:** `ro-control-helper` is not a general-purpose command proxy. It accepts only documented action IDs (`auth-check`, `dnf-version`, `dnf-clean-all`, `dnf-install`, `dnf-remove`, `dnf-update`, `nvidia-enable-rpmfusion`, `nvidia-install-driver`, `nvidia-update-driver`, `nvidia-remove-driver`, `nvidia-deep-clean`, `nvidia-build-akmods`, `nvidia-rebuild-initramfs`, `nvidia-configure-boot-args`, `gpu-install-video-codecs`, `gpu-set-power-limit`, `gpu-set-persistence-mode`, `power-set-tuned-profile`, `process-signal`, `process-renice`, `system-reboot`, `system-reboot-firmware`) with strict per-action argument validation. Raw commands (`sh`, `env`, `dnf`, `systemctl`, etc.) are rejected with exit code `64`.
- **Constrained Batch Mode:** `--batch` reads tab-separated action lines (at most 16 actions, 4096 bytes per line) restricted strictly to driver and kernel transaction actions, failing fast on malformed input or step failure.
- **Trusted Execution Environment:** The helper pins `PATH=/usr/sbin:/usr/bin:/sbin:/bin`, sets `umask 022`, strips `LD_*`, `IFS`, `ENV`, `BASH_ENV`, and test variables, resolves binaries only from fixed system paths, verifies UID-0 ownership and refuses symlink traversal on `/run/lock/ro-control/driver-transaction.lock`, and binds secondary `pkcheck` category checks to the `(PID, start_time, UID)` process 3-tuple when `/proc` start-time metadata is available.
- **Production vs. Test Isolation:** Helper test overrides (`RO_CONTROL_HELPER_TEST_MODE=1`, `RO_CONTROL_HELPER_TEST_BIN_DIR`, `RO_CONTROL_HELPER_TEST_ROOT`) and `CommandRunner` command/helper overrides are disabled whenever running as UID 0 (root) and require explicit opt-in during unprivileged automated testing.
- **Defense in Depth:** `CommandRunner::runPrivilegedAction` / `runPrivilegedActionBatch` and `DnfManager` validate action IDs, arguments, and package names before invoking `pkexec`, never auto-retry on Polkit authorization denial (`exit 126`), and avoid logging raw untrusted arguments.
