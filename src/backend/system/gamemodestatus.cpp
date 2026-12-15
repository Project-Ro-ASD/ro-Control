#include "gamemodestatus.h"

#include "monitor/processmonitor.h"

#include <QCoreApplication>
#include <QDBusError>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusUnixFileDescriptor>
#include <QFileInfo>
#include <QStandardPaths>

#if defined(Q_OS_LINUX)
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace RoControl {
namespace {
const auto service = QStringLiteral("com.feralinteractive.GameMode");
const auto path = QStringLiteral("/com/feralinteractive/GameMode");
constexpr int timeoutMs = 2000;

QDBusUnixFileDescriptor processDescriptor(int pid) {
  QDBusUnixFileDescriptor result;
#if defined(Q_OS_LINUX) && defined(SYS_pidfd_open)
  const auto fd = static_cast<int>(syscall(SYS_pidfd_open, pid, 0U));
  if (fd >= 0)
    result.giveFileDescriptor(fd);
#else
  Q_UNUSED(pid);
#endif
  return result;
}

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
  m_targetPid = 0;
  m_targetStartTime = 0;
  requestStatus();
}

void GameModeStatus::inspectProcess(int pid, qint64 startTimeTicks) {
  if (pid <= 0 || !ProcessMonitor::verifyIdentity(pid, startTimeTicks)) {
    clear();
    return;
  }
#if defined(Q_OS_LINUX)
  const QFileInfo procEntry(QStringLiteral("/proc/%1").arg(pid));
  if (procEntry.ownerId() != geteuid()) {
    clear();
    setState(QStringLiteral("denied"));
    return;
  }
#endif
  m_targetPid = pid;
  m_targetStartTime = startTimeTicks;
  requestStatus();
}

void GameModeStatus::clear() {
  ++m_request;
  m_targetPid = 0;
  m_targetStartTime = 0;
  setState(QStringLiteral("unknown"));
}

void GameModeStatus::requestStatus() {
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
  const auto self = static_cast<int>(QCoreApplication::applicationPid());
  const auto targetPid = m_targetPid;
  const auto targetStartTime = m_targetStartTime;
  auto call = QDBusMessage::createMethodCall(
      owner, path, service,
      targetPid ? QStringLiteral("QueryStatusByPIDFd")
                : QStringLiteral("QueryStatus"));
  call.setAutoStartService(false);
  if (targetPid) {
    const auto caller = processDescriptor(self);
    const auto target = processDescriptor(targetPid);
    if (!ProcessMonitor::verifyIdentity(targetPid, targetStartTime)) {
      clear();
      return;
    }
    if (!caller.isValid() || !target.isValid() ||
        !m_bus.connectionCapabilities().testFlag(
            QDBusConnection::UnixFileDescriptorPassing)) {
      setState(QStringLiteral("incompatible"));
      return;
    }
    call << QVariant::fromValue(caller) << QVariant::fromValue(target);
  } else {
    call << self;
  }
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, timeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, request, targetPid, targetStartTime] {
            const QDBusPendingReply<int> reply = *watcher;
            watcher->deleteLater();
            if (request != m_request)
              return;
            if (targetPid &&
                !ProcessMonitor::verifyIdentity(targetPid, targetStartTime)) {
              clear();
              return;
            }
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
