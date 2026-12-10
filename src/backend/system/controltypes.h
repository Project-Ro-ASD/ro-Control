#pragma once

#include <QDBusConnection>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace RoControl {

constexpr auto kDBusServiceName = "io.github.ProjectRoASD.rocontrol";
constexpr auto kDBusObjectPath = "/io/github/ProjectRoASD/rocontrol";
constexpr auto kDBusControlInterface =
    "io.github.ProjectRoASD.rocontrol.Control1";
constexpr auto kDBusLegacyInterface = "io.github.ProjectRoASD.rocontrol";

constexpr auto kPolkitActionReadStatus =
    "io.github.ProjectRoASD.rocontrol.read-status";
constexpr auto kPolkitActionReadProcesses =
    "io.github.ProjectRoASD.rocontrol.read-processes";
constexpr auto kPolkitActionReadAudit =
    "io.github.ProjectRoASD.rocontrol.read-audit";
constexpr auto kPolkitActionManageFan =
    "io.github.ProjectRoASD.rocontrol.manage-fan";
constexpr auto kPolkitActionManagePower =
    "io.github.ProjectRoASD.rocontrol.manage-power";

// Ordered D-Bus / service / Polkit timeout budgets (ms):
//   Non-interactive reads:
//     ServiceAuth (5000) < PolkitCall (5500) < ClientRead (8000)
//   Interactive mutations & audit reads:
//     ServiceAuth (30000) < PolkitCall (31000) < ClientInteractive (35000)
// Keeping the service deadline strictly below Polkit lets the service cancel
// stale Polkit prompts deterministically; keeping the client timeout strictly
// above the service deadline prevents premature client NoReply while an
// authorized mutation is applying or persisting atomically.
constexpr int kNonInteractiveAuthTimeoutMs = 5000;
constexpr int kPolkitNonInteractiveTimeoutMs = 5500;
constexpr int kClientReadTimeoutMs = 8000;
constexpr int kInteractiveAuthTimeoutMs = 30000;
constexpr int kPolkitInteractiveTimeoutMs = 31000;
constexpr int kClientInteractiveTimeoutMs = 35000;

// Extensible data-access classification for Control1, legacy telemetry, and
// future Sentinel integration boundaries.
enum class DataAccessTier {
  GeneralTelemetry,
  SensitiveProcesses,
  AuditRecords,
  HardwareControl
};

QString polkitActionForDataTier(DataAccessTier tier);
bool allowsInteractiveAuthForDataTier(DataAccessTier tier);

enum class ControlResultCode {
  Ok,
  Unauthorized,
  InvalidArgument,
  InvalidTarget,
  Unsupported,
  ThermalOverrideActive,
  Busy,
  ProviderError,
  ServiceUnavailable
};

QString resultCodeToString(ControlResultCode code);
ControlResultCode resultCodeFromString(const QString &value);

struct ControlResult {
  ControlResultCode code = ControlResultCode::Ok;
  QString message;
  QString deviceId;
  QString requestedValue;
  QString appliedValue;
  QJsonObject data;

  bool isOk() const { return code == ControlResultCode::Ok; }

  QJsonObject toJsonObject() const;
  QString toJsonString() const;
  static ControlResult fromJsonString(const QString &json);
  static ControlResult fromJsonObject(const QJsonObject &obj);
};

struct AuditRecord {
  QString timestamp;
  QString action;
  QString target;
  QString caller;
  ControlResultCode code = ControlResultCode::Ok;
  QString detail;

  QJsonObject toJsonObject() const;
};

// Resolves the D-Bus service name (supports RO_CONTROL_DBUS_SERVICE override
// for isolated integration tests).
QString resolvedDBusServiceName();

// Resolves the D-Bus connection (system bus by default; session bus when
// RO_CONTROL_DBUS_BUS=session or useSessionBus is explicitly requested).
QDBusConnection resolvedDBusConnection(bool forceSystemBus = false,
                                       bool forceSessionBus = false);

} // namespace RoControl
