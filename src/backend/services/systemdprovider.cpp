#include "services/systemdprovider.h"

#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDateTime>
#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVariantMap>
#include <algorithm>
#include <memory>

namespace RoControl {

namespace {

constexpr auto kSystemdService = "org.freedesktop.systemd1";
constexpr auto kSystemdPath = "/org/freedesktop/systemd1";
constexpr auto kManagerInterface = "org.freedesktop.systemd1.Manager";
constexpr auto kUnitInterface = "org.freedesktop.systemd1.Unit";
constexpr auto kServiceInterface = "org.freedesktop.systemd1.Service";
constexpr auto kPropertiesInterface = "org.freedesktop.DBus.Properties";

QString actionErrorCode(const QDBusError &error, bool submitted) {
  if (submitted && (error.type() == QDBusError::NoReply ||
                    error.type() == QDBusError::Timeout ||
                    error.type() == QDBusError::Disconnected))
    return QStringLiteral("outcome_unknown");
  switch (classifyDBusError(error.name(), error.message())) {
  case ProviderErrorKind::AccessDenied:
    return QStringLiteral("access_denied");
  case ProviderErrorKind::NotFound:
    return QStringLiteral("not_found");
  case ProviderErrorKind::Disconnected:
    return QStringLiteral("disconnected");
  default:
    return QStringLiteral("provider_error");
  }
}

QDateTime timestampFromUsec(quint64 usec) {
  return usec == 0 ? QDateTime()
                   : QDateTime::fromMSecsSinceEpoch(qint64(usec / 1000));
}

// Whether a program that asks for the bus name gets the service started. Many
// services register for that under a second name, which exists only while they
// are enabled, so the name in the file has to be that of the unit itself.
bool isStartedByBus(ServiceScope scope, const QString &busName,
                    const QString &unitName) {
  if (busName.isEmpty())
    return false;
  const QString folder = scope == ServiceScope::System
                             ? QStringLiteral("dbus-1/system-services/")
                             : QStringLiteral("dbus-1/services/");
  const QString path =
      QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                             folder + busName + QStringLiteral(".service"));
  if (path.isEmpty())
    return false;
  QFile file(path);
  return file.open(QIODevice::ReadOnly) &&
         file.read(4096).split('\n').contains("SystemdService=" +
                                              unitName.toUtf8());
}

} // namespace

struct SystemdProvider::ServiceAction {
  ServiceScope scope;
  QString action;
  QString path;
  QHash<QString, QString> earlyResults;
  QTimer *timeout = nullptr;
  bool requestSent = false;
};

SystemdProvider::SystemdProvider(QObject *parent)
    : SystemdProvider(true, parent) {}

SystemdProvider::SystemdProvider(bool connectToBus, QObject *parent)
    : QObject(parent), m_busEnabled(connectToBus) {
  registerSystemdDBusMetaTypes();

  m_reconnectTimer.setInterval(5000);
  m_reconnectTimer.setSingleShot(false);
  connect(&m_reconnectTimer, &QTimer::timeout, this,
          &SystemdProvider::checkReconnect);

  if (m_busEnabled) {
    setupWatchers();
  }
}

void SystemdProvider::setupWatchers() {
  setupWatcherForScope(ServiceScope::System);
  setupWatcherForScope(ServiceScope::User);
}

void SystemdProvider::setupWatcherForScope(ServiceScope scope) {
  QDBusConnection bus = busForScope(scope);
  const bool connected = bus.isConnected();
  if (!connected) {
    if (!m_reconnectTimer.isActive()) {
      m_reconnectTimer.start();
    }
    return;
  }

  auto *watcher =
      new QDBusServiceWatcher(QString::fromLatin1(kSystemdService), bus,
                              QDBusServiceWatcher::WatchForOwnerChange, this);

  if (scope == ServiceScope::System) {
    m_systemWatcher = watcher;
  } else {
    m_userWatcher = watcher;
  }

  connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this, scope](const QString &, const QString &oldOwner,
                        const QString &newOwner) {
            if (!oldOwner.isEmpty())
              markDisconnected(scope);
            if (!newOwner.isEmpty()) {
              bool &flag = scope == ServiceScope::System ? m_systemConnected
                                                         : m_userConnected;
              flag = true;
              emit connectionStateChanged(scope, true);
            }
          });
}

QDBusConnection SystemdProvider::busForScope(ServiceScope scope) const {
  return scope == ServiceScope::User ? QDBusConnection::sessionBus()
                                     : QDBusConnection::systemBus();
}

bool SystemdProvider::isConnected(ServiceScope scope) const {
  if (!m_busEnabled) {
    return scope == ServiceScope::System ? m_systemConnected : m_userConnected;
  }
  const QDBusConnection bus = busForScope(scope);
  return bus.isConnected();
}

