#include "controlclient.h"

#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QJsonDocument>
#include <QMetaObject>
#include <QSet>
#include <QXmlStreamReader>
#include <utility>

namespace RoControl {

ControlClient::ControlClient(QObject *parent, bool forceSystemBus,
                             bool forceSessionBus, ConnectionMode mode)
    : QObject(parent),
      m_bus(resolvedDBusConnection(forceSystemBus, forceSessionBus)),
      m_serviceName(resolvedDBusServiceName()), m_watcher(this) {
  m_watcher.setConnection(m_bus);
  m_watcher.addWatchedService(m_serviceName);
  m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
  connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this](const QString &, const QString &previousOwner,
                 const QString &owner) {
            // The first requests start a service that is not running. Nobody
            // else could have answered them.
            if (!previousOwner.isEmpty())
              ++m_ownerGeneration;
            invalidateReadCache();
            if (!m_managedConnection) {
              setServiceAvailable(!owner.isEmpty());
              return;
            }
            // An unused service ends. If it does so just as this client
            // connects, the next probe starts a new one.
            const bool connecting = std::exchange(m_probePending, false);
            setConnectionState(
                owner.isEmpty()
                    ? (m_wasConnected ? QStringLiteral("disconnected")
                                      : QStringLiteral("unavailable"))
                    : (m_wasConnected ? QStringLiteral("reconnecting")
                                      : QStringLiteral("connecting")));
            if (connecting || !owner.isEmpty())
              probeConnection();
          });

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
                  SLOT(onThermalAlert(QString, int, int, QDBusMessage)));
    m_bus.connect(
        m_serviceName, QString::fromLatin1(kDBusObjectPath),
        QString::fromLatin1(kDBusControlInterface),
        QStringLiteral("ThermalAlertDetailed"), this,
        SLOT(onThermalAlertDetailed(QString, int, int, QString, QDBusMessage)));
    m_bus.connect(m_serviceName, QString::fromLatin1(kDBusObjectPath),
                  QString::fromLatin1(kDBusControlInterface),
                  QStringLiteral("AuditEvent"), this,
                  SLOT(onAuditEvent(QString)));
  }

  m_cacheClock.start();
  if (mode == ConnectionMode::Managed)
    probeConnection();
  else
    refreshServiceAvailability();
}

bool ControlClient::isServiceAvailable() const { return m_serviceAvailable; }

QString ControlClient::serviceName() const { return m_serviceName; }

void ControlClient::setConnectionState(const QString &state) {
  if (m_connectionState == state)
    return;
  m_connectionState = state;
  m_wasConnected |= state == QStringLiteral("connected");
  setServiceAvailable(state == QStringLiteral("connected"));
  emit connectionStateChanged();
}

void ControlClient::probeConnection() {
  if (m_probePending)
    return;
  const bool initialProbe = !m_managedConnection;
  m_managedConnection = true;
  if (!m_bus.isConnected()) {
    setConnectionState(QStringLiteral("unavailable"));
    return;
  }

  if (initialProbe || !m_serviceAvailable)
    setConnectionState(m_wasConnected ? QStringLiteral("reconnecting")
                                      : QStringLiteral("connecting"));
  m_probePending = true;
  const auto generation = m_ownerGeneration;
  auto call = QDBusMessage::createMethodCall(
      m_serviceName, QString::fromLatin1(kDBusObjectPath),
      QStringLiteral("org.freedesktop.DBus.Introspectable"),
      QStringLiteral("Introspect"));
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, 10000), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, generation] {
            const auto reply = watcher->reply();
            watcher->deleteLater();
            if (generation != m_ownerGeneration)
              return;
            m_probePending = false;
            if (reply.type() == QDBusMessage::ErrorMessage) {
              const auto error = QDBusError(reply).type();
              setConnectionState(error == QDBusError::AccessDenied
                                     ? QStringLiteral("access_denied")
                                 : error == QDBusError::UnknownObject ||
                                         error == QDBusError::UnknownMethod
                                     ? QStringLiteral("protocol_incompatible")
                                     : QStringLiteral("unavailable"));
              return;
            }
            QXmlStreamReader xml(reply.arguments().value(0).toString());
            bool controlInterface = false;
            QSet<QString> reads;
            while (!xml.atEnd()) {
              xml.readNext();
              if (xml.isStartElement() && xml.name() == u"interface")
                controlInterface = xml.attributes().value(u"name") ==
                                   QLatin1String(kDBusControlInterface);
              if (xml.isEndElement() && xml.name() == u"interface")
                controlInterface = false;
              if (!controlInterface || !xml.isStartElement() ||
                  xml.name() != u"method")
                continue;

              const QString method = xml.attributes().value(u"name").toString();
              QString inputSignature;
              QString outputSignature;
              while (xml.readNextStartElement()) {
                if (xml.name() == u"arg") {
                  const auto attributes = xml.attributes();
                  auto &signature = attributes.value(u"direction") == u"out"
                                        ? outputSignature
                                        : inputSignature;
                  signature += attributes.value(u"type");
                }
                xml.skipCurrentElement();
              }
              if (inputSignature == QStringLiteral("s") &&
                  outputSignature == QStringLiteral("s"))
                reads.insert(method);
            }
            const bool compatible =
                !xml.hasError() &&
                reads.contains(QStringLiteral("GetFanCapabilities")) &&
                reads.contains(QStringLiteral("GetFanStatus")) &&
                reads.contains(QStringLiteral("GetPowerStatus"));
            setConnectionState(compatible
                                   ? QStringLiteral("connected")
                                   : QStringLiteral("protocol_incompatible"));
          });
}

