#include "ecosystemcenter.h"

#include "drivers/drivercenter.h"
#include "oem/oemcenter.h"
#include "store/repometadata.h"
#include "system/commandrunner.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFutureWatcher>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrentRun>

namespace RoControl {

namespace {

constexpr auto kRoKernelStableRepoUrl =
    "https://github.com/Project-Ro-ASD/Ro-Kernel-Stable";
constexpr auto kRoControlRepoUrl =
    "https://github.com/Project-Ro-ASD/ro-Control";
constexpr auto kRoStoreRepoUrl = "https://github.com/Project-Ro-ASD/Ro-Store";
constexpr auto kRoRepoUrl = "https://github.com/Project-Ro-ASD/Ro-Repo";
constexpr auto kSentinelRepoUrl =
    "https://github.com/sentinel-projects/sentinel";

QString stripEpochPrefix(const QString &evr) {
  const int colon = evr.indexOf(QLatin1Char(':'));
  if (colon > 0 && evr.left(colon) == QStringLiteral("(none)")) {
    return evr.mid(colon + 1);
  }
  return evr;
}

bool isValidRequirementCategory(const QString &cat) {
  static const QSet<QString> kValid = {
      QStringLiteral("driver"),       QStringLiteral("mesa"),
      QStringLiteral("vulkan"),       QStringLiteral("firmware"),
      QStringLiteral("kernel_devel"), QStringLiteral("kernel"),
      QStringLiteral("oem_tool"),     QStringLiteral("system_dependency"),
      QStringLiteral("ai_runtime"),
  };
  return kValid.contains(cat);
}

QString preferredKernelDevelPackage(const HardwareProbe::KernelInfo &ki) {
  if (ki.roKernelStatus == QStringLiteral("verified")) {
    if (ki.roKernelBranch == QStringLiteral("stable"))
      return QStringLiteral("ro-kernel-stable-devel");
    if (ki.roKernelBranch == QStringLiteral("experimental"))
      return QStringLiteral("ro-kernel-experimental-devel");
  }
  return QStringLiteral("kernel-devel");
}

} // namespace

QJsonObject EcosystemComponentStatus::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("name"), name},
      {QStringLiteral("installed"), installed},
      {QStringLiteral("running"), running},
      {QStringLiteral("reachable"), reachable},
      {QStringLiteral("fullyIntegrated"), fullyIntegrated},
      {QStringLiteral("availabilityState"), availabilityState},
      {QStringLiteral("version"), version},
      {QStringLiteral("contractVersion"), contractVersion},
      {QStringLiteral("providerStatus"), providerStatus},
      {QStringLiteral("capabilities"),
       QJsonArray::fromStringList(capabilities)},
      {QStringLiteral("missingDependencies"),
       QJsonArray::fromStringList(missingDependencies)},
      {QStringLiteral("connectionState"), connectionState},
      {QStringLiteral("lastVerifiedUtcMs"), lastVerifiedUtcMs},
      {QStringLiteral("verificationSource"), verificationSource},
      {QStringLiteral("userSummary"), userSummary},
      {QStringLiteral("helpUrl"), helpUrl},
  };
}

QVariantMap EcosystemComponentStatus::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SystemRequirementItem::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("category"), category},
      {QStringLiteral("severity"), severity},
      {QStringLiteral("status"), status},
      {QStringLiteral("title"), title},
      {QStringLiteral("summary"), summary},
      {QStringLiteral("reasons"), QJsonArray::fromStringList(reasons)},
      {QStringLiteral("evidence"), QJsonArray::fromStringList(evidence)},
      {QStringLiteral("uncertainties"),
       QJsonArray::fromStringList(uncertainties)},
      {QStringLiteral("guidance"), guidance},
      {QStringLiteral("packageId"), packageId},
      {QStringLiteral("handoffAvailable"), handoffAvailable},
      {QStringLiteral("helpUrl"), helpUrl},
  };
}

QVariantMap SystemRequirementItem::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject EcosystemSnapshot::toJson() const {
  QJsonArray compArr;
  for (const auto &c : components)
    compArr.append(c.toJson());
  QJsonArray reqArr;
  for (const auto &r : requirements)
    reqArr.append(r.toJson());
  QJsonArray recArr;
  for (const auto &rec : recommendations)
    recArr.append(rec.toJson());
  QJsonArray repoArr;
  for (const auto &repo : repositories)
    repoArr.append(QJsonObject::fromVariantMap(repo.toMap()));

  return QJsonObject{
      {QStringLiteral("schemaVersion"), schemaVersion},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
      {QStringLiteral("kernelInfo"), kernelInfo.toJson()},
      {QStringLiteral("compatibility"), compatibility.toJson()},
      {QStringLiteral("components"), compArr},
      {QStringLiteral("requirements"), reqArr},
      {QStringLiteral("recommendations"), recArr},
      {QStringLiteral("roStoreBoundary"), roStoreBoundary.toJson()},
      {QStringLiteral("repositories"), repoArr},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("rebootReason"), rebootReason},
      {QStringLiteral("attentionCount"), attentionCount},
  };
}

QVariantMap EcosystemSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

EcosystemCenter::EcosystemCenter(QObject *parent, RoStoreClient store)
    : QObject(parent), m_store(std::move(store)) {}

void EcosystemCenter::attachCenters(DriverCenter *driverCenter,
                                    OemCenter *oemCenter) {
  m_driverCenter = driverCenter;
  m_oemCenter = oemCenter;
}

void EcosystemCenter::setProbeHooks(const EcosystemProbeHooks &hooks) {
  m_hooks = hooks;
}

QVariantMap EcosystemCenter::kernelInfo() const {
  return m_snapshot.kernelInfo.toVariantMap();
}

QVariantMap EcosystemCenter::compatibility() const {
  return m_snapshot.compatibility.toJson().toVariantMap();
}

QVariantList EcosystemCenter::components() const {
  QVariantList out;
  for (const auto &c : m_snapshot.components)
    out.append(c.toVariantMap());
  return out;
}

