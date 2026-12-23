# ADR-001: System Service Ownership and Authorization Boundaries

**Status:** Accepted as a foundational Phase 1 decision
**Date:** 2026-12-06

---

## 1. Component Responsibilities

| Component | Sorumluluk |
| --- | --- |
| **System service** (`ro-control --daemon` / `ro-control.service`) | Sole writer of fan and GPU power settings. It manages persistent machine policy (`/var/lib/ro-control/policy.conf` or `RO_CONTROL_POLICY_FILE`), temperature sampling, and thermal safety. It authorizes the D-Bus caller through Polkit, validates the device and parameters, serializes hardware writes per device, reads back the result, and records the operation. |
| **Graffic interface**(`ro-control`) | The system service status reads, collects user input, shows the status when receiving request and writes to the screen as verified result. The theme holds language, navigation and renewal preferences within the user (`XDG_CONFIG_HOME`). It does not write directly to the hardware; its `FanController`/`PowerController` does not run the writing cycle. |
| **CLI** (`ro-control fan ...`, `ro-control power ...`) | The same process calls through the system service client. The existing commands protect JSON contract and output codes ( `0` success, `1` operation/station error, `2` invalid CLI usage). It does not write directly to the hardware. |
| **Session component** (GUI tray / `ro-control-user.service`) | Provides desktop notifications (`HealthGuard` alerts) and user-session integrations. During the transition, its session D-Bus bridge relays read-only telemetry and thermal alerts. It rejects privileged writes locally with `AccessDenied` and does not forward them to the system service. |

---

## 2. System D-Bus, Interface Version and Service Unit Relationship

