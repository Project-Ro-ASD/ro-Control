#include "drivercenter.h"

#include "drivers/rpmversion.h"
#include "nvidia/detector.h"
#include "nvidia/drivertransaction.h"
#include "nvidia/installer.h"
#include "nvidia/updater.h"
#include "store/repometadata.h"
#include "system/dnfmanager.h"

#include <QFutureWatcher>
#include <QLocale>
#include <QMetaObject>
#include <QPointer>
#include <QtConcurrent>

namespace RoControl {

namespace {

DriverProbeHooks defaultProbeHooks() {
  DriverProbeHooks hooks;
  hooks.queryGpus = [](bool forceRefresh) {
    return HardwareProbe::queryAllGpuIdentities(forceRefresh);
  };
  hooks.queryRpm = [](const QStringList &pkgs, bool forceRefresh) {
    return HardwareProbe::queryRpmPackages(pkgs, forceRefresh);
  };
  hooks.isModuleLoaded = [](const QString &moduleName) {
    return HardwareProbe::isKernelModuleLoaded(moduleName);
  };
  hooks.queryModuleVersion = [](const QString &moduleName, bool forceRefresh) {
    return HardwareProbe::queryModuleVersion(moduleName, forceRefresh);
  };
  hooks.querySecureBoot = []() {
    return HardwareProbe::querySecureBootState();
  };
  hooks.queryPlatform = [](bool forceRefresh) {
    return HardwareProbe::queryPlatformInfo(forceRefresh);
  };
  hooks.queryKernelProbe = [](bool forceRefresh) {
    return HardwareProbe::queryKernelCompatibilityProbe(forceRefresh);
  };
  hooks.queryUpdateCandidates = [](bool refreshMetadata) {
    return DnfManager::updateCandidates(refreshMetadata);
  };
  hooks.nowUtcMs = []() { return QDateTime::currentMSecsSinceEpoch(); };
  return hooks;
}

DriverProbeHooks mergeHooks(const DriverProbeHooks &custom) {
  DriverProbeHooks merged = defaultProbeHooks();
  if (custom.queryGpus)
    merged.queryGpus = custom.queryGpus;
  if (custom.queryRpm)
    merged.queryRpm = custom.queryRpm;
  if (custom.isModuleLoaded)
    merged.isModuleLoaded = custom.isModuleLoaded;
  if (custom.queryModuleVersion)
    merged.queryModuleVersion = custom.queryModuleVersion;
  if (custom.querySecureBoot)
    merged.querySecureBoot = custom.querySecureBoot;
  if (custom.queryPlatform)
    merged.queryPlatform = custom.queryPlatform;
  if (custom.queryKernelProbe)
    merged.queryKernelProbe = custom.queryKernelProbe;
  if (custom.queryUpdateCandidates)
    merged.queryUpdateCandidates = custom.queryUpdateCandidates;
  if (custom.nowUtcMs)
    merged.nowUtcMs = custom.nowUtcMs;
  return merged;
}

bool isNvidiaGpu(const HardwareProbe::GpuHardwareIdentity &gpu) {
  return gpu.vendor.compare(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ==
             0 ||
         gpu.vendorId.compare(QStringLiteral("0x10de"), Qt::CaseInsensitive) ==
             0;
}

bool isAmdGpu(const HardwareProbe::GpuHardwareIdentity &gpu) {
  return gpu.vendor.compare(QStringLiteral("AMD"), Qt::CaseInsensitive) == 0 ||
         gpu.vendorId.compare(QStringLiteral("0x1002"), Qt::CaseInsensitive) ==
             0;
}

bool isIntelGpu(const HardwareProbe::GpuHardwareIdentity &gpu) {
  return gpu.vendor.compare(QStringLiteral("Intel"), Qt::CaseInsensitive) ==
             0 ||
         gpu.vendorId.compare(QStringLiteral("0x8086"), Qt::CaseInsensitive) ==
             0;
}

QHash<QString, QVariantMap>
extractCandidates(const QVariantMap &updateCandidates,
                  const QString &hostArch) {
  QHash<QString, QVariantMap> candidates;
  const auto packages =
      updateCandidates.value(QStringLiteral("packages")).toList();
  for (const auto &entry : packages) {
    const auto pkg = entry.toMap();
    const auto name = pkg.value(QStringLiteral("name")).toString();
    const auto version = pkg.value(QStringLiteral("version")).toString();
    const auto arch = pkg.value(QStringLiteral("architecture")).toString();
    if (!RoStoreClient::validPackageId(name) || version.isEmpty() ||
        (!arch.isEmpty() && arch != hostArch &&
         arch != QStringLiteral("noarch")))
      continue;
    const auto previous = candidates.value(name);
    const auto previousVersion =
        previous.value(QStringLiteral("version")).toString();
    if (previousVersion.isEmpty() ||
        RpmVersion::isNewer(version, previousVersion) ||
        (version == previousVersion &&
         previous.value(QStringLiteral("architecture")).toString().isEmpty() &&
         !arch.isEmpty()))
      candidates.insert(name, pkg);
  }
  return candidates;
}

GraphicsComponentInfo
buildPackageComponent(const QString &id, const QString &category,
                      const QString &packageName,
                      const HardwareProbe::RpmPackageSnapshot &rpmSnap,
                      const QHash<QString, QVariantMap> &candidateVersions,
                      bool required, const QString &missingReason) {
  GraphicsComponentInfo comp;
  comp.id = id;
  comp.category = category;
  comp.packageName = packageName;

  if (!rpmSnap.rpmAvailable) {
    comp.installed = false;
    comp.status = QStringLiteral("unverified");
    comp.reason = QStringLiteral(
        "RPM database is unavailable; package state unverified.");
    return comp;
  }

  comp.installed = rpmSnap.installedPackages.contains(packageName);
  comp.installedVersion = rpmSnap.installedVersions.value(packageName);

  const QString candidate = candidateVersions.value(packageName)
                                .value(QStringLiteral("version"))
                                .toString();
  if (!candidate.isEmpty()) {
    comp.availableVersion = candidate;
  }

  if (!comp.installed) {
    comp.status =
        required ? QStringLiteral("missing") : QStringLiteral("not_applicable");
    comp.reason = missingReason;
    return comp;
  }

  if (!comp.availableVersion.isEmpty() && !comp.installedVersion.isEmpty() &&
      RpmVersion::isNewer(comp.availableVersion, comp.installedVersion)) {
    comp.updateAvailable = true;
    comp.status = QStringLiteral("update_available");
    comp.reason =
        QStringLiteral("Newer RPM version %1 available (installed: %2).")
            .arg(comp.availableVersion, comp.installedVersion);
  } else {
    comp.status = QStringLiteral("installed");
  }
  return comp;
}

QString mapComponentCategoryToRoStore(const QString &compCategory) {
  if (compCategory == QStringLiteral("nvidia_driver") ||
      compCategory == QStringLiteral("kernel_driver")) {
    return QStringLiteral("driver");
  }
  if (compCategory == QStringLiteral("mesa") ||
      compCategory == QStringLiteral("wayland")) {
    return QStringLiteral("mesa");
  }
  if (compCategory == QStringLiteral("vulkan")) {
    return QStringLiteral("vulkan");
  }
  if (compCategory == QStringLiteral("firmware")) {
    return QStringLiteral("firmware");
  }
  if (compCategory == QStringLiteral("kernel_devel")) {
    return QStringLiteral("kernel_devel");
  }
  return QStringLiteral("driver");
}

QString notificationFingerprint(const DriverUpdateNotification &n) {
  return QStringLiteral("%1|%2|%3|%4")
      .arg(n.packageName, n.status, n.installedVersion, n.availableVersion);
}

QStringList trackedPackagesForAllVendors() {
  return {
      // NVIDIA stack
      QStringLiteral("akmod-nvidia"),
      QStringLiteral("akmod-nvidia-open"),
      QStringLiteral("xorg-x11-drv-nvidia"),
      QStringLiteral("xorg-x11-drv-nvidia-libs"),
      QStringLiteral("egl-wayland"),
      // Shared Mesa & Vulkan stack (AMD / Intel / Wayland)
      QStringLiteral("mesa-dri-drivers"),
      QStringLiteral("mesa-vulkan-drivers"),
      QStringLiteral("mesa-va-drivers"),
      QStringLiteral("mesa-libGL"),
      QStringLiteral("mesa-libEGL"),
      QStringLiteral("vulkan-loader"),
      // Firmware & kernel headers
      QStringLiteral("linux-firmware"),
      QStringLiteral("amd-gpu-firmware"),
      QStringLiteral("intel-gpu-firmware"),
      QStringLiteral("kernel-devel"),
  };
}

} // namespace

// ─── JSON / QVariantMap Serialization ────────────────────────────────────────

QJsonObject DriverActionDescriptor::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("label"), label},
      {QStringLiteral("category"), category},
      {QStringLiteral("supported"), supported},
      {QStringLiteral("requiresPrivileges"), requiresPrivileges},
      {QStringLiteral("requiresConfirmation"), requiresConfirmation},
      {QStringLiteral("unsupportedReason"), unsupportedReason},
  };
}