void SystemdProvider::markDisconnected(ServiceScope scope) {
  bool &flag =
      (scope == ServiceScope::System) ? m_systemConnected : m_userConnected;
  const auto pending = m_actions;
  for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
    if (it.value()->scope == scope)
      finishAction(it.key(), it.value(),
                   it.value()->requestSent ? QStringLiteral("outcome_unknown")
                                           : QStringLiteral("disconnected"));
  }
  if (flag) {
    flag = false;
    emit connectionStateChanged(scope, false);
  }
  if (!m_reconnectTimer.isActive()) {
    m_reconnectTimer.start();
  }
}

void SystemdProvider::checkReconnect() {
  if (!m_busEnabled) {
    m_reconnectTimer.stop();
    return;
  }

  auto tryScope = [this](ServiceScope scope, bool &flag,
                         QDBusServiceWatcher *&watcher) {
    if (flag) {
      return;
    }
    QDBusConnection bus = busForScope(scope);
    if (!bus.isConnected()) {
      return;
    }
    if (!watcher) {
      setupWatcherForScope(scope);
    }
    // Check if org.freedesktop.systemd1 is reachable on this bus.
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameHasOwner"));
    msg << QString::fromLatin1(kSystemdService);
    QDBusPendingCall call = bus.asyncCall(msg, 2000);
    auto *pendingWatcher = new QDBusPendingCallWatcher(call, this);
    connect(pendingWatcher, &QDBusPendingCallWatcher::finished, this,
            [this, scope, &flag, pendingWatcher]() {
              QDBusPendingReply<bool> reply = *pendingWatcher;
              pendingWatcher->deleteLater();
              if (!reply.isError() && reply.value() && !flag) {
                flag = true;
                emit connectionStateChanged(scope, true);
                if (m_systemConnected && m_userConnected) {
                  m_reconnectTimer.stop();
                }
              }
            });
  };

  tryScope(ServiceScope::System, m_systemConnected, m_systemWatcher);
  tryScope(ServiceScope::User, m_userConnected, m_userWatcher);
}

bool SystemdProvider::canManage(const ServiceId &id) {
  static const QRegularExpression serviceName(
      QStringLiteral(R"(\A[A-Za-z0-9_.:@\\-]+\.service\z)"));
  return id.unitName.size() <= 255 &&
         serviceName.match(id.unitName).hasMatch() &&
         id.unitName != QStringLiteral("ro-control.service") &&
         id.unitName != QStringLiteral("ro-control-user.service");
}

bool SystemdProvider::runServiceAction(const ServiceId &id,
                                       const QString &action,
                                       bool interactive) {
  const QString key = id.toKey();
  QString method;
  if (action == QStringLiteral("restart"))
    method = QStringLiteral("RestartUnit");
  else if (action == QStringLiteral("start"))
    method = QStringLiteral("StartUnit");
  else if (action == QStringLiteral("stop"))
    method = QStringLiteral("StopUnit");

  const bool changesBootState =
      action == QStringLiteral("enable") || action == QStringLiteral("disable");
  if (!canManage(id) || (method.isEmpty() && !changesBootState) ||
      m_actions.contains(key))
    return false;

  auto job = std::make_shared<ServiceAction>();
  job->scope = id.scope;
  job->action = action;
  job->timeout = new QTimer(this);
  job->timeout->setSingleShot(true);
  m_actions.insert(key, job);
  connect(job->timeout, &QTimer::timeout, this, [this, key, job] {
    finishAction(key, job,
                 job->requestSent ? QStringLiteral("outcome_unknown")
                                  : QStringLiteral("timeout"));
  });
  job->timeout->start(90000);

  if (changesBootState) {
    changeUnitFileState(id, key, job, interactive);
    return true;
  }

  auto bus = busForScope(id.scope);
  const QString service = QString::fromLatin1(kSystemdService);
  const QString path = QString::fromLatin1(kSystemdPath);
  const QString manager = QString::fromLatin1(kManagerInterface);
  bool &listening = id.scope == ServiceScope::System ? m_systemJobListener
                                                     : m_userJobListener;
  if (!listening && bus.isConnected())
    listening = bus.connect(
        service, path, manager, QStringLiteral("JobRemoved"), this,
        id.scope == ServiceScope::System
            ? SLOT(systemJobRemoved(uint, QDBusObjectPath, QString, QString))
            : SLOT(userJobRemoved(uint, QDBusObjectPath, QString, QString)));
  if (!bus.isConnected() || !listening) {
    QTimer::singleShot(0, this, [this, key, job] {
      finishAction(key, job, QStringLiteral("disconnected"));
    });
    return true;
  }

  auto subscribe = QDBusMessage::createMethodCall(service, path, manager,
                                                  QStringLiteral("Subscribe"));
  auto *subscription =
      new QDBusPendingCallWatcher(bus.asyncCall(subscribe), this);
  connect(
      subscription, &QDBusPendingCallWatcher::finished, this,
      [this, subscription, bus, service, path, manager, method, id, key, job,
       interactive] {
        const QDBusPendingReply<> subscribed = *subscription;
        subscription->deleteLater();
        if (m_actions.value(key) != job)
          return;
        if (subscribed.isError() &&
            subscribed.error().name() !=
                QStringLiteral("org.freedesktop.systemd1.AlreadySubscribed")) {
          const auto error = subscribed.error();
          finishAction(key, job, actionErrorCode(error, false), {},
                       error.message());
          return;
        }

        auto request =
            QDBusMessage::createMethodCall(service, path, manager, method);
        request.setInteractiveAuthorizationAllowed(interactive);
        request << id.unitName << QStringLiteral("fail");
        job->requestSent = true;
        auto *watcher =
            new QDBusPendingCallWatcher(bus.asyncCall(request, 85000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, watcher, key, job] {
                  const QDBusPendingReply<QDBusObjectPath> response = *watcher;
                  watcher->deleteLater();
                  if (m_actions.value(key) != job)
                    return;
                  if (response.isError()) {
                    const auto error = response.error();
                    finishAction(key, job, actionErrorCode(error, true), {},
                                 error.message());
                    return;
                  }
                  job->path = response.value().path();
                  const QString early = job->earlyResults.take(job->path);
                  job->earlyResults.clear();
                  if (!early.isEmpty())
                    finishAction(key, job,
                                 early == QStringLiteral("done")
                                     ? QStringLiteral("ok")
                                     : QStringLiteral("job_failed"),
                                 early);
                });
      });
  return true;
}

