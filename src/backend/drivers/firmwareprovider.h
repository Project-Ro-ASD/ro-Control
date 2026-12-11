#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>

#include <functional>

namespace RoControl {

// Read-only firmware inspection model backed by org.freedesktop.fwupd D-Bus
// (verified against fwupd 1.x / 2.x D-Bus interface specification).
// Never flashes firmware, never mutates remotes, and never assumes firmware
// rollback/downgrade is universally supported.
struct FirmwareDeviceInfo {
  QString deviceId;
  QString name;
  QString vendor;
  QString summary;
  QString plugin;
  QString currentVersion;
  QString bootloaderVersion;

  bool supportedByMetadata = false;
  bool updatable = false;
  bool locked = false;
  bool internalDevice = false;
  bool onlyVersionUpgrade = false;
  bool signedPayload = false;

  bool updateAvailable = false;
  QString availableVersion;
  QString updateSource; // e.g. "lvfs", "lvfs-testing", "vendor"
  QString updateUrgency;
  QString updateSummary;

  bool requiresAcPower = false;
  QString acPowerState = QStringLiteral(
      "unknown"); // "satisfied", "unsatisfied", "not_required", "unknown"

  int batteryThresholdPercent = 0;
  int currentBatteryPercent = -1;
  QString batteryRequirementState = QStringLiteral(
      "unknown"); // "satisfied", "unsatisfied", "not_required", "unknown"

  bool rebootRequired = false;
  bool shutdownRequired = false;

  // "prohibited_upgrade_only", "downgrade_releases_listed", "unverified"
  QString rollbackCapability = QStringLiteral("unverified");

  // "eligible", "blocked_ac_power", "blocked_battery_threshold",
  // "blocked_device_locked", "blocked_device_problem", "no_update_available",
  // "read_only_device", "unverified"
  QString updateEligibility = QStringLiteral("unverified");