QVariantMap DriverActionDescriptor::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject GraphicsComponentInfo::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("category"), category},
      {QStringLiteral("packageName"), packageName},
      {QStringLiteral("installed"), installed},
      {QStringLiteral("installedVersion"), installedVersion},
      {QStringLiteral("availableVersion"), availableVersion},
      {QStringLiteral("updateAvailable"), updateAvailable},
      {QStringLiteral("status"), status},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap GraphicsComponentInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject DriverUpdateNotification::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("packageName"), packageName},
      {QStringLiteral("category"), category},
      {QStringLiteral("installedVersion"), installedVersion},
      {QStringLiteral("availableVersion"), availableVersion},
      {QStringLiteral("status"), status},
      {QStringLiteral("summary"), summary},
      {QStringLiteral("guidance"), guidance},
      {QStringLiteral("requiresUserConfirmation"), requiresUserConfirmation},
      {QStringLiteral("fingerprint"), fingerprint},
  };
}

QVariantMap DriverUpdateNotification::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject UniversalGpuDriverInfo::toJson() const {
  QJsonArray compArr;
  for (const auto &c : components) {
    compArr.append(c.toJson());
  }
  QJsonArray actionArr;
  for (const auto &a : supportedActions) {
    actionArr.append(a.toJson());
  }

  return QJsonObject{
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("pciSlot"), pciSlot},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("model"), model},
      {QStringLiteral("gpuClass"), gpuClass},
      {QStringLiteral("driverModel"), driverModel},
      {QStringLiteral("kernelDriver"), kernelDriver},
      {QStringLiteral("kernelModule"), kernelModule},
      {QStringLiteral("kernelModuleLoaded"), kernelModuleLoaded},
      {QStringLiteral("kernelModuleVerified"), kernelModuleVerified},
      {QStringLiteral("kernelModuleType"), kernelModuleType},
      {QStringLiteral("driverVersion"), driverVersion},
      {QStringLiteral("graphicsStackVersion"), graphicsStackVersion},
      {QStringLiteral("firmwareStatus"), firmwareStatus},
      {QStringLiteral("firmwareDetails"), firmwareDetails},
      {QStringLiteral("distroCompatibility"), distroCompatibility},
      {QStringLiteral("kernelCompatibility"), kernelCompatibility},
      {QStringLiteral("compatibilityReasons"),
       QJsonArray::fromStringList(compatibilityReasons)},
      {QStringLiteral("compatibilityUncertainties"),
       QJsonArray::fromStringList(compatibilityUncertainties)},
      {QStringLiteral("updateStatus"), updateStatus},
      {QStringLiteral("availableUpdateVersion"), availableUpdateVersion},
      {QStringLiteral("components"), compArr},
      {QStringLiteral("missingComponents"),
       QJsonArray::fromStringList(missingComponents)},
      {QStringLiteral("supportedActions"), actionArr},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("rebootReason"), rebootReason},
      {QStringLiteral("providerId"), providerId},
      {QStringLiteral("providerStatus"), providerStatus},
      {QStringLiteral("errorReasons"),
       QJsonArray::fromStringList(errorReasons)},
      {QStringLiteral("unverifiedAspects"),
       QJsonArray::fromStringList(unverifiedAspects)},
      {QStringLiteral("notes"), QJsonArray::fromStringList(notes)},
      {QStringLiteral("vendorDetails"),
       QJsonObject::fromVariantMap(vendorDetails)},
  };
}

QVariantMap UniversalGpuDriverInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject DriverCenterSnapshot::toJson() const {
  QJsonArray gpuArr;
  for (const auto &g : gpus) {
    gpuArr.append(g.toJson());
  }
  QJsonArray notifArr;
  for (const auto &n : notifications) {
    notifArr.append(n.toJson());
  }
  QJsonArray recArr;
  for (const auto &r : roStoreRecommendations) {
    recArr.append(r.toJson());
  }

  return QJsonObject{
      {QStringLiteral("schemaVersion"), schemaVersion},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
      {QStringLiteral("lastUpdateCheckUtcMs"), lastUpdateCheckUtcMs},
      {QStringLiteral("updateCheckSource"), updateCheckSource},
      {QStringLiteral("updateCheckState"), updateCheckState},
      {QStringLiteral("updateCheckError"), updateCheckError},
      {QStringLiteral("gpus"), gpuArr},
      {QStringLiteral("notifications"), notifArr},
      {QStringLiteral("roStoreRecommendations"), recArr},
      {QStringLiteral("roStoreBoundary"), roStoreBoundary.toJson()},
      {QStringLiteral("repositories"),
       QJsonArray::fromVariantList(repositories)},
      {QStringLiteral("compatibility"), compatibility.toJson()},
      {QStringLiteral("anyUpdateAvailable"), anyUpdateAvailable},
      {QStringLiteral("anyRebootRequired"), anyRebootRequired},
      {QStringLiteral("rebootReason"), rebootReason},
  };
}

// ─── DriverCenter ────────────────────────────────────────────────────────────

DriverCenter::DriverCenter(QObject *parent, RoStoreClient store)
    : QObject(parent), m_store(std::move(store)) {}

