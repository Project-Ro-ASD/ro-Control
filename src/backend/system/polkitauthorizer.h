#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QString>
#include <functional>
#include <optional>

class RoControlDBusService;

namespace RoControl {

// An absent connection denotes an unverified external request. In-process
// safety actions use the controllers directly and never enter this path.
class DBusCaller {
public:
  DBusCaller() = default;

  static bool isUniqueBusName(const QString &name);
  bool isValid() const;
  const QString &sender() const { return m_sender; }

private:
  friend class ::RoControlDBusService;
  friend class PolkitAuthorizer;
  DBusCaller(const QString &sender, const QDBusConnection &connection);

  QString m_sender;
  std::optional<QDBusConnection> m_connection;
};

struct AuthorizationDecision {
  bool authorized = false;
  bool dismissed = false;
  QString reason;
};

class PolkitAuthorizer {
public:
  AuthorizationDecision authorize(const DBusCaller &caller,
                                  const QString &actionId,
                                  bool allowUserInteraction = true) const;

  void authorizeAsync(const DBusCaller &caller, const QString &actionId,
                      const QString &cancellationId, QObject *context,
                      std::function<bool()> active,
                      std::function<void(AuthorizationDecision)> done,
                      bool allowUserInteraction = true) const;
  void cancel(const DBusCaller &caller, const QString &cancellationId) const;

private:
  static bool isSystemCaller(const DBusCaller &caller);
  static QDBusMessage authorizationCall(const DBusCaller &caller,
                                        const QString &actionId,
                                        bool allowUserInteraction,
                                        const QString &cancellationId);
  static AuthorizationDecision readDecision(const QDBusMessage &reply,
                                            const QString &actionId);
};

} // namespace RoControl
