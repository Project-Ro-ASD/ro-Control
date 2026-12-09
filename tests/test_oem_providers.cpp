#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "oem/oemcenter.h"
#include "system/hardwareprobe.h"
#include "system/providercontract.h"

using namespace RoControl;

namespace {

bool writeFile(const QString &path, const QString &content) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
    return false;
  }
  f.write(content.toUtf8());
  return true;
}

} // namespace

class TestOemProviders : public QObject {
  Q_OBJECT

private slots:
  void init() {
    qunsetenv("RO_CONTROL_DMI_DIR");
    qunsetenv("RO_CONTROL_DEVICETREE_MODEL_PATH");
    qunsetenv("RO_CONTROL_VIRTUALIZATION_HINT");
    qunsetenv("RO_CONTROL_OEM_SYSFS_ROOT");
    HardwareProbe::invalidateAllCaches();
    OemCenter::invalidateToolCache();
  }

  void cleanup() {
    qunsetenv("RO_CONTROL_DMI_DIR");
    qunsetenv("RO_CONTROL_DEVICETREE_MODEL_PATH");
    qunsetenv("RO_CONTROL_VIRTUALIZATION_HINT");
    qunsetenv("RO_CONTROL_OEM_SYSFS_ROOT");
    HardwareProbe::invalidateAllCaches();
    OemCenter::invalidateToolCache();
  }

  void testVendorNameNormalization() {
    QString id;
    QCOMPARE(HardwareProbe::normalizeSystemVendor(
                 QStringLiteral("ASUSTeK COMPUTER INC."), &id),
             QStringLiteral("ASUS"));
    QCOMPARE(id, QStringLiteral("asus"));

    QCOMPARE(HardwareProbe::normalizeSystemVendor(
                 QStringLiteral("Micro-Star International Co., Ltd."), &id),
             QStringLiteral("MSI"));
    QCOMPARE(id, QStringLiteral("msi"));

    QCOMPARE(
        HardwareProbe::normalizeSystemVendor(QStringLiteral("LENOVO"), &id),
        QStringLiteral("Lenovo"));
    QCOMPARE(id, QStringLiteral("lenovo"));

    QCOMPARE(
        HardwareProbe::normalizeSystemVendor(QStringLiteral("Dell Inc."), &id),
        QStringLiteral("Dell"));
    QCOMPARE(id, QStringLiteral("dell"));

    QCOMPARE(HardwareProbe::normalizeSystemVendor(
                 QStringLiteral("Hewlett-Packard"), &id),
             QStringLiteral("HP"));
    QCOMPARE(id, QStringLiteral("hp"));

    QCOMPARE(
        HardwareProbe::normalizeSystemVendor(QStringLiteral("Acer Inc."), &id),
        QStringLiteral("Acer"));
    QCOMPARE(id, QStringLiteral("acer"));

    QCOMPARE(HardwareProbe::normalizeSystemVendor(
                 QStringLiteral("Framework Computer Inc"), &id),
             QStringLiteral("Framework"));
    QCOMPARE(id, QStringLiteral("framework"));

    // Placeholders and corrupted strings must normalize to empty / generic.
    QCOMPARE(HardwareProbe::normalizeSystemVendor(
                 QStringLiteral("To Be Filled By O.E.M."), &id),
             QString());
    QCOMPARE(id, QStringLiteral("generic"));

    QCOMPARE(HardwareProbe::normalizeDmiValue(
                 QStringLiteral("Default string\x01\x02")),
             QString());
    QCOMPARE(HardwareProbe::normalizeDmiValue(QStringLiteral("00000000")),
             QString());
  }

  void testBoardVendorNotEquatedWithSystemBrand() {
    HardwareProbe::DmiInfo dmi;
    dmi.sysVendor = QStringLiteral("System manufacturer");
    dmi.productName = QStringLiteral("System Product Name");
    dmi.boardVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
    dmi.boardName = QStringLiteral("ROG STRIX B650E-F GAMING WIFI");
    dmi.chassisType = QStringLiteral("3"); // Desktop
    dmi.biosVendor = QStringLiteral("American Megatrends Inc.");
    dmi.biosVersion = QStringLiteral("2613");

    const auto id = HardwareProbe::buildVendorHardwareIdentity(
        dmi, QStringLiteral("x86_64"));
    QCOMPARE(id.canonicalVendorId, QStringLiteral("generic"));
    QCOMPARE(id.canonicalVendorName, QStringLiteral("Generic Linux"));
    QVERIFY(!id.vendorRecognized);
    QVERIFY(id.isCustomBuild);
    QCOMPARE(id.boardVendorNormalized, QStringLiteral("ASUS"));
    QCOMPARE(id.boardCanonicalVendorId, QStringLiteral("asus"));
    QCOMPARE(id.boardName, QStringLiteral("ROG STRIX B650E-F GAMING WIFI"));
    QCOMPARE(id.deviceClass, QStringLiteral("desktop"));
  }