void DriverCenter::attachNvidiaBackends(NvidiaDetector *detector,
                                        NvidiaInstaller *installer,
                                        NvidiaUpdater *updater) {
  m_nvidiaDetector = detector;
  m_nvidiaInstaller = installer;
  m_nvidiaUpdater = updater;
}

void DriverCenter::setProbeHooks(const DriverProbeHooks &hooks) {
  m_hooks = hooks;
}

void DriverCenter::setUpdateCacheTtlMs(qint64 ttlMs) {
  m_updateCacheTtlMs = ttlMs < 0 ? 0 : ttlMs;
}

QVariantList DriverCenter::gpus() const {
  QVariantList out;
  out.reserve(m_snapshot.gpus.size());
  for (const auto &g : m_snapshot.gpus) {
    out.append(g.toVariantMap());
  }
  return out;
}

QVariantList DriverCenter::notifications() const {
  QVariantList out;
  out.reserve(m_snapshot.notifications.size());
  for (const auto &n : m_snapshot.notifications) {
    out.append(n.toVariantMap());
  }
  return out;
}

QVariantList DriverCenter::roStoreRecommendations() const {
  QVariantList out;
  out.reserve(m_snapshot.roStoreRecommendations.size());
  for (const auto &r : m_snapshot.roStoreRecommendations) {
    out.append(r.toVariantMap());
  }
  return out;
}

QVariantMap DriverCenter::roStoreBoundary() const {
  return m_snapshot.roStoreBoundary.toVariantMap();
}

QVariantMap DriverCenter::compatibility() const {
  return m_snapshot.compatibility.toJson().toVariantMap();
}

QString DriverCenter::lastUpdateCheckDisplay() const {
  if (m_snapshot.lastUpdateCheckUtcMs <= 0) {
    return QString();
  }
  return QLocale().toString(
      QDateTime::fromMSecsSinceEpoch(m_snapshot.lastUpdateCheckUtcMs)
          .toLocalTime(),
      QLocale::ShortFormat);
}

RoStoreHandoffBoundary DriverCenter::evaluateRoStoreBoundary() {
  return RoStoreClient::system().boundary();
}

QVariantMap DriverCenter::requestRoStorePackageHandoff(const QString &packageId,
                                                       bool confirmed) const {
  for (auto recommendation : m_snapshot.roStoreRecommendations) {
    if (recommendation.packageId != packageId)
      continue;
    const auto age =
        mergeHooks(m_hooks).nowUtcMs() - m_snapshot.lastUpdateCheckUtcMs;
    if (age < 0 || age >= m_updateCacheTtlMs)
      recommendation.verificationStatus = QStringLiteral("unverified");
    return m_store.open(recommendation, confirmed);
  }
  return m_store.open({}, confirmed);
}

DriverCenter::NvidiaStateSnapshot DriverCenter::captureNvidiaState() const {
  NvidiaStateSnapshot state;
  if (m_nvidiaDetector) {
    state.attached = true;
    state.gpuFound = m_nvidiaDetector->gpuFound();
    state.driverVersion = m_nvidiaDetector->driverVersion();
    state.installedSource = m_nvidiaDetector->installedDriverSource();
    state.packageInstalled = m_nvidiaDetector->driverPackageInstalled();
    state.driverLoaded = m_nvidiaDetector->driverLoaded();
    state.secureBootEnabled = m_nvidiaDetector->secureBootEnabled();
    state.secureBootKnown = m_nvidiaDetector->secureBootKnown();
    state.sessionType = m_nvidiaDetector->sessionType();
    state.waylandSession = m_nvidiaDetector->waylandSession();
  }
  if (m_nvidiaUpdater) {
    state.updaterAvailable = m_nvidiaUpdater->updateAvailable();
    state.updaterLatestVersion = m_nvidiaUpdater->latestVersion();
  }
  if (m_nvidiaInstaller && m_nvidiaInstaller->transactionManager()) {
    const auto *tx = m_nvidiaInstaller->transactionManager();
    state.transactionActive = tx->active();
    state.transactionRebootRequired = tx->rebootRequired();
    state.transactionPhase = tx->stageId();
    state.transactionMessage = tx->systemStateSummary();
  }
  return state;
}