- **System D-Bus name:**`io.github.ProjectRoASD.rocontrol` (system bus). The tests use a special D-Bus address for system connection. Control1 calls on the session bus cannot be authorized by Polkit.
- **Nesne yolu:** `/io/github/ProjectRoASD/rocontrol`
- **Surized control interface:**`io.github.ProjectRoASD.rocontrol.Control1`
  - Configured JSON responses, stable device IDs (`deviceId`), the code of the process (`ok`, `unauthorized`, `invalid_argument`, `invalid_target`, `unsupported`, `thermal_override_active`, `busy`, `provider_error`, `service_unavailable`), istenen (`requested*`) and applied (`applied*`) status separation, sample availability (`sampleAvailable`).
  - Signals: `FanStateChanged(QString deviceId, QString stateJson)`, `PowerStateChanged(QString deviceId, QString stateJson)`, `ThermalAlert(QString source, int temperatureC, int thresholdC)`, `AuditEvent(QString eventJson)` (may be defined for pad compatibility; in order to avoid leakage to unauthorized clients, the general system does not be published on the bus and rejected for default policy in the D-Bus configuration.
- **Companium interface:** `io.github.ProjectRoASD.rocontrol` (available 15 methods and 2 signals are protected; the methods of writing on the system bus are internally passed through the `Control1` authorization and verification line, the only read telemetry methods are from the data access layer policy).
- **Systemd birimleri:**
  - `data/systemd/ro-control.service.in`: The system unit ( `Type=dbus`, `BusName=io.github.ProjectRoASD.rocontrol` ) , `ExecStart=@CMAKE_INSTALL_FULL_BINDIR@/ro-control --daemon --system`. D-Bus object/ad record is terminated by giving zero-out code ( `1` ) with clear error message if fail.
  - `data/dbus/io.github.ProjectRoASD.rocontrol.conf`: System D-Bus policy file (the owner of `root` name, local users can call `Control1` and compatibility interfaces; access authorization is controlled by Polkit in service; `AuditEvent` signal is blocked for default users.
  - `data/systemd/ro-control-user.service.in`: The user service provides desktop notifications and a read-only session D-Bus telemetry bridge (`--session-bridge`). It neither starts hardware controllers nor forwards privileged writes. It reads the fan status when it starts, which also starts the system service, and then every 15 s while that is running: the system service only measures the temperature for clients that read, and ends without them. The bridge remains available throughout the 1.x series and is scheduled for removal in 2.0.

---

### D-Bus caller ID and GPU selection

Adapters use the call context established in the service object that is exported by Qt. The unique sender name and D-Bus connection is sent from this context to common transaction processors. The authorization system confirms the bus and the sender's bus credentials. When the authorization decision is not received, the transaction is rejected. The Audit record is created from the same call context. The competent thermal protection path works directly through the D-Bus processors directly from the `FanController`.

Legacy `SelectGpu(int) → bool`because it alters the target of shared tracking and affects the temperature of selected GPU fan and thermal protection inputs `manage-fan` gerektirir. Qt D-Bus uses delayed response. The ID query of the sender, Polkit call and final sender control is asynchronous. After the authorization is given, inventory is read in a separate Qt thread pool from the thermal sampling worker. The service accepts the only choice request at the same time. The request for closing the connection or expired for 30 seconds is terminated. If the authorization takes Polkit The cancellation ID is sent. Responses cannot affect the current request.

The index is resolved to the NVIDIA UUID in the cache instantly. After authorization, the index–UUID match is reapproved. The GPU telemetry index takes UUID and metrics from the same provider line. The repeated index invalidates the UUID or PCI address provider response. The previous sampling is excreted when a selection changes. The index that appears to be re-numbered is updated according to UUID. If the GPU disappears or the temperature is invalid, the fan and the temperature will be invalid. HealthGuard protects the latest verified thermal inputs. The sensor data that matches UUID can not be used as the temperature of the selected NVIDIA GPU. The choice of the GUI’s GPU display remains in the local audience.

The selection record is recorded atomically as the UUID and the last seen index to the `.gpu-selection` file next to the QSettings location. The current `gpu/selectedIndex` value is an initial tip verified on the first pass. After successful registration, the choice of working time is published. The registration failure returns the `false` and the audit detail is recorded. The next file commit to the hardware queries are made in the service thread to enter another selection or cancellation callback between registration and broadcasting.

### Session bridge security model, telemetry access limits and audit security

- **Session bridge and read-only boundary:** `RoControlSessionBridge` does not forward privileged session-bus methods (`SetFanMode`, `CycleFanMode`, `ApplyFanCurvePreset`, `SetFanSpeed`, `SetPowerLimit`, `SetPersistenceMode`, `SetClockOffsets`, `SetFanSmoothing`) to the system service. It immediately rejects them with `org.freedesktop.DBus.Error.AccessDenied`. This prevents clients sharing authorization through the bridge’s system-bus identity or the `auth_admin_keep` cache. For read-only calls (`GetTelemetry`, `GetThermalStatus`, `GetFanModes`), the bridge verifies the sender’s unique bus name and UID. Clients changing state call the system-bus `io.github.ProjectRoASD.rocontrol.Control1` interface or the system-bus legacy interface directly.
- **Telemetri and data access layers (`DataAccessTier` — Sentinel compatible limits):
  - `GeneralTelemetry` (`io.github.ProjectRoASD.rocontrol.read-status`, inactive `allowUserInteraction = false`): `Control1` status/ability readings (`GetFanCapabilities`, `GetFanStatus`, `GetPowerStatus`) and general telemetry methods of inheritance (`GetTelemetry`, `GetThermalStatus`, `GetGpuHealth`, `GetGpuDevices`, `GetFanModes`). It works without requesting admin approval for local session users; rejects unaffirmed or unauthorized clients quietly.
  - `SensitiveProcesses` (`io.github.ProjectRoASD.rocontrol.read-processes`, manager authorized): Since the system service has seen the GPU processes of all users as root, `GetGpuProcesses` opens only to authorized clients.
  - `AuditRecords` (`io.github.ProjectRoASD.rocontrol.read-audit`, manager authorized): `Control1::GetAuditLog` can only be read by authorized clients.
  - `HardwareControl` (`manage-fan`/`manage-power`, manager authorized): Hardware and machine policy writing operations.
  - This layer structure provides expandable foundation to provide precise process/management data with low privileged observation flows in the future Sentinel integration with separate policies.
- **Audit security:** `AuditEvent` the signal does not be published in the general system bus and `io.github.ProjectRoASD.rocontrol.conf` In the default users are blocked. Audit records protect the corrected caller and transaction result; raw unreliable client arguments, control characters and ID information are not recorded. Memory usage `200` registered ring buffer and fixed area length limits (`action <= 64`, `target <= 128`, `detail <= 256`) limited to.

---

## 3. How the Service Reaches the Hardware

- **Linux `hwmon` (`/sys/class/hwmon`) and `nvidia-smi` (power limit, permanent mode):** Root is read and written directly from session by authorized system service.
- **NVIDIA NVML (fan speed and clock offsets):** The service loads the driver's own library, `libnvidia-ml.so.1`, at run time. It needs neither a graphical session nor Coolbits, unlike `nvidia-settings` (NV-CONTROL), which it replaced and which could not work from the service. Without the driver these controls do not exist.
  - **Decision:** The only owner of the policy decision is the system service. The session bridge can relay a decision of the service. It cannot make one on the client’s behalf.
  - A card keeps a fixed fan speed after the process that set it has ended. The service returns the fans to the hardware when it stops, and systemd runs `ro-control --restore-fans` after every end of the service, including a crash.

---

## 4. `HealthGuard` and `FanController` Priority Relationship (Product Decision)

- ** Priority rule:** Thermal safety protection (`safetyOverrideActive == true`, i.e. `gpuTemperatureC >= thermalThresholdC` or `HealthGuard` critical temperature condition)** is always on the user fan mode and manual speed requests.
- **Product decision (Reddema + Open Notification):**
  - The hardware fan is locked at `%100` speed when thermal protection is enabled.
  - At this time the fan mode or manual speed change requests are**red** and the configured `thermal_override_active` result code is rotated (the case and safety lock are not changed).
  - Thermal protection only ends automatically when the temperature falls under the `thermalThresholdC - 5°C` (toparation share) and the registered policy is reapplied.
  - GUI and CLI status responses `safetyOverrideActive`, `effectiveMode` (`"safety_override"`), `configuredMode` (registration policy), `gpuTemperatureC` and `thermalThresholdC` shows the areas together.

---

## 5. Conducting while Service isn’t Overcoming

- When the system cannot be reached (`org.freedesktop.DBus.Error.ServiceUnknown`, `NoReply`, no connection):
  - **Status queries and settings changes** return `service_unavailable` on the client.
  - GUI shows a state of "unable to access Service" and disables control buttons.
  - The CLI reports that the service is unavailable on `stderr` and exits with code `1`. JSON mode preserves the same status and error behavior.
  - **A second return (fallback) way that writes right to hardware is absolutely not opened. This protects the guarantee of single writing.

---

## 6. Decision Matrix

| Senaryo | Decision Veren Process | Expected Behavior |
| --- | --- | --- |
| **Two users open the same device** | System service | Both GUI or CLI clients connect to the same system service. The service queues writes per device and verifies each caller’s unique D-Bus name separately through Polkit. Both clients receive results through signals. |
| **The GUI closes** | System service | Machine fan and power policy and thermal protection continue in the system service. Closing the GUI does not reset the hardware to `auto`. |
| **The service restarts** | System service | The service loads the persistent machine policy (`/var/lib/ro-control/policy.conf`), probes the hardware again, matches stable device IDs, and applies the policy. Clients read current state after D-Bus `serviceRegistered` or reconnection. |
| **Thermal protection activates** | System service (`FanController` + `HealthGuard`) | The service forces the hardware to `%100` fan speed and emits `ThermalAlert` and `FanStateChanged`. User changes return `thermal_override_active`. The GUI and CLI display the active override. |
| **A second daemon instance starts** | System service | The D-Bus name is already owned. The second instance exits immediately with a clear error and code `1`, without touching the hardware. |
