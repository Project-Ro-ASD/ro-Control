#pragma once

#include "drivers/firmwareprovider.h"
#include "store/rostoreclient.h"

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
#include <memory>

#include "system/hardwareprobe.h"
#include "system/providercontract.h"

class NvidiaDetector;
class NvidiaInstaller;
class NvidiaUpdater;

namespace RoControl {

class AiRuntimeCenter;
class DriverTransactionManager;
class OemCenter;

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
                    // "nvidia_driver", "kernel_devel", "compute_runtime"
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
                  // "stale", "unverified", "unavailable"
  QString summary;
  QString guidance;
  bool requiresUserConfirmation = true;
  QString fingerprint;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Orthogonal 13-dimension driver & kernel assessment model (ROC-DRV-001 §5).
// Package installation never implies active binding; module presence never
// implies device binding; missing update metadata never implies up-to-date.
struct DriverStateAssessment {
  bool deviceDetected = false;
  bool activeDriverIdentified = false;
  bool kernelModuleAvailable = false;
  bool kernelModuleLoaded = false;
  bool driverBoundToDevice = false;
  bool driverPackageInstalled = false;
  bool driverVersionVerified = false;
  bool updateDataAvailable = false;
  bool updateDataStale = false;

  // "supported", "limited", "incompatible", "unknown"
  QString runningKernelCompatibility = QStringLiteral("unknown");

  // "passed", "warning", "missing_module", "missing_kernel_devel",
  // "not_applicable", "unknown"
  QString pendingKernelPreflight = QStringLiteral("not_applicable");

  // "signed_key_unverified",
  // "unsigned_secure_boot_enabled", "unsigned_sb_disabled",
  // "unsigned_sb_unknown", "builtin_in_kernel", "signature_unreadable",
  // "not_applicable"
  QString secureBootAndSigningState = QStringLiteral("signature_unreadable");

  bool rebootRequired = false;
  bool postRebootVerificationPending = false;

  // "virtual_or_vm_observed", "pending_physical_verification", "unverified"
  QString physicalVerificationState = QStringLiteral("unverified");

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Structured, read-only package/driver operation plan contract separating
// ro-Control hardware analysis from RO Store package management (ROC-DRV-001
// §14).
struct DriverActionPlan {
  QString planId;
  QString hardwareId;
  QString deviceModel;
  QString driverId;
  QString actionType; // "install", "update", "missing_dependency", "rebuild",
                      // "handoff"
  QString currentVersion;
  QString targetPackage;
  QString targetVersion;
  QString packageSource;
  QString repositoryId;
  QString architectureCompatibility = QStringLiteral("unknown");
  QString distributionCompatibility = QStringLiteral("unknown");
  QStringList requiredDependencies;
  QString kernelRequirement;
  QString secureBootRequirement;
  QString authorizationRequirement; // Polkit policy ID or "ro_store_handoff"
  bool rebootRequired = false;
  QString rebootReason;
  QString preflightStatus =
      QStringLiteral("unverified"); // "passed", "warning", "blocked",
                                    // "unverified"
  QStringList preflightNotes;
  QStringList postVerificationRequirements;
  QString rollbackCapability = QStringLiteral("unverified");
  QString rollbackLimitations;
  QString executionBoundary =
      QStringLiteral("ro_store_handoff"); // "nvidia_transaction_engine",
                                          // "ro_store_navigation1",
                                          // "ro_store_launch_only",
                                          // "roc_int_001_pending"
  bool targetFresh = true;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Non-GPU and OEM hardware device & driver inventory entry separating general
// Linux inventory from managed driver stacks (ROC-DRV-001 §6, §10).
struct SystemDeviceDriverEntry {
  QString hardwareId;
  QString busType;
  QString busAddress;
  QString hardwareClass; // "drm_pci_generic", "arm64_platform", "network_wifi",
                         // "network_ethernet", "bluetooth", "audio",
                         // "storage_nvme", "storage_sata", "usb_controller",
                         // "oem_platform", "virtual_device"
  QString vendor;
  QString vendorId;
  QString deviceId;
  QString model;
  QString subsystemName;
  QString activeDriver;
  QString kernelModule;
  QString driverVersion;

  // "managed_transaction", "package_guidance", "read_only_inventory"
  QString managementTier = QStringLiteral("read_only_inventory");
  QString firmwareStatus = QStringLiteral("unknown");
  QString firmwareRequirement;

  // OEM-specific orthogonal fields (§10)
  QString oemBrand;
  QString oemModel;
  QStringList requiredModules;
  QString packageOrToolRequirement;
  QString controlCapability = QStringLiteral("read_only");

