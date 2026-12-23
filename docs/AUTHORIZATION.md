# Security Architecture and Authorization Matrix

This document describes the **ro-Control** (`v1.3.5`) privilege separation architecture and its trust boundaries, D-Bus and Polkit authorization contracts, hardware safety mechanisms, and ecosystem boundaries. It follows the design decisions in `docs/ARCHITECTURE.md` and `docs/ADR-001-SERVICE-OWNERSHIP.md`.

---

## 1. Trust Limits and Privilege Model (Lowest Privilege Principle)

ro-Control is divided into four-layer defender trust limit instead of a single piece privileged desktop application:

```
┌────────────────────────────────────────────────────────────────────────────┐
│ 1. USER SESSION (UNPRIVILEGED UID != 0)                                   │
│  • ro-Control GUI (QML and C++ client proxies) and read-only CLI           │
│  • Local read-only telemetry: /proc, /sys/class/{drm,hwmon,power_supply}    │
│  • User-session actions: PipeWire/pactl and user systemd units              │
│  • RoControlSessionBridge (--session-bridge): read-only relay              │
└───────────────────┬────────────────────────────────────┬───────────────────┘
                    │ System D-Bus (Control1)            │ pkexec (one-shot)
                    ▼                                    ▼
┌───────────────────────────────────────┐  ┌─────────────────────────────────┐
│ 2. SYSTEM SERVICE (root, systemd)      │  │ 3. ACTION HELPER (root)         │
│  • ro-control --daemon --system       │  │  • /usr/libexec/ro-control-helper│
│  • Sole owner of hardware writes      │  │  • Fixed subcommand allowlist   │
│  • PolkitAuthorizer (system-bus-name)  │  │  • pkcheck (PID,START_TIME,UID) │
│  • Thermal loop and safety lock       │  │  • /run/lock/ro-control/        │
│  • /var/lib/ro-control/policy.conf     │  │    driver-transaction.lock      │
└───────────────────┬───────────────────┘  └────────────────┬────────────────┘
                    │                                       │
                    ▼                                       ▼
┌────────────────────────────────────────────────────────────────────────────┐
│ 4. KERNEL, SYSTEM SERVICES, AND EXTERNAL INTEGRATION BOUNDARIES             │
│  • Hardware drivers (NVML/nvidia-smi, DRM/sysfs hwmon)                       │
│  • System services (systemd, logind, UDisks2, NetworkManager, tuned/ppd)    │
│  • External local components: Sentinel IPC (same-UID Unix socket only),    │
│    Ro-Store (unprivileged app launch and read-only status)                  │
└────────────────────────────────────────────────────────────────────────────┘
```

### Basic Safety Principles
1. **Individual GUI:** Desktop interface works with the identity of the session user from the desktop launcher. In the dual file there is no `setuid` bit. The privilege for local telemetry is not increased.
2. **Single Hardware Policy ownership (`ADR-001`):** Continuous fan curve, thermal protection ( `HealthGuard`) and GPU power policy are only operated by system service ( `ro-control --daemon --system`). Client proxies ( `ControlClient` connected `FanController`/`PowerController`) do not write directly to the hardware.
3. **Independent-Indoor (Fail-Closed) Authorization:** Polkit when the authorization is not accessible to the service (without connection) `4 s`, interactive `30 s`), istemci D-Bus the connection is rejected when the disconnection or the response is uncertain (`Unauthorized` / `ServiceUnavailable`) and mutation worker is not called. The known GPU inventory, selected GPU, primary fan target or sleep status changes, the fan/power request `InvalidTarget` takes the result.
4. **Session and System Separation:** User session `RoControlSessionBridge` on the data path, status changer calls (`SetFanMode`, `SetPowerLimit` etc.) locally rejects with `org.freedesktop.DBus.Error.AccessDenied`, cross client authorization (confused-deputy) blocks.
5. **Atomic Persistence and Symbolic Link Protection:** The policy file (`/var/lib/ro-control/policy.conf`) across the machine is stored with `0600` permissions (`StateDirectoryMode=0700`, `UMask=0077` ). `PolicyStore` symbolic ties reject the targets outside the normal file and the existing policy files on 1 MiB before reading or writing. The board service limit is based on the retention of the machine policy in the array in root control.

