#include "polkitauthorizer.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QMap>
#include <QVariantMap>

using PolkitStringMap = QMap<QString, QString>;

struct PolkitSubject {
  QString kind;
  QVariantMap details;
};

struct PolkitResult {
  bool isAuthorized = false;
  bool isChallenge = false;
  PolkitStringMap details;
};

Q_DECLARE_METATYPE(PolkitSubject)
Q_DECLARE_METATYPE(PolkitResult)
Q_DECLARE_METATYPE(PolkitStringMap)

QDBusArgument &operator<<(QDBusArgument &arg, const PolkitSubject &s) {
  arg.beginStructure();
  arg << s.kind << s.details;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PolkitSubject &s) {
  arg.beginStructure();
  arg >> s.kind >> s.details;
  arg.endStructure();
  return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const PolkitResult &r) {
  arg.beginStructure();
  arg << r.isAuthorized << r.isChallenge << r.details;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, PolkitResult &r) {
  arg.beginStructure();
  arg >> r.isAuthorized >> r.isChallenge >> r.details;
  arg.endStructure();
  return arg;
}

namespace RoControl {

namespace {

void registerPolkitDBusTypes() {
  static bool registered = false;
  if (!registered) {
    qDBusRegisterMetaType<PolkitSubject>();
    qDBusRegisterMetaType<PolkitResult>();
    qDBusRegisterMetaType<PolkitStringMap>();
    registered = true;
  }
}

} // namespace

void PolkitAuthorizer::setCustomChecker(CustomChecker checker) {
  m_customChecker = std::move(checker);
}

AuthorizationDecision
PolkitAuthorizer::authorize(const QString &callerBusName,
                            const QString &actionId, const QDBusConnection &bus,
                            bool allowUserInteraction) const {
  if (m_customChecker) {
    return m_customChecker(callerBusName, actionId);
  }

  const QString mockMode =
      qEnvironmentVariable("RO_CONTROL_POLKIT_MOCK").trimmed().toLower();
  if (!mockMode.isEmpty()) {
    if (mockMode == QStringLiteral("allow")) {
      return {.authorized = true, .dismissed = false, .reason = {}};
    }
    if (mockMode == QStringLiteral("deny")) {
      return {.authorized = false,
              .dismissed = false,
              .reason = QStringLiteral("Authorization denied by policy.")};
    }
    if (mockMode == QStringLiteral("dismissed")) {
      return {.authorized = false,
              .dismissed = true,
              .reason = QStringLiteral("Authentication dialog dismissed.")};
    }
    if (mockMode == QStringLiteral("allow_read_deny_write")) {
      if (actionId ==
          QStringLiteral("io.github.ProjectRoASD.rocontrol.read-status")) {
        return {.authorized = true, .dismissed = false, .reason = {}};
      }
      return {.authorized = false,
              .dismissed = false,
              .reason = QStringLiteral("Write action denied by policy.")};
    }
  }

  if (callerBusName.isEmpty()) {
    return {.authorized = true, .dismissed = false, .reason = {}};
  }

  // Read-status on a session test bus does not have Polkit's system-bus-name
  // subject registered with polkitd. On the real system bus, always query
  // org.freedesktop.PolicyKit1.Authority.
  if (bus.name() != QDBusConnection::systemBus().name()) {
    if (actionId ==
        QStringLiteral("io.github.ProjectRoASD.rocontrol.read-status")) {
      return {.authorized = true, .dismissed = false, .reason = {}};
    }
    return {.authorized = false,
            .dismissed = false,
            .reason = QStringLiteral(
                "Polkit authorization requires system D-Bus or test policy.")};
  }

  registerPolkitDBusTypes();

  PolkitSubject subject;
  subject.kind = QStringLiteral("system-bus-name");
  subject.details.insert(QStringLiteral("name"), callerBusName);

  PolkitStringMap details;
  const quint32 flags = allowUserInteraction ? 1u : 0u;

  QDBusMessage call = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.PolicyKit1"),
      QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
      QStringLiteral("org.freedesktop.PolicyKit1.Authority"),
      QStringLiteral("CheckAuthorization"));
  call << QVariant::fromValue(subject) << actionId
       << QVariant::fromValue(details) << flags << QString();

  const QDBusMessage reply =
      QDBusConnection::systemBus().call(call, QDBus::Block, 30000);
  if (reply.type() == QDBusMessage::ErrorMessage) {
    return {.authorized = false,
            .dismissed = false,
            .reason =
                QStringLiteral("Polkit error: %1").arg(reply.errorMessage())};
  }

  if (reply.arguments().isEmpty()) {
    return {.authorized = false,
            .dismissed = false,
            .reason = QStringLiteral("Empty response from Polkit authority.")};
  }

  const auto arg = reply.arguments().first().value<QDBusArgument>();
  PolkitResult polkitResult;
  arg >> polkitResult;

  if (polkitResult.isAuthorized) {
    return {.authorized = true, .dismissed = false, .reason = {}};
  }

  const bool dismissed =
      polkitResult.details.value(QStringLiteral("polkit.dismissed")) ==
      QStringLiteral("true");
  return {.authorized = false,
          .dismissed = dismissed,
          .reason = dismissed
                        ? QStringLiteral("Authentication canceled by user.")
                        : QStringLiteral("Not authorized for action '%1'.")
                              .arg(actionId)};
}

} // namespace RoControl