  void testLenovoThinkPadModelAndDmiFixturePrivacy() {
    QTemporaryDir dmiDir;
    QVERIFY(dmiDir.isValid());
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("sys_vendor")),
                      QStringLiteral("LENOVO\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("product_name")),
                      QStringLiteral("21HM002GUS\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("product_version")),
                      QStringLiteral("ThinkPad X1 Carbon Gen 11\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("product_family")),
                      QStringLiteral("ThinkPad X1 Carbon Gen 11\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("board_vendor")),
                      QStringLiteral("LENOVO\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("board_name")),
                      QStringLiteral("21HM002GUS\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("bios_vendor")),
                      QStringLiteral("LENOVO\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("bios_version")),
                      QStringLiteral("N3XET50W\n")));
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("chassis_type")),
                      QStringLiteral("10\n")));
    // Sensitive identifiers that MUST NEVER be read or leaked in telemetry.
    QVERIFY(writeFile(dmiDir.filePath(QStringLiteral("product_serial")),
                      QStringLiteral("SECRET-SERIAL-9999\n")));
    QVERIFY(
        writeFile(dmiDir.filePath(QStringLiteral("product_uuid")),
                  QStringLiteral("11111111-2222-3333-4444-555555555555\n")));

    qputenv("RO_CONTROL_DMI_DIR", dmiDir.path().toUtf8());
    qputenv("RO_CONTROL_VIRTUALIZATION_HINT", "none");
    HardwareProbe::invalidateHardwareCaches();

    const auto id = HardwareProbe::queryVendorHardwareIdentity(true);
    QCOMPARE(id.canonicalVendorId, QStringLiteral("lenovo"));
    QCOMPARE(id.canonicalVendorName, QStringLiteral("Lenovo"));
    QVERIFY(id.vendorRecognized);
    QCOMPARE(id.productModel, QStringLiteral("ThinkPad X1 Carbon Gen 11"));
    QCOMPARE(id.deviceClass, QStringLiteral("laptop"));
    QCOMPARE(id.detectionSource, QStringLiteral("dmi_sysfs"));
    QCOMPARE(id.detectionConfidence, QStringLiteral("high"));

    const QByteArray serialized =
        QJsonDocument(id.toJson()).toJson(QJsonDocument::Compact);
    QVERIFY(!serialized.contains("SECRET-SERIAL-9999"));
    QVERIFY(!serialized.contains("11111111-2222-3333-4444-555555555555"));
  }

  void testVirtualMachineAndArmDeviceTreeFallback() {
    // 1. Virtual Machine -> always Generic Linux fallback
    HardwareProbe::DmiInfo vmDmi;
    vmDmi.sysVendor = QStringLiteral("QEMU");
    vmDmi.productName = QStringLiteral("Standard PC (Q35 + ICH9, 2009)");
    vmDmi.biosVendor = QStringLiteral("EFI Development Kit II / OVMF");

    const auto vmId = HardwareProbe::buildVendorHardwareIdentity(
        vmDmi, QStringLiteral("x86_64"));
    QVERIFY(vmId.isVirtualMachine);
    QCOMPARE(vmId.canonicalVendorId, QStringLiteral("generic"));
    QCOMPARE(vmId.deviceClass, QStringLiteral("virtual_machine"));
    QVERIFY(!vmId.vendorRecognized);

    // 2. ARM DeviceTree when DMI is missing
    HardwareProbe::DmiInfo emptyDmi;
    const auto armId = HardwareProbe::buildVendorHardwareIdentity(
        emptyDmi, QStringLiteral("aarch64"),
        QStringLiteral("Raspberry Pi 5 Model B Rev 1.0"));
    QVERIFY(armId.isArmDevice);
    QCOMPARE(armId.detectionSource, QStringLiteral("devicetree"));
    QCOMPARE(armId.productModel,
             QStringLiteral("Raspberry Pi 5 Model B Rev 1.0"));
    QCOMPARE(armId.canonicalVendorId, QStringLiteral("generic"));
    QCOMPARE(armId.deviceClass, QStringLiteral("embedded_arm"));

    // 3. Completely missing DMI + no DeviceTree -> unverified, no fake brand
    const auto missingId = HardwareProbe::buildVendorHardwareIdentity(
        emptyDmi, QStringLiteral("x86_64"));
    QCOMPARE(missingId.canonicalVendorId, QStringLiteral("generic"));
    QCOMPARE(missingId.detectionSource, QStringLiteral("fallback_none"));
    QCOMPARE(missingId.detectionConfidence, QStringLiteral("unverified"));
    QVERIFY(!missingId.vendorRecognized);
  }

  void testAsusSysfsCapabilitiesToolsAndRoStoreReadiness() {
    QTemporaryDir sysfs;
    QVERIFY(sysfs.isValid());
    QVERIFY(writeFile(
        sysfs.filePath(QStringLiteral("firmware/acpi/platform_profile")),
        QStringLiteral("balanced\n")));
    QVERIFY(writeFile(sysfs.filePath(QStringLiteral(
                          "firmware/acpi/platform_profile_choices")),
                      QStringLiteral("quiet balanced performance\n")));
    QVERIFY(writeFile(
        sysfs.filePath(QStringLiteral("class/power_supply/BAT0/type")),
        QStringLiteral("Battery\n")));
    QVERIFY(
        writeFile(sysfs.filePath(QStringLiteral(
                      "class/power_supply/BAT0/charge_control_end_threshold")),
                  QStringLiteral("80\n")));
    QVERIFY(
        writeFile(sysfs.filePath(QStringLiteral(
                      "devices/platform/asus-nb-wmi/throttle_thermal_policy")),
                  QStringLiteral("0\n")));
    QVERIFY(writeFile(sysfs.filePath(QStringLiteral(
                          "devices/platform/asus-nb-wmi/gpu_mux_mode")),
                      QStringLiteral("1\n")));
    QVERIFY(writeFile(
        sysfs.filePath(QStringLiteral("class/hwmon/hwmon0/temp1_input")),
        QStringLiteral("48000\n")));
    QVERIFY(writeFile(sysfs.filePath(QStringLiteral(
                          "class/leds/asus::kbd_backlight/brightness")),
                      QStringLiteral("2\n")));
    QVERIFY(writeFile(sysfs.filePath(QStringLiteral(
                          "class/leds/asus::kbd_backlight/max_brightness")),
                      QStringLiteral("3\n")));
    QVERIFY(writeFile(
        sysfs.filePath(QStringLiteral("class/leds/asus::aura_rgb/brightness")),
        QStringLiteral("1\n")));

    OemProbeHooks hooks;
    hooks.sysfsRoot = sysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo dmi;
      dmi.sysVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
      dmi.productName = QStringLiteral("ROG Zephyrus G14 GA402XV");
      dmi.productFamily = QStringLiteral("ROG Zephyrus G14");
      dmi.chassisType = QStringLiteral("10");
      return HardwareProbe::buildVendorHardwareIdentity(
          dmi, QStringLiteral("x86_64"));
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("asus_nb_wmi");
    };
    hooks.isToolInstalled = [](const QString &bin) {
      return bin == QStringLiteral("asusctl") ||
             bin == QStringLiteral("powerprofilesctl");
    };
    hooks.queryToolVersion = [](const QString &bin) {
      return bin == QStringLiteral("asusctl") ? QStringLiteral("6.0.12")
                                              : QStringLiteral("0.21");
    };
    hooks.queryServiceStatus = [](const QString &svc) {
      if (svc == QStringLiteral("asusd.service") ||
          svc == QStringLiteral("power-profiles-daemon.service")) {
        return QStringLiteral("active");
      }
      return QStringLiteral("not_found");
    };
    hooks.analyzeHybridGraphics = []() {
      HybridGraphicsInfo h;
      h.topology = QStringLiteral("hybrid_igpu_dgpu");
      h.isHybrid = true;
      h.gpuCount = 2;
      h.sessionType = QStringLiteral("wayland");
      h.renderOffloadStatus = QStringLiteral("supported");
      h.renderOffloadReason =
          QStringLiteral("DRI_PRIME / PRIME offload ready.");
      return h;
    };

    OemCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true);

