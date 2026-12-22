#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QScopedPointer>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQuickControls2/QQuickStyle>

#include <algorithm>

#include "drivers/drivercenter.h"
#include "drivers/rpmversion.h"
#include "nvidia/detector.h"
#include "nvidia/drivertransaction.h"
#include "nvidia/installer.h"
#include "nvidia/updater.h"
#include "store/repometadata.h"
#include "system/hardwareprobe.h"
#include "system/providercontract.h"

using namespace RoControl;

namespace {

DriverProbeHooks makeBaseHooks() {
  DriverProbeHooks hooks;
  hooks.queryPlatform = [](bool) {
    HardwareProbe::SystemPlatformInfo p;
    p.osPrettyName = QStringLiteral("Fedora Linux 42 (Workstation Edition)");
    p.distroId = QStringLiteral("fedora");
    p.distroVersion = QStringLiteral("42");
    p.kernelRelease = QStringLiteral("6.14.2-300.fc42.x86_64");
    p.architecture = QStringLiteral("x86_64");
    p.isRoKernel = false;
    return p;
  };
  hooks.querySecureBoot = []() { return QStringLiteral("disabled"); };
  hooks.queryKernelProbe = [](bool) {
    HardwareProbe::KernelCompatibilityProbe kp;
    kp.runningKernel = QStringLiteral("6.14.2-300.fc42.x86_64");
    kp.installedKernelReleases = {QStringLiteral("6.14.2-300.fc42.x86_64")};
    kp.latestInstalledKernel = QStringLiteral("6.14.2-300.fc42.x86_64");
    kp.newerKernelInstalled = false;
    kp.kernelDevelPresent = true;
    kp.kernelDevelVerified = true;
    kp.kernelDevelPath =
        QStringLiteral("/lib/modules/6.14.2-300.fc42.x86_64/build");
    kp.firmwareDirPresent = true;
    kp.rpmAvailable = true;
    return kp;
  };
  hooks.queryModuleVersion = [](const QString &, bool) { return QString(); };
  hooks.queryUpdateCandidates = [](bool) {
    return QVariantMap{
        {QStringLiteral("state"), QStringLiteral("ready")},
        {QStringLiteral("source"), QStringLiteral("cache")},
        {QStringLiteral("packages"), QVariantList{}},
    };
  };
  hooks.nowUtcMs = []() { return static_cast<qint64>(1700000000000LL); };
  return hooks;
}

const DriverActionDescriptor *findAction(const UniversalGpuDriverInfo &info,
                                         const QString &actionId) {
  for (const auto &a : info.supportedActions) {
    if (a.id == actionId) {
      return &a;
    }
  }
  return nullptr;
}

} // namespace

// Repeater delegates are only reachable through the visual tree.
QList<QQuickItem *> visualItems(QQuickItem *root, const QString &name) {
  QList<QQuickItem *> found;
  const auto children = root->childItems();
  for (QQuickItem *child : children) {
    if (child->objectName() == name)
      found << child;
    found << visualItems(child, name);
  }
  return found;
}

class TestDriverCenter : public QObject {
  Q_OBJECT

private slots:
  void testFirmwareKeepsUnknownAndBlockedRequirementsDistinct() {
    FirmwareRawDaemonData raw;
    raw.status = "ready";
    raw.batteryThreshold = 30;
    raw.devices = {{{"DeviceId", "fixture"},
                    {"Flags", FirmwareProvider::kFlagUpdatable |
                                  FirmwareProvider::kFlagRequireAc}}};
    raw.upgradesByDeviceId.insert("fixture",
                                  {{{"Version", "2.0"}, {"RemoteId", "lvfs"}}});
    auto inspect = [&](const QVariantMap &power) {
      return FirmwareProvider::buildSnapshot(raw, power, 1000, 4);
    };
    QCOMPARE(inspect({}).devices.first().updateEligibility, "unverified");
    QCOMPARE(inspect({{"acOnline", false}}).devices.first().updateEligibility,
             "blocked_ac_power");
    raw.batteryLevel = 10;
    QCOMPARE(inspect({{"acOnline", true}}).devices.first().updateEligibility,
             "blocked_battery_threshold");
    raw.batteryLevel = 80;
    auto snapshot = inspect({{"acOnline", true}});
    QCOMPARE(snapshot.devices.first().updateEligibility, "eligible");
    QCOMPARE(snapshot.devices.first().updateSource, "lvfs");
    QCOMPARE(snapshot.devices.first().rollbackCapability, "unverified");
    raw.devices.first().insert("Problems", quint64(1) << 62);
    QCOMPARE(inspect({{"acOnline", true}}).devices.first().updateEligibility,
             "blocked_device_problem");
    raw.devices.first().remove("Problems");
    raw.upgradesByDeviceId.clear();
    QCOMPARE(inspect({{"acOnline", true}}).devices.first().updateEligibility,
             "unverified");
    raw.pendingReboot = true;
    QVERIFY(inspect({}).anyRebootRequired);
  }

