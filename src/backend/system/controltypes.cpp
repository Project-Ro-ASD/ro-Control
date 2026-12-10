#include "controltypes.h"

#include <QJsonDocument>

namespace RoControl {

QString polkitActionForDataTier(DataAccessTier tier) {
  switch (tier) {
  case DataAccessTier::GeneralTelemetry:
    return QString::fromLatin1(kPolkitActionReadStatus);
  case DataAccessTier::SensitiveProcesses:
    return QString::fromLatin1(kPolkitActionReadProcesses);
  case DataAccessTier::AuditRecords:
    return QString::fromLatin1(kPolkitActionReadAudit);
  case DataAccessTier::HardwareControl:
    return QString::fromLatin1(kPolkitActionManageFan);
  }
  return QString::fromLatin1(kPolkitActionReadAudit);
}

bool allowsInteractiveAuthForDataTier(DataAccessTier tier) {
  // General system telemetry must never trigger admin authentication prompts.
  return tier != DataAccessTier::GeneralTelemetry;
}

QString resultCodeToString(ControlResultCode code) {
  switch (code) {
  case ControlResultCode::Ok:
    return QStringLiteral("ok");
  case ControlResultCode::Unauthorized:
    return QStringLiteral("unauthorized");
  case ControlResultCode::InvalidArgument:
    return QStringLiteral("invalid_argument");
  case ControlResultCode::InvalidTarget:
    return QStringLiteral("invalid_target");
  case ControlResultCode::Unsupported:
    return QStringLiteral("unsupported");
  case ControlResultCode::ThermalOverrideActive:
    return QStringLiteral("thermal_override_active");
  case ControlResultCode::Busy:
    return QStringLiteral("busy");
  case ControlResultCode::ProviderError:
    return QStringLiteral("provider_error");
  case ControlResultCode::ServiceUnavailable:
    return QStringLiteral("service_unavailable");
  }
  return QStringLiteral("provider_error");
}

ControlResultCode resultCodeFromString(const QString &value) {
  const QString lower = value.trimmed().toLower();
  if (lower == QStringLiteral("ok")) {
    return ControlResultCode::Ok;
  }
  if (lower == QStringLiteral("unauthorized")) {
    return ControlResultCode::Unauthorized;
  }
  if (lower == QStringLiteral("invalid_argument")) {
    return ControlResultCode::InvalidArgument;
  }
  if (lower == QStringLiteral("invalid_target")) {
    return ControlResultCode::InvalidTarget;
  }
  if (lower == QStringLiteral("unsupported")) {
    return ControlResultCode::Unsupported;
  }
  if (lower == QStringLiteral("thermal_override_active")) {
    return ControlResultCode::ThermalOverrideActive;
  }
  if (lower == QStringLiteral("busy")) {
    return ControlResultCode::Busy;
  }
  if (lower == QStringLiteral("service_unavailable")) {
    return ControlResultCode::ServiceUnavailable;
  }
  return ControlResultCode::ProviderError;
}

QJsonObject ControlResult::toJsonObject() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("ok"), isOk());
  obj.insert(QStringLiteral("code"), resultCodeToString(code));
  obj.insert(QStringLiteral("message"), message);
  if (!deviceId.isEmpty()) {
    obj.insert(QStringLiteral("deviceId"), deviceId);
  }
  if (!requestedValue.isEmpty()) {
    obj.insert(QStringLiteral("requestedValue"), requestedValue);
  }
  if (!appliedValue.isEmpty()) {
    obj.insert(QStringLiteral("appliedValue"), appliedValue);
  }
  if (!data.isEmpty()) {
    obj.insert(QStringLiteral("data"), data);
  }
  return obj;
}

QString ControlResult::toJsonString() const {
  return QString::fromUtf8(
      QJsonDocument(toJsonObject()).toJson(QJsonDocument::Compact));
}

ControlResult ControlResult::fromJsonObject(const QJsonObject &obj) {
  ControlResult result;
  result.code =
      resultCodeFromString(obj.value(QStringLiteral("code")).toString());
  result.message = obj.value(QStringLiteral("message")).toString();
  result.deviceId = obj.value(QStringLiteral("deviceId")).toString();
  result.requestedValue =
      obj.value(QStringLiteral("requestedValue")).toString();
  result.appliedValue = obj.value(QStringLiteral("appliedValue")).toString();
  if (obj.value(QStringLiteral("data")).isObject()) {
    result.data = obj.value(QStringLiteral("data")).toObject();
  }
  return result;
}

ControlResult ControlResult::fromJsonString(const QString &json) {
  QJsonParseError err;
  const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &err);
  if (err.error != QJsonParseError::NoError || !doc.isObject()) {
    ControlResult result;
    result.code = ControlResultCode::ProviderError;
    result.message = QStringLiteral("Malformed JSON response from service.");
    return result;
  }
  return fromJsonObject(doc.object());
}

QJsonObject AuditRecord::toJsonObject() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("timestamp"), timestamp);
  obj.insert(QStringLiteral("action"), action);
  obj.insert(QStringLiteral("target"), target);
  obj.insert(QStringLiteral("caller"), caller);
  obj.insert(QStringLiteral("code"), resultCodeToString(code));
  obj.insert(QStringLiteral("detail"), detail);
  return obj;
}

QString resolvedDBusServiceName() {
  const QString overrideName =
      qEnvironmentVariable("RO_CONTROL_DBUS_SERVICE").trimmed();
  return overrideName.isEmpty() ? QString::fromLatin1(kDBusServiceName)
                                : overrideName;
}

QDBusConnection resolvedDBusConnection(bool forceSystemBus,
                                       bool forceSessionBus) {
  if (forceSystemBus) {
    return QDBusConnection::systemBus();
  }
  if (forceSessionBus) {
    return QDBusConnection::sessionBus();
  }
  const QString busEnv =
      qEnvironmentVariable("RO_CONTROL_DBUS_BUS").trimmed().toLower();
  if (busEnv == QStringLiteral("session")) {
    return QDBusConnection::sessionBus();
  }
  return QDBusConnection::systemBus();
}

} // namespace RoControl
