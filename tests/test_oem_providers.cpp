#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>

#include <atomic>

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

// An ASUS laptop with a battery that stops charging at 80%, asusd and the
// service that switches power modes on Fedora.
OemProbeHooks asusLaptop(const QTemporaryDir &sysfs) {
  const auto battery =
      sysfs.filePath(QStringLiteral("class/power_supply/BAT0/"));
  writeFile(battery + QStringLiteral("type"), QStringLiteral("Battery\n"));
  writeFile(battery + QStringLiteral("charge_control_end_threshold"),
            QStringLiteral("80\n"));
  writeFile(sysfs.filePath(QStringLiteral("firmware/acpi/platform_profile")),
            QStringLiteral("balanced\n"));

  OemProbeHooks hooks;
  hooks.sysfsRoot = sysfs.path();
  hooks.queryIdentity = [](bool) {
    HardwareProbe::DmiInfo dmi;
    dmi.sysVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
    dmi.productName = QStringLiteral("ROG Zephyrus G14");
    dmi.chassisType = QStringLiteral("10");
    return HardwareProbe::buildVendorHardwareIdentity(dmi,
                                                      QStringLiteral("x86_64"));
  };
  hooks.isModuleLoaded = [](const QString &module) {
    return module == QStringLiteral("asus_nb_wmi");
  };
  hooks.isToolInstalled = [](const QString &bin) {
    return bin == QStringLiteral("asusctl");
  };
  hooks.queryToolVersion = [](const QString &) {
    return QStringLiteral("6.0.12");
  };
  hooks.queryServiceStatus = [](const QString &service) {
    return service == QStringLiteral("asusd.service") ||
                   service == QStringLiteral("tuned-ppd.service")
               ? QStringLiteral("active")
               : QStringLiteral("not_found");
  };
  hooks.analyzeHybridGraphics = []() { return HybridGraphicsInfo{}; };
  return hooks;
}

} // namespace

// Stands in for asusd, which owns the charge limit of ASUS batteries. Like the
// real service, and unlike an exported Qt property, it accepts only a byte.
class AsusdPlatform : public QDBusVirtualObject {
  Q_OBJECT

public:
  int limit = 80;
  bool ignoresWrites = false;

  QString introspect(const QString &) const override {
    return QStringLiteral("<interface name=\"xyz.ljones.Platform\">"
                          "<property name=\"ChargeControlEndThreshold\" "
                          "type=\"y\" access=\"readwrite\"/></interface>");
  }

  bool handleMessage(const QDBusMessage &message,
                     const QDBusConnection &bus) override {
    const auto arguments = message.arguments();
    if (message.interface() !=
            QStringLiteral("org.freedesktop.DBus.Properties") ||
        arguments.value(0) != QStringLiteral("xyz.ljones.Platform") ||
        arguments.value(1) != QStringLiteral("ChargeControlEndThreshold"))
      return false;
    if (message.member() == QStringLiteral("Get"))
      return bus.send(message.createReply(QVariant::fromValue(
          QDBusVariant(QVariant::fromValue(static_cast<uchar>(limit))))));
    const auto value = arguments.value(2).value<QDBusVariant>().variant();
    if (value.typeId() != QMetaType::UChar)
      return bus.send(message.createErrorReply(
          QDBusError::InvalidArgs, QStringLiteral("incorrect type")));
    if (!ignoresWrites)
      limit = value.toInt();
    return bus.send(message.createReply());
  }
};

class TestOemProviders : public QObject {
  Q_OBJECT

  QTemporaryDir m_busDir;
  QProcess m_bus;
  QString m_busAddress;

private slots:
  // No test may reach the services of the computer it runs on.
  void initTestCase() {
    QVERIFY(m_busDir.isValid());
    const auto config = m_busDir.filePath(QStringLiteral("bus.conf"));
    QVERIFY(writeFile(
        config,
        QStringLiteral("<busconfig><type>session</type>"
                       "<listen>unix:tmpdir=%1</listen>"
                       "<policy context='default'><allow send_destination='*'/>"
                       "<allow receive_sender='*'/><allow own='*'/>"
                       "</policy></busconfig>")
            .arg(m_busDir.path())));
    m_bus.start(QStringLiteral("dbus-daemon"),
                {QStringLiteral("--nofork"),
                 QStringLiteral("--print-address=1"),
                 QStringLiteral("--config-file=") + config});
    if (m_bus.waitForStarted() && m_bus.waitForReadyRead(10000))
      m_busAddress = QString::fromUtf8(m_bus.readLine().trimmed());
    qputenv("DBUS_SYSTEM_BUS_ADDRESS",
            m_busAddress.isEmpty() ? "unix:path=/nonexistent/ro-control-test"
                                   : m_busAddress.toUtf8());
  }