    QCOMPARE(snap.activeProvider.providerId, QStringLiteral("oem.asus"));
    QCOMPARE(snap.activeProvider.displayName,
             QStringLiteral("ASUS Device Center"));
    QVERIFY(snap.activeProvider.dynamicTabEligible);
    QVERIFY(center.showVendorTab());
    QCOMPARE(snap.activeProvider.status, ProviderStatus::Ready);
    QCOMPARE(snap.activeProvider.activeKernelDriver,
             QStringLiteral("asus_nb_wmi"));
    QCOMPARE(snap.performanceProfile.currentProfile,
             QStringLiteral("balanced"));
    QVERIFY(snap.performanceProfile.canControl);
    QCOMPARE(snap.batteryManagement.chargeEndThreshold, 80);

    // Verify all 10 capabilities were evaluated and ProviderDescriptor works.
    QCOMPARE(snap.activeProvider.capabilities.size(), 10);
    const auto providerDesc =
        snap.activeProvider.toProviderDescriptor(snap.identity);
    QCOMPARE(providerDesc.domain, ProviderDomain::OemDevice);
    QVERIFY(providerDesc.supportsCapability(
        QStringLiteral("platform_performance_profile")));
    QVERIFY(providerDesc.supportsCapability(
        QStringLiteral("battery_charge_limit")));
    QVERIFY(providerDesc.supportsCapability(QStringLiteral("fan_profile")));
    QVERIFY(
        providerDesc.supportsCapability(QStringLiteral("keyboard_backlight")));
    QVERIFY(providerDesc.supportsCapability(QStringLiteral("rgb_lighting")));
    QVERIFY(
        providerDesc.supportsCapability(QStringLiteral("mux_render_offload")));