QVariantList EcosystemCenter::requirements() const {
  QVariantList out;
  for (const auto &r : m_snapshot.requirements)
    out.append(r.toVariantMap());
  return out;
}

QVariantList EcosystemCenter::recommendations() const {
  QVariantList out;
  for (const auto &rec : m_snapshot.recommendations)
    out.append(rec.toVariantMap());
  return out;
}

QVariantMap EcosystemCenter::roStoreBoundary() const {
  return m_snapshot.roStoreBoundary.toVariantMap();
}

QVariantList EcosystemCenter::repositories() const {
  return m_snapshot.repositories;
}

QString EcosystemCenter::lastVerifiedDisplay() const {
  if (m_snapshot.capturedAtUtcMs <= 0)
    return QStringLiteral("Never");
  return QDateTime::fromMSecsSinceEpoch(m_snapshot.capturedAtUtcMs)
      .toLocalTime()
      .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

SentinelDetectionResult EcosystemCenter::detectLocalSentinel() {
  SentinelDetectionResult res;
  const QString binPath =
      QStandardPaths::findExecutable(QStringLiteral("sentinel"));
  const QString desktopPath = QStandardPaths::locate(
      QStandardPaths::ApplicationsLocation, QStringLiteral("sentinel.desktop"));
  const QString desktopAltPath = QStandardPaths::locate(
      QStandardPaths::ApplicationsLocation,
      QStringLiteral("org.sentinelprojects.Sentinel.desktop"));

  const auto rpmSnap =
      HardwareProbe::queryRpmPackages({QStringLiteral("sentinel")}, false);
  const bool rpmInstalled =
      rpmSnap.installedPackages.contains(QStringLiteral("sentinel"));

  res.installed = !binPath.isEmpty() || !desktopPath.isEmpty() ||
                  !desktopAltPath.isEmpty() || rpmInstalled;
  if (rpmInstalled) {
    res.version = stripEpochPrefix(
        rpmSnap.installedVersions.value(QStringLiteral("sentinel")));
    res.verificationSource = QStringLiteral("rpm+local_paths");
  } else if (res.installed) {
    res.verificationSource = QStringLiteral("local_paths");
  } else {
    res.verificationSource = QStringLiteral("local_probe");
  }

  if (res.installed) {
    res.capabilities.append(QStringLiteral("installation_detected"));
    // Non-blocking check for running user service only when installed and
    // systemctl is available. Never starts or mutates Sentinel services.
    if (HardwareProbe::isToolAvailable(QStringLiteral("systemctl"))) {
      CommandRunner runner;
      CommandRunner::RunOptions opts;
      opts.timeoutMs = 1500;
      const auto st =
          runner.run(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"), QStringLiteral("is-active"),
                      QStringLiteral("sentinel.service")},
                     opts);
      if (st.success() && st.stdout.trimmed() == QStringLiteral("active")) {
        res.running = true;
        res.reachable = true;
        res.capabilities.append(QStringLiteral("user_service_active"));
      }
    }
  } else {
    res.missingDependencies.append(QStringLiteral("sentinel"));
  }
  return res;
}

struct EcosystemCenter::AttachedSnapshot {
  QList<RoStorePackageRecommendation> driverRecommendations;
  OemCenterSnapshot oem;
};

EcosystemCenter::AttachedSnapshot
EcosystemCenter::captureAttachedSnapshot() const {
  AttachedSnapshot attached;
  if (m_driverCenter)
    attached.driverRecommendations =
        m_driverCenter->snapshot().roStoreRecommendations;
  if (m_oemCenter)
    attached.oem = m_oemCenter->snapshot();
  return attached;
}

EcosystemSnapshot EcosystemCenter::evaluateSnapshot(bool forceRefresh) const {
  return evaluateSnapshot(forceRefresh, captureAttachedSnapshot());
}