void ControlClient::refreshServiceAvailability() {
  if (m_managedConnection) {
    probeConnection();
    return;
  }
  bool available = false;
  if (m_bus.isConnected() && m_bus.interface()) {
    available = m_bus.interface()->isServiceRegistered(m_serviceName);
  }
  setServiceAvailable(available);
}

void ControlClient::setServiceAvailable(bool available) {
  if (m_serviceAvailable != available) {
    m_serviceAvailable = available;
    invalidateReadCache();
    emit serviceAvailableChanged(available);
  }
}

void ControlClient::invalidateReadCache(const QString &prefix) {
  if (prefix.isEmpty()) {
    m_readCache.clear();
    return;
  }
  for (auto it = m_readCache.begin(); it != m_readCache.end();) {
    if (it.key().startsWith(prefix)) {
      it = m_readCache.erase(it);
    } else {
      ++it;
    }
  }
}

ControlResult ControlClient::callCachedRead(const QString &method,
                                            const QString &deviceId,
                                            int timeoutMs, qint64 ttlMs) {
  const QString key = method + QLatin1Char('|') + deviceId;
  const qint64 now = m_cacheClock.elapsed();
  const auto it = m_readCache.constFind(key);
  if (it != m_readCache.cend() && (now - it->capturedMs) < ttlMs) {
    return it->result;
  }

  ControlResult result = callStringMethod(method, {deviceId}, timeoutMs);
  if (result.isOk()) {
    m_readCache.insert(key, {result, m_cacheClock.elapsed()});
  } else {
    m_readCache.remove(key);
  }
  return result;
}

ControlResult ControlClient::parseMethodReply(const QDBusMessage &reply) {
  if (reply.type() == QDBusMessage::ErrorMessage) {
    const QString errName = reply.errorName();
    if (errName == QStringLiteral("org.freedesktop.DBus.Error.NoReply")) {
      // A client-side timeout does not necessarily mean the daemon exited; a
      // late-completing mutation may still finish and emit state broadcasts.
      // Clear cached reads and re-verify bus registration so broadcasts remain
      // active and subsequent reads reconcile with the daemon's real state.
      invalidateReadCache();
      refreshServiceAvailability();
      ControlResult result;
      result.code = ControlResultCode::ServiceUnavailable;
      result.message =
          QStringLiteral("ro-Control system service request timed out (%1).")
              .arg(reply.errorMessage());
      return result;
    }
    if (errName ==
            QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown") ||
        errName ==
            QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner") ||
        errName == QStringLiteral("org.freedesktop.DBus.Error.Disconnected")) {
      if (m_managedConnection)
        setConnectionState(QStringLiteral("disconnected"));
      else
        setServiceAvailable(false);
      ControlResult result;
      result.code = ControlResultCode::ServiceUnavailable;
      result.message =
          QStringLiteral("ro-Control system service is unavailable (%1).")
              .arg(reply.errorMessage());
      return result;
    }
    ControlResult result;
    result.code = ControlResultCode::ProviderError;
    result.message =
        QStringLiteral("D-Bus call failed: %1").arg(reply.errorMessage());
    return result;
  }

  if (!m_managedConnection)
    setServiceAvailable(true);
  if (reply.arguments().isEmpty()) {
    ControlResult result;
    result.code = ControlResultCode::ProviderError;
    result.message = QStringLiteral("Empty reply from ro-Control service.");
    return result;
  }

  return ControlResult::fromJsonString(reply.arguments().first().toString());
}

