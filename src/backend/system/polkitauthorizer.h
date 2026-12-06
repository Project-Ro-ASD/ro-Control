#pragma once

#include <QDBusConnection>
#include <QString>
#include <functional>

namespace RoControl {

struct AuthorizationDecision {
  bool authorized = false;
  bool dismissed = false;
  QString reason;
};

class PolkitAuthorizer {
public:
  using CustomChecker = std::function<AuthorizationDecision(
      const QString &callerBusName, const QString &actionId)>;

  PolkitAuthorizer() = default;

  void setCustomChecker(CustomChecker checker);

  // Authorizes a D-Bus caller for a given Polkit action ID.
  // If callerBusName is empty (in-process direct call without D-Bus context),
  // respects mock/custom checker or allows local in-process calls.
  AuthorizationDecision authorize(const QString &callerBusName,
                                  const QString &actionId,
                                  const QDBusConnection &bus,
                                  bool allowUserInteraction = true) const;

private:
  CustomChecker m_customChecker;
};

} // namespace RoControl
