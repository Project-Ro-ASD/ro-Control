#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <functional>
#include <memory>

#include "services/servicetypes.h"

namespace RoControl {

class SystemdProvider : public QObject {
  Q_OBJECT

public:
  explicit SystemdProvider(QObject *parent = nullptr);
  ~SystemdProvider() override = default;

  virtual void fetchServices(ServiceScope scope, quint64 requestId);
  virtual void fetchServiceDetail(const ServiceId &serviceId,
                                  quint64 requestId);
  virtual void resolveServiceByPid(quint32 pid, quint64 requestId);
  virtual bool runServiceAction(const ServiceId &id, const QString &action,
                                bool interactive);
  static bool canManage(const ServiceId &id);
  virtual bool isConnected(ServiceScope scope) const;

signals:
  void servicesFetched(quint64 requestId,
                       const RoControl::ServiceListResult &result);
  void serviceDetailFetched(quint64 requestId,
                            const RoControl::ServiceDetailResult &result);
  void processServiceResolved(quint64 requestId,
                              const RoControl::ProcessServiceResult &result);
  void serviceActionFinished(const QString &serviceId, const QString &action,
                             const QString &result, const QString &jobResult,
                             const QString &error);
  void connectionStateChanged(RoControl::ServiceScope scope, bool connected);

protected:
  // Allows test subclasses to construct without touching live system/session
  // D-Bus connections.
  explicit SystemdProvider(bool connectToBus, QObject *parent = nullptr);

private slots:
  void systemJobRemoved(quint32 job, const QDBusObjectPath &path,
                        const QString &unit, const QString &result);
  void userJobRemoved(quint32 job, const QDBusObjectPath &path,
                      const QString &unit, const QString &result);

private:
  struct ServiceAction;
  void changeUnitFileState(const ServiceId &id, const QString &key,
                           const std::shared_ptr<ServiceAction> &job,
                           bool interactive);
  void jobRemoved(ServiceScope scope, const QDBusObjectPath &path,
                  const QString &unit, const QString &result);
  void finishAction(const QString &key,
                    const std::shared_ptr<ServiceAction> &job,
                    const QString &result, const QString &jobResult = {},
                    const QString &error = {});
  QHash<QString, std::shared_ptr<ServiceAction>> m_actions;
  void setupWatchers();
  void setupWatcherForScope(ServiceScope scope);
  QDBusConnection busForScope(ServiceScope scope) const;
  void markDisconnected(ServiceScope scope);
  void checkReconnect();
  // Reports whether one of the sockets, timers or paths is waiting.
  void checkTriggers(const QDBusConnection &bus, const QStringList &units,
                     const std::function<void(bool)> &done);

  QDBusServiceWatcher *m_systemWatcher = nullptr;
  QDBusServiceWatcher *m_userWatcher = nullptr;
  QTimer m_reconnectTimer;
  bool m_systemConnected = false;
  bool m_userConnected = false;
  bool m_systemJobListener = false;
  bool m_userJobListener = false;
  bool m_busEnabled = true;
};

} // namespace RoControl
