#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>

#include "fakenvidiadriver.h"
#include "fan/fancontroller.h"
#include "system/controlclient.h"

class TestFanController : public QObject {
  Q_OBJECT

private slots:
  void initTestCase() {
    QCoreApplication::setOrganizationName("Project-Ro-ASD-Test");
    QCoreApplication::setApplicationName("ro-control-test");
    QSettings settings;
    settings.clear();
  }

  void init() {
    QSettings settings;
    settings.clear();
    qunsetenv("RO_CONTROL_MOCK_FAN_CAPABILITY");
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
  }

  void testConstructionAndDefaults() {
    FanController fan;
    QVERIFY(fan.running());
    QCOMPARE(fan.fanMode(), QStringLiteral("auto"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Auto);
    QCOMPARE(fan.availableModes().size(), 6);
    QVERIFY(fan.customCurvePoints().size() >= 4);
    QVERIFY(!fan.safetyOverrideActive());
    QCOMPARE(fan.thermalThresholdC(), 85);
  }

  void testClientProxySkipsLocalStartup() {
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    RoControl::ControlClient client(nullptr, false, true);
    FanController fan(nullptr, &client);
    QVERIFY(fan.isClientProxy());
    QVERIFY(!fan.running());
    QVERIFY(!fan.hardwareSetupComplete());
    QVERIFY(!fan.controlSupported());
  }

  void testModeTransitions() {
    FanController fan;
    fan.stop();

    fan.setFanMode(QStringLiteral("silent"));
    QCOMPARE(fan.fanMode(), QStringLiteral("silent"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Silent);

    fan.setFanMode(QStringLiteral("balanced"));
    QCOMPARE(fan.fanMode(), QStringLiteral("balanced"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Balanced);

    fan.setFanMode(QStringLiteral("performance"));
    QCOMPARE(fan.fanMode(), QStringLiteral("performance"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Performance);

    fan.setFanMode(QStringLiteral("manual"));
    QCOMPARE(fan.fanMode(), QStringLiteral("manual"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Manual);

    fan.setFanMode(QStringLiteral("custom"));
    QCOMPARE(fan.fanMode(), QStringLiteral("custom"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Custom);

    fan.resetToAuto();
    QCOMPARE(fan.fanMode(), QStringLiteral("auto"));
    QCOMPARE(fan.modeEnum(), FanController::FanMode::Auto);
  }

  void testManualSpeedClamping() {
    FanController fan;
    fan.stop();

    fan.setManualFanSpeedPercent(65);
    QCOMPARE(fan.manualFanSpeedPercent(), 65);

    fan.setManualFanSpeedPercent(150);
    QCOMPARE(fan.manualFanSpeedPercent(), 100);

    fan.setManualFanSpeedPercent(-20);
    QCOMPARE(fan.manualFanSpeedPercent(), 0);
  }

  void testCurveInterpolationCompleteMath() {
    // 1. Balanced curve standard points
    const auto balanced = FanController::defaultBalancedCurve();
    QVERIFY(!balanced.isEmpty());

    // Below min temperature (40°C -> 30%)
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, 20), 30);
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, -10), 30);

    // Exact min point
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, 40), 30);

    // Midpoint between 40°C (30%) and 55°C (45%)
    // delta temp = 15, delta speed = 15. At 47°C -> 30 + 7 = 37%
    const int mid1 = FanController::calculateCurveFanSpeed(balanced, 47);
    QCOMPARE(mid1, 37);

    // Exact intermediate point (68°C -> 65%)
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, 68), 65);

    // Exact max point (85°C -> 100%)
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, 85), 100);

    // Above max point
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, 95), 100);
    QCOMPARE(FanController::calculateCurveFanSpeed(balanced, 150), 100);

    // 2. Empty curve fallback
    QCOMPARE(FanController::calculateCurveFanSpeed({}, 50), 50);

    // 3. Single point curve
    QCOMPARE(FanController::calculateCurveFanSpeed({{60, 70}}, 40), 70);
    QCOMPARE(FanController::calculateCurveFanSpeed({{60, 70}}, 80), 70);

    // 4. Duplicate temperature points (resolves to max speed)
    const QVector<FanCurvePoint> duplicateCurve = {
        {50, 30}, {50, 60}, {80, 100}};
    QCOMPARE(FanController::calculateCurveFanSpeed(duplicateCurve, 50), 60);

    // 5. Out-of-order curve points (auto-sorted)
    const QVector<FanCurvePoint> disorderedCurve = {
        {80, 100}, {40, 20}, {60, 50}};
    QCOMPARE(FanController::calculateCurveFanSpeed(disorderedCurve, 50), 35);
  }

  void testThermalSafetyDynamicWatchdogAndHysteresisMargin() {
    FanController fan;
    fan.stop();
    fan.setFanMode(QStringLiteral("silent"));

    // Safe normal temp
    fan.updateTemperature(60);
    QVERIFY(!fan.safetyOverrideActive());
    QVERIFY(fan.targetFanSpeedPercent() < 100);

    // Critical temp reached (>= 85°C) -> triggers safety override
    fan.updateTemperature(86);
    QVERIFY(fan.safetyOverrideActive());
    QCOMPARE(fan.targetFanSpeedPercent(), 100);

    // Slightly cooled to 82°C -> still in safety margin (< 85°C but > 80°C)
    fan.updateTemperature(82);
    QVERIFY(fan.safetyOverrideActive());
    QCOMPARE(fan.targetFanSpeedPercent(), 100);

    // Cooled down below recovery margin (85 - 5 = 80°C) -> safety deactivated
    fan.updateTemperature(78);
    QVERIFY(!fan.safetyOverrideActive());
    QVERIFY(fan.targetFanSpeedPercent() < 100);
  }

  void testDirectionalHysteresisAndAntiHunting() {
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    FanController fan;
    fan.stop();
    fan.setSmoothingEnabled(false);
    fan.setFanMode(QStringLiteral("balanced"));

    // Set initial temperature at 68°C (speed is 65%)
    fan.updateTemperature(68);
    const int initialSpeed = fan.targetFanSpeedPercent();
    QCOMPARE(initialSpeed, 65);

    // Temperature drops slightly from 68°C to 67°C (delta = 1°C < 2°C
    // hysteresis) Fan speed should NOT hunt down immediately
    fan.updateTemperature(67);
    QCOMPARE(fan.targetFanSpeedPercent(), 65);

    // Temperature drops further to 64°C (delta = 4°C >= 2°C hysteresis)
    // Fan speed steps down smoothly
    fan.updateTemperature(64);
    QVERIFY(fan.targetFanSpeedPercent() < 65);

    // Temperature rises to 70°C -> immediate cooling reaction
    fan.updateTemperature(70);
    QVERIFY(fan.targetFanSpeedPercent() > 65);
  }

  void testCustomCurveEditingAndMonotonicSorting() {
    FanController fan;
    fan.stop();

    fan.resetCustomCurve();
    const auto initialPoints = fan.customCurvePoints();
    QVERIFY(initialPoints.size() >= 4);

    QVERIFY(fan.setCustomCurvePoint(0, 35, 25));
    QVERIFY(!fan.setCustomCurvePoint(-1, 50, 50)); // Out of bounds
    QVERIFY(!fan.setCustomCurvePoint(99, 50, 50)); // Out of bounds

    const auto updated = fan.customCurvePoints();
    QCOMPARE(updated.at(0).temperatureC, 35);
    QCOMPARE(updated.at(0).fanSpeedPercent, 25);

    // Variant representation test
    const auto variantList = fan.customCurvePointsVariant();
    QCOMPARE(variantList.size(), updated.size());
  }

  void testPersistenceAndCorruptedDataRecovery() {
    {
      FanController fan;
      fan.stop();
      fan.setFanMode(QStringLiteral("performance"));
      fan.setManualFanSpeedPercent(85);
      fan.setCustomCurvePoint(0, 30, 20);
    }

    // New instance loads persisted configuration
    {
      FanController fan;
      fan.stop();
      QCOMPARE(fan.fanMode(), QStringLiteral("performance"));
      QCOMPARE(fan.manualFanSpeedPercent(), 85);
      QCOMPARE(fan.customCurvePoints().at(0).temperatureC, 30);
    }

    // Corrupted curveCount in QSettings
    {
      QSettings settings;
      settings.beginGroup(QStringLiteral("FanControl"));
      settings.setValue(QStringLiteral("curveCount"), 999);
      settings.endGroup();
    }

    // Should recover safely to default curve without crashing
    {
      FanController fan;
      fan.stop();
      QVERIFY(fan.customCurvePoints().size() >= 4);
    }
  }

  void testCapabilityDetectionSeparation() {
    // 1. Mock Controllable
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    {
      FanController fan;
      fan.stop();
      QVERIFY(fan.supported());
      QVERIFY(fan.controlSupported());
      QCOMPARE(fan.capability(),
               FanController::ControlCapability::Controllable);
      QCOMPARE(fan.capabilityString(), QStringLiteral("controllable"));
    }

    // 2. Mock Telemetry Only (Read-Only)
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "telemetry_only");
    {
      FanController fan;
      fan.stop();
      QVERIFY(fan.supported());
      QVERIFY(!fan.controlSupported());
      QCOMPARE(fan.capability(),
               FanController::ControlCapability::TelemetryOnly);
      QCOMPARE(fan.capabilityString(), QStringLiteral("telemetry_only"));
    }

    // 3. Mock Permission Denied
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "permission_denied");
    {
      FanController fan;
      fan.stop();
      QVERIFY(fan.supported());
      QVERIFY(!fan.controlSupported());
      QCOMPARE(fan.capability(),
               FanController::ControlCapability::PermissionDenied);
      QCOMPARE(fan.capabilityString(), QStringLiteral("permission_denied"));
    }

    // 4. Mock Unsupported
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "unsupported");
    {
      FanController fan;
      fan.stop();
      QVERIFY(!fan.supported());
      QVERIFY(!fan.controlSupported());
      QCOMPARE(fan.capability(), FanController::ControlCapability::Unsupported);
      QCOMPARE(fan.capabilityString(), QStringLiteral("unsupported"));
    }
  }

  void testSysfsHwmonCapabilityAndWritableValidation() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString hwmonDir = tempDir.filePath(QStringLiteral("hwmon0"));
    QVERIFY(QDir().mkpath(hwmonDir));

    QFile nameFile(hwmonDir + QStringLiteral("/name"));
    QVERIFY(nameFile.open(QIODevice::WriteOnly | QIODevice::Text));
    nameFile.write("amdgpu\n");
    nameFile.close();

    QFile fanInput(hwmonDir + QStringLiteral("/fan1_input"));
    QVERIFY(fanInput.open(QIODevice::WriteOnly | QIODevice::Text));
    fanInput.write("1850\n");
    fanInput.close();

    QFile pwmFile(hwmonDir + QStringLiteral("/pwm1"));
    QVERIFY(pwmFile.open(QIODevice::WriteOnly | QIODevice::Text));
    pwmFile.write("128\n");
    pwmFile.close();

    QFile pwmEnable(hwmonDir + QStringLiteral("/pwm1_enable"));
    QVERIFY(pwmEnable.open(QIODevice::WriteOnly | QIODevice::Text));
    pwmEnable.write("2\n");
    pwmEnable.close();

    // Make pwm writable
    QVERIFY(QFile::setPermissions(
        pwmFile.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                QFileDevice::ReadGroup |
                                QFileDevice::WriteGroup));

    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", tempDir.path().toUtf8());

    FanController fan;
    fan.stop();
    fan.refresh();

    QVERIFY(fan.supported());
    QVERIFY(fan.controlSupported());
    QCOMPARE(fan.currentRpm(), 1850);
  }

  void testFullScanKeepsStoppedFanChannelsVisible() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString hwmonDir = tempDir.filePath(QStringLiteral("hwmon0"));
    QVERIFY(QDir().mkpath(hwmonDir));

    QFile nameFile(hwmonDir + QStringLiteral("/name"));
    QVERIFY(nameFile.open(QIODevice::WriteOnly | QIODevice::Text));
    nameFile.write("nct6798\n");
    nameFile.close();

    QFile labelFile(hwmonDir + QStringLiteral("/fan1_label"));
    QVERIFY(labelFile.open(QIODevice::WriteOnly | QIODevice::Text));
    labelFile.write("CPU_FAN\n");
    labelFile.close();

    QFile fanInput(hwmonDir + QStringLiteral("/fan1_input"));
    QVERIFY(fanInput.open(QIODevice::WriteOnly | QIODevice::Text));
    fanInput.write("0\n");
    fanInput.close();

    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", tempDir.path().toUtf8());
    FanController fan;
    fan.stop();
    const QVariantMap scanResult = fan.runHardwareSetup();

    QCOMPARE(fan.systemFanCount(), 1);
    QVERIFY(scanResult.value(QStringLiteral("completed")).toBool());
    QCOMPARE(scanResult.value(QStringLiteral("channelCount")).toInt(), 1);
    QVERIFY(!scanResult.value(QStringLiteral("controlSupported")).toBool());
    const QVariantMap detected = fan.systemFans().first().toMap();
    QCOMPARE(detected.value(QStringLiteral("type")).toString(),
             QStringLiteral("CPU"));
    QCOMPARE(detected.value(QStringLiteral("rpm")).toInt(), 0);
    QVERIFY(detected.value(QStringLiteral("telemetryAvailable")).toBool());

    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
  }

  // Issue #109: an ASUS laptop reports all of its fans under one chip.
  void testLaptopFirmwareFanNames() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const auto write = [&](const QString &name, const QByteArray &content) {
      const QString path = tempDir.filePath(name);
      QDir().mkpath(QFileInfo(path).path());
      QFile file(path);
      if (file.open(QIODevice::WriteOnly))
        file.write(content);
    };
    write(QStringLiteral("hwmon0/name"), "acpi_fan\n");
    write(QStringLiteral("hwmon0/fan1_input"), "4130\n");
    write(QStringLiteral("hwmon1/name"), "asus\n");
    write(QStringLiteral("hwmon1/fan1_label"), "cpu_fan\n");
    write(QStringLiteral("hwmon1/fan1_input"), "4100\n");
    write(QStringLiteral("hwmon1/fan2_label"), "gpu_fan\n");
    write(QStringLiteral("hwmon1/fan2_input"), "4300\n");
    write(QStringLiteral("hwmon1/fan3_label"), "mid_fan\n");
    write(QStringLiteral("hwmon1/fan3_input"), "2600\n");

    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", tempDir.path().toUtf8());
    FanController fan;
    fan.stop();
    fan.runHardwareSetup();
    const QVariantList channels = fan.systemFans();
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");

    QStringList seen;
    for (const QVariant &channel : channels) {
      const auto map = channel.toMap();
      seen.append(QStringLiteral("%1|%2|%3")
                      .arg(map.value(QStringLiteral("type")).toString(),
                           map.value(QStringLiteral("name")).toString(),
                           map.value(QStringLiteral("rpm")).toString()));
    }
    QCOMPARE(seen, QStringList({QStringLiteral("CPU|CPU Fan|4100"),
                                QStringLiteral("GPU|GPU Fan|4300"),
                                QStringLiteral("SYS|Mid Fan|2600")}));
    // The firmware's GPU fan is not a fan the GPU driver can address.
    QCOMPARE(fan.fanCount(), 1);
  }

  void testGpuFanReadingComesFromTheGpu() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const auto write = [&](const QString &path, const QByteArray &value) {
      QFile file(tempDir.filePath(path));
      return QDir().mkpath(QFileInfo(file).path()) &&
             file.open(QIODevice::WriteOnly) && file.write(value) > 0;
    };
    QVERIFY(write(QStringLiteral("hwmon0/name"), "amdgpu\n"));
    QVERIFY(write(QStringLiteral("hwmon0/fan1_input"), "1500\n"));
    QVERIFY(write(QStringLiteral("hwmon1/name"), "nct6799\n"));
    QVERIFY(write(QStringLiteral("hwmon1/fan1_input"), "900\n"));
    QVERIFY(write(QStringLiteral("hwmon1/pwm1"), "255\n"));

    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", tempDir.path().toUtf8());
    FanController fan;
    fan.stop();
    fan.runHardwareSetup();
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");

    QCOMPARE(fan.currentRpm(), 1500);
    QCOMPARE(fan.currentFanSpeedPercent(), 0);
  }

  void testAmdFanIsListedOnceAndFollowed() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    for (const auto &[name, value] :
         {std::pair{"name", "amdgpu\n"}, std::pair{"fan1_input", "1500\n"},
          std::pair{"pwm1", "128\n"}, std::pair{"pwm1_enable", "2\n"}}) {
      QVERIFY(QDir(tempDir.path()).mkpath(QStringLiteral("hwmon0")));
      QFile file(
          tempDir.filePath(QStringLiteral("hwmon0/") + QLatin1String(name)));
      QVERIFY(file.open(QIODevice::WriteOnly) && file.write(value) > 0);
    }

    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", tempDir.path().toUtf8());
    FanController fan;
    fan.stop();
    fan.runHardwareSetup();
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");

    QStringList names;
    for (const QVariant &item : fan.systemFans()) {
      names.append(item.toMap().value(QStringLiteral("name")).toString());
    }
    QCOMPARE(names, QStringList{QStringLiteral("GPU Fan")});
    QVERIFY(fan.controlSupported());
    QCOMPARE(fan.currentFanSpeedPercent(), 50);

    QFile pwm(tempDir.filePath(QStringLiteral("hwmon0/pwm1")));
    QVERIFY(pwm.open(QIODevice::WriteOnly) && pwm.write("204\n") > 0);
    pwm.close();
    fan.refresh();
    QCOMPARE(fan.currentFanSpeedPercent(), 80);
  }

  void testNvidiaCardWithoutControllableFan() {
    FakeNvidiaDriver driver(1, 0);
    FanController fan;
    fan.stop();
    QVERIFY(!fan.controlSupported());
    QVERIFY(!fan.hardwareType().contains(QStringLiteral("NVIDIA")));
  }

  void testNvidiaFansFollowTheProfile() {
    FakeNvidiaDriver driver;
    driver.set("card0/speed0", 35);
    driver.set("card0/rpm", 1200);
    FanController fan;
    fan.stop();
    QVERIFY(fan.controlSupported());
    QCOMPARE(fan.capabilityString(), QStringLiteral("controllable"));
    QCOMPARE(fan.fanCount(), 2);
    QCOMPARE(fan.minFanSpeedPercent(), 30);
    QCOMPARE(fan.currentFanSpeedPercent(), 35);
    QCOMPARE(fan.currentRpm(), 1200);
    QVERIFY(
        fan.matchesGpuTemperatureSource(QStringLiteral("GPU-card0"), {}, {}));
    // Looking for fans and starting in automatic mode leave the card alone.
    fan.updateTemperature(60);
    fan.runHardwareSetup();
    fan.refresh();
    QCOMPARE(driver.get("writes"), 0);

    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("balanced")));
    QCOMPARE(driver.get("card0/fixed1"), 1);
    QCOMPARE(driver.get("card0/speed1"), fan.targetFanSpeedPercent());
    QCOMPARE(fan.appliedMode(), QStringLiteral("balanced"));
    QCOMPARE(fan.appliedSpeedPercent(), fan.targetFanSpeedPercent());

    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("auto")));
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QCOMPARE(driver.get("card0/fixed1"), 0);
    QCOMPARE(fan.appliedMode(), QStringLiteral("auto"));
  }

  void testNvidiaFansReachFullSpeedAtTheCriticalTemperature() {
    FakeNvidiaDriver driver;
    FanController fan;
    fan.stop();
    fan.updateTemperature(fan.thermalThresholdC());
    QVERIFY(fan.safetyOverrideActive());
    QCOMPARE(driver.get("card0/speed0"), 100);

    fan.updateTemperature(60);
    QVERIFY(!fan.safetyOverrideActive());
    QCOMPARE(driver.get("card0/fixed0"), 0);
  }

  void testNvidiaTemperatureIsReadFromTheDriver() {
    FakeNvidiaDriver driver;
    driver.set("card0/temperature", 65);
    FanController fan;
    fan.stop();
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("performance")));
    QCOMPARE(driver.get("card0/speed0"), 80);

    // nvidia-smi was too slow, or it reads another card.
    const int writes = driver.get("writes");
    fan.updateTemperature(0);
    QCOMPARE(fan.gpuTemperatureC(), 65);
    QCOMPARE(driver.get("writes"), writes);

    driver.set("card0/temperature", 90);
    fan.refresh();
    QVERIFY(fan.safetyOverrideActive());
    QCOMPARE(driver.get("card0/speed0"), 100);

    // Without any reading the card has to cool itself.
    driver.set("card0/temperature", 60);
    fan.refresh();
    QVERIFY(!fan.safetyOverrideActive());
    QCOMPARE(driver.get("card0/fixed0"), 1);
    driver.set("errors/nvmlDeviceGetTemperatureV", 999);
    driver.set("errors/nvmlDeviceGetTemperature", 999);
    fan.updateTemperature(0);
    QVERIFY(!fan.gpuTemperatureValid());
    QCOMPARE(driver.get("card0/fixed0"), 0);
  }

  void testNvidiaCardRunsItsFansBelowTheLowestSpeed() {
    FakeNvidiaDriver driver;
    FanController fan;
    fan.stop();
    fan.updateTemperature(68);
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("silent")));
    QCOMPARE(driver.get("card0/speed0"), 50);

    fan.updateTemperature(45);
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QCOMPARE(fan.appliedMode(), QStringLiteral("silent"));

    fan.updateTemperature(68);
    QCOMPARE(driver.get("card0/fixed0"), 1);
  }

  void testNvidiaFansAreAutomaticAgainAfterTheServiceEnds() {
    FakeNvidiaDriver driver;
    {
      FanController fan;
      fan.stop();
      fan.updateTemperature(60);
      QVERIFY(fan.applyRequestedPolicy(QStringLiteral("manual"), 80));
      QCOMPARE(driver.get("card0/speed0"), 80);
    }
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QCOMPARE(driver.get("card0/fixed1"), 0);
  }

  void testNvidiaFansAreAutomaticAgainAfterACrash() {
    FakeNvidiaDriver driver;
    driver.set("card0/fixed0", 1);
    driver.set("card0/speed0", 40);
    QTemporaryDir runtime;
    qputenv("RUNTIME_DIRECTORY", runtime.path().toUtf8());
    const auto cleanup = qScopeGuard([] { qunsetenv("RUNTIME_DIRECTORY"); });
    const QString marker = runtime.filePath(QStringLiteral("fan-speed-fixed"));

    // A speed that something else has set is not touched.
    {
      FanController fan;
    }
    QCOMPARE(driver.get("writes"), 0);

    // The process that wrote this file did not live to restore the fans.
    QFile file(marker);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.close();
    FanController fan;
    fan.stop();
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QVERIFY(!QFile::exists(marker));

    fan.updateTemperature(60);
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("balanced")));
    QVERIFY(QFile::exists(marker));
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("auto")));
    QVERIFY(!QFile::exists(marker));
  }

  void testFansOfAnEndedServiceAreRestored() {
    FakeNvidiaDriver driver;
    driver.set("card0/temperature", 60);
    QTemporaryDir runtime;
    qputenv("RUNTIME_DIRECTORY", runtime.path().toUtf8());
    const auto cleanup = qScopeGuard([] { qunsetenv("RUNTIME_DIRECTORY"); });
    FanController::restoreFansOfEndedService();
    QCOMPARE(driver.get("writes"), 0);

    // Stands in for a crashed service, which has not restored anything.
    FanController crashed;
    crashed.stop();
    QVERIFY(crashed.applyRequestedPolicy(QStringLiteral("manual"), 80));
    QCOMPARE(driver.get("card0/fixed1"), 1);
    const int writes = driver.get("writes");

    // One write for every fan: the saved profile is not applied on the way.
    FanController::restoreFansOfEndedService();
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QCOMPARE(driver.get("card0/fixed1"), 0);
    QCOMPARE(driver.get("writes"), writes + 2);
    QVERIFY(QDir(runtime.path()).isEmpty());
  }

  void testSavedProfileReturnsAfterACrash() {
    FakeNvidiaDriver driver;
    QTemporaryDir runtime;
    qputenv("RUNTIME_DIRECTORY", runtime.path().toUtf8());
    const auto cleanup = qScopeGuard([] { qunsetenv("RUNTIME_DIRECTORY"); });
    // Stands in for a crashed service: it still exists when the next one
    // starts, so it has not restored anything.
    FanController crashed;
    crashed.stop();
    crashed.updateTemperature(60);
    QVERIFY(crashed.applyRequestedPolicy(QStringLiteral("manual"), 80));
    QCOMPARE(driver.get("card0/speed0"), 80);

    FanController fan;
    fan.stop();
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QCOMPARE(driver.get("card0/fixed1"), 0);
    fan.updateTemperature(60);
    QCOMPARE(driver.get("card0/fixed0"), 1);
    QCOMPARE(driver.get("card0/speed1"), 80);
  }

  void testNvidiaSpeedIsSetAgainAfterTheDriverResetIt() {
    FakeNvidiaDriver driver;
    FanController fan;
    fan.stop();
    fan.updateTemperature(60);
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("manual"), 70));

    // As after a suspend.
    driver.set("card0/fixed0", 0);
    driver.set("card0/fixed1", 0);
    fan.refresh();
    QCOMPARE(driver.get("card0/fixed0"), 1);
    QCOMPARE(driver.get("card0/speed1"), 70);
  }

  void testRefusedNvidiaSpeedWithdrawsTheControls() {
    FakeNvidiaDriver driver;
    driver.set("errors/nvmlDeviceSetFanSpeed_v2", 4);
    FanController fan;
    fan.stop();
    fan.updateTemperature(60);
    QVERIFY(!fan.applyRequestedPolicy(QStringLiteral("manual"), 70));
    QCOMPARE(fan.fanMode(), QStringLiteral("auto"));
    QVERIFY(!fan.controlSupported());
    QCOMPARE(fan.capabilityString(), QStringLiteral("permission_denied"));
    QVERIFY(fan.statusMessage().contains(
        QStringLiteral("Insufficient Permissions")));
  }

  void testFansGoBackToTheCardWhenOneOfThemRefuses_data() {
    QTest::addColumn<int>("temperature");
    QTest::newRow("profile") << 70;
    QTest::newRow("critical temperature") << 95;
  }

  // One fan that no longer takes a speed must not leave the other one fixed.
  void testFansGoBackToTheCardWhenOneOfThemRefuses() {
    QFETCH(int, temperature);
    FakeNvidiaDriver driver;
    FanController fan;
    fan.stop();
    fan.updateTemperature(50);
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("balanced"), {}));
    QCOMPARE(driver.get("card0/fixed0"), 1);

    driver.set("errors/set1", 3);
    driver.set("card0/temperature", temperature);
    fan.refresh();
    QVERIFY(!fan.controlSupported());
    QCOMPARE(driver.get("card0/fixed0"), 0);
    QCOMPARE(driver.get("card0/fixed1"), 0);

    // Nothing is written from now on, however hot the card gets.
    const int writes = driver.get("writes");
    driver.set("card0/temperature", 97);
    fan.refresh();
    QCOMPARE(driver.get("writes"), writes);
    QVERIFY(!fan.safetyOverrideActive());
    QCOMPARE(fan.statusMessage(),
             QStringLiteral("Automatic Mode: Managed by VBIOS and driver."));
  }

  void testRequestThatOneFanRefusesFails() {
    FakeNvidiaDriver driver;
    driver.set("errors/set1", 3);
    FanController fan;
    fan.stop();
    fan.updateTemperature(60);
    QVERIFY(!fan.applyRequestedPolicy(QStringLiteral("manual"), 40));
    QCOMPARE(fan.fanMode(), QStringLiteral("auto"));
    QVERIFY(fan.statusMessage().contains(QStringLiteral("Not Supported")));
    QVERIFY(!fan.controlSupported());
    QCOMPARE(driver.get("card0/fixed0"), 0);
  }

  void testSpeedThatAnotherProgramSetIsReplaced() {
    FakeNvidiaDriver driver;
    driver.set("card0/temperature", 95);
    FanController fan;
    fan.stop();
    QCOMPARE(driver.get("card0/speed1"), 100);
    driver.set("card0/speed1", 30);
    fan.refresh();
    QCOMPARE(driver.get("card0/speed1"), 100);

    const int writes = driver.get("writes");
    fan.refresh();
    QCOMPARE(driver.get("writes"), writes);
  }

  void testReportOnlyReadsTheFans() {
    FakeNvidiaDriver driver;
    {
      FanController service;
      service.updateTemperature(60);
      QVERIFY(service.applyRequestedPolicy(QStringLiteral("manual"), 40));
    }
    QCOMPARE(driver.get("card0/fixed0"), 0);
    driver.set("card0/temperature", 95);
    const int writes = driver.get("writes");
    {
      const FanController report(FanController::ReadOnly{});
      QVERIFY(report.controlSupported());
      QCOMPARE(report.fanMode(), QStringLiteral("manual"));
      QCOMPARE(report.gpuTemperatureC(), 95);
      QVERIFY(!report.running());
    }
    QCOMPARE(driver.get("writes"), writes);
  }

  // The driver of an NVIDIA card can become ready after another card was set.
  void testFormerTargetIsHandedBack() {
    QTemporaryDir directory;
    const QDir hwmon(directory.filePath(QStringLiteral("hwmon0")));
    QVERIFY(hwmon.mkpath(QStringLiteral(".")));
    const auto file = [&](const char *name) {
      return hwmon.filePath(QString::fromLatin1(name));
    };
    const auto write = [&](const char *name, const QByteArray &value) {
      QFile target(file(name));
      QVERIFY(target.open(QIODevice::WriteOnly));
      target.write(value);
    };
    const auto read = [&](const char *name) {
      QFile source(file(name));
      return source.open(QIODevice::ReadOnly) ? source.readAll().trimmed()
                                              : QByteArray();
    };
    write("name", "amdgpu");
    write("pwm1", "90");
    write("pwm1_enable", "2");
    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", directory.path().toUtf8());

    FanController fan;
    fan.stop();
    fan.updateTemperature(60);
    QVERIFY(fan.applyRequestedPolicy(QStringLiteral("manual"), 40));
    QCOMPARE(read("pwm1_enable"), QByteArray("1"));

    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    FakeNvidiaDriver driver;
    driver.set("card0/temperature", 60);
    fan.runHardwareSetup();
    QCOMPARE(fan.hardwareType(), QStringLiteral("NVIDIA (NVML)"));
    QCOMPARE(read("pwm1_enable"), QByteArray("2"));
    fan.refresh();
    QCOMPARE(driver.get("card0/speed0"), 40);
  }

  void testNvidiaDriverThatLoadsLateIsFound() {
    FakeNvidiaDriver driver;
    QTemporaryDir directory;
    const QString library = directory.filePath(QStringLiteral("library"));
    qputenv("RO_CONTROL_NVML_LIBRARY", library.toUtf8());
    FanController fan;
    fan.stop();
    QVERIFY(!fan.controlSupported());

    QVERIFY(QFile::link(QStringLiteral(FAKE_NVML_LIBRARY), library));
    fan.refresh();
    QVERIFY(fan.controlSupported());
  }

  void testPerFanConfigurationAndCustomization() {
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    FanController fan;
    fan.stop();

    // The UI topology reflects only live, detected channels; profiles remain
    // configurable even when this test machine exposes no physical fan RPM.
    QCOMPARE(fan.systemFanCount(), fan.systemFans().size());

    // 1. GPU Fan adjustments
    QVERIFY(fan.setFanModeForFan(QStringLiteral("gpu_0"),
                                 QStringLiteral("silent")));
    QCOMPARE(fan.fanMode(), QStringLiteral("silent"));
    QVERIFY(fan.setManualSpeedForFan(QStringLiteral("gpu_0"), 65));
    QCOMPARE(fan.manualFanSpeedPercent(), 65);
    QVERIFY(fan.setThermalThresholdForFan(QStringLiteral("gpu_0"), 80));
    QCOMPARE(fan.thermalThresholdC(), 80);

    // Firmware-managed channels must never accept simulated control settings.
    QVERIFY(!fan.setFanModeForFan(QStringLiteral("cpu_fan_0"),
                                  QStringLiteral("performance")));
    QVERIFY(!fan.setManualSpeedForFan(QStringLiteral("cpu_fan_0"), 75));
    QVERIFY(!fan.setThermalThresholdForFan(QStringLiteral("cpu_fan_0"), 92));
    QVERIFY(!fan.setCustomCurveForFan(QStringLiteral("cpu_fan_0"),
                                      fan.customCurvePointsVariant()));

    QVERIFY(!fan.setFanModeForFan(QStringLiteral("sys_fan_0"),
                                  QStringLiteral("manual")));
    QVERIFY(!fan.setManualSpeedForFan(QStringLiteral("sys_fan_0"), 40));
    QVERIFY(!fan.resetFanToAuto(QStringLiteral("cpu_fan_0")));
    qunsetenv("RO_CONTROL_MOCK_FAN_CAPABILITY");
  }

  void testFanDisplayNamesPersistAndGpuTestDoesNotChangeProfile() {
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    FanController fan;
    fan.stop();
    fan.updateTemperature(54);
    fan.setFanMode(QStringLiteral("balanced"));

    QVERIFY(fan.setFanDisplayName(QStringLiteral("gpu_0"),
                                  QStringLiteral("Front GPU Fan")));
    QCOMPARE(fan.getFanConfig(QStringLiteral("gpu_0"))
                 .value(QStringLiteral("name"))
                 .toString(),
             QStringLiteral("Front GPU Fan"));
    QVERIFY(!fan.setFanDisplayName(QStringLiteral("gpu_0"), QString()));
    QVERIFY(!fan.setFanDisplayName(QStringLiteral("unknown"),
                                   QStringLiteral("Invalid")));

    QVERIFY(fan.testFanSpeedForFan(QStringLiteral("gpu_0"), 100));
    QCOMPARE(fan.fanMode(), QStringLiteral("balanced"));
    QVERIFY(fan.restoreFanControlForFan(QStringLiteral("gpu_0")));
    QCOMPARE(fan.fanMode(), QStringLiteral("balanced"));
    qunsetenv("RO_CONTROL_MOCK_FAN_CAPABILITY");
  }

  void testGpuLiveRpmAndAutoIdleTelemetry() {
    // Test 0 RPM Auto Idle state
    qputenv("RO_CONTROL_MOCK_FAN_RPM", "0");
    {
      FanController fan;
      fan.stop();
      fan.refresh();
      QCOMPARE(fan.currentRpm(), 0);
      QVariantMap gpuCfg = fan.getFanConfig(QStringLiteral("gpu_0"));
      QCOMPARE(gpuCfg.value(QStringLiteral("rpm")).toInt(), 0);
      QCOMPARE(gpuCfg.value(QStringLiteral("speedPercent")).toInt(), 0);
      QVERIFY(gpuCfg.value(QStringLiteral("isZeroRpm")).toBool());
    }

    // Test live spinning RPM state
    qputenv("RO_CONTROL_MOCK_FAN_RPM", "1450");
    {
      FanController fan;
      fan.stop();
      fan.refresh();
      QCOMPARE(fan.currentRpm(), 1450);
      QVariantMap gpuCfg = fan.getFanConfig(QStringLiteral("gpu_0"));
      QCOMPARE(gpuCfg.value(QStringLiteral("rpm")).toInt(), 1450);
      QVERIFY(!gpuCfg.value(QStringLiteral("isZeroRpm")).toBool());
    }
    qunsetenv("RO_CONTROL_MOCK_FAN_RPM");
  }

  void testUnavailableAuxiliaryFansDoNotFabricateTelemetry() {
    FanController fan;
    fan.stop();
    const QVariantMap cpu = fan.getFanConfig(QStringLiteral("cpu_fan_0"));
    const QVariantMap sys = fan.getFanConfig(QStringLiteral("sys_fan_0"));

    QVERIFY(!cpu.value(QStringLiteral("speedAvailable")).toBool());
    QVERIFY(!sys.value(QStringLiteral("speedAvailable")).toBool());
    QCOMPARE(sys.value(QStringLiteral("rpm")).toInt(), 0);
  }

  void testProfileExportAndImport() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString filePath =
        tempDir.filePath(QStringLiteral("my_gaming_profile.json"));

    FanController fan;
    fan.stop();
    fan.setFanMode(QStringLiteral("performance"));
    fan.setManualFanSpeedPercent(82);
    fan.setCustomCurvePoint(0, 35, 25);

    QVERIFY(fan.exportProfile(QStringLiteral("GamingProfile"), filePath));
    QVERIFY(QFile::exists(filePath));

    // Change fan settings
    fan.setFanMode(QStringLiteral("silent"));
    fan.setManualFanSpeedPercent(40);
    fan.setCustomCurvePoint(0, 50, 45);

    // Import saved profile
    QVERIFY(fan.importProfile(filePath));
    QCOMPARE(fan.fanMode(), QStringLiteral("performance"));
    QCOMPARE(fan.manualFanSpeedPercent(), 82);
    QCOMPARE(fan.customCurvePoints().at(0).temperatureC, 35);
    QCOMPARE(fan.customCurvePoints().at(0).fanSpeedPercent, 25);
  }

  void testBatteryProfileSync() {
    FanController fan;
    fan.stop();
    fan.setBatteryProfileSyncEnabled(true);
    QVERIFY(fan.batteryProfileSyncEnabled());

    fan.setFanMode(QStringLiteral("performance"));
    QCOMPARE(fan.fanMode(), QStringLiteral("performance"));

    // On Battery -> should switch to silent
    fan.syncPowerSource(true);
    QCOMPARE(fan.fanMode(), QStringLiteral("silent"));

    // Back to AC Power -> should restore performance
    fan.syncPowerSource(false);
    QCOMPARE(fan.fanMode(), QStringLiteral("performance"));
  }

  void testSmoothingAndRampRates() {
    FanController fan;
    fan.stop();

    // Smoothing is opt-in so a first install never silently changes cooling.
    QVERIFY(!fan.smoothingEnabled());
    QCOMPARE(fan.hysteresisTempC(), 2);
    QCOMPARE(fan.rampUpRatePercent(), 20);
    QCOMPARE(fan.rampDownRatePercent(), 5);

    fan.setSmoothingEnabled(false);
    QVERIFY(!fan.smoothingEnabled());

    fan.setHysteresisTempC(4);
    QCOMPARE(fan.hysteresisTempC(), 4);

    fan.setRampUpRatePercent(30);
    QCOMPARE(fan.rampUpRatePercent(), 30);

    fan.setRampDownRatePercent(10);
    QCOMPARE(fan.rampDownRatePercent(), 10);
  }

  void testCurvePresetsAndCycleMode() {
    FanController fan;
    fan.stop();

    // Test Cycle Fan Mode
    fan.setFanMode(QStringLiteral("auto"));
    QCOMPARE(fan.cycleFanMode(), QStringLiteral("silent"));
    QCOMPARE(fan.cycleFanMode(), QStringLiteral("balanced"));
    QCOMPARE(fan.cycleFanMode(), QStringLiteral("performance"));
    QCOMPARE(fan.cycleFanMode(), QStringLiteral("manual"));
    QCOMPARE(fan.cycleFanMode(), QStringLiteral("custom"));
    QCOMPARE(fan.cycleFanMode(), QStringLiteral("auto"));

    // Test Curve Presets
    QVERIFY(fan.applyCurvePreset(QStringLiteral("stealth")));
    QVERIFY(fan.customCurvePoints().size() >= 4);
    QCOMPARE(fan.customCurvePoints().at(0).fanSpeedPercent,
             0); // zero-rpm under 45°C

    QVERIFY(fan.applyCurvePreset(QStringLiteral("aggressive")));
    QVERIFY(fan.customCurvePoints().size() >= 4);
    QCOMPARE(fan.customCurvePoints().at(0).fanSpeedPercent, 50);

    QVERIFY(fan.applyCurvePreset(QStringLiteral("stepped")));
    QVERIFY(fan.customCurvePoints().size() >= 4);

    // Firmware-owned channels deliberately reject simulated per-fan presets.
    QVERIFY(!fan.applyCurvePresetForFan(QStringLiteral("cpu_fan_0"),
                                        QStringLiteral("aggressive")));
    QVERIFY(!fan.applyCurvePresetForFan(QStringLiteral("sys_fan_0"),
                                        QStringLiteral("stealth")));
  }
};

QTEST_MAIN(TestFanController)
#include "test_fan_controller.moc"
