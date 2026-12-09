#include "oemcenter.h"

#include "system/commandrunner.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSet>
#include <QtConcurrent>

namespace RoControl {

namespace {

struct ToolCacheEntry {
  bool installed = false;
  QString version;
  QString serviceStatus;
  qint64 capturedAtUtcMs = 0;
  bool valid = false;
};

QMutex g_oemToolCacheMutex;
QHash<QString, ToolCacheEntry> g_oemToolCache;

struct VendorProfileSpec {
  QString vendorId;
  QString vendorName;
  QString providerId;
  QString displayName;
  QStringList deviceFamilies;
  QStringList kernelDrivers;
  QStringList vendorPlatformPaths; // relative to sysfsRoot
};

const QList<VendorProfileSpec> &vendorProfileSpecs() {
  static const QList<VendorProfileSpec> kSpecs = {
      {
          QStringLiteral("asus"),
          QStringLiteral("ASUS"),
          QStringLiteral("oem.asus"),
          QStringLiteral("ASUS Device Center"),
          {QStringLiteral("ROG"), QStringLiteral("TUF"),
           QStringLiteral("Zenbook"), QStringLiteral("Vivobook"),
           QStringLiteral("ProArt")},
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi"),
           QStringLiteral("asus_armoury")},
          {QStringLiteral("devices/platform/asus-nb-wmi")},
      },
      {
          QStringLiteral("lenovo"),
          QStringLiteral("Lenovo"),
          QStringLiteral("oem.lenovo"),
          QStringLiteral("Lenovo Device Center"),
          {QStringLiteral("ThinkPad"), QStringLiteral("IdeaPad"),
           QStringLiteral("Legion"), QStringLiteral("Yoga"),
           QStringLiteral("ThinkBook")},
          {QStringLiteral("thinkpad_acpi"), QStringLiteral("ideapad_laptop"),
           QStringLiteral("legion_laptop")},
          {QStringLiteral("devices/platform/thinkpad_acpi"),
           QStringLiteral("bus/platform/drivers/ideapad_acpi")},
      },
      {
          QStringLiteral("msi"),
          QStringLiteral("MSI"),
          QStringLiteral("oem.msi"),
          QStringLiteral("MSI Device Center"),
          {QStringLiteral("Stealth"), QStringLiteral("Raider"),
           QStringLiteral("Katana"), QStringLiteral("Prestige"),
           QStringLiteral("Modern"), QStringLiteral("Summit"),
           QStringLiteral("Claw")},
          {QStringLiteral("msi_ec"), QStringLiteral("msi_wmi"),
           QStringLiteral("msi_laptop")},
          {QStringLiteral("devices/platform/msi-ec"),
           QStringLiteral("devices/platform/msi-laptop-pf")},
      },
      {
          QStringLiteral("dell"),
          QStringLiteral("Dell"),
          QStringLiteral("oem.dell"),
          QStringLiteral("Dell Device Center"),
          {QStringLiteral("XPS"), QStringLiteral("Latitude"),
           QStringLiteral("Precision"), QStringLiteral("Inspiron"),
           QStringLiteral("Alienware"), QStringLiteral("G-Series")},
          {QStringLiteral("dell_laptop"), QStringLiteral("dell_wmi"),
           QStringLiteral("dell_smm_hwmon"), QStringLiteral("alienware_wmi")},
          {QStringLiteral("devices/platform/dell-laptop"),
           QStringLiteral("devices/platform/alienware-wmi")},
      },
      {
          QStringLiteral("hp"),
          QStringLiteral("HP"),
          QStringLiteral("oem.hp"),
          QStringLiteral("HP Device Center"),
          {QStringLiteral("EliteBook"), QStringLiteral("ProBook"),
           QStringLiteral("Spectre"), QStringLiteral("Envy"),
           QStringLiteral("OMEN"), QStringLiteral("Victus"),
           QStringLiteral("ZBook")},
          {QStringLiteral("hp_wmi"), QStringLiteral("hp_bioscfg")},
          {QStringLiteral("devices/platform/hp-wmi")},
      },
      {
          QStringLiteral("acer"),
          QStringLiteral("Acer"),
          QStringLiteral("oem.acer"),
          QStringLiteral("Acer Device Center"),
          {QStringLiteral("Predator"), QStringLiteral("Nitro"),
           QStringLiteral("Swift"), QStringLiteral("Aspire"),
           QStringLiteral("TravelMate")},
          {QStringLiteral("acer_wmi")},
          {QStringLiteral("devices/platform/acer-wmi")},
      },
      {
          QStringLiteral("framework"),
          QStringLiteral("Framework"),
          QStringLiteral("oem.framework"),
          QStringLiteral("Framework Device Center"),
          {QStringLiteral("Laptop 13"), QStringLiteral("Laptop 16"),
           QStringLiteral("Desktop")},
          {QStringLiteral("cros_ec"), QStringLiteral("cros_ec_lpcs"),
           QStringLiteral("framework_laptop")},
          {QStringLiteral("class/chromeos/cros_ec"),
           QStringLiteral("devices/platform/framework_laptop")},
      },
  };
  return kSpecs;
}

const VendorProfileSpec *findVendorSpec(const QString &vendorId) {
  for (const auto &spec : vendorProfileSpecs()) {
    if (spec.vendorId == vendorId) {
      return &spec;
    }
  }
  return nullptr;
}

struct CommunityToolSpec {
  QString id;
  QString displayName;
  QString binaryName; // strictly allowlisted fixed binary name
  QString vendorId;
  QStringList deviceFamilies;
  QString serviceName;
  QStringList requiredDrivers; // any of these loaded implies driver readiness
  QStringList capabilities;
  QString packageName;
  QString packageAvailability;
  QString requiredPrivileges;
  QStringList limitations;
};

const QList<CommunityToolSpec> &communityToolSpecs() {
  static const QList<CommunityToolSpec> kTools = {
      {
          QStringLiteral("asusctl"),
          QStringLiteral("asusctl (asus-linux)"),
          QStringLiteral("asusctl"),
          QStringLiteral("asus"),
          {QStringLiteral("ROG"), QStringLiteral("TUF"),
           QStringLiteral("Zenbook"), QStringLiteral("Vivobook"),
           QStringLiteral("ProArt")},
          QStringLiteral("asusd.service"),
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi"),
           QStringLiteral("asus_armoury")},
          {QStringLiteral("platform_performance_profile"),
           QStringLiteral("battery_charge_limit"),
           QStringLiteral("keyboard_backlight"), QStringLiteral("rgb_lighting"),
           QStringLiteral("fan_profile")},
          QStringLiteral("asusctl"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
               "Requires asusd daemon and ASUS WMI/Armoury kernel support."),
           QStringLiteral(
               "Not installed automatically; command integration deferred to "
               "ROC-OEM-002.")},
      },
      {
          QStringLiteral("supergfxctl"),
          QStringLiteral("supergfxctl"),
          QStringLiteral("supergfxctl"),
          QStringLiteral("asus"),
          {QStringLiteral("ROG"), QStringLiteral("TUF"),
           QStringLiteral("Zenbook")},
          QStringLiteral("supergfxd.service"),
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi")},
          {QStringLiteral("graphics_mode"),
           QStringLiteral("mux_render_offload")},
          QStringLiteral("supergfxctl"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
               "Hybrid/MUX switching requires compatible dual-GPU hardware and "
               "supergfxd."),
           QStringLiteral("ro-Control performs read-only inspection only in "
                          "ROC-OEM-001.")},
      },
      {
          QStringLiteral("rog-control-center"),
          QStringLiteral("ROG Control Center"),
          QStringLiteral("rog-control-center"),
          QStringLiteral("asus"),
          {QStringLiteral("ROG"), QStringLiteral("TUF")},
          QStringLiteral("asusd.service"),
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi"),
           QStringLiteral("asus_armoury")},
          {QStringLiteral("fan_profile"), QStringLiteral("rgb_lighting"),
           QStringLiteral("battery_charge_limit")},
          QStringLiteral("asusctl-rog-gui"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Upstream GUI companion for asusd; availability varies by "
              "repository.")},
      },
      {
          QStringLiteral("fw-ectool"),
          QStringLiteral("Framework EC Tool (ectool)"),
          QStringLiteral("ectool"),
          QStringLiteral("framework"),
          {QStringLiteral("Laptop 13"), QStringLiteral("Laptop 16")},
          QString(),
          {QStringLiteral("cros_ec"), QStringLiteral("cros_ec_lpcs"),
           QStringLiteral("framework_laptop")},
          {QStringLiteral("battery_charge_limit"),
           QStringLiteral("fan_profile"),
           QStringLiteral("vendor_power_management")},
          QString(),
          QStringLiteral("unverified"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
              "Direct EC access requires root privileges and cros_ec driver; "
              "package ID is not standardized in Fedora repos.")},
      },
      {
          QStringLiteral("power-profiles-daemon"),
          QStringLiteral("power-profiles-daemon"),
          QStringLiteral("powerprofilesctl"),
          QStringLiteral("generic"),
          {QStringLiteral("Generic Linux")},
          QStringLiteral("power-profiles-daemon.service"),
          {},
          {QStringLiteral("platform_performance_profile")},
          QStringLiteral("power-profiles-daemon"),
          QStringLiteral("available_known_repo"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Provides standard Linux platform performance profiles when "
              "supported by firmware.")},
      },
  };
  return kTools;
}