  DriverStateAssessment stateAssessment;
  QStringList notes;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Bounded transaction & handoff history record (§18, §20).
struct DriverOperationHistoryEntry {
  QString id;
  qint64 timestampUtcMs = 0;
  QString operation;
  QString target;
  QString stage;
  QString status; // "completed", "reboot_required", "failed",
                  // "partial_failure", "canceled", "authorization_denied",
                  // "handoff_opened", "handoff_launched", "handoff_failed"
  QString errorCategory;
  QString summary;
  bool rebootRequired = false;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Common multi-vendor GPU driver information model (ROC-DRV-001).
struct UniversalGpuDriverInfo {
  QString hardwareId;
  QString pciSlot;
  QString drmCard;
  QString vendor;
  QString vendorId;
  QString deviceId;
  QString model;
  QString gpuClass = QStringLiteral(
      "unknown"); // "integrated", "discrete", "virtual", "unknown"
  QString driverModel = QStringLiteral(
      "unknown"); // "nvidia_out_of_tree", "amd_in_tree_mesa",
                  // "intel_in_tree_mesa", "generic_drm", "unknown"
  QString managementTier = QStringLiteral("read_only_inventory");

  QString kernelDriver;
  QString kernelModule;
  bool kernelModuleAvailable = false;
  bool kernelModuleLoaded = false;
  bool kernelModuleVerified = false;
  bool driverBoundToDevice = false;
  QString kernelModuleType; // NVIDIA: "proprietary"/"open"/"nouveau"; AMD:
                            // "amdgpu"/"radeon"; Intel: "i915"/"xe"

  QString driverVersion;
  bool driverVersionVerified = false;
  QString graphicsStackVersion;
  QString firmwareStatus = QStringLiteral(
      "unknown"); // "present", "missing", "unverified", "unknown"
  QString firmwareDetails;

  QString distroCompatibility = QStringLiteral("unknown");
  QString kernelCompatibility = QStringLiteral("unknown");
  QString pendingKernelPreflight = QStringLiteral("not_applicable");
  QStringList compatibilityReasons;
  QStringList compatibilityUncertainties;

  QString updateStatus = QStringLiteral(
      "unverified"); // "up_to_date", "update_available", "missing_components",
                     // "stale", "unverified", "unavailable"
  QString availableUpdateVersion;

  DriverStateAssessment stateAssessment;
  HardwareProbe::KernelModuleEvidence runningModuleEvidence;
  HardwareProbe::KernelModuleEvidence pendingModuleEvidence;
  QVariantMap computeRuntimeEvidence;

  QList<GraphicsComponentInfo> components;
  QStringList missingComponents;
  QList<DriverActionDescriptor> supportedActions;

  bool rebootRequired = false;
  bool postRebootVerificationPending = false;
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
  qint64 inventoryQueryDurationMs = 0;
  qint64 lastUpdateCheckUtcMs = 0;
  bool updateDataStale = false;
  QString updateCheckSource =
      QStringLiteral("none"); // "none", "cache", "repository"
  QString updateCheckState =
      QStringLiteral("idle"); // "idle", "ready", "partial", "stale",
                              // "unavailable", "unsupported"
  QString updateCheckError;

  QList<UniversalGpuDriverInfo> gpus;
  QList<SystemDeviceDriverEntry> deviceInventory;
  QList<DriverActionPlan> actionPlans;
  QList<DriverUpdateNotification> notifications;
  QList<RoStorePackageRecommendation> roStoreRecommendations;
  RoStoreHandoffBoundary roStoreBoundary;
  QVariantList repositories;
  HardwareCompatibilityReport compatibility;
  QVariantMap kernelMatrix;
  QVariantMap securitySigningMatrix;
  FirmwareProviderSnapshot firmware;

  bool anyUpdateAvailable = false;
  bool anyRebootRequired = false;
  bool postRebootVerificationPending = false;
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