void SystemdProvider::changeUnitFileState(
    const ServiceId &id, const QString &key,
    const std::shared_ptr<ServiceAction> &job, bool interactive) {
  const auto bus = busForScope(id.scope);
  const QString service = QString::fromLatin1(kSystemdService);
  const QString path = QString::fromLatin1(kSystemdPath);
  const QString manager = QString::fromLatin1(kManagerInterface);
  auto status = QDBusMessage::createMethodCall(
      service, path, manager, QStringLiteral("GetUnitFileState"));
  status << id.unitName;
  auto *reader = new QDBusPendingCallWatcher(bus.asyncCall(status), this);
  connect(
      reader, &QDBusPendingCallWatcher::finished, this,
      [this, bus, status, key, job, id, interactive, reader] {
        const QDBusPendingReply<QString> state = *reader;
        reader->deleteLater();
        if (m_actions.value(key) != job)
          return;
        if (state.isError()) {
          const auto error = state.error();
          finishAction(key, job, actionErrorCode(error, false), {},
                       error.message());
          return;
        }
        const bool enable = job->action == QStringLiteral("enable");
        const QString expected =
            enable ? QStringLiteral("enabled") : QStringLiteral("disabled");
        const QString previous =
            enable ? QStringLiteral("disabled") : QStringLiteral("enabled");
        if (state.value() == expected) {
          finishAction(key, job, QStringLiteral("ok"));
          return;
        }
        if (state.value() != previous) {
          finishAction(key, job, QStringLiteral("unsupported_state"), {},
                       state.value());
          return;
        }

        auto request = QDBusMessage::createMethodCall(
            status.service(), status.path(), status.interface(),
            enable ? QStringLiteral("EnableUnitFiles")
                   : QStringLiteral("DisableUnitFiles"));
        request.setInteractiveAuthorizationAllowed(interactive);
        request << QStringList{id.unitName} << false; // persistent unit files
        if (enable)
          request << false; // preserve existing symlinks

        job->requestSent = true;
        auto *writer =
            new QDBusPendingCallWatcher(bus.asyncCall(request, 85000), this);
        connect(
            writer, &QDBusPendingCallWatcher::finished, this,
            [this, bus, status, expected, key, job, writer] {
              const auto reply = writer->reply();
              writer->deleteLater();
              if (m_actions.value(key) != job)
                return;
              if (reply.type() == QDBusMessage::ErrorMessage) {
                const QDBusError error(reply);
                finishAction(key, job, actionErrorCode(error, true), {},
                             error.message());
                return;
              }
              auto *verification =
                  new QDBusPendingCallWatcher(bus.asyncCall(status), this);
              connect(
                  verification, &QDBusPendingCallWatcher::finished, this,
                  [this, expected, key, job, verification] {
                    const QDBusPendingReply<QString> verified = *verification;
                    verification->deleteLater();
                    if (verified.isError())
                      finishAction(key, job, QStringLiteral("outcome_unknown"),
                                   {}, verified.error().message());
                    else if (verified.value() != expected)
                      finishAction(key, job,
                                   QStringLiteral("verification_failed"), {},
                                   verified.value());
                    else
                      finishAction(key, job, QStringLiteral("ok"));
                  });
            });
      });
}