ControlResult ControlClient::callStringMethod(const QString &method,
                                              const QVariantList &args,
                                              int timeoutMs) {
  if (!m_bus.isConnected()) {
    if (m_managedConnection)
      setConnectionState(QStringLiteral("unavailable"));
    else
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

  // A blocking call does not process NameOwnerChanged, and Qt does not report
  // the sender of a blocking reply. Compare the owner before and after the
  // call instead: a reply that may come from an owner that has since been
  // replaced must not be reported as the current service's result
  // (ROC-STAB-001).
  QString ownerBefore;
  if (m_managedConnection && m_bus.interface()) {
    const auto owner = m_bus.interface()->serviceOwner(m_serviceName);
    if (owner.isValid())
      ownerBefore = owner.value();
  }
  QDBusMessage reply = m_bus.call(call, QDBus::Block, timeoutMs);
  // An unused service ends. If it did so just now, it has not seen the call,
  // and the next one starts a new service.
  if (!m_managedConnection &&
      QDBusError(reply).type() == QDBusError::UnknownObject) {
    reply = m_bus.call(call, QDBus::Block, timeoutMs);
  }
  if (!ownerBefore.isEmpty() && reply.type() == QDBusMessage::ReplyMessage) {
    const auto owner = m_bus.interface()->serviceOwner(m_serviceName);
    if (!owner.isValid() || owner.value() != ownerBefore) {
      ControlResult result;
      result.code = ControlResultCode::ServiceUnavailable;
      result.message =
          QStringLiteral("The Control1 owner changed during the request.");
      emit requestCompleted(method, result);
      return result;
    }
  }
  const auto result = parseMethodReply(reply);
  emit requestCompleted(method, result);
  return result;
}

void ControlClient::callCachedReadAsync(const QString &method,
                                        const QString &deviceId, int timeoutMs,
                                        qint64 ttlMs, QObject *context,
                                        ResultCallback callback) {
  if (!callback) {
    return;
  }

  auto deliverDeferred = [this, context](ResultCallback cb,
                                         ControlResult result) {
    QPointer<QObject> guard(context);
    const bool hasCtx = (context != nullptr);
    QMetaObject::invokeMethod(
        this,
        [guard, hasCtx, cb = std::move(cb), res = std::move(result)]() mutable {
          if (hasCtx && guard.isNull()) {
            return;
          }
          cb(res);
        },
        Qt::QueuedConnection);
  };

  const QString key = method + QLatin1Char('|') + deviceId;
  const qint64 now = m_cacheClock.elapsed();
  const auto it = m_readCache.constFind(key);
  if (it != m_readCache.cend() && (now - it->capturedMs) < ttlMs) {
    deliverDeferred(std::move(callback), it->result);
    return;
  }

  if (!m_bus.isConnected()) {
    if (m_managedConnection)
      setConnectionState(QStringLiteral("unavailable"));
    else
      setServiceAvailable(false);
    ControlResult result;
    result.code = ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("D-Bus connection is not available.");
    deliverDeferred(std::move(callback), result);
    return;
  }

  PendingReadCallback entry;
  entry.context = context;
  entry.hasContext = (context != nullptr);
  entry.callback = std::move(callback);

  auto inFlightIt = m_inFlightReads.find(key);
  if (inFlightIt != m_inFlightReads.end()) {
    // Coalesce identical concurrent reads onto the single in-flight D-Bus call.
    inFlightIt->append(std::move(entry));
    return;
  }

  m_inFlightReads.insert(key, {std::move(entry)});

  QDBusMessage call = QDBusMessage::createMethodCall(
      m_serviceName, QString::fromLatin1(kDBusObjectPath),
      QString::fromLatin1(kDBusControlInterface), method);
  call.setArguments({deviceId});

  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, timeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, key, method, generation = m_ownerGeneration]() {
            const auto waiters = m_inFlightReads.take(key);
            ControlResult result;
            if (m_managedConnection && generation != m_ownerGeneration) {
              result.code = ControlResultCode::ServiceUnavailable;
              result.message = QStringLiteral(
                  "The Control1 owner changed during the request.");
            } else {
              result = parseMethodReply(watcher->reply());
            }
            watcher->deleteLater();
            if (result.isOk()) {
              m_readCache.insert(key, {result, m_cacheClock.elapsed()});
            } else {
              m_readCache.remove(key);
            }
            emit requestCompleted(method, result);
            for (const auto &waiter : waiters) {
              if (waiter.hasContext && waiter.context.isNull()) {
                continue;
              }
              if (waiter.callback) {
                waiter.callback(result);
              }
            }
          });
}

