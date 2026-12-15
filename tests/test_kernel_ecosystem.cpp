#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QUrl>
#include <QtTest>

#include "backend/ecosystem/ecosystemcenter.h"
#include "backend/store/repometadata.h"
#include "backend/store/rostoreclient.h"
#include "backend/system/hardwareprobe.h"
#include "backend/system/providercontract.h"
#include "backend/system/systeminfoprovider.h"
#include "cli/cli.h"

using namespace RoControl;

class TestKernelEcosystem : public QObject {
  Q_OBJECT

private slots:
  void testRoKernelVerifiedVsHintOnly() {
    HardwareProbe::SystemPlatformInfo plat;
    plat.distroId = QStringLiteral("fedora");
    plat.architecture = QStringLiteral("x86_64");
    plat.kernelRelease = QStringLiteral("6.19.13-105.fc44.ro_stable.x86_64");
    plat.isRoKernel = true;

    // 1. Verified via RPM package metadata
    HardwareProbe::InstalledKernelPackage roPkg;
    roPkg.packageName = QStringLiteral("ro-kernel-stable-core");
    roPkg.version = QStringLiteral("6.19.13-105.fc44");
    roPkg.release = plat.kernelRelease;
    roPkg.architecture = QStringLiteral("x86_64");
    roPkg.vendor = QStringLiteral(
        "Ro-ASD Kernel Team <https://github.com/Project-Ro-ASD>");
    roPkg.develInstalled = true;

    const auto verified = HardwareProbe::buildKernelInfo(
        plat, {roPkg}, {QStringLiteral("amdgpu"), QStringLiteral("asus_wmi")},
        {}, true, true, QStringLiteral("ro-kernel-stable-devel"), true, true,
        QStringLiteral("disabled"), QStringLiteral("available"),
        {{QStringLiteral("moduleSigning"), QStringLiteral("enabled")}},
        QStringLiteral("unverified"), true);

    QCOMPARE(verified.roKernelStatus, QStringLiteral("verified"));
    QCOMPARE(verified.roKernelBranch, QStringLiteral("stable"));
    QCOMPARE(verified.kernelProvider, QStringLiteral("ro-kernel-stable"));
    QCOMPARE(verified.verificationLevel, QStringLiteral("verified"));
    QVERIFY(verified.roKernelSourceRepo.isEmpty());
    QVERIFY(verified.runningMatchesLatestInstalled);
    QVERIFY(!verified.newerKernelInstalled);
    QVERIFY(!verified.rebootRequired);

    // 2. Release string alone without RPM metadata MUST NOT be "verified"
    const auto hintOnly = HardwareProbe::buildKernelInfo(
        plat, {}, {}, {}, false, true, {}, false, false,
        QStringLiteral("unknown"), QStringLiteral("unavailable"), {},
        QStringLiteral("unverified"), true);

    QCOMPARE(hintOnly.roKernelStatus, QStringLiteral("unverified_hint"));
    QCOMPARE(hintOnly.kernelProvider, QStringLiteral("unknown"));
    QCOMPARE(hintOnly.verificationLevel, QStringLiteral("partial"));
    QVERIFY(!hintOnly.uncertainties.isEmpty());
  }

  void testRunningVsInstalledKernelSeparationAndReboot() {
    HardwareProbe::SystemPlatformInfo plat;
    plat.distroId = QStringLiteral("fedora");
    plat.architecture = QStringLiteral("x86_64");
    plat.kernelRelease = QStringLiteral("6.19.12-100.fc44.x86_64");

    HardwareProbe::InstalledKernelPackage runningPkg;
    runningPkg.packageName = QStringLiteral("kernel-core");
    runningPkg.version = QStringLiteral("6.19.12-100.fc44");
    runningPkg.release = QStringLiteral("6.19.12-100.fc44.x86_64");
    runningPkg.architecture = QStringLiteral("x86_64");
    runningPkg.vendor = QStringLiteral("Fedora Project");

    HardwareProbe::InstalledKernelPackage newerPkg;
    newerPkg.packageName = QStringLiteral("ro-kernel-experimental-core");
    newerPkg.version = QStringLiteral("6.19.14-101.fc44");
    newerPkg.release =
        QStringLiteral("6.19.14-101.fc44.ro_experimental.x86_64");
    newerPkg.architecture = QStringLiteral("x86_64");
    newerPkg.vendor = QStringLiteral(
        "Ro-ASD Kernel Team <https://github.com/Project-Ro-ASD>");

    const auto info = HardwareProbe::buildKernelInfo(
        plat, {runningPkg, newerPkg}, {QStringLiteral("nvidia")},
        {QStringLiteral("nvidia")}, true, true, QStringLiteral("kernel-devel"),
        false, true, QStringLiteral("enabled"), QStringLiteral("available"), {},
        QStringLiteral("unsigned"), true);

    QCOMPARE(info.kernelProvider, QStringLiteral("fedora"));
    QCOMPARE(info.roKernelStatus, QStringLiteral("not_detected"));
    QVERIFY(info.newerKernelInstalled);
    QVERIFY(!info.runningMatchesLatestInstalled);
    QCOMPARE(info.latestInstalledKernel, newerPkg.release);
    QVERIFY(info.rebootRequired);
    QVERIFY(!info.rebootReason.isEmpty());
    QVERIFY(info.kernelDevelPresent);
    QVERIFY(!info.latestKernelDevelPresent);
    QCOMPARE(info.installedKernelPackages.size(), 2);
    QVERIFY(info.installedKernelPackages.at(0).isRunning);
    QVERIFY(!info.installedKernelPackages.at(1).isRunning);
    QVERIFY(info.installedKernelPackages.at(1).isRoKernel);
  }

