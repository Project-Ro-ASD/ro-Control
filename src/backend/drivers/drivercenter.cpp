#include "drivercenter.h"

#include "ai/airuntimecenter.h"
#include "drivers/rpmversion.h"
#include "nvidia/detector.h"
#include "nvidia/drivertransaction.h"
#include "nvidia/installer.h"
#include "nvidia/updater.h"
#include "oem/oemcenter.h"
#include "store/repometadata.h"
#include "system/dnfmanager.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLocale>
#include <QMetaObject>
#include <QPointer>
#include <QRegularExpression>
#include <QtConcurrent>

namespace RoControl {

namespace {

DriverProbeHooks
defaultProbeHooks(const std::shared_ptr<FirmwareProvider> &fwProvider) {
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
  hooks.queryKernelInfo = [](bool forceRefresh) {
    return HardwareProbe::queryKernelInfo(forceRefresh);
  };
  hooks.queryModuleEvidence = [](const QString &mod, const QString &krel,
                                 const QString &sb) {
    return HardwareProbe::inspectKernelModule(mod, krel, sb);
  };
  hooks.querySystemDevices = [](bool forceRefresh) {
    return HardwareProbe::querySystemDeviceDrivers(forceRefresh);
  };
  hooks.queryFirmware = [fwProvider](bool forceRefresh) {
    return fwProvider ? fwProvider->querySnapshot(forceRefresh)
                      : FirmwareProviderSnapshot{};
  };
  return hooks;
}

DriverProbeHooks
mergeHooks(const DriverProbeHooks &custom,
           const std::shared_ptr<FirmwareProvider> &fwProvider) {
  DriverProbeHooks merged = defaultProbeHooks(fwProvider);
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

  if (custom.queryKernelInfo) {
    merged.queryKernelInfo = custom.queryKernelInfo;
  } else if (custom.queryKernelProbe || custom.queryPlatform) {
    // Synthesize KernelInfo from fixture hooks without invoking host rpm.
    const auto platformFn = merged.queryPlatform;
    const auto probeFn = merged.queryKernelProbe;
    const auto sbFn = merged.querySecureBoot;
    merged.queryKernelInfo = [platformFn, probeFn, sbFn](bool forceRefresh) {
      const auto plat = platformFn(forceRefresh);
      const auto kp = probeFn(forceRefresh);
      const QString sb = sbFn();
      QList<HardwareProbe::InstalledKernelPackage> pkgs;
      for (const QString &rel : kp.installedKernelReleases) {
        HardwareProbe::InstalledKernelPackage pkg;
        const bool roExp = rel.contains(QStringLiteral(".ro_experimental"),
                                        Qt::CaseInsensitive);
        const bool roStab =
            rel.contains(QStringLiteral(".ro_stable"), Qt::CaseInsensitive);
        pkg.packageName = roExp ? QStringLiteral("ro-kernel-experimental-core")
                          : roStab ? QStringLiteral("ro-kernel-stable-core")
                                   : QStringLiteral("kernel-core");
        pkg.release = rel;
        pkg.version = rel;
        pkg.architecture = plat.architecture;
        pkg.provider = roExp    ? QStringLiteral("ro-kernel-experimental")
                       : roStab ? QStringLiteral("ro-kernel-stable")
                                : QStringLiteral("fedora");
        pkg.isRoKernel = roExp || roStab;
        pkg.verificationLevel = QStringLiteral("verified_rpm_metadata");
        pkg.isRunning = (rel == kp.runningKernel);
        pkg.develInstalled = pkg.isRunning ? kp.kernelDevelPresent : false;
        pkgs.append(pkg);
      }
      return HardwareProbe::buildKernelInfo(
          plat, pkgs, {}, {}, kp.kernelDevelPresent, kp.kernelDevelVerified,
          kp.kernelDevelPresent ? QStringLiteral("kernel-devel") : QString(),
          !kp.newerKernelInstalled && kp.kernelDevelPresent,
          kp.kernelDevelVerified, sb, QStringLiteral("unknown"), {},
          QStringLiteral("unverified"), kp.rpmAvailable);
    };
  }

  if (custom.queryModuleEvidence) {
    merged.queryModuleEvidence = custom.queryModuleEvidence;
  } else if (custom.isModuleLoaded) {
    // Synthetic fixture hook so mocked GPU tests do not shell out to host
    // modinfo for foreign-arch kernel modules.
    const auto loadedFn = merged.isModuleLoaded;
    const auto verFn = merged.queryModuleVersion;
    const auto kpFn = merged.queryKernelProbe;
    merged.queryModuleEvidence = [loadedFn, verFn, kpFn](const QString &mod,
                                                         const QString &krel,
                                                         const QString &sb) {
      HardwareProbe::KernelModuleEvidence ev;
      ev.moduleName = mod.trimmed();
      const auto kp = kpFn(false);
      ev.targetKernelRelease =
          krel.trimmed().isEmpty() ? kp.runningKernel : krel.trimmed();
      if (ev.moduleName.isEmpty()) {
        return ev;
      }
      const bool targetsRunning = (ev.targetKernelRelease == kp.runningKernel);
      ev.loadedInKernel = targetsRunning ? loadedFn(ev.moduleName) : false;
      ev.moduleAvailable = ev.loadedInKernel;
      if (targetsRunning) {
        ev.moduleVersion = verFn(ev.moduleName, false);
      }
      ev.outOfTree = (ev.moduleName == QStringLiteral("nvidia") ||
                      ev.moduleName == QStringLiteral("nvidia_drm") ||
                      ev.moduleName == QStringLiteral("nvidia_modeset") ||
                      ev.moduleName == QStringLiteral("nvidia_uvm"));
      ev.inTree = !ev.outOfTree;
      if (ev.moduleAvailable && !ev.targetKernelRelease.isEmpty()) {
        ev.vermagic = ev.targetKernelRelease + QStringLiteral(" SMP preempt");
        ev.vermagicKernelRelease = ev.targetKernelRelease;
        ev.vermagicMatchesTarget = true;
      }
      const QString overrideSig =
          qEnvironmentVariable("RO_CONTROL_MODULE_SIGNING_OVERRIDE").trimmed();
      if (!overrideSig.isEmpty()) {
        const auto sig = HardwareProbe::queryModuleSigningInfo(ev.moduleName);
        ev.signatureReadable = (sig.status != QStringLiteral("unverified"));
        ev.signedModule = sig.signedModule;
        ev.signatureState =
            ev.signatureReadable ? sig.status : QStringLiteral("unreadable");
        ev.signer = sig.signer;
        ev.sigId = sig.sigId;
      } else {
        ev.signatureReadable = false;
        ev.signatureState = QStringLiteral("unreadable");
      }
      if (sb == QStringLiteral("enabled") && ev.loadedInKernel) {
        ev.trustChainVerified = true;
        ev.trustChainState = QStringLiteral("verified_by_kernel_load");
      } else if (sb == QStringLiteral("disabled")) {
        ev.trustChainState =
            QStringLiteral("not_enforced_secure_boot_disabled");
      } else {
        ev.trustChainState = QStringLiteral("unverified");
      }
      return ev;
    };
  }

  if (custom.querySystemDevices) {
    merged.querySystemDevices = custom.querySystemDevices;
  } else if (custom.queryGpus &&
             qEnvironmentVariableIsEmpty("RO_CONTROL_SYSFS_ROOT")) {
    merged.querySystemDevices = [](bool) {
      return QList<HardwareProbe::SystemDeviceDriverRecord>{};
    };
  }

  if (custom.queryFirmware) {
    merged.queryFirmware = custom.queryFirmware;
  } else if (custom.queryGpus) {
    merged.queryFirmware = [](bool) {
      FirmwareProviderSnapshot snap;
      snap.providerStatus = QStringLiteral("unavailable");
      snap.errorMessage =
          QStringLiteral("Firmware provider not configured in fixture.");
      return snap;
    };
  }

  if (custom.queryOemSummary)
    merged.queryOemSummary = custom.queryOemSummary;
  if (custom.queryAiRuntimeSummary)
    merged.queryAiRuntimeSummary = custom.queryAiRuntimeSummary;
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

QString stripRpmEpochAndRelease(const QString &evr) {
  QString s = evr.trimmed();
  const int colon = s.indexOf(QLatin1Char(':'));
  if (colon >= 0) {
    s = s.mid(colon + 1);
  }
  const int dash = s.indexOf(QLatin1Char('-'));
  if (dash > 0) {
    s = s.left(dash);
  }
  return s.trimmed();
}

// Model family is descriptive evidence. It is separate from package or
// distribution support for the exact PCI device.
QString classifyNvidiaArchitectureFamily(const QString &model,
                                         QString *openModuleCompatOut) {
  const QString m = model.toUpper();
  if (m.contains(QStringLiteral("RTX 50"))) {
    if (openModuleCompatOut)
      *openModuleCompatOut = QStringLiteral("supported");
    return QStringLiteral("blackwell");
  }
  if (m.contains(QStringLiteral("RTX 40"))) {
    if (openModuleCompatOut)
      *openModuleCompatOut = QStringLiteral("supported");
    return QStringLiteral("ada_lovelace");
  }
  if (m.contains(QStringLiteral("RTX 30"))) {
    if (openModuleCompatOut)
      *openModuleCompatOut = QStringLiteral("supported");
    return QStringLiteral("ampere");
  }
  if (m.contains(QStringLiteral("RTX 20")) ||
      m.contains(QStringLiteral("GTX 16"))) {
    if (openModuleCompatOut)
      *openModuleCompatOut = QStringLiteral("supported");
    return QStringLiteral("turing");
  }
  if (m.contains(QStringLiteral("GTX 10")) ||
      m.contains(QStringLiteral("GT 1030"))) {
    if (openModuleCompatOut)
      *openModuleCompatOut = QStringLiteral("incompatible");
    return QStringLiteral("pascal");
  }
  if (m.contains(QStringLiteral("GTX 9")) ||
      m.contains(QStringLiteral("GTX 7"))) {
    if (openModuleCompatOut)
      *openModuleCompatOut = QStringLiteral("incompatible");
    return QStringLiteral("maxwell_or_kepler");
  }

  if (openModuleCompatOut)
    *openModuleCompatOut = QStringLiteral("unknown");
  return QStringLiteral("unknown");
}

QString evaluateSecureBootSigningSummary(
    const QString &secureBootState,
    const HardwareProbe::KernelModuleEvidence &ev) {
  if (ev.moduleName.isEmpty() || !ev.moduleAvailable) {
    return QStringLiteral("not_applicable");
  }
  if (ev.builtIn) {
    return QStringLiteral("builtin_in_kernel");
  }
  if (!ev.signatureReadable) {
    return QStringLiteral("signature_unreadable");
  }
  if (ev.signedModule) {
    return QStringLiteral("signed_key_unverified");
  }
  // Module is verified unsigned:
  if (secureBootState == QStringLiteral("enabled")) {
    return QStringLiteral("unsigned_secure_boot_enabled");
  }
  if (secureBootState == QStringLiteral("disabled")) {
    return QStringLiteral("unsigned_sb_disabled");
  }
  return QStringLiteral("unsigned_sb_unknown");
}

QString
classifyPhysicalVerification(const HardwareProbe::SystemPlatformInfo &platform,
                             bool isVirtualDevice) {
  if (isVirtualDevice ||
      platform.executionEnvironment == QStringLiteral("virtual_machine") ||
      platform.executionEnvironment == QStringLiteral("container") ||
      !platform.virtualMachineType.isEmpty() ||
      !platform.containerType.isEmpty()) {
    return QStringLiteral("virtual_or_vm_observed");
  }
  if (platform.executionEnvironment == QStringLiteral("bare_metal")) {
    return QStringLiteral("pending_physical_verification");
  }
  return QStringLiteral("unverified");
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

GraphicsComponentInfo buildPackageComponent(
    const QString &id, const QString &category, const QString &packageName,
    const HardwareProbe::RpmPackageSnapshot &rpmSnap,
    const QHash<QString, QVariantMap> &candidateVersions, bool required,
    const QString &missingReason, bool updateDataStale = false) {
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

  if (!updateDataStale) {
    const QString candidate = candidateVersions.value(packageName)
                                  .value(QStringLiteral("version"))
                                  .toString();
    if (!candidate.isEmpty()) {
      comp.availableVersion = candidate;
    }
  }

  if (!comp.installed) {
    comp.status =
        required ? QStringLiteral("missing") : QStringLiteral("not_applicable");
    comp.reason = missingReason;
    return comp;
  }

  if (!updateDataStale && !comp.availableVersion.isEmpty() &&
      !comp.installedVersion.isEmpty() &&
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
      QStringLiteral("xorg-x11-drv-nvidia-cuda"),
      QStringLiteral("egl-wayland"),
      // Shared Mesa & Vulkan stack (AMD / Intel / Wayland)
      QStringLiteral("mesa-dri-drivers"),
      QStringLiteral("mesa-vulkan-drivers"),
      QStringLiteral("mesa-va-drivers"),
      QStringLiteral("mesa-libGL"),
      QStringLiteral("mesa-libEGL"),
      QStringLiteral("vulkan-loader"),
      QStringLiteral("intel-media-driver"),
      // Optional compute runtime packages (strictly informational / separate)
      QStringLiteral("rocm-hip"),
      QStringLiteral("hip-runtime-amd"),
      QStringLiteral("intel-compute-runtime"),
      QStringLiteral("oneapi-level-zero"),
      // Firmware & kernel headers
      QStringLiteral("linux-firmware"),
      QStringLiteral("amd-gpu-firmware"),
      QStringLiteral("intel-gpu-firmware"),
      QStringLiteral("iwlwifi-mvm-firmware"),
      QStringLiteral("realtek-firmware"),
      QStringLiteral("kernel-devel"),
      QStringLiteral("ro-kernel-stable-devel"),
      QStringLiteral("ro-kernel-experimental-devel"),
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

QJsonObject DriverStateAssessment::toJson() const {
  return QJsonObject{
      {QStringLiteral("deviceDetected"), deviceDetected},
      {QStringLiteral("activeDriverIdentified"), activeDriverIdentified},
      {QStringLiteral("kernelModuleAvailable"), kernelModuleAvailable},
      {QStringLiteral("kernelModuleLoaded"), kernelModuleLoaded},
      {QStringLiteral("driverBoundToDevice"), driverBoundToDevice},
      {QStringLiteral("driverPackageInstalled"), driverPackageInstalled},
      {QStringLiteral("driverVersionVerified"), driverVersionVerified},
      {QStringLiteral("updateDataAvailable"), updateDataAvailable},
      {QStringLiteral("updateDataStale"), updateDataStale},
      {QStringLiteral("runningKernelCompatibility"),
       runningKernelCompatibility},
      {QStringLiteral("pendingKernelPreflight"), pendingKernelPreflight},
      {QStringLiteral("secureBootAndSigningState"), secureBootAndSigningState},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("postRebootVerificationPending"),
       postRebootVerificationPending},
      {QStringLiteral("physicalVerificationState"), physicalVerificationState},
  };
}

QVariantMap DriverStateAssessment::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject DriverActionPlan::toJson() const {
  return QJsonObject{
      {QStringLiteral("planId"), planId},
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("deviceModel"), deviceModel},
      {QStringLiteral("driverId"), driverId},
      {QStringLiteral("actionType"), actionType},
      {QStringLiteral("currentVersion"), currentVersion},
      {QStringLiteral("targetPackage"), targetPackage},
      {QStringLiteral("targetVersion"), targetVersion},
      {QStringLiteral("packageSource"), packageSource},
      {QStringLiteral("repositoryId"), repositoryId},
      {QStringLiteral("architectureCompatibility"), architectureCompatibility},
      {QStringLiteral("distributionCompatibility"), distributionCompatibility},
      {QStringLiteral("requiredDependencies"),
       QJsonArray::fromStringList(requiredDependencies)},
      {QStringLiteral("kernelRequirement"), kernelRequirement},
      {QStringLiteral("secureBootRequirement"), secureBootRequirement},
      {QStringLiteral("authorizationRequirement"), authorizationRequirement},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("rebootReason"), rebootReason},
      {QStringLiteral("preflightStatus"), preflightStatus},
      {QStringLiteral("preflightNotes"),
       QJsonArray::fromStringList(preflightNotes)},
      {QStringLiteral("postVerificationRequirements"),
       QJsonArray::fromStringList(postVerificationRequirements)},
      {QStringLiteral("rollbackCapability"), rollbackCapability},
      {QStringLiteral("rollbackLimitations"), rollbackLimitations},
      {QStringLiteral("executionBoundary"), executionBoundary},
      {QStringLiteral("targetFresh"), targetFresh},
  };
}

QVariantMap DriverActionPlan::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SystemDeviceDriverEntry::toJson() const {
  return QJsonObject{
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("busType"), busType},
      {QStringLiteral("busAddress"), busAddress},
      {QStringLiteral("hardwareClass"), hardwareClass},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("model"), model},
      {QStringLiteral("subsystemName"), subsystemName},
      {QStringLiteral("activeDriver"), activeDriver},
      {QStringLiteral("kernelModule"), kernelModule},
      {QStringLiteral("driverVersion"), driverVersion},
      {QStringLiteral("managementTier"), managementTier},
      {QStringLiteral("firmwareStatus"), firmwareStatus},
      {QStringLiteral("firmwareRequirement"), firmwareRequirement},
      {QStringLiteral("oemBrand"), oemBrand},
      {QStringLiteral("oemModel"), oemModel},
      {QStringLiteral("requiredModules"),
       QJsonArray::fromStringList(requiredModules)},
      {QStringLiteral("packageOrToolRequirement"), packageOrToolRequirement},
      {QStringLiteral("controlCapability"), controlCapability},
      {QStringLiteral("stateAssessment"), stateAssessment.toJson()},
      {QStringLiteral("notes"), QJsonArray::fromStringList(notes)},
  };
}

QVariantMap SystemDeviceDriverEntry::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject DriverOperationHistoryEntry::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("timestampUtcMs"), timestampUtcMs},
      {QStringLiteral("operation"), operation},
      {QStringLiteral("target"), target},
      {QStringLiteral("stage"), stage},
      {QStringLiteral("status"), status},
      {QStringLiteral("errorCategory"), errorCategory},
      {QStringLiteral("summary"), summary},
      {QStringLiteral("rebootRequired"), rebootRequired},
  };
}