void SystemdProvider::systemJobRemoved(quint32, const QDBusObjectPath &path,
                                       const QString &unit,
                                       const QString &result) {
  jobRemoved(ServiceScope::System, path, unit, result);
}

void SystemdProvider::userJobRemoved(quint32, const QDBusObjectPath &path,
                                     const QString &unit,
                                     const QString &result) {
  jobRemoved(ServiceScope::User, path, unit, result);
}

void SystemdProvider::jobRemoved(ServiceScope scope,
                                 const QDBusObjectPath &path,
                                 const QString &unit, const QString &result) {
  const auto pending = m_actions;
  for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
    const auto &job = it.value();
    if (job->scope != scope || !job->requestSent)
      continue;
    if (job->path.isEmpty()) {
      // The manager can report the canonical name for a requested alias.
      if (job->earlyResults.size() < 128 ||
          it.key() == makeServiceIdKey(scope, unit))
        job->earlyResults.insert(path.path(), result);
    } else if (job->path == path.path()) {
      finishAction(it.key(), job,
                   result == QStringLiteral("done")
                       ? QStringLiteral("ok")
                       : QStringLiteral("job_failed"),
                   result);
    }
  }
}

void SystemdProvider::finishAction(const QString &key,
                                   const std::shared_ptr<ServiceAction> &job,
                                   const QString &result,
                                   const QString &jobResult,
                                   const QString &error) {
  if (m_actions.value(key) != job)
    return;
  m_actions.remove(key);
  job->timeout->stop();
  job->timeout->deleteLater();
  emit serviceActionFinished(key, job->action, result, jobResult, error);
}

void SystemdProvider::fetchServices(ServiceScope scope, quint64 requestId) {
  QDBusConnection bus = busForScope(scope);
  if (!bus.isConnected()) {
    markDisconnected(scope);
    ServiceListResult res;
    res.ok = false;
    res.scope = scope;
    res.errorKind = ProviderErrorKind::Disconnected;
    res.errorMessage =
        QStringLiteral("D-Bus connection to systemd (%1) is unavailable.")
            .arg(serviceScopeToString(scope));
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() { emit servicesFetched(requestId, res); },
        Qt::QueuedConnection);
    return;
  }

  struct PendingListState {
    bool unitsDone = false;
    bool filesDone = false;
    bool unitsOk = false;
    bool providerMissing = false;
    bool filesOk = false;
    ProviderErrorKind unitsErrorKind = ProviderErrorKind::None;
    QString unitsErrorMessage;
    ProviderErrorKind filesErrorKind = ProviderErrorKind::None;
    QString filesErrorMessage;
    QVector<SystemdUnitRecord> loadedUnits;
    QVector<SystemdUnitFileRecord> unitFiles;
  };

  auto state = std::make_shared<PendingListState>();
  QPointer<SystemdProvider> guard(this);

  auto finalizeIfReady = [guard, scope, requestId, state]() {
    if (!guard || !state->unitsDone || !state->filesDone) {
      return;
    }

    ServiceListResult res;
    res.scope = scope;

    if (!state->unitsOk) {
      res.ok = false;
      res.errorKind = state->unitsErrorKind;
      res.providerMissing = state->providerMissing;
      res.errorMessage = state->unitsErrorMessage;
      if (res.errorKind == ProviderErrorKind::Disconnected) {
        guard->markDisconnected(scope);
      }
      emit guard->servicesFetched(requestId, res);
      return;
    }

    if (!state->filesOk &&
        (state->filesErrorKind == ProviderErrorKind::Disconnected ||
         state->filesErrorKind == ProviderErrorKind::AccessDenied)) {
      res.ok = false;
      res.errorKind = state->filesErrorKind;
      res.errorMessage = state->filesErrorMessage;
      if (res.errorKind == ProviderErrorKind::Disconnected) {
        guard->markDisconnected(scope);
      }
      emit guard->servicesFetched(requestId, res);
      return;
    }

    res.ok = true;
    auto &connected = scope == ServiceScope::System ? guard->m_systemConnected
                                                    : guard->m_userConnected;
    connected = true;
    res.errorKind = ProviderErrorKind::None;
    res.services =
        mergeUnitsAndUnitFiles(scope, state->loadedUnits, state->unitFiles);
    emit guard->servicesFetched(requestId, res);
  };

  // Async call 1: ListUnits
  QDBusMessage listUnitsMsg = QDBusMessage::createMethodCall(
      QString::fromLatin1(kSystemdService), QString::fromLatin1(kSystemdPath),
      QString::fromLatin1(kManagerInterface), QStringLiteral("ListUnits"));
  auto *unitsWatcher =
      new QDBusPendingCallWatcher(bus.asyncCall(listUnitsMsg, 10000), this);
  connect(
      unitsWatcher, &QDBusPendingCallWatcher::finished, this,
      [state, unitsWatcher, finalizeIfReady]() {
        QDBusPendingReply<QVector<SystemdUnitRecord>> reply = *unitsWatcher;
        unitsWatcher->deleteLater();
        state->unitsDone = true;
        if (reply.isError()) {
          state->unitsOk = false;
          const QDBusError err = reply.error();
          state->providerMissing =
              err.type() == QDBusError::ServiceUnknown ||
              err.name() ==
                  QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner");
          state->unitsErrorKind = classifyDBusError(err.name(), err.message());
          state->unitsErrorMessage =
              err.message().isEmpty() ? err.name() : err.message();
        } else {
          state->unitsOk = true;
          state->loadedUnits = reply.value();
        }
        finalizeIfReady();
      });

  // Async call 2: ListUnitFiles
  QDBusMessage listFilesMsg = QDBusMessage::createMethodCall(
      QString::fromLatin1(kSystemdService), QString::fromLatin1(kSystemdPath),
      QString::fromLatin1(kManagerInterface), QStringLiteral("ListUnitFiles"));
  auto *filesWatcher =
      new QDBusPendingCallWatcher(bus.asyncCall(listFilesMsg, 10000), this);
  connect(filesWatcher, &QDBusPendingCallWatcher::finished, this,
          [state, filesWatcher, finalizeIfReady]() {
            QDBusPendingReply<QVector<SystemdUnitFileRecord>> reply =
                *filesWatcher;
            filesWatcher->deleteLater();
            state->filesDone = true;
            if (reply.isError()) {
              state->filesOk = false;
              const QDBusError err = reply.error();
              state->filesErrorKind =
                  classifyDBusError(err.name(), err.message());
              state->filesErrorMessage =
                  err.message().isEmpty() ? err.name() : err.message();
            } else {
              state->filesOk = true;
              state->unitFiles = reply.value();
            }
            finalizeIfReady();
          });
}