DriverCenterSnapshot DriverCenter::buildSnapshot(
    const DriverProbeHooks &hooks, const NvidiaStateSnapshot &nvState,
    const QVariantMap &updateCandidates, qint64 lastUpdateCheckMs,
    const QString &updateSource, const QString &updateState,
    const QString &updateError, bool forceHardwareRefresh,
    const RoStoreClient &store, qint64 updateTtlMs) {
  DriverCenterSnapshot snap;
  snap.capturedAtUtcMs = hooks.nowUtcMs();
  snap.lastUpdateCheckUtcMs = lastUpdateCheckMs;
  snap.updateCheckSource = updateSource;
  snap.updateCheckState = updateState;
  snap.updateCheckError = updateError;
  snap.roStoreBoundary = store.boundary();

  const auto platform = hooks.queryPlatform(forceHardwareRefresh);
  const auto kernelProbe = hooks.queryKernelProbe(forceHardwareRefresh);
  const QString secureBootState = hooks.querySecureBoot();
  const auto gpus = hooks.queryGpus(forceHardwareRefresh);
  const auto rpmSnap =
      hooks.queryRpm(trackedPackagesForAllVendors(), forceHardwareRefresh);
  const auto candidateVersions =
      extractCandidates(updateCandidates, platform.architecture);
  snap.repositories = cachedRoRepoConfiguration();
  const bool fedoraDistro = platform.distroId.compare(QStringLiteral("fedora"),
                                                      Qt::CaseInsensitive) == 0;

  snap.compatibility = ProviderRegistry::evaluateHardwareCompatibility(
      nullptr, nullptr, nullptr, nullptr);

  if (kernelProbe.newerKernelInstalled) {
    snap.anyRebootRequired = true;
    snap.rebootReason =
        QStringLiteral("Newer kernel (%1) is installed; running kernel is "
                       "%2.")
            .arg(kernelProbe.latestInstalledKernel, kernelProbe.runningKernel);
  }
  if (nvState.transactionRebootRequired) {
    snap.anyRebootRequired = true;
    if (snap.rebootReason.isEmpty()) {
      snap.rebootReason = QStringLiteral(
          "A recent NVIDIA driver transaction requires a system reboot.");
    }
  }

  for (const auto &hw : gpus) {
    UniversalGpuDriverInfo info;
    info.hardwareId = hw.hardwareId;
    info.pciSlot = hw.pciSlot;
    info.vendor = hw.vendor;
    info.vendorId = hw.vendorId;
    info.deviceId = hw.deviceId;
    info.model = hw.model.isEmpty() ? hw.rawName : hw.model;
    info.gpuClass =
        hw.gpuClass.isEmpty() ? QStringLiteral("unknown") : hw.gpuClass;
    info.kernelDriver = hw.driver;
    info.kernelModule = hw.kernelModule.isEmpty() ? hw.driver : hw.kernelModule;
    info.distroCompatibility = platform.distroId.isEmpty()
                                   ? QStringLiteral("unknown")
                                   : (fedoraDistro ? QStringLiteral("supported")
                                                   : QStringLiteral("limited"));
    if (!fedoraDistro && !platform.distroId.isEmpty()) {
      info.compatibilityReasons.append(QStringLiteral(
          "Primary package/driver model targets Fedora; non-Fedora distro uses "
          "read-only inspection."));
    }

    if (!info.kernelModule.isEmpty()) {
      info.kernelModuleVerified = true;
      info.kernelModuleLoaded = hooks.isModuleLoaded(info.kernelModule);
    } else {
      info.kernelModuleVerified = false;
      info.kernelModuleLoaded = false;
      info.unverifiedAspects.append(
          QStringLiteral("No active kernel driver is bound to this GPU."));
    }

    info.compatibilityUncertainties.append(QStringLiteral(
        "No external kernel compatibility database is bundled; compatibility "
        "reflects live host inspection."));

    if (kernelProbe.newerKernelInstalled) {
      info.rebootRequired = true;
      info.rebootReason = snap.rebootReason;
    }

    // ─── NVIDIA Provider (Görev C) ──────────────────────────────────────────
    if (isNvidiaGpu(hw)) {
      info.driverModel = QStringLiteral("nvidia_out_of_tree");
      info.providerId = QStringLiteral("nvidia.driver");

      const bool hasPropPkg =
          rpmSnap.installedPackages.contains(QStringLiteral("akmod-nvidia"));
      const bool hasOpenPkg = rpmSnap.installedPackages.contains(
          QStringLiteral("akmod-nvidia-open"));
      const bool nvidiaLoaded =
          hooks.isModuleLoaded(QStringLiteral("nvidia")) ||
          nvState.driverLoaded;

      if (info.kernelDriver.isEmpty() && nvidiaLoaded) {
        info.kernelDriver = QStringLiteral("nvidia");
        info.kernelModule = QStringLiteral("nvidia");
        info.kernelModuleLoaded = true;
        info.kernelModuleVerified = true;
      }

      if (hasOpenPkg && !hasPropPkg) {
        info.kernelModuleType = QStringLiteral("open");
      } else if (hasPropPkg && !hasOpenPkg) {
        info.kernelModuleType = QStringLiteral("proprietary");
      } else if (hasPropPkg && hasOpenPkg) {
        info.kernelModuleType = QStringLiteral("mixed");
      } else if (info.kernelDriver == QStringLiteral("nouveau")) {
        info.kernelModuleType = QStringLiteral("nouveau");
      } else if (nvState.installedSource == QStringLiteral("open-source")) {
        info.kernelModuleType = QStringLiteral("open");
      } else if (nvState.installedSource == QStringLiteral("closed-source")) {
        info.kernelModuleType = QStringLiteral("proprietary");
      } else {
        info.kernelModuleType = QStringLiteral("unknown");
      }

      info.driverVersion =
          !nvState.driverVersion.isEmpty()
              ? nvState.driverVersion
              : (!info.kernelModule.isEmpty()
                     ? hooks.queryModuleVersion(info.kernelModule,
                                                forceHardwareRefresh)
                     : QString());
      if (info.driverVersion.isEmpty() &&
          rpmSnap.installedVersions.contains(
              QStringLiteral("xorg-x11-drv-nvidia"))) {
        info.driverVersion = rpmSnap.installedVersions.value(
            QStringLiteral("xorg-x11-drv-nvidia"));
      }

      const QString akmodPkg = (info.kernelModuleType == QStringLiteral("open"))
                                   ? QStringLiteral("akmod-nvidia-open")
                                   : QStringLiteral("akmod-nvidia");
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.akmod"), QStringLiteral("nvidia_driver"),
          akmodPkg, rpmSnap, candidateVersions, true,
          QStringLiteral("NVIDIA kernel module package (%1) is not installed.")
              .arg(akmodPkg)));
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.userspace"), QStringLiteral("nvidia_driver"),
          QStringLiteral("xorg-x11-drv-nvidia"), rpmSnap, candidateVersions,
          true,
          QStringLiteral("NVIDIA userspace driver package is not installed.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.wayland"), QStringLiteral("wayland"),
          QStringLiteral("egl-wayland"), rpmSnap, candidateVersions, false,
          QStringLiteral(
              "egl-wayland is not installed (recommended for Wayland).")));
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.vulkan"), QStringLiteral("vulkan"),
          QStringLiteral("vulkan-loader"), rpmSnap, candidateVersions, false,
          QStringLiteral("vulkan-loader is not installed.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("kernel.devel"), QStringLiteral("kernel_devel"),
          QStringLiteral("kernel-devel"), rpmSnap, candidateVersions, true,
          QStringLiteral(
              "kernel-devel is required to build akmod-nvidia modules.")));

      info.graphicsStackVersion =
          rpmSnap.installedVersions.value(QStringLiteral("egl-wayland"));

      if (kernelProbe.firmwareDirPresent) {
        info.firmwareStatus = QStringLiteral("present");
        info.firmwareDetails = QStringLiteral(
            "NVIDIA GSP/GPU firmware is bundled with the NVIDIA driver stack.");
      } else {
        info.firmwareStatus = QStringLiteral("unverified");
        info.firmwareDetails =
            QStringLiteral("/lib/firmware directory could not be verified.");
      }

      if (secureBootState == QStringLiteral("enabled")) {
        info.compatibilityReasons.append(QStringLiteral(
            "Secure Boot is enabled; out-of-tree NVIDIA modules require MOK "
            "signing."));
      }
      if (!kernelProbe.kernelDevelPresent && kernelProbe.kernelDevelVerified) {
        info.kernelCompatibility = QStringLiteral("limited");
        info.compatibilityReasons.append(
            QStringLiteral(
                "Matching kernel-devel headers for %1 were not found.")
                .arg(kernelProbe.runningKernel));
      } else if (nvidiaLoaded) {
        info.kernelCompatibility = QStringLiteral("supported");
      } else if (info.kernelDriver == QStringLiteral("nouveau")) {
        info.kernelCompatibility = QStringLiteral("limited");
        info.compatibilityReasons.append(QStringLiteral(
            "GPU is currently bound to nouveau instead of the NVIDIA driver."));
      } else {
        info.kernelCompatibility = QStringLiteral("unknown");
      }

      if (nvState.transactionRebootRequired) {
        info.rebootRequired = true;
        if (info.rebootReason.isEmpty()) {
          info.rebootReason = QStringLiteral(
              "Driver transaction completed; reboot required to load updated "
              "NVIDIA kernel module.");
        }
      }

      info.providerStatus =
          nvidiaLoaded ? QStringLiteral("ready")
                       : (info.kernelDriver == QStringLiteral("nouveau") ||
                                  hasPropPkg || hasOpenPkg
                              ? QStringLiteral("degraded")
                              : QStringLiteral("unavailable"));
      if (!nvidiaLoaded) {
        info.errorReasons.append(
            QStringLiteral("NVIDIA kernel module is not currently loaded."));
      }

      const bool canMutate = fedoraDistro;
      const QString nonFedoraReason =
          QStringLiteral("Automated NVIDIA DNF driver transactions are only "
                         "supported on Fedora.");
      info.supportedActions = {
          {QStringLiteral("nvidia.install_proprietary"),
           QStringLiteral("Install Proprietary Driver"),
           QStringLiteral("install"), canMutate, true, true,
           canMutate ? QString() : nonFedoraReason},
          {QStringLiteral("nvidia.install_open"),
           QStringLiteral("Install Open Kernel Modules"),
           QStringLiteral("install"), canMutate, true, true,
           canMutate ? QString() : nonFedoraReason},
          {QStringLiteral("nvidia.update"),
           QStringLiteral("Update NVIDIA Driver"), QStringLiteral("update"),
           canMutate, true, true, canMutate ? QString() : nonFedoraReason},
          {QStringLiteral("nvidia.remove"),
           QStringLiteral("Remove NVIDIA Driver"), QStringLiteral("remove"),
           canMutate, true, true, canMutate ? QString() : nonFedoraReason},
          {QStringLiteral("nvidia.rebuild_kmods"),
           QStringLiteral("Rebuild Kernel Modules"), QStringLiteral("recovery"),
           canMutate, true, true, canMutate ? QString() : nonFedoraReason},
          {QStringLiteral("nvidia.deep_clean"),
           QStringLiteral("Deep Clean & Recovery"), QStringLiteral("recovery"),
           canMutate, true, true, canMutate ? QString() : nonFedoraReason},
      };

      info.vendorDetails = QVariantMap{
          {QStringLiteral("driverSource"), nvState.installedSource},
          {QStringLiteral("secureBootState"), secureBootState},
          {QStringLiteral("sessionType"), nvState.sessionType},
          {QStringLiteral("waylandSession"), nvState.waylandSession},
          {QStringLiteral("transactionActive"), nvState.transactionActive},
          {QStringLiteral("transactionPhase"), nvState.transactionPhase},
          {QStringLiteral("transactionMessage"), nvState.transactionMessage},
          {QStringLiteral("transactionRebootRequired"),
           nvState.transactionRebootRequired},
      };

      if (nvState.updaterAvailable && !nvState.updaterLatestVersion.isEmpty()) {
        info.availableUpdateVersion = nvState.updaterLatestVersion;
      }
    }
    // ─── AMD Provider (Görev D) ─────────────────────────────────────────────
    else if (isAmdGpu(hw)) {
      info.driverModel = QStringLiteral("amd_in_tree_mesa");
      info.providerId = QStringLiteral("amd.driver");
      info.kernelModuleType = info.kernelDriver.isEmpty()
                                  ? QStringLiteral("unknown")
                                  : info.kernelDriver;

      info.components.append(buildPackageComponent(
          QStringLiteral("amd.mesa_dri"), QStringLiteral("mesa"),
          QStringLiteral("mesa-dri-drivers"), rpmSnap, candidateVersions, true,
          QStringLiteral("mesa-dri-drivers is missing; 3D acceleration may be "
                         "unavailable.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.mesa_vulkan"), QStringLiteral("vulkan"),
          QStringLiteral("mesa-vulkan-drivers"), rpmSnap, candidateVersions,
          true,
          QStringLiteral("mesa-vulkan-drivers (RADV) is missing; Vulkan apps "
                         "require it.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.vulkan_loader"), QStringLiteral("vulkan"),
          QStringLiteral("vulkan-loader"), rpmSnap, candidateVersions, false,
          QStringLiteral("vulkan-loader is not installed.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.mesa_va"), QStringLiteral("mesa"),
          QStringLiteral("mesa-va-drivers"), rpmSnap, candidateVersions, false,
          QStringLiteral("mesa-va-drivers is not installed (optional VA-API "
                         "video acceleration).")));

      const bool hasAmdFw = rpmSnap.installedPackages.contains(
          QStringLiteral("amd-gpu-firmware"));
      const bool hasLinuxFw =
          rpmSnap.installedPackages.contains(QStringLiteral("linux-firmware"));
      const QString fwPkg = hasAmdFw ? QStringLiteral("amd-gpu-firmware")
                                     : QStringLiteral("linux-firmware");
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.firmware"), QStringLiteral("firmware"), fwPkg,
          rpmSnap, candidateVersions, true,
          QStringLiteral("AMD GPU firmware package (amd-gpu-firmware or "
                         "linux-firmware) is missing.")));

      info.graphicsStackVersion =
          rpmSnap.installedVersions.value(QStringLiteral("mesa-dri-drivers"));
      info.driverVersion =
          !platform.kernelRelease.isEmpty()
              ? QStringLiteral("in-tree (%1)").arg(platform.kernelRelease)
              : QString();

      if (!rpmSnap.rpmAvailable) {
        info.firmwareStatus = QStringLiteral("unverified");
        info.firmwareDetails = QStringLiteral(
            "RPM is unavailable; AMD firmware package presence is unverified.");
      } else if (hasAmdFw || hasLinuxFw) {
        info.firmwareStatus = QStringLiteral("present");
        info.firmwareDetails =
            QStringLiteral("Provided by %1 (%2).")
                .arg(fwPkg, rpmSnap.installedVersions.value(fwPkg));
      } else {
        info.firmwareStatus = QStringLiteral("missing");
        info.firmwareDetails = QStringLiteral(
            "Neither amd-gpu-firmware nor linux-firmware was found in RPM.");
      }

      if (info.kernelDriver == QStringLiteral("amdgpu") &&
          info.kernelModuleLoaded) {
        info.kernelCompatibility = QStringLiteral("supported");
        info.providerStatus = QStringLiteral("ready");
      } else if (info.kernelDriver == QStringLiteral("radeon")) {
        info.kernelCompatibility = QStringLiteral("limited");
        info.providerStatus = QStringLiteral("degraded");
        info.compatibilityReasons.append(QStringLiteral(
            "Legacy radeon kernel driver is active instead of amdgpu."));
      } else {
        info.kernelCompatibility = QStringLiteral("limited");
        info.providerStatus = QStringLiteral("degraded");
        info.errorReasons.append(QStringLiteral(
            "amdgpu kernel driver is not active for this AMD GPU."));
      }

      info.notes.append(QStringLiteral(
          "AMD GPUs use the in-tree Linux amdgpu kernel driver and Mesa/Vulkan "
          "userspace packages; no separate proprietary driver installer is "
          "required."));
      info.notes.append(QStringLiteral(
          "ROCm compute/AI runtime is managed separately from the graphics "
          "driver stack in a future stage."));

      info.supportedActions = {
          {QStringLiteral("drivers.check_updates"),
           QStringLiteral("Check Mesa, Vulkan & Firmware Updates"),
           QStringLiteral("inspect"),
           true,
           false,
           false,
           {}},
          {QStringLiteral("amd.proprietary_install"),
           QStringLiteral("Proprietary Driver Installer"),
           QStringLiteral("install"), false, true, true,
           QStringLiteral("Not applicable: AMD graphics use the in-tree amdgpu "
                          "kernel driver and Mesa packages.")},
          {QStringLiteral("amd.overclock"),
           QStringLiteral("Overclock / Voltage Control"),
           QStringLiteral("recovery"), false, true, true,
           QStringLiteral(
               "AMD overclocking and voltage controls are out of scope.")},
      };

      info.vendorDetails = QVariantMap{
          {QStringLiteral("inTreeDriver"), true},
          {QStringLiteral("rocmManagedSeparately"), true},
          {QStringLiteral("mesaVersion"), info.graphicsStackVersion},
          {QStringLiteral("vulkanVersion"),
           rpmSnap.installedVersions.value(
               QStringLiteral("mesa-vulkan-drivers"))},
      };
    }
    // ─── Intel Provider (Görev E) ───────────────────────────────────────────
    else if (isIntelGpu(hw)) {
      info.driverModel = QStringLiteral("intel_in_tree_mesa");
      info.providerId = QStringLiteral("intel.driver");

      const bool isArcDiscrete =
          info.gpuClass == QStringLiteral("discrete") ||
          info.model.contains(QStringLiteral("Arc"), Qt::CaseInsensitive);
      const bool isIntegrated =
          !isArcDiscrete && info.gpuClass == QStringLiteral("integrated");
      if (info.kernelDriver == QStringLiteral("xe")) {
        info.kernelModuleType = QStringLiteral("xe");
      } else if (info.kernelDriver == QStringLiteral("i915")) {
        info.kernelModuleType = QStringLiteral("i915");
      } else {
        info.kernelModuleType = info.kernelDriver.isEmpty()
                                    ? QStringLiteral("unknown")
                                    : info.kernelDriver;
      }

      info.components.append(buildPackageComponent(
          QStringLiteral("intel.mesa_dri"), QStringLiteral("mesa"),
          QStringLiteral("mesa-dri-drivers"), rpmSnap, candidateVersions, true,
          QStringLiteral("mesa-dri-drivers is missing; OpenGL/3D acceleration "
                         "may be unavailable.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("intel.mesa_vulkan"), QStringLiteral("vulkan"),
          QStringLiteral("mesa-vulkan-drivers"), rpmSnap, candidateVersions,
          true,
          QStringLiteral("mesa-vulkan-drivers (ANV) is missing; Vulkan apps "
                         "require it.")));
      info.components.append(buildPackageComponent(
          QStringLiteral("intel.vulkan_loader"), QStringLiteral("vulkan"),
          QStringLiteral("vulkan-loader"), rpmSnap, candidateVersions, false,
          QStringLiteral("vulkan-loader is not installed.")));

      const bool hasIntelFw = rpmSnap.installedPackages.contains(
          QStringLiteral("intel-gpu-firmware"));
      const bool hasLinuxFw =
          rpmSnap.installedPackages.contains(QStringLiteral("linux-firmware"));
      const QString fwPkg = hasIntelFw ? QStringLiteral("intel-gpu-firmware")
                                       : QStringLiteral("linux-firmware");
      info.components.append(buildPackageComponent(
          QStringLiteral("intel.firmware"), QStringLiteral("firmware"), fwPkg,
          rpmSnap, candidateVersions, true,
          QStringLiteral("Intel GPU firmware package (intel-gpu-firmware or "
                         "linux-firmware) is missing.")));

      info.graphicsStackVersion =
          rpmSnap.installedVersions.value(QStringLiteral("mesa-dri-drivers"));
      info.driverVersion =
          !platform.kernelRelease.isEmpty()
              ? QStringLiteral("in-tree (%1)").arg(platform.kernelRelease)
              : QString();

      if (!rpmSnap.rpmAvailable) {
        info.firmwareStatus = QStringLiteral("unverified");
        info.firmwareDetails =
            QStringLiteral("RPM is unavailable; Intel firmware package "
                           "presence is unverified.");
      } else if (hasIntelFw || hasLinuxFw) {
        info.firmwareStatus = QStringLiteral("present");
        info.firmwareDetails =
            QStringLiteral("Provided by %1 (%2).")
                .arg(fwPkg, rpmSnap.installedVersions.value(fwPkg));
      } else {
        info.firmwareStatus = QStringLiteral("missing");
        info.firmwareDetails = QStringLiteral(
            "Neither intel-gpu-firmware nor linux-firmware was found in RPM.");
      }

      if ((info.kernelDriver == QStringLiteral("i915") ||
           info.kernelDriver == QStringLiteral("xe")) &&
          info.kernelModuleLoaded) {
        info.kernelCompatibility = QStringLiteral("supported");
        info.providerStatus = QStringLiteral("ready");
      } else {
        info.kernelCompatibility = QStringLiteral("limited");
        info.providerStatus = QStringLiteral("degraded");
        info.errorReasons.append(QStringLiteral(
            "Neither i915 nor xe Intel kernel driver is currently active."));
      }

      info.compatibilityUncertainties.append(QStringLiteral(
          "Device model name alone is not used to guarantee unverified Xe or "
          "compute runtime support."));
      info.notes.append(QStringLiteral(
          "Intel GPUs use the in-tree i915 or xe Linux kernel driver with Mesa "
          "and Vulkan userspace packages."));

      info.supportedActions = {
          {QStringLiteral("drivers.check_updates"),
           QStringLiteral("Check Mesa, Vulkan & Firmware Updates"),
           QStringLiteral("inspect"),
           true,
           false,
           false,
           {}},
          {QStringLiteral("intel.switch_i915_xe"),
           QStringLiteral("Switch i915 / Xe Kernel Driver"),
           QStringLiteral("recovery"), false, true, true,
           QStringLiteral("Automatic i915/Xe switching and kernel parameter "
                          "modifications are intentionally unsupported.")},
          {QStringLiteral("intel.overclock"),
           QStringLiteral("Overclock / Voltage Control"),
           QStringLiteral("recovery"), false, true, true,
           QStringLiteral(
               "Intel overclocking and voltage controls are out of scope.")},
      };

      info.vendorDetails = QVariantMap{
          {QStringLiteral("inTreeDriver"), true},
          {QStringLiteral("isArcDiscrete"), isArcDiscrete},
          {QStringLiteral("isIntegrated"), isIntegrated},
          {QStringLiteral("detectedIntelDriver"), info.kernelModuleType},
          {QStringLiteral("autoDriverSwitchSupported"), false},
          {QStringLiteral("mesaVersion"), info.graphicsStackVersion},
          {QStringLiteral("vulkanVersion"),
           rpmSnap.installedVersions.value(
               QStringLiteral("mesa-vulkan-drivers"))},
      };
    }
    // ─── Generic / Virtual / Unknown GPU ────────────────────────────────────
    else {
      info.driverModel = QStringLiteral("generic_drm");
      info.providerId = QStringLiteral("linux.generic_driver");
      info.kernelModuleType = info.kernelDriver;
      info.firmwareStatus = QStringLiteral("unknown");
      info.kernelCompatibility = info.kernelDriver.isEmpty()
                                     ? QStringLiteral("unknown")
                                     : QStringLiteral("limited");
      info.providerStatus = info.kernelDriver.isEmpty()
                                ? QStringLiteral("unavailable")
                                : QStringLiteral("degraded");
      info.unverifiedAspects.append(QStringLiteral(
          "No vendor-specific driver provider exists for this GPU."));
      info.supportedActions = {
          {QStringLiteral("drivers.check_updates"),
           QStringLiteral("Check Package Updates"),
           QStringLiteral("inspect"),
           true,
           false,
           false,
           {}},
      };
    }

    // Aggregate missing components, update status, notifications, and RO Store
    // recommendations for this GPU.
    bool hasMissing = false;
    bool hasUpdate = false;
    bool anyUnverified = false;
    for (const auto &comp : info.components) {
      if (comp.status == QStringLiteral("missing")) {
        hasMissing = true;
        info.missingComponents.append(comp.packageName);

        DriverUpdateNotification notif;
        notif.id = QStringLiteral("missing:%1:%2")
                       .arg(info.hardwareId, comp.packageName);
        notif.hardwareId = info.hardwareId;
        notif.vendor = info.vendor;
        notif.packageName = comp.packageName;
        notif.category = comp.category;
        notif.status = QStringLiteral("missing_package");
        notif.summary = QStringLiteral("Missing %1 component: %2")
                            .arg(info.vendor, comp.packageName);
        notif.guidance =
            comp.reason.isEmpty()
                ? QStringLiteral("Install %1 using your distribution package "
                                 "manager or RO Store when available.")
                      .arg(comp.packageName)
                : comp.reason;
        notif.requiresUserConfirmation = true;
        notif.fingerprint = notificationFingerprint(notif);
        snap.notifications.append(notif);

        RoStorePackageRecommendation rec;
        rec.packageId = comp.packageName;
        rec.componentCategory = mapComponentCategoryToRoStore(comp.category);
        rec.hardwareId = info.hardwareId;
        rec.installedVersion = QString();
        rec.availableVersion = comp.availableVersion;
        rec.reason = notif.guidance;
        rec.userConfirmationRequired = true;
        rec.compatibilityStatus = info.kernelCompatibility;
        rec.availabilityStatus = comp.availableVersion.isEmpty()
                                     ? QStringLiteral("missing")
                                     : QStringLiteral("available");
        rec.handoffTarget = snap.roStoreBoundary.available
                                ? QStringLiteral("ro-store")
                                : QStringLiteral("manual_dnf");
        snap.roStoreRecommendations.append(rec);
      } else if (comp.updateAvailable) {
        hasUpdate = true;
        if (info.availableUpdateVersion.isEmpty()) {
          info.availableUpdateVersion = comp.availableVersion;
        }

        DriverUpdateNotification notif;
        notif.id = QStringLiteral("update:%1:%2")
                       .arg(info.hardwareId, comp.packageName);
        notif.hardwareId = info.hardwareId;
        notif.vendor = info.vendor;
        notif.packageName = comp.packageName;
        notif.category = comp.category;
        notif.installedVersion = comp.installedVersion;
        notif.availableVersion = comp.availableVersion;
        notif.status = QStringLiteral("update_available");
        notif.summary = QStringLiteral("Update available for %1 (%2 -> %3)")
                            .arg(comp.packageName, comp.installedVersion,
                                 comp.availableVersion);
        notif.guidance =
            isNvidiaGpu(hw)
                ? QStringLiteral("Review and confirm the update in the NVIDIA "
                                 "Driver Center or via your system updater.")
                : QStringLiteral("Review and confirm the update via your "
                                 "distribution package manager or RO Store.");
        notif.requiresUserConfirmation = true;
        notif.fingerprint = notificationFingerprint(notif);
        snap.notifications.append(notif);

        RoStorePackageRecommendation rec;
        rec.packageId = comp.packageName;
        rec.componentCategory = mapComponentCategoryToRoStore(comp.category);
        rec.hardwareId = info.hardwareId;
        rec.installedVersion = comp.installedVersion;
        rec.availableVersion = comp.availableVersion;
        rec.reason = notif.summary;
        rec.userConfirmationRequired = true;
        rec.compatibilityStatus = info.kernelCompatibility;
        rec.availabilityStatus = QStringLiteral("available");
        rec.handoffTarget = snap.roStoreBoundary.available
                                ? QStringLiteral("ro-store")
                                : QStringLiteral("manual_dnf");
        snap.roStoreRecommendations.append(rec);
      } else if (comp.status == QStringLiteral("unverified")) {
        anyUnverified = true;
      }
    }

    if (hasUpdate || (isNvidiaGpu(hw) && nvState.updaterAvailable &&
                      !nvState.updaterLatestVersion.isEmpty())) {
      info.updateStatus = QStringLiteral("update_available");
      snap.anyUpdateAvailable = true;
    } else if (hasMissing) {
      info.updateStatus = QStringLiteral("missing_components");
    } else if (updateState == QStringLiteral("unavailable") ||
               updateState == QStringLiteral("unsupported")) {
      info.updateStatus = QStringLiteral("unavailable");
    } else if (updateState == QStringLiteral("ready") ||
               updateState == QStringLiteral("partial")) {
      info.updateStatus = anyUnverified ? QStringLiteral("unverified")
                                        : QStringLiteral("up_to_date");
    } else {
      info.updateStatus = QStringLiteral("unverified");
    }

    if (hasMissing && info.providerStatus == QStringLiteral("ready")) {
      info.providerStatus = QStringLiteral("degraded");
    }

    snap.gpus.append(info);
  }

  for (auto &rec : snap.roStoreRecommendations) {
    const auto candidate = candidateVersions.value(rec.packageId);
    rec.architecture =
        candidate.value(QStringLiteral("architecture")).toString();
    if (!rec.architecture.isEmpty())
      rec.architectureCompatibility = QStringLiteral("supported");
    if (!platform.distroId.isEmpty())
      rec.distributionCompatibility = fedoraDistro
                                          ? QStringLiteral("supported")
                                          : QStringLiteral("unsupported");
    rec.repositoryId =
        candidate.value(QStringLiteral("repositoryId")).toString();
    rec.packageSource = rec.repositoryId;
    if (!rec.repositoryId.isEmpty() && lastUpdateCheckMs > 0 &&
        snap.capturedAtUtcMs >= lastUpdateCheckMs &&
        snap.capturedAtUtcMs - lastUpdateCheckMs < updateTtlMs &&
        updateState == QStringLiteral("ready")) {
      rec.verificationSource = QStringLiteral("dnf5_repoquery");
      rec.verificationStatus = QStringLiteral("repository_match");
    }
  }

  QSet<QString> fingerprints;
  snap.notifications.removeIf([&fingerprints](const auto &notification) {
    if (fingerprints.contains(notification.fingerprint))
      return true;
    fingerprints.insert(notification.fingerprint);
    return false;
  });
  return snap;
}

