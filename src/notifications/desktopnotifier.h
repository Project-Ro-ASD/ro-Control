#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

class KNotification;

// Desktop notifications for ro-Control (KNotification). Plasma draws the popup;
// events and their defaults live in
// data/notifications/io.github.projectroasd.rocontrol.notifyrc and
// can be changed per event in System Settings > Notifications.
class DesktopNotifier : public QObject {
  Q_OBJECT

public:
  explicit DesktopNotifier(QObject *parent = nullptr);

  // Known severity values are "warning" and "critical". A repeated title
  // updates the open notification instead of stacking a new one.
  void thermalAlert(const QString &title, const QString &message,
                    const QString &severity);

signals:
  // Default action: bring the main window forward.
  void activateRequested();

private:
  QHash<QString, QPointer<KNotification>> m_warnings;
  QHash<QString, QPointer<KNotification>> m_criticalAlerts;
  QHash<QString, QPointer<KNotification>> m_unknownAlerts;
};
