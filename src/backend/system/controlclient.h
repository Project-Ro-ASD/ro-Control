#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <functional>

#include "controltypes.h"

namespace RoControl {

class ControlClient : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool serviceAvailable READ isServiceAvailable NOTIFY
                 serviceAvailableChanged)

  Q_PROPERTY(QString connectionState READ connectionState NOTIFY
                 connectionStateChanged)

public:
  enum class ConnectionMode { Legacy, Managed };

  explicit ControlClient(QObject *parent = nullptr, bool forceSystemBus = false,
                         bool forceSessionBus = false,
                         ConnectionMode mode = ConnectionMode::Legacy);
  ~ControlClient() override = default;

  bool isServiceAvailable() const;
  QString serviceName() const;
  void refreshServiceAvailability();
  QString connectionState() const { return m_connectionState; }
  Q_INVOKABLE void probeConnection();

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

  // Async non-blocking read-only operations (with TTL caching and request
  // coalescing so GUI event loops do not block on D-Bus round-trips).
  using ResultCallback = std::function<void(const ControlResult &)>;
  void getFanCapabilitiesAsync(const QString &deviceId, QObject *context,
                               ResultCallback callback);
  void getFanStatusAsync(const QString &deviceId, QObject *context,
                         ResultCallback callback);
  void getPowerStatusAsync(const QString &deviceId, QObject *context,
                           ResultCallback callback);
  void callCachedReadAsync(const QString &method, const QString &deviceId,
                           int timeoutMs, qint64 ttlMs, QObject *context,
                           ResultCallback callback);
  int inFlightReadCount() const;

  // Audit
  ControlResult getAuditLog(int limit = 50);
  void requestAuditSummary();

signals:
  void connectionStateChanged();
  void serviceAvailableChanged(bool available);
  void requestCompleted(const QString &method, const ControlResult &result);
  void auditSummaryReceived(const ControlResult &result);
  void fanStateChanged(const QString &deviceId, const QJsonObject &state);
  void powerStateChanged(const QString &deviceId, const QJsonObject &state);
  void thermalAlertReceived(const QString &source, int temperatureC,
                            int thresholdC);
  void desktopThermalAlertReceived(const QString &source, int temperatureC,
                                   int thresholdC, const QString &severity);
  void auditEventReceived(const QJsonObject &event);

private slots:
  void onFanStateChanged(const QString &deviceId, const QString &stateJson);
  void onPowerStateChanged(const QString &deviceId, const QString &stateJson);
  void onThermalAlert(const QString &source, int temperatureC, int thresholdC,
                      const QDBusMessage &message);
  void onThermalAlertDetailed(const QString &source, int temperatureC,
                              int thresholdC, const QString &severity,
                              const QDBusMessage &message);
  void onAuditEvent(const QString &eventJson);

private:
  QString m_detailedThermalSender;
  ControlResult callStringMethod(const QString &method,
                                 const QVariantList &args = {},
                                 int timeoutMs = kClientInteractiveTimeoutMs);
  void setServiceAvailable(bool available);
  void setConnectionState(const QString &state);

  QString m_connectionState = QStringLiteral("unknown");
  bool m_probePending = false;
  bool m_managedConnection = false;
  bool m_wasConnected = false;
  quint64 m_ownerGeneration = 0;

  QDBusConnection m_bus;
  QString m_serviceName;
  QDBusServiceWatcher m_watcher;
  bool m_serviceAvailable = false;
  bool m_auditPending = false;

  struct CachedRead {
    ControlResult result;
    qint64 capturedMs = 0;
  };
  QElapsedTimer m_cacheClock;
  QHash<QString, CachedRead> m_readCache;

  ControlResult parseMethodReply(const QDBusMessage &reply);
  ControlResult callCachedRead(const QString &method, const QString &deviceId,
                               int timeoutMs, qint64 ttlMs);
  void invalidateReadCache(const QString &prefix = QString());

  struct PendingReadCallback {
    QPointer<QObject> context;
    bool hasContext = false;
    ResultCallback callback;
  };
  QHash<QString, QList<PendingReadCallback>> m_inFlightReads;
};

} // namespace RoControl
