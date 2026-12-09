#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

#include "system/hardwareprobe.h"
#include "system/providercontract.h"

class NvidiaDetector;
class NvidiaInstaller;
class NvidiaUpdater;

namespace RoControl {

class DriverTransactionManager;

struct DriverActionDescriptor {
  QString id;
  QString label;
  QString category; // "install", "update", "remove", "recovery", "inspect",
                    // "handoff"
  bool supported = false;
  bool requiresPrivileges = false;
  bool requiresConfirmation = true;
  QString unsupportedReason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct GraphicsComponentInfo {
  QString id;
  QString category; // "kernel_driver", "mesa", "vulkan", "firmware", "wayland",
                    // "nvidia_driver", "kernel_devel"
  QString packageName;
  bool installed = false;
  QString installedVersion;
  QString availableVersion;
  bool updateAvailable = false;
  QString status =
      QStringLiteral("unverified"); // "installed", "update_available",
                                    // "missing", "unverified", "not_applicable"
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct DriverUpdateNotification {
  QString id;
  QString hardwareId;
  QString vendor;
  QString packageName;
  QString category;
  QString installedVersion;
  QString availableVersion;
  QString status; // "up_to_date", "update_available", "missing_package",
                  // "unverified", "unavailable"
  QString summary;
  QString guidance;
  bool requiresUserConfirmation = true;
  QString fingerprint;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Shared data contract preparing driver/package recommendations for future
// RO Store handoff (Rev03 roadmap). Never assumes an unverified IPC contract.
struct RoStorePackageRecommendation {
  QString packageId;
  QString componentCategory; // "driver", "mesa", "vulkan", "firmware",
                             // "kernel_devel"
  QString hardwareId;
  QString installedVersion;
  QString availableVersion;
  QString reason;
  bool userConfirmationRequired = true;
  QString compatibilityStatus = QStringLiteral(
      "unknown"); // "supported", "limited", "unavailable", "unknown"
  QString availabilityStatus = QStringLiteral(
      "unverified"); // "available", "installed", "missing", "unverified"
  QString handoffTarget =
      QStringLiteral("unavailable"); // "ro-store", "manual_dnf", "unavailable"

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct RoStoreHandoffBoundary {
  bool available = false;
  bool contractVerified = false;
  QString target = QStringLiteral("ro-store");
  QString status = QStringLiteral("not_integrated");
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Common multi-vendor GPU driver information model (ROC-DRV-001).
struct UniversalGpuDriverInfo {
  QString hardwareId;
  QString pciSlot;
  QString vendor;
  QString vendorId;
  QString deviceId;
  QString model;
  QString gpuClass = QStringLiteral(
      "unknown"); // "integrated", "discrete", "virtual", "unknown"
  QString driverModel = QStringLiteral(
      "unknown"); // "nvidia_out_of_tree", "amd_in_tree_mesa",
                  // "intel_in_tree_mesa", "generic_drm", "unknown"

  QString kernelDriver;
  QString kernelModule;
  bool kernelModuleLoaded = false;
  bool kernelModuleVerified = false;
  QString kernelModuleType; // NVIDIA: "proprietary"/"open"/"nouveau"; AMD:
                            // "amdgpu"/"radeon"; Intel: "i915"/"xe"

  QString driverVersion;
  QString graphicsStackVersion;
  QString firmwareStatus = QStringLiteral(
      "unknown"); // "present", "missing", "unverified", "unknown"
  QString firmwareDetails;

  QString distroCompatibility = QStringLiteral("unknown");
  QString kernelCompatibility = QStringLiteral("unknown");
  QStringList compatibilityReasons;
  QStringList compatibilityUncertainties;

  QString updateStatus = QStringLiteral(
      "unverified"); // "up_to_date", "update_available", "missing_components",
                     // "unverified", "unavailable"
  QString availableUpdateVersion;

  QList<GraphicsComponentInfo> components;
  QStringList missingComponents;
  QList<DriverActionDescriptor> supportedActions;

  bool rebootRequired = false;
  QString rebootReason;

  QString providerId;
  QString providerStatus =
      QStringLiteral("unavailable"); // "ready", "degraded", "unavailable",
                                     // "unsupported", "error"
  QStringList errorReasons;
  QStringList unverifiedAspects;
  QStringList notes;
  QVariantMap vendorDetails;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct DriverCenterSnapshot {
  int schemaVersion = 1;
  qint64 capturedAtUtcMs = 0;
  qint64 lastUpdateCheckUtcMs = 0;
  QString updateCheckSource =
      QStringLiteral("none"); // "none", "cache", "repository"
  QString updateCheckState = QStringLiteral(
      "idle"); // "idle", "ready", "partial", "unavailable", "unsupported"
  QString updateCheckError;

  QList<UniversalGpuDriverInfo> gpus;
  QList<DriverUpdateNotification> notifications;
  QList<RoStorePackageRecommendation> roStoreRecommendations;
  RoStoreHandoffBoundary roStoreBoundary;
  HardwareCompatibilityReport compatibility;

  bool anyUpdateAvailable = false;
  bool anyRebootRequired = false;
  QString rebootReason;

  QJsonObject toJson() const;
};

// Injectable probe callbacks for deterministic fixture-based unit testing.
struct DriverProbeHooks {
  std::function<QList<HardwareProbe::GpuHardwareIdentity>(bool)> queryGpus;
  std::function<HardwareProbe::RpmPackageSnapshot(const QStringList &, bool)>
      queryRpm;
  std::function<bool(const QString &)> isModuleLoaded;
  std::function<QString(const QString &, bool)> queryModuleVersion;
  std::function<QString()> querySecureBoot;
  std::function<HardwareProbe::SystemPlatformInfo(bool)> queryPlatform;
  std::function<HardwareProbe::KernelCompatibilityProbe(bool)> queryKernelProbe;
  std::function<QVariantMap(bool)> queryUpdateCandidates;
  std::function<qint64()> nowUtcMs;
};

// Universal multi-vendor driver center controller exposed to QML and CLI.
// Reuses existing NvidiaDetector, NvidiaInstaller, NvidiaUpdater,
// DriverTransactionManager, HardwareProbe, and DnfManager.
class DriverCenter : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantList gpus READ gpus NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantList notifications READ notifications NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList roStoreRecommendations READ roStoreRecommendations
                 NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap roStoreBoundary READ roStoreBoundary NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap compatibility READ compatibility NOTIFY snapshotChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(
      bool anyUpdateAvailable READ anyUpdateAvailable NOTIFY snapshotChanged)
  Q_PROPERTY(
      bool anyRebootRequired READ anyRebootRequired NOTIFY snapshotChanged)
  Q_PROPERTY(QString rebootReason READ rebootReason NOTIFY snapshotChanged)
  Q_PROPERTY(QString lastUpdateCheckDisplay READ lastUpdateCheckDisplay NOTIFY
                 snapshotChanged)
  Q_PROPERTY(
      QString updateCheckSource READ updateCheckSource NOTIFY snapshotChanged)
  Q_PROPERTY(
      QString updateCheckState READ updateCheckState NOTIFY snapshotChanged)
  Q_PROPERTY(
      QString updateCheckError READ updateCheckError NOTIFY snapshotChanged)
  Q_PROPERTY(int gpuCount READ gpuCount NOTIFY snapshotChanged)
  Q_PROPERTY(
      int notificationCount READ notificationCount NOTIFY snapshotChanged)

public:
  explicit DriverCenter(QObject *parent = nullptr);

  void attachNvidiaBackends(NvidiaDetector *detector,
                            NvidiaInstaller *installer, NvidiaUpdater *updater);
  void setProbeHooks(const DriverProbeHooks &hooks);
  void setUpdateCacheTtlMs(qint64 ttlMs);
  qint64 updateCacheTtlMs() const { return m_updateCacheTtlMs; }

  QVariantList gpus() const;
  QVariantList notifications() const;
  QVariantList roStoreRecommendations() const;
  QVariantMap roStoreBoundary() const;
  QVariantMap compatibility() const;
  bool busy() const { return m_busy; }
  bool anyUpdateAvailable() const { return m_snapshot.anyUpdateAvailable; }
  bool anyRebootRequired() const { return m_snapshot.anyRebootRequired; }
  QString rebootReason() const { return m_snapshot.rebootReason; }
  QString lastUpdateCheckDisplay() const;
  QString updateCheckSource() const { return m_snapshot.updateCheckSource; }
  QString updateCheckState() const { return m_snapshot.updateCheckState; }
  QString updateCheckError() const { return m_snapshot.updateCheckError; }
  int gpuCount() const { return static_cast<int>(m_snapshot.gpus.size()); }
  int notificationCount() const {
    return static_cast<int>(m_snapshot.notifications.size());
  }

  DriverCenterSnapshot snapshot() const { return m_snapshot; }
  QJsonObject snapshotJson() const { return m_snapshot.toJson(); }

  // Synchronous evaluation helper (used by CLI, background worker, and tests).
  DriverCenterSnapshot evaluateSnapshot(bool checkUpdates, bool refreshMetadata,
                                        bool forceHardwareRefresh = false);

  // Asynchronous refresh / update check safe to invoke from QML/GUI.
  Q_INVOKABLE void refreshInventory(bool forceRefresh = false);
  Q_INVOKABLE void checkForUpdates(bool forceRefresh = false);

  // Narrow RO Store boundary probe (always honest; never fakes IPC).
  static RoStoreHandoffBoundary evaluateRoStoreBoundary();

signals:
  void snapshotChanged();
  void busyChanged();
  void newUpdateNotifications(const QVariantList &notifications);
  void updateCheckCompleted(bool success, const QString &summary);

private:
  struct NvidiaStateSnapshot {
    bool attached = false;
    bool gpuFound = false;
    QString driverVersion;
    QString installedSource;
    bool packageInstalled = false;
    bool driverLoaded = false;
    bool secureBootEnabled = false;
    bool secureBootKnown = false;
    QString sessionType;
    bool waylandSession = false;
    bool updaterAvailable = false;
    QString updaterLatestVersion;
    bool transactionActive = false;
    bool transactionRebootRequired = false;
    QString transactionPhase;
    QString transactionMessage;
  };

  NvidiaStateSnapshot captureNvidiaState() const;
  DriverCenterSnapshot
  buildSnapshot(const DriverProbeHooks &hooks,
                const NvidiaStateSnapshot &nvState,
                const QVariantMap &updateCandidates, qint64 lastUpdateCheckMs,
                const QString &updateSource, const QString &updateState,
                const QString &updateError, bool forceHardwareRefresh) const;
  void applySnapshot(const DriverCenterSnapshot &nextSnapshot);
  void setBusy(bool busy);

  NvidiaDetector *m_nvidiaDetector = nullptr;
  NvidiaInstaller *m_nvidiaInstaller = nullptr;
  NvidiaUpdater *m_nvidiaUpdater = nullptr;
  DriverProbeHooks m_hooks;
  qint64 m_updateCacheTtlMs = 5 * 60 * 1000; // 5 minutes
  qint64 m_lastUpdateQueryUtcMs = 0;
  QVariantMap m_cachedUpdateCandidates;
  QString m_cachedUpdateSource = QStringLiteral("none");
  QString m_cachedUpdateState = QStringLiteral("idle");
  QString m_cachedUpdateError;
  QSet<QString> m_emittedNotificationFingerprints;
  DriverCenterSnapshot m_snapshot;
  bool m_busy = false;
};

} // namespace RoControl