    // Verify RO Store recommendation readiness & honest boundary.
    QVERIFY(!snap.packageRecommendations.isEmpty());
    QCOMPARE(snap.roStoreBoundary.status, QStringLiteral("not_integrated"));
    QVERIFY(!snap.roStoreBoundary.available);
    const auto roRec =
        snap.packageRecommendations.first().toRoStoreRecommendation();
    QVERIFY(roRec.userConfirmationRequired);
    QCOMPARE(roRec.handoffTarget, QStringLiteral("unavailable"));
  }

  void testInstalledButIncompatibleToolIsReportedHonestly() {
    QTemporaryDir emptySysfs;
    QVERIFY(emptySysfs.isValid());

    OemProbeHooks hooks;
    hooks.sysfsRoot = emptySysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo dmi;
      dmi.sysVendor = QStringLiteral("Dell Inc.");
      dmi.productName = QStringLiteral("XPS 15 9530");
      dmi.chassisType = QStringLiteral("10");
      return HardwareProbe::buildVendorHardwareIdentity(
          dmi, QStringLiteral("x86_64"));
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("dell_laptop");
    };
    // asusctl happens to be installed on a Dell laptop!
    hooks.isToolInstalled = [](const QString &bin) {
      return bin == QStringLiteral("asusctl");
    };
    hooks.queryToolVersion = [](const QString &) {
      return QStringLiteral("6.0.12");
    };
    hooks.queryServiceStatus = [](const QString &) {
      return QStringLiteral("inactive");
    };
    hooks.analyzeHybridGraphics = []() { return HybridGraphicsInfo{}; };

    OemCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true);

    QCOMPARE(snap.activeProvider.providerId, QStringLiteral("oem.dell"));
    QCOMPARE(snap.activeProvider.displayName,
             QStringLiteral("Dell Device Center"));
    QVERIFY(center.showVendorTab());

    bool foundAsusctl = false;
    for (const auto &tool : snap.activeProvider.tools) {
      if (tool.id == QStringLiteral("asusctl")) {
        foundAsusctl = true;
        QCOMPARE(tool.installStatus, QStringLiteral("installed"));
        QVERIFY(!tool.hardwareCompatible);
        QCOMPARE(tool.compatibilityStatus,
                 QStringLiteral("incompatible_hardware"));
      }
    }
    QVERIFY(foundAsusctl);
  }

  void testGenericFallbackHidesVendorTabAndAsyncRefreshWorks() {
    QTemporaryDir emptySysfs;
    QVERIFY(emptySysfs.isValid());

    OemProbeHooks hooks;
    hooks.sysfsRoot = emptySysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo vmDmi;
      vmDmi.sysVendor = QStringLiteral("QEMU");
      vmDmi.productName = QStringLiteral("Standard PC");
      return HardwareProbe::buildVendorHardwareIdentity(
          vmDmi, QStringLiteral("x86_64"));
    };
    hooks.isModuleLoaded = [](const QString &) { return false; };
    hooks.isToolInstalled = [](const QString &) { return false; };
    hooks.queryServiceStatus = [](const QString &) {
      return QStringLiteral("not_found");
    };
    hooks.analyzeHybridGraphics = []() { return HybridGraphicsInfo{}; };

    OemCenter center;
    center.setProbeHooks(hooks);

    QSignalSpy snapSpy(&center, &OemCenter::snapshotChanged);
    center.refreshAsync(true);
    QTRY_VERIFY_WITH_TIMEOUT(snapSpy.count() >= 1 && !center.busy(), 3000);

    QCOMPARE(center.vendorId(), QStringLiteral("generic"));
    QVERIFY(!center.showVendorTab());
    QCOMPARE(center.snapshot().activeProvider.providerId,
             QStringLiteral("oem.generic"));
    QVERIFY(center.snapshot().activeProvider.isGenericFallback);
  }
};

QTEST_GUILESS_MAIN(TestOemProviders)
#include "test_oem_providers.moc"