EcosystemSnapshot
EcosystemCenter::evaluateSnapshot(bool forceRefresh,
                                  const AttachedSnapshot &attached) const {
  EcosystemSnapshot snap;
  snap.capturedAtUtcMs = m_hooks.nowUtcMs ? m_hooks.nowUtcMs()
                                          : QDateTime::currentMSecsSinceEpoch();

  const auto platform = m_hooks.queryPlatform
                            ? m_hooks.queryPlatform(forceRefresh)
                            : HardwareProbe::queryPlatformInfo(forceRefresh);
  snap.kernelInfo = m_hooks.queryKernelInfo
                        ? m_hooks.queryKernelInfo(forceRefresh)
                        : HardwareProbe::queryKernelInfo(forceRefresh);
  snap.compatibility = m_hooks.evaluateCompatibility
                           ? m_hooks.evaluateCompatibility()
                           : ProviderRegistry::evaluateHardwareCompatibility();
  snap.repositories = m_hooks.queryRepositories ? m_hooks.queryRepositories()
                                                : cachedRoRepoConfiguration();
  snap.roStoreBoundary = m_store.boundary();

  const auto rpmSnap =
      m_hooks.queryRpm
          ? m_hooks.queryRpm({QStringLiteral("ro-store"),
                              QStringLiteral("ro-control"),
                              QStringLiteral("ro-asd-repos"),
                              QStringLiteral("kernel-headers")},
                             forceRefresh)
          : HardwareProbe::queryRpmPackages({QStringLiteral("ro-store"),
                                             QStringLiteral("ro-control"),
                                             QStringLiteral("ro-asd-repos"),
                                             QStringLiteral("kernel-headers")},
                                            forceRefresh);

  // ── 1. ro-Control component ───────────────────────────────────────────────
  {
    EcosystemComponentStatus c;
    c.id = QStringLiteral("ro-control");
    c.name = QStringLiteral("ro-Control");
    c.installed = true;
    c.running = true;
    c.reachable = true;
    c.fullyIntegrated = true;
    c.availabilityState = QStringLiteral("fully_integrated");
    const QString appVer = QCoreApplication::applicationVersion();
    c.version =
        !appVer.isEmpty()
            ? appVer
            : (rpmSnap.installedVersions.contains(QStringLiteral("ro-control"))
                   ? stripEpochPrefix(rpmSnap.installedVersions.value(
                         QStringLiteral("ro-control")))
                   : QStringLiteral("unknown"));
    c.contractVersion = QStringLiteral("Control1 v1");
    c.providerStatus = QStringLiteral("ready");
    c.capabilities = {
        QStringLiteral("hardware_probe"), QStringLiteral("driver_center"),
        QStringLiteral("oem_center"), QStringLiteral("kernel_compatibility"),
        QStringLiteral("diagnostics_json")};
    c.connectionState = QStringLiteral("connected");
    c.lastVerifiedUtcMs = snap.capturedAtUtcMs;
    c.verificationSource = QStringLiteral("local_process");
    c.userSummary = QStringLiteral(
        "ro-Control is active and providing hardware, driver, OEM, and kernel "
        "compatibility diagnostics.");
    c.helpUrl = QString::fromLatin1(kRoControlRepoUrl);
    snap.components.append(c);
  }

  // ── 2. Ro-Store component ─────────────────────────────────────────────────
  {
    EcosystemComponentStatus c;
    c.id = QStringLiteral("ro-store");
    c.name = QStringLiteral("Ro-Store");
    const bool storeInstalled =
        snap.roStoreBoundary.status != QStringLiteral("not_installed");
    c.installed = storeInstalled;
    c.running = false; // Not assumed running without active D-Bus contract
    c.reachable = snap.roStoreBoundary.available;
    c.fullyIntegrated = snap.roStoreBoundary.contractVerified &&
                        snap.roStoreBoundary.capabilities.contains(
                            QStringLiteral("open_package"));
    if (!c.installed) {
      c.availabilityState = QStringLiteral("not_installed");
      c.providerStatus = QStringLiteral("unavailable");
      c.connectionState = QStringLiteral("disconnected");
      c.missingDependencies.append(QStringLiteral("ro-store"));
      c.userSummary = QStringLiteral(
          "Ro-Store is not installed. Package recommendations remain "
          "read-only until Ro-Store is available.");
    } else if (c.fullyIntegrated) {
      c.availabilityState = QStringLiteral("fully_integrated");
      c.providerStatus = QStringLiteral("ready");
      c.connectionState = QStringLiteral("connected");
      c.userSummary = QStringLiteral(
          "Ro-Store is installed and supports direct package handoff.");
    } else if (snap.roStoreBoundary.status ==
                   QStringLiteral("temporarily_unavailable") ||
               snap.roStoreBoundary.status == QStringLiteral("failed") ||
               snap.roStoreBoundary.status ==
                   QStringLiteral("incompatible_contract")) {
      c.availabilityState = QStringLiteral("degraded");
      c.providerStatus = QStringLiteral("degraded");
      c.connectionState = QStringLiteral("fallback_only");
      c.userSummary = snap.roStoreBoundary.reason;
    } else {
      c.availabilityState = c.reachable ? QStringLiteral("reachable")
                                        : QStringLiteral("installed");
      c.providerStatus = QStringLiteral("degraded");
      c.connectionState = QStringLiteral("fallback_only");
      c.userSummary = QStringLiteral(
          "Ro-Store is installed (launch_app_only fallback). Direct package "
          "navigation awaits Ro-Store Navigation1 D-Bus support.");
    }
    if (rpmSnap.installedVersions.contains(QStringLiteral("ro-store"))) {
      c.version = stripEpochPrefix(
          rpmSnap.installedVersions.value(QStringLiteral("ro-store")));
    }
    c.contractVersion =
        snap.roStoreBoundary.contractVerified
            ? QStringLiteral("RoStore.Navigation1 v%1")
                  .arg(snap.roStoreBoundary.contractVersion)
            : QStringLiteral("launch_app_only (Navigation1 pending)");
    c.capabilities = snap.roStoreBoundary.capabilities;
    if (c.reachable && !c.capabilities.contains(QStringLiteral("launch_app")))
      c.capabilities.append(QStringLiteral("launch_app"));
    c.lastVerifiedUtcMs = snap.capturedAtUtcMs;
    c.verificationSource = QStringLiteral("ro_store_client+rpm");
    c.helpUrl = QString::fromLatin1(kRoStoreRepoUrl);
    snap.components.append(c);
  }

  // ── 3. RO-Repo component ──────────────────────────────────────────────────
  int configuredRepos = 0;
  int enabledRepos = 0;
  int ambiguousRepos = 0;
  int secureEnabledRepos = 0;
  QStringList enabledRepoIds;
  for (const auto &entry : snap.repositories) {
    const auto map = entry.toMap();
    const QString cfgStatus =
        map.value(QStringLiteral("configurationStatus")).toString();
    const QString enabled = map.value(QStringLiteral("enabled")).toString();
    const QString gpg = map.value(QStringLiteral("packageGpgCheck")).toString();
    const QString tls = map.value(QStringLiteral("tlsVerification")).toString();
    if (cfgStatus == QStringLiteral("configured")) {
      ++configuredRepos;
      if (enabled == QStringLiteral("enabled")) {
        ++enabledRepos;
        enabledRepoIds.append(map.value(QStringLiteral("id")).toString());
        if (gpg != QStringLiteral("disabled") &&
            tls != QStringLiteral("disabled")) {
          ++secureEnabledRepos;
        }
      }
    } else if (cfgStatus == QStringLiteral("ambiguous")) {
      ++ambiguousRepos;
    }
  }
  {
    EcosystemComponentStatus c;
    c.id = QStringLiteral("ro-repo");
    c.name = QStringLiteral("RO-Repo");
    c.installed =
        configuredRepos > 0 || ambiguousRepos > 0 ||
        rpmSnap.installedPackages.contains(QStringLiteral("ro-asd-repos"));
    c.running = false;
    c.reachable = enabledRepos > 0;
    c.fullyIntegrated = false; // Catalog API is not yet exposed locally
    if (!c.installed) {
      c.availabilityState = QStringLiteral("not_installed");
      c.providerStatus = QStringLiteral("unavailable");
      c.connectionState = QStringLiteral("disconnected");
      c.missingDependencies.append(QStringLiteral("ro-asd-repos"));
      c.userSummary = QStringLiteral(
          "No RO-Repo repository definitions were found in /etc/yum.repos.d.");
    } else if (ambiguousRepos > 0 && enabledRepos == 0) {
      c.availabilityState = QStringLiteral("degraded");
      c.providerStatus = QStringLiteral("degraded");
      c.connectionState = QStringLiteral("local_only");
      c.userSummary = QStringLiteral(
          "RO-Repo definitions contain duplicate or ambiguous sections.");
    } else if (enabledRepos > 0) {
      c.availabilityState = QStringLiteral("reachable");
      c.providerStatus =
          (secureEnabledRepos == enabledRepos && ambiguousRepos == 0)
              ? QStringLiteral("ready")
              : QStringLiteral("degraded");
      c.connectionState = QStringLiteral("local_only");
      c.userSummary =
          QStringLiteral(
              "RO-Repo configured (%1 enabled channel(s): %2). "
              "Canonical R2 package origin is packages.ro-asd.org (Fedora 44 "
              "x86_64/aarch64); live metadata freshness is verified on-demand "
              "via DNF.")
              .arg(enabledRepos)
              .arg(enabledRepoIds.join(QStringLiteral(", ")));
      c.capabilities.append(QStringLiteral("local_repo_config"));
      c.capabilities.append(QStringLiteral("r2_origin_packages_ro_asd_org"));
      c.capabilities.append(
          QStringLiteral("kernel_experimental_channel_separated"));
    } else {
      c.availabilityState = QStringLiteral("installed");
      c.providerStatus = QStringLiteral("degraded");
      c.connectionState = QStringLiteral("local_only");
      c.userSummary = QStringLiteral("RO-Repo files are present, but no RO-ASD "
                                     "binary channel is enabled.");
    }
    if (rpmSnap.installedVersions.contains(QStringLiteral("ro-asd-repos"))) {
      c.version = stripEpochPrefix(
          rpmSnap.installedVersions.value(QStringLiteral("ro-asd-repos")));
    }
    c.contractVersion =
        QStringLiteral("RO-Repo V2 / Ro-Infrastructure release.json v1");
    c.lastVerifiedUtcMs = snap.capturedAtUtcMs;
    c.verificationSource = QStringLiteral("local_repo_configuration");
    c.helpUrl = QString::fromLatin1(kRoRepoUrl);
    snap.components.append(c);
  }

  // ── 4. RO-Kernel component ────────────────────────────────────────────────
  {
    EcosystemComponentStatus c;
    c.id = QStringLiteral("ro-kernel");
    c.name = QStringLiteral("RO-Kernel");
    bool roKernelInstalledInRpm = false;
    QString roKernelPkgVersion = QStringLiteral("unknown");
    for (const auto &pkg : snap.kernelInfo.installedKernelPackages) {
      if (pkg.isRoKernel) {
        roKernelInstalledInRpm = true;
        roKernelPkgVersion = pkg.version;
        break;
      }
    }
    const bool runningVerifiedRoKernel =
        snap.kernelInfo.roKernelStatus == QStringLiteral("verified");
    c.installed = roKernelInstalledInRpm;
    c.running = runningVerifiedRoKernel;
    c.reachable = runningVerifiedRoKernel || roKernelInstalledInRpm;
    c.fullyIntegrated = false; // Read-only RPM/sysfs compatibility integration
    c.contractVersion = QStringLiteral("RO-Kernel RPM v1");
    c.lastVerifiedUtcMs = snap.capturedAtUtcMs;
    c.verificationSource = snap.kernelInfo.dataSource;
    c.helpUrl = !snap.kernelInfo.roKernelSourceRepo.isEmpty()
                    ? snap.kernelInfo.roKernelSourceRepo
                    : QString::fromLatin1(kRoKernelStableRepoUrl);

    if (runningVerifiedRoKernel) {
      c.availabilityState = QStringLiteral("running");
      c.providerStatus = QStringLiteral("ready");
      c.connectionState = QStringLiteral("connected");
      c.version = !roKernelPkgVersion.isEmpty() ? roKernelPkgVersion
                                                : snap.kernelInfo.runningKernel;
      c.capabilities = {QStringLiteral("verified_rpm_kernel"),
                        QStringLiteral("akmods_dkms_devel_contract")};
      c.userSummary = QStringLiteral("Running verified RO-Kernel (%1, %2).")
                          .arg(snap.kernelInfo.roKernelBranch,
                               snap.kernelInfo.runningKernel);
      if (!snap.kernelInfo.kernelDevelPresent) {
        c.missingDependencies.append(
            preferredKernelDevelPackage(snap.kernelInfo));
      }
    } else if (roKernelInstalledInRpm) {
      c.availabilityState = QStringLiteral("installed");
      c.providerStatus = QStringLiteral("degraded");
      c.connectionState = QStringLiteral("local_only");
      c.version = roKernelPkgVersion;
      c.userSummary =
          QStringLiteral(
              "RO-Kernel RPM package is installed, but the system is currently "
              "running %1. Reboot to boot into RO-Kernel.")
              .arg(snap.kernelInfo.runningKernel);
    } else if (snap.kernelInfo.roKernelStatus ==
               QStringLiteral("unverified_hint")) {
      c.availabilityState = QStringLiteral("degraded");
      c.providerStatus = QStringLiteral("unknown");
      c.connectionState = QStringLiteral("unknown");
      c.version = snap.kernelInfo.runningKernel;
      c.userSummary = QStringLiteral(
          "Kernel release string resembles RO-Kernel, but RPM package metadata "
          "could not confirm official RO-Kernel origin.");
    } else if (snap.kernelInfo.roKernelStatus ==
               QStringLiteral("not_detected")) {
      c.availabilityState = QStringLiteral("not_installed");
      c.providerStatus = QStringLiteral("unavailable");
      c.connectionState = QStringLiteral("not_applicable");
      c.userSummary =
          QStringLiteral("Running %1 kernel (%2); RO-Kernel is not installed.")
              .arg(snap.kernelInfo.kernelProvider,
                   snap.kernelInfo.runningKernel);
    } else {
      c.availabilityState = QStringLiteral("unknown");
      c.providerStatus = QStringLiteral("unknown");
      c.connectionState = QStringLiteral("unknown");
      c.userSummary = QStringLiteral(
          "Kernel origin could not be verified from installed RPM metadata.");
    }
    snap.components.append(c);
  }

  // ── 5. Sentinel local installation and service metadata
  // ───────────────────────
  {
    const auto sentinel = m_hooks.detectSentinel ? m_hooks.detectSentinel()
                                                 : detectLocalSentinel();
    EcosystemComponentStatus c;
    c.id = QStringLiteral("sentinel");
    c.name = QStringLiteral("Sentinel");
    c.installed = sentinel.installed;
    c.running = sentinel.running;
    c.reachable = sentinel.reachable;
    c.fullyIntegrated =
        false; // IPC is negotiated separately by AiRuntimeCenter.
    c.version = sentinel.version.isEmpty() ? QStringLiteral("unknown")
                                           : sentinel.version;
    c.contractVersion = QStringLiteral("Sentinel IPC v1.1 (client support)");
    c.capabilities = sentinel.capabilities;
    c.missingDependencies = sentinel.missingDependencies;
    c.lastVerifiedUtcMs = snap.capturedAtUtcMs;
    c.verificationSource = sentinel.verificationSource;
    c.helpUrl = QString::fromLatin1(kSentinelRepoUrl);

    if (sentinel.running) {
      c.availabilityState = QStringLiteral("running");
      c.providerStatus = QStringLiteral("ready");
      c.connectionState = QStringLiteral("local_only");
      c.userSummary = QStringLiteral(
          "Sentinel is installed and its local service is active. The Local AI "
          "page reports the independently verified IPC connection.");
    } else if (sentinel.installed) {
      c.availabilityState = QStringLiteral("installed");
      c.providerStatus = QStringLiteral("degraded");
      c.connectionState = QStringLiteral("local_only");
      c.userSummary = QStringLiteral(
          "Sentinel installation detected locally, but no active runtime "
          "service is connected.");
    } else {
      c.availabilityState = QStringLiteral("not_installed");
      c.providerStatus = QStringLiteral("unavailable");
      c.connectionState = QStringLiteral("disconnected");
      c.userSummary = QStringLiteral(
          "Sentinel is not installed. The Local AI page reports hardware and "
          "runtime capability independently.");
    }
    snap.components.append(c);
  }

  // ── Unified safe package recommendations (Görev F) ────────────────────────
  QSet<QString> seenPackages;
  auto appendRecommendation = [&](const RoStorePackageRecommendation &rec) {
    if (!RoStoreClient::validPackageId(rec.packageId) ||
        seenPackages.contains(rec.packageId) ||
        !isValidRequirementCategory(rec.componentCategory)) {
      return;
    }
    seenPackages.insert(rec.packageId);
    snap.recommendations.append(rec);
  };

  if (m_hooks.extraRecommendations) {
    for (const auto &rec : m_hooks.extraRecommendations())
      appendRecommendation(rec);
  } else {
    for (const auto &rec : attached.driverRecommendations)
      appendRecommendation(rec);
    for (const auto &rec : attached.oem.packageRecommendations)
      appendRecommendation(rec.toRoStoreRecommendation());
  }

  const QString storeHandoffTarget = snap.roStoreBoundary.available
                                         ? QStringLiteral("ro-store")
                                         : QStringLiteral("unavailable");
  const bool fedoraOrRoAsd =
      platform.distroId.compare(QStringLiteral("fedora"),
                                Qt::CaseInsensitive) == 0 ||
      platform.distroId.compare(QStringLiteral("ro-asd"),
                                Qt::CaseInsensitive) == 0;
  const QString distroCompat =
      platform.distroId.isEmpty() ? QStringLiteral("unknown")
                                  : (fedoraOrRoAsd ? QStringLiteral("supported")
                                                   : QStringLiteral("limited"));
  const QString archCompat =
      platform.architecture == QStringLiteral("x86_64")
          ? QStringLiteral("supported")
          : (platform.architecture.isEmpty() ? QStringLiteral("unknown")
                                             : QStringLiteral("limited"));

  // Missing kernel-devel / ro-kernel-*-devel recommendation (unverified unless
  // confirmed in repository metadata — never faked as available).
  const bool kernelDevelRequired =
      snap.compatibility.kernelDevel
          .value(QStringLiteral("requiredForOutOfTree"))
          .toBool();
  if (kernelDevelRequired && snap.kernelInfo.kernelDevelVerified &&
      !snap.kernelInfo.kernelDevelPresent) {
    RoStorePackageRecommendation rec;
    rec.packageId = preferredKernelDevelPackage(snap.kernelInfo);
    rec.componentCategory = QStringLiteral("kernel_devel");
    rec.reason = QStringLiteral("Required to build out-of-tree kernel modules "
                                "(akmods/dkms) for %1.")
                     .arg(snap.kernelInfo.runningKernel);
    rec.packageSource =
        snap.kernelInfo.roKernelStatus == QStringLiteral("verified")
            ? QStringLiteral("ro-kernel")
            : QStringLiteral("fedora");
    rec.architecture = platform.architecture;
    rec.architectureCompatibility = archCompat;
    rec.distributionCompatibility = distroCompat;
    rec.verificationSource = QStringLiteral("kernel_compatibility_probe");
    rec.verificationStatus = QStringLiteral("unverified");
    rec.compatibilityStatus = QStringLiteral("limited");
    rec.availabilityStatus = QStringLiteral("missing");
    rec.handoffTarget = storeHandoffTarget;
    rec.userConfirmationRequired = true;
    appendRecommendation(rec);

    if (rpmSnap.rpmAvailable &&
        !rpmSnap.installedPackages.contains(QStringLiteral("kernel-headers"))) {
      RoStorePackageRecommendation hdr;
      hdr.packageId = QStringLiteral("kernel-headers");
      hdr.componentCategory = QStringLiteral("system_dependency");
      hdr.reason = QStringLiteral(
          "Userspace Linux kernel headers required by kernel-devel / "
          "ro-kernel-stable-devel.");
      hdr.packageSource = QStringLiteral("fedora");
      hdr.architecture = platform.architecture;
      hdr.architectureCompatibility = archCompat;
      hdr.distributionCompatibility = distroCompat;
      hdr.verificationSource = QStringLiteral("rpm_local_query");
      hdr.verificationStatus = QStringLiteral("unverified");
      hdr.compatibilityStatus = QStringLiteral("limited");
      hdr.availabilityStatus = QStringLiteral("missing");
      hdr.handoffTarget = storeHandoffTarget;
      hdr.userConfirmationRequired = true;
      appendRecommendation(hdr);
    }
  }

  // Missing firmware recommendations
  for (const auto &fwVal :
       snap.compatibility.firmware.value(QStringLiteral("missingPackages"))
           .toArray()) {
    const QString fwPkg = fwVal.toString().trimmed();
    if (fwPkg.isEmpty())
      continue;
    RoStorePackageRecommendation rec;
    rec.packageId = fwPkg;
    rec.componentCategory = QStringLiteral("firmware");
    rec.reason = QStringLiteral("Missing GPU firmware package required for "
                                "full graphics acceleration.");
    rec.packageSource = QStringLiteral("fedora");
    rec.architecture = platform.architecture;
    rec.architectureCompatibility = archCompat;
    rec.distributionCompatibility = distroCompat;
    rec.verificationSource = QStringLiteral("kernel_compatibility_probe");
    rec.verificationStatus = QStringLiteral("unverified");
    rec.compatibilityStatus = QStringLiteral("limited");
    rec.availabilityStatus = QStringLiteral("missing");
    rec.handoffTarget = storeHandoffTarget;
    rec.userConfirmationRequired = true;
    appendRecommendation(rec);
  }

  // ── System Requirements & User Guidance (Görev G) ─────────────────────────
  auto addRequirement = [&](const SystemRequirementItem &item) {
    if (item.severity == QStringLiteral("warning") ||
        item.severity == QStringLiteral("action_required")) {
      ++snap.attentionCount;
    }
    snap.requirements.append(item);
  };

  // 1. Reboot requirement
  snap.rebootRequired =
      snap.kernelInfo.rebootRequired || snap.compatibility.rebootRequired;
  snap.rebootReason = !snap.kernelInfo.rebootReason.isEmpty()
                          ? snap.kernelInfo.rebootReason
                          : snap.compatibility.rebootReason;
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("reboot_alignment");
    req.category = QStringLiteral("reboot");
    req.title = QStringLiteral("Kernel & System Reboot Alignment");
    if (snap.rebootRequired) {
      req.severity = QStringLiteral("action_required");
      req.status = QStringLiteral("degraded");
      req.summary = QStringLiteral("System reboot is required to activate the "
                                   "newly installed kernel.");
      req.reasons.append(snap.rebootReason);
      req.guidance = QStringLiteral(
          "Save your work and restart the system so active drivers align with "
          "the installed kernel.");
    } else if (snap.kernelInfo.installedKernelReleases.isEmpty()) {
      req.severity = QStringLiteral("unknown");
      req.status = QStringLiteral("unknown");
      req.summary =
          QStringLiteral("Installed kernel alignment could not be verified.");
      req.uncertainties.append(QStringLiteral(
          "RPM kernel package metadata was unavailable for comparison."));
    } else {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary = QStringLiteral(
          "Running kernel matches the latest installed kernel package.");
      req.evidence.append(
          QStringLiteral("Running: %1").arg(snap.kernelInfo.runningKernel));
    }
    addRequirement(req);
  }

  // 2. Kernel development packages
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("kernel_devel_headers");
    req.category = QStringLiteral("kernel_devel");
    req.title = QStringLiteral("Kernel Development Headers");
    const QString develPkg = preferredKernelDevelPackage(snap.kernelInfo);
    if (!snap.kernelInfo.kernelDevelVerified) {
      req.severity = QStringLiteral("unknown");
      req.status = QStringLiteral("unknown");
      req.summary =
          QStringLiteral("Kernel development headers could not be verified.");
      req.uncertainties.append(QStringLiteral(
          "Could not verify /lib/modules build tree or RPM devel packages."));
    } else if (snap.kernelInfo.kernelDevelPresent) {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary = QStringLiteral(
          "Kernel development headers are present for the running kernel.");
      if (!snap.kernelInfo.kernelDevelPackage.isEmpty())
        req.evidence.append(QStringLiteral("Installed package: %1")
                                .arg(snap.kernelInfo.kernelDevelPackage));
    } else if (kernelDevelRequired) {
      req.severity = QStringLiteral("action_required");
      req.status = QStringLiteral("missing");
      req.summary =
          QStringLiteral("Missing %1 for out-of-tree kernel module builds.")
              .arg(develPkg);
      req.reasons.append(QStringLiteral("Out-of-tree modules (such as NVIDIA "
                                        "akmods) require matching kernel "
                                        "headers for %1.")
                             .arg(snap.kernelInfo.runningKernel));
      req.guidance =
          QStringLiteral(
              "Install %1 before updating or rebuilding out-of-tree drivers.")
              .arg(develPkg);
      req.packageId = develPkg;
      req.handoffAvailable = snap.roStoreBoundary.available;
      req.helpUrl = QString::fromLatin1(kRoKernelStableRepoUrl);
    } else {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary = QStringLiteral(
          "In-tree drivers are active; kernel-devel headers are optional.");
    }
    addRequirement(req);
  }

  // 3. Missing driver components
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("driver_components");
    req.category = QStringLiteral("driver");
    req.title = QStringLiteral("Graphics & System Driver Components");
    QStringList missingDrivers;
    for (const QString &comp : snap.compatibility.missingComponents) {
      if (comp != QStringLiteral("kernel-devel") &&
          !comp.contains(QStringLiteral("firmware"))) {
        missingDrivers.append(comp);
      }
    }
    if (!missingDrivers.isEmpty()) {
      req.severity = QStringLiteral("action_required");
      req.status = QStringLiteral("missing");
      req.summary = QStringLiteral("Missing driver component(s): %1.")
                        .arg(missingDrivers.join(QStringLiteral(", ")));
      req.reasons.append(QStringLiteral(
          "One or more expected driver packages were not detected locally."));
      req.guidance = QStringLiteral(
          "Review the Drivers page or search for the missing package in "
          "Ro-Store.");
      req.packageId = missingDrivers.first();
      req.handoffAvailable = snap.roStoreBoundary.available;
    } else if (!snap.compatibility.missingProviders.isEmpty()) {
      req.severity = QStringLiteral("warning");
      req.status = QStringLiteral("degraded");
      req.summary = QStringLiteral("Some hardware providers are degraded or "
                                   "unavailable.");
      for (const QString &p : snap.compatibility.missingProviders)
        req.reasons.append(QStringLiteral("Unavailable provider: %1").arg(p));
      req.guidance = QStringLiteral("Inspect the Drivers and System tabs for "
                                    "detailed provider diagnostics.");
    } else {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary =
          QStringLiteral("No missing core driver components were detected.");
    }
    addRequirement(req);
  }

  // 4. Missing firmware
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("firmware_packages");
    req.category = QStringLiteral("firmware");
    req.title = QStringLiteral("System & GPU Firmware");
    const auto missingFwArr =
        snap.compatibility.firmware.value(QStringLiteral("missingPackages"))
            .toArray();
    const bool fwDirPresent =
        snap.compatibility.firmware.value(QStringLiteral("firmwareDirPresent"))
            .toBool(true);
    if (!fwDirPresent) {
      req.severity = QStringLiteral("action_required");
      req.status = QStringLiteral("missing");
      req.summary = QStringLiteral("/lib/firmware directory is missing.");
      req.reasons.append(QStringLiteral(
          "Hardware microcode and GPU firmware cannot load without "
          "/lib/firmware."));
      req.guidance = QStringLiteral(
          "Install linux-firmware using your package manager or Ro-Store.");
      req.packageId = QStringLiteral("linux-firmware");
      req.handoffAvailable = snap.roStoreBoundary.available;
    } else if (!missingFwArr.isEmpty()) {
      QStringList missingFw;
      for (const auto &v : missingFwArr)
        missingFw.append(v.toString());
      req.severity = QStringLiteral("warning");
      req.status = QStringLiteral("missing");
      req.summary = QStringLiteral("Missing firmware package(s): %1.")
                        .arg(missingFw.join(QStringLiteral(", ")));
      req.reasons.append(QStringLiteral(
          "Hardware acceleration or display features may be degraded without "
          "matching GPU firmware."));
      req.guidance = QStringLiteral(
          "Install the missing firmware package via Ro-Store or DNF.");
      req.packageId = missingFw.first();
      req.handoffAvailable = snap.roStoreBoundary.available;
    } else {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary =
          QStringLiteral("Firmware directory and packages look healthy.");
    }
    addRequirement(req);
  }

  // 5. Unavailable OEM tools
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("oem_tools");
    req.category = QStringLiteral("oem_tool");
    req.title = QStringLiteral("OEM Vendor Tools");
    bool oemToolsUnavailable = false;
    QString oemSummary;
    if (m_hooks.hasUnavailableOemTools) {
      oemToolsUnavailable = m_hooks.hasUnavailableOemTools();
      if (m_hooks.unavailableOemToolsSummary)
        oemSummary = m_hooks.unavailableOemToolsSummary();
    } else if (attached.oem.identity.vendorRecognized &&
               !attached.oem.packageRecommendations.isEmpty()) {
      oemToolsUnavailable = true;
      oemSummary = QStringLiteral(
                       "Optional OEM companion tools are not installed for %1.")
                       .arg(attached.oem.identity.canonicalVendorName);
    }
    if (oemToolsUnavailable) {
      req.severity = QStringLiteral("info");
      req.status = QStringLiteral("missing");
      req.summary =
          !oemSummary.isEmpty()
              ? oemSummary
              : QStringLiteral("Optional OEM vendor companion tools are not "
                               "installed.");
      req.guidance = QStringLiteral(
          "Check the Vendor Device page to inspect optional OEM tools and "
          "availability.");
      req.handoffAvailable = snap.roStoreBoundary.available;
    } else {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary =
          QStringLiteral("No required OEM vendor tools are reported missing.");
    }
    addRequirement(req);
  }

  // 6. Repository sources (RO-Repo)
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("ro_repo_sources");
    req.category = QStringLiteral("repository");
    req.title = QStringLiteral("RO-Repo Software Channels");
    req.helpUrl = QString::fromLatin1(kRoRepoUrl);
    if (configuredRepos == 0 && ambiguousRepos == 0) {
      req.severity = QStringLiteral("warning");
      req.status = QStringLiteral("missing");
      req.summary = QStringLiteral("No RO-Repo channel definitions found.");
      req.reasons.append(QStringLiteral(
          "Without RO-Repo definitions in /etc/yum.repos.d, RO-ASD ecosystem "
          "packages cannot be verified or updated."));
      req.guidance = QStringLiteral(
          "Install or restore the ro-asd-repos package to enable official "
          "RO-ASD channels.");
    } else if (ambiguousRepos > 0) {
      req.severity = QStringLiteral("warning");
      req.status = QStringLiteral("degraded");
      req.summary = QStringLiteral(
          "Duplicate or ambiguous RO-Repo definitions detected.");
      req.reasons.append(QStringLiteral("%1 RO-Repo section(s) appear multiple "
                                        "times in /etc/yum.repos.d.")
                             .arg(ambiguousRepos));
      req.guidance = QStringLiteral(
          "Review duplicate .repo files in /etc/yum.repos.d so DNF uses a "
          "single verified channel definition.");
    } else if (enabledRepos == 0) {
      req.severity = QStringLiteral("warning");
      req.status = QStringLiteral("degraded");
      req.summary = QStringLiteral(
          "RO-Repo files are present, but all RO-ASD channels are disabled.");
      req.guidance = QStringLiteral(
          "Enable an official RO-ASD channel (such as ro-asd-stable or "
          "ro-asd-beta) if you want RO-ASD updates.");
    } else if (secureEnabledRepos < enabledRepos) {
      req.severity = QStringLiteral("warning");
      req.status = QStringLiteral("degraded");
      req.summary = QStringLiteral(
          "An enabled RO-Repo channel has GPG or TLS verification disabled.");
      req.reasons.append(QStringLiteral(
          "Package signature and TLS verification should remain enabled for "
          "repository security."));
      req.guidance = QStringLiteral(
          "Restore gpgcheck=1 and sslverify=1 in the RO-Repo configuration.");
    } else {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary =
          QStringLiteral("RO-Repo is configured with %1 enabled channel(s).")
              .arg(enabledRepos);
      req.evidence.append(QStringLiteral("Enabled channels: %1")
                              .arg(enabledRepoIds.join(QStringLiteral(", "))));
    }
    addRequirement(req);
  }

  // 7. Ro-Store availability
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("ro_store_availability");
    req.category = QStringLiteral("store");
    req.title = QStringLiteral("Ro-Store Application");
    req.helpUrl = QString::fromLatin1(kRoStoreRepoUrl);
    if (snap.roStoreBoundary.status == QStringLiteral("not_installed")) {
      req.severity = QStringLiteral("info");
      req.status = QStringLiteral("missing");
      req.summary = QStringLiteral("Ro-Store is not installed.");
      req.reasons.append(snap.roStoreBoundary.reason);
      req.guidance = QStringLiteral(
          "Install Ro-Store from RO-Repo for guided software discovery and "
          "package management.");
    } else if (snap.roStoreBoundary.contractVerified &&
               snap.roStoreBoundary.capabilities.contains(
                   QStringLiteral("open_package"))) {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary = QStringLiteral(
          "Ro-Store is installed with verified package handoff support.");
    } else {
      req.severity = QStringLiteral("info");
      req.status = QStringLiteral("degraded");
      req.summary = QStringLiteral(
          "Ro-Store is installed (app launch fallback; direct package handoff "
          "pending).");
      req.guidance = QStringLiteral(
          "Launching Ro-Store opens the application so you can search for the "
          "recommended package name manually.");
    }
    addRequirement(req);
  }

  // 8. Supported distribution & architecture
  {
    SystemRequirementItem req;
    req.id = QStringLiteral("supported_platform");
    req.category = QStringLiteral("platform");
    req.title = QStringLiteral("Distribution & Architecture Support");
    req.helpUrl = QString::fromLatin1(kRoControlRepoUrl);
    if (platform.distroId.isEmpty() && platform.architecture.isEmpty()) {
      req.severity = QStringLiteral("unknown");
      req.status = QStringLiteral("unknown");
      req.summary =
          QStringLiteral("Distribution and architecture could not be read.");
    } else if (fedoraOrRoAsd &&
               platform.architecture == QStringLiteral("x86_64")) {
      req.severity = QStringLiteral("ok");
      req.status = QStringLiteral("satisfied");
      req.summary =
          QStringLiteral("Supported RO-ASD / Fedora x86_64 platform.");
      req.evidence.append(QStringLiteral("%1 (%2)").arg(
          platform.osPrettyName.isEmpty() ? platform.distroId
                                          : platform.osPrettyName,
          platform.architecture));
    } else {
      req.severity = QStringLiteral("info");
      req.status = QStringLiteral("degraded");
      req.summary =
          QStringLiteral(
              "Platform %1 (%2) uses generic Linux compatibility mode.")
              .arg(platform.osPrettyName.isEmpty() ? platform.distroId
                                                   : platform.osPrettyName,
                   platform.architecture);
      req.reasons.append(QStringLiteral(
          "RO-Kernel RPM packages currently target Fedora-based x86_64 "
          "systems (ExclusiveArch: x86_64)."));
    }
    addRequirement(req);
  }

  return snap;
}