---

## 2. Security Architecture Inventory (18 Component)

| # | Component | Source Files | Trust Limit | Access Scope | Authorization Requirements | Error and Secure Return Behavior |
|---|---|---|---|---|---|---|
| 1 | **ro-Control GUI** | `src/main.cpp`, `src/qml/` | Unrestricted user session (`UID != 0`) | Local read-only telemetry, user settings ( `QSettings`), D-Bus client calls | Normal user. requests hardware/system changes via `ControlClient` or `pkexec`/D-Bus | Single sample lock (`QLocalServer`, `0700` work directory). If there is no service, the only read telemetry continues to work, the control controls pass to the disabled/end status |
| 2 | **System Daemon** | `src/main.cpp` (`--daemon --system`), `src/backend/system/dbusservice.cpp` | Privileged system service (`UID 0`, `ro-control.service`) | GPU and hwmon fan PWM, `nvidia-smi` / NVML, `/var/lib/ro-control`, system D-Bus | `root` (systemd `Type=dbus`, `NoNewPrivileges=yes`, `ProtectHome=yes`, `PrivateTmp=yes`) | On loss of thermal data or daemon shutdown, it attempts a safe fan fallback according to the current protection state. After an irregular shutdown, systemd runs `ro-control --restore-fans`. This requires verification on physical hardware. |
| 3 | **ControlClient** | `src/backend/system/controlclient.{h,cpp}` | Unusual client -> System D-Bus vekili | `io.github.ProjectRoASD.rocontrol.Control1` methods and signals | Polkit verification on the system service side per call | `QDBusServiceWatcher` detects the service break instantly with (`serviceAvailable=false`) returns `ControlResultCode`, configured in response, re-syncs the status when service comes |
| 4 | ** Control1 D-Bus Contract** | `src/backend/system/controltypes.{h,cpp}`, `dbusservice.{h,cpp}` | System D-Bus IPC limit ( `io.github.ProjectRoASD.rocontrol.Control1`) | Fan, power, audit log (`GetAuditLog`) and status signals | Polkit action per method + `GetConnectionUnixUser`/`GetConnectionUnixProcessID` client verification | Maximum `8` per client, total `32` simultaneous pending trading limit. `NaN`/`Inf`, over-large JSON(`>16 KiB`) and `InvalidArgument`/`InvalidTarget`+ sanitize audit record |
| 5 | **User Session Bridge** | `src/backend/system/dbusservice.{h,cpp}` (`RoControlSessionBridge`) | User session D-Bus (`--session-bridge`, `UID != 0`) | Only read-only `GetTelemetry`, `GetThermalStatus`, `GetFanModes` and warning signals | The D-Bus UID value bridge process of the patient should match with `geteuid()` | All writing/exclusion calls reject with `AccessDenied`. rejects different UID calls |
| 6 | **PolkitAuthorizer** | `src/backend/system/polkitauthorizer.{h,cpp}` | System service → `org.freedesktop.PolicyKit1.Authority` | `CheckAuthorization` (`system-bus-name` subject) and `CancelCheckAuthorization` | Queries the Polkit authority over the system bus | Runs asynchronously to keep the thermal event loop responsive. On disconnect or timeout it calls `CancelCheckAuthorization` and returns `authorized=false`. |
| 7 | **Food and Policy Repository** | `src/backend/system/policystore.{h,cpp}` | Machine policy storage limit (`/var/lib/ro-control/policy.conf`) | `FanControl`, `FanControl_cpu`, `FanControl_sys`, `Power`, `HealthGuard`, `Meta` INI groups | Only `root` service can write ( `0600`, index `0700`) | The background thread confirms the persistence with `QSettings::status()`. If the writing fails, the `ProviderError` returns. The processor may have applied change before |
| 8 | **FanController** | `src/backend/fan/fancontroller.{h,cpp}` | The only proxy in GUI. Hardware fan controller in Daemon | Primary verified GPU fan target (NVML or verified `hwmon` PWM). secondary CPU/casa fans are read only plugometer | `manage-fan` for changes. `read-status` for status reading | It only makes writing in the primary GPU target verified. If the sensor data is amazed (the validity period of the engine is expired or invalid), the target is lost or running the existing return path if the daemon is closed. If the Critical lock is enabled, the invalid measurement lock does not automatically remove |
| 9 | **PowerController** | `src/backend/power/powercontroller.{h,cpp}` | Only proxy in GUI. GPU power and system power profile controller in Daemon | `nvidia-smi -pl/-pm`, NVML clock offsets, `net.hadess.PowerProfiles` / `powerprofilesctl` / `tuned-adm` | `manage-power` for changes. `read-status` for status reading | `std::isfinite` and hardware makes min/max limit verification. `Unsupported` rotary and no writing in the hardware that is not read/repaired. |
| 10 | **HealthGuard** | `src/backend/system/healthguard.{h,cpp}` | Thermal thresholds and safety alerts | GPU and CPU temperature samples, warning and critical thresholds | Local thermal evaluation in the daemon and warning broadcasts | Clamps invalid thresholds to the safe range (`41..124 °C`) and enforces warning below critical. The critical threshold triggers the `FanController` safety lock. It operates independently of Sentinel and the GUI. |
| 11 | **Driver Center** | `src/backend/drivers/drivercenter.{h,cpp}`, `src/backend/nvidia/drivertransaction.cpp` | Inefficient preparation/correction + `pkexec ro-control-helper` transaction execution | Core/drive compatibility analysis, `dnf`, `akmods`, `dracut`, `grubby` sub-signs | `io.github.ProjectRoASD.rocontrol.manage-drivers` (`auth_admin_keep`) | Free shell command does not run. They verify the package names and core versions with the list of permission. Simultaneous operations with `/run/lock/ro-control/driver-transaction.lock` (`flock`) block `EX_TEMPFAIL (75)` |
| 12 | **SystemdProvider** | `src/backend/services/systemdprovider.{h,cpp}` | `org.freedesktop.systemd1` D-Bus client (system and user data way) | Unit listing and `StartUnit`/`StopUnit`/`RestartUnit`/`EnableUnitFiles`/`DisableUnitFiles` | Systemd's own Polkit interactive authorization (`allowInteractiveAuthorization`) in the system units. Logholder authorization in the user units | Only accept valid unit names. They eler old responses with request ID/subjection tracking. They refused authorization and offer timeout as open error to the user |
| 13 | **Process Management** | `src/backend/monitor/processmonitor.{h,cpp}`, `gpumonitor.cpp` | `/proc` ID reader and Linux process operations | Same user processes (`pidfd_open`+`pidfd_send_signal`/`setpriority`) for different user processes. `ro-control-helper` for different user processes | Log authorization for your own processes. `manage-processes` (`auth_admin`) for privileged signal/negative quantity | `PID <= 1` and `getpid()` refuses to exact targets. Limits the signal set with `{1, 2, 9, 15, 18, 19}`. The direct signal goes through pidfd. Priority and privileged utility rechecks the starting time on the road and remains the race window in the numerical PID call |
| 14 | **OEM Device Center** | `src/backend/oem/oemcenter.cpp`, `src/backend/monitor/devicemanagement.cpp`, `desktopcontrols.cpp` | Hardware discovery (`/sys/class/dmi`, `/sys/bus/platform`, `power_supply`, `backlight` ) + system D-Bus services | Battery telemetry, provider D-Bus and open user approval, `UPower`/`PowerProfiles`, `login1.Session.SetBrightness`, `UDisks2` binding/letarma, `NetworkManager`, PipeWire audio | Each subsystem own system D-Bus Polkit policy (UDisks2, NetworkManager, login1, PowerProfiles) | Only available and written on sysfs can be controlled by the OEM properties. It does not write experimental EC/MSR/voltage. Callback (readback) verification after writing |
| 15 | **AI Runtime Center** | `src/backend/ai/airuntimecenter.cpp` | Unprivileged local runtime discovery | Reads local Ollama, vLLM, and llama.cpp HTTP or process status from read-only endpoints and reports GPU VRAM and compatibility | Regular user, without privileged operations | Enforces connection timeouts and size limits. It never interprets model or runtime data as a system command. |
| 16 | **Sentinel Connection** | `src/backend/ai/sentinelclient.cpp` | Per-user local Unix-domain socket (`~/.sentinel/run/daemon.sock`) | Read-only status and diagnostic exchange (`QLocalSocket`) | Validates peer credentials with `SO_PEERCRED` and `uid == geteuid()` and checks socket and directory permissions and symbolic links | Immediately closes the connection on a different UID, including root, unsafe ownership or permissions, symbolic links, or frames `>256 KiB`. It never executes Sentinel text as a command or hardware write request. |
| 17 | **Ro-Store Integration** | `src/backend/store/rostoreclient.cpp`, `repometadata.cpp`, `src/backend/ecosystem/ecosystemcenter.cpp` | Unprivileged desktop integration (`launch_app_only`) and local RPM repository metadata reader | Read-only parsing of `/etc/yum.repos.d/*.repo`, detection and launch of the `ro-store` desktop application | Regular user (`QProcess::startDetached`, without privilege escalation) | Ro-Store and DNF own package installation, removal, and GPG verification. The integration rejects URL and argument injection and distinguishes the Ro-Repo source archive from RPM repository IDs. |
| 18 | **Package and Service Configurations** | `packaging/rpm/ro-control.spec`, `data/systemd/*.service.in`, `data/dbus/*.conf`, `data/polkit/*.policy.in`, `data/helpers/ro-control-helper.sh.in` | RPM package installation, systemd unit isolation, D-Bus data path policy and Polkit rules | `/usr/bin/ro-control` (`0755`), `/usr/libexec/ro-control-helper` (`0755`), `/var/lib/ro-control` (`0700`) | RPM root installation. D-Bus `user="root"` hosted on time of operation and Polkit actions | `AuditEvent` signal restricts the D-Bus data path policy only to `root` receiver. `allow_gui` does not contain additional description. `NoNewPrivileges` in systemd units, `ProtectHome`, `PrivateTmp`, `RestrictSUIDSGID`, `LockPersonality` insulation |