int ControlClient::inFlightReadCount() const { return m_inFlightReads.size(); }

void ControlClient::getFanCapabilitiesAsync(const QString &deviceId,
                                            QObject *context,
                                            ResultCallback callback) {
  callCachedReadAsync(QStringLiteral("GetFanCapabilities"), deviceId,
                      kClientReadTimeoutMs, 15000, context,
                      std::move(callback));
}

void ControlClient::getFanStatusAsync(const QString &deviceId, QObject *context,
                                      ResultCallback callback) {
  callCachedReadAsync(QStringLiteral("GetFanStatus"), deviceId,
                      kClientReadTimeoutMs, 1000, context, std::move(callback));
}

void ControlClient::getPowerStatusAsync(const QString &deviceId,
                                        QObject *context,
                                        ResultCallback callback) {
  callCachedReadAsync(QStringLiteral("GetPowerStatus"), deviceId,
                      kClientReadTimeoutMs, 1000, context, std::move(callback));
}

ControlResult ControlClient::getFanCapabilities(const QString &deviceId) {
  return callCachedRead(QStringLiteral("GetFanCapabilities"), deviceId,
                        kClientReadTimeoutMs, 15000);
}

ControlResult ControlClient::getFanStatus(const QString &deviceId) {
  return callCachedRead(QStringLiteral("GetFanStatus"), deviceId,
                        kClientReadTimeoutMs, 1000);
}

ControlResult ControlClient::setFanMode(const QString &deviceId,
                                        const QString &mode) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("SetFanMode"), {deviceId, mode});
}

ControlResult ControlClient::setFanSpeed(const QString &deviceId, int percent) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("SetFanSpeed"), {deviceId, percent});
}

ControlResult ControlClient::setFanCurve(const QString &deviceId,
                                         const QJsonArray &curvePoints) {
  invalidateReadCache(QStringLiteral("GetFan"));
  const QString curveJson = QString::fromUtf8(
      QJsonDocument(curvePoints).toJson(QJsonDocument::Compact));
  return callStringMethod(QStringLiteral("SetFanCurve"), {deviceId, curveJson});
}

ControlResult ControlClient::applyFanCurvePreset(const QString &deviceId,
                                                 const QString &presetName) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("ApplyFanCurvePreset"),
                          {deviceId, presetName});
}

ControlResult ControlClient::resetFanCurve(const QString &deviceId) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("ResetFanCurve"), {deviceId});
}

ControlResult ControlClient::setFanSmoothing(const QString &deviceId,
                                             bool enabled, int rampUp,
                                             int rampDown, int hysteresis) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("SetFanSmoothing"),
                          {deviceId, enabled, rampUp, rampDown, hysteresis});
}

ControlResult ControlClient::setThermalThreshold(const QString &deviceId,
                                                 int tempC) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("SetThermalThreshold"),
                          {deviceId, tempC});
}

ControlResult ControlClient::resetFanToAuto(const QString &deviceId) {
  invalidateReadCache(QStringLiteral("GetFan"));
  return callStringMethod(QStringLiteral("ResetFanToAuto"), {deviceId});
}

