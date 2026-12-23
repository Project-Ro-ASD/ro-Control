#pragma once

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace RoControl {

enum class ServiceScope {
  System,
  User,
};

enum class ProviderErrorKind {
  None,
  NotFound,
  AccessDenied,
  Disconnected,
  Other,
};

struct ServiceId {
  ServiceScope scope = ServiceScope::System;
  QString unitName;

  bool isValid() const { return !unitName.trimmed().isEmpty(); }
  QString toKey() const;
  static ServiceId fromKey(const QString &key);

  bool operator==(const ServiceId &other) const {
    return scope == other.scope && unitName == other.unitName;
  }
  bool operator!=(const ServiceId &other) const { return !(*this == other); }
};

QString serviceScopeToString(ServiceScope scope);
ServiceScope serviceScopeFromString(const QString &value, bool *ok = nullptr);
QString makeServiceIdKey(ServiceScope scope, const QString &unitName);

// Raw systemd Manager.ListUnits() tuple: (ssssssouso)
struct SystemdUnitRecord {
  QString name;
  QString description;
  QString loadState;
  QString activeState;
  QString subState;
  QString following;
  QDBusObjectPath objectPath;
  quint32 jobId = 0;
  QString jobType;
  QDBusObjectPath jobObjectPath;
};

// Raw systemd Manager.ListUnitFiles() tuple: (ss)
struct SystemdUnitFileRecord {
  QString unitFilePath;
  QString state;
};

struct ServiceSummary {
  QString id; // Composite key: "system:<unit>" or "user:<unit>"
  ServiceScope scope = ServiceScope::System;
  QString name;
  QString description;
  QString loadState; // loaded, unloaded, masked, not-found, etc.
  QString
      activeState;  // Runtime state: active, failed, inactive, activating, ...
  QString subState; // running, dead, exited, failed, ...
  QString unitFileState; // Boot state: enabled, disabled, static, masked, ...
  QString objectPath;
  bool loaded = false;

  bool operator==(const ServiceSummary &) const = default;
};

struct ServiceDetail {
  ServiceSummary summary;
  QString result;          // Service.Result (e.g. "success", "exit-code")
  quint32 mainPid = 0;     // Service.MainPID (0 if none)
  int execMainStatus = 0;  // Service.ExecMainStatus
  QString fragmentPath;    // Unit.FragmentPath
  QString unitFilePreset;  // Unit.UnitFilePreset
  QString activeEnterTime; // Formatted timestamp when unit entered active state
  QDateTime activeSince;   // The same point in time
  bool canStart = false;   // Whether systemd accepts it as a request by hand
  bool canStop = false;
  // A socket, a timer, a file or a bus name starts it when it is needed.
  bool startsOnDemand = false;
  // The last start was left out because a condition of the unit was not met.
  bool skipped = false;
};

struct ServiceListResult {
  bool ok = false;
  ServiceScope scope = ServiceScope::System;
  ProviderErrorKind errorKind = ProviderErrorKind::None;
  QString errorMessage;
  QVector<ServiceSummary> services;
  bool providerMissing = false;
};

struct ServiceDetailResult {
  bool ok = false;
  ServiceId serviceId;
  ProviderErrorKind errorKind = ProviderErrorKind::None;
  QString errorMessage;
  ServiceDetail detail;
};

enum class ProcessServiceLookupStatus {
  Found,
  ScopeOnly,
  NotFound,
  AccessDenied,
  Disconnected,
  Error,
};

struct ScopePidProbeResult {
  bool ok = false;
  QString unitName;
  ProviderErrorKind errorKind = ProviderErrorKind::None;
  QString errorMessage;
};

struct ProcessServiceResult {
  quint32 pid = 0;
  ProcessServiceLookupStatus status = ProcessServiceLookupStatus::NotFound;
  ServiceId serviceId;
  QString unitName;
  ProviderErrorKind errorKind = ProviderErrorKind::None;
  QString errorMessage;

  bool isFound() const {
    return status == ProcessServiceLookupStatus::Found && serviceId.isValid();
  }
};

// Pure resolution helper combining User and System GetUnitByPID probe results.
ProcessServiceResult
resolveProcessServiceOutcome(quint32 pid, const ScopePidProbeResult &userProbe,
                             const ScopePidProbeResult &systemProbe);

// Pure merge function combining ListUnits and ListUnitFiles for a given scope.
QVector<ServiceSummary>
mergeUnitsAndUnitFiles(ServiceScope scope,
                       const QVector<SystemdUnitRecord> &loadedUnits,
                       const QVector<SystemdUnitFileRecord> &unitFiles);

// What a service is doing, as the list is divided: "failed", "running",
// "finished" (it did its work and ended) or "stopped". A service that crashes
// again and again counts as failed while it waits for its next start.
QString serviceSection(const ServiceSummary &service);
bool isRestartLoop(const ServiceSummary &service);

// Templates, second names of a service and services that others only mention
// cannot be used. They are not worth a row unless something is going on.
bool isUsableService(const ServiceSummary &service);

ProviderErrorKind classifyDBusError(const QString &errorName,
                                    const QString &errorMessage = QString());

void registerSystemdDBusMetaTypes();

} // namespace RoControl

Q_DECLARE_METATYPE(RoControl::SystemdUnitRecord)
Q_DECLARE_METATYPE(QVector<RoControl::SystemdUnitRecord>)
Q_DECLARE_METATYPE(RoControl::SystemdUnitFileRecord)
Q_DECLARE_METATYPE(QVector<RoControl::SystemdUnitFileRecord>)

QDBusArgument &operator<<(QDBusArgument &arg,
                          const RoControl::SystemdUnitRecord &record);
const QDBusArgument &operator>>(const QDBusArgument &arg,
                                RoControl::SystemdUnitRecord &record);

QDBusArgument &operator<<(QDBusArgument &arg,
                          const RoControl::SystemdUnitFileRecord &record);
const QDBusArgument &operator>>(const QDBusArgument &arg,
                                RoControl::SystemdUnitFileRecord &record);