  // Extended ROC-DRV-001 hooks (all optional; fall back to safe defaults).
  std::function<HardwareProbe::KernelInfo(bool)> queryKernelInfo;
  std::function<HardwareProbe::KernelModuleEvidence(
      const QString &moduleName, const QString &kernelRelease,
      const QString &secureBootState)>
      queryModuleEvidence;
  std::function<QList<HardwareProbe::SystemDeviceDriverRecord>(bool)>
      querySystemDevices;
  std::function<FirmwareProviderSnapshot(bool)> queryFirmware;
  std::function<QVariantMap()> queryOemSummary;
  std::function<QVariantMap()> queryAiRuntimeSummary;
};

// Universal multi-vendor driver & firmware management center exposed to QML and
// CLI. Reuses existing NvidiaDetector, NvidiaInstaller, NvidiaUpdater,
// DriverTransactionManager, HardwareProbe, FirmwareProvider, OemCenter,
// AiRuntimeCenter, and DnfManager.
class DriverCenter : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantList gpus READ gpus NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantList deviceInventory READ deviceInventory NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList actionPlans READ actionPlans NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList transactionHistory READ transactionHistory NOTIFY
                 historyChanged)
  Q_PROPERTY(
      QVariantList notifications READ notifications NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList roStoreRecommendations READ roStoreRecommendations
                 NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap roStoreBoundary READ roStoreBoundary NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap compatibility READ compatibility NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantMap kernelMatrix READ kernelMatrix NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantMap securitySigningMatrix READ securitySigningMatrix NOTIFY
                 snapshotChanged)
  Q_PROPERTY(QVariantMap firmware READ firmware NOTIFY snapshotChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(bool firmwareBusy READ firmwareBusy NOTIFY firmwareBusyChanged)
  Q_PROPERTY(
      bool anyUpdateAvailable READ anyUpdateAvailable NOTIFY snapshotChanged)
  Q_PROPERTY(
      bool anyRebootRequired READ anyRebootRequired NOTIFY snapshotChanged)
  Q_PROPERTY(bool postRebootVerificationPending READ
                 postRebootVerificationPending NOTIFY snapshotChanged)
  Q_PROPERTY(bool updateDataStale READ updateDataStale NOTIFY snapshotChanged)
  Q_PROPERTY(QString rebootReason READ rebootReason NOTIFY snapshotChanged)
  Q_PROPERTY(QString lastUpdateCheckDisplay READ lastUpdateCheckDisplay NOTIFY
                 snapshotChanged)
  Q_PROPERTY(
      QString updateCheckSource READ updateCheckSource NOTIFY snapshotChanged)
  Q_PROPERTY(
      QString updateCheckState READ updateCheckState NOTIFY snapshotChanged)
  Q_PROPERTY(
      QString updateCheckError READ updateCheckError NOTIFY snapshotChanged)
  Q_PROPERTY(qint64 inventoryQueryDurationMs READ inventoryQueryDurationMs
                 NOTIFY snapshotChanged)
  Q_PROPERTY(int gpuCount READ gpuCount NOTIFY snapshotChanged)
  Q_PROPERTY(
      int deviceInventoryCount READ deviceInventoryCount NOTIFY snapshotChanged)
  Q_PROPERTY(
      int notificationCount READ notificationCount NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList repositories READ repositories NOTIFY snapshotChanged)

public:
  static constexpr int kMaxOperationHistory = 32;

  explicit DriverCenter(QObject *parent = nullptr,
                        RoStoreClient store = RoStoreClient::system());

  void attachNvidiaBackends(NvidiaDetector *detector,
                            NvidiaInstaller *installer, NvidiaUpdater *updater);
  void attachEcosystemBackends(OemCenter *oemCenter,
                               AiRuntimeCenter *aiRuntimeCenter);
  void setProbeHooks(const DriverProbeHooks &hooks);
  void setUpdateCacheTtlMs(qint64 ttlMs);
  qint64 updateCacheTtlMs() const { return m_updateCacheTtlMs; }
  void setFirmwareCacheTtlMs(qint64 ttlMs);

  QVariantList gpus() const;
  QVariantList deviceInventory() const;
  QVariantList actionPlans() const;
  QVariantList transactionHistory() const;
  QVariantList notifications() const;
  QVariantList roStoreRecommendations() const;
  QVariantMap roStoreBoundary() const;
  QVariantMap compatibility() const;
  QVariantMap kernelMatrix() const { return m_snapshot.kernelMatrix; }
  QVariantMap securitySigningMatrix() const {
    return m_snapshot.securitySigningMatrix;
  }
  QVariantMap firmware() const { return m_snapshot.firmware.toVariantMap(); }
  bool busy() const { return m_busy; }
  bool firmwareBusy() const { return m_firmwareBusy; }
  bool anyUpdateAvailable() const { return m_snapshot.anyUpdateAvailable; }
  bool anyRebootRequired() const { return m_snapshot.anyRebootRequired; }
  bool postRebootVerificationPending() const {
    return m_snapshot.postRebootVerificationPending;
  }
  bool updateDataStale() const { return m_snapshot.updateDataStale; }
  QString rebootReason() const { return m_snapshot.rebootReason; }
  QString lastUpdateCheckDisplay() const;
  QString updateCheckSource() const { return m_snapshot.updateCheckSource; }
  QString updateCheckState() const { return m_snapshot.updateCheckState; }
  QString updateCheckError() const { return m_snapshot.updateCheckError; }
  qint64 inventoryQueryDurationMs() const {
    return m_snapshot.inventoryQueryDurationMs;
  }
  int gpuCount() const { return static_cast<int>(m_snapshot.gpus.size()); }
  int deviceInventoryCount() const {
    return static_cast<int>(m_snapshot.deviceInventory.size());
  }
  int notificationCount() const {
    return static_cast<int>(m_snapshot.notifications.size());
  }
  QVariantList repositories() const { return m_snapshot.repositories; }

  DriverCenterSnapshot snapshot() const { return m_snapshot; }
  QJsonObject snapshotJson() const { return m_snapshot.toJson(); }

  // Synchronous evaluation helper (used by CLI, background worker, and tests).
  DriverCenterSnapshot evaluateSnapshot(bool checkUpdates, bool refreshMetadata,
                                        bool forceHardwareRefresh = false);

  // Asynchronous refresh / update check / firmware query safe for QML/GUI.
  Q_INVOKABLE void refreshInventory(bool forceRefresh = false);
  Q_INVOKABLE void checkForUpdates(bool forceRefresh = false);
  Q_INVOKABLE void refreshFirmware(bool forceRefresh = true);

  // Verify that a captured hardware target still matches the live bus identity
  // (detects PCI BDF / vendor / device / DRM card changes before operations).
  Q_INVOKABLE QVariantMap
  verifyHardwareTargetFreshness(const QString &hardwareId) const;

  // Narrow RO Store boundary probe (always honest; never fakes IPC).
  static RoStoreHandoffBoundary evaluateRoStoreBoundary();
  Q_INVOKABLE QVariantMap requestRoStorePackageHandoff(const QString &packageId,
                                                       bool confirmed,
                                                       bool background = false);

  void recordOperationHistory(const DriverOperationHistoryEntry &entry);

signals:
  void roStoreHandoffFinished(const QVariantMap &result);
  void snapshotChanged();
  void historyChanged();
  void busyChanged();
  void firmwareBusyChanged();
  void newUpdateNotifications(const QVariantList &notifications);
  void updateCheckCompleted(bool success, const QString &summary);
  void firmwareRefreshCompleted(bool available, const QString &status);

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
    bool transactionPartialState = false;
    QString transactionOperation;
    QString transactionPhase;
    QString transactionFailedStage;
    QString transactionErrorCategory;
    QString transactionErrorMessage;
    QString transactionMessage;
    QVariantList transactionPreflight;
  };

