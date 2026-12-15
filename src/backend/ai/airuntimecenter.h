#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>

#include <functional>

#include "ai/modelcompatibility.h"
#include "ai/sentinelclient.h"
#include "store/rostoreclient.h"
#include "system/hardwareprobe.h"

class CpuMonitor;
class GpuMonitor;
class RamMonitor;

namespace RoControl {

class DriverCenter;
class EcosystemCenter;

struct AiCpuCapability {
  QString architecture = QStringLiteral("unknown");
  QString modelName;
  int physicalCores = 0;
  int logicalThreads = 0;
  QStringList instructionSets;
  bool isaVerified = false;
  QString dataSource = QStringLiteral("unknown");
  qint64 measuredAtUtcMs = 0;
  bool measurementValid = false;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct AiMemoryCapability {
  qint64 totalRamMiB = 0;
  qint64 availableRamMiB = 0;
  qint64 usedRamMiB = 0;
  bool valid = false;
  QString dataSource = QStringLiteral("unknown");
  qint64 measuredAtUtcMs = 0;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct AiGpuCapability {
  QString hardwareId;
  QString vendor;
  QString vendorId;
  QString deviceId;
  QString model;
  QString gpuClass = QStringLiteral("unknown");
  QString architecture = QStringLiteral("unknown");
  bool architectureVerified = false;
  QString computeCapability;
  QString memoryKind =
      QStringLiteral("unknown"); // "dedicated", "shared", "mixed", "unknown"
  qint64 dedicatedVramTotalMiB = 0;
  qint64 dedicatedVramAvailableMiB = 0;
  bool dedicatedVramAvailableKnown = false;
  bool dedicatedVramKnown = false;
  qint64 sharedMemoryLimitMiB = 0;
  QString driver;
  QString driverVersion;
  QString kernelModule;
  bool kernelModuleLoaded = false;
  QString runtimePowerStatus = QStringLiteral("unknown");
  QStringList computeCapabilities;
  QStringList runtimeCompatibilityEvidence;
  QStringList uncertainties;
  qint64 measuredAtUtcMs = 0;
  bool measurementValid = false;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct AiRuntimeStatus {
  QString id; // "cuda", "rocm", "intel_level_zero", "intel_oneapi",
              // "intel_opencl", "intel_openvino", "vulkan_compute",
              // "cpu_fallback"
  QString name;
  QString vendor;
  QString category = QStringLiteral("gpu_compute"); // "gpu_compute",
                                                    // "cpu_compute"
  // Canonical runtime states (ROC-AI-001):
  // "not_detected", "installed", "dependencies_missing", "permission_required",
  // "hardware_unsupported", "compatibility_unknown", "available",
  // "verified_ready", "error"
  QString status = QStringLiteral("not_detected");

  // Orthogonal dimensions kept strictly separate:
  QString installationState =
      QStringLiteral("not_installed"); // "not_installed", "partial",
                                       // "installed", "unknown"
  QString hardwareEligibility =
      QStringLiteral("no_matching_hardware"); // "supported", "partial",
                                              // "unsupported",
                                              // "no_matching_hardware",
                                              // "unknown"
  QString userAccessState =
      QStringLiteral("not_applicable"); // "accessible", "permission_required",
                                        // "not_applicable", "unknown"
  QString runtimeAvailability =
      QStringLiteral("unavailable"); // "verified_ready", "available",
                                     // "unavailable", "unknown"
  // Strictly orthogonal from hardware detection and runtime CLI availability:
  // "not_verified", "sentinel_reported", "verified"
  QString inferenceVerification = QStringLiteral("not_verified");
  QString sentinelCompatibility =
      QStringLiteral("unknown"); // "indirect_via_engine", "supported_fallback",
                                 // "unsupported_by_sentinel", "unknown"
  QString sentinelCompatibilityReason;
  QStringList sentinelEngines;

  QString version;
  QString driverApiVersion;
  QString toolkitVersion;
  bool driverApiAvailable = false;
  bool runtimeLibraryAvailable = false;
  bool toolkitInstalled = false;

  QStringList matchingGpuIds;
  QStringList detectedComponents;
  QStringList missingComponents;
  QStringList reasons;
  QStringList evidence;
  QStringList uncertainties;
  QString verificationSource = QStringLiteral("unknown");
  qint64 verifiedAtUtcMs = 0;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct AiPackageRecommendation {
  QString runtimeId;
  QString runtimeCategory;
  QString gpuLabel;
  QStringList missingDependencies;
  RoStorePackageRecommendation package;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelIntegrationStatus {
  QString contractVersion = QStringLiteral("1.0");
  bool installed = false;
  bool daemonRunning = false;
  bool ipcSocketPresent = false;
  QString ipcSocketPath;
  QString ipcProtocolVersion = QStringLiteral("1.1");
  bool dbusServicePresent = false;
  QString version = QStringLiteral("unknown");
  QString connectionState =
      QStringLiteral("not_installed"); // "not_installed",
                                       // "installed_not_running",
                                       // "socket_present_unverified",
                                       // "contract_pending_roc_ai_002"
  QStringList supportedLocalEngines;
  QStringList detectedLocalEngines;
  QStringList missingCapabilities;
  QString notes;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct AiRuntimeSnapshot {
  int schemaVersion = 1;
  QString contractId = QStringLiteral("ro-control.ai-capabilities.v1");
  qint64 capturedAtUtcMs = 0;
  bool measurementValid = false;
  bool deepProbePerformed = false;
  QString executionEnvironment = QStringLiteral("unknown");
  QString platformDistro;
  QString platformVersion;
  bool platformFedoraFamily = false; // fedora, ro-asd or ID_LIKE=fedora
  QString architecture;

  AiCpuCapability cpu;
  AiMemoryCapability memory;
  QList<AiGpuCapability> gpus;
  bool multiGpu = false;
  bool hybridGraphics = false;
  bool vramPooled = false; // Always false: never pool distinct GPU VRAMs

  QList<AiRuntimeStatus> runtimes;
  QList<AiPackageRecommendation> recommendations;
  RoStoreHandoffBoundary roStoreBoundary;
  SentinelIntegrationStatus sentinel;
  SentinelConnectionSnapshot sentinelConnection;
  QList<ModelCompatibilityAssessment> modelCompatibilities;

  QString overallSummary;
  QStringList uncertainties;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;

  // Narrow, versioned, read-only data contract prepared for ROC-AI-002.
  // Contains no user credentials, model tokens, shell hooks, or write actions.
  QJsonObject toSentinelContractJson() const;
};

// Raw probe data structures used by injectable hooks for deterministic tests.
struct NvidiaCudaProbeData {
  bool nvidiaSmiAvailable = false;
  bool nvidiaSmiQueried = false;
  bool nvidiaSmiSkippedSuspended = false;
  bool nvidiaSmiSucceeded = false;
  QString driverVersion;
  QString reportedCudaDriverApiVersion;
  QHash<QString, QString> computeCapByPci;  // normalized PCI -> "8.9"
  QHash<QString, qint64> vramTotalMiBByPci; // normalized PCI -> MiB
  QHash<QString, qint64> vramFreeMiBByPci;  // normalized PCI -> MiB
  bool libCudaPresent = false;
  bool libCudaRtPresent = false;
  bool nvccPresent = false;
  QString nvccVersion;
  bool nvidiaCtlPresent = false;
  bool nvidiaCtlAccessible = false;
  bool nvidiaUvmPresent = false;
  bool nvidiaUvmAccessible = false;
  QString errorMessage;
};

struct AmdRocmProbeData {
  bool kfdDevicePresent = false;
  bool kfdDeviceAccessible = false;
  bool renderNodePresent = false;
  bool renderNodeAccessible = false;
  QHash<QString, QString>
      kfdArchByPci; // normalized PCI or "default" -> "gfx1100"
  QHash<QString, qint64> vramTotalMiBByPci;
  QHash<QString, qint64> vramUsedMiBByPci;
  bool libAmdHipPresent = false;
  bool libHsaRuntimePresent = false;
  bool rocminfoPresent = false;
  bool rocmSmiPresent = false;
  bool amdSmiPresent = false;
  bool rocminfoQueried = false;
  bool rocminfoSucceeded = false;
  bool rocminfoSkippedSuspended = false;
  QStringList rocminfoGpuAgents; // e.g. "gfx1100"
  QString rocmVersion;
  QString errorMessage;
};

struct IntelAiProbeData {
  bool levelZeroLoaderPresent = false;
  bool levelZeroIntelDriverPresent = false;
  bool oneApiSyclPresent = false;
  bool oneApiRootPresent = false;
  bool openClLoaderPresent = false;
  bool openClIntelIcdPresent = false;
  bool openVinoLibPresent = false;
  bool renderNodePresent = false;
  bool renderNodeAccessible = false;
  QString levelZeroVersion;
  QString openVinoVersion;
  QString errorMessage;
};

struct VulkanComputeProbeData {
  bool loaderPresent = false;
  QStringList icdManifests;
  bool vulkaninfoPresent = false;
  bool vulkaninfoQueried = false;
  bool vulkaninfoSucceeded = false;
  bool vulkaninfoSkippedSuspended = false;
  QStringList physicalDevices;
  QStringList hardwareComputeDevices; // non-CPU/non-llvmpipe devices
  QString apiVersion;
  QString errorMessage;
};

struct AiRuntimeProbeHooks {
  std::function<HardwareProbe::SystemPlatformInfo(bool)> queryPlatform;
  std::function<QList<HardwareProbe::GpuHardwareIdentity>(bool)> queryGpus;
  std::function<AiCpuCapability()> queryCpu;
  std::function<AiMemoryCapability()> queryMemory;
  std::function<NvidiaCudaProbeData(
      const QList<HardwareProbe::GpuHardwareIdentity> &, bool deepProbe)>
      probeCuda;
  std::function<AmdRocmProbeData(
      const QList<HardwareProbe::GpuHardwareIdentity> &, bool deepProbe)>
      probeRocm;
  std::function<IntelAiProbeData(
      const QList<HardwareProbe::GpuHardwareIdentity> &, bool deepProbe)>
      probeIntel;
  std::function<VulkanComputeProbeData(
      const QList<HardwareProbe::GpuHardwareIdentity> &, bool deepProbe)>
      probeVulkan;
  std::function<HardwareProbe::RpmPackageSnapshot(const QStringList &, bool)>
      queryRpm;
  std::function<SentinelIntegrationStatus()> detectSentinel;
  std::function<SentinelConnectionSnapshot()> probeSentinelConnection;
  std::function<qint64()> nowUtcMs;
};

class AiRuntimeCenter : public QObject {
  Q_OBJECT

  Q_PROPERTY(
      QVariantMap cpuCapability READ cpuCapability NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap memoryCapability READ memoryCapability NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList gpus READ gpus NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList runtimes READ runtimes NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantList recommendations READ recommendations NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap roStoreBoundary READ roStoreBoundary NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantMap sentinel READ sentinel NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantMap sentinelConnection READ sentinelConnection NOTIFY
                 snapshotChanged)
  Q_PROPERTY(QVariantList localModels READ localModels NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList modelCompatibilities READ modelCompatibilities NOTIFY
                 snapshotChanged)
  Q_PROPERTY(QVariantMap activeRuntimeStatus READ activeRuntimeStatus NOTIFY
                 snapshotChanged)
  Q_PROPERTY(QVariantMap sentinelPermissions READ sentinelPermissions NOTIFY
                 snapshotChanged)
  Q_PROPERTY(
      QVariantMap sentinelBoundary READ sentinelBoundary NOTIFY snapshotChanged)
  Q_PROPERTY(QString overallSummary READ overallSummary NOTIFY snapshotChanged)
  Q_PROPERTY(bool multiGpu READ multiGpu NOTIFY snapshotChanged)
  Q_PROPERTY(bool hybridGraphics READ hybridGraphics NOTIFY snapshotChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(bool sentinelSelectionBusy READ sentinelSelectionBusy NOTIFY
                 sentinelSelectionBusyChanged)
  Q_PROPERTY(
      bool deepProbePerformed READ deepProbePerformed NOTIFY snapshotChanged)
  Q_PROPERTY(QString lastVerifiedDisplay READ lastVerifiedDisplay NOTIFY
                 snapshotChanged)

public:
  static constexpr qint64 kDefaultCacheTtlMs = 30000;

  explicit AiRuntimeCenter(QObject *parent = nullptr,
                           RoStoreClient store = RoStoreClient::system());

  void attachMonitors(CpuMonitor *cpuMonitor, GpuMonitor *gpuMonitor,
                      RamMonitor *ramMonitor,
                      DriverCenter *driverCenter = nullptr,
                      EcosystemCenter *ecosystemCenter = nullptr);
  void setProbeHooks(const AiRuntimeProbeHooks &hooks);
  void setSentinelClientHooks(const SentinelClientHooks &hooks);
  void setCacheTtlMs(qint64 ttlMs);

  QVariantMap cpuCapability() const;
  QVariantMap memoryCapability() const;
  QVariantList gpus() const;
  QVariantList runtimes() const;
  QVariantList recommendations() const;
  QVariantMap roStoreBoundary() const;
  QVariantMap sentinel() const;
  QVariantMap sentinelConnection() const;
  QVariantList localModels() const;
  QVariantList modelCompatibilities() const;
  QVariantMap activeRuntimeStatus() const;
  QVariantMap sentinelPermissions() const;
  QVariantMap sentinelBoundary() const;
  QString overallSummary() const;
  bool multiGpu() const { return m_snapshot.multiGpu; }
  bool hybridGraphics() const { return m_snapshot.hybridGraphics; }
  bool busy() const { return m_busy; }
  bool deepProbePerformed() const { return m_snapshot.deepProbePerformed; }
  QString lastVerifiedDisplay() const;

  AiRuntimeSnapshot snapshot() const { return m_snapshot; }
  QJsonObject snapshotJson() const { return m_snapshot.toJson(); }
  QJsonObject sentinelContractJson() const {
    return m_snapshot.toSentinelContractJson();
  }

  // Synchronous evaluation (safe for CLI, background thread, and unit tests).
  // Respects TTL cache unless forceRefresh or an unperformed deepProbe is
  // requested.
  AiRuntimeSnapshot evaluateSnapshot(bool forceRefresh = false,
                                     bool deepProbe = false) const;

  // Asynchronous, coalesced refresh safe for QML/GUI (never blocks main loop).
  Q_INVOKABLE void refreshAsync(bool forceRefresh = false,
                                bool deepProbe = false);

  // Safe, user-confirmed Ro-Store handoff for verified AI package
  // recommendations (preserves launch_app_only fallback).
  Q_INVOKABLE QVariantMap requestPackageHandoff(const QString &packageId,
                                                bool confirmed,
                                                bool background = false);

  // Explicit user-confirmed Sentinel model management and app-launch actions.
  Q_INVOKABLE QVariantMap selectSentinelModel(const QString &providerId,
                                              const QString &modelId,
                                              bool confirmed);
  Q_INVOKABLE void selectSentinelModelAsync(const QString &providerId,
                                            const QString &modelId,
                                            bool confirmed);
  bool sentinelSelectionBusy() const { return m_sentinelSelectionBusy; }
  Q_INVOKABLE QVariantMap pullSentinelModel(const QString &modelId,
                                            bool confirmed);
  Q_INVOKABLE QVariantMap cancelSentinelModelOperation(bool confirmed);
  Q_INVOKABLE QVariantMap removeSentinelModel(const QString &modelId,
                                              bool confirmed);
  Q_INVOKABLE QVariantMap launchSentinelApp(bool confirmed) const;

  // Built-in read-only Linux probe helpers (also useful for tests).
  static AiCpuCapability probeLocalCpu();
  static AiMemoryCapability probeLocalMemory(const RamMonitor *ram = nullptr);
  static SentinelIntegrationStatus detectLocalSentinelIntegration();
  static QStringList parseCpuInstructionSets(const QString &cpuinfoText,
                                             const QString &architecture);
  static QString parseAmdGfxTargetVersion(quint32 gfxTargetVersion);

signals:
  void roStoreHandoffFinished(const QVariantMap &result);
  void snapshotChanged();
  void busyChanged();
  void sentinelSelectionBusyChanged();
  void sentinelSelectionFinished(const QVariantMap &result);

private:
  AiRuntimeSnapshot evaluateUncached(bool forceRefresh, bool deepProbe) const;

  CpuMonitor *m_cpuMonitor = nullptr;
  GpuMonitor *m_gpuMonitor = nullptr;
  RamMonitor *m_ramMonitor = nullptr;
  DriverCenter *m_driverCenter = nullptr;
  EcosystemCenter *m_ecosystemCenter = nullptr;
  RoStoreClient m_store;
  SentinelClient m_sentinelClient;
  SentinelClientHooks m_sentinelClientHooks;
  AiRuntimeProbeHooks m_hooks;
  mutable AiRuntimeSnapshot m_snapshot;
  qint64 m_cacheTtlMs = kDefaultCacheTtlMs;
  bool m_busy = false;
  bool m_sentinelSelectionBusy = false;
  bool m_pendingForceRefresh = false;
  bool m_pendingDeepProbe = false;
};

} // namespace RoControl