  QString updateState = QStringLiteral("unknown");
  QString updateError;
  QStringList flags;
  QStringList problems;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct FirmwareRemoteInfo {
  QString remoteId;
  QString title;
  QString kind;
  bool enabled = false;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct FirmwareProviderSnapshot {
  int schemaVersion = 1;
  qint64 capturedAtUtcMs = 0;
  qint64 queryDurationMs = 0;

  // "ready", "unavailable", "not_installed", "bus_unavailable",
  // "access_denied", "error"
  QString providerStatus = QStringLiteral("unavailable");
  QString providerSource = QStringLiteral("org.freedesktop.fwupd");
  QString daemonVersion;
  bool daemonRunning = false;
  bool serviceActivatable = false;
  bool onlyTrusted = false;
  bool tainted = false;

  int hostBatteryLevel = -1;
  int hostBatteryThreshold = 0;
  QString acOnlineState = QStringLiteral("unknown"); // "online", "offline",
                                                     // "not_applicable",
                                                     // "unknown"

  QList<FirmwareRemoteInfo> remotes;
  QList<FirmwareDeviceInfo> devices;

  int supportedDeviceCount = 0;
  int updatableDeviceCount = 0;
  int updatesAvailableCount = 0;
  int eligibleUpdatesCount = 0;
  int blockedUpdatesCount = 0;
  bool anyRebootRequired = false;
  QString errorMessage;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct FirmwareRawDaemonData {
  QString status = QStringLiteral("unavailable");
  QString errorMessage;
  QString daemonVersion;
  bool daemonRunning = false;
  bool serviceActivatable = false;
  bool onlyTrusted = false;
  bool tainted = false;
  bool pendingReboot = false;
  int batteryLevel = -1; // -1 or 101 (FWUPD_BATTERY_LEVEL_INVALID) = unknown
  int batteryThreshold = -1; // -1 or 101 = unknown
  QList<QVariantMap> remotes;
  QList<QVariantMap> devices;
  QHash<QString, QList<QVariantMap>> upgradesByDeviceId;
  QHash<QString, QList<QVariantMap>> downgradesByDeviceId;
};

struct FirmwareProbeHooks {
  std::function<FirmwareRawDaemonData()> queryDaemon;
  std::function<QVariantMap()> queryPowerSupply;
  std::function<qint64()> nowUtcMs;
};

class FirmwareProvider {
public:
  static constexpr qint64 kDefaultCacheTtlMs = 60000;

  // Known libfwupd FwupdDeviceFlags bit positions (verified against libfwupd
  // 1.x/2.x ABI).
  static constexpr quint64 kFlagInternal = (1ULL << 0);
  static constexpr quint64 kFlagUpdatable = (1ULL << 1);
  static constexpr quint64 kFlagRequireAc = (1ULL << 3);
  static constexpr quint64 kFlagLocked = (1ULL << 4);
  static constexpr quint64 kFlagSupported = (1ULL << 5);
  static constexpr quint64 kFlagNeedsBootloader = (1ULL << 6);
  static constexpr quint64 kFlagNeedsReboot = (1ULL << 8);
  static constexpr quint64 kFlagNeedsShutdown = (1ULL << 17);
  static constexpr quint64 kFlagNeedsActivation = (1ULL << 20);
  static constexpr quint64 kFlagCanVerify = (1ULL << 25);
  static constexpr quint64 kFlagUpdatableHidden = (1ULL << 37);
  static constexpr quint64 kFlagOnlyVersionUpgrade = (1ULL << 43);
  static constexpr quint64 kFlagUnreachable = (1ULL << 44);
  static constexpr quint64 kFlagEndOfLife = (1ULL << 46);
  static constexpr quint64 kFlagSignedPayload = (1ULL << 47);
  static constexpr quint64 kFlagUnsignedPayload = (1ULL << 48);

  // Known libfwupd FwupdDeviceProblem bit positions.
  static constexpr quint64 kProblemSystemPowerTooLow = (1ULL << 0);
  static constexpr quint64 kProblemUnreachable = (1ULL << 1);
  static constexpr quint64 kProblemPowerTooLow = (1ULL << 2);
  static constexpr quint64 kProblemUpdatePending = (1ULL << 3);
  static constexpr quint64 kProblemRequireAcPower = (1ULL << 4);
  static constexpr quint64 kProblemLidIsClosed = (1ULL << 5);
  static constexpr quint64 kProblemIsEmulated = (1ULL << 6);
  static constexpr quint64 kProblemMissingLicense = (1ULL << 7);
  static constexpr quint64 kProblemSystemInhibit = (1ULL << 8);
  static constexpr quint64 kProblemUpdateInProgress = (1ULL << 9);
  static constexpr quint64 kProblemInUse = (1ULL << 10);
  static constexpr quint64 kProblemDisplayRequired = (1ULL << 11);
  static constexpr quint64 kProblemLowerPriority = (1ULL << 12);
  static constexpr quint64 kProblemInsecurePlatform = (1ULL << 13);
  static constexpr quint64 kProblemFirmwareLocked = (1ULL << 14);

  explicit FirmwareProvider(qint64 cacheTtlMs = kDefaultCacheTtlMs);

  void setProbeHooks(const FirmwareProbeHooks &hooks);
  void setCacheTtlMs(qint64 ttlMs);
  qint64 cacheTtlMs() const { return m_cacheTtlMs; }
  void invalidateCache();

  FirmwareProviderSnapshot querySnapshot(bool forceRefresh = false) const;

  static FirmwareProviderSnapshot
  buildSnapshot(const FirmwareRawDaemonData &raw,
                const QVariantMap &powerSupply, qint64 capturedAtUtcMs,
                qint64 queryDurationMs);
  static FirmwareRawDaemonData querySystemFwupdDbus();
  static QStringList decodeDeviceFlags(quint64 flags);
  static QStringList decodeDeviceProblems(quint64 problems);
  static QString decodeUpdateState(uint stateCode);

private:
  FirmwareProbeHooks m_hooks;
  qint64 m_cacheTtlMs = kDefaultCacheTtlMs;
  mutable QMutex m_mutex;
  mutable FirmwareProviderSnapshot m_cached;
  mutable bool m_hasCache = false;
};

} // namespace RoControl