QString readTrimmed(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  return QString::fromUtf8(f.readAll()).trimmed();
}

bool isAllowlistedToolBinary(const QString &binaryName) {
  static const QSet<QString> kAllowed = {
      QStringLiteral("asusctl"),
      QStringLiteral("supergfxctl"),
      QStringLiteral("rog-control-center"),
      QStringLiteral("ectool"),
      QStringLiteral("powerprofilesctl"),
      QStringLiteral("systemctl"),
  };
  return kAllowed.contains(binaryName);
}

QString extractVersionToken(const QString &output) {
  static const QRegularExpression kVerRe(
      QStringLiteral(R"((\d+\.\d+(?:\.\d+)?(?:[-+][A-Za-z0-9._-]+)?))"));
  const auto match = kVerRe.match(output);
  if (match.hasMatch()) {
    return match.captured(1).trimmed();
  }
  return {};
}

QString probeToolVersionDefault(const QString &binaryName) {
  if (!isAllowlistedToolBinary(binaryName) ||
      !HardwareProbe::isToolAvailable(binaryName)) {
    return {};
  }
  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 1000;
  const auto res = runner.run(binaryName, {QStringLiteral("--version")}, opts);
  const QString combined =
      (res.stdout + QLatin1Char('\n') + res.stderr).trimmed();
  return extractVersionToken(combined);
}

QString probeServiceStatusDefault(const QString &serviceName) {
  if (serviceName.isEmpty()) {
    return QStringLiteral("not_applicable");
  }
  if (!HardwareProbe::isToolAvailable(QStringLiteral("systemctl"))) {
    return QStringLiteral("unknown");
  }
  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 1000;
  const auto res = runner.run(QStringLiteral("systemctl"),
                              {QStringLiteral("is-active"), serviceName}, opts);
  const QString out = res.stdout.trimmed().toLower();
  if (out == QStringLiteral("active")) {
    return QStringLiteral("active");
  }
  if (out == QStringLiteral("inactive") || out == QStringLiteral("failed") ||
      out == QStringLiteral("deactivating")) {
    return QStringLiteral("inactive");
  }
  if (res.stderr.contains(QStringLiteral("could not be found"),
                          Qt::CaseInsensitive) ||
      out == QStringLiteral("not-found")) {
    return QStringLiteral("not_found");
  }
  return QStringLiteral("unknown");
}

