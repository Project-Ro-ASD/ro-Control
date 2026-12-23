#pragma once

#include <QCoreApplication>
#include <QHash>
#include <QString>

#include <initializer_list>

#include "services/servicetypes.h"

namespace RoControl {

// What a service is and what it does, in words that need no manual.
struct ServiceDescription {
  // Never empty: a service without a plain name goes by that of its unit.
  QString title;
  QString purpose; // One sentence, or empty
  // What ends when it is stopped, where that is more than its purpose
  QString stopEffect;
  // What starting it by hand does, where that would come as a surprise
  QString startEffect;
  bool known = false;
  // An application that runs as a service rather than a part of the system
  bool program = false;
  // Stopping or restarting it can sign the user out.
  bool holdsSession = false;
  // A restart does as much harm as a stop.
  bool delicate = false;
};

// Plain names for the services of a common Fedora or Ro-ASD computer, in the
// language the application has while the guide is made.
class ServiceGuide {
  Q_DECLARE_TR_FUNCTIONS(RoControl::ServiceGuide)

public:
  ServiceGuide();
  ServiceDescription describe(const ServiceSummary &service) const;

private:
  using Units = std::initializer_list<const char *>;
  void add(Units units, const QString &title, const QString &purpose,
           const QString &stopEffect = {});
  void warnAtStart(Units units, const QString &effect);
  static bool describeProgram(const ServiceSummary &service,
                              const QString &stem, ServiceDescription &text);

  QHash<QString, ServiceDescription> m_known;
};

} // namespace RoControl