  NvidiaStateSnapshot captureNvidiaState() const;
  QVariantMap captureOemSummary() const;
  QVariantMap captureAiSummary() const;
  void syncTransactionHistoryFromManager();

  static DriverCenterSnapshot
  buildSnapshot(const DriverProbeHooks &hooks,
                const NvidiaStateSnapshot &nvState,
                const QVariantMap &oemSummary, const QVariantMap &aiSummary,
                const FirmwareProviderSnapshot &firmwareSnap,
                const QVariantMap &updateCandidates, qint64 lastUpdateCheckMs,
                const QString &updateSource, const QString &updateState,
                const QString &updateError, bool forceHardwareRefresh,
                const RoStoreClient &store, qint64 updateTtlMs);
  void applySnapshot(const DriverCenterSnapshot &nextSnapshot);
  void setBusy(bool busy);
  void setFirmwareBusy(bool busy);

  NvidiaDetector *m_nvidiaDetector = nullptr;
  NvidiaInstaller *m_nvidiaInstaller = nullptr;
  NvidiaUpdater *m_nvidiaUpdater = nullptr;
  OemCenter *m_oemCenter = nullptr;
  AiRuntimeCenter *m_aiRuntimeCenter = nullptr;
  std::shared_ptr<FirmwareProvider> m_firmwareProvider =
      std::make_shared<FirmwareProvider>();
  DriverProbeHooks m_hooks;
  const RoStoreClient m_store;
  qint64 m_updateCacheTtlMs = 5 * 60 * 1000; // 5 minutes
  qint64 m_lastUpdateQueryUtcMs = 0;
  QVariantMap m_cachedUpdateCandidates;
  QString m_cachedUpdateSource = QStringLiteral("none");
  QString m_cachedUpdateState = QStringLiteral("idle");
  QString m_cachedUpdateError;
  QSet<QString> m_emittedNotificationFingerprints;
  QList<DriverOperationHistoryEntry> m_history;
  QString m_lastRecordedTxFingerprint;
  DriverCenterSnapshot m_snapshot;
  bool m_busy = false;
  bool m_firmwareBusy = false;
};

} // namespace RoControl