DriverCenterSnapshot DriverCenter::evaluateSnapshot(bool checkUpdates,
                                                    bool refreshMetadata,
                                                    bool forceHardwareRefresh) {
  const DriverProbeHooks hooks = mergeHooks(m_hooks);
  const qint64 nowMs = hooks.nowUtcMs();

  if (checkUpdates) {
    const bool cacheFresh =
        !refreshMetadata && m_lastUpdateQueryUtcMs > 0 &&
        (nowMs - m_lastUpdateQueryUtcMs) < m_updateCacheTtlMs &&
        (m_cachedUpdateState == QStringLiteral("ready") ||
         m_cachedUpdateState == QStringLiteral("partial"));

    if (!cacheFresh) {
      m_cachedUpdateCandidates = hooks.queryUpdateCandidates(refreshMetadata);
      m_lastUpdateQueryUtcMs = nowMs;
      m_cachedUpdateSource =
          m_cachedUpdateCandidates.value(QStringLiteral("source")).toString();
      if (m_cachedUpdateSource.isEmpty()) {
        m_cachedUpdateSource = refreshMetadata ? QStringLiteral("repository")
                                               : QStringLiteral("cache");
      }
      m_cachedUpdateState =
          m_cachedUpdateCandidates.value(QStringLiteral("state")).toString();
      if (m_cachedUpdateState.isEmpty()) {
        m_cachedUpdateState = QStringLiteral("unavailable");
      }
      m_cachedUpdateError =
          m_cachedUpdateCandidates.value(QStringLiteral("error")).toString();
    }
  }

  const auto nvState = captureNvidiaState();
  DriverCenterSnapshot next = buildSnapshot(
      hooks, nvState, m_cachedUpdateCandidates, m_lastUpdateQueryUtcMs,
      m_cachedUpdateSource, m_cachedUpdateState, m_cachedUpdateError,
      forceHardwareRefresh, m_store, m_updateCacheTtlMs);
  applySnapshot(next);
  return next;
}