void SystemdProvider::fetchServiceDetail(const ServiceId &serviceId,
                                         quint64 requestId) {
  if (!serviceId.isValid()) {
    ServiceDetailResult res;
    res.ok = false;
    res.serviceId = serviceId;
    res.errorKind = ProviderErrorKind::NotFound;
    res.errorMessage = QStringLiteral("Invalid service identifier.");
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() { emit serviceDetailFetched(requestId, res); },
        Qt::QueuedConnection);
    return;
  }

  QDBusConnection bus = busForScope(serviceId.scope);
  if (!bus.isConnected()) {
    markDisconnected(serviceId.scope);
    ServiceDetailResult res;
    res.ok = false;
    res.serviceId = serviceId;
    res.errorKind = ProviderErrorKind::Disconnected;
    res.errorMessage =
        QStringLiteral("D-Bus connection to systemd (%1) is unavailable.")
            .arg(serviceScopeToString(serviceId.scope));
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() { emit serviceDetailFetched(requestId, res); },
        Qt::QueuedConnection);
    return;
  }

  QPointer<SystemdProvider> guard(this);

  // LoadUnit returns an object path even for installed-but-unloaded units.
  QDBusMessage loadMsg = QDBusMessage::createMethodCall(
      QString::fromLatin1(kSystemdService), QString::fromLatin1(kSystemdPath),
      QString::fromLatin1(kManagerInterface), QStringLiteral("LoadUnit"));
  loadMsg << serviceId.unitName;

  auto *loadWatcher =
      new QDBusPendingCallWatcher(bus.asyncCall(loadMsg, 10000), this);

  connect(
      loadWatcher, &QDBusPendingCallWatcher::finished, this,
      [guard, bus, serviceId, requestId, loadWatcher]() {
        QDBusPendingReply<QDBusObjectPath> reply = *loadWatcher;
        loadWatcher->deleteLater();
        if (!guard) {
          return;
        }

        if (reply.isError()) {
          ServiceDetailResult res;
          res.ok = false;
          res.serviceId = serviceId;
          const QDBusError err = reply.error();
          res.errorKind = classifyDBusError(err.name(), err.message());
          res.errorMessage =
              err.message().isEmpty() ? err.name() : err.message();
          if (res.errorKind == ProviderErrorKind::Disconnected) {
            guard->markDisconnected(serviceId.scope);
          }
          emit guard->serviceDetailFetched(requestId, res);
          return;
        }

        const QString unitPath = reply.value().path();
        if (unitPath.isEmpty()) {
          ServiceDetailResult res;
          res.ok = false;
          res.serviceId = serviceId;
          res.errorKind = ProviderErrorKind::NotFound;
          res.errorMessage = QStringLiteral("Service unit '%1' was not found.")
                                 .arg(serviceId.unitName);
          emit guard->serviceDetailFetched(requestId, res);
          return;
        }

        struct PendingDetailState {
          int pending = 3;
          bool unitOk = false;
          bool serviceOk = false;
          ProviderErrorKind unitErrorKind = ProviderErrorKind::None;
          QString unitErrorMessage;
          QVariantMap unitProps;
          QVariantMap serviceProps;
          QString unitFileState;
          bool triggerActive = false;
        };

        auto state = std::make_shared<PendingDetailState>();

        auto finalizeDetail = [guard, serviceId, requestId, unitPath, state]() {
          if (!guard || --state->pending > 0) {
            return;
          }

          ServiceDetailResult res;
          res.serviceId = serviceId;

          if (!state->unitOk) {
            res.ok = false;
            res.errorKind = state->unitErrorKind;
            res.errorMessage = state->unitErrorMessage;
            if (res.errorKind == ProviderErrorKind::Disconnected) {
              guard->markDisconnected(serviceId.scope);
            }
            emit guard->serviceDetailFetched(requestId, res);
            return;
          }

          const QString loadState =
              state->unitProps.value(QStringLiteral("LoadState")).toString();
          // The unit keeps the state it was loaded with. After a change only
          // the manager knows the new one. A second name of the unit has a
          // state of its own there, which says nothing about the service.
          const QString unitFileState =
              state->unitFileState.isEmpty() ||
                      state->unitFileState == QStringLiteral("alias")
                  ? state->unitProps.value(QStringLiteral("UnitFileState"))
                        .toString()
                  : state->unitFileState;

          if (loadState == QStringLiteral("not-found") &&
              unitFileState.isEmpty()) {
            res.ok = false;
            res.errorKind = ProviderErrorKind::NotFound;
            res.errorMessage =
                QStringLiteral("Service unit '%1' could not be found.")
                    .arg(serviceId.unitName);
            emit guard->serviceDetailFetched(requestId, res);
            return;
          }

          ServiceDetail detail;
          detail.summary.id = serviceId.toKey();
          detail.summary.scope = serviceId.scope;
          detail.summary.name =
              state->unitProps.value(QStringLiteral("Id")).toString();
          if (detail.summary.name.isEmpty()) {
            detail.summary.name = serviceId.unitName;
          }
          detail.summary.description =
              state->unitProps.value(QStringLiteral("Description")).toString();
          detail.summary.loadState = loadState;
          detail.summary.activeState =
              state->unitProps.value(QStringLiteral("ActiveState")).toString();
          detail.summary.subState =
              state->unitProps.value(QStringLiteral("SubState")).toString();
          detail.summary.unitFileState = unitFileState.isEmpty()
                                             ? QStringLiteral("unknown")
                                             : unitFileState;
          detail.summary.objectPath = unitPath;
          detail.summary.loaded = (loadState == QStringLiteral("loaded"));

          detail.unitFilePreset =
              state->unitProps.value(QStringLiteral("UnitFilePreset"))
                  .toString();
          detail.fragmentPath =
              state->unitProps.value(QStringLiteral("FragmentPath")).toString();
          detail.activeSince = timestampFromUsec(
              state->unitProps.value(QStringLiteral("ActiveEnterTimestamp"))
                  .toULongLong());
          detail.activeEnterTime = detail.activeSince.toString(
              QStringLiteral("yyyy-MM-dd HH:mm:ss"));
          detail.canStart =
              state->unitProps.value(QStringLiteral("CanStart")).toBool();
          detail.canStop =
              state->unitProps.value(QStringLiteral("CanStop")).toBool();
          detail.skipped =
              state->unitProps.value(QStringLiteral("ConditionTimestamp"))
                      .toULongLong() > 0 &&
              !state->unitProps.value(QStringLiteral("ConditionResult"))
                   .toBool();
          detail.startsOnDemand =
              state->triggerActive ||
              unitFileState == QStringLiteral("static") ||
              unitFileState == QStringLiteral("indirect") ||
              isStartedByBus(
                  serviceId.scope,
                  state->serviceProps.value(QStringLiteral("BusName"))
                      .toString(),
                  detail.summary.name);

          if (state->serviceOk) {
            detail.result =
                state->serviceProps.value(QStringLiteral("Result")).toString();
            detail.mainPid =
                state->serviceProps.value(QStringLiteral("MainPID")).toUInt();
            detail.execMainStatus =
                state->serviceProps.value(QStringLiteral("ExecMainStatus"))
                    .toInt();
          }

          res.ok = true;
          res.errorKind = ProviderErrorKind::None;
          res.detail = detail;
          emit guard->serviceDetailFetched(requestId, res);
        };

        // Async Properties.GetAll for Unit interface
        QDBusMessage unitPropsMsg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kSystemdService), unitPath,
            QString::fromLatin1(kPropertiesInterface),
            QStringLiteral("GetAll"));
        unitPropsMsg << QString::fromLatin1(kUnitInterface);
        auto *unitPropsWatcher = new QDBusPendingCallWatcher(
            bus.asyncCall(unitPropsMsg, 10000), guard);
        connect(unitPropsWatcher, &QDBusPendingCallWatcher::finished, guard,
                [guard, bus, state, unitPropsWatcher, finalizeDetail]() {
                  QDBusPendingReply<QVariantMap> propsReply = *unitPropsWatcher;
                  unitPropsWatcher->deleteLater();
                  if (propsReply.isError()) {
                    state->unitOk = false;
                    const QDBusError err = propsReply.error();
                    state->unitErrorKind =
                        classifyDBusError(err.name(), err.message());
                    state->unitErrorMessage =
                        err.message().isEmpty() ? err.name() : err.message();
                  } else {
                    state->unitOk = true;
                    state->unitProps = propsReply.value();
                    const QStringList triggers =
                        state->unitProps.value(QStringLiteral("TriggeredBy"))
                            .toStringList();
                    if (!triggers.isEmpty()) {
                      ++state->pending;
                      guard->checkTriggers(
                          bus, triggers, [state, finalizeDetail](bool active) {
                            state->triggerActive = active;
                            finalizeDetail();
                          });
                    }
                  }
                  finalizeDetail();
                });

        // Async Properties.GetAll for Service interface
        QDBusMessage svcPropsMsg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kSystemdService), unitPath,
            QString::fromLatin1(kPropertiesInterface),
            QStringLiteral("GetAll"));
        svcPropsMsg << QString::fromLatin1(kServiceInterface);
        auto *svcPropsWatcher = new QDBusPendingCallWatcher(
            bus.asyncCall(svcPropsMsg, 10000), guard);
        connect(svcPropsWatcher, &QDBusPendingCallWatcher::finished, guard,
                [state, svcPropsWatcher, finalizeDetail]() {
                  QDBusPendingReply<QVariantMap> propsReply = *svcPropsWatcher;
                  svcPropsWatcher->deleteLater();
                  if (!propsReply.isError()) {
                    state->serviceOk = true;
                    state->serviceProps = propsReply.value();
                  }
                  finalizeDetail();
                });

        QDBusMessage fileStateMsg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kSystemdService),
            QString::fromLatin1(kSystemdPath),
            QString::fromLatin1(kManagerInterface),
            QStringLiteral("GetUnitFileState"));
        fileStateMsg << serviceId.unitName;
        auto *fileStateWatcher = new QDBusPendingCallWatcher(
            bus.asyncCall(fileStateMsg, 10000), guard);
        connect(fileStateWatcher, &QDBusPendingCallWatcher::finished, guard,
                [state, fileStateWatcher, finalizeDetail]() {
                  const QDBusPendingReply<QString> reply = *fileStateWatcher;
                  fileStateWatcher->deleteLater();
                  // Units without a file have no such state.
                  if (!reply.isError())
                    state->unitFileState = reply.value();
                  finalizeDetail();
                });
      });
}