  void testFirmwareRefreshIsIndependentOfInventory() {
    auto hooks = makeBaseHooks();
    hooks.queryGpus = [](bool) {
      return QList<HardwareProbe::GpuHardwareIdentity>{};
    };
    hooks.queryRpm = [](const QStringList &, bool) {
      return HardwareProbe::RpmPackageSnapshot{};
    };
    hooks.queryFirmware = [](bool) {
      FirmwareProviderSnapshot result;
      result.providerStatus = "not_installed";
      result.capturedAtUtcMs = 1000;
      return result;
    };
    DriverCenter center;
    center.setProbeHooks(hooks);
    center.refreshInventory();
    QTRY_VERIFY(!center.busy());
    QCOMPARE(center.firmware().value("capturedAtUtcMs").toLongLong(), 0);
    QSignalSpy completed(&center, &DriverCenter::firmwareRefreshCompleted);
    center.refreshFirmware();
    center.refreshInventory();
    QTRY_COMPARE(completed.size(), 1);
    QTRY_VERIFY(!center.busy());
    QCOMPARE(center.firmware().value("providerStatus").toString(),
             "not_installed");
  }

  void testGpuIdentityAndBindingEvidence() {
    auto hooks = makeBaseHooks();
    HardwareProbe::GpuHardwareIdentity gpu;
    gpu.hardwareId = "pci:0000:01:00.0";
    gpu.pciSlot = "0000:01:00.0";
    gpu.vendor = "NVIDIA";
    gpu.vendorId = "0x10de";
    gpu.deviceId = "0x2786";
    gpu.model = "GeForce RTX 4070";
    gpu.drmCard = "card0";
    hooks.queryGpus = [&](bool) { return QList{gpu}; };
    hooks.isModuleLoaded = [](const QString &) { return false; };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot rpm;
      rpm.rpmAvailable = true;
      rpm.installedPackages.insert("akmod-nvidia");
      return rpm;
    };
    hooks.queryModuleEvidence = [](const QString &module, const QString &rel,
                                   const QString &) {
      HardwareProbe::KernelModuleEvidence evidence;
      evidence.moduleName = module;
      evidence.targetKernelRelease = rel;
      evidence.moduleAvailable = true;
      return evidence;
    };
    hooks.querySecureBoot = [] { return QStringLiteral("unknown"); };
    DriverCenter center;
    center.setProbeHooks(hooks);
    const auto snapshot = center.evaluateSnapshot(false, false);
    const auto &state = snapshot.gpus.first().stateAssessment;
    QVERIFY(state.deviceDetected);
    QVERIFY(state.driverPackageInstalled);
    QVERIFY(state.kernelModuleAvailable);
    QVERIFY(!state.kernelModuleLoaded);
    QVERIFY(!state.driverBoundToDevice);
    QVERIFY(!state.activeDriverIdentified);
    QCOMPARE(state.secureBootAndSigningState, "signature_unreadable");