QVariantMap DriverOperationHistoryEntry::toVariantMap() const {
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
      {QStringLiteral("drmCard"), drmCard},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("model"), model},
      {QStringLiteral("gpuClass"), gpuClass},
      {QStringLiteral("driverModel"), driverModel},
      {QStringLiteral("managementTier"), managementTier},
      {QStringLiteral("kernelDriver"), kernelDriver},
      {QStringLiteral("kernelModule"), kernelModule},
      {QStringLiteral("kernelModuleAvailable"), kernelModuleAvailable},
      {QStringLiteral("kernelModuleLoaded"), kernelModuleLoaded},
      {QStringLiteral("kernelModuleVerified"), kernelModuleVerified},
      {QStringLiteral("driverBoundToDevice"), driverBoundToDevice},
      {QStringLiteral("kernelModuleType"), kernelModuleType},
      {QStringLiteral("driverVersion"), driverVersion},
      {QStringLiteral("driverVersionVerified"), driverVersionVerified},
      {QStringLiteral("graphicsStackVersion"), graphicsStackVersion},
      {QStringLiteral("firmwareStatus"), firmwareStatus},
      {QStringLiteral("firmwareDetails"), firmwareDetails},
      {QStringLiteral("distroCompatibility"), distroCompatibility},
      {QStringLiteral("kernelCompatibility"), kernelCompatibility},
      {QStringLiteral("pendingKernelPreflight"), pendingKernelPreflight},
      {QStringLiteral("compatibilityReasons"),
       QJsonArray::fromStringList(compatibilityReasons)},
      {QStringLiteral("compatibilityUncertainties"),
       QJsonArray::fromStringList(compatibilityUncertainties)},
      {QStringLiteral("updateStatus"), updateStatus},
      {QStringLiteral("availableUpdateVersion"), availableUpdateVersion},
      {QStringLiteral("stateAssessment"), stateAssessment.toJson()},
      {QStringLiteral("runningModuleEvidence"), runningModuleEvidence.toJson()},
      {QStringLiteral("pendingModuleEvidence"), pendingModuleEvidence.toJson()},
      {QStringLiteral("computeRuntimeEvidence"),
       QJsonObject::fromVariantMap(computeRuntimeEvidence)},
      {QStringLiteral("components"), compArr},
      {QStringLiteral("missingComponents"),
       QJsonArray::fromStringList(missingComponents)},
      {QStringLiteral("supportedActions"), actionArr},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("postRebootVerificationPending"),
       postRebootVerificationPending},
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
  QJsonArray devArr;
  for (const auto &d : deviceInventory) {
    devArr.append(d.toJson());
  }
  QJsonArray planArr;
  for (const auto &p : actionPlans) {
    planArr.append(p.toJson());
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
      {QStringLiteral("inventoryQueryDurationMs"), inventoryQueryDurationMs},
      {QStringLiteral("lastUpdateCheckUtcMs"), lastUpdateCheckUtcMs},
      {QStringLiteral("updateDataStale"), updateDataStale},
      {QStringLiteral("updateCheckSource"), updateCheckSource},
      {QStringLiteral("updateCheckState"), updateCheckState},
      {QStringLiteral("updateCheckError"), updateCheckError},
      {QStringLiteral("gpus"), gpuArr},
      {QStringLiteral("deviceInventory"), devArr},
      {QStringLiteral("actionPlans"), planArr},
      {QStringLiteral("notifications"), notifArr},
      {QStringLiteral("roStoreRecommendations"), recArr},
      {QStringLiteral("roStoreBoundary"), roStoreBoundary.toJson()},
      {QStringLiteral("repositories"),
       QJsonArray::fromVariantList(repositories)},
      {QStringLiteral("compatibility"), compatibility.toJson()},
      {QStringLiteral("kernelMatrix"),
       QJsonObject::fromVariantMap(kernelMatrix)},
      {QStringLiteral("securitySigningMatrix"),
       QJsonObject::fromVariantMap(securitySigningMatrix)},
      {QStringLiteral("firmware"), firmware.toJson()},
      {QStringLiteral("anyUpdateAvailable"), anyUpdateAvailable},
      {QStringLiteral("anyRebootRequired"), anyRebootRequired},
      {QStringLiteral("postRebootVerificationPending"),
       postRebootVerificationPending},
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

  if (m_nvidiaInstaller && m_nvidiaInstaller->transactionManager()) {
    connect(m_nvidiaInstaller->transactionManager(),
            &DriverTransactionManager::stateChanged, this,
            &DriverCenter::syncTransactionHistoryFromManager,
            Qt::UniqueConnection);
    syncTransactionHistoryFromManager();
  }
}

void DriverCenter::attachEcosystemBackends(OemCenter *oemCenter,
                                           AiRuntimeCenter *aiRuntimeCenter) {
  m_oemCenter = oemCenter;
  m_aiRuntimeCenter = aiRuntimeCenter;
}

void DriverCenter::setProbeHooks(const DriverProbeHooks &hooks) {
  m_hooks = hooks;
}

void DriverCenter::setUpdateCacheTtlMs(qint64 ttlMs) {
  m_updateCacheTtlMs = ttlMs < 0 ? 0 : ttlMs;
}

