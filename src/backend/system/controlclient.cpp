#include "controlclient.h"

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QJsonDocument>

namespace RoControl {

ControlClient::ControlClient(QObject *parent, bool forceSystemBus,
                             bool forceSessionBus)
    : QObject(parent),
      m_bus(resolvedDBusConnection(forceSystemBus, forceSessionBus)),
      m_serviceName(resolvedDBusServiceName()), m_watcher(this) {
  m_watcher.setConnection(m_bus);
  m_watcher.addWatchedService(m_serviceName);
  m_watcher.setWatchMode(QDBusServiceWatcher::WatchForRegistration |
                         QDBusServiceWatcher::WatchForUnregistration);

  connect(&m_watcher, &QDBusServiceWatcher::serviceRegistered, this,
          [this](const QString &) { setServiceAvailable(true); });
  connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this,
          [this](const QString &) { setServiceAvailable(false); });

  if (m_bus.isConnected()) {
    m_bus.connect(m_serviceName, QString::fromLatin1(kDBusObjectPath),
                  QString::fromLatin1(kDBusControlInterface),
                  QStringLiteral("FanStateChanged"), this,
                  SLOT(onFanStateChanged(QString, QString)));
    m_bus.connect(m_serviceName, QString::fromLatin1(kDBusObjectPath),
                  QString::fromLatin1(kDBusControlInterface),
                  QStringLiteral("PowerStateChanged"), this,
                  SLOT(onPowerStateChanged(QString, QString)));
    m_bus.connect(m_serviceName, QString::fromLatin1(kDBusObjectPath),
                  QString::fromLatin1(kDBusControlInterface),
                  QStringLiteral("ThermalAlert"), this,
                  SLOT(onThermalAlert(QString, int, int)));
    m_bus.connect(m_serviceName, QString::fromLatin1(kDBusObjectPath),
                  QString::fromLatin1(kDBusControlInterface),
                  QStringLiteral("AuditEvent"), this,
                  SLOT(onAuditEvent(QString)));
  }

  refreshServiceAvailability();
}

bool ControlClient::isServiceAvailable() const { return m_serviceAvailable; }

QString ControlClient::serviceName() const { return m_serviceName; }

void ControlClient::refreshServiceAvailability() {
  bool available = false;
  if (m_bus.isConnected() && m_bus.interface()) {
    available = m_bus.interface()->isServiceRegistered(m_serviceName);
  }
  setServiceAvailable(available);
}

void ControlClient::setServiceAvailable(bool available) {
  if (m_serviceAvailable != available) {
    m_serviceAvailable = available;
    emit serviceAvailableChanged(available);
  }
}

ControlResult ControlClient::callStringMethod(const QString &method,
                                              const QVariantList &args,
                                              int timeoutMs) {
  if (!m_bus.isConnected()) {
    setServiceAvailable(false);
    ControlResult result;
    result.code = ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("D-Bus connection is not available.");
    return result;
  }

  QDBusMessage call = QDBusMessage::createMethodCall(
      m_serviceName, QString::fromLatin1(kDBusObjectPath),
      QString::fromLatin1(kDBusControlInterface), method);
  call.setArguments(args);

  const QDBusMessage reply = m_bus.call(call, QDBus::Block, timeoutMs);
  if (reply.type() == QDBusMessage::ErrorMessage) {
    const QString errName = reply.errorName();
    if (errName == QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown") ||
        errName == QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner") ||
        errName == QStringLiteral("org.freedesktop.DBus.Error.Disconnected") ||
        errName == QStringLiteral("org.freedesktop.DBus.Error.NoReply")) {
      setServiceAvailable(false);
      ControlResult result;
      result.code = ControlResultCode::ServiceUnavailable;
      result.message = QStringLiteral(
                           "ro-Control system service is unavailable (%1).")
                           .arg(reply.errorMessage());
      return result;
    }
    ControlResult result;
    result.code = ControlResultCode::ProviderError;
    result.message =
        QStringLiteral("D-Bus call failed: %1").arg(reply.errorMessage());
    return result;
  }

  setServiceAvailable(true);
  if (reply.arguments().isEmpty()) {
    ControlResult result;
    result.code = ControlResultCode::ProviderError;
    result.message = QStringLiteral("Empty reply from ro-Control service.");
    return result;
  }

  return ControlResult::fromJsonString(reply.arguments().first().toString());
}