void DriverCenter::applySnapshot(const DriverCenterSnapshot &nextSnapshot) {
  m_snapshot = nextSnapshot;

  QVariantList newlyDiscovered;
  for (const auto &n : m_snapshot.notifications) {
    if (!n.fingerprint.isEmpty() &&
        !m_emittedNotificationFingerprints.contains(n.fingerprint)) {
      m_emittedNotificationFingerprints.insert(n.fingerprint);
      newlyDiscovered.append(n.toVariantMap());
    }
  }

  emit snapshotChanged();
  if (!newlyDiscovered.isEmpty()) {
    emit newUpdateNotifications(newlyDiscovered);
  }
}

void DriverCenter::setBusy(bool busy) {
  if (m_busy == busy) {
    return;
  }
  m_busy = busy;
  emit busyChanged();
}

void DriverCenter::refreshInventory(bool forceRefresh) {
  if (m_busy) {
    return;
  }
  setBusy(true);

  const DriverProbeHooks hooks = mergeHooks(m_hooks);
  const auto nvState = captureNvidiaState();
  const QVariantMap cachedCandidates = m_cachedUpdateCandidates;
  const qint64 lastCheckMs = m_lastUpdateQueryUtcMs;
  const QString cachedSource = m_cachedUpdateSource;
  const QString cachedState = m_cachedUpdateState;
  const QString cachedError = m_cachedUpdateError;

  QPointer<DriverCenter> guard(this);
  auto *watcher = new QFutureWatcher<DriverCenterSnapshot>(this);
  connect(watcher, &QFutureWatcher<DriverCenterSnapshot>::finished, this,
          [guard, watcher]() {
            const auto result = watcher->result();
            watcher->deleteLater();
            if (!guard) {
              return;
            }
            guard->applySnapshot(result);
            guard->setBusy(false);
          });

  watcher->setFuture(
      QtConcurrent::run([store = m_store, ttl = m_updateCacheTtlMs, hooks,
                         nvState, cachedCandidates, lastCheckMs, cachedSource,
                         cachedState, cachedError, forceRefresh]() {
        return buildSnapshot(hooks, nvState, cachedCandidates, lastCheckMs,
                             cachedSource, cachedState, cachedError,
                             forceRefresh, store, ttl);
      }));
}