void DriverCenter::setFirmwareCacheTtlMs(qint64 ttlMs) {
  m_firmwareProvider->setCacheTtlMs(ttlMs);
}

QVariantList DriverCenter::gpus() const {
  QVariantList out;
  out.reserve(m_snapshot.gpus.size());
  for (const auto &g : m_snapshot.gpus) {
    out.append(g.toVariantMap());
  }
  return out;
}

QVariantList DriverCenter::deviceInventory() const {
  QVariantList out;
  out.reserve(m_snapshot.deviceInventory.size());
  for (const auto &d : m_snapshot.deviceInventory) {
    out.append(d.toVariantMap());
  }
  return out;
}

QVariantList DriverCenter::actionPlans() const {
  QVariantList out;
  out.reserve(m_snapshot.actionPlans.size());
  for (const auto &p : m_snapshot.actionPlans) {
    out.append(p.toVariantMap());
  }
  return out;
}

QVariantList DriverCenter::transactionHistory() const {
  QVariantList out;
  out.reserve(m_history.size());
  for (const auto &h : m_history) {
    out.append(h.toVariantMap());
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

void DriverCenter::recordOperationHistory(
    const DriverOperationHistoryEntry &entry) {
  m_history.prepend(entry);
  while (m_history.size() > kMaxOperationHistory) {
    m_history.removeLast();
  }
  emit historyChanged();
}

void DriverCenter::syncTransactionHistoryFromManager() {
  if (!m_nvidiaInstaller || !m_nvidiaInstaller->transactionManager()) {
    return;
  }
  const auto *tx = m_nvidiaInstaller->transactionManager();
  if (tx->active() || !tx->hasVisibleStatus()) {
    return;
  }
  const QString opId = tx->operationId();
  const QString stageId = tx->stageId();
  const QString errCat = tx->errorCategoryId();
  const QString fp = QStringLiteral("%1|%2|%3|%4")
                         .arg(opId, stageId, errCat, tx->errorMessage());
  if (fp == m_lastRecordedTxFingerprint) {
    return;
  }
  m_lastRecordedTxFingerprint = fp;

  DriverOperationHistoryEntry item;
  item.id = QStringLiteral("tx-%1").arg(m_history.size() + 1);
  item.timestampUtcMs = mergeHooks(m_hooks, m_firmwareProvider).nowUtcMs();
  item.operation = tx->operationLabel();
  item.target = tx->targetVersion().isEmpty() ? QStringLiteral("NVIDIA")
                                              : tx->targetVersion();
  item.stage = tx->failedStageId().isEmpty() ? stageId : tx->failedStageId();
  item.errorCategory = errCat;
  item.rebootRequired = tx->rebootRequired();

  if (errCat == QStringLiteral("authorization_denied")) {
    item.status = QStringLiteral("authorization_denied");
  } else if (stageId == QStringLiteral("canceled") ||
             errCat == QStringLiteral("user_canceled") ||
             errCat == QStringLiteral("authorization_canceled")) {
    item.status = QStringLiteral("canceled");
  } else if (tx->partialState()) {
    item.status = QStringLiteral("partial_failure");
  } else if (stageId == QStringLiteral("failed")) {
    item.status = QStringLiteral("failed");
  } else if (tx->rebootRequired()) {
    item.status = QStringLiteral("reboot_required");
  } else {
    item.status = QStringLiteral("completed");
  }

  item.summary = !tx->errorMessage().isEmpty() ? tx->errorMessage()
                                               : tx->systemStateSummary();
  recordOperationHistory(item);
}

QVariantMap
DriverCenter::verifyHardwareTargetFreshness(const QString &hardwareId) const {
  if (hardwareId.trimmed().isEmpty()) {
    return {{QStringLiteral("fresh"), false},
            {QStringLiteral("status"), QStringLiteral("invalid_target")},
            {QStringLiteral("reason"),
             QStringLiteral("Empty hardware identifier.")}};
  }

  const UniversalGpuDriverInfo *capturedGpu = nullptr;
  for (const auto &g : m_snapshot.gpus) {
    if (g.hardwareId == hardwareId) {
      capturedGpu = &g;
      break;
    }
  }
  if (!capturedGpu) {
    return {{QStringLiteral("fresh"), false},
            {QStringLiteral("status"), QStringLiteral("unknown_target")},
            {QStringLiteral("reason"),
             QStringLiteral("Target '%1' is not present in the current "
                            "snapshot.")
                 .arg(hardwareId)}};
  }

  const auto hooks = mergeHooks(m_hooks, m_firmwareProvider);
  const auto liveGpus = hooks.queryGpus(true);
  for (const auto &live : liveGpus) {
    if (live.hardwareId != hardwareId) {
      continue;
    }
    const bool vendorMatch =
        capturedGpu->vendorId.isEmpty() || live.vendorId.isEmpty()
            ? (capturedGpu->vendor.compare(live.vendor, Qt::CaseInsensitive) ==
               0)
            : (capturedGpu->vendorId.compare(live.vendorId,
                                             Qt::CaseInsensitive) == 0);
    const bool deviceMatch =
        capturedGpu->deviceId.isEmpty() || live.deviceId.isEmpty() ||
        (capturedGpu->deviceId.compare(live.deviceId, Qt::CaseInsensitive) ==
         0);
    if (!vendorMatch || !deviceMatch) {
      return {{QStringLiteral("fresh"), false},
              {QStringLiteral("status"), QStringLiteral("identity_changed")},
              {QStringLiteral("reason"),
               QStringLiteral("Hardware device at '%1' changed PCI vendor or "
                              "device identity; refresh inventory first.")
                   .arg(hardwareId)}};
    }
    const bool drmCardRenumbered = !capturedGpu->drmCard.isEmpty() &&
                                   !live.drmCard.isEmpty() &&
                                   capturedGpu->drmCard != live.drmCard;
    return {{QStringLiteral("fresh"), true},
            {QStringLiteral("status"), drmCardRenumbered
                                           ? QStringLiteral("drm_index_changed")
                                           : QStringLiteral("verified")},
            {QStringLiteral("drmCardChanged"), drmCardRenumbered},
            {QStringLiteral("previousDrmCard"), capturedGpu->drmCard},
            {QStringLiteral("currentDrmCard"), live.drmCard},
            {QStringLiteral("activeDriver"), live.driver}};
  }

  return {{QStringLiteral("fresh"), false},
          {QStringLiteral("status"), QStringLiteral("device_removed")},
          {QStringLiteral("reason"),
           QStringLiteral("Hardware target '%1' is no longer present on the "
                          "bus.")
               .arg(hardwareId)}};
}

QVariantMap DriverCenter::requestRoStorePackageHandoff(const QString &packageId,
                                                       bool confirmed,
                                                       bool background) {
  const auto hooks = mergeHooks(m_hooks, m_firmwareProvider);
  const qint64 nowMs = hooks.nowUtcMs();
  for (auto recommendation : m_snapshot.roStoreRecommendations) {
    if (recommendation.packageId != packageId)
      continue;

    // Verify hardware target freshness before handoff when tied to a GPU.
    if (!recommendation.hardwareId.isEmpty()) {
      const QVariantMap freshness =
          verifyHardwareTargetFreshness(recommendation.hardwareId);
      if (!freshness.value(QStringLiteral("fresh")).toBool()) {
        DriverOperationHistoryEntry hist;
        hist.id = QStringLiteral("handoff-%1").arg(m_history.size() + 1);
        hist.timestampUtcMs = nowMs;
        hist.operation = QStringLiteral("RO Store Handoff");
        hist.target = packageId;
        hist.stage = QStringLiteral("target_freshness");
        hist.status = QStringLiteral("handoff_failed");
        hist.errorCategory =
            freshness.value(QStringLiteral("status")).toString();
        hist.summary = freshness.value(QStringLiteral("reason")).toString();
        recordOperationHistory(hist);
        return {{QStringLiteral("status"), QStringLiteral("stale_target")},
                {QStringLiteral("message"), hist.summary},
                {QStringLiteral("success"), false},
                {QStringLiteral("searchPackageId"), packageId}};
      }
    }

    const auto age = nowMs - m_snapshot.lastUpdateCheckUtcMs;
    if (m_snapshot.lastUpdateCheckUtcMs <= 0 || age < 0 ||
        age >= m_updateCacheTtlMs) {
      recommendation.verificationStatus = QStringLiteral("unverified");
    }
    const auto record = [this, packageId, nowMs](const QVariantMap &out) {
      DriverOperationHistoryEntry hist;
      hist.id = QStringLiteral("handoff-%1").arg(m_history.size() + 1);
      hist.timestampUtcMs = nowMs;
      hist.operation = QStringLiteral("RO Store Handoff");
      hist.target = packageId;
      hist.stage = out.value(QStringLiteral("status")).toString();
      hist.status = out.value(QStringLiteral("success")).toBool()
                        ? (hist.stage == QStringLiteral("opened")
                               ? QStringLiteral("handoff_opened")
                               : QStringLiteral("handoff_launched"))
                        : QStringLiteral("handoff_failed");
      hist.summary = out.value(QStringLiteral("message")).toString();
      recordOperationHistory(hist);
    };
    if (background)
      return m_store.openInBackground(
          recommendation, confirmed, this,
          [this, record](const QVariantMap &result) {
            record(result);
            emit roStoreHandoffFinished(result);
          });
    const auto out = m_store.open(recommendation, confirmed);
    record(out);
    return out;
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
    state.transactionPartialState = tx->partialState();
    state.transactionOperation = tx->operationId();
    state.transactionPhase = tx->stageId();
    state.transactionFailedStage = tx->failedStageId();
    state.transactionErrorCategory = tx->errorCategoryId();
    state.transactionErrorMessage = tx->errorMessage();
    state.transactionMessage = tx->systemStateSummary();
    state.transactionPreflight = tx->preflightChecks();
  }
  return state;
}

QVariantMap DriverCenter::captureOemSummary() const {
  if (m_hooks.queryOemSummary) {
    return m_hooks.queryOemSummary();
  }
  if (!m_oemCenter) {
    return {};
  }
  return {{QStringLiteral("identity"), m_oemCenter->identity()},
          {QStringLiteral("activeProvider"), m_oemCenter->activeProvider()},
          {QStringLiteral("tools"), m_oemCenter->tools()},
          {QStringLiteral("capabilities"), m_oemCenter->capabilities()}};
}

QVariantMap DriverCenter::captureAiSummary() const {
  if (m_hooks.queryAiRuntimeSummary) {
    return m_hooks.queryAiRuntimeSummary();
  }
  if (!m_aiRuntimeCenter) {
    return {};
  }
  return {{QStringLiteral("runtimes"), m_aiRuntimeCenter->runtimes()}};
}

DriverCenterSnapshot DriverCenter::buildSnapshot(
    const DriverProbeHooks &hooks, const NvidiaStateSnapshot &nvState,
    const QVariantMap &oemSummary, const QVariantMap &aiSummary,
    const FirmwareProviderSnapshot &firmwareSnap,
    const QVariantMap &updateCandidates, qint64 lastUpdateCheckMs,
    const QString &updateSource, const QString &updateState,
    const QString &updateError, bool forceHardwareRefresh,
    const RoStoreClient &store, qint64 updateTtlMs) {
  QElapsedTimer queryTimer;
  queryTimer.start();

  DriverCenterSnapshot snap;
  snap.capturedAtUtcMs = hooks.nowUtcMs();
  snap.lastUpdateCheckUtcMs = lastUpdateCheckMs;
  snap.updateCheckSource = updateSource;
  snap.updateCheckError = updateError;
  snap.roStoreBoundary = store.boundary();
  snap.firmware = firmwareSnap;

  const bool hasUpdateTimestamp = (lastUpdateCheckMs > 0);
  const bool isUpdateStale =
      hasUpdateTimestamp &&
      (snap.capturedAtUtcMs < lastUpdateCheckMs ||
       (snap.capturedAtUtcMs - lastUpdateCheckMs) >= updateTtlMs);
  snap.updateDataStale = isUpdateStale;
  snap.updateCheckState =
      (isUpdateStale && (updateState == QStringLiteral("ready") ||
                         updateState == QStringLiteral("partial")))
          ? QStringLiteral("stale")
          : updateState;

  const auto platform = hooks.queryPlatform(forceHardwareRefresh);
  const auto kernelProbe = hooks.queryKernelProbe(forceHardwareRefresh);
  const auto kernelInfo = hooks.queryKernelInfo(forceHardwareRefresh);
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

  const QString pendingKernelRelease = kernelProbe.newerKernelInstalled
                                           ? kernelProbe.latestInstalledKernel
                                           : QString();

  if (kernelProbe.newerKernelInstalled) {
    snap.anyRebootRequired = true;
    snap.postRebootVerificationPending = true;
    snap.rebootReason =
        QStringLiteral("Newer kernel (%1) is installed; running kernel is "
                       "%2.")
            .arg(kernelProbe.latestInstalledKernel, kernelProbe.runningKernel);
  }
  if (nvState.transactionRebootRequired) {
    snap.anyRebootRequired = true;
    snap.postRebootVerificationPending = true;
    if (snap.rebootReason.isEmpty()) {
      snap.rebootReason = QStringLiteral(
          "A recent NVIDIA driver transaction requires a system reboot.");
    }
  }
  // Index optional AI runtime evidence by runtime id ("cuda", "rocm",
  // "intel_level_zero", "intel_oneapi", "vulkan_compute").
  QHash<QString, QVariantMap> aiRuntimesById;
  for (const QVariant &rtVar :
       aiSummary.value(QStringLiteral("runtimes")).toList()) {
    const QVariantMap rtMap = rtVar.toMap();
    const QString rtId = rtMap.value(QStringLiteral("id")).toString();
    if (!rtId.isEmpty()) {
      aiRuntimesById.insert(rtId, rtMap);
    }
  }

  QVariantList signedModuleRows;
  int totalSignedModules = 0;
  int totalUnsignedModules = 0;
  int totalUnreadableModules = 0;
  int totalKernelLoadedVerifiedModules = 0;
  QSet<QString> recordedSigningModules;

  auto recordSigningEvidence =
      [&](const HardwareProbe::KernelModuleEvidence &ev) {
        if (ev.moduleName.isEmpty() || !ev.moduleAvailable ||
            recordedSigningModules.contains(ev.moduleName)) {
          return;
        }
        recordedSigningModules.insert(ev.moduleName);
        signedModuleRows.append(ev.toVariantMap());
        if (ev.builtIn) {
          if (ev.trustChainVerified) {
            ++totalKernelLoadedVerifiedModules;
          }
        } else if (!ev.signatureReadable) {
          ++totalUnreadableModules;
        } else if (ev.signedModule) {
          ++totalSignedModules;
          if (ev.trustChainVerified) {
            ++totalKernelLoadedVerifiedModules;
          }
        } else {
          ++totalUnsignedModules;
        }
      };

  const bool freshUpdateMetadata =
      !isUpdateStale && (updateState == QStringLiteral("ready") ||
                         updateState == QStringLiteral("partial"));

  for (const auto &hw : gpus) {
    UniversalGpuDriverInfo info;
    info.hardwareId = hw.hardwareId;
    info.pciSlot = hw.pciSlot;
    info.drmCard = hw.drmCard;
    info.vendor = hw.vendor;
    info.vendorId = hw.vendorId;
    info.deviceId = hw.deviceId;
    info.model = hw.model.isEmpty() ? hw.rawName : hw.model;
    info.gpuClass =
        hw.gpuClass.isEmpty() ? QStringLiteral("unknown") : hw.gpuClass;

    // Strictly preserve actual sysfs binding: never overwrite empty hw.driver
    // just because a module is loaded in /proc/modules (§5).
    info.kernelDriver = hw.driver.trimmed();
    info.driverBoundToDevice = !info.kernelDriver.isEmpty();
    info.kernelModule = hw.kernelModule.trimmed().isEmpty()
                            ? info.kernelDriver
                            : hw.kernelModule.trimmed();

    info.distroCompatibility = platform.distroId.isEmpty()
                                   ? QStringLiteral("unknown")
                                   : (fedoraDistro ? QStringLiteral("supported")
                                                   : QStringLiteral("limited"));
    if (!fedoraDistro && !platform.distroId.isEmpty()) {
      info.compatibilityReasons.append(QStringLiteral(
          "Primary package/driver model targets Fedora; non-Fedora distro uses "
          "read-only inspection."));
    }

    info.stateAssessment.deviceDetected = true;
    info.stateAssessment.activeDriverIdentified = info.driverBoundToDevice;
    info.stateAssessment.driverBoundToDevice = info.driverBoundToDevice;
    info.stateAssessment.updateDataAvailable = freshUpdateMetadata;
    info.stateAssessment.updateDataStale = isUpdateStale;
    info.stateAssessment.physicalVerificationState =
        classifyPhysicalVerification(platform, info.gpuClass ==
                                                   QStringLiteral("virtual"));

    if (!info.kernelModule.isEmpty()) {
      info.runningModuleEvidence = hooks.queryModuleEvidence(
          info.kernelModule, kernelProbe.runningKernel, secureBootState);
      info.kernelModuleLoaded = hooks.isModuleLoaded(info.kernelModule) ||
                                info.runningModuleEvidence.loadedInKernel;
      info.kernelModuleAvailable =
          info.kernelModuleLoaded || info.runningModuleEvidence.moduleAvailable;
      info.kernelModuleVerified =
          info.driverBoundToDevice && info.kernelModuleAvailable;
      recordSigningEvidence(info.runningModuleEvidence);
    } else {
      info.kernelModuleAvailable = false;
      info.kernelModuleLoaded = false;
      info.kernelModuleVerified = false;
      info.unverifiedAspects.append(
          QStringLiteral("No active kernel driver is bound to this GPU."));
    }

    info.compatibilityUncertainties.append(QStringLiteral(
        "No external kernel compatibility database is bundled; compatibility "
        "reflects live host inspection."));

    if (kernelProbe.newerKernelInstalled) {
      info.rebootRequired = true;
      info.postRebootVerificationPending = true;
      info.rebootReason = snap.rebootReason;
    }

    // ─── NVIDIA Provider ────────────────────────────────────────────────────
    if (isNvidiaGpu(hw)) {
      info.driverModel = QStringLiteral("nvidia_out_of_tree");
      info.providerId = QStringLiteral("nvidia.driver");
      info.managementTier = fedoraDistro
                                ? QStringLiteral("managed_transaction")
                                : QStringLiteral("read_only_inventory");

      const bool hasPropPkg =
          rpmSnap.installedPackages.contains(QStringLiteral("akmod-nvidia"));
      const bool hasOpenPkg = rpmSnap.installedPackages.contains(
          QStringLiteral("akmod-nvidia-open"));
      const bool hasUserspacePkg = rpmSnap.installedPackages.contains(
          QStringLiteral("xorg-x11-drv-nvidia"));

      const auto nvidiaModEv = hooks.queryModuleEvidence(
          QStringLiteral("nvidia"), kernelProbe.runningKernel, secureBootState);
      const bool nvidiaLoaded =
          hooks.isModuleLoaded(QStringLiteral("nvidia")) ||
          nvidiaModEv.loadedInKernel || nvState.driverLoaded;
      const bool nvidiaAvailable = nvidiaLoaded || nvidiaModEv.moduleAvailable;
      const bool boundToNvidia =
          (info.kernelDriver == QStringLiteral("nvidia"));
      const bool boundToNouveau =
          (info.kernelDriver == QStringLiteral("nouveau"));

      // When GPU is unbound, still expose nvidia module inspection so we can
      // separate "module available/loaded" from "driver bound to device" (§5).
      if (info.kernelModule.isEmpty() &&
          (nvidiaAvailable || hasPropPkg || hasOpenPkg)) {
        info.runningModuleEvidence = nvidiaModEv;
        info.kernelModuleAvailable = nvidiaAvailable;
        info.kernelModuleLoaded = nvidiaLoaded;
        info.kernelModuleVerified = false; // Not bound to device!
        recordSigningEvidence(nvidiaModEv);
      } else if (boundToNvidia) {
        info.runningModuleEvidence = nvidiaModEv;
        info.kernelModuleAvailable = nvidiaAvailable;
        info.kernelModuleLoaded = nvidiaLoaded;
        info.kernelModuleVerified = nvidiaAvailable;
        recordSigningEvidence(nvidiaModEv);
      }

      info.stateAssessment.driverPackageInstalled = hasPropPkg || hasOpenPkg ||
                                                    hasUserspacePkg ||
                                                    nvState.packageInstalled;

      if (boundToNouveau) {
        info.kernelModuleType = QStringLiteral("nouveau");
      } else if (hasOpenPkg && !hasPropPkg) {
        info.kernelModuleType = QStringLiteral("open");
      } else if (hasPropPkg && !hasOpenPkg) {
        info.kernelModuleType = QStringLiteral("proprietary");
      } else if (hasPropPkg && hasOpenPkg) {
        info.kernelModuleType = QStringLiteral("mixed");
      } else if (nvState.installedSource == QStringLiteral("open-source")) {
        info.kernelModuleType = QStringLiteral("open");
      } else if (nvState.installedSource == QStringLiteral("closed-source")) {
        info.kernelModuleType = QStringLiteral("proprietary");
      } else {
        info.kernelModuleType = QStringLiteral("unknown");
      }

      const QString liveModVersion =
          !nvState.driverVersion.isEmpty()
              ? nvState.driverVersion
              : (!nvidiaModEv.moduleVersion.isEmpty()
                     ? nvidiaModEv.moduleVersion
                     : hooks.queryModuleVersion(QStringLiteral("nvidia"),
                                                forceHardwareRefresh));
      const QString userspacePkgEvr = rpmSnap.installedVersions.value(
          QStringLiteral("xorg-x11-drv-nvidia"));
      const QString userspaceBaseVer = stripRpmEpochAndRelease(userspacePkgEvr);

      info.driverVersion =
          !liveModVersion.isEmpty() ? liveModVersion : userspacePkgEvr;
      info.driverVersionVerified =
          !liveModVersion.isEmpty() && boundToNvidia && nvidiaLoaded;

      QString userspaceKernelAlignment = QStringLiteral("unverified");
      if (!liveModVersion.isEmpty() && !userspaceBaseVer.isEmpty()) {
        if (stripRpmEpochAndRelease(liveModVersion) == userspaceBaseVer) {
          userspaceKernelAlignment = QStringLiteral("matched");
        } else {
          userspaceKernelAlignment = QStringLiteral("mismatch_reboot_required");
          info.rebootRequired = true;
          info.postRebootVerificationPending = true;
          snap.anyRebootRequired = true;
          snap.postRebootVerificationPending = true;
          if (info.rebootReason.isEmpty()) {
            info.rebootReason =
                QStringLiteral(
                    "Loaded NVIDIA kernel module (%1) differs from installed "
                    "userspace package (%2); reboot required.")
                    .arg(liveModVersion, userspaceBaseVer);
          }
          if (snap.rebootReason.isEmpty()) {
            snap.rebootReason = info.rebootReason;
          }
          info.compatibilityReasons.append(info.rebootReason);
        }
      }

      QString openModuleCompatibility;
      const QString archFamily = classifyNvidiaArchitectureFamily(
          info.model, &openModuleCompatibility);
      if (openModuleCompatibility == QStringLiteral("incompatible") &&
          info.kernelModuleType == QStringLiteral("open")) {
        info.compatibilityReasons.append(
            QStringLiteral("Detected pre-Turing NVIDIA GPU architecture (%1) "
                           "is incompatible "
                           "with akmod-nvidia-open.")
                .arg(archFamily));
      }

      const QString akmodPkg = (info.kernelModuleType == QStringLiteral("open"))
                                   ? QStringLiteral("akmod-nvidia-open")
                                   : QStringLiteral("akmod-nvidia");
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.akmod"), QStringLiteral("nvidia_driver"),
          akmodPkg, rpmSnap, candidateVersions, true,
          QStringLiteral("NVIDIA kernel module package (%1) is not installed.")
              .arg(akmodPkg),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.userspace"), QStringLiteral("nvidia_driver"),
          QStringLiteral("xorg-x11-drv-nvidia"), rpmSnap, candidateVersions,
          true,
          QStringLiteral("NVIDIA userspace driver package is not installed."),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.wayland"), QStringLiteral("wayland"),
          QStringLiteral("egl-wayland"), rpmSnap, candidateVersions, false,
          QStringLiteral(
              "egl-wayland is not installed (recommended for Wayland)."),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("nvidia.vulkan"), QStringLiteral("vulkan"),
          QStringLiteral("vulkan-loader"), rpmSnap, candidateVersions, false,
          QStringLiteral("vulkan-loader is not installed."), isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("kernel.devel"), QStringLiteral("kernel_devel"),
          QStringLiteral("kernel-devel"), rpmSnap, candidateVersions, true,
          QStringLiteral(
              "kernel-devel is required to build akmod-nvidia modules."),
          isUpdateStale));

      info.graphicsStackVersion =
          rpmSnap.installedVersions.value(QStringLiteral("egl-wayland"));

      info.firmwareStatus = QStringLiteral("unverified");
      info.firmwareDetails = QStringLiteral(
          "GPU firmware loading and version require device-specific evidence.");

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
      } else if (openModuleCompatibility == QStringLiteral("incompatible") &&
                 info.kernelModuleType == QStringLiteral("open")) {
        info.kernelCompatibility = QStringLiteral("incompatible");
      } else if (boundToNvidia && nvidiaLoaded &&
                 userspaceKernelAlignment !=
                     QStringLiteral("mismatch_reboot_required")) {
        info.kernelCompatibility = QStringLiteral("supported");
      } else if (boundToNouveau) {
        info.kernelCompatibility = QStringLiteral("limited");
        info.compatibilityReasons.append(QStringLiteral(
            "GPU is currently bound to nouveau instead of the NVIDIA driver."));
      } else if (nvidiaLoaded && !info.driverBoundToDevice) {
        info.kernelCompatibility = QStringLiteral("limited");
        info.compatibilityReasons.append(QStringLiteral(
            "NVIDIA kernel module is loaded, but the GPU PCI device is not "
            "bound to it."));
      } else if (info.stateAssessment.driverPackageInstalled && !nvidiaLoaded) {
        info.kernelCompatibility = QStringLiteral("limited");
        info.compatibilityReasons.append(QStringLiteral(
            "NVIDIA driver packages are installed, but the nvidia kernel "
            "module is not active."));
      } else {
        info.kernelCompatibility = QStringLiteral("unknown");
      }

      // Pending kernel preflight for out-of-tree NVIDIA module (§11).
      if (!pendingKernelRelease.isEmpty()) {
        info.pendingModuleEvidence = hooks.queryModuleEvidence(
            QStringLiteral("nvidia"), pendingKernelRelease, secureBootState);
        if (info.pendingModuleEvidence.moduleAvailable &&
            info.pendingModuleEvidence.vermagicMatchesTarget &&
            secureBootState == QStringLiteral("disabled")) {
          info.pendingKernelPreflight = QStringLiteral("passed");
        } else if (info.pendingModuleEvidence.moduleAvailable ||
                   kernelInfo.latestKernelDevelPresent) {
          info.pendingKernelPreflight = QStringLiteral("warning");
        } else if (kernelInfo.latestKernelDevelVerified) {
          info.pendingKernelPreflight = QStringLiteral("missing_kernel_devel");
        } else {
          info.pendingKernelPreflight = QStringLiteral("unknown");
        }
      }

      if (nvState.transactionRebootRequired) {
        info.rebootRequired = true;
        info.postRebootVerificationPending = true;
        if (info.rebootReason.isEmpty()) {
          info.rebootReason = QStringLiteral(
              "Driver transaction completed; reboot required to load updated "
              "NVIDIA kernel module.");
        }
      }

      info.providerStatus =
          (boundToNvidia && nvidiaLoaded)
              ? QStringLiteral("ready")
              : (boundToNouveau || nvidiaLoaded || hasPropPkg || hasOpenPkg
                     ? QStringLiteral("degraded")
                     : QStringLiteral("unavailable"));
      if (!nvidiaLoaded) {
        info.errorReasons.append(
            QStringLiteral("NVIDIA kernel module is not currently loaded."));
      } else if (!boundToNvidia) {
        info.errorReasons.append(QStringLiteral(
            "NVIDIA kernel module is not bound to this GPU device."));
      }

      // Read-only CUDA evidence strictly separated from graphics stack (§7).
      const QVariantMap cudaRt = aiRuntimesById.value(QStringLiteral("cuda"));
      const bool hasCudaPkg = rpmSnap.installedPackages.contains(
          QStringLiteral("xorg-x11-drv-nvidia-cuda"));
      const bool nvidiaCtlExists =
          QFileInfo::exists(QStringLiteral("/dev/nvidiactl"));
      const bool nvidiaUvmExists =
          QFileInfo::exists(QStringLiteral("/dev/nvidia-uvm"));
      info.computeRuntimeEvidence = QVariantMap{
          {QStringLiteral("runtimeId"), QStringLiteral("cuda")},
          {QStringLiteral("separatedFromGraphics"), true},
          {QStringLiteral("cudaPackageInstalled"), hasCudaPkg},
          {QStringLiteral("nvidiaCtlNodePresent"), nvidiaCtlExists},
          {QStringLiteral("nvidiaUvmNodePresent"), nvidiaUvmExists},
          {QStringLiteral("status"),
           !cudaRt.isEmpty()
               ? cudaRt.value(QStringLiteral("status")).toString()
               : (hasCudaPkg && boundToNvidia && nvidiaLoaded
                      ? QStringLiteral("driver_package_present_unverified")
                      : QStringLiteral("not_verified"))},
          {QStringLiteral("driverApiVersion"),
           cudaRt.value(QStringLiteral("driverApiVersion")).toString()},
      };

      const bool canMutate = fedoraDistro;
      const QString nonFedoraReason =
          QStringLiteral("Automated NVIDIA DNF driver transactions are only "
                         "supported on Fedora.");
      const bool canOpenMod =
          canMutate && openModuleCompatibility == QStringLiteral("supported");
      const QString openUnsupportedReason =
          !canMutate
              ? nonFedoraReason
              : (openModuleCompatibility == QStringLiteral("incompatible")
                     ? QStringLiteral(
                           "Pre-Turing NVIDIA GPU architecture does not "
                           "support open kernel modules.")
                     : (!canOpenMod
                            ? QStringLiteral("NVIDIA GPU family is unverified.")
                            : QString()));
      info.supportedActions = {
          {QStringLiteral("nvidia.install_proprietary"),
           QStringLiteral("Install Proprietary Driver"),
           QStringLiteral("install"), canMutate, true, true,
           canMutate ? QString() : nonFedoraReason},
          {QStringLiteral("nvidia.install_open"),
           QStringLiteral("Install Open Kernel Modules"),
           QStringLiteral("install"), canOpenMod, true, true,
           openUnsupportedReason},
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
          {QStringLiteral("architectureFamily"), archFamily},
          {QStringLiteral("openKernelModuleCompatibility"),
           openModuleCompatibility},
          {QStringLiteral("userspaceKernelAlignment"),
           userspaceKernelAlignment},
          {QStringLiteral("userspacePackageVersion"), userspacePkgEvr},
          {QStringLiteral("loadedModuleVersion"), liveModVersion},
          {QStringLiteral("nouveauBound"), boundToNouveau},
          {QStringLiteral("nvidiaBound"), boundToNvidia},
          {QStringLiteral("driverSource"), nvState.installedSource},
          {QStringLiteral("secureBootState"), secureBootState},
          {QStringLiteral("sessionType"), nvState.sessionType},
          {QStringLiteral("waylandSession"), nvState.waylandSession},
          {QStringLiteral("transactionActive"), nvState.transactionActive},
          {QStringLiteral("transactionOperation"),
           nvState.transactionOperation},
          {QStringLiteral("transactionPhase"), nvState.transactionPhase},
          {QStringLiteral("transactionFailedStage"),
           nvState.transactionFailedStage},
          {QStringLiteral("transactionErrorCategory"),
           nvState.transactionErrorCategory},
          {QStringLiteral("transactionErrorMessage"),
           nvState.transactionErrorMessage},
          {QStringLiteral("transactionMessage"), nvState.transactionMessage},
          {QStringLiteral("transactionRebootRequired"),
           nvState.transactionRebootRequired},
      };

      if (!isUpdateStale && nvState.updaterAvailable &&
          !nvState.updaterLatestVersion.isEmpty()) {
        info.availableUpdateVersion = nvState.updaterLatestVersion;
      }
    }
    // ─── AMD Provider ───────────────────────────────────────────────────────
    else if (isAmdGpu(hw)) {
      info.driverModel = QStringLiteral("amd_in_tree_mesa");
      info.providerId = QStringLiteral("amd.driver");
      info.managementTier = fedoraDistro
                                ? QStringLiteral("package_guidance")
                                : QStringLiteral("read_only_inventory");
      info.kernelModuleType = info.kernelDriver.isEmpty()
                                  ? QStringLiteral("unknown")
                                  : info.kernelDriver;

      info.components.append(buildPackageComponent(
          QStringLiteral("amd.mesa_dri"), QStringLiteral("mesa"),
          QStringLiteral("mesa-dri-drivers"), rpmSnap, candidateVersions, true,
          QStringLiteral("mesa-dri-drivers is missing; 3D acceleration may be "
                         "unavailable."),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.mesa_vulkan"), QStringLiteral("vulkan"),
          QStringLiteral("mesa-vulkan-drivers"), rpmSnap, candidateVersions,
          true,
          QStringLiteral("mesa-vulkan-drivers (RADV) is missing; Vulkan apps "
                         "require it."),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.vulkan_loader"), QStringLiteral("vulkan"),
          QStringLiteral("vulkan-loader"), rpmSnap, candidateVersions, false,
          QStringLiteral("vulkan-loader is not installed."), isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("amd.mesa_va"), QStringLiteral("mesa"),
          QStringLiteral("mesa-va-drivers"), rpmSnap, candidateVersions, false,
          QStringLiteral("mesa-va-drivers is not installed (optional VA-API "
                         "video acceleration)."),
          isUpdateStale));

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
                         "linux-firmware) is missing."),
          isUpdateStale));

      info.stateAssessment.driverPackageInstalled =
          rpmSnap.installedPackages.contains(
              QStringLiteral("mesa-dri-drivers")) &&
          (hasAmdFw || hasLinuxFw);
      info.graphicsStackVersion =
          rpmSnap.installedVersions.value(QStringLiteral("mesa-dri-drivers"));
      const auto &moduleEvidence = info.runningModuleEvidence;
      info.driverVersion = moduleEvidence.moduleVersion;
      if (info.driverVersion.isEmpty() && moduleEvidence.inTree &&
          (moduleEvidence.builtIn || moduleEvidence.vermagicMatchesTarget) &&
          !kernelProbe.runningKernel.isEmpty()) {
        info.driverVersion =
            QStringLiteral("in-tree (%1)").arg(kernelProbe.runningKernel);
      }
      info.driverVersionVerified = info.driverBoundToDevice &&
                                   info.kernelModuleLoaded &&
                                   !info.driverVersion.isEmpty();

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
        const auto amdgpuEv = hooks.queryModuleEvidence(
            QStringLiteral("amdgpu"), kernelProbe.runningKernel,
            secureBootState);
        if (info.kernelModule.isEmpty() && amdgpuEv.moduleAvailable) {
          info.runningModuleEvidence = amdgpuEv;
          info.kernelModuleAvailable = amdgpuEv.moduleAvailable;
          info.kernelModuleLoaded =
              hooks.isModuleLoaded(QStringLiteral("amdgpu")) ||
              amdgpuEv.loadedInKernel;
        }
        info.kernelCompatibility = QStringLiteral("limited");
        info.providerStatus = QStringLiteral("degraded");
        info.errorReasons.append(QStringLiteral(
            "amdgpu kernel driver is not active for this AMD GPU."));
      }

      if (!pendingKernelRelease.isEmpty()) {
        const QString targetMod = info.kernelModule.isEmpty()
                                      ? QStringLiteral("amdgpu")
                                      : info.kernelModule;
        info.pendingModuleEvidence = hooks.queryModuleEvidence(
            targetMod, pendingKernelRelease, secureBootState);
        const auto &pending = info.pendingModuleEvidence;
        info.pendingKernelPreflight =
            pending.builtIn || (pending.vermagicMatchesTarget &&
                                secureBootState == QStringLiteral("disabled"))
                ? QStringLiteral("passed")
            : pending.moduleAvailable ? QStringLiteral("warning")
                                      : QStringLiteral("unknown");
      }

      // ROCm/HIP compute runtime evaluated strictly separately; AMD GPU
      // detection never implies ROCm support (§8).
      const QVariantMap rocmRt = aiRuntimesById.value(QStringLiteral("rocm"));
      const bool kfdPresent = QFileInfo::exists(QStringLiteral("/dev/kfd"));
      const bool hasRocmPkg =
          rpmSnap.installedPackages.contains(QStringLiteral("rocm-hip")) ||
          rpmSnap.installedPackages.contains(QStringLiteral("hip-runtime-amd"));
      info.computeRuntimeEvidence = QVariantMap{
          {QStringLiteral("runtimeId"), QStringLiteral("rocm")},
          {QStringLiteral("separatedFromGraphics"), true},
          {QStringLiteral("rocmProvenByGpuDetection"), false},
          {QStringLiteral("kfdDevicePresent"), kfdPresent},
          {QStringLiteral("rocmPackageInstalled"), hasRocmPkg},
          {QStringLiteral("status"),
           !rocmRt.isEmpty()
               ? rocmRt.value(QStringLiteral("status")).toString()
               : (hasRocmPkg
                      ? QStringLiteral("packages_present_arch_unverified")
                      : QStringLiteral("not_detected"))},
          {QStringLiteral("hardwareEligibility"),
           rocmRt
               .value(QStringLiteral("hardwareEligibility"),
                      QStringLiteral("unverified"))
               .toString()},
      };

      info.notes.append(QStringLiteral(
          "AMD GPUs use the in-tree Linux amdgpu kernel driver and Mesa/Vulkan "
          "userspace packages; no separate proprietary driver installer is "
          "required."));
      info.notes.append(QStringLiteral(
          "ROCm/HIP compute support is evaluated independently from graphics "
          "drivers and is never inferred solely from AMD GPU detection."));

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
          {QStringLiteral("rocmProvenByGpuDetection"), false},
          {QStringLiteral("legacyRadeonActive"),
           info.kernelDriver == QStringLiteral("radeon")},
          {QStringLiteral("mesaVersion"), info.graphicsStackVersion},
          {QStringLiteral("vulkanVersion"),
           rpmSnap.installedVersions.value(
               QStringLiteral("mesa-vulkan-drivers"))},
          {QStringLiteral("vaapiVersion"),
           rpmSnap.installedVersions.value(QStringLiteral("mesa-va-drivers"))},
      };
    }
    // ─── Intel Provider ─────────────────────────────────────────────────────
    else if (isIntelGpu(hw)) {
      info.driverModel = QStringLiteral("intel_in_tree_mesa");
      info.providerId = QStringLiteral("intel.driver");
      info.managementTier = fedoraDistro
                                ? QStringLiteral("package_guidance")
                                : QStringLiteral("read_only_inventory");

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
                         "may be unavailable."),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("intel.mesa_vulkan"), QStringLiteral("vulkan"),
          QStringLiteral("mesa-vulkan-drivers"), rpmSnap, candidateVersions,
          true,
          QStringLiteral("mesa-vulkan-drivers (ANV) is missing; Vulkan apps "
                         "require it."),
          isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("intel.vulkan_loader"), QStringLiteral("vulkan"),
          QStringLiteral("vulkan-loader"), rpmSnap, candidateVersions, false,
          QStringLiteral("vulkan-loader is not installed."), isUpdateStale));
      info.components.append(buildPackageComponent(
          QStringLiteral("intel.media_driver"), QStringLiteral("mesa"),
          QStringLiteral("intel-media-driver"), rpmSnap, candidateVersions,
          false,
          QStringLiteral(
              "intel-media-driver is not installed (optional VA-API video)."),
          isUpdateStale));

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
                         "linux-firmware) is missing."),
          isUpdateStale));

      info.stateAssessment.driverPackageInstalled =
          rpmSnap.installedPackages.contains(
              QStringLiteral("mesa-dri-drivers")) &&
          (hasIntelFw || hasLinuxFw);
      info.graphicsStackVersion =
          rpmSnap.installedVersions.value(QStringLiteral("mesa-dri-drivers"));
      const auto &moduleEvidence = info.runningModuleEvidence;
      info.driverVersion = moduleEvidence.moduleVersion;
      if (info.driverVersion.isEmpty() && moduleEvidence.inTree &&
          (moduleEvidence.builtIn || moduleEvidence.vermagicMatchesTarget) &&
          !kernelProbe.runningKernel.isEmpty()) {
        info.driverVersion =
            QStringLiteral("in-tree (%1)").arg(kernelProbe.runningKernel);
      }
      info.driverVersionVerified = info.driverBoundToDevice &&
                                   info.kernelModuleLoaded &&
                                   !info.driverVersion.isEmpty();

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

      if (!pendingKernelRelease.isEmpty()) {
        const QString targetMod = info.kernelModule.isEmpty()
                                      ? QStringLiteral("i915")
                                      : info.kernelModule;
        info.pendingModuleEvidence = hooks.queryModuleEvidence(
            targetMod, pendingKernelRelease, secureBootState);
        const auto &pending = info.pendingModuleEvidence;
        info.pendingKernelPreflight =
            pending.builtIn || (pending.vermagicMatchesTarget &&
                                secureBootState == QStringLiteral("disabled"))
                ? QStringLiteral("passed")
            : pending.moduleAvailable ? QStringLiteral("warning")
                                      : QStringLiteral("unknown");
      }

      // Level Zero & oneAPI compute runtime strictly separated from graphics
      // (§9).
      const QVariantMap lzRt =
          aiRuntimesById.value(QStringLiteral("intel_level_zero"));
      const QVariantMap oneApiRt =
          aiRuntimesById.value(QStringLiteral("intel_oneapi"));
      const bool hasLzPkg = rpmSnap.installedPackages.contains(
                                QStringLiteral("intel-compute-runtime")) ||
                            rpmSnap.installedPackages.contains(
                                QStringLiteral("oneapi-level-zero"));
      const bool hasOneApiDir =
          QDir(QStringLiteral("/opt/intel/oneapi")).exists();
      info.computeRuntimeEvidence = QVariantMap{
          {QStringLiteral("runtimeId"), QStringLiteral("intel_level_zero")},
          {QStringLiteral("separatedFromGraphics"), true},
          {QStringLiteral("levelZeroPackageInstalled"), hasLzPkg},
          {QStringLiteral("oneApiDirectoryPresent"), hasOneApiDir},
          {QStringLiteral("levelZeroStatus"),
           !lzRt.isEmpty()
               ? lzRt.value(QStringLiteral("status")).toString()
               : (hasLzPkg ? QStringLiteral("packages_present_unverified")
                           : QStringLiteral("not_detected"))},
          {QStringLiteral("oneApiStatus"),
           !oneApiRt.isEmpty()
               ? oneApiRt.value(QStringLiteral("status")).toString()
               : (hasOneApiDir ? QStringLiteral("directory_present_unverified")
                               : QStringLiteral("not_detected"))},
      };

      info.compatibilityUncertainties.append(QStringLiteral(
          "Device model name alone is not used to guarantee unverified Xe or "
          "compute runtime support."));
      info.notes.append(QStringLiteral(
          "Intel GPUs use the in-tree i915 or xe Linux kernel driver with Mesa "
          "and Vulkan userspace packages. Automatic i915/xe switching is "
          "intentionally disabled."));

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
          {QStringLiteral("computeSeparatedFromGraphics"), true},
          {QStringLiteral("mesaVersion"), info.graphicsStackVersion},
          {QStringLiteral("vulkanVersion"),
           rpmSnap.installedVersions.value(
               QStringLiteral("mesa-vulkan-drivers"))},
      };
    }
    // ─── Generic / Virtual / ARM64 DRM GPU ──────────────────────────────────
    else {
      info.driverModel = QStringLiteral("generic_drm");
      info.providerId = QStringLiteral("linux.generic_driver");
      info.managementTier = QStringLiteral("read_only_inventory");
      info.kernelModuleType = info.kernelDriver;
      info.firmwareStatus = QStringLiteral("unknown");
      const auto &moduleEvidence = info.runningModuleEvidence;
      info.driverVersion = moduleEvidence.moduleVersion;
      if (info.driverVersion.isEmpty() && moduleEvidence.inTree &&
          (moduleEvidence.builtIn || moduleEvidence.vermagicMatchesTarget) &&
          !kernelProbe.runningKernel.isEmpty()) {
        info.driverVersion =
            QStringLiteral("in-tree (%1)").arg(kernelProbe.runningKernel);
      }
      info.driverVersionVerified = info.driverBoundToDevice &&
                                   info.kernelModuleLoaded &&
                                   !info.driverVersion.isEmpty();
      info.kernelCompatibility =
          info.kernelDriver.isEmpty()
              ? QStringLiteral("unknown")
              : (info.kernelModuleLoaded ? QStringLiteral("supported")
                                         : QStringLiteral("limited"));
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

    // Populate orthogonal DriverStateAssessment summary fields (§5).
    info.stateAssessment.kernelModuleAvailable = info.kernelModuleAvailable;
    info.stateAssessment.kernelModuleLoaded = info.kernelModuleLoaded;
    info.stateAssessment.driverVersionVerified = info.driverVersionVerified;
    info.stateAssessment.runningKernelCompatibility = info.kernelCompatibility;
    info.stateAssessment.pendingKernelPreflight = info.pendingKernelPreflight;
    info.stateAssessment.secureBootAndSigningState =
        evaluateSecureBootSigningSummary(secureBootState,
                                         info.runningModuleEvidence);
    info.stateAssessment.rebootRequired = info.rebootRequired;
    info.stateAssessment.postRebootVerificationPending =
        info.postRebootVerificationPending;

    // Aggregate missing components, update status, notifications, RO Store
    // recommendations, and structured DriverActionPlan items for this GPU.
    bool hasMissing = false;
    bool hasUpdate = false;
    bool anyUnverified = false;
    int installedTrackedComponents = 0;

    for (const auto &comp : info.components) {
      if (comp.installed) {
        ++installedTrackedComponents;
      }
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

    // Never declare up_to_date when update metadata is stale, absent, or when
    // no tracked RPM package exists for the device (§5).
    if (isUpdateStale) {
      info.updateStatus = hasMissing ? QStringLiteral("missing_components")
                                     : QStringLiteral("stale");
    } else if (hasUpdate || (isNvidiaGpu(hw) && nvState.updaterAvailable &&
                             !nvState.updaterLatestVersion.isEmpty())) {
      info.updateStatus = QStringLiteral("update_available");
      snap.anyUpdateAvailable = true;
    } else if (hasMissing) {
      info.updateStatus = QStringLiteral("missing_components");
    } else if (updateState == QStringLiteral("unavailable") ||
               updateState == QStringLiteral("unsupported") ||
               updateState == QStringLiteral("invalid_response")) {
      info.updateStatus = QStringLiteral("unavailable");
    } else if ((updateState == QStringLiteral("ready") ||
                updateState == QStringLiteral("partial")) &&
               installedTrackedComponents > 0) {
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

  // ─── Non-GPU & OEM Linux Hardware Driver Inventory (§6, §10) ─────────────
  const auto sysDevices = hooks.querySystemDevices(forceHardwareRefresh);
  for (const auto &rawDev : sysDevices) {
    SystemDeviceDriverEntry entry;
    entry.hardwareId = rawDev.hardwareId;
    entry.busType = rawDev.busType;
    entry.busAddress = rawDev.busAddress;
    entry.hardwareClass = rawDev.hardwareClass;
    entry.vendor = rawDev.vendor;
    entry.vendorId = rawDev.vendorId;
    entry.deviceId = rawDev.deviceId;
    entry.model = rawDev.model;
    entry.subsystemName = rawDev.subsystemName;
    entry.activeDriver = rawDev.activeDriver;
    entry.kernelModule = rawDev.kernelModule;
    entry.managementTier = QStringLiteral("read_only_inventory");
    entry.controlCapability = QStringLiteral("read_only");

    entry.stateAssessment.deviceDetected = true;
    entry.stateAssessment.driverBoundToDevice = rawDev.driverBound;
    entry.stateAssessment.activeDriverIdentified = rawDev.driverBound;
    entry.stateAssessment.physicalVerificationState =
        classifyPhysicalVerification(platform, rawDev.isVirtual);

    if (!entry.kernelModule.isEmpty()) {
      const auto modEv = hooks.queryModuleEvidence(
          entry.kernelModule, kernelProbe.runningKernel, secureBootState);
      entry.stateAssessment.kernelModuleLoaded =
          hooks.isModuleLoaded(entry.kernelModule) || modEv.loadedInKernel;
      entry.stateAssessment.kernelModuleAvailable =
          entry.stateAssessment.kernelModuleLoaded || modEv.moduleAvailable;
      entry.driverVersion = modEv.moduleVersion;
      entry.stateAssessment.driverVersionVerified =
          !entry.driverVersion.isEmpty();
      entry.stateAssessment.runningKernelCompatibility =
          entry.stateAssessment.driverBoundToDevice
              ? QStringLiteral("supported")
              : QStringLiteral("limited");
      entry.stateAssessment.secureBootAndSigningState =
          evaluateSecureBootSigningSummary(secureBootState, modEv);
      recordSigningEvidence(modEv);
    } else {
      entry.stateAssessment.runningKernelCompatibility =
          QStringLiteral("unknown");
      entry.stateAssessment.secureBootAndSigningState =
          QStringLiteral("not_applicable");
    }

    snap.deviceInventory.append(entry);
  }

  // Enrich OEM platform entry from OemCenter when vendor identity is known,
  // keeping brand/model, active driver, required modules, external tool, and
  // control capability strictly orthogonal (§10).
  const QVariantMap oemIdentity =
      oemSummary.value(QStringLiteral("identity")).toMap();
  const QVariantMap oemProvider =
      oemSummary.value(QStringLiteral("activeProvider")).toMap();
  const QString oemVendorId =
      oemIdentity.value(QStringLiteral("canonicalVendorId")).toString();
  if (!oemVendorId.isEmpty() && oemVendorId != QStringLiteral("generic")) {
    SystemDeviceDriverEntry oemEntry;
    oemEntry.hardwareId = QStringLiteral("oem:") + oemVendorId;
    oemEntry.busType = QStringLiteral("platform");
    oemEntry.busAddress = oemVendorId;
    oemEntry.hardwareClass = QStringLiteral("oem_platform");
    oemEntry.oemBrand =
        oemIdentity.value(QStringLiteral("canonicalVendorName")).toString();
    oemEntry.oemModel =
        oemIdentity.value(QStringLiteral("productName")).toString();
    oemEntry.vendor = oemEntry.oemBrand;
    oemEntry.model =
        oemEntry.oemModel.isEmpty() ? oemEntry.oemBrand : oemEntry.oemModel;

    const auto loadedDrivers =
        oemProvider.value(QStringLiteral("loadedKernelDrivers")).toStringList();
    oemEntry.requiredModules =
        oemProvider.value(QStringLiteral("expectedKernelDrivers"))
            .toStringList();
    oemEntry.kernelModule =
        oemProvider.value(QStringLiteral("activeKernelDriver")).toString();
    for (const auto &device : snap.deviceInventory) {
      if (device.busType == QStringLiteral("platform") &&
          oemEntry.requiredModules.contains(device.activeDriver) &&
          device.stateAssessment.driverBoundToDevice) {
        oemEntry.activeDriver = device.activeDriver;
        break;
      }
    }

    QStringList externalTools;
    for (const QVariant &tVar :
         oemSummary.value(QStringLiteral("tools")).toList()) {
      const QVariantMap tMap = tVar.toMap();
      const QString pkgId =
          tMap.value(QStringLiteral("packageName")).toString();
      const QString toolId = tMap.value(QStringLiteral("id")).toString();
      externalTools.append(pkgId.isEmpty() || pkgId == QStringLiteral("unknown")
                               ? (toolId + QStringLiteral(" (ROC-INT-001)"))
                               : pkgId);
    }
    oemEntry.packageOrToolRequirement =
        externalTools.join(QStringLiteral(", "));
    oemEntry.firmwareRequirement = QStringLiteral("UEFI/EC platform firmware");
    oemEntry.firmwareStatus = QStringLiteral("unverified");
    oemEntry.managementTier = externalTools.isEmpty()
                                  ? QStringLiteral("read_only_inventory")
                                  : QStringLiteral("package_guidance");
    for (const auto &value :
         oemSummary.value(QStringLiteral("capabilities")).toList()) {
      const auto capability = value.toMap();
      if (capability.value(QStringLiteral("controlMode")).toString() ==
              QStringLiteral("native_control") &&
          capability.value(QStringLiteral("canReuseExistingControl"))
              .toBool()) {
        oemEntry.controlCapability = QStringLiteral("native_control");
        break;
      }
    }

    oemEntry.stateAssessment.deviceDetected = true;
    oemEntry.stateAssessment.activeDriverIdentified =
        !oemEntry.activeDriver.isEmpty();
    oemEntry.stateAssessment.driverBoundToDevice =
        !oemEntry.activeDriver.isEmpty();
    oemEntry.stateAssessment.kernelModuleLoaded =
        !oemEntry.kernelModule.isEmpty() &&
        loadedDrivers.contains(oemEntry.kernelModule);
    oemEntry.stateAssessment.kernelModuleAvailable =
        oemEntry.stateAssessment.kernelModuleLoaded;
    oemEntry.stateAssessment.physicalVerificationState =
        classifyPhysicalVerification(
            platform,
            oemIdentity.value(QStringLiteral("isVirtualMachine")).toBool());
    oemEntry.notes.append(QStringLiteral(
        "OEM brand detection does not assume a proprietary or out-of-tree "
        "driver is required; capabilities depend on model-specific ACPI/WMI "
        "kernel drivers."));
    snap.deviceInventory.append(oemEntry);
  }

  // Enrich RO Store recommendations & build structured DriverActionPlan items
  // (§14, §15).
  QHash<QString, QVariantMap> repoConfigById;
  for (const QVariant &rVar : snap.repositories) {
    const QVariantMap rMap = rVar.toMap();
    repoConfigById.insert(rMap.value(QStringLiteral("id")).toString(), rMap);
  }

  for (auto &rec : snap.roStoreRecommendations) {
    const auto candidate = candidateVersions.value(rec.packageId);
    rec.architecture =
        candidate.value(QStringLiteral("architecture")).toString();
    if (!rec.architecture.isEmpty() && !platform.architecture.isEmpty()) {
      rec.architectureCompatibility =
          rec.architecture == platform.architecture ||
                  rec.architecture == QStringLiteral("noarch")
              ? QStringLiteral("supported")
              : QStringLiteral("incompatible");
    }
    if (!platform.distroId.isEmpty())
      rec.distributionCompatibility = fedoraDistro
                                          ? QStringLiteral("supported")
                                          : QStringLiteral("unsupported");
    rec.repositoryId =
        candidate.value(QStringLiteral("repositoryId")).toString();
    rec.packageSource = rec.repositoryId;
    if (!rec.repositoryId.isEmpty() && !isUpdateStale &&
        lastUpdateCheckMs > 0 && updateState == QStringLiteral("ready")) {
      rec.verificationSource = QStringLiteral("dnf5_repoquery");
      rec.verificationStatus = QStringLiteral("repository_match");
    }

    // Build structured DriverActionPlan for every actionable recommendation.
    DriverActionPlan plan;
    plan.planId = QStringLiteral("plan:%1:%2")
                      .arg(rec.hardwareId.isEmpty() ? QStringLiteral("host")
                                                    : rec.hardwareId,
                           rec.packageId);
    plan.hardwareId = rec.hardwareId;
    plan.targetPackage = rec.packageId;
    plan.currentVersion = rec.installedVersion;
    plan.targetVersion = rec.availableVersion;
    plan.repositoryId = rec.repositoryId;
    plan.packageSource = rec.repositoryId.isEmpty()
                             ? QStringLiteral("distribution_or_unverified")
                             : rec.repositoryId;
    plan.architectureCompatibility = rec.architectureCompatibility;
    plan.distributionCompatibility = rec.distributionCompatibility;

    const UniversalGpuDriverInfo *planGpu = nullptr;
    for (const auto &g : snap.gpus) {
      if (g.hardwareId == rec.hardwareId) {
        planGpu = &g;
        break;
      }
    }
    plan.deviceModel = planGpu ? planGpu->model : rec.hardwareId;
    plan.driverId = planGpu ? planGpu->providerId : QStringLiteral("linux.pkg");
    plan.actionType = rec.installedVersion.isEmpty()
                          ? QStringLiteral("missing_dependency")
                          : QStringLiteral("update");

    const bool isNvidiaPkg =
        rec.packageId.startsWith(QStringLiteral("akmod-nvidia")) ||
        rec.packageId.startsWith(QStringLiteral("xorg-x11-drv-nvidia"));
    if (isNvidiaPkg) {
      plan.requiredDependencies = {QStringLiteral("kernel-devel"),
                                   QStringLiteral("akmods"),
                                   QStringLiteral("dracut")};
      plan.kernelRequirement = QStringLiteral("Matching kernel-devel for %1")
                                   .arg(kernelProbe.runningKernel.isEmpty()
                                            ? QStringLiteral("running kernel")
                                            : kernelProbe.runningKernel);
      plan.secureBootRequirement =
          (secureBootState == QStringLiteral("enabled"))
              ? QStringLiteral("MOK signing key enrollment required under "
                               "active Secure Boot.")
              : QStringLiteral("Standard module build; verify Secure Boot if "
                               "enabled later.");
      plan.authorizationRequirement =
          QStringLiteral("io.github.ProjectRoASD.rocontrol.manage-drivers");
      plan.rebootRequired = true;
      plan.rebootReason = QStringLiteral(
          "Updated NVIDIA kernel module activates after system reboot.");
      plan.executionBoundary = fedoraDistro
                                   ? QStringLiteral("nvidia_transaction_engine")
                                   : QStringLiteral("roc_int_001_pending");
      plan.rollbackCapability =
          QStringLiteral("dnf_remove_or_nouveau_fallback");
      plan.rollbackLimitations = QStringLiteral(
          "Package removal restores fallback display stack after reboot; MOK "
          "UEFI NVRAM state is managed outside ro-Control.");
      plan.postVerificationRequirements = {
          QStringLiteral("Verify PCI driver symlink binds to 'nvidia' after "
                         "reboot."),
          QStringLiteral("Verify /sys/module/nvidia/version matches installed "
                         "userspace package."),
          QStringLiteral("If Secure Boot is enabled, confirm signed module "
                         "loads without Lockdown rejection.")};
    } else {
      plan.kernelRequirement = QStringLiteral("In-tree Linux kernel ABI (%1)")
                                   .arg(kernelProbe.runningKernel);
      plan.secureBootRequirement = QStringLiteral(
          "Uses distribution-signed kernel and userspace packages.");
      plan.authorizationRequirement =
          QStringLiteral("ro_store_unprivileged_handoff");
      plan.rebootRequired =
          (rec.componentCategory == QStringLiteral("firmware"));
      if (plan.rebootRequired) {
        plan.rebootReason = QStringLiteral(
            "Updated device firmware blobs reload on next module load or "
            "reboot.");
      }
      plan.executionBoundary = (snap.roStoreBoundary.contractVerified &&
                                snap.roStoreBoundary.status ==
                                    QStringLiteral("package_handoff_supported"))
                                   ? QStringLiteral("ro_store_navigation1")
                               : snap.roStoreBoundary.available
                                   ? QStringLiteral("ro_store_launch_only")
                                   : QStringLiteral("roc_int_001_pending");
      plan.rollbackCapability = QStringLiteral("dnf_history_or_distro_sync");
      plan.rollbackLimitations = QStringLiteral(
          "Downgrade availability depends on enabled Fedora / RO-ASD RPM "
          "repositories retaining prior package versions.");
      plan.postVerificationRequirements = {
          QStringLiteral("Confirm RPM package EVR after transaction in RO "
                         "Store or DNF."),
          QStringLiteral("Restart affected graphics/compositor session or "
                         "reboot if firmware changed.")};
    }

    // Evaluate preflight status honestly.
    if (!fedoraDistro && !platform.distroId.isEmpty()) {
      plan.preflightStatus = QStringLiteral("blocked");
      plan.preflightNotes.append(
          QStringLiteral("Automated Fedora RPM plan is blocked on non-Fedora "
                         "distribution '%1'.")
              .arg(platform.distroId));
    } else if (isUpdateStale) {
      plan.preflightStatus = QStringLiteral("unverified");
      plan.preflightNotes.append(
          QStringLiteral("Update candidate metadata is stale; refresh update "
                         "check before proceeding."));
    } else if (isNvidiaPkg && !kernelProbe.kernelDevelPresent &&
               kernelProbe.kernelDevelVerified) {
      plan.preflightStatus = QStringLiteral("warning");
      plan.preflightNotes.append(
          QStringLiteral("kernel-devel headers for %1 are missing and must be "
                         "installed with the transaction.")
              .arg(kernelProbe.runningKernel));
    } else if (rec.canOpenPackage()) {
      plan.preflightStatus = QStringLiteral("repository_match");
      plan.preflightNotes.append(
          QStringLiteral("Verified repository match in '%1' (%2).")
              .arg(rec.repositoryId, rec.architecture));
    } else {
      plan.preflightStatus = QStringLiteral("unverified");
      plan.preflightNotes.append(QStringLiteral(
          "Repository candidate version has not been verified in live DNF5 "
          "metadata."));
    }

    if (repoConfigById.contains(rec.repositoryId)) {
      const QVariantMap repoCfg = repoConfigById.value(rec.repositoryId);
      plan.preflightNotes.append(
          QStringLiteral("Repo '%1' local GPG check: %2, metadata GPG: %3.")
              .arg(rec.repositoryId,
                   repoCfg.value(QStringLiteral("packageGpgCheck")).toString(),
                   repoCfg.value(QStringLiteral("repositoryGpgCheck"))
                       .toString()));
    }

    snap.actionPlans.append(plan);
  }

  // Build unified Kernel & Secure Boot matrices (§11, §12).
  snap.kernelMatrix = QVariantMap{
      {QStringLiteral("runningKernel"), kernelProbe.runningKernel},
      {QStringLiteral("architecture"), platform.architecture},
      {QStringLiteral("pendingKernel"), pendingKernelRelease},
      {QStringLiteral("newerKernelInstalled"),
       kernelProbe.newerKernelInstalled},
      {QStringLiteral("installedKernelReleases"),
       kernelProbe.installedKernelReleases},
      {QStringLiteral("kernelProvider"), kernelInfo.kernelProvider},
      {QStringLiteral("roKernelStatus"), kernelInfo.roKernelStatus},
      {QStringLiteral("roKernelBranch"), kernelInfo.roKernelBranch},
      {QStringLiteral("runningKernelDevelPresent"),
       kernelProbe.kernelDevelPresent},
      {QStringLiteral("runningKernelDevelVerified"),
       kernelProbe.kernelDevelVerified},
      {QStringLiteral("runningKernelDevelPath"), kernelProbe.kernelDevelPath},
      {QStringLiteral("pendingKernelDevelPresent"),
       kernelInfo.latestKernelDevelPresent},
      {QStringLiteral("pendingKernelDevelVerified"),
       kernelInfo.latestKernelDevelVerified},
      {QStringLiteral("postBootVerificationRequired"),
       snap.postRebootVerificationPending},
      {QStringLiteral("vermagicNote"),
       QStringLiteral("Release or vermagic alignment is necessary preflight "
                      "evidence, not full runtime hardware verification.")},
  };

  snap.securitySigningMatrix = QVariantMap{
      {QStringLiteral("secureBootState"), secureBootState},
      {QStringLiteral("signedModuleCount"), totalSignedModules},
      {QStringLiteral("unsignedModuleCount"), totalUnsignedModules},
      {QStringLiteral("unreadableModuleCount"), totalUnreadableModules},
      {QStringLiteral("kernelLoadedVerifiedCount"),
       totalKernelLoadedVerifiedModules},
      {QStringLiteral("modules"), signedModuleRows},
      {QStringLiteral("autoMokEnrollmentSupported"), false},
      {QStringLiteral("secureBootBypassSupported"), false},
      {QStringLiteral("policyNote"),
       QStringLiteral("A signed module is only treated as trusted when "
                      "verified by kernel load under active Secure Boot; key "
                      "enrollment is never assumed automatically.")},
  };

  QSet<QString> fingerprints;
  snap.notifications.removeIf([&fingerprints](const auto &notification) {
    if (fingerprints.contains(notification.fingerprint))
      return true;
    fingerprints.insert(notification.fingerprint);
    return false;
  });

  snap.inventoryQueryDurationMs = queryTimer.elapsed();
  return snap;
}

DriverCenterSnapshot DriverCenter::evaluateSnapshot(bool checkUpdates,
                                                    bool refreshMetadata,
                                                    bool forceHardwareRefresh) {
  const DriverProbeHooks hooks = mergeHooks(m_hooks, m_firmwareProvider);
  const qint64 nowMs = hooks.nowUtcMs();

  if (checkUpdates) {
    const bool cacheFresh =
        !refreshMetadata && m_lastUpdateQueryUtcMs > 0 &&
        nowMs >= m_lastUpdateQueryUtcMs &&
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
  const auto oemSummary = captureOemSummary();
  const auto aiSummary = captureAiSummary();
  const auto fwSnap = hooks.queryFirmware(forceHardwareRefresh);
  DriverCenterSnapshot next = buildSnapshot(
      hooks, nvState, oemSummary, aiSummary, fwSnap, m_cachedUpdateCandidates,
      m_lastUpdateQueryUtcMs, m_cachedUpdateSource, m_cachedUpdateState,
      m_cachedUpdateError, forceHardwareRefresh, m_store, m_updateCacheTtlMs);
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

void DriverCenter::setFirmwareBusy(bool busy) {
  if (m_firmwareBusy == busy) {
    return;
  }
  m_firmwareBusy = busy;
  emit firmwareBusyChanged();
}

void DriverCenter::refreshInventory(bool forceRefresh) {
  if (m_busy) {
    return;
  }
  setBusy(true);

  const DriverProbeHooks hooks = mergeHooks(m_hooks, m_firmwareProvider);
  const auto nvState = captureNvidiaState();
  const auto oemSummary = captureOemSummary();
  const auto aiSummary = captureAiSummary();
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
            auto next = result;
            next.firmware = guard->m_snapshot.firmware;
            guard->applySnapshot(next);
            guard->setBusy(false);
          });

  watcher->setFuture(QtConcurrent::run(
      [store = m_store, ttl = m_updateCacheTtlMs, hooks, nvState, oemSummary,
       aiSummary, cachedCandidates, lastCheckMs, cachedSource, cachedState,
       cachedError, forceRefresh]() {
        const FirmwareProviderSnapshot fwSnap;
        return buildSnapshot(hooks, nvState, oemSummary, aiSummary, fwSnap,
                             cachedCandidates, lastCheckMs, cachedSource,
                             cachedState, cachedError, forceRefresh, store,
                             ttl);
      }));
}

void DriverCenter::refreshFirmware(bool forceRefresh) {
  if (m_firmwareBusy) {
    return;
  }
  setFirmwareBusy(true);

  const DriverProbeHooks hooks = mergeHooks(m_hooks, m_firmwareProvider);
  QPointer<DriverCenter> guard(this);
  auto *watcher = new QFutureWatcher<FirmwareProviderSnapshot>(this);
  connect(watcher, &QFutureWatcher<FirmwareProviderSnapshot>::finished, this,
          [guard, watcher]() {
            const auto fwResult = watcher->result();
            watcher->deleteLater();
            if (!guard) {
              return;
            }
            guard->m_snapshot.firmware = fwResult;
            guard->setFirmwareBusy(false);
            emit guard->snapshotChanged();
            emit guard->firmwareRefreshCompleted(fwResult.providerStatus ==
                                                     QStringLiteral("ready"),
                                                 fwResult.providerStatus);
          });

  watcher->setFuture(QtConcurrent::run(
      [hooks, forceRefresh]() { return hooks.queryFirmware(forceRefresh); }));
}

void DriverCenter::checkForUpdates(bool forceRefresh) {
  if (m_busy) {
    return;
  }
  setBusy(true);

  const DriverProbeHooks hooks = mergeHooks(m_hooks, m_firmwareProvider);
  const qint64 nowMs = hooks.nowUtcMs();
  const bool useCache = !forceRefresh && m_lastUpdateQueryUtcMs > 0 &&
                        nowMs >= m_lastUpdateQueryUtcMs &&
                        (nowMs - m_lastUpdateQueryUtcMs) < m_updateCacheTtlMs &&
                        (m_cachedUpdateState == QStringLiteral("ready") ||
                         m_cachedUpdateState == QStringLiteral("partial"));

  const auto nvState = captureNvidiaState();
  const auto oemSummary = captureOemSummary();
  const auto aiSummary = captureAiSummary();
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
        auto next = res.snapshot;
        next.firmware = guard->m_snapshot.firmware;
        guard->applySnapshot(next);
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

  watcher->setFuture(QtConcurrent::run(
      [store = m_store, ttl = m_updateCacheTtlMs, hooks, nvState, oemSummary,
       aiSummary, useCache, forceRefresh, priorCandidates, priorCheckMs,
       priorSource, priorState, priorError]() {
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

        const FirmwareProviderSnapshot fwSnap;
        out.snapshot =
            buildSnapshot(hooks, nvState, oemSummary, aiSummary, fwSnap,
                          out.candidates, out.checkMs, out.source, out.state,
                          out.error, forceRefresh, store, ttl);
        return out;
      }));
}

} // namespace RoControl
