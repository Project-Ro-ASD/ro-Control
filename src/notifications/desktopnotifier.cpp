#include "desktopnotifier.h"

#include <KNotification>

#include <QCoreApplication>

namespace {
// Must match the .desktop file and the .notifyrc file name.
constexpr auto kComponent = "io.github.projectroasd.rocontrol";
} // namespace

DesktopNotifier::DesktopNotifier(QObject *parent) : QObject(parent) {}

void DesktopNotifier::thermalAlert(const QString &title, const QString &message,
                                   const QString &severity) {
  const bool critical = severity == QStringLiteral("critical");

  QPointer<KNotification> &slot = m_open[title];
  if (!slot) {
    // Critical alerts stay until dismissed; warnings expire.
    slot = new KNotification(critical ? QStringLiteral("temperatureCritical")
                                      : QStringLiteral("temperatureWarning"),
                             critical ? KNotification::Persistent
                                      : KNotification::CloseOnTimeout,
                             this);
    slot->setComponentName(QString::fromLatin1(kComponent));
    slot->setIconName(QStringLiteral("ro-control"));
    slot->setUrgency(critical ? KNotification::CriticalUrgency
                              : KNotification::NormalUrgency);

    KNotification *notification = slot;
    KNotificationAction *open = notification->addDefaultAction(
        QCoreApplication::translate("Main", "Open"));
    connect(open, &KNotificationAction::activated, this, [this, notification] {
      // Wayland: Qt reads this token once to raise the window.
      const QString token = notification->xdgActivationToken();
      if (!token.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
      emit activateRequested();
    });
  }

  slot->setTitle(title);
  slot->setText(message);
  slot->sendEvent();
}