QString resolveSysfsRoot(const OemProbeHooks &hooks) {
  if (!hooks.sysfsRoot.trimmed().isEmpty()) {
    return hooks.sysfsRoot.trimmed();
  }
  const QString envRoot =
      qEnvironmentVariable("RO_CONTROL_OEM_SYSFS_ROOT").trimmed();
  if (!envRoot.isEmpty()) {
    return envRoot;
  }
  return QStringLiteral("/sys");
}

bool checkKernelDriverLoaded(const QString &driverName,
                             const QString &sysfsRoot,
                             const OemProbeHooks &hooks) {
  if (hooks.isModuleLoaded) {
    return hooks.isModuleLoaded(driverName);
  }
  if (HardwareProbe::isKernelModuleLoaded(driverName)) {
    return true;
  }
  // Built-in modules may not appear in /proc/modules but do appear in
  // /sys/module/<name>.
  QString altName = driverName;
  altName.replace(QLatin1Char('-'), QLatin1Char('_'));
  return QDir(sysfsRoot + QStringLiteral("/module/") + driverName).exists() ||
         QDir(sysfsRoot + QStringLiteral("/module/") + altName).exists();
}

} // namespace

OemCenter::OemCenter(QObject *parent) : QObject(parent) {}

void OemCenter::setProbeHooks(const OemProbeHooks &hooks) { m_hooks = hooks; }

void OemCenter::setToolCacheTtlMs(qint64 ttlMs) {
  m_toolCacheTtlMs = qMax<qint64>(0, ttlMs);
}

QVariantMap OemCenter::identity() const {
  return m_snapshot.identity.toVariantMap();
}

QVariantMap OemCenter::activeProvider() const {
  return m_snapshot.activeProvider.toVariantMap();
}

QVariantList OemCenter::capabilities() const {
  QVariantList out;
  out.reserve(m_snapshot.activeProvider.capabilities.size());
  for (const auto &cap : m_snapshot.activeProvider.capabilities) {
    out.append(cap.toVariantMap());
  }
  return out;
}

QVariantList OemCenter::tools() const {
  QVariantList out;
  out.reserve(m_snapshot.activeProvider.tools.size());
  for (const auto &tool : m_snapshot.activeProvider.tools) {
    out.append(tool.toVariantMap());
  }
  return out;
}

QVariantList OemCenter::packageRecommendations() const {
  QVariantList out;
  out.reserve(m_snapshot.packageRecommendations.size());
  for (const auto &rec : m_snapshot.packageRecommendations) {
    out.append(rec.toVariantMap());
  }
  return out;
}

QVariantMap OemCenter::roStoreBoundary() const {
  return m_snapshot.roStoreBoundary.toVariantMap();
}

QVariantMap OemCenter::performanceProfile() const {
  return m_snapshot.performanceProfile.toVariantMap();
}

QVariantMap OemCenter::batteryManagement() const {
  return m_snapshot.batteryManagement.toVariantMap();
}

QStringList OemCenter::supportedVendorIds() {
  QStringList ids;
  for (const auto &spec : vendorProfileSpecs()) {
    ids.append(spec.vendorId);
  }
  return ids;
}

void OemCenter::invalidateToolCache() {
  QMutexLocker locker(&g_oemToolCacheMutex);
  g_oemToolCache.clear();
}

