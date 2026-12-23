#include "services/servicetypes.h"

#include <QFileInfo>
#include <QHash>
#include <algorithm>

namespace RoControl {

QString serviceScopeToString(ServiceScope scope) {
  return scope == ServiceScope::User ? QStringLiteral("user")
                                     : QStringLiteral("system");
}

ServiceScope serviceScopeFromString(const QString &value, bool *ok) {
  const QString lowered = value.trimmed().toLower();
  if (lowered == QStringLiteral("user")) {
    if (ok) {
      *ok = true;
    }
    return ServiceScope::User;
  }
  if (lowered == QStringLiteral("system")) {
    if (ok) {
      *ok = true;
    }
    return ServiceScope::System;
  }
  if (ok) {
    *ok = false;
  }
  return ServiceScope::System;
}

QString makeServiceIdKey(ServiceScope scope, const QString &unitName) {
  const QString trimmed = unitName.trimmed();
  if (trimmed.isEmpty()) {
    return QString();
  }
  return QStringLiteral("%1:%2").arg(serviceScopeToString(scope), trimmed);
}

QString ServiceId::toKey() const { return makeServiceIdKey(scope, unitName); }

ServiceId ServiceId::fromKey(const QString &key) {
  ServiceId result;
  const int sep = key.indexOf(QLatin1Char(':'));
  if (sep <= 0) {
    result.scope = ServiceScope::System;
    result.unitName = key.trimmed();
    return result;
  }
  bool ok = false;
  const ServiceScope parsedScope = serviceScopeFromString(key.left(sep), &ok);
  if (!ok) {
    result.scope = ServiceScope::System;
    result.unitName = key.trimmed();
    return result;
  }
  result.scope = parsedScope;
  result.unitName = key.mid(sep + 1).trimmed();
  return result;
}

QVector<ServiceSummary>
mergeUnitsAndUnitFiles(ServiceScope scope,
                       const QVector<SystemdUnitRecord> &loadedUnits,
                       const QVector<SystemdUnitFileRecord> &unitFiles) {
  QHash<QString, ServiceSummary> merged;

  // 1. Insert loaded units from ListUnits()
  for (const auto &unit : loadedUnits) {
    if (!unit.name.endsWith(QStringLiteral(".service"))) {
      continue;
    }

    ServiceSummary summary;
    summary.id = makeServiceIdKey(scope, unit.name);
    summary.scope = scope;
    summary.name = unit.name;
    summary.description = unit.description;
    summary.loadState = unit.loadState;
    summary.activeState = unit.activeState.isEmpty()
                              ? QStringLiteral("inactive")
                              : unit.activeState;
    summary.subState = unit.subState;
    summary.unitFileState = QStringLiteral("transient");
    summary.objectPath = unit.objectPath.path();
    summary.loaded = true;
    merged.insert(unit.name, summary);
  }

  // 2. Merge installed unit files from ListUnitFiles()
  for (const auto &file : unitFiles) {
    const QString unitName = QFileInfo(file.unitFilePath).fileName();
    if (!unitName.endsWith(QStringLiteral(".service"))) {
      continue;
    }

    const QString normalizedFileState = file.state.trimmed().isEmpty()
                                            ? QStringLiteral("unknown")
                                            : file.state.trimmed();

    auto it = merged.find(unitName);
    if (it != merged.end()) {
      it->unitFileState = normalizedFileState;
    } else {
      ServiceSummary summary;
      summary.id = makeServiceIdKey(scope, unitName);
      summary.scope = scope;
      summary.name = unitName;
      summary.description = QString();
      summary.loadState =
          normalizedFileState == QStringLiteral("masked") ||
                  normalizedFileState == QStringLiteral("masked-runtime")
              ? QStringLiteral("masked")
              : QStringLiteral("unloaded");
      summary.activeState = QStringLiteral("inactive");
      summary.subState = QStringLiteral("dead");
      summary.unitFileState = normalizedFileState;
      summary.objectPath = QString();
      summary.loaded = false;
      merged.insert(unitName, summary);
    }
  }

  QVector<ServiceSummary> result;
  result.reserve(merged.size());
  for (auto it = merged.cbegin(); it != merged.cend(); ++it) {
    result.append(it.value());
  }

  std::sort(result.begin(), result.end(),
            [](const ServiceSummary &a, const ServiceSummary &b) {
              const int cmp = a.name.compare(b.name, Qt::CaseInsensitive);
              if (cmp != 0) {
                return cmp < 0;
              }
              return a.id < b.id;
            });

  return result;
}

bool isRestartLoop(const ServiceSummary &service) {
  return service.subState == QStringLiteral("auto-restart") ||
         service.subState == QStringLiteral("auto-restart-queued");
}

QString serviceSection(const ServiceSummary &service) {
  if (service.activeState == QStringLiteral("failed") || isRestartLoop(service))
    return QStringLiteral("failed");
  if (service.activeState == QStringLiteral("active"))
    return service.subState == QStringLiteral("exited")
               ? QStringLiteral("finished")
               : QStringLiteral("running");
  if (service.activeState == QStringLiteral("activating") ||
      service.activeState == QStringLiteral("reloading") ||
      service.activeState == QStringLiteral("refreshing"))
    return QStringLiteral("running");
  return QStringLiteral("stopped");
}

bool isUsableService(const ServiceSummary &service) {
  return serviceSection(service) != QStringLiteral("stopped") ||
         (!service.name.endsWith(QStringLiteral("@.service")) &&
          service.unitFileState != QStringLiteral("alias") &&
          service.loadState != QStringLiteral("not-found"));
}

ProviderErrorKind classifyDBusError(const QString &errorName,
                                    const QString &errorMessage) {
  const QString nameLower = errorName.trimmed().toLower();
  const QString msgLower = errorMessage.trimmed().toLower();

  if (nameLower.contains(QStringLiteral("accessdenied")) ||
      nameLower.contains(QStringLiteral("authfailed")) ||
      nameLower.contains(QStringLiteral("interactiveauthorizationrequired")) ||
      msgLower.contains(QStringLiteral("access denied")) ||
      msgLower.contains(QStringLiteral("permission denied"))) {
    return ProviderErrorKind::AccessDenied;
  }

  if (nameLower.contains(QStringLiteral("nosuchunit")) ||
      nameLower.contains(QStringLiteral("nosuchprocess")) ||
      nameLower.contains(QStringLiteral("unknownobject")) ||
      msgLower.contains(QStringLiteral("unit not found")) ||
      msgLower.contains(QStringLiteral("not loaded")) ||
      msgLower.contains(QStringLiteral("does not belong to any")) ||
      msgLower.contains(QStringLiteral("no such process"))) {
    return ProviderErrorKind::NotFound;
  }

  if (nameLower.contains(QStringLiteral("serviceunknown")) ||
      nameLower.contains(QStringLiteral("namehasnoowner")) ||
      nameLower.contains(QStringLiteral("disconnected")) ||
      nameLower.contains(QStringLiteral("noserver")) ||
      nameLower.contains(QStringLiteral("noreply")) ||
      nameLower.contains(QStringLiteral("timeout")) ||
      msgLower.contains(QStringLiteral("not connected to d-bus")) ||
      msgLower.contains(QStringLiteral("connection is closed"))) {
    return ProviderErrorKind::Disconnected;
  }

  return ProviderErrorKind::Other;
}

namespace {

bool isServiceUnitName(const QString &unitName) {
  return unitName.endsWith(QStringLiteral(".service"));
}

bool isScopeUnitName(const QString &unitName) {
  return unitName.endsWith(QStringLiteral(".scope"));
}

bool isUserManagerServiceName(const QString &unitName) {
  return unitName.startsWith(QStringLiteral("user@")) &&
         unitName.endsWith(QStringLiteral(".service"));
}

} // namespace

ProcessServiceResult
resolveProcessServiceOutcome(quint32 pid, const ScopePidProbeResult &userProbe,
                             const ScopePidProbeResult &systemProbe) {
  ProcessServiceResult res;
  res.pid = pid;

  const QString userUnit = userProbe.unitName.trimmed();
  const QString systemUnit = systemProbe.unitName.trimmed();

  // 1. User-scope application service takes precedence over system-scope
  //    user@<uid>.service or session-*.scope wrappers.
  if (userProbe.ok && isServiceUnitName(userUnit)) {
    res.status = ProcessServiceLookupStatus::Found;
    res.serviceId = ServiceId{ServiceScope::User, userUnit};
    res.unitName = userUnit;
    return res;
  }

  // 2. Direct system service (excluding user@<uid>.service wrapper).
  if (systemProbe.ok && isServiceUnitName(systemUnit) &&
      !isUserManagerServiceName(systemUnit)) {
    res.status = ProcessServiceLookupStatus::Found;
    res.serviceId = ServiceId{ServiceScope::System, systemUnit};
    res.unitName = systemUnit;
    return res;
  }

  // 3. User-scope .scope unit (e.g. app-konsole-*.scope): do NOT fabricate a
  //    service link until the Services view supports .scope units.
  if (userProbe.ok && isScopeUnitName(userUnit)) {
    // Special case: systemd --user itself belongs to init.scope in user
    // scope and user@<uid>.service in system scope.
    if (userUnit == QStringLiteral("init.scope") && systemProbe.ok &&
        isUserManagerServiceName(systemUnit)) {
      res.status = ProcessServiceLookupStatus::Found;
      res.serviceId = ServiceId{ServiceScope::System, systemUnit};
      res.unitName = systemUnit;
      return res;
    }
    res.status = ProcessServiceLookupStatus::ScopeOnly;
    res.unitName = userUnit;
    return res;
  }

  // 4. System-scope user@<uid>.service when user scope did not return an app
  //    service or non-init scope.
  if (systemProbe.ok && isUserManagerServiceName(systemUnit)) {
    if (!userProbe.ok &&
        userProbe.errorKind == ProviderErrorKind::Disconnected) {
      res.status = ProcessServiceLookupStatus::Disconnected;
      res.errorKind = ProviderErrorKind::Disconnected;
      res.errorMessage = userProbe.errorMessage;
      return res;
    }
    if (!userProbe.ok &&
        userProbe.errorKind == ProviderErrorKind::AccessDenied) {
      res.status = ProcessServiceLookupStatus::AccessDenied;
      res.errorKind = ProviderErrorKind::AccessDenied;
      res.errorMessage = userProbe.errorMessage;
      return res;
    }
    res.status = ProcessServiceLookupStatus::Found;
    res.serviceId = ServiceId{ServiceScope::System, systemUnit};
    res.unitName = systemUnit;
    return res;
  }

  // 5. System-scope .scope unit (e.g. session-2.scope, init.scope).
  if (systemProbe.ok && isScopeUnitName(systemUnit)) {
    res.status = ProcessServiceLookupStatus::ScopeOnly;
    res.unitName = systemUnit;
    return res;
  }

  // 6. Non-service/non-scope unit (e.g. .slice).
  if ((userProbe.ok && !userUnit.isEmpty()) ||
      (systemProbe.ok && !systemUnit.isEmpty())) {
    res.status = ProcessServiceLookupStatus::NotFound;
    res.unitName = !userUnit.isEmpty() ? userUnit : systemUnit;
    return res;
  }

  // 7. Error classification when neither manager returned a unit.
  if (systemProbe.errorKind == ProviderErrorKind::Disconnected &&
      (userProbe.errorKind == ProviderErrorKind::Disconnected ||
       userProbe.errorKind == ProviderErrorKind::NotFound)) {
    res.status = ProcessServiceLookupStatus::Disconnected;
    res.errorKind = ProviderErrorKind::Disconnected;
    res.errorMessage = !systemProbe.errorMessage.isEmpty()
                           ? systemProbe.errorMessage
                           : userProbe.errorMessage;
    return res;
  }

  if (userProbe.errorKind == ProviderErrorKind::AccessDenied ||
      systemProbe.errorKind == ProviderErrorKind::AccessDenied) {
    res.status = ProcessServiceLookupStatus::AccessDenied;
    res.errorKind = ProviderErrorKind::AccessDenied;
    res.errorMessage = userProbe.errorKind == ProviderErrorKind::AccessDenied
                           ? userProbe.errorMessage
                           : systemProbe.errorMessage;
    return res;
  }

  if (systemProbe.errorKind == ProviderErrorKind::Other ||
      userProbe.errorKind == ProviderErrorKind::Other) {
    res.status = ProcessServiceLookupStatus::Error;
    res.errorKind = ProviderErrorKind::Other;
    res.errorMessage = systemProbe.errorKind == ProviderErrorKind::Other
                           ? systemProbe.errorMessage
                           : userProbe.errorMessage;
    return res;
  }

  res.status = ProcessServiceLookupStatus::NotFound;
  res.errorKind = ProviderErrorKind::NotFound;
  return res;
}

void registerSystemdDBusMetaTypes() {
  static bool registered = false;
  if (registered) {
    return;
  }
  registered = true;
  qDBusRegisterMetaType<SystemdUnitRecord>();
  qDBusRegisterMetaType<QVector<SystemdUnitRecord>>();
  qDBusRegisterMetaType<SystemdUnitFileRecord>();
  qDBusRegisterMetaType<QVector<SystemdUnitFileRecord>>();
}

} // namespace RoControl

QDBusArgument &operator<<(QDBusArgument &arg,
                          const RoControl::SystemdUnitRecord &record) {
  arg.beginStructure();
  arg << record.name << record.description << record.loadState
      << record.activeState << record.subState << record.following
      << record.objectPath << record.jobId << record.jobType
      << record.jobObjectPath;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg,
                                RoControl::SystemdUnitRecord &record) {
  arg.beginStructure();
  arg >> record.name >> record.description >> record.loadState >>
      record.activeState >> record.subState >> record.following >>
      record.objectPath >> record.jobId >> record.jobType >>
      record.jobObjectPath;
  arg.endStructure();
  return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg,
                          const RoControl::SystemdUnitFileRecord &record) {
  arg.beginStructure();
  arg << record.unitFilePath << record.state;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg,
                                RoControl::SystemdUnitFileRecord &record) {
  arg.beginStructure();
  arg >> record.unitFilePath >> record.state;
  arg.endStructure();
  return arg;
}