  void cleanupTestCase() {
    QDBusConnection::disconnectFromBus(QStringLiteral("asusd"));
    m_bus.terminate();
    m_bus.waitForFinished(3000);
  }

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

  void testRoAsdMatchesFedoraOemDistros() {
    const QStringList distros = {QStringLiteral("Fedora 44"),
                                 QStringLiteral("Fedora 45")};
    QCOMPARE(oemDistributionCompatibility(QStringLiteral("ro-asd"),
                                          QStringLiteral("44"), true, distros),
             QStringLiteral("supported"));
    QCOMPARE(oemDistributionCompatibility(QStringLiteral("fedora"),
                                          QStringLiteral("45"), true, distros),
             QStringLiteral("supported"));
    QCOMPARE(oemDistributionCompatibility(QStringLiteral("ro-asd"),
                                          QStringLiteral("43"), true, distros),
             QStringLiteral("unsupported"));
    QCOMPARE(oemDistributionCompatibility(QStringLiteral("ubuntu"),
                                          QStringLiteral("44"), false, distros),
             QStringLiteral("unsupported"));
    QVERIFY(oemDistributionCompatibility(QString(), QStringLiteral("44"), false,
                                         distros)
                .isEmpty());
    QVERIFY(oemDistributionCompatibility(QStringLiteral("ro-asd"),
                                         QStringLiteral("44"), true, {})
                .isEmpty());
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
    QCOMPARE(snap.roStoreBoundary.status, QStringLiteral("not_installed"));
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

  void testMakerPageNeedsASettingOfItsOwn_data() {
    QTest::addColumn<bool>("battery");
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("value");
    QTest::addColumn<bool>("shown");

    QTest::newRow("power mode only")
        << false << QString() << QString() << false;
    QTest::newRow("battery without a limit")
        << true << QString() << QString() << false;
    QTest::newRow("fan state")
        << false
        << QStringLiteral(
               "devices/platform/asus-nb-wmi/throttle_thermal_policy")
        << QStringLiteral("0") << false;
    QTest::newRow("charge limit")
        << true
        << QStringLiteral(
               "class/power_supply/BAT0/charge_control_end_threshold")
        << QStringLiteral("100") << true;
    QTest::newRow("conservation mode")
        << true
        << QStringLiteral("bus/platform/drivers/ideapad_acpi/VPC2004:00/"
                          "conservation_mode")
        << QStringLiteral("0") << true;
    QTest::newRow("keyboard light")
        << false
        << QStringLiteral("class/leds/asus::kbd_backlight/max_brightness")
        << QStringLiteral("3") << true;
    QTest::newRow("graphics switch")
        << false << QStringLiteral("devices/platform/asus-nb-wmi/gpu_mux_mode")
        << QStringLiteral("1") << true;
  }

  // Current desktop boards name their maker as the maker of the computer.
  void testMakerPageNeedsASettingOfItsOwn() {
    QFETCH(bool, battery);
    QFETCH(QString, file);
    QFETCH(QString, value);
    QFETCH(bool, shown);

    QTemporaryDir sysfs;
    QVERIFY(writeFile(
        sysfs.filePath(QStringLiteral("firmware/acpi/platform_profile")),
        QStringLiteral("balanced\n")));
    if (battery) {
      QVERIFY(writeFile(
          sysfs.filePath(QStringLiteral("class/power_supply/BAT0/type")),
          QStringLiteral("Battery\n")));
    }
    if (!file.isEmpty())
      QVERIFY(writeFile(sysfs.filePath(file), value + QLatin1Char('\n')));

    OemProbeHooks hooks;
    hooks.sysfsRoot = sysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo dmi;
      dmi.sysVendor = QStringLiteral("ASUS");
      dmi.productName = QStringLiteral("System Product Name");
      dmi.boardVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
      dmi.boardName = QStringLiteral("ROG STRIX B650E-F GAMING WIFI");
      dmi.chassisType = QStringLiteral("3");
      return HardwareProbe::buildVendorHardwareIdentity(
          dmi, QStringLiteral("x86_64"));
    };
    hooks.isModuleLoaded = [](const QString &) { return false; };
    hooks.isToolInstalled = [](const QString &) { return false; };
    hooks.queryServiceStatus = [](const QString &) {
      return QStringLiteral("not_found");
    };
    hooks.analyzeHybridGraphics = []() {
      HybridGraphicsInfo h;
      h.isHybrid = true;
      h.gpuCount = 2;
      h.renderOffloadStatus = QStringLiteral("supported");
      return h;
    };

    OemCenter center;
    center.setProbeHooks(hooks);
    center.evaluateSnapshot(true);
    QCOMPARE(center.vendorId(), QStringLiteral("asus"));
    QCOMPARE(center.showVendorTab(), shown);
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

  void testToolVersionMismatchSessionAndVerifiedAppLaunch() {
    QTemporaryDir sysfs;
    QVERIFY(sysfs.isValid());

    OemProbeHooks hooks;
    hooks.sysfsRoot = sysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo dmi;
      dmi.sysVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
      dmi.productName = QStringLiteral("ROG Strix G16");
      dmi.productFamily = QStringLiteral("ROG");
      dmi.chassisType = QStringLiteral("10");
      return HardwareProbe::buildVendorHardwareIdentity(
          dmi, QStringLiteral("x86_64"));
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("asus_nb_wmi");
    };
    hooks.isToolInstalled = [](const QString &bin) {
      return bin == QStringLiteral("asusctl") ||
             bin == QStringLiteral("rog-control-center") ||
             bin == QStringLiteral("supergfxctl");
    };
    // supergfxctl has an outdated version (3.2.0 < 5.0.0 minimum)
    hooks.queryToolVersion = [](const QString &bin) {
      if (bin == QStringLiteral("supergfxctl")) {
        return QStringLiteral("3.2.0");
      }
      return QStringLiteral("6.0.12");
    };
    hooks.queryServiceStatus = [](const QString &svc) {
      if (svc == QStringLiteral("asusd.service") ||
          svc == QStringLiteral("supergfxd.service")) {
        return QStringLiteral("active");
      }
      return QStringLiteral("not_found");
    };
    hooks.isGraphicalSession = []() { return true; };
    hooks.hasDesktopEntry = [](const QString &desktopId) {
      return desktopId == QStringLiteral("rog-control-center.desktop");
    };
    hooks.analyzeHybridGraphics = []() { return HybridGraphicsInfo{}; };

    QString launchedTool;
    QString launchedMethod;
    QString launchedTarget;
    hooks.launchVendorTool = [&](const QString &toolId, const QString &method,
                                 const QString &target) {
      launchedTool = toolId;
      launchedMethod = method;
      launchedTarget = target;
      return true;
    };

    OemCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true);