OemCenterSnapshot OemCenter::evaluateSnapshot(bool forceRefresh) {
  OemCenterSnapshot snap;
  const qint64 nowMs = m_hooks.nowUtcMs ? m_hooks.nowUtcMs()
                                        : QDateTime::currentMSecsSinceEpoch();
  snap.capturedAtUtcMs = nowMs;

  const QString sysfsRoot = resolveSysfsRoot(m_hooks);

  // 1. Hardware brand & model identity (static DMI cached in HardwareProbe).
  snap.identity =
      m_hooks.queryIdentity
          ? m_hooks.queryIdentity(forceRefresh)
          : HardwareProbe::queryVendorHardwareIdentity(forceRefresh);

  // 2. Select OEM provider (Generic Linux is always the safe fallback).
  const VendorProfileSpec *vendorSpec =
      (!snap.identity.isVirtualMachine && !snap.identity.isCustomBuild &&
       snap.identity.vendorRecognized)
          ? findVendorSpec(snap.identity.canonicalVendorId)
          : nullptr;

  OemProviderDescriptor provider;
  if (vendorSpec) {
    provider.providerId = vendorSpec->providerId;
    provider.vendorId = vendorSpec->vendorId;
    provider.vendorName = vendorSpec->vendorName;
    provider.displayName = vendorSpec->displayName;
    provider.supportedDeviceFamilies = vendorSpec->deviceFamilies;
    provider.isGenericFallback = false;
    provider.dynamicTabEligible = true;
    provider.expectedKernelDrivers = vendorSpec->kernelDrivers;

    for (const QString &drv : vendorSpec->kernelDrivers) {
      if (checkKernelDriverLoaded(drv, sysfsRoot, m_hooks)) {
        provider.loadedKernelDrivers.append(drv);
      }
    }
    if (!provider.loadedKernelDrivers.isEmpty()) {
      provider.activeKernelDriver = provider.loadedKernelDrivers.first();
    }
  } else {
    provider.providerId = QStringLiteral("oem.generic");
    provider.vendorId = QStringLiteral("generic");
    provider.vendorName = QStringLiteral("Generic Linux");
    provider.displayName = QStringLiteral("Generic Linux");
    provider.supportedDeviceFamilies = {QStringLiteral("Generic Linux")};
    provider.isGenericFallback = true;
    provider.dynamicTabEligible = false;
  }

  // 3. Probe community tools (with TTL cache; installed != compatible).
  const bool useGlobalToolCache = !m_hooks.isToolInstalled &&
                                  !m_hooks.queryToolVersion &&
                                  !m_hooks.queryServiceStatus;

  QHash<QString, OemCommunityToolInfo> probedToolsById;
  for (const auto &spec : communityToolSpecs()) {
    const bool matchesVendor = (spec.vendorId == provider.vendorId) ||
                               (spec.vendorId == QStringLiteral("generic"));

    bool installed = false;
    QString version;
    QString serviceStatus = QStringLiteral("unknown");

    if (useGlobalToolCache && !forceRefresh) {
      QMutexLocker locker(&g_oemToolCacheMutex);
      const auto it = g_oemToolCache.constFind(spec.id);
      if (it != g_oemToolCache.constEnd() && it->valid &&
          (nowMs - it->capturedAtUtcMs) < m_toolCacheTtlMs) {
        installed = it->installed;
        version = it->version;
        serviceStatus = it->serviceStatus;
      } else {
        locker.unlock();
        installed = HardwareProbe::isToolAvailable(spec.binaryName);
        if (installed) {
          version = probeToolVersionDefault(spec.binaryName);
        }
        serviceStatus = probeServiceStatusDefault(spec.serviceName);
        locker.relock();
        g_oemToolCache.insert(
            spec.id,
            ToolCacheEntry{installed, version, serviceStatus, nowMs, true});
      }
    } else {
      installed = m_hooks.isToolInstalled
                      ? m_hooks.isToolInstalled(spec.binaryName)
                      : HardwareProbe::isToolAvailable(spec.binaryName);
      if (installed) {
        version = m_hooks.queryToolVersion
                      ? m_hooks.queryToolVersion(spec.binaryName)
                      : probeToolVersionDefault(spec.binaryName);
      }
      serviceStatus = m_hooks.queryServiceStatus
                          ? m_hooks.queryServiceStatus(spec.serviceName)
                          : probeServiceStatusDefault(spec.serviceName);
    }

    // Include tools belonging to the active vendor, generic tools, OR any
    // vendor tool that happens to be installed on the system (so incompatible
    // installed tools are surfaced honestly instead of hidden!).
    if (!matchesVendor && !installed) {
      continue;
    }

    OemCommunityToolInfo info;
    info.id = spec.id;
    info.displayName = spec.displayName;
    info.vendorId = spec.vendorId;
    info.supportedDeviceFamilies = spec.deviceFamilies;
    info.installStatus = installed ? QStringLiteral("installed")
                                   : QStringLiteral("not_installed");
    info.version = version.isEmpty() ? QStringLiteral("unknown") : version;
    info.serviceName = spec.serviceName;
    info.serviceStatus = serviceStatus;
    info.verifiedCapabilities = spec.capabilities;
    info.packageName = spec.packageName;
    info.packageAvailability =
        installed ? QStringLiteral("installed") : spec.packageAvailability;
    info.requiredPrivileges = spec.requiredPrivileges;
    info.supportLimitations = spec.limitations;

    // Evaluate hardware compatibility honestly: installed != compatible.
    if (spec.vendorId == QStringLiteral("generic")) {
      info.hardwareCompatible = true;
      info.compatibilityStatus = QStringLiteral("compatible");
      info.compatibilityReason =
          QStringLiteral("Standard Linux desktop/ACPI interface.");
    } else if (snap.identity.isVirtualMachine) {
      info.hardwareCompatible = false;
      info.compatibilityStatus = QStringLiteral("incompatible_hardware");
      info.compatibilityReason = QStringLiteral(
          "Virtual machine detected; vendor hardware tools do not control "
          "virtualized firmware.");
    } else if (spec.vendorId != snap.identity.canonicalVendorId) {
      info.hardwareCompatible = false;
      info.compatibilityStatus = QStringLiteral("incompatible_hardware");
      info.compatibilityReason =
          QStringLiteral(
              "Tool targets %1 hardware, which does not match detected system "
              "vendor (%2).")
              .arg(spec.vendorId.toUpper(), snap.identity.canonicalVendorName);
    } else {
      bool driverPresent = spec.requiredDrivers.isEmpty();
      for (const QString &drv : spec.requiredDrivers) {
        if (checkKernelDriverLoaded(drv, sysfsRoot, m_hooks)) {
          driverPresent = true;
          break;
        }
      }
      if (driverPresent) {
        info.hardwareCompatible = true;
        info.compatibilityStatus = QStringLiteral("compatible");
        info.compatibilityReason = QStringLiteral(
            "Vendor identity and kernel driver match; physical hardware "
            "behavior remains unverified until tested on device.");
      } else {
        info.hardwareCompatible = false;
        info.compatibilityStatus = QStringLiteral("missing_driver");
        info.compatibilityReason =
            QStringLiteral("Vendor matches, but required kernel driver (%1) is "
                           "not loaded.")
                .arg(spec.requiredDrivers.join(QStringLiteral(", ")));
      }
    }

    provider.tools.append(info);
    probedToolsById.insert(info.id, info);
  }

  // 4. Read-only OEM capability probing via sysfs & existing hybrid graphics.
  const HybridGraphicsInfo hybrid =
      m_hooks.analyzeHybridGraphics ? m_hooks.analyzeHybridGraphics()
                                    : ProviderRegistry::analyzeHybridGraphics();

  // 4a. Platform performance profile
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("platform_performance_profile");
    cap.label = QStringLiteral("Platform Performance Profile");

    const QString profilePath =
        sysfsRoot + QStringLiteral("/firmware/acpi/platform_profile");
    const QString choicesPath =
        sysfsRoot + QStringLiteral("/firmware/acpi/platform_profile_choices");
    const QString current = readTrimmed(profilePath);
    const QString choicesRaw = readTrimmed(choicesPath);
    const QStringList choices = choicesRaw.split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

    const bool ppdActive =
        probedToolsById.contains(QStringLiteral("power-profiles-daemon")) &&
        probedToolsById.value(QStringLiteral("power-profiles-daemon"))
                .serviceStatus == QStringLiteral("active");

    OemPerformanceProfileSnapshot perf;
    perf.currentProfile = current;
    perf.availableProfiles = choices;
    if (!current.isEmpty()) {
      cap.currentValue = current;
      cap.availableValues = choices;
      cap.source = QStringLiteral("sysfs:/sys/firmware/acpi/platform_profile");
      if (ppdActive) {
        cap.access = CapabilityAccess::Mutating;
        cap.status = QStringLiteral("supported");
        cap.canReuseExistingControl = true;
        cap.controlTarget = QStringLiteral("device_management.power_profile");
        cap.reason = QStringLiteral(
            "Managed through existing power-profiles-daemon integration.");
        perf.status = QStringLiteral("supported");
        perf.canControl = true;
        perf.controlTarget = cap.controlTarget;
        perf.reason = cap.reason;
      } else {
        cap.access = CapabilityAccess::ReadOnly;
        cap.status = QStringLiteral("read_only");
        cap.reason = QStringLiteral(
            "ACPI platform_profile detected (read-only; power-profiles-daemon "
            "is not active).");
        perf.status = QStringLiteral("read_only");
        perf.canControl = false;
        perf.reason = cap.reason;
      }
      perf.source = cap.source;
    } else if (ppdActive) {
      cap.access = CapabilityAccess::Mutating;
      cap.status = QStringLiteral("limited");
      cap.source = QStringLiteral("service:power-profiles-daemon");
      cap.canReuseExistingControl = true;
      cap.controlTarget = QStringLiteral("device_management.power_profile");
      cap.reason = QStringLiteral(
          "power-profiles-daemon is active, though ACPI platform_profile sysfs "
          "was not exposed.");
      perf.status = QStringLiteral("limited");
      perf.canControl = true;
      perf.controlTarget = cap.controlTarget;
      perf.source = cap.source;
      perf.reason = cap.reason;
    } else {
      cap.access = CapabilityAccess::ReadOnly;
      cap.status = QStringLiteral("unsupported");
      cap.reason = QStringLiteral(
          "Neither /sys/firmware/acpi/platform_profile nor active "
          "power-profiles-daemon was detected.");
      perf.status = QStringLiteral("unsupported");
      perf.reason = cap.reason;
    }
    provider.capabilities.append(cap);
    snap.performanceProfile = perf;
  }

  // 4b & 4c. Battery charge limit & battery protection
  {
    OemBatteryManagementSnapshot batSnap;
    const QDir psDir(sysfsRoot + QStringLiteral("/class/power_supply"));
    const QStringList entries =
        psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QString batPath;
    for (const QString &entry : entries) {
      const QString candidate = psDir.filePath(entry);
      const QString type = readTrimmed(candidate + QStringLiteral("/type"));
      if (type.compare(QStringLiteral("Battery"), Qt::CaseInsensitive) == 0 ||
          entry.startsWith(QStringLiteral("BAT"))) {
        batSnap.batteryPresent = true;
        batSnap.batteryName = entry;
        batPath = candidate;
        break;
      }
    }

    OemCapabilityInfo limitCap;
    limitCap.id = QStringLiteral("battery_charge_limit");
    limitCap.label = QStringLiteral("Battery Charge Limit");
    limitCap.access = CapabilityAccess::ReadOnly;

    OemCapabilityInfo protCap;
    protCap.id = QStringLiteral("battery_protection");
    protCap.label = QStringLiteral("Battery Protection Mode");
    protCap.access = CapabilityAccess::ReadOnly;

    if (!batSnap.batteryPresent) {
      limitCap.status = QStringLiteral("unsupported");
      limitCap.reason = QStringLiteral("No battery power supply detected.");
      protCap.status = QStringLiteral("unsupported");
      protCap.reason = QStringLiteral("No battery power supply detected.");
      batSnap.chargeLimitStatus = QStringLiteral("unsupported");
      batSnap.protectionStatus = QStringLiteral("unsupported");
      batSnap.reason = QStringLiteral("No battery detected on this system.");
    } else {
      const QString endRaw = readTrimmed(
          batPath + QStringLiteral("/charge_control_end_threshold"));
      const QString stopRaw =
          readTrimmed(batPath + QStringLiteral("/charge_stop_threshold"));
      const QString startRaw = readTrimmed(
          batPath + QStringLiteral("/charge_control_start_threshold"));

      const QString effectiveEnd = !endRaw.isEmpty() ? endRaw : stopRaw;
      bool endOk = false;
      const int endVal = effectiveEnd.toInt(&endOk);
      if (endOk && endVal >= 0 && endVal <= 100) {
        batSnap.chargeEndThreshold = endVal;
        batSnap.chargeLimitStatus = QStringLiteral("read_only");
        batSnap.source =
            QStringLiteral("sysfs:power_supply/%1").arg(batSnap.batteryName);
        limitCap.status = QStringLiteral("read_only");
        limitCap.currentValue = QStringLiteral("%1%").arg(endVal);
        limitCap.source = batSnap.source;
        limitCap.reason = QStringLiteral(
            "Detected kernel charge threshold (read-only in ROC-OEM-001).");
      } else {
        batSnap.chargeLimitStatus = QStringLiteral("unsupported");
        limitCap.status = QStringLiteral("unsupported");
        limitCap.reason = QStringLiteral(
            "Battery does not expose charge_control_end_threshold or "
            "charge_stop_threshold.");
      }

      bool startOk = false;
      const int startVal = startRaw.toInt(&startOk);
      if (startOk && startVal >= 0 && startVal <= 100) {
        batSnap.chargeStartThreshold = startVal;
      }

      // Battery protection / conservation mode
      const QString chargeBehaviour =
          readTrimmed(batPath + QStringLiteral("/charge_behaviour"));
      const QString chargeTypes =
          readTrimmed(batPath + QStringLiteral("/charge_types"));
      const QString ideapadCons = readTrimmed(
          sysfsRoot + QStringLiteral("/bus/platform/drivers/ideapad_acpi/"
                                     "VPC2004:00/conservation_mode"));
      if (!ideapadCons.isEmpty()) {
        batSnap.protectionStatus = QStringLiteral("read_only");
        batSnap.protectionMode = ideapadCons == QStringLiteral("1")
                                     ? QStringLiteral("Conservation Mode On")
                                     : QStringLiteral("Conservation Mode Off");
        protCap.status = QStringLiteral("read_only");
        protCap.currentValue = batSnap.protectionMode;
        protCap.source = QStringLiteral("sysfs:ideapad_acpi/conservation_mode");
      } else if (!chargeBehaviour.isEmpty()) {
        batSnap.protectionStatus = QStringLiteral("read_only");
        batSnap.protectionMode = chargeBehaviour;
        protCap.status = QStringLiteral("read_only");
        protCap.currentValue = chargeBehaviour;
        protCap.source =
            QStringLiteral("sysfs:power_supply/%1/charge_behaviour")
                .arg(batSnap.batteryName);
      } else if (!chargeTypes.isEmpty()) {
        batSnap.protectionStatus = QStringLiteral("read_only");
        batSnap.protectionMode = chargeTypes;
        protCap.status = QStringLiteral("read_only");
        protCap.currentValue = chargeTypes;
        protCap.source = QStringLiteral("sysfs:power_supply/%1/charge_types")
                             .arg(batSnap.batteryName);
      } else {
        batSnap.protectionStatus = QStringLiteral("unsupported");
        protCap.status = QStringLiteral("unsupported");
        protCap.reason = QStringLiteral(
            "No kernel battery conservation/protection interface found.");
      }
    }
    provider.capabilities.append(limitCap);
    provider.capabilities.append(protCap);
    snap.batteryManagement = batSnap;
  }

  // 4d. Fan profiles (read-only detection; strictly separate from
  // FanController)
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("fan_profile");
    cap.label = QStringLiteral("OEM Fan Profiles");
    cap.access = CapabilityAccess::ReadOnly;

    const QString asusThrottle = readTrimmed(
        sysfsRoot +
        QStringLiteral(
            "/devices/platform/asus-nb-wmi/throttle_thermal_policy"));
    const QString thinkpadFan = readTrimmed(
        sysfsRoot +
        QStringLiteral("/devices/platform/thinkpad_acpi/fan_level"));
    const QString msiFanMode = readTrimmed(
        sysfsRoot + QStringLiteral("/devices/platform/msi-ec/fan_mode"));

    if (!asusThrottle.isEmpty()) {
      static const QHash<QString, QString> kAsusModes = {
          {QStringLiteral("0"), QStringLiteral("Balanced")},
          {QStringLiteral("1"), QStringLiteral("Performance / Turbo")},
          {QStringLiteral("2"), QStringLiteral("Silent")},
      };
      cap.status = QStringLiteral("read_only");
      cap.currentValue = kAsusModes.value(asusThrottle, asusThrottle);
      cap.source = QStringLiteral("sysfs:asus-nb-wmi/throttle_thermal_policy");
      cap.reason = QStringLiteral(
          "Read-only OEM thermal/fan policy (does not alter FanController).");
    } else if (!thinkpadFan.isEmpty()) {
      cap.status = QStringLiteral("read_only");
      cap.currentValue = thinkpadFan;
      cap.source = QStringLiteral("sysfs:thinkpad_acpi/fan_level");
    } else if (!msiFanMode.isEmpty()) {
      cap.status = QStringLiteral("read_only");
      cap.currentValue = msiFanMode;
      cap.source = QStringLiteral("sysfs:msi-ec/fan_mode");
    } else if (!provider.loadedKernelDrivers.isEmpty()) {
      cap.status = QStringLiteral("unavailable");
      cap.reason = QStringLiteral("Vendor driver (%1) is loaded, but no OEM "
                                  "fan profile sysfs node was "
                                  "exposed.")
                       .arg(provider.activeKernelDriver);
    } else {
      cap.status = QStringLiteral("unsupported");
      cap.reason =
          QStringLiteral("No vendor-specific fan profile interface detected.");
    }
    provider.capabilities.append(cap);
  }

  // 4e. Hardware temperature sensors (hwmon / thermal_zone)
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("hardware_temperature_sensors");
    cap.label = QStringLiteral("Hardware Temperature Sensors");
    cap.access = CapabilityAccess::ReadOnly;

    int sensorCount = 0;
    const QDir hwmonDir(sysfsRoot + QStringLiteral("/class/hwmon"));
    for (const QString &entry :
         hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      const QDir devDir(hwmonDir.filePath(entry));
      const QStringList temps =
          devDir.entryList({QStringLiteral("temp*_input")}, QDir::Files);
      sensorCount += static_cast<int>(temps.size());
    }
    if (sensorCount == 0) {
      const QDir thermalDir(sysfsRoot + QStringLiteral("/class/thermal"));
      const QStringList zones =
          thermalDir.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs);
      sensorCount = static_cast<int>(zones.size());
    }

    if (sensorCount > 0) {
      cap.status = QStringLiteral("read_only");
      cap.currentValue = QStringLiteral("%1 sensor(s)").arg(sensorCount);
      cap.source = QStringLiteral("sysfs:/sys/class/hwmon");
    } else {
      cap.status = QStringLiteral("unavailable");
      cap.reason =
          QStringLiteral("No readable hwmon or thermal_zone sensors detected.");
    }
    provider.capabilities.append(cap);
  }

  // 4f & 4g. Keyboard backlight & RGB lighting
  {
    OemCapabilityInfo kbdCap;
    kbdCap.id = QStringLiteral("keyboard_backlight");
    kbdCap.label = QStringLiteral("Keyboard Backlight");
    kbdCap.access = CapabilityAccess::ReadOnly;

    OemCapabilityInfo rgbCap;
    rgbCap.id = QStringLiteral("rgb_lighting");
    rgbCap.label = QStringLiteral("RGB / Aura Lighting");
    rgbCap.access = CapabilityAccess::ReadOnly;

    const QDir ledsDir(sysfsRoot + QStringLiteral("/class/leds"));
    const QStringList ledEntries =
        ledsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &led : ledEntries) {
      const QString lower = led.toLower();
      const QString ledPath = ledsDir.filePath(led);
      if (lower.contains(QStringLiteral("kbd_backlight"))) {
        const QString brightness =
            readTrimmed(ledPath + QStringLiteral("/brightness"));
        const QString maxBrightness =
            readTrimmed(ledPath + QStringLiteral("/max_brightness"));
        kbdCap.status = QStringLiteral("read_only");
        kbdCap.currentValue =
            (!brightness.isEmpty() && !maxBrightness.isEmpty())
                ? QStringLiteral("%1 / %2").arg(brightness, maxBrightness)
                : QStringLiteral("Detected");
        kbdCap.source = QStringLiteral("sysfs:/sys/class/leds/%1").arg(led);
      }
      if (lower.contains(QStringLiteral("rgb")) ||
          lower.contains(QStringLiteral("aura")) ||
          QFileInfo::exists(ledPath + QStringLiteral("/multi_intensity"))) {
        rgbCap.status = QStringLiteral("read_only");
        rgbCap.currentValue = led;
        rgbCap.source = QStringLiteral("sysfs:/sys/class/leds/%1").arg(led);
      }
    }

    if (kbdCap.status != QStringLiteral("read_only")) {
      kbdCap.status = QStringLiteral("unsupported");
      kbdCap.reason =
          QStringLiteral("No keyboard backlight LED class device detected.");
    }
    if (rgbCap.status != QStringLiteral("read_only")) {
      rgbCap.status = QStringLiteral("unsupported");
      rgbCap.reason =
          QStringLiteral("No multicolor/RGB LED sysfs interface detected.");
    }
    provider.capabilities.append(kbdCap);
    provider.capabilities.append(rgbCap);
  }

  // 4h & 4i. Graphics operating mode & MUX / Render offload (reusing hybrid
  // graphics probe + read-only vendor sysfs)
  {
    OemCapabilityInfo gfxCap;
    gfxCap.id = QStringLiteral("graphics_mode");
    gfxCap.label = QStringLiteral("Graphics Operating Mode");
    gfxCap.access = CapabilityAccess::ReadOnly;

    OemCapabilityInfo muxCap;
    muxCap.id = QStringLiteral("mux_render_offload");
    muxCap.label = QStringLiteral("MUX & Render Offload");
    muxCap.access = CapabilityAccess::ReadOnly;

    if (hybrid.gpuCount > 0) {
      gfxCap.status = QStringLiteral("read_only");
      gfxCap.currentValue = hybrid.topology;
      gfxCap.source = QStringLiteral("hybrid_graphics_probe");
      gfxCap.reason =
          QStringLiteral(
              "Read-only topology detection (%1 session); no automatic GPU "
              "switching.")
              .arg(hybrid.sessionType);
    } else {
      gfxCap.status = QStringLiteral("unknown");
      gfxCap.reason = QStringLiteral("No GPU topology information available.");
    }

    const QString asusMux = readTrimmed(
        sysfsRoot +
        QStringLiteral("/devices/platform/asus-nb-wmi/gpu_mux_mode"));
    const QString asusDgpuDisable = readTrimmed(
        sysfsRoot +
        QStringLiteral("/devices/platform/asus-nb-wmi/dgpu_disable"));
    if (!asusMux.isEmpty()) {
      muxCap.status = QStringLiteral("read_only");
      muxCap.currentValue = asusMux == QStringLiteral("0")
                                ? QStringLiteral("Discrete (MUX)")
                                : QStringLiteral("Hybrid / Optimus");
      muxCap.source = QStringLiteral("sysfs:asus-nb-wmi/gpu_mux_mode");
      muxCap.reason = QStringLiteral(
          "Read-only MUX state; MUX switching is out of scope for "
          "ROC-OEM-001.");
    } else if (!asusDgpuDisable.isEmpty()) {
      muxCap.status = QStringLiteral("read_only");
      muxCap.currentValue = asusDgpuDisable == QStringLiteral("1")
                                ? QStringLiteral("dGPU Disabled (Integrated)")
                                : QStringLiteral("dGPU Enabled");
      muxCap.source = QStringLiteral("sysfs:asus-nb-wmi/dgpu_disable");
    } else if (hybrid.isHybrid) {
      muxCap.status = hybrid.renderOffloadStatus == QStringLiteral("supported")
                          ? QStringLiteral("read_only")
                          : QStringLiteral("limited");
      muxCap.currentValue =
          QStringLiteral("Render offload: %1").arg(hybrid.renderOffloadStatus);
      muxCap.source = QStringLiteral("hybrid_graphics_probe");
      muxCap.reason = hybrid.renderOffloadReason;
    } else {
      muxCap.status = QStringLiteral("unsupported");
      muxCap.reason = QStringLiteral(
          "No hybrid GPU topology or hardware MUX interface detected.");
    }

    provider.capabilities.append(gfxCap);
    provider.capabilities.append(muxCap);
  }

  // 4j. Vendor-specific power management
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("vendor_power_management");
    cap.label = QStringLiteral("Vendor Power Management");
    cap.access = CapabilityAccess::ReadOnly;

    bool vendorPlatformExists = false;
    QString foundPath;
    if (vendorSpec) {
      for (const QString &rel : vendorSpec->vendorPlatformPaths) {
        const QString full = sysfsRoot + QLatin1Char('/') + rel;
        if (QFileInfo::exists(full)) {
          vendorPlatformExists = true;
          foundPath = full;
          break;
        }
      }
    }

    if (!provider.loadedKernelDrivers.isEmpty() || vendorPlatformExists) {
      cap.status = QStringLiteral("read_only");
      cap.currentValue = !provider.activeKernelDriver.isEmpty()
                             ? provider.activeKernelDriver
                             : QStringLiteral("Platform ACPI/WMI");
      cap.source =
          !foundPath.isEmpty()
              ? QStringLiteral("sysfs:%1").arg(foundPath)
              : QStringLiteral("kernel:%1").arg(provider.activeKernelDriver);
    } else if (!provider.isGenericFallback) {
      cap.status = QStringLiteral("unavailable");
      cap.reason =
          QStringLiteral("Vendor %1 detected, but none of its Linux kernel "
                         "platform drivers "
                         "(%2) are loaded.")
              .arg(provider.vendorName,
                   provider.expectedKernelDrivers.join(QStringLiteral(", ")));
    } else {
      cap.status = QStringLiteral("unsupported");
      cap.reason = QStringLiteral(
          "Using Generic Linux fallback; no vendor-specific ACPI/EC power "
          "interface active.");
    }
    provider.capabilities.append(cap);
  }

  // 5. Compute provider health, missing dependencies, privileges & unsupported
  // reasons.
  int usableCapCount = 0;
  for (const auto &cap : provider.capabilities) {
    if (cap.status == QStringLiteral("supported") ||
        cap.status == QStringLiteral("read_only") ||
        cap.status == QStringLiteral("limited")) {
      ++usableCapCount;
    } else if (!cap.reason.isEmpty()) {
      provider.unsupportedReasons.append(
          QStringLiteral("%1: %2").arg(cap.label, cap.reason));
    }
  }

  if (!provider.isGenericFallback) {
    if (provider.loadedKernelDrivers.isEmpty()) {
      provider.missingDependencies.append(
          QStringLiteral("Kernel platform driver (%1)")
              .arg(provider.expectedKernelDrivers.join(QStringLiteral(" / "))));
    }
    for (const auto &tool : provider.tools) {
      if (tool.vendorId == provider.vendorId &&
          tool.installStatus != QStringLiteral("installed")) {
        provider.missingDependencies.append(
            QStringLiteral("Optional community tool: %1")
                .arg(tool.displayName));
      }
      if (tool.requiredPrivileges != QStringLiteral("none") &&
          tool.requiredPrivileges != QStringLiteral("unknown") &&
          !provider.requiredPrivileges.contains(tool.requiredPrivileges)) {
        provider.requiredPrivileges.append(tool.requiredPrivileges);
      }
    }

    if (!provider.loadedKernelDrivers.isEmpty() && usableCapCount > 0) {
      provider.status = ProviderStatus::Ready;
      provider.hardwareCompatibility = QStringLiteral("supported");
      provider.statusSummary =
          QStringLiteral(
              "%1 provider active via %2 (%3 read-only/usable capabilities).")
              .arg(provider.vendorName, provider.activeKernelDriver)
              .arg(usableCapCount);
    } else if (usableCapCount > 0) {
      provider.status = ProviderStatus::Degraded;
      provider.hardwareCompatibility = QStringLiteral("limited");
      provider.statusSummary =
          QStringLiteral(
              "%1 hardware identified, but vendor kernel driver is not loaded; "
              "showing standard Linux read-only capabilities.")
              .arg(provider.vendorName);
    } else {
      provider.status = ProviderStatus::Unavailable;
      provider.hardwareCompatibility = QStringLiteral("unverified");
      provider.statusSummary =
          QStringLiteral(
              "%1 hardware identified, but no vendor driver or readable OEM "
              "capabilities were detected.")
              .arg(provider.vendorName);
    }
  } else {
    provider.status =
        usableCapCount > 0 ? ProviderStatus::Ready : ProviderStatus::Degraded;
    provider.hardwareCompatibility = QStringLiteral("limited");
    provider.statusSummary =
        snap.identity.isVirtualMachine
            ? QStringLiteral(
                  "Virtual machine detected; using Generic Linux fallback.")
            : QStringLiteral(
                  "Using Generic Linux fallback (standard ACPI/hwmon/sysfs "
                  "detection).");
  }

  snap.activeProvider = provider;

  // 6. RO-ASD / RO Store package recommendation preparation (honest boundary).
  snap.roStoreBoundary = DriverCenter::evaluateRoStoreBoundary();
  if (!provider.isGenericFallback) {
    for (const auto &tool : provider.tools) {
      if (tool.vendorId != provider.vendorId) {
        continue;
      }
      OemToolPackageRecommendation rec;
      rec.toolId = tool.id;
      rec.packageId = tool.packageName;
      rec.vendorId = tool.vendorId;
      rec.deviceFamily =
          !snap.identity.productFamily.isEmpty()
              ? snap.identity.productFamily
              : tool.supportedDeviceFamilies.join(QStringLiteral(", "));
      rec.packageRequirement = tool.hardwareCompatible
                                   ? QStringLiteral("optional_community_tool")
                                   : QStringLiteral("not_applicable");
      rec.reason =
          tool.hardwareCompatible
              ? QStringLiteral("Provides %1 capabilities for %2 devices.")
                    .arg(tool.verifiedCapabilities.join(QStringLiteral(", ")),
                         provider.vendorName)
              : tool.compatibilityReason;
      rec.compatibilityStatus = tool.compatibilityStatus;
      rec.installStatus = tool.installStatus;
      rec.userConfirmationRequired = true;
      rec.handoffTarget = snap.roStoreBoundary.available
                              ? QStringLiteral("ro-store")
                              : QStringLiteral("unavailable");
      snap.packageRecommendations.append(rec);
    }
  }

  m_snapshot = snap;
  emit snapshotChanged();
  return snap;
}

void OemCenter::refreshAsync(bool forceRefresh) {
  if (m_busy) {
    return;
  }
  m_busy = true;
  emit busyChanged();

  const OemProbeHooks hooks = m_hooks;
  const qint64 ttlMs = m_toolCacheTtlMs;

  auto *watcher = new QFutureWatcher<OemCenterSnapshot>(this);
  connect(watcher, &QFutureWatcher<OemCenterSnapshot>::finished, this,
          [this, watcher]() {
            m_snapshot = watcher->result();
            m_busy = false;
            emit busyChanged();
            emit snapshotChanged();
            watcher->deleteLater();
          });

  watcher->setFuture(QtConcurrent::run([hooks, ttlMs, forceRefresh]() {
    OemCenter worker;
    worker.setProbeHooks(hooks);
    worker.setToolCacheTtlMs(ttlMs);
    return worker.evaluateSnapshot(forceRefresh);
  }));
}

} // namespace RoControl