ControlResult ControlClient::getFanCapabilities(const QString &deviceId) {
  return callStringMethod(QStringLiteral("GetFanCapabilities"), {deviceId},
                          5000);
}

ControlResult ControlClient::getFanStatus(const QString &deviceId) {
  return callStringMethod(QStringLiteral("GetFanStatus"), {deviceId}, 5000);
}

ControlResult ControlClient::setFanMode(const QString &deviceId,
                                        const QString &mode) {
  return callStringMethod(QStringLiteral("SetFanMode"), {deviceId, mode});
}

ControlResult ControlClient::setFanSpeed(const QString &deviceId, int percent) {
  return callStringMethod(QStringLiteral("SetFanSpeed"), {deviceId, percent});
}

ControlResult ControlClient::setFanCurve(const QString &deviceId,
                                         const QJsonArray &curvePoints) {
  const QString curveJson =
      QString::fromUtf8(QJsonDocument(curvePoints).toJson(QJsonDocument::Compact));
  return callStringMethod(QStringLiteral("SetFanCurve"), {deviceId, curveJson});
}

ControlResult ControlClient::applyFanCurvePreset(const QString &deviceId,
                                                 const QString &presetName) {
  return callStringMethod(QStringLiteral("ApplyFanCurvePreset"),
                          {deviceId, presetName});
}

ControlResult ControlClient::resetFanCurve(const QString &deviceId) {
  return callStringMethod(QStringLiteral("ResetFanCurve"), {deviceId});
}

ControlResult ControlClient::setFanSmoothing(const QString &deviceId,
                                             bool enabled, int rampUp,
                                             int rampDown, int hysteresis) {
  return callStringMethod(QStringLiteral("SetFanSmoothing"),
                          {deviceId, enabled, rampUp, rampDown, hysteresis});
}

ControlResult ControlClient::setThermalThreshold(const QString &deviceId,
                                                 int tempC) {
  return callStringMethod(QStringLiteral("SetThermalThreshold"),
                          {deviceId, tempC});
}

ControlResult ControlClient::resetFanToAuto(const QString &deviceId) {
  return callStringMethod(QStringLiteral("ResetFanToAuto"), {deviceId});
}

ControlResult ControlClient::getPowerStatus(const QString &deviceId) {
  return callStringMethod(QStringLiteral("GetPowerStatus"), {deviceId}, 5000);
}

ControlResult ControlClient::setPowerLimit(const QString &deviceId,
                                           double watts) {
  return callStringMethod(QStringLiteral("SetPowerLimit"), {deviceId, watts});
}

ControlResult ControlClient::setPowerPreset(const QString &deviceId,
                                            const QString &preset) {
  return callStringMethod(QStringLiteral("SetPowerPreset"), {deviceId, preset});
}

ControlResult ControlClient::setPersistenceMode(const QString &deviceId,
                                                bool enabled) {
  return callStringMethod(QStringLiteral("SetPersistenceMode"),
                          {deviceId, enabled});
}

ControlResult ControlClient::setClockOffsets(const QString &deviceId,
                                             int coreMhz, int memMhz) {
  return callStringMethod(QStringLiteral("SetClockOffsets"),
                          {deviceId, coreMhz, memMhz});
}

ControlResult ControlClient::getAuditLog(int limit) {
  return callStringMethod(QStringLiteral("GetAuditLog"), {limit}, 5000);
}

void ControlClient::onFanStateChanged(const QString &deviceId,
                                      const QString &stateJson) {
  const QJsonDocument doc = QJsonDocument::fromJson(stateJson.toUtf8());
  if (doc.isObject()) {
    emit fanStateChanged(deviceId, doc.object());
  }
}

void ControlClient::onPowerStateChanged(const QString &deviceId,
                                        const QString &stateJson) {
  const QJsonDocument doc = QJsonDocument::fromJson(stateJson.toUtf8());
  if (doc.isObject()) {
    emit powerStateChanged(deviceId, doc.object());
  }
}

void ControlClient::onThermalAlert(const QString &source, int temperatureC,
                                   int thresholdC) {
  emit thermalAlertReceived(source, temperatureC, thresholdC);
}

void ControlClient::onAuditEvent(const QString &eventJson) {
  const QJsonDocument doc = QJsonDocument::fromJson(eventJson.toUtf8());
  if (doc.isObject()) {
    emit auditEventReceived(doc.object());
  }
}

} // namespace RoControl