    bool checkedSupergfx = false;
    bool checkedRogGui = false;
    for (const auto &tool : snap.activeProvider.tools) {
      if (tool.id == QStringLiteral("supergfxctl")) {
        checkedSupergfx = true;
        QVERIFY(tool.versionMismatch);
        QCOMPARE(tool.versionStatus, QStringLiteral("mismatch"));
        QVERIFY(!tool.availableInCurrentSession);
        QVERIFY(!tool.canLaunch);
      }
      if (tool.id == QStringLiteral("rog-control-center")) {
        checkedRogGui = true;
        QVERIFY(!tool.versionMismatch);
        QVERIFY(tool.availableInCurrentSession);
        QCOMPARE(tool.launchMethod, QStringLiteral("desktop_entry"));
        QVERIFY(tool.canLaunch);
      }
    }
    QVERIFY(checkedSupergfx);
    QVERIFY(checkedRogGui);

    // 1. Unconfirmed launch must be rejected.
    const QVariantMap unconfirmed =
        center.launchVendorTool(QStringLiteral("rog-control-center"), false);
    QVERIFY(!unconfirmed.value(QStringLiteral("success")).toBool());
    QCOMPARE(unconfirmed.value(QStringLiteral("status")).toString(),
             QStringLiteral("rejected"));
    QVERIFY(launchedTool.isEmpty());