    gpu.drmCard = "card1";
    QCOMPARE(center.verifyHardwareTargetFreshness(gpu.hardwareId)
                 .value("status")
                 .toString(),
             "drm_index_changed");
    gpu.deviceId = "0x2684";
    QCOMPARE(center.verifyHardwareTargetFreshness(gpu.hardwareId)
                 .value("status")
                 .toString(),
             "identity_changed");
  }

  void testOemLoadedModuleDoesNotImplyBinding() {
    auto hooks = makeBaseHooks();
    hooks.queryGpus = [](bool) {
      return QList<HardwareProbe::GpuHardwareIdentity>{};
    };
    hooks.queryRpm = [](const QStringList &, bool) {
      return HardwareProbe::RpmPackageSnapshot{};
    };
    hooks.queryOemSummary = [] {
      return QVariantMap{
          {"identity", QVariantMap{{"canonicalVendorId", "asus"},
                                   {"canonicalVendorName", "ASUS"},
                                   {"productName", "Fixture notebook"}}},
          {"activeProvider",
           QVariantMap{{"expectedKernelDrivers", QStringList{"asus_wmi"}},
                       {"loadedKernelDrivers", QStringList{"asus_wmi"}},
                       {"activeKernelDriver", "asus_wmi"}}}};
    };
    DriverCenter center;
    center.setProbeHooks(hooks);
    const auto snapshot = center.evaluateSnapshot(false, false);
    QCOMPARE(snapshot.deviceInventory.size(), 1);
    const auto &oem = snapshot.deviceInventory.first();
    QCOMPARE(oem.oemBrand, "ASUS");
    QCOMPARE(oem.kernelModule, "asus_wmi");
    QVERIFY(oem.stateAssessment.kernelModuleLoaded);
    QVERIFY(!oem.stateAssessment.driverBoundToDevice);
    QVERIFY(oem.activeDriver.isEmpty());
  }

  void testRpmEvrComparisonSemantics() {
    // Numeric segment comparison (plain string compare would wrongly put
    // "24.3.4" > "24.3.10").
    QVERIFY(RpmVersion::isNewer(QStringLiteral("24.3.10-1.fc42"),
                                QStringLiteral("24.3.4-1.fc42")));
    QVERIFY(!RpmVersion::isNewer(QStringLiteral("24.3.4-1.fc42"),
                                 QStringLiteral("24.3.10-1.fc42")));

    // Epoch takes precedence over version.
    QVERIFY(RpmVersion::isNewer(QStringLiteral("3:565.77-1.fc42"),
                                QStringLiteral("2:570.124.04-1.fc42")));
    QVERIFY(RpmVersion::compareEvr(QStringLiteral("0:1.0-1"),
                                   QStringLiteral("1.0-1")) == 0);

    // Tilde pre-release sorts earlier than final release.
    QVERIFY(RpmVersion::isNewer(QStringLiteral("25.0.0-1.fc42"),
                                QStringLiteral("25.0.0~rc1-1.fc42")));
    QVERIFY(RpmVersion::compareSegment(QStringLiteral("25.0.0~rc1"),
                                       QStringLiteral("25.0.0")) < 0);

    // Caret post-release sorts later than base release.
    QVERIFY(RpmVersion::isNewer(QStringLiteral("1.0^20250101-1.fc42"),
                                QStringLiteral("1.0-1.fc42")));

    // Release comparison when version is equal.
    QVERIFY(RpmVersion::isNewer(QStringLiteral("570.124.04-2.fc42"),
                                QStringLiteral("570.124.04-1.fc42")));
    QCOMPARE(RpmVersion::compareEvr(QStringLiteral("570.124.04-1.fc42"),
                                    QStringLiteral("570.124.04-1.fc42")),
             0);

    // Invalid inputs never report newer.
    QVERIFY(!RpmVersion::isNewer(QString(), QStringLiteral("1.0-1")));
    QVERIFY(!RpmVersion::isNewer(QStringLiteral("1.0-1"), QString()));
  }

  void testNvidiaDriverModelAndActions() {
    auto hooks = makeBaseHooks();
    hooks.queryGpus = [](bool) {
      HardwareProbe::GpuHardwareIdentity gpu;
      gpu.hardwareId = QStringLiteral("pci:0000:01:00.0");
      gpu.pciSlot = QStringLiteral("0000:01:00.0");
      gpu.vendor = QStringLiteral("NVIDIA");
      gpu.vendorId = QStringLiteral("0x10de");
      gpu.deviceId = QStringLiteral("0x2786");
      gpu.model = QStringLiteral("GeForce RTX 4070");
      gpu.gpuClass = QStringLiteral("discrete");
      gpu.driver = QStringLiteral("nvidia");
      gpu.kernelModule = QStringLiteral("nvidia");
      return QList<HardwareProbe::GpuHardwareIdentity>{gpu};
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("nvidia");
    };
    hooks.queryModuleVersion = [](const QString &mod, bool) {
      return mod == QStringLiteral("nvidia") ? QStringLiteral("565.77")
                                             : QString();
    };
    hooks.querySecureBoot = []() { return QStringLiteral("enabled"); };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot snap;
      snap.rpmAvailable = true;
      snap.installedPackages = {QStringLiteral("akmod-nvidia-open"),
                                QStringLiteral("xorg-x11-drv-nvidia"),
                                QStringLiteral("egl-wayland"),
                                QStringLiteral("vulkan-loader")};
      snap.installedVersions = {
          {QStringLiteral("akmod-nvidia-open"),
           QStringLiteral("3:565.77-1.fc42")},
          {QStringLiteral("xorg-x11-drv-nvidia"),
           QStringLiteral("3:565.77-1.fc42")},
          {QStringLiteral("egl-wayland"), QStringLiteral("1.1.17-1.fc42")},
          {QStringLiteral("vulkan-loader"), QStringLiteral("1.3.296-1.fc42")},
      };
      return snap;
    };
    hooks.queryKernelProbe = [](bool) {
      HardwareProbe::KernelCompatibilityProbe kp;
      kp.runningKernel = QStringLiteral("6.14.2-300.fc42.x86_64");
      kp.kernelDevelPresent = false;
      kp.kernelDevelVerified = true;
      kp.firmwareDirPresent = true;
      kp.rpmAvailable = true;
      return kp;
    };

    DriverCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(false, false, true);

    QCOMPARE(snap.gpus.size(), 1);
    const auto &nv = snap.gpus.first();
    QCOMPARE(nv.vendor, QStringLiteral("NVIDIA"));
    QCOMPARE(nv.driverModel, QStringLiteral("nvidia_out_of_tree"));
    QCOMPARE(nv.kernelModuleType, QStringLiteral("open"));
    QCOMPARE(nv.driverVersion, QStringLiteral("565.77"));
    QVERIFY(nv.kernelModuleLoaded);
    QCOMPARE(nv.kernelCompatibility, QStringLiteral("limited"));
    QVERIFY(nv.missingComponents.contains(QStringLiteral("kernel-devel")));

    const auto *propAction = findAction(nv, QStringLiteral("nvidia.install"));
    QVERIFY(propAction != nullptr);
    QVERIFY(propAction->supported);
    QVERIFY(propAction->requiresConfirmation);

    const auto *rebuildAction =
        findAction(nv, QStringLiteral("nvidia.rebuild_kmods"));
    QVERIFY(rebuildAction != nullptr);
    QVERIFY(rebuildAction->supported);
  }

  void testRoAsdPlatformAllowsNvidiaDriverActions() {
    const auto evaluate = [](const QString &distroId,
                             const QStringList &idLike) {
      auto hooks = makeBaseHooks();
      hooks.queryPlatform = [distroId, idLike](bool) {
        HardwareProbe::SystemPlatformInfo p;
        p.osPrettyName = QStringLiteral("Ro-ASD 44 Beta");
        p.distroId = distroId;
        p.distroIdLike = idLike;
        p.distroVersion = QStringLiteral("44");
        p.kernelRelease = QStringLiteral("6.19.13-105.fc44.x86_64");
        p.architecture = QStringLiteral("x86_64");
        return p;
      };
      hooks.queryGpus = [](bool) {
        HardwareProbe::GpuHardwareIdentity gpu;
        gpu.hardwareId = QStringLiteral("pci:0000:01:00.0");
        gpu.pciSlot = QStringLiteral("0000:01:00.0");
        gpu.vendor = QStringLiteral("NVIDIA");
        gpu.vendorId = QStringLiteral("0x10de");
        gpu.deviceId = QStringLiteral("0x2786");
        gpu.model = QStringLiteral("GeForce RTX 4070");
        gpu.gpuClass = QStringLiteral("discrete");
        gpu.driver = QStringLiteral("nouveau");
        gpu.kernelModule = QStringLiteral("nouveau");
        return QList<HardwareProbe::GpuHardwareIdentity>{gpu};
      };
      hooks.queryRpm = [](const QStringList &, bool) {
        HardwareProbe::RpmPackageSnapshot snap;
        snap.rpmAvailable = true;
        return snap;
      };
      DriverCenter center;
      center.setProbeHooks(hooks);
      return center.evaluateSnapshot(false, false, true);
    };

    const auto roAsd =
        evaluate(QStringLiteral("ro-asd"), {QStringLiteral("fedora")});
    QCOMPARE(roAsd.gpus.size(), 1);
    QCOMPARE(roAsd.gpus.first().distroCompatibility,
             QStringLiteral("supported"));
    const auto *install =
        findAction(roAsd.gpus.first(), QStringLiteral("nvidia.install"));
    QVERIFY(install != nullptr);
    QVERIFY(install->supported);

    const auto other =
        evaluate(QStringLiteral("ubuntu"), {QStringLiteral("debian")});
    QCOMPARE(other.gpus.size(), 1);
    QCOMPARE(other.gpus.first().distroCompatibility, QStringLiteral("limited"));
    const auto *blocked =
        findAction(other.gpus.first(), QStringLiteral("nvidia.install"));
    QVERIFY(blocked != nullptr);
    QVERIFY(!blocked->supported);
  }

  void testAmdDriverModelAndNoProprietaryAssumption() {
    auto hooks = makeBaseHooks();
    hooks.queryGpus = [](bool) {
      HardwareProbe::GpuHardwareIdentity gpu;
      gpu.hardwareId = QStringLiteral("pci:0000:03:00.0");
      gpu.pciSlot = QStringLiteral("0000:03:00.0");
      gpu.vendor = QStringLiteral("AMD");
      gpu.vendorId = QStringLiteral("0x1002");
      gpu.deviceId = QStringLiteral("0x744c");
      gpu.model = QStringLiteral("Radeon RX 7900 XTX");
      gpu.gpuClass = QStringLiteral("discrete");
      gpu.driver = QStringLiteral("amdgpu");
      gpu.kernelModule = QStringLiteral("amdgpu");
      return QList<HardwareProbe::GpuHardwareIdentity>{gpu};
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("amdgpu");
    };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot snap;
      snap.rpmAvailable = true;
      snap.installedPackages = {QStringLiteral("mesa-dri-drivers"),
                                QStringLiteral("vulkan-loader")};
      snap.installedVersions = {
          {QStringLiteral("mesa-dri-drivers"), QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("vulkan-loader"), QStringLiteral("1.3.296-1.fc42")},
      };
      return snap;
    };

    DriverCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(false, false, true);

    QCOMPARE(snap.gpus.size(), 1);
    const auto &amd = snap.gpus.first();
    QCOMPARE(amd.vendor, QStringLiteral("AMD"));
    QCOMPARE(amd.driverModel, QStringLiteral("amd_in_tree_mesa"));
    QCOMPARE(amd.kernelModuleType, QStringLiteral("amdgpu"));
    QCOMPARE(amd.firmwareStatus, QStringLiteral("missing"));
    QVERIFY(
        amd.missingComponents.contains(QStringLiteral("mesa-vulkan-drivers")));
    QVERIFY(amd.missingComponents.contains(QStringLiteral("linux-firmware")));
    QCOMPARE(amd.vendorDetails.value(QStringLiteral("rocmManagedSeparately"))
                 .toBool(),
             true);
    QCOMPARE(amd.vendorDetails.value(QStringLiteral("inTreeDriver")).toBool(),
             true);

    // Proprietary installer and overclock must be explicitly unsupported.
    const auto *propAction =
        findAction(amd, QStringLiteral("amd.proprietary_install"));
    QVERIFY(propAction != nullptr);
    QVERIFY(!propAction->supported);
    QVERIFY(!propAction->unsupportedReason.isEmpty());

    const auto *ocAction = findAction(amd, QStringLiteral("amd.overclock"));
    QVERIFY(ocAction != nullptr);
    QVERIFY(!ocAction->supported);
  }

  void testIntelDriverModelI915AndXeAndArc() {
    auto hooks = makeBaseHooks();
    hooks.queryGpus = [](bool) {
      HardwareProbe::GpuHardwareIdentity igpu;
      igpu.hardwareId = QStringLiteral("pci:0000:00:02.0");
      igpu.pciSlot = QStringLiteral("0000:00:02.0");
      igpu.vendor = QStringLiteral("Intel");
      igpu.vendorId = QStringLiteral("0x8086");
      igpu.model = QStringLiteral("Iris Xe Graphics");
      igpu.gpuClass = QStringLiteral("integrated");
      igpu.integrated = true;
      igpu.driver = QStringLiteral("i915");
      igpu.kernelModule = QStringLiteral("i915");

      HardwareProbe::GpuHardwareIdentity arc;
      arc.hardwareId = QStringLiteral("pci:0000:04:00.0");
      arc.pciSlot = QStringLiteral("0000:04:00.0");
      arc.vendor = QStringLiteral("Intel");
      arc.vendorId = QStringLiteral("0x8086");
      arc.model = QStringLiteral("Intel Arc A770");
      arc.gpuClass = QStringLiteral("discrete");
      arc.integrated = false;
      arc.driver = QStringLiteral("xe");
      arc.kernelModule = QStringLiteral("xe");

      return QList<HardwareProbe::GpuHardwareIdentity>{igpu, arc};
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("i915") || mod == QStringLiteral("xe");
    };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot snap;
      snap.rpmAvailable = true;
      snap.installedPackages = {QStringLiteral("mesa-dri-drivers"),
                                QStringLiteral("mesa-vulkan-drivers"),
                                QStringLiteral("vulkan-loader"),
                                QStringLiteral("intel-gpu-firmware")};
      snap.installedVersions = {
          {QStringLiteral("mesa-dri-drivers"), QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("mesa-vulkan-drivers"),
           QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("vulkan-loader"), QStringLiteral("1.3.296-1.fc42")},
          {QStringLiteral("intel-gpu-firmware"),
           QStringLiteral("20250211-1.fc42")},
      };
      return snap;
    };

    DriverCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(false, false, true);

    QCOMPARE(snap.gpus.size(), 2);
    const auto &igpu = snap.gpus.at(0);
    const auto &arc = snap.gpus.at(1);

    QCOMPARE(igpu.kernelModuleType, QStringLiteral("i915"));
    QCOMPARE(igpu.vendorDetails.value(QStringLiteral("isIntegrated")).toBool(),
             true);
    QCOMPARE(igpu.vendorDetails.value(QStringLiteral("isArcDiscrete")).toBool(),
             false);
    QCOMPARE(igpu.firmwareStatus, QStringLiteral("present"));

    QCOMPARE(arc.kernelModuleType, QStringLiteral("xe"));
    QCOMPARE(arc.vendorDetails.value(QStringLiteral("isArcDiscrete")).toBool(),
             true);
    QCOMPARE(
        arc.vendorDetails.value(QStringLiteral("autoDriverSwitchSupported"))
            .toBool(),
        false);

    const auto *switchAction =
        findAction(arc, QStringLiteral("intel.switch_i915_xe"));
    QVERIFY(switchAction != nullptr);
    QVERIFY(!switchAction->supported);
    QVERIFY(!switchAction->unsupportedReason.isEmpty());
  }

  void testUpdateEvaluationCachingAndDeduplication() {
    auto hooks = makeBaseHooks();
    int updateQueryCalls = 0;
    qint64 fakeClock = 1700000000000LL;
    QString candidateMesaVersion = QStringLiteral("24.3.10-1.fc42");

    hooks.nowUtcMs = [&]() { return fakeClock; };
    hooks.queryGpus = [](bool) {
      HardwareProbe::GpuHardwareIdentity gpu;
      gpu.hardwareId = QStringLiteral("pci:0000:03:00.0");
      gpu.vendor = QStringLiteral("AMD");
      gpu.vendorId = QStringLiteral("0x1002");
      gpu.model = QStringLiteral("Radeon 780M");
      gpu.gpuClass = QStringLiteral("integrated");
      gpu.driver = QStringLiteral("amdgpu");
      gpu.kernelModule = QStringLiteral("amdgpu");
      auto second = gpu;
      second.hardwareId = QStringLiteral("pci:0000:04:00.0");
      second.pciSlot = QStringLiteral("0000:04:00.0");
      return QList<HardwareProbe::GpuHardwareIdentity>{gpu, second};
    };
    hooks.isModuleLoaded = [](const QString &) { return true; };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot snap;
      snap.rpmAvailable = true;
      snap.installedPackages = {QStringLiteral("mesa-dri-drivers"),
                                QStringLiteral("mesa-vulkan-drivers"),
                                QStringLiteral("amd-gpu-firmware")};
      snap.installedVersions = {
          {QStringLiteral("mesa-dri-drivers"), QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("mesa-vulkan-drivers"),
           QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("amd-gpu-firmware"),
           QStringLiteral("20250211-1.fc42")},
      };
      return snap;
    };
    hooks.queryUpdateCandidates = [&](bool) {
      ++updateQueryCalls;
      return QVariantMap{
          {QStringLiteral("state"), QStringLiteral("ready")},
          {QStringLiteral("source"), QStringLiteral("cache")},
          {QStringLiteral("packages"),
           QVariantList{
               QVariantMap{
                   {QStringLiteral("name"), QStringLiteral("mesa-dri-drivers")},
                   {QStringLiteral("version"), candidateMesaVersion},
                   {QStringLiteral("architecture"), QStringLiteral("x86_64")},
                   {QStringLiteral("repositoryId"),
                    QStringLiteral("ro-asd-beta")}},
               QVariantMap{
                   {QStringLiteral("name"), QStringLiteral("mesa-dri-drivers")},
                   {QStringLiteral("version"), QStringLiteral("9999")},
                   {QStringLiteral("architecture"), QStringLiteral("aarch64")}},
           }},
      };
    };

    DriverCenter center(nullptr, RoStoreClient());
    center.setUpdateCacheTtlMs(60000);
    center.setProbeHooks(hooks);

    QSignalSpy notifSpy(&center, &DriverCenter::newUpdateNotifications);

    // First check queries backend and emits 1 new notification batch.
    const auto snap1 = center.evaluateSnapshot(true, false, false);
    QCOMPARE(updateQueryCalls, 1);
    QVERIFY(snap1.anyUpdateAvailable);
    QCOMPARE(snap1.notifications.size(), 1);
    QCOMPARE(snap1.gpus.first().updateStatus,
             QStringLiteral("update_available"));
    QCOMPARE(notifSpy.count(), 1);

    // Second check within TTL hits cache (no extra DNF query) and deduplicates
    // notifications.
    fakeClock += 10000;
    center.evaluateSnapshot(true, false, false);
    QCOMPARE(updateQueryCalls, 1);
    QCOMPARE(notifSpy.count(), 1);

    // After TTL expires with a newer candidate version, queries backend and
    // emits a new notification.
    fakeClock += 70000;
    candidateMesaVersion = QStringLiteral("24.3.11-1.fc42");
    center.evaluateSnapshot(true, false, false);
    QCOMPARE(updateQueryCalls, 2);
    QCOMPARE(notifSpy.count(), 2);

    // Verify RO Store recommendation contract and boundary.
    const auto recs = center.roStoreRecommendations();
    QVERIFY(!recs.isEmpty());
    const auto firstRec = recs.first().toMap();
    QCOMPARE(firstRec.value(QStringLiteral("packageId")).toString(),
             QStringLiteral("mesa-dri-drivers"));
    QCOMPARE(firstRec.value(QStringLiteral("componentCategory")).toString(),
             QStringLiteral("mesa"));
    QCOMPARE(firstRec.value(QStringLiteral("hardwareId")).toString(),
             QStringLiteral("pci:0000:03:00.0"));
    QCOMPARE(firstRec.value(QStringLiteral("installedVersion")).toString(),
             QStringLiteral("24.3.4-1.fc42"));
    QCOMPARE(firstRec.value(QStringLiteral("availableVersion")).toString(),
             QStringLiteral("24.3.11-1.fc42"));
    QCOMPARE(
        firstRec.value(QStringLiteral("userConfirmationRequired")).toBool(),
        true);

    QCOMPARE(firstRec.value(QStringLiteral("repositoryId")).toString(),
             QStringLiteral("ro-asd-beta"));
    QVERIFY(firstRec.value(QStringLiteral("canOpenPackage")).toBool());

    const auto boundary = center.roStoreBoundary();
    QCOMPARE(boundary.value(QStringLiteral("available")).toBool(), false);
    QCOMPARE(boundary.value(QStringLiteral("contractVerified")).toBool(),
             false);
  }

  void testStoreContractWithFakeProvider() {
    using Result = RoStoreClient::Result;
    const QString package = QStringLiteral("mesa-vulkan-drivers");
    const QString repo = QStringLiteral("ro-asd-beta");
    int launches = 0;
    QStringList request;
    Result discovery = Result::Opened;
    Result operation = Result::Opened;
    int version = 1;
    bool installed = true;
    QStringList features{QStringLiteral("open_package"),
                         QStringLiteral("open_search"),
                         QStringLiteral("repository_hint")};
    RoStoreClient client(
        {[&] { return installed; },
         [&] {
           ++launches;
           return true;
         },
         [&] {
           return RoStoreClient::Capabilities{discovery, version, features};
         },
         [&](const QString &id, const QString &repository) {
           request = {QStringLiteral("package"), id, repository};
           return operation;
         },
         [&](const QString &id, const QString &repository) {
           request = {QStringLiteral("search"), id, repository};
           return operation;
         }});
    RoStorePackageRecommendation rec;
    rec.packageId = package;
    rec.repositoryId = repo;
    rec.architectureCompatibility = QStringLiteral("supported");
    rec.distributionCompatibility = QStringLiteral("supported");
    rec.availabilityStatus = QStringLiteral("available");
    rec.verificationStatus = QStringLiteral("repository_match");
    rec.verificationSource = QStringLiteral("test_provider");

    const auto status = [](const QVariantMap &result) {
      return result.value(QStringLiteral("status")).toString();
    };
    QCOMPARE(client.boundary().contractVersion, 1);
    QCOMPARE(client.boundary().status,
             QStringLiteral("package_handoff_supported"));
    QCOMPARE(status(client.open(rec, false)), QStringLiteral("rejected"));
    QVERIFY(request.isEmpty());
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("opened"));
    QCOMPARE(request, (QStringList{QStringLiteral("package"), package, repo}));
    QCOMPARE(status(client.search(rec, true)), QStringLiteral("opened"));
    QCOMPARE(request, (QStringList{QStringLiteral("search"), package, repo}));
    QCOMPARE(launches, 0);

    request.clear();
    operation = Result::TemporarilyUnavailable;
    QCOMPARE(status(client.open(rec, true)),
             QStringLiteral("temporarily_unavailable"));
    operation = Result::Failed;
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("failed"));
    operation = Result::NotFound;
    const auto wrongRepository = client.open(rec, true);
    QCOMPARE(status(wrongRepository), QStringLiteral("not_found"));
    QVERIFY(!wrongRepository.value(QStringLiteral("success")).toBool());
    QCOMPARE(launches, 0);
    operation = Result::InvalidArgument;
    QCOMPARE(status(client.open(rec, true)),
             QStringLiteral("invalid_argument"));
    request.clear();
    operation = Result::Unsupported;
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("launched"));
    operation = Result::Opened;
    request.clear();
    features.removeAll(QStringLiteral("repository_hint"));
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("launched"));
    QVERIFY(request.isEmpty());
    features.append(QStringLiteral("repository_hint"));

    version = 2;
    QCOMPARE(client.boundary().status, QStringLiteral("incompatible_contract"));
    const auto fallback = client.open(rec, true);
    QCOMPARE(status(fallback), QStringLiteral("launched"));
    QCOMPARE(fallback.value(QStringLiteral("searchPackageId")).toString(),
             package);
    QVERIFY(request.isEmpty());
    version = 1;
    discovery = Result::TemporarilyUnavailable;
    QCOMPARE(client.boundary().status,
             QStringLiteral("temporarily_unavailable"));
    discovery = Result::Failed;
    QCOMPARE(client.boundary().status, QStringLiteral("failed"));
    discovery = Result::Unsupported;
    QCOMPARE(client.boundary().status, QStringLiteral("launch_app_only"));
    QVERIFY(!client.boundary().navigationResponded);
    discovery = Result::Opened;
    QVERIFY(client.boundary().navigationResponded);

    rec.architectureCompatibility = QStringLiteral("unsupported");
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("launched"));
    rec.architectureCompatibility = QStringLiteral("supported");
    rec.verificationStatus = QStringLiteral("unverified");
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("launched"));
    QVERIFY(request.isEmpty());
    rec.packageId += QLatin1Char('\n');
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("rejected"));
    rec.packageId = package;
    rec.repositoryId = QStringLiteral("../invalid");
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("rejected"));
    rec.repositoryId = repo;
    installed = false;
    QCOMPARE(status(client.open(rec, true)), QStringLiteral("not_installed"));
  }

  void testLocalRepositorySettings() {
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QFile config(root.filePath(QStringLiteral("ro-asd.repo")));
    QVERIFY(config.open(QIODevice::WriteOnly));
    config.write("[ro-asd-beta]\nenabled=1\ngpgcheck=1\nrepo_gpgcheck=0\n"
                 "sslverify=yes\nmetadata_expire=300\n"
                 "[ro-asd-stable]\nenabled=0\n");
    config.close();
    const auto repos = readRoRepoConfiguration(root.path());
    QCOMPARE(repos.size(), 4);
    const auto beta = repos.at(1).toMap();
    QCOMPARE(beta.value(QStringLiteral("id")).toString(),
             QStringLiteral("ro-asd-beta"));
    QCOMPARE(beta.value(QStringLiteral("enabled")).toString(),
             QStringLiteral("enabled"));
    QCOMPARE(beta.value(QStringLiteral("packageGpgCheck")).toString(),
             QStringLiteral("enabled"));
    QCOMPARE(beta.value(QStringLiteral("repositoryGpgCheck")).toString(),
             QStringLiteral("disabled"));
    QCOMPARE(beta.value(QStringLiteral("tlsVerification")).toString(),
             QStringLiteral("enabled"));
    QCOMPARE(beta.value(QStringLiteral("metadataExpire")).toString(),
             QStringLiteral("300"));
    QCOMPARE(beta.value(QStringLiteral("metadataFreshness")).toString(),
             QStringLiteral("unknown"));
    QVERIFY(!beta.contains(QStringLiteral("signatureVerified")));
    QCOMPARE(repos.at(3).toMap().value(QStringLiteral("enabled")).toString(),
             QStringLiteral("disabled"));
    QCOMPARE(repos.first()
                 .toMap()
                 .value(QStringLiteral("configurationStatus"))
                 .toString(),
             QStringLiteral("not_found"));
  }

  void testExtendedHardwareCompatibilityReport() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString modulesDir = tempDir.filePath(QStringLiteral("modules"));
    const QString firmwareDir = tempDir.filePath(QStringLiteral("firmware"));
    QVERIFY(QDir().mkpath(modulesDir));
    QVERIFY(QDir().mkpath(firmwareDir));

    qputenv("RO_CONTROL_MODULES_DIR", modulesDir.toUtf8());
    qputenv("RO_CONTROL_FIRMWARE_DIR", firmwareDir.toUtf8());
    qputenv("RO_CONTROL_SECURE_BOOT_STATE", QByteArrayLiteral("enabled"));
    qputenv("RO_CONTROL_MODULE_SIGNING_OVERRIDE",
            QByteArrayLiteral("unsigned"));

    const auto report = ProviderRegistry::evaluateHardwareCompatibility();
    const auto json = report.toJson();

    QVERIFY(json.contains(QStringLiteral("kernelDevel")));
    QVERIFY(json.contains(QStringLiteral("moduleSigning")));
    QVERIFY(json.contains(QStringLiteral("firmware")));
    QVERIFY(json.contains(QStringLiteral("uncertainties")));
    QVERIFY(json.contains(QStringLiteral("rebootRequired")));
    QVERIFY(!report.uncertainties.isEmpty());

    bool foundKernelDevel = false;
    bool foundModuleSigning = false;
    bool foundFirmware = false;
    bool foundPostKernel = false;
    for (const auto &check : report.checks) {
      if (check.id == QStringLiteral("kernel_devel"))
        foundKernelDevel = true;
      if (check.id == QStringLiteral("module_signing"))
        foundModuleSigning = true;
      if (check.id == QStringLiteral("firmware_components"))
        foundFirmware = true;
      if (check.id == QStringLiteral("post_kernel_update"))
        foundPostKernel = true;
    }
    QVERIFY(foundKernelDevel);
    QVERIFY(foundModuleSigning);
    QVERIFY(foundFirmware);
    QVERIFY(foundPostKernel);

    const auto drm = tempDir.filePath(QStringLiteral("drm"));
    const auto device = drm + QStringLiteral("/card0/device");
    const auto driver = tempDir.filePath(QStringLiteral("fixture-driver"));
    QVERIFY(QDir().mkpath(device));
    QVERIFY(QDir().mkpath(driver));
    QVERIFY(QFile::link(driver, device + QStringLiteral("/driver")));
    qputenv("RO_CONTROL_DRM_ROOT", drm.toUtf8());
    qputenv("RO_CONTROL_SECURE_BOOT_STATE", QByteArrayLiteral("unknown"));
    const auto unknownBoot = ProviderRegistry::evaluateHardwareCompatibility();
    QCOMPARE(unknownBoot.secureBootState, QStringLiteral("unknown"));
    const auto signing =
        std::find_if(unknownBoot.checks.cbegin(), unknownBoot.checks.cend(),
                     [](const auto &item) {
                       return item.id == QStringLiteral("module_signing");
                     });
    QVERIFY(signing != unknownBoot.checks.cend());
    QVERIFY(unknownBoot.moduleSigning.value("unsignedCount").toInt() > 0);
    QCOMPARE(signing->status, QStringLiteral("unknown"));
    QVERIFY(!signing->summary.contains(QStringLiteral("not blocking")));
    qunsetenv("RO_CONTROL_DRM_ROOT");

    qunsetenv("RO_CONTROL_MODULES_DIR");
    qunsetenv("RO_CONTROL_FIRMWARE_DIR");
    qunsetenv("RO_CONTROL_SECURE_BOOT_STATE");
    qunsetenv("RO_CONTROL_MODULE_SIGNING_OVERRIDE");
  }

  void testDriverPageQmlWithUniversalDriverCenter() {
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    NvidiaDetector detector;
    NvidiaInstaller installer;
    NvidiaUpdater updater;
    DriverCenter center;
    center.attachNvidiaBackends(&detector, &installer, &updater);

    auto hooks = makeBaseHooks();
    hooks.queryGpus = [](bool) {
      HardwareProbe::GpuHardwareIdentity igpu;
      igpu.hardwareId = QStringLiteral("pci:0000:00:02.0");
      igpu.vendor = QStringLiteral("Intel");
      igpu.vendorId = QStringLiteral("0x8086");
      igpu.model = QStringLiteral("UHD Graphics");
      igpu.gpuClass = QStringLiteral("integrated");
      igpu.driver = QStringLiteral("i915");
      igpu.kernelModule = QStringLiteral("i915");

      HardwareProbe::GpuHardwareIdentity dgpu;
      dgpu.hardwareId = QStringLiteral("pci:0000:01:00.0");
      dgpu.vendor = QStringLiteral("AMD");
      dgpu.vendorId = QStringLiteral("0x1002");
      dgpu.model = QStringLiteral("Radeon RX 7600");
      dgpu.gpuClass = QStringLiteral("discrete");
      dgpu.driver = QStringLiteral("amdgpu");
      dgpu.kernelModule = QStringLiteral("amdgpu");

      return QList<HardwareProbe::GpuHardwareIdentity>{igpu, dgpu};
    };
    hooks.isModuleLoaded = [](const QString &) { return true; };
    hooks.queryRpm = [](const QStringList &, bool) {
      HardwareProbe::RpmPackageSnapshot snap;
      snap.rpmAvailable = true;
      snap.installedPackages = {QStringLiteral("mesa-dri-drivers"),
                                QStringLiteral("mesa-vulkan-drivers"),
                                QStringLiteral("linux-firmware")};
      snap.installedVersions = {
          {QStringLiteral("mesa-dri-drivers"), QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("mesa-vulkan-drivers"),
           QStringLiteral("24.3.4-1.fc42")},
          {QStringLiteral("linux-firmware"), QStringLiteral("20250211-1.fc42")},
      };
      return snap;
    };
    center.setProbeHooks(hooks);
    center.evaluateSnapshot(true, false, true);

    QQmlEngine engine;
    const QUrl pageUrl = QUrl::fromLocalFile(
        QStringLiteral(RO_CONTROL_SOURCE_DIR "/src/qml/pages/DriverPage.qml"));
    QQmlComponent component(&engine, pageUrl);
    QVERIFY2(component.status() == QQmlComponent::Ready,
             qPrintable(component.errorString()));

    QVariantMap props;
    props.insert(QStringLiteral("nvidiaDetector"),
                 QVariant::fromValue(&detector));
    props.insert(QStringLiteral("nvidiaInstaller"),
                 QVariant::fromValue(&installer));
    props.insert(QStringLiteral("nvidiaUpdater"),
                 QVariant::fromValue(&updater));
    props.insert(QStringLiteral("driverCenter"), QVariant::fromValue(&center));

    QScopedPointer<QObject> obj(component.createWithInitialProperties(props));
    QVERIFY2(!obj.isNull(), qPrintable(component.errorString()));

    // Without an NVIDIA card the page still says how the other cards are doing.
    const auto cards = visualItems(qobject_cast<QQuickItem *>(obj.get()),
                                   QStringLiteral("gpuDriverCard"));
    QCOMPARE(cards.size(), 2);
    for (const QQuickItem *card : cards) {
      QVERIFY(card->property("visible").toBool());
      QCOMPARE(card->property("tone").toString(), QStringLiteral("success"));
      QVERIFY(card->property("actionText").toString().isEmpty());
      QCOMPARE(card->property("secondaryText").toString(),
               QStringLiteral("Add video decoding"));
    }
    auto *firmwareButton = obj->findChild<QObject *>("refreshDriverFirmware");
    QVERIFY(firmwareButton);
    QCOMPARE(firmwareButton->property("text").toString(), "Check firmware");
    QVERIFY(firmwareButton->property("activeFocusOnTab").toBool());
    QSignalSpy firmwareCompleted(&center,
                                 &DriverCenter::firmwareRefreshCompleted);
    QVERIFY(QMetaObject::invokeMethod(firmwareButton, "clicked"));
    QTRY_COMPARE(firmwareCompleted.size(), 1);
  }
};

QTEST_MAIN(TestDriverCenter)
#include "test_driver_center.moc"