void DriverCenter::checkForUpdates(bool forceRefresh) {
  if (m_busy) {
    return;
  }
  setBusy(true);

  const DriverProbeHooks hooks = mergeHooks(m_hooks);
  const qint64 nowMs = hooks.nowUtcMs();
  const bool useCache = !forceRefresh && m_lastUpdateQueryUtcMs > 0 &&
                        (nowMs - m_lastUpdateQueryUtcMs) < m_updateCacheTtlMs &&
                        (m_cachedUpdateState == QStringLiteral("ready") ||
                         m_cachedUpdateState == QStringLiteral("partial"));

  const auto nvState = captureNvidiaState();
  const QVariantMap priorCandidates = m_cachedUpdateCandidates;
  const qint64 priorCheckMs = m_lastUpdateQueryUtcMs;
  const QString priorSource = m_cachedUpdateSource;
  const QString priorState = m_cachedUpdateState;
  const QString priorError = m_cachedUpdateError;

  struct UpdateTaskResult {
    DriverCenterSnapshot snapshot;
    QVariantMap candidates;
    qint64 checkMs = 0;
    QString source;
    QString state;
    QString error;
    bool queriedBackend = false;
  };

  QPointer<DriverCenter> guard(this);
  auto *watcher = new QFutureWatcher<UpdateTaskResult>(this);
  connect(
      watcher, &QFutureWatcher<UpdateTaskResult>::finished, this,
      [guard, watcher]() {
        const auto res = watcher->result();
        watcher->deleteLater();
        if (!guard) {
          return;
        }
        if (res.queriedBackend) {
          guard->m_cachedUpdateCandidates = res.candidates;
          guard->m_lastUpdateQueryUtcMs = res.checkMs;
          guard->m_cachedUpdateSource = res.source;
          guard->m_cachedUpdateState = res.state;
          guard->m_cachedUpdateError = res.error;
        }
        guard->applySnapshot(res.snapshot);
        guard->setBusy(false);

        const bool ok = (res.state == QStringLiteral("ready") ||
                         res.state == QStringLiteral("partial"));
        const QString summary =
            ok ? (res.snapshot.anyUpdateAvailable
                      ? QStringLiteral("Driver or graphics stack updates "
                                       "are available.")
                      : QStringLiteral("Checked driver and graphics "
                                       "packages; no updates pending."))
               : (res.error.isEmpty()
                      ? QStringLiteral("Update check could not be completed.")
                      : res.error);
        emit guard->updateCheckCompleted(ok, summary);
      });

  watcher->setFuture(
      QtConcurrent::run([store = m_store, ttl = m_updateCacheTtlMs, hooks,
                         nvState, useCache, forceRefresh, priorCandidates,
                         priorCheckMs, priorSource, priorState, priorError]() {
        UpdateTaskResult out;
        if (useCache) {
          out.candidates = priorCandidates;
          out.checkMs = priorCheckMs;
          out.source = priorSource;
          out.state = priorState;
          out.error = priorError;
          out.queriedBackend = false;
        } else {
          out.candidates = hooks.queryUpdateCandidates(forceRefresh);
          out.checkMs = hooks.nowUtcMs();
          out.source =
              out.candidates.value(QStringLiteral("source")).toString();
          if (out.source.isEmpty()) {
            out.source = forceRefresh ? QStringLiteral("repository")
                                      : QStringLiteral("cache");
          }
          out.state = out.candidates.value(QStringLiteral("state")).toString();
          if (out.state.isEmpty()) {
            out.state = QStringLiteral("unavailable");
          }
          out.error = out.candidates.value(QStringLiteral("error")).toString();
          out.queriedBackend = true;
        }

        out.snapshot = buildSnapshot(hooks, nvState, out.candidates,
                                     out.checkMs, out.source, out.state,
                                     out.error, forceRefresh, store, ttl);
        return out;
      }));
}

} // namespace RoControl