    // 2. Arbitrary / CLI-only binary launch must be rejected.
    const QVariantMap arbitrary =
        center.launchVendorTool(QStringLiteral("/bin/sh"), true);
    QVERIFY(!arbitrary.value(QStringLiteral("success")).toBool());
    QCOMPARE(arbitrary.value(QStringLiteral("status")).toString(),
             QStringLiteral("rejected"));

    const QVariantMap cliOnly =
        center.launchVendorTool(QStringLiteral("asusctl"), true);
    QVERIFY(!cliOnly.value(QStringLiteral("success")).toBool());
    QCOMPARE(cliOnly.value(QStringLiteral("status")).toString(),
             QStringLiteral("rejected"));

    // 3. Confirmed allowlisted GUI launch succeeds via verified desktop_entry.
    const QVariantMap ok =
        center.launchVendorTool(QStringLiteral("rog-control-center"), true);
    QVERIFY(ok.value(QStringLiteral("success")).toBool());
    QCOMPARE(ok.value(QStringLiteral("status")).toString(),
             QStringLiteral("launched"));
    QCOMPARE(launchedTool, QStringLiteral("rog-control-center"));
    QCOMPARE(launchedMethod, QStringLiteral("desktop_entry"));
    QCOMPARE(launchedTarget, QStringLiteral("rog-control-center.desktop"));
  }

  void testSafeControlsConfirmationValidationAndVerification() {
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

    OemProbeHooks hooks;
    hooks.sysfsRoot = sysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo dmi;
      dmi.sysVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
      dmi.productName = QStringLiteral("ROG Zephyrus G14");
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
    hooks.queryToolVersion = [](const QString &) {
      return QStringLiteral("6.0.12");
    };
    hooks.queryServiceStatus = [](const QString &svc) {
      if (svc == QStringLiteral("asusd.service") ||
          svc == QStringLiteral("power-profiles-daemon.service")) {
        return QStringLiteral("active");
      }
      return QStringLiteral("not_found");
    };
    hooks.queryKbdBacklightUpower = [](int *cur, int *max) {
      *cur = 1;
      *max = 3;
      return true;
    };
    hooks.analyzeHybridGraphics = []() { return HybridGraphicsInfo{}; };

    bool simulateVerifyMismatch = false;
    hooks.setBatteryChargeLimit = [&](const QString &bat, int percent) {
      OemActionResult r;
      if (simulateVerifyMismatch) {
        r.success = false;
        r.status = QStringLiteral("verification_failed");
        r.verifiedValue = QStringLiteral("80");
        r.message = QStringLiteral("Read-back mismatch.");
        return r;
      }
      r.success = (bat == QStringLiteral("BAT0"));
      r.status =
          r.success ? QStringLiteral("applied") : QStringLiteral("failed");
      r.verifiedValue = QString::number(percent);
      r.message = QStringLiteral("Battery charge limit verified.");
      return r;
    };
    hooks.setKeyboardBacklight = [](const QString &, int level) {
      OemActionResult r;
      r.success = true;
      r.status = QStringLiteral("applied");
      r.verifiedValue = QString::number(level);
      r.message = QStringLiteral("Keyboard backlight verified.");
      return r;
    };

    OemCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true);
    QVERIFY(snap.performanceProfile.canControl);
    QVERIFY(snap.batteryManagement.canControlChargeLimit);
    QVERIFY(snap.keyboardBacklight.canControl);
    QCOMPARE(snap.keyboardBacklight.maxLevel, 3);

    // 1. Unconfirmed control attempts must be rejected.
    QCOMPARE(center.setBatteryChargeLimit(60, false)
                 .value(QStringLiteral("status"))
                 .toString(),
             QStringLiteral("rejected"));
    QCOMPARE(center.setKeyboardBacklightLevel(2, false)
                 .value(QStringLiteral("status"))
                 .toString(),
             QStringLiteral("rejected"));

    // 2. Unsupported values must be rejected.
    QCOMPARE(center.setBatteryChargeLimit(15, true)
                 .value(QStringLiteral("status"))
                 .toString(),
             QStringLiteral("rejected"));
    QCOMPARE(center.setKeyboardBacklightLevel(9, true)
                 .value(QStringLiteral("status"))
                 .toString(),
             QStringLiteral("rejected"));

    // 3. Verification mismatch surfaces honestly and preserves prior state.
    simulateVerifyMismatch = true;
    const QVariantMap mismatchRes = center.setBatteryChargeLimit(60, true);
    QVERIFY(!mismatchRes.value(QStringLiteral("success")).toBool());
    QCOMPARE(mismatchRes.value(QStringLiteral("status")).toString(),
             QStringLiteral("verification_failed"));
    QCOMPARE(center.snapshot().batteryManagement.chargeEndThreshold, 80);

    // 4. Valid confirmed actions succeed and update snapshot with verified
    // values.
    simulateVerifyMismatch = false;
    QVERIFY(center.setBatteryChargeLimit(60, true)
                .value(QStringLiteral("success"))
                .toBool());
    QCOMPARE(center.snapshot().batteryManagement.chargeEndThreshold, 60);

    QVERIFY(center.setKeyboardBacklightLevel(3, true)
                .value(QStringLiteral("success"))
                .toBool());
    QCOMPARE(center.snapshot().keyboardBacklight.currentLevel, 3);
  }

  void testPowerModesAreControllableThroughTunedPpd() {
    QTemporaryDir sysfs;
    QVERIFY(sysfs.isValid());
    auto hooks = asusLaptop(sysfs);
    OemCenter center;
    center.setProbeHooks(hooks);
    QVERIFY(center.evaluateSnapshot(true).performanceProfile.canControl);

    hooks.queryServiceStatus = [](const QString &) {
      return QStringLiteral("inactive");
    };
    center.setProbeHooks(hooks);
    QVERIFY(!center.evaluateSnapshot(true).performanceProfile.canControl);
  }

  // On a busy computer systemctl may not answer in time.
  void testUnansweredServiceQueryIsAskedAgain() {
    QTemporaryDir sysfs;
    QTemporaryDir programs;
    QVERIFY(sysfs.isValid() && programs.isValid());
    const auto program = [&programs](const char *name, const char *script) {
      const auto path = programs.filePath(QString::fromLatin1(name));
      return writeFile(path, QStringLiteral("#!/bin/sh\n") +
                                 QString::fromLatin1(script)) &&
             QFile::setPermissions(path, QFile::ReadOwner | QFile::ExeOwner);
    };
    QVERIFY(program("asusctl", "echo asusctl 6.0.12\n"));
    QVERIFY(program("systemctl", "[ -e \"$0.answers\" ] && echo active\n"));
    const auto path = qgetenv("PATH");
    const auto restore = qScopeGuard([&path] { qputenv("PATH", path); });
    qputenv("PATH", programs.path().toLocal8Bit());

    auto hooks = asusLaptop(sysfs);
    hooks.isToolInstalled = {};
    hooks.queryToolVersion = {};
    hooks.queryServiceStatus = {};
    OemCenter center;
    center.setProbeHooks(hooks);
    const auto changeable = [&center] {
      return center.evaluateSnapshot(false)
          .batteryManagement.canControlChargeLimit;
    };
    QVERIFY(!changeable());
    QVERIFY(writeFile(programs.filePath(QStringLiteral("systemctl.answers")),
                      QString()));
    QVERIFY(changeable());
    // What it did answer is not asked again right away.
    QVERIFY(
        QFile::remove(programs.filePath(QStringLiteral("systemctl.answers"))));
    QVERIFY(changeable());
  }

  void testChargeLimitIsSetThroughAsusd() {
    if (m_busAddress.isEmpty())
      QSKIP("dbus-daemon is not available");
    QTemporaryDir sysfs;
    QVERIFY(sysfs.isValid());
    OemCenter center;
    center.setProbeHooks(asusLaptop(sysfs));
    QVERIFY(
        center.evaluateSnapshot(true).batteryManagement.canControlChargeLimit);
    QSignalSpy completed(&center, &OemCenter::actionCompleted);
    const auto limit = [&center] {
      return center.snapshot().batteryManagement.chargeEndThreshold;
    };
    const auto status = [&center] {
      return center.lastActionResult().value(QStringLiteral("status"));
    };

    // Nobody answers for the battery.
    center.setBatteryChargeLimitAsync(60, true);
    QTRY_COMPARE(completed.size(), 1);
    QCOMPARE(status(), QStringLiteral("failed"));
    QCOMPARE(limit(), 80);

    auto bus =
        QDBusConnection::connectToBus(m_busAddress, QStringLiteral("asusd"));
    AsusdPlatform asusd;
    QVERIFY(bus.registerVirtualObject(QStringLiteral("/xyz/ljones"), &asusd));
    QVERIFY(bus.registerService(QStringLiteral("xyz.ljones.Asusd")));
    center.setBatteryChargeLimitAsync(60, true);
    QTRY_COMPARE(completed.size(), 2);
    QCOMPARE(status(), QStringLiteral("applied"));
    QCOMPARE(asusd.limit, 60);
    QCOMPARE(limit(), 60);

    // The page only shows what asusd confirms.
    asusd.ignoresWrites = true;
    center.setBatteryChargeLimitAsync(100, true);
    QTRY_COMPARE(completed.size(), 3);
    QCOMPARE(status(), QStringLiteral("verification_failed"));
    QCOMPARE(limit(), 60);
  }

  void testRefreshDoesNotUndoAChangeMadeMeanwhile() {
    QTemporaryDir sysfs;
    QVERIFY(sysfs.isValid());
    auto hooks = asusLaptop(sysfs);
    std::atomic<bool> hold = false;
    QSemaphore limitRead;
    QSemaphore goOn;
    // The keyboard is asked after the battery.
    hooks.queryKbdBacklightUpower = [&](int *current, int *maximum) {
      if (hold.exchange(false)) {
        limitRead.release();
        goOn.acquire();
      }
      *current = 1;
      *maximum = 3;
      return true;
    };
    hooks.setBatteryChargeLimit = [&](const QString &, int percent) {
      writeFile(sysfs.filePath(QStringLiteral(
                    "class/power_supply/BAT0/charge_control_end_threshold")),
                QString::number(percent));
      OemActionResult result;
      result.success = true;
      result.status = QStringLiteral("applied");
      result.verifiedValue = QString::number(percent);
      return result;
    };
    OemCenter center;
    center.setProbeHooks(hooks);
    center.evaluateSnapshot(true);

    // A failed check must not leave the reader waiting for ever.
    const auto cleanup = qScopeGuard([&goOn] {
      goOn.release();
      QThreadPool::globalInstance()->waitForDone();
    });
    hold = true;
    center.refreshAsync(true);
    QVERIFY(limitRead.tryAcquire(1, 10000));
    QVERIFY(center.setBatteryChargeLimit(60, true)
                .value(QStringLiteral("success"))
                .toBool());
    QList<int> shown;
    connect(&center, &OemCenter::snapshotChanged, this, [&] {
      shown.append(center.snapshot().batteryManagement.chargeEndThreshold);
    });
    goOn.release();
    QTRY_VERIFY(!center.busy());
    QCOMPARE(shown, QList<int>{60});
  }

  void testRoStoreHandoffPresentAbsentAndInvalidPackageIdRejection() {
    // Package ID validator security checks
    QVERIFY(OemCenter::isValidPackageId(QStringLiteral("asusctl")));
    QVERIFY(OemCenter::isValidPackageId(QStringLiteral("asusctl-rog-gui")));
    QVERIFY(OemCenter::isValidPackageId(QStringLiteral("smbios-utils-python")));
    QVERIFY(!OemCenter::isValidPackageId(QString()));
    QVERIFY(!OemCenter::isValidPackageId(QStringLiteral("unknown")));
    QVERIFY(!OemCenter::isValidPackageId(QStringLiteral("../etc/passwd")));
    QVERIFY(!OemCenter::isValidPackageId(QStringLiteral("asusctl;rm -rf /")));
    QVERIFY(!OemCenter::isValidPackageId(QStringLiteral("-bad-prefix")));

    QTemporaryDir sysfs;
    QVERIFY(sysfs.isValid());

    bool roStoreInstalled = false;
    int roStoreLaunches = 0;

    OemProbeHooks hooks;
    hooks.sysfsRoot = sysfs.path();
    hooks.queryIdentity = [](bool) {
      HardwareProbe::DmiInfo dmi;
      dmi.sysVendor = QStringLiteral("ASUSTeK COMPUTER INC.");
      dmi.productName = QStringLiteral("ROG Zephyrus G14");
      dmi.chassisType = QStringLiteral("10");
      return HardwareProbe::buildVendorHardwareIdentity(
          dmi, QStringLiteral("x86_64"));
    };
    hooks.isModuleLoaded = [](const QString &mod) {
      return mod == QStringLiteral("asus_nb_wmi");
    };
    hooks.isToolInstalled = [](const QString &) { return false; };
    hooks.queryServiceStatus = [](const QString &) {
      return QStringLiteral("not_found");
    };
    hooks.isRoStoreAvailable = [&]() { return roStoreInstalled; };
    hooks.launchRoStoreApp = [&]() {
      ++roStoreLaunches;
      return true;
    };
    hooks.analyzeHybridGraphics = []() { return HybridGraphicsInfo{}; };

    OemCenter center;
    center.setProbeHooks(hooks);

    // Case A: Ro-Store absent -> not_installed, ro-Control stays functional
    const auto absentSnap = center.evaluateSnapshot(true);
    QVERIFY(!absentSnap.roStoreBoundary.available);
    QCOMPARE(absentSnap.roStoreBoundary.status,
             QStringLiteral("not_installed"));
    const QVariantMap absentHandoff =
        center.requestRoStorePackageHandoff(QStringLiteral("asusctl"), true);
    QVERIFY(!absentHandoff.value(QStringLiteral("success")).toBool());
    QCOMPARE(absentHandoff.value(QStringLiteral("status")).toString(),
             QStringLiteral("not_installed"));
    QCOMPARE(roStoreLaunches, 0);

    // Case B: Ro-Store present -> launch_app_only (honest v1.2.2 contract)
    roStoreInstalled = true;
    const auto presentSnap = center.evaluateSnapshot(true);
    QVERIFY(presentSnap.roStoreBoundary.available);
    QVERIFY(!presentSnap.roStoreBoundary.contractVerified);
    QCOMPARE(presentSnap.roStoreBoundary.status,
             QStringLiteral("launch_app_only"));

    // Reject unconfirmed, invalid, or non-allowlisted package IDs
    QCOMPARE(
        center.requestRoStorePackageHandoff(QStringLiteral("asusctl"), false)
            .value(QStringLiteral("status"))
            .toString(),
        QStringLiteral("rejected"));
    QCOMPARE(
        center.requestRoStorePackageHandoff(QStringLiteral("unknown"), true)
            .value(QStringLiteral("status"))
            .toString(),
        QStringLiteral("rejected"));
    QCOMPARE(center
                 .requestRoStorePackageHandoff(
                     QStringLiteral("unlisted-random-pkg"), true)
                 .value(QStringLiteral("status"))
                 .toString(),
             QStringLiteral("rejected"));
    QCOMPARE(roStoreLaunches, 0);

    // Valid confirmed recommendation launches Ro-Store application cleanly
    const QVariantMap okHandoff =
        center.requestRoStorePackageHandoff(QStringLiteral("asusctl"), true);
    QVERIFY(okHandoff.value(QStringLiteral("success")).toBool());
    QCOMPARE(okHandoff.value(QStringLiteral("status")).toString(),
             QStringLiteral("launched"));
    QCOMPARE(roStoreLaunches, 1);

    // Verify RO-Repo metadata fields on recommendation
    bool foundAsusctlRec = false;
    for (const auto &rec : presentSnap.packageRecommendations) {
      if (rec.toolId == QStringLiteral("asusctl")) {
        foundAsusctlRec = true;
        QVERIFY(rec.roRepoRequired);
        QCOMPARE(rec.license, QStringLiteral("MPL-2.0"));
        QVERIFY(rec.upstreamReference.startsWith(QStringLiteral("https://")));
        QVERIFY(!rec.missingMetadataOrVerification.isEmpty());
      }
    }
    QVERIFY(foundAsusctlRec);
  }
};

QTEST_GUILESS_MAIN(TestOemProviders)
#include "test_oem_providers.moc"
