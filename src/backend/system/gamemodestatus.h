#pragma once

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QObject>

namespace RoControl {

class GameModeStatus : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)

public:
  explicit GameModeStatus(QObject *parent = nullptr,
                          QDBusConnection bus = QDBusConnection::sessionBus());
  QString state() const { return m_state; }
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void inspectProcess(int pid, qint64 startTimeTicks);
  Q_INVOKABLE void clear();

signals:
  void stateChanged();

private:
  void setState(const QString &state);
  void requestStatus();
  void queryOwner(const QString &owner, quint64 request);
  QDBusConnection m_bus;
  QDBusServiceWatcher m_watcher;
  QString m_state = QStringLiteral("unknown");
  quint64 m_request = 0;
  int m_targetPid = 0;
  qint64 m_targetStartTime = 0;
};

} // namespace RoControl
