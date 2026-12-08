#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QObject>
#include <QString>

#include "controltypes.h"

namespace RoControl {

class ControlClient : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool serviceAvailable READ isServiceAvailable NOTIFY
                 serviceAvailableChanged)

public:
  explicit ControlClient(QObject *parent = nullptr, bool forceSystemBus = false,
                         bool forceSessionBus = false);
  ~ControlClient() override = default;

  bool isServiceAvailable() const;
  QString serviceName() const;
  void refreshServiceAvailability();

  // Fan operations
  ControlResult getFanCapabilities(const QString &deviceId = QString());
  ControlResult getFanStatus(const QString &deviceId = QString());
  ControlResult setFanMode(const QString &deviceId, const QString &mode);
  ControlResult setFanSpeed(const QString &deviceId, int percent);
  ControlResult setFanCurve(const QString &deviceId,
                            const QJsonArray &curvePoints);
  ControlResult applyFanCurvePreset(const QString &deviceId,
                                    const QString &presetName);
  ControlResult resetFanCurve(const QString &deviceId);
  ControlResult setFanSmoothing(const QString &deviceId, bool enabled,
                                int rampUp, int rampDown, int hysteresis);
  ControlResult setThermalThreshold(const QString &deviceId, int tempC);
  ControlResult resetFanToAuto(const QString &deviceId);

  // Power operations
  ControlResult getPowerStatus(const QString &deviceId = QString());
  ControlResult setPowerLimit(const QString &deviceId, double watts);
  ControlResult setPowerPreset(const QString &deviceId, const QString &preset);
  ControlResult setPersistenceMode(const QString &deviceId, bool enabled);
  ControlResult setClockOffsets(const QString &deviceId, int coreMhz,
                                int memMhz);

  // Audit
  ControlResult getAuditLog(int limit = 50);

signals:
  void serviceAvailableChanged(bool available);
  void fanStateChanged(const QString &deviceId, const QJsonObject &state);
  void powerStateChanged(const QString &deviceId, const QJsonObject &state);
  void thermalAlertReceived(const QString &source, int temperatureC,
                            int thresholdC);
  void auditEventReceived(const QJsonObject &event);

private slots:
  void onFanStateChanged(const QString &deviceId, const QString &stateJson);
  void onPowerStateChanged(const QString &deviceId, const QString &stateJson);
  void onThermalAlert(const QString &source, int temperatureC, int thresholdC);
  void onAuditEvent(const QString &eventJson);

private:
  ControlResult callStringMethod(const QString &method,
                                 const QVariantList &args = {},
                                 int timeoutMs = kClientInteractiveTimeoutMs);
  void setServiceAvailable(bool available);

  QDBusConnection m_bus;
  QString m_serviceName;
  QDBusServiceWatcher m_watcher;
  bool m_serviceAvailable = false;

  struct CachedRead {
    ControlResult result;
    qint64 capturedMs = 0;
  };
  QElapsedTimer m_cacheClock;
  QHash<QString, CachedRead> m_readCache;

  ControlResult callCachedRead(const QString &method, const QString &deviceId,
                               int timeoutMs, qint64 ttlMs);
  void invalidateReadCache(const QString &prefix = QString());
};

} // namespace RoControl