void SystemdProvider::checkTriggers(const QDBusConnection &bus,
                                    const QStringList &units,
                                    const std::function<void(bool)> &done) {
  auto request = QDBusMessage::createMethodCall(
      QString::fromLatin1(kSystemdService), QString::fromLatin1(kSystemdPath),
      QString::fromLatin1(kManagerInterface),
      QStringLiteral("ListUnitsByNames"));
  request << units;
  auto *watcher =
      new QDBusPendingCallWatcher(bus.asyncCall(request, 10000), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
    const QDBusPendingReply<QVector<SystemdUnitRecord>> reply = *watcher;
    watcher->deleteLater();
    const auto found =
        reply.isError() ? QVector<SystemdUnitRecord>() : reply.value();
    done(std::any_of(found.cbegin(), found.cend(), [](const auto &unit) {
      return unit.activeState == QStringLiteral("active");
    }));
  });
}

void SystemdProvider::resolveServiceByPid(quint32 pid, quint64 requestId) {
  if (pid == 0) {
    ProcessServiceResult res;
    res.pid = pid;
    res.status = ProcessServiceLookupStatus::NotFound;
    res.errorKind = ProviderErrorKind::NotFound;
    res.errorMessage = QStringLiteral("Invalid process identifier.");
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() {
          emit processServiceResolved(requestId, res);
        },
        Qt::QueuedConnection);
    return;
  }

  struct PendingPidLookupState {
    bool userDone = false;
    bool systemDone = false;
    ScopePidProbeResult userProbe;
    ScopePidProbeResult systemProbe;
  };

  auto state = std::make_shared<PendingPidLookupState>();
  QPointer<SystemdProvider> guard(this);

  auto finalizeIfReady = [guard, pid, requestId, state]() {
    if (!guard || !state->userDone || !state->systemDone) {
      return;
    }

    const ProcessServiceResult res =
        resolveProcessServiceOutcome(pid, state->userProbe, state->systemProbe);
    emit guard->processServiceResolved(requestId, res);
  };

  auto probeScope = [this, guard, pid, state,
                     finalizeIfReady](ServiceScope scope) {
    auto finishScope = [guard, scope, state,
                        finalizeIfReady](const ScopePidProbeResult &probe) {
      if (!guard) {
        return;
      }
      if (probe.errorKind == ProviderErrorKind::Disconnected) {
        guard->markDisconnected(scope);
      }
      if (scope == ServiceScope::User) {
        state->userProbe = probe;
        state->userDone = true;
      } else {
        state->systemProbe = probe;
        state->systemDone = true;
      }
      finalizeIfReady();
    };

    QDBusConnection bus = busForScope(scope);
    if (!bus.isConnected()) {
      ScopePidProbeResult probe;
      probe.ok = false;
      probe.errorKind = ProviderErrorKind::Disconnected;
      probe.errorMessage =
          QStringLiteral("D-Bus connection to systemd (%1) is unavailable.")
              .arg(serviceScopeToString(scope));
      QMetaObject::invokeMethod(
          this, [finishScope, probe]() { finishScope(probe); },
          Qt::QueuedConnection);
      return;
    }

    QDBusMessage getUnitMsg = QDBusMessage::createMethodCall(
        QString::fromLatin1(kSystemdService), QString::fromLatin1(kSystemdPath),
        QString::fromLatin1(kManagerInterface), QStringLiteral("GetUnitByPID"));
    getUnitMsg << pid;

    auto *unitWatcher =
        new QDBusPendingCallWatcher(bus.asyncCall(getUnitMsg, 5000), this);
    connect(
        unitWatcher, &QDBusPendingCallWatcher::finished, this,
        [guard, bus, finishScope, unitWatcher]() {
          QDBusPendingReply<QDBusObjectPath> reply = *unitWatcher;
          unitWatcher->deleteLater();
          if (!guard) {
            return;
          }

          if (reply.isError()) {
            ScopePidProbeResult probe;
            probe.ok = false;
            const QDBusError err = reply.error();
            probe.errorKind = classifyDBusError(err.name(), err.message());
            probe.errorMessage =
                err.message().isEmpty() ? err.name() : err.message();
            finishScope(probe);
            return;
          }

          const QString unitPath = reply.value().path();
          if (unitPath.isEmpty()) {
            ScopePidProbeResult probe;
            probe.ok = false;
            probe.errorKind = ProviderErrorKind::NotFound;
            finishScope(probe);
            return;
          }

          // Read Unit.Id property to obtain the canonical unit name.
          QDBusMessage idMsg = QDBusMessage::createMethodCall(
              QString::fromLatin1(kSystemdService), unitPath,
              QString::fromLatin1(kPropertiesInterface), QStringLiteral("Get"));
          idMsg << QString::fromLatin1(kUnitInterface) << QStringLiteral("Id");

          auto *idWatcher =
              new QDBusPendingCallWatcher(bus.asyncCall(idMsg, 5000), guard);
          connect(idWatcher, &QDBusPendingCallWatcher::finished, guard,
                  [finishScope, idWatcher]() {
                    QDBusPendingReply<QDBusVariant> idReply = *idWatcher;
                    idWatcher->deleteLater();
                    ScopePidProbeResult probe;
                    if (idReply.isError()) {
                      probe.ok = false;
                      const QDBusError err = idReply.error();
                      probe.errorKind =
                          classifyDBusError(err.name(), err.message());
                      probe.errorMessage =
                          err.message().isEmpty() ? err.name() : err.message();
                    } else {
                      const QString id =
                          idReply.value().variant().toString().trimmed();
                      if (id.isEmpty()) {
                        probe.ok = false;
                        probe.errorKind = ProviderErrorKind::NotFound;
                      } else {
                        probe.ok = true;
                        probe.unitName = id;
                      }
                    }
                    finishScope(probe);
                  });
        });
  };

  probeScope(ServiceScope::User);
  probeScope(ServiceScope::System);
}

} // namespace RoControl
