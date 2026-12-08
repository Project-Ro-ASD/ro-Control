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