---

## 3. Polkit Action Policy

The 8 Polkit action and default authorization rules defined in `data/polkit/io.github.ProjectRoASD.rocontrol.policy.in`:

| Polkit Action ID ( `action_id`) | Scope and Purpose | `allow_any` | `allow_inactive` | `allow_active` | Interactive Authentication |
|---|---|---|---|---|---|
| `io.github.ProjectRoASD.rocontrol.read-status` | General system, thermal, fan and power telemetry reading ( `GeneralTelemetry` ) | `auth_admin` | `yes` | `yes` | No ( `flags = 0`, max. `4 s`) |
| `io.github.ProjectRoASD.rocontrol.read-processes` | Reading the process list running on the GPU ( `SensitiveProcessTelemetry`) | `auth_admin` | `auth_admin` | `auth_admin_keep` | Yes (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.read-audit` | In-service security check-out (`GetAuditLog`) | `auth_admin` | `auth_admin` | `auth_admin_keep` | Yes (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.manage-fan` | GPU fan mode, speed, special curve, softening and thermal threshold | `auth_admin` | `auth_admin` | `auth_admin_keep` | Yes (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.manage-power` | GPU power limit, power profile, persistent mode, clock offsets and `tuned` profile | `auth_admin` | `auth_admin` | `auth_admin_keep` | Yes (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.manage-processes` | Sending signals verified to other user processes and assigning negative `nice` | `auth_admin` | `auth_admin` | `auth_admin` | Yes (`pkcheck --allow-user-interaction`) |
| `io.github.ProjectRoASD.rocontrol.manage-drivers` | Driver/DNF/akmods/dracut operations via `pkexec /usr/libexec/ro-control-helper` | `auth_admin` | `auth_admin` | `auth_admin_keep` | Yes (`pkexec`, `allow_gui` **yoktur**) |
| `io.github.ProjectRoASD.rocontrol.system-reboot` | Restart the controlled system after the drive operation (`systemctl reboot` ) | `auth_admin` | `auth_admin` | `auth_admin` | Yes (her seferinde `auth_admin`) |

---

## 4. D-Bus and Auxiliary Vehicle Authorization Matri

### 4.1 `io.github.ProjectRoASD.rocontrol.Control1` (System Data Road — Primary Contract)

| D-Bus Method / Signal | Polkit Eylemi | Interactive | Input and Target Verification | Audit Registration ( `AuditRecord`) | Persistence (`PolicyStore`) |
|---|---|---|---|---|---|
| `GetFanCapabilities(deviceId)` | `read-status` | No. | `isValidDeviceTarget(deviceId)` | Only in the power redd ( `unauthorized`) | No |
| `GetFanStatus(deviceId)` | `read-status` | No. | `isValidDeviceTarget(deviceId)` | Only in the power redd ( `unauthorized`) | No |
| `SetFanMode(deviceId, mode)` | `manage-fan` | Yes | Current mode set ( `auto`, `silent`, `balanced`, `performance`, `manual`, `custom` ) , primary target, fresh GPU temperature( `auto` except), `safetyOverrideActive == false`, target lock | Success refused authorization and error recorded in the processor | `FanControl*` (`policy.conf`) |
| `SetFanSpeed(deviceId, percent)` | `manage-fan` | Yes | `0 <= percent <= 100`, primary control target, fresh GPU temperature, `safetyOverrideActive == false`, target lock | Success refused authorization and error recorded in the processor | `FanControl*` (`policy.conf`) |
| `SetFanCurve(deviceId, curveJson)` | `manage-fan` | Yes | Primary control target, UTF-8 size `<= 16384` bytes, valid JSON series, `2..8` spot (`20..100 °C`, `0..100%`) | Success refused authorization and error recorded in the processor | `FanControl*` (`policy.conf`) |
| `ApplyFanCurvePreset(deviceId, preset)` | `manage-fan` | Yes | Primary control target and the `FanController::isValidCurvePresetName(preset)` allowlist. Unknown names are rejected. | Success, authorization denial, or safe validation detail | `FanControl*` (`policy.conf`) |
| `ResetFanCurve(deviceId)` | `manage-fan` | Yes | Primary control target and `controlSupported()` | Success refused authorization and error recorded in the processor | `FanControl*` (`policy.conf`) |
| `SetFanSmoothing(deviceId, en, up, down, hyst)` | `manage-fan` | Yes | Primary control target, `0 <= up,down <= 100`, `-1 <= hyst <= 15` | Success, authorization denial, or error recorded by the handler | `FanControl*` (`policy.conf`) |
| `SetThermalThreshold(deviceId, tempC)` | `manage-fan` | Yes | Primary control target, `50 <= tempC <= 105` (the material is limited from the top if `tlimit`) | Success refused authorization and error recorded in the processor | `FanControl*` (`policy.conf`) |
| `ResetFanToAuto(deviceId)` | `manage-fan` | Yes | Same verification with `SetFanMode(deviceId, "auto")` | Success refused authorization and error recorded in the processor | `FanControl*` (`policy.conf`) |
| `GetPowerStatus(deviceId)` | `read-status` | No. | `m_power->isValidDeviceTarget(deviceId)` | Only in the power redd ( `unauthorized`) | No |
| `SetPowerLimit(deviceId, watts)` | `manage-power` | Yes | `std::isfinite(watts)` (`NaN`/`Inf` rejection), `0.0 < watts <= 2000.0`, hardware min/machine limits, target lock | Success refused authorization and error recorded in the processor | `Power` (`policy.conf`) |
| `SetPowerPreset(deviceId, preset)` | `manage-power` | Yes | `eco`, `balanced`, `performance`, `custom` permission list + read verification | Success, refused authorization and secure verification detail | `Power` (`policy.conf`) |
| `SetPersistenceMode(deviceId, enabled)` | `manage-power` | Yes | Current power target, `0`/`1` flag | Success refused authorization and error recorded in the processor | `Power` (`policy.conf`) |
| `SetClockOffsets(deviceId, core, mem)` | `manage-power` | Yes | Current power target, `minCore..maxCore` and `minMem..maxMem` limits, `controlSupported()` | Success refused authorization and error recorded in the processor | `Power` (`policy.conf`) |
| `GetAuditLog(limit)` | `read-audit` | Yes | `limit` is the most 200, otherwise default 50 | `unauthorized` registration in authorization redd | No |
| `Signal: FanStateChanged` | Bus broadcast | — | General fan status only, with no sensitive process or audit data | — | — |
| `Signal: PowerStateChanged` | Bus broadcast | — | Only general power status summary | — | — |
| `Signal: ThermalAlert` | Bus broadcast | — | Source, temperature, and threshold summary | — | — |
| `Signal: AuditEvent` | **Disable+`root` D-Bus restriction | — | On the code side D-Bus does not be published. In addition, the `io.github.ProjectRoASD.rocontrol.conf` receiver limits the `root` with ZXQXZ | — | — |

### 4.2 Compatibility Interface (`io.github.ProjectRoASD.rocontrol`) — System Data Road etc. Session Bridge

| Method | System Bus (`ro-control.service`) | User Session Bridge (`--session-bridge`) |
|---|---|---|
| `GetTelemetry()`, `GetThermalStatus()`, `GetFanModes()` | `read-status` (`flags = 0`) is verified by | Only the same UID (`callerUid == geteuid()`) for `ControlClient` only reads |
| `GetGpuHealth()`, `GetGpuDevices()` | `read-status` (`flags = 0`) | Sunulmaz |
| `GetGpuProcesses()` | `read-processes` (`auth_admin_keep`) zorunlu | Sunulmaz |
| `SelectGpu(index)` | `manage-fan`+ live GPU UUID verification+refirmation | Sunulmaz / reddedilir |
| `SetFanMode`, `CycleFanMode`, `ApplyFanCurvePreset`, `SetFanSpeed`, `SetFanSmoothing`, `SetPowerLimit`, `SetPersistenceMode`, `SetClockOffsets` | Related `manage-fan` or `manage-power` Polkit action+`Control1` processors+`PolicyStore` permanent | **Kesin Red (`org.freedesktop.DBus.Error.AccessDenied`):** The session bridge does not run or redirect any write call |

### 4.3 `/usr/libexec/ro-control-helper` Permission List and Second Stage Category Verification

`ro-control-helper` enters through `pkexec` under the `manage-drivers` policy. Before running a subcommand outside the driver category, `enforce_category_policy` verifies that category’s Polkit action with `pkcheck --action-id <category_policy> --process <pid,starttime,uid> --allow-user-interaction`:

| Alt Komut Grubu | Fixed Bottom Commands Allowed | Ek Polkit Kategorisi (`pkcheck`) | Lock and Input Protections |
|---|---|---|---|
| Read-only queries | `auth-check`, `dnf-version` | May run directly (read-only) | Fixed query and executable |
| DNF & NVIDIA drive operations | `dnf-clean-all`, `dnf-install`, `dnf-remove`, `dnf-update`, `nvidia-enable-rpmfusion`, `nvidia-install-driver`, `nvidia-update-driver`, `nvidia-remove-driver`, `nvidia-deep-clean`, `nvidia-build-akmods`, `nvidia-rebuild-initramfs`, `nvidia-configure-boot-args`, `gpu-install-video-codecs` | `manage-drivers` ( verified by `pkexec`) | `/run/lock/ro-control/driver-transaction.lock` (`UID 0` host + normal file and road control + `flock -n`), fixed NVIDIA package permission list, core version verification |
| Power management | `gpu-set-power-limit`, `gpu-set-persistence-mode`, `power-set-tuned-profile` | `manage-power` | GPU index (`0..63`), watts (`1..2000`), persistence (`0`/`1`), and `tuned` profile (`powersave`, `balanced`, `throughput-performance`) |
| Process management | `process-signal`, `process-renice` | `manage-processes` | `PID > 1`, signal `{1, 2, 9, 15, 18, 19}`, good `-20..19`, `/proc/<pid>/stat` `starttime` match |
| System life cycle | `system-reboot`, `system-reboot-firmware` | `system-reboot` | Fixed restart or firmware request. No free argument |

---

## 5. Sentinel and Ecosystem Security Limits

### 5.1 Sentinel Authorization Model Limits
- **Unlimited Access Flat:** Sentinel client (`SentinelClient`) belong to the user only session (`SO_PEERCRED` `uid == geteuid()`) connects access to the local Unix socket in restricted index. `root` rejects the sockets opened by a different UID, including.
- **Direct Processing Flat:** AI model or Sentinel responses are never converted directly to shell command, `ro-control-helper` call or `Control1` mutation.
- **Okuma and Replacement Discrete:** The system change authorizations are completely separate with recognizing/developing reading. Even in the future possible recommendation flows, each change process must pass through open user approval and its Polkit action (`manage-fan`, `manage-power`, `manage-drivers` etc.).
- ** Thermal Protection without leakage:** `HealthGuard` and `FanController` thermal safety lock (`%100` emergency cooling and hardware `auto` return), works completely independently from Sentinel connection and AI working times in system service.

### 5.2 RO-Repo Archiving, Ro-Infrastructure and RO Store Limits
- **Caverical Separation:****RO-Repo source code store** (published/redirecting tools on GitHub. By archiving and developing **Ro-Infrastructure** is planned to be maintained under the roof)** (`/etc/yum.repos.d/*.repo` tank IDs and GPG signed `repomd.xml` header) are separate concepts from each other.
- **Local Service No.:** `Ro-Infrastructure` is the scope of the planned assembly, signing and distribution infrastructure. The real `Ro-Infrastructure` integration is covered by `ROC-INT-001`.
- **RPM Repository IDs and Package Security:** Available RPM repository IDs are not removed without verification. `RepoMetadataParser` `/etc/yum.repos.d` files are only read-only and reports `gpgcheck`/`repo_gpgcheck`/ HTTPS status.
- **RO Store Liability Limit:** Package installation, update and repository security verification is the responsibility of the RO Store/DNF layer. `RoStoreClient` in ro-Control only works as privilegeless desktop launcher with `launch_app_only` contract.

## 6. Operation and authorization life

- D-Bus call connects to Polkit with unique connection name. Client loss and time end cancels untreated request. `Control1` and compatibility signatures are protected. The known target change request is invalid when it comes to authorization response in fan/power adjustments. `SelectGpu` individually verifys live UUID inventory and call. This inspection does not cover the change of the device that the operating system has not yet heard.
- The auxiliary vehicle confirms the first `pkexec` door after the required category vehicle start the upper process PID, start time and `PKEXEC_UID` triples. The missing identification is rejected without the realization of the category query or command execution. [ Polkit pkexec source code](https://github.com/polkit-org/polkit/blob/main/src/programs/pkexec.c)
- `auth_admin_keep` can be reused at action level. Each request is still questioned for the same action and passes through the target verification. There is no retrospective cancellation guarantee for an external process initiated after authorization.
- The system power profile is carried out at the authorization limit of services related to brightness, storage and systemd operations. The expected end condition or re-reading is verified. For the systemd work, the D-Bus request is different situations.
- `PrepareForSleep` subscription `org.freedesktop.login1` system depends on the owner of the data way. The wake up GPU sample generation and caches invalid. The daemon measures the GPU temperature every 250 ms while ro-Control can control a GPU fan or may have left one in manual mode. This does not depend on the GUI or Sentinel. For an NVIDIA card it asks the driver's library (NVML). Without such a fan, and for everything else that `nvidia-smi` reports, it only measures when a client reads the values, at most once a second, and it does not query an NVIDIA card that is asleep. If no fan needs it, the daemon ends 30 s after its last client has left. The next D-Bus call starts it again. The Qt event cycle of the code and depend on the time of the provider run.
- `GetAuditLog` holds a maximum of 200 temporary records, which are gone once the service has ended. UTC time, D-Bus client name, action, target and result returns. Non-stop targets are labeled and the file path of storage failure is not written to the audit record. The systemd and external provider log records are responsible for their services.