ControlResult ControlClient::getPowerStatus(const QString &deviceId) {
  return callCachedRead(QStringLiteral("GetPowerStatus"), deviceId,
                        kClientReadTimeoutMs, 1000);
}

ControlResult ControlClient::setPowerLimit(const QString &deviceId,
                                           double watts) {
  invalidateReadCache(QStringLiteral("GetPower"));
  return callStringMethod(QStringLiteral("SetPowerLimit"), {deviceId, watts});
}

ControlResult ControlClient::setPowerPreset(const QString &deviceId,
                                            const QString &preset) {
  invalidateReadCache(QStringLiteral("GetPower"));
  return callStringMethod(QStringLiteral("SetPowerPreset"), {deviceId, preset});
}

ControlResult ControlClient::setPersistenceMode(const QString &deviceId,
                                                bool enabled) {
  invalidateReadCache(QStringLiteral("GetPower"));
  return callStringMethod(QStringLiteral("SetPersistenceMode"),
                          {deviceId, enabled});
}

ControlResult ControlClient::setClockOffsets(const QString &deviceId,
                                             int coreMhz, int memMhz) {
  invalidateReadCache(QStringLiteral("GetPower"));
  return callStringMethod(QStringLiteral("SetClockOffsets"),
                          {deviceId, coreMhz, memMhz});
}

void ControlClient::requestAuditSummary() {
  if (m_auditPending)
    return;
  QDBusMessage call = QDBusMessage::createMethodCall(
      m_serviceName, QString::fromLatin1(kDBusObjectPath),
      QString::fromLatin1(kDBusControlInterface),
      QStringLiteral("GetAuditLog"));
  call.setArguments({200});
  m_auditPending = true;
  auto *watcher = new QDBusPendingCallWatcher(
      m_bus.asyncCall(call, kClientInteractiveTimeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, generation = m_ownerGeneration] {
            m_auditPending = false;
            ControlResult result;
            if (m_managedConnection && generation != m_ownerGeneration) {
              result.code = ControlResultCode::ServiceUnavailable;
              result.message = QStringLiteral(
                  "The Control1 owner changed during the request.");
            } else {
              result = parseMethodReply(watcher->reply());
            }
            watcher->deleteLater();
            emit auditSummaryReceived(result);
          });
}

ControlResult ControlClient::getAuditLog(int limit) {
  return callStringMethod(QStringLiteral("GetAuditLog"), {limit},
                          kClientInteractiveTimeoutMs);
}

void ControlClient::onFanStateChanged(const QString &deviceId,
                                      const QString &stateJson) {
  invalidateReadCache(QStringLiteral("GetFan"));
  const QJsonDocument doc = QJsonDocument::fromJson(stateJson.toUtf8());
  if (doc.isObject()) {
    emit fanStateChanged(deviceId, doc.object());
  }
}

void ControlClient::onPowerStateChanged(const QString &deviceId,
                                        const QString &stateJson) {
  invalidateReadCache(QStringLiteral("GetPower"));
  const QJsonDocument doc = QJsonDocument::fromJson(stateJson.toUtf8());
  if (doc.isObject()) {
    emit powerStateChanged(deviceId, doc.object());
  }
}

void ControlClient::onThermalAlert(const QString &source, int temperatureC,
                                   int thresholdC,
                                   const QDBusMessage &message) {
  emit thermalAlertReceived(source, temperatureC, thresholdC);
  // The daemon sends the detailed signal before the compatibility signal.
  if (message.service() != m_detailedThermalSender)
    emit desktopThermalAlertReceived(source, temperatureC, thresholdC, {});
}

void ControlClient::onThermalAlertDetailed(const QString &source,
                                           int temperatureC, int thresholdC,
                                           const QString &severity,
                                           const QDBusMessage &message) {
  m_detailedThermalSender = message.service();
  emit desktopThermalAlertReceived(source, temperatureC, thresholdC, severity);
}

void ControlClient::onAuditEvent(const QString &eventJson) {
  const QJsonDocument doc = QJsonDocument::fromJson(eventJson.toUtf8());
  if (doc.isObject()) {
    emit auditEventReceived(doc.object());
  }
}

} // namespace RoControl