void EcosystemCenter::refreshAsync(bool forceRefresh) {
  if (m_busy)
    return;
  m_busy = true;
  emit busyChanged();

  auto *watcher = new QFutureWatcher<EcosystemSnapshot>(this);
  connect(watcher, &QFutureWatcher<EcosystemSnapshot>::finished, this,
          [this, watcher]() {
            m_snapshot = watcher->result();
            watcher->deleteLater();
            m_busy = false;
            emit busyChanged();
            emit snapshotChanged();
          });
  watcher->setFuture(
      QtConcurrent::run([hooks = m_hooks, store = m_store,
                         attached = captureAttachedSnapshot(), forceRefresh]() {
        EcosystemCenter worker(nullptr, store);
        worker.setProbeHooks(hooks);
        return worker.evaluateSnapshot(forceRefresh, attached);
      }));
}

QVariantMap EcosystemCenter::requestPackageHandoff(const QString &packageId,
                                                   bool confirmed) const {
  if (!confirmed || !RoStoreClient::validPackageId(packageId)) {
    return {{QStringLiteral("status"), QStringLiteral("rejected")},
            {QStringLiteral("message"),
             QStringLiteral("A valid active recommendation and explicit user "
                            "confirmation are required.")},
            {QStringLiteral("success"), false}};
  }
  for (const auto &rec : m_snapshot.recommendations) {
    if (rec.packageId == packageId) {
      return m_store.open(rec, confirmed);
    }
  }
  return {{QStringLiteral("status"), QStringLiteral("rejected")},
          {QStringLiteral("message"),
           QStringLiteral(
               "Package '%1' is not in the active ecosystem recommendations.")
               .arg(packageId)},
          {QStringLiteral("success"), false}};
}

} // namespace RoControl
