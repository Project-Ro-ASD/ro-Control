#include "polkitauthorizer.h"
#include "controltypes.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QMap>
#include <QRegularExpression>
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
  static const bool registered = [] {
    qDBusRegisterMetaType<PolkitSubject>();
    qDBusRegisterMetaType<PolkitResult>();
    qDBusRegisterMetaType<PolkitStringMap>();
    return true;
  }();
  Q_UNUSED(registered);
}

} // namespace

DBusCaller::DBusCaller(const QString &sender,
                       const QDBusConnection &connection) {
  if (isUniqueBusName(sender)) {
    m_sender = sender;
    m_connection = connection;
  }
}

bool DBusCaller::isUniqueBusName(const QString &name) {
  static const QRegularExpression uniqueName(
      QStringLiteral(R"(\A:[A-Za-z0-9_-]+(?:\.[A-Za-z0-9_-]+)+\z)"));
  return name.size() <= 255 && uniqueName.match(name).hasMatch();
}

bool DBusCaller::isValid() const { return m_connection.has_value(); }

bool PolkitAuthorizer::isSystemCaller(const DBusCaller &caller) {
  return caller.isValid() && caller.m_connection->isConnected() &&
         caller.m_connection->name() == QDBusConnection::systemBus().name();
}

AuthorizationDecision
PolkitAuthorizer::authorize(const DBusCaller &caller, const QString &actionId,
                            bool allowUserInteraction) const {
  if (!caller.isValid()) {
    return {.reason = QStringLiteral("Unverified D-Bus caller.")};
  }
  if (!isSystemCaller(caller)) {
    return {.reason =
                QStringLiteral("Polkit authorization requires system D-Bus.")};
  }
  const auto &bus = *caller.m_connection;
  if (!bus.interface() ||
      !bus.interface()->serviceUid(caller.sender()).isValid()) {
    return {.reason = QStringLiteral("D-Bus caller credentials unavailable.")};
  }
  return readDecision(
      bus.call(authorizationCall(caller, actionId, allowUserInteraction, {}),
               QDBus::Block, 30000),
      actionId);
}

void PolkitAuthorizer::authorizeAsync(
    const DBusCaller &caller, const QString &actionId,
    const QString &cancellationId, QObject *context,
    std::function<bool()> active,
    std::function<void(AuthorizationDecision)> done,
    bool allowUserInteraction) const {
  auto finishDeferred = [context, active,
                         done](AuthorizationDecision decision) {
    if (!context) {
      if (!active || active()) {
        done(std::move(decision));
      }
      return;
    }
    QMetaObject::invokeMethod(
        context,
        [active, done, decision = std::move(decision)]() mutable {
          if (!active || active()) {
            done(std::move(decision));
          }
        },
        Qt::QueuedConnection);
  };

  if (!caller.isValid()) {
    finishDeferred({.reason = QStringLiteral("Unverified D-Bus caller.")});
    return;
  }
  if (!isSystemCaller(caller)) {
    finishDeferred({.reason = QStringLiteral(
                        "Polkit authorization requires system D-Bus.")});
    return;
  }
  const auto bus = *caller.m_connection;
  auto credentials =
      QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"),
                                     QStringLiteral("/org/freedesktop/DBus"),
                                     QStringLiteral("org.freedesktop.DBus"),
                                     QStringLiteral("GetConnectionUnixUser"));
  credentials << caller.sender();
  auto *uid =
      new QDBusPendingCallWatcher(bus.asyncCall(credentials, 2000), context);
  QObject::connect(uid, &QDBusPendingCallWatcher::finished, context, [=] {
    const QDBusPendingReply<uint> reply = *uid;
    uid->deleteLater();
    if (active && !active()) {
      return;
    }
    if (reply.isError()) {
      done({.reason = QStringLiteral("D-Bus caller credentials unavailable.")});
      return;
    }
    const int checkTimeoutMs = allowUserInteraction
                                   ? kPolkitInteractiveTimeoutMs
                                   : kPolkitNonInteractiveTimeoutMs;
    auto *check = new QDBusPendingCallWatcher(
        bus.asyncCall(authorizationCall(caller, actionId, allowUserInteraction,
                                        cancellationId),
                      checkTimeoutMs),
        context);
    QObject::connect(check, &QDBusPendingCallWatcher::finished, context, [=] {
      const auto decision = readDecision(check->reply(), actionId);
      check->deleteLater();
      if (active && !active()) {
        return;
      }
      done(decision);
    });
  });
}

void PolkitAuthorizer::cancel(const DBusCaller &caller,
                              const QString &cancellationId) const {
  if (!isSystemCaller(caller)) {
    return;
  }
  auto call = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.PolicyKit1"),
      QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
      QStringLiteral("org.freedesktop.PolicyKit1.Authority"),
      QStringLiteral("CancelCheckAuthorization"));
  call << cancellationId;
  caller.m_connection->asyncCall(call, 2000);
}

QDBusMessage PolkitAuthorizer::authorizationCall(
    const DBusCaller &caller, const QString &actionId,
    bool allowUserInteraction, const QString &cancellationId) {
  registerPolkitDBusTypes();

  PolkitSubject subject;
  subject.kind = QStringLiteral("system-bus-name");
  subject.details.insert(QStringLiteral("name"), caller.sender());

  PolkitStringMap details;
  const quint32 flags = allowUserInteraction ? 1u : 0u;

  QDBusMessage call = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.PolicyKit1"),
      QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
      QStringLiteral("org.freedesktop.PolicyKit1.Authority"),
      QStringLiteral("CheckAuthorization"));
  call << QVariant::fromValue(subject) << actionId
       << QVariant::fromValue(details) << flags << cancellationId;

  return call;
}

AuthorizationDecision PolkitAuthorizer::readDecision(const QDBusMessage &reply,
                                                     const QString &actionId) {
  if (reply.type() == QDBusMessage::ErrorMessage) {
    return {.reason = QStringLiteral(
                "Polkit authority is unavailable or returned an error.")};
  }

  if (reply.type() != QDBusMessage::ReplyMessage ||
      reply.signature() != QStringLiteral("(bba{ss})") ||
      reply.arguments().size() != 1) {
    return {.reason =
                QStringLiteral("Invalid response from Polkit authority.")};
  }

  const auto arg = reply.arguments().first().value<QDBusArgument>();
  PolkitResult polkitResult;
  arg >> polkitResult;

  const bool dismissed =
      polkitResult.details.value(QStringLiteral("polkit.dismissed")) ==
      QStringLiteral("true");
  if (polkitResult.isAuthorized && !polkitResult.isChallenge && !dismissed) {
    return {.authorized = true, .dismissed = false, .reason = {}};
  }
  return {.authorized = false,
          .dismissed = dismissed,
          .reason = dismissed
                        ? QStringLiteral("Authentication canceled by user.")
                        : QStringLiteral("Not authorized for action '%1'.")
                              .arg(actionId)};
}

} // namespace RoControl