  void testEcosystemComponentStatesAndRequirements() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    QFile repoFile(tempDir.filePath(QStringLiteral("ro-asd.repo")));
    QVERIFY(repoFile.open(QIODevice::WriteOnly | QIODevice::Text));
    repoFile.write("[ro-asd-beta]\n"
                   "enabled=1\n"
                   "gpgcheck=1\n"
                   "repo_gpgcheck=1\n"
                   "sslverify=1\n"
                   "metadata_expire=300\n"
                   "[ro-asd-stable]\n"
                   "enabled=0\n"
                   "gpgcheck=1\n"
                   "sslverify=1\n");
    repoFile.close();

    bool launchCalled = false;
    RoStoreClient::Adapter adapter;
    adapter.installed = []() { return true; };
    adapter.launch = [&launchCalled]() {
      launchCalled = true;
      return true;
    };
    RoStoreClient storeClient(adapter);
    EcosystemCenter center(nullptr, storeClient);

    EcosystemProbeHooks hooks;
    hooks.nowUtcMs = []() { return 1700000000000LL; };
    hooks.queryPlatform = [](bool) {
      HardwareProbe::SystemPlatformInfo p;
      p.osPrettyName = QStringLiteral("Fedora Linux 44");
      p.distroId = QStringLiteral("fedora");
      p.distroVersion = QStringLiteral("44");
      p.kernelRelease = QStringLiteral("6.19.13-105.fc44.ro_stable.x86_64");
      p.architecture = QStringLiteral("x86_64");
      p.isRoKernel = true;
      return p;
    };
    hooks.queryKernelInfo = [&hooks](bool) {
      HardwareProbe::InstalledKernelPackage pkg;
      pkg.packageName = QStringLiteral("ro-kernel-stable-core");
      pkg.version = QStringLiteral("6.19.13-105.fc44");
      pkg.release = QStringLiteral("6.19.13-105.fc44.ro_stable.x86_64");
      pkg.architecture = QStringLiteral("x86_64");
      pkg.vendor = QStringLiteral("Ro-ASD Kernel Team");
      return HardwareProbe::buildKernelInfo(
          hooks.queryPlatform(false), {pkg},
          {QStringLiteral("nvidia"), QStringLiteral("asus_wmi")},
          {QStringLiteral("nvidia")}, false, true, {}, false, true,
          QStringLiteral("enabled"), QStringLiteral("available"), {},
          QStringLiteral("unsigned"), true);
    };
    hooks.evaluateCompatibility = []() {
      HardwareCompatibilityReport r;
      r.overallStatus = QStringLiteral("limited");
      r.secureBootState = QStringLiteral("enabled");
      r.kernelDevel = QJsonObject{
          {QStringLiteral("present"), false},
          {QStringLiteral("verified"), true},
          {QStringLiteral("requiredForOutOfTree"), true},
      };
      r.firmware = QJsonObject{
          {QStringLiteral("firmwareDirPresent"), true},
          {QStringLiteral("missingPackages"),
           QJsonArray{QStringLiteral("amd-gpu-firmware")}},
      };
      return r;
    };
    hooks.queryRepositories = [&tempDir]() {
      return readRoRepoConfiguration(tempDir.path());
    };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot s;
      s.rpmAvailable = true;
      s.installedPackages.insert(QStringLiteral("ro-store"));
      s.installedVersions.insert(QStringLiteral("ro-store"),
                                 QStringLiteral("(none):1.2.2-1.fc44"));
      return s;
    };
    hooks.detectSentinel = []() {
      SentinelDetectionResult s;
      s.installed = true;
      s.running = false;
      s.reachable = false;
      s.version = QStringLiteral("0.4.0");
      s.verificationSource = QStringLiteral("rpm+local_paths");
      s.capabilities = {QStringLiteral("installation_detected")};
      return s;
    };
    hooks.hasUnavailableOemTools = []() { return true; };
    hooks.unavailableOemToolsSummary = []() {
      return QStringLiteral("Optional ASUS tools (asusctl) not installed.");
    };

    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true);

    QCOMPARE(snap.components.size(), 5);
    QHash<QString, EcosystemComponentStatus> byId;
    for (const auto &c : snap.components)
      byId.insert(c.id, c);

    QCOMPARE(byId.value(QStringLiteral("ro-control")).availabilityState,
             QStringLiteral("running"));
    QVERIFY(!byId.value(QStringLiteral("ro-control")).installed);
    QCOMPARE(byId.value(QStringLiteral("ro-store")).availabilityState,
             QStringLiteral("installed"));
    QVERIFY(!byId.value(QStringLiteral("ro-store")).reachable);
    QCOMPARE(byId.value(QStringLiteral("ro-store")).connectionState,
             QStringLiteral("fallback_only"));
    QCOMPARE(byId.value(QStringLiteral("ro-store")).version,
             QStringLiteral("1.2.2-1.fc44"));
    const auto distribution = byId.value(QStringLiteral("ro-repo"));
    QCOMPARE(distribution.availabilityState, QStringLiteral("enabled"));
    QVERIFY(!distribution.installed);
    QVERIFY(!distribution.running);
    QVERIFY(!distribution.reachable);
    QCOMPARE(byId.value(QStringLiteral("ro-kernel")).availabilityState,
             QStringLiteral("running"));
    QCOMPARE(byId.value(QStringLiteral("sentinel")).availabilityState,
             QStringLiteral("installed"));
    QVERIFY(!byId.value(QStringLiteral("sentinel")).running);
    QVERIFY(!byId.value(QStringLiteral("sentinel")).fullyIntegrated);

    // Recommendations must include ro-kernel-stable-devel, kernel-headers, and
    // amd-gpu-firmware, all marked unverified (never faked as available).
    QStringList recIds;
    for (const auto &rec : snap.recommendations) {
      recIds.append(rec.packageId);
      QCOMPARE(rec.verificationStatus, QStringLiteral("unverified"));
      QVERIFY(!rec.canOpenPackage());
    }
    QVERIFY(recIds.contains(QStringLiteral("ro-kernel-stable-devel")));
    QVERIFY(recIds.contains(QStringLiteral("kernel-headers")));
    QVERIFY(recIds.contains(QStringLiteral("amd-gpu-firmware")));

    // Async refresh populates Q_PROPERTY state and enables safe handoff test.
    QSignalSpy spy(&center, &EcosystemCenter::snapshotChanged);
    center.refreshAsync(true);
    QVERIFY(spy.wait(5000));

    // Reject unconfirmed or unlisted package handoff
    const auto unconfirmed = center.requestPackageHandoff(
        QStringLiteral("ro-kernel-stable-devel"), false);
    QCOMPARE(unconfirmed.value(QStringLiteral("status")).toString(),
             QStringLiteral("rejected"));
    QVERIFY(!launchCalled);

    const auto unlisted =
        center.requestPackageHandoff(QStringLiteral("unknown-pkg"), true);
    QCOMPARE(unlisted.value(QStringLiteral("status")).toString(),
             QStringLiteral("rejected"));
    QVERIFY(!launchCalled);

    // Confirmed handoff for active recommendation uses launch_app_only fallback
    const auto confirmed = center.requestPackageHandoff(
        QStringLiteral("ro-kernel-stable-devel"), true);
    QCOMPARE(confirmed.value(QStringLiteral("status")).toString(),
             QStringLiteral("launched"));
    QVERIFY(confirmed.value(QStringLiteral("success")).toBool());
    QVERIFY(launchCalled);
  }

  void testRoAsdPlatformIdentityIsSupported() {
    // RO-ASD ships its own os-release (ID=ro-asd, ID_LIKE=fedora).
    HardwareProbe::SystemPlatformInfo roAsd;
    HardwareProbe::applyOsRelease(roAsd,
                                  QStringLiteral("NAME=\"Ro-ASD\"\n"
                                                 "PRETTY_NAME=\"Ro-ASD 44 Beta\"\n"
                                                 "ID=ro-asd\n"
                                                 "ID_LIKE=fedora\n"
                                                 "VERSION_ID=44\n"));
    QCOMPARE(roAsd.distroId, QStringLiteral("ro-asd"));
    QCOMPARE(roAsd.distroIdLike, QStringList{QStringLiteral("fedora")});
    QCOMPARE(roAsd.distroVersion, QStringLiteral("44"));
    QCOMPARE(roAsd.osPrettyName, QStringLiteral("Ro-ASD 44 Beta"));
    QVERIFY(roAsd.isFedoraFamily());

    HardwareProbe::SystemPlatformInfo derivative;
    HardwareProbe::applyOsRelease(
        derivative, QStringLiteral("ID=nobara\nID_LIKE=\"rhel centos fedora\"\n"));
    QVERIFY(derivative.isFedoraFamily());

    HardwareProbe::SystemPlatformInfo fedora;
    fedora.distroId = QStringLiteral("fedora");
    QVERIFY(fedora.isFedoraFamily());

    HardwareProbe::SystemPlatformInfo roAsdNoLike;
    roAsdNoLike.distroId = QStringLiteral("ro-asd");
    QVERIFY(roAsdNoLike.isFedoraFamily());

    HardwareProbe::SystemPlatformInfo debianLike;
    HardwareProbe::applyOsRelease(debianLike,
                                  QStringLiteral("ID=ubuntu\nID_LIKE=debian\n"));
    QVERIFY(!debianLike.isFedoraFamily());
    QVERIFY(!HardwareProbe::SystemPlatformInfo{}.isFedoraFamily());

    // Ecosystem requirements treat RO-ASD exactly like Fedora.
    const auto platformRequirementStatus =
        [](const HardwareProbe::SystemPlatformInfo &platform) {
          RoStoreClient::Adapter adapter;
          adapter.installed = []() { return false; };
          RoStoreClient storeClient(adapter);
          EcosystemCenter center(nullptr, storeClient);
          EcosystemProbeHooks hooks;
          hooks.nowUtcMs = []() { return 1700000000000LL; };
          hooks.queryPlatform = [platform](bool) { return platform; };
          hooks.queryKernelInfo = [platform](bool) {
            return HardwareProbe::buildKernelInfo(
                platform, {}, {}, {}, false, true, {}, false, true,
                QStringLiteral("disabled"), QStringLiteral("available"), {},
                QStringLiteral("unsigned"), true);
          };
          hooks.evaluateCompatibility = []() {
            return HardwareCompatibilityReport{};
          };
          hooks.queryRepositories = []() { return QVariantList{}; };
          hooks.queryRpm = [](const QStringList &, bool) {
            HardwareProbe::RpmPackageSnapshot s;
            s.rpmAvailable = true;
            return s;
          };
          hooks.detectSentinel = []() { return SentinelDetectionResult{}; };
          hooks.extraRecommendations = []() {
            return QList<RoStorePackageRecommendation>{};
          };
          hooks.hasUnavailableOemTools = []() { return false; };
          hooks.unavailableOemToolsSummary = []() { return QString(); };
          center.setProbeHooks(hooks);
          const auto snap = center.evaluateSnapshot(true);
          for (const auto &req : snap.requirements) {
            if (req.id == QStringLiteral("supported_platform"))
              return req.status;
          }
          return QStringLiteral("missing");
        };

    roAsd.architecture = QStringLiteral("x86_64");
    roAsd.kernelRelease = QStringLiteral("6.19.13-105.fc44.x86_64");
    QCOMPARE(platformRequirementStatus(roAsd), QStringLiteral("satisfied"));

    debianLike.architecture = QStringLiteral("x86_64");
    debianLike.kernelRelease = QStringLiteral("6.8.0-generic");
    QCOMPARE(platformRequirementStatus(debianLike), QStringLiteral("degraded"));
  }

  void testRoRepoAmbiguousAndInsecureDetection() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    QFile f1(tempDir.filePath(QStringLiteral("a.repo")));
    QVERIFY(f1.open(QIODevice::WriteOnly | QIODevice::Text));
    f1.write("[ro-asd-beta]\nenabled=1\ngpgcheck=0\nsslverify=1\n");
    f1.close();
    QFile f2(tempDir.filePath(QStringLiteral("b.repo")));
    QVERIFY(f2.open(QIODevice::WriteOnly | QIODevice::Text));
    f2.write("[ro-asd-beta]\nenabled=1\ngpgcheck=1\nsslverify=1\n");
    f2.close();

    const auto repos = readRoRepoConfiguration(tempDir.path());
    bool sawAmbiguous = false;
    for (const auto &entry : repos) {
      const auto m = entry.toMap();
      if (m.value(QStringLiteral("id")).toString() ==
          QStringLiteral("ro-asd-beta")) {
        QCOMPARE(m.value(QStringLiteral("configurationStatus")).toString(),
                 QStringLiteral("ambiguous"));
        sawAmbiguous = true;
      }
    }
    QVERIFY(sawAmbiguous);
  }

  void testCliDiagnosticsJsonBackwardCompatibilityAndPrivacy() {
    RoControlCli::DiagnosticsSnapshot snap;
    snap.applicationName = QStringLiteral("ro-control");
    snap.applicationVersion = QStringLiteral("1.3.5");
    snap.locale = QStringLiteral("en_US");
    snap.gpuFound = true;
    snap.gpuName = QStringLiteral("Test GPU");

    EcosystemCenter eco;
    EcosystemProbeHooks hooks;
    hooks.nowUtcMs = []() { return 1700000000000LL; };
    hooks.queryPlatform = [](bool) {
      HardwareProbe::SystemPlatformInfo p;
      p.distroId = QStringLiteral("fedora");
      p.architecture = QStringLiteral("x86_64");
      p.kernelRelease = QStringLiteral("6.19.13-105.fc44.x86_64");
      return p;
    };
    hooks.queryKernelInfo = [&hooks](bool) {
      return HardwareProbe::buildKernelInfo(
          hooks.queryPlatform(false), {}, {}, {}, false, false, {}, false,
          false, QStringLiteral("unknown"), QStringLiteral("unknown"), {},
          QStringLiteral("unverified"), false);
    };
    hooks.evaluateCompatibility = []() {
      return HardwareCompatibilityReport{};
    };
    hooks.queryRepositories = []() { return QVariantList{}; };
    hooks.queryRpm = [](const QStringList &, bool) {
      return HardwareProbe::RpmPackageSnapshot{};
    };
    hooks.detectSentinel = []() { return SentinelDetectionResult{}; };
    eco.setProbeHooks(hooks);
    const auto ecoSnap = eco.evaluateSnapshot(false);
    snap.kernelInfo = ecoSnap.kernelInfo.toJson();
    snap.ecosystem = ecoSnap.toJson();

    const QJsonObject json = RoControlCli::renderDiagnosticsJsonObject(snap);
    // Existing keys preserved
    QCOMPARE(json.value(QStringLiteral("command")).toString(),
             QStringLiteral("diagnostics"));
    QCOMPARE(json.value(QStringLiteral("application")).toString(),
             QStringLiteral("ro-control"));
    QCOMPARE(json.value(QStringLiteral("gpuFound")).toBool(), true);
    // New keys present
    QVERIFY(json.contains(QStringLiteral("kernelInfo")));
    QVERIFY(json.contains(QStringLiteral("ecosystem")));
    QCOMPARE(json.value(QStringLiteral("ecosystem"))
                 .toObject()
                 .value(QStringLiteral("components"))
                 .toArray()
                 .size(),
             5);
    // Privacy check: no serial numbers, tokens, or home paths in ecosystem JSON
    const QString serialized = QString::fromUtf8(
        QJsonDocument(json.value(QStringLiteral("ecosystem")).toObject())
            .toJson(QJsonDocument::Compact));
    QVERIFY(!serialized.contains(QStringLiteral("/home/")));
    QVERIFY(!serialized.contains(QStringLiteral("serial")));
    QVERIFY(!serialized.contains(QStringLiteral("token")));
  }

  void testQmlSystemPageEcosystemRendering() {
    QQmlEngine engine;
    const QUrl systemPageUrl = QUrl::fromLocalFile(
        QStringLiteral(RO_CONTROL_SOURCE_DIR "/src/qml/pages/SystemPage.qml"));
    QQmlComponent component(&engine, systemPageUrl);
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errorString()));

    SystemInfoProvider sysInfo;
    EcosystemCenter eco;
    EcosystemProbeHooks hooks;
    hooks.nowUtcMs = []() { return 1700000000000LL; };
    hooks.queryPlatform = [](bool) {
      HardwareProbe::SystemPlatformInfo p;
      p.distroId = QStringLiteral("fedora");
      p.architecture = QStringLiteral("x86_64");
      p.kernelRelease = QStringLiteral("6.19.13-105.fc44.ro_stable.x86_64");
      return p;
    };
    hooks.queryKernelInfo = [&hooks](bool) {
      HardwareProbe::InstalledKernelPackage pkg;
      pkg.packageName = QStringLiteral("ro-kernel-stable-core");
      pkg.version = QStringLiteral("6.19.13-105.fc44");
      pkg.release = QStringLiteral("6.19.13-105.fc44.ro_stable.x86_64");
      pkg.architecture = QStringLiteral("x86_64");
      pkg.vendor = QStringLiteral("Ro-ASD Kernel Team");
      return HardwareProbe::buildKernelInfo(
          hooks.queryPlatform(false), {pkg}, {}, {}, true, true,
          QStringLiteral("ro-kernel-stable-devel"), true, true,
          QStringLiteral("disabled"), QStringLiteral("available"), {},
          QStringLiteral("signed"), true);
    };
    hooks.evaluateCompatibility = []() {
      return HardwareCompatibilityReport{};
    };
    hooks.queryRepositories = []() { return QVariantList{}; };
    hooks.queryRpm = [](const QStringList &, bool) {
      return HardwareProbe::RpmPackageSnapshot{};
    };
    hooks.detectSentinel = []() { return SentinelDetectionResult{}; };
    eco.setProbeHooks(hooks);
    QSignalSpy spy(&eco, &EcosystemCenter::snapshotChanged);
    eco.refreshAsync(true);
    QVERIFY(spy.wait(5000));

    QVariantMap props;
    props.insert(QStringLiteral("systemInfo"), QVariant::fromValue(&sysInfo));
    props.insert(QStringLiteral("ecosystemCenter"), QVariant::fromValue(&eco));
    props.insert(QStringLiteral("section"), QStringLiteral("ecosystem"));
    std::unique_ptr<QObject> obj(component.createWithInitialProperties(props));
    QVERIFY2(obj != nullptr, qPrintable(component.errorString()));

    auto *section =
        obj->findChild<QObject *>(QStringLiteral("roAsdEcosystemSection"));
    QVERIFY(section != nullptr);
    QCOMPARE(section->property("visible").toBool(), true);

    auto *badge =
        obj->findChild<QObject *>(QStringLiteral("roKernelStatusBadge"));
    QVERIFY(badge != nullptr);
    QVERIFY(badge->property("text").toString().contains(
        QStringLiteral("RO-Kernel")));
  }

  void testAsyncEcosystemRefreshSurvivesCenterDestruction() {
    auto entered = std::make_shared<QSemaphore>();
    auto proceed = std::make_shared<QSemaphore>();
    const auto unblock = qScopeGuard([proceed] { proceed->release(); });
    EcosystemProbeHooks hooks;
    hooks.queryPlatform = [entered, proceed](bool) {
      entered->release();
      proceed->tryAcquire(1, 5000);
      return HardwareProbe::SystemPlatformInfo{};
    };
    hooks.queryKernelInfo = [](bool) { return HardwareProbe::KernelInfo{}; };
    hooks.evaluateCompatibility = [] { return HardwareCompatibilityReport{}; };
    hooks.queryRepositories = [] { return QVariantList{}; };
    hooks.queryRpm = [](const QStringList &, bool) {
      return HardwareProbe::RpmPackageSnapshot{};
    };
    hooks.detectSentinel = [] { return SentinelDetectionResult{}; };
    auto center = std::make_unique<EcosystemCenter>();
    center->setProbeHooks(hooks);
    center->refreshAsync();
    QVERIFY(entered->tryAcquire(1, 5000));
    center.reset();
    proceed->release();
    QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
  }

  void testCacheInvalidationBumpsGeneration() {
    const quint64 beforeDrv = HardwareProbe::driverCacheGeneration();
    const quint64 beforeHw = HardwareProbe::hardwareCacheGeneration();
    HardwareProbe::invalidateDriverCaches();
    QVERIFY(HardwareProbe::driverCacheGeneration() > beforeDrv);
    HardwareProbe::invalidateHardwareCaches();
    QVERIFY(HardwareProbe::hardwareCacheGeneration() > beforeHw);
  }
};

QTEST_MAIN(TestKernelEcosystem)
#include "test_kernel_ecosystem.moc"
