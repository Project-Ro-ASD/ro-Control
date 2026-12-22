#include "gamemodestatus.h"

#include <QCoreApplication>
#include <QDBusError>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QStandardPaths>

namespace RoControl {
namespace {
const auto service = QStringLiteral("com.feralinteractive.GameMode");
const auto path = QStringLiteral("/com/feralinteractive/GameMode");
constexpr int timeoutMs = 2000;

QString serviceError(QDBusError::ErrorType error) {
  if (error == QDBusError::AccessDenied)
    return QStringLiteral("denied");
  if (error == QDBusError::UnknownMethod ||
      error == QDBusError::UnknownInterface ||
      error == QDBusError::UnknownObject ||
      error == QDBusError::InvalidSignature)
    return QStringLiteral("incompatible");
  if (error == QDBusError::ServiceUnknown ||
      error == QDBusError::Disconnected || error == QDBusError::NoReply)
    return QStringLiteral("unreachable");
  return QStringLiteral("error");
}
} // namespace

GameModeStatus::GameModeStatus(QObject *parent, QDBusConnection bus)
    : QObject(parent), m_bus(std::move(bus)), m_watcher(this) {
  m_watcher.setConnection(m_bus);
  m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
  connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this](const QString &, const QString &, const QString &owner) {
            const auto request = ++m_request;
            if (m_state == QStringLiteral("checking") && !owner.isEmpty())
              queryOwner(owner, request);
            else
              setState(QStringLiteral("unknown"));
          });
}

void GameModeStatus::setState(const QString &state) {
  if (m_state == state)
    return;
  m_state = state;
  emit stateChanged();
}

void GameModeStatus::refresh() {
  if (m_watcher.watchedServices().isEmpty())
    m_watcher.addWatchedService(service);
  const auto request = ++m_request;
  if (!m_bus.isConnected()) {
    setState(QStringLiteral("unknown"));
    return;
  }
  setState(QStringLiteral("checking"));
  auto call = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.DBus"),
      QStringLiteral("/org/freedesktop/DBus"),
      QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetNameOwner"));
  call << service;
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, timeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, request] {
            const QDBusPendingReply<QString> reply = *watcher;
            watcher->deleteLater();
            if (request != m_request)
              return;
            if (!reply.isError()) {
              queryOwner(reply.value(), request);
              return;
            }
            if (reply.error().name() ==
                QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner")) {
              const bool daemonFound =
                  !QStandardPaths::findExecutable(QStringLiteral("gamemoded"))
                       .isEmpty();
              setState(daemonFound ? QStringLiteral("unreachable")
                                   : QStringLiteral("not_detected"));
              return;
            }
            setState(serviceError(reply.error().type()));
          });
}

void GameModeStatus::queryOwner(const QString &owner, quint64 request) {
  auto call = QDBusMessage::createMethodCall(owner, path, service,
                                             QStringLiteral("QueryStatus"));
  call.setAutoStartService(false);
  call << static_cast<int>(QCoreApplication::applicationPid());
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, timeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, request] {
            const QDBusPendingReply<int> reply = *watcher;
            watcher->deleteLater();
            if (request != m_request)
              return;
            if (reply.isError()) {
              setState(serviceError(reply.error().type()));
              return;
            }
            switch (reply.value()) {
            case -1:
              setState(QStringLiteral("error"));
              break;
            case 0:
              setState(QStringLiteral("available"));
              break;
            case 1:
              setState(QStringLiteral("external"));
              break;
            case 2:
              setState(QStringLiteral("registered"));
              break;
            default:
              setState(QStringLiteral("unknown"));
              break;
            }
          });
}

} // namespace RoControl
