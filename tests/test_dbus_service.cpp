#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "fan/fancontroller.h"
#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/gpumonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/rammonitor.h"
#include "power/powercontroller.h"
#include "system/controlclient.h"
#include "system/controltypes.h"
#include "system/dbusservice.h"
#include "system/healthguard.h"
#include "system/policystore.h"

namespace {

void writeFile(const QString &path, const QString &content) {
  QFile f(path);
  QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
  QVERIFY(f.write(content.toUtf8()) != -1);
}

QString readFile(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  return QString::fromUtf8(f.readAll()).trimmed();
}

} // namespace

class TestDBusService : public QObject {
  Q_OBJECT

private slots:
  void testTelemetryGeneration() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    RamMonitor ram;
    DiskMonitor disk;
    NetworkMonitor network;
    FanController fan;
    PowerController power;
    HealthGuard guard;

    RoControlDBusAdaptor adaptor(this, &cpu, &gpu, &ram, &disk, &network, &fan,
                                 &power, &guard);

    const QString telemetryJson = adaptor.GetTelemetry();
    QVERIFY(!telemetryJson.isEmpty());

    const QJsonDocument doc = QJsonDocument::fromJson(telemetryJson.toUtf8());
    QVERIFY(doc.isObject());
    const QJsonObject obj = doc.object();
    QVERIFY(obj.contains(QStringLiteral("cpu")));
    QVERIFY(obj.contains(QStringLiteral("gpu")));
    QVERIFY(obj.contains(QStringLiteral("ram")));
    QVERIFY(obj.contains(QStringLiteral("fan")));
    QVERIFY(obj.contains(QStringLiteral("power")));
  }

  void testThermalStatus() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    RamMonitor ram;
    DiskMonitor disk;
    NetworkMonitor network;
    FanController fan;
    PowerController power;
    HealthGuard guard;

    RoControlDBusAdaptor adaptor(this, &cpu, &gpu, &ram, &disk, &network, &fan,
                                 &power, &guard);

    const QString thermalJson = adaptor.GetThermalStatus();
    QVERIFY(!thermalJson.isEmpty());

    const QJsonDocument doc = QJsonDocument::fromJson(thermalJson.toUtf8());
    QVERIFY(doc.isObject());
    const QJsonObject obj = doc.object();
    QVERIFY(obj.contains(QStringLiteral("gpuTemperatureC")));
    QVERIFY(obj.contains(QStringLiteral("cpuTemperatureC")));
    QVERIFY(obj.contains(QStringLiteral("fanRpm")));
    QVERIFY(obj.contains(QStringLiteral("alertActive")));
  }

  void testGpuHealth() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    RamMonitor ram;
    DiskMonitor disk;
    NetworkMonitor network;
    FanController fan;
    PowerController power;
    HealthGuard guard;

    RoControlDBusAdaptor adaptor(this, &cpu, &gpu, &ram, &disk, &network, &fan,
                                 &power, &guard);

    const QString healthJson = adaptor.GetGpuHealth();
    QVERIFY(!healthJson.isEmpty());

    const QJsonDocument doc = QJsonDocument::fromJson(healthJson.toUtf8());
    QVERIFY(doc.isObject());
  }

  void testGpuProcessesAndDevices() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    RamMonitor ram;
    DiskMonitor disk;
    NetworkMonitor network;
    FanController fan;
    PowerController power;
    HealthGuard guard;

    RoControlDBusAdaptor adaptor(this, &cpu, &gpu, &ram, &disk, &network, &fan,
                                 &power, &guard);

    const QString procJson = adaptor.GetGpuProcesses();
    QVERIFY(!procJson.isEmpty());
    const QJsonDocument procDoc = QJsonDocument::fromJson(procJson.toUtf8());
    QVERIFY(procDoc.isObject());
    QVERIFY(procDoc.object().contains(QStringLiteral("processes")));

    const QString devJson = adaptor.GetGpuDevices();
    QVERIFY(!devJson.isEmpty());
    const QJsonDocument devDoc = QJsonDocument::fromJson(devJson.toUtf8());
    QVERIFY(devDoc.isObject());
    QVERIFY(devDoc.object().contains(QStringLiteral("devices")));

    QVERIFY(adaptor.SelectGpu(0));
    QVERIFY(adaptor.SetFanSmoothing(true, 25, 10, 3));
    QVERIFY(adaptor.SetFanMode(QStringLiteral("silent")));
    QCOMPARE(adaptor.CycleFanMode(), QStringLiteral("balanced"));
    QVERIFY(adaptor.ApplyFanCurvePreset(QStringLiteral("stealth")));
    QCOMPARE(adaptor.GetFanModes().size(), 6);
  }

  void testControl1ValidationAuthorizationThermalAndHwmon() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString hwmon0 = tempDir.filePath(QStringLiteral("hwmon0"));
    QVERIFY(QDir().mkpath(hwmon0));
    writeFile(hwmon0 + QStringLiteral("/name"), QStringLiteral("amdgpu"));
    writeFile(hwmon0 + QStringLiteral("/pwm1"), QStringLiteral("128"));
    writeFile(hwmon0 + QStringLiteral("/pwm1_enable"), QStringLiteral("2"));
    writeFile(hwmon0 + QStringLiteral("/fan1_input"), QStringLiteral("1450"));

    const QString policyPath =
        tempDir.filePath(QStringLiteral("machine-policy.conf"));

    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", tempDir.path().toUtf8());
    qputenv("RO_CONTROL_POLICY_FILE", policyPath.toUtf8());
    qputenv("RO_CONTROL_MOCK_POWER_CONTROL", QByteArrayLiteral("1"));
    qunsetenv("RO_CONTROL_MOCK_FAN_CAPABILITY");
    qunsetenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR");
    qunsetenv("RO_CONTROL_MOCK_FAN_READBACK_MISMATCH");

    auto cleanupEnv = qScopeGuard([]() {
      qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
      qunsetenv("RO_CONTROL_POLICY_FILE");
      qunsetenv("RO_CONTROL_MOCK_POWER_CONTROL");
      qunsetenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR");
      qunsetenv("RO_CONTROL_MOCK_FAN_READBACK_MISMATCH");
    });

    FanController fan;
    fan.stop();
    PowerController power;
    HealthGuard guard;

    // Stable ID should be derived from chip name, not fragile hwmon0 index.
    QCOMPARE(fan.primaryDeviceId(), QStringLiteral("hwmon:amdgpu:pwm1"));
    QVERIFY(fan.controlSupported());
    QVERIFY(fan.sampleAvailable());

    RoControlDBusService service(this, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, &fan, &power, &guard, false, true);

    // 1. Authorization scope separation: allow read, deny write.
    service.authorizer().setCustomChecker([](const QString &,
                                             const QString &actionId) {
      if (actionId == QString::fromLatin1(RoControl::kPolkitActionReadStatus)) {
        return RoControl::AuthorizationDecision{true, false, {}};
      }
      return RoControl::AuthorizationDecision{
          false, false, QStringLiteral("Denied by test policy")};
    });

    const auto statusOk = service.handleGetFanStatus(QString());
    QVERIFY(statusOk.isOk());
    QCOMPARE(statusOk.deviceId, QStringLiteral("hwmon:amdgpu:pwm1"));

    const auto deniedRes =
        service.handleSetFanMode(QString(), QStringLiteral("performance"));
    QCOMPARE(deniedRes.code, RoControl::ControlResultCode::Unauthorized);
    // Hardware must remain untouched on unauthorized request.
    QCOMPARE(readFile(hwmon0 + QStringLiteral("/pwm1_enable")),
             QStringLiteral("2"));

    // 2. Allow all actions and test validation & hwmon write + readback.
    service.authorizer().setCustomChecker([](const QString &, const QString &) {
      return RoControl::AuthorizationDecision{true, false, {}};
    });

    QCOMPARE(service.handleSetFanMode(QString(), QStringLiteral("turbo")).code,
             RoControl::ControlResultCode::InvalidArgument);
    QCOMPARE(service
                 .handleSetFanMode(QStringLiteral("nonexistent_dev"),
                                   QStringLiteral("silent"))
                 .code,
             RoControl::ControlResultCode::InvalidTarget);
    QCOMPARE(service.handleSetFanSpeed(QString(), 150).code,
             RoControl::ControlResultCode::InvalidArgument);

    const auto setModeOk = service.handleSetFanMode(
        QStringLiteral("hwmon:amdgpu:pwm1"), QStringLiteral("performance"));
    QVERIFY(setModeOk.isOk());
    QCOMPARE(setModeOk.appliedValue, QStringLiteral("performance"));
    QCOMPARE(readFile(hwmon0 + QStringLiteral("/pwm1_enable")),
             QStringLiteral("1"));

    const auto setSpeedOk = service.handleSetFanSpeed(QString(), 80);
    QVERIFY(setSpeedOk.isOk());
    QCOMPARE(readFile(hwmon0 + QStringLiteral("/pwm1")), QStringLiteral("204"));

    // 3. Readback mismatch reporting (both requested and applied returned).
    qputenv("RO_CONTROL_MOCK_FAN_READBACK_MISMATCH", QByteArrayLiteral("auto"));
    const auto mismatchRes =
        service.handleSetFanMode(QString(), QStringLiteral("silent"));
    QVERIFY(mismatchRes.isOk());
    QCOMPARE(mismatchRes.requestedValue, QStringLiteral("silent"));
    QCOMPARE(mismatchRes.appliedValue, QStringLiteral("auto"));
    qunsetenv("RO_CONTROL_MOCK_FAN_READBACK_MISMATCH");

    // 4. Thermal safety override blocks mode/speed changes until recovery.
    fan.updateTemperature(90);
    QVERIFY(fan.safetyOverrideActive());
    const auto blockedMode =
        service.handleSetFanMode(QString(), QStringLiteral("silent"));
    QCOMPARE(blockedMode.code,
             RoControl::ControlResultCode::ThermalOverrideActive);
    const auto blockedSpeed = service.handleSetFanSpeed(QString(), 30);
    QCOMPARE(blockedSpeed.code,
             RoControl::ControlResultCode::ThermalOverrideActive);

    // Recovery below thermalThresholdC - 5 clears override.
    fan.updateTemperature(75);
    QVERIFY(!fan.safetyOverrideActive());
    QVERIFY(
        service.handleSetFanMode(QString(), QStringLiteral("balanced")).isOk());

    // 5. Transient hardware error vs unsupported capability.
    qputenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR", QByteArrayLiteral("1"));
    const auto providerErr =
        service.handleSetFanMode(QString(), QStringLiteral("silent"));
    QCOMPARE(providerErr.code, RoControl::ControlResultCode::ProviderError);
    qunsetenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR");

    // 6. Power operations + audit log check.
    QVERIFY(service.handleSetPowerLimit(QString(), 180.0).isOk());
    QVERIFY(
        service.handleSetPowerPreset(QString(), QStringLiteral("eco")).isOk());
    QVERIFY(service.handleSetPersistenceMode(QString(), true).isOk());

    const auto auditRes = service.handleGetAuditLog(20);
    QVERIFY(auditRes.isOk());
    const QJsonArray entries =
        auditRes.data.value(QStringLiteral("entries")).toArray();
    QVERIFY(entries.size() >= 6);
    QVERIFY(entries.first().toObject().contains(QStringLiteral("timestamp")));
    QVERIFY(entries.first().toObject().contains(QStringLiteral("action")));
    QVERIFY(entries.first().toObject().contains(QStringLiteral("target")));
    QVERIFY(entries.first().toObject().contains(QStringLiteral("code")));
  }

  void testPolicyStoreLegacyMigrationIsIdempotent() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString user1Ini = tempDir.filePath(QStringLiteral("user1.conf"));
    {
      QSettings s(user1Ini, QSettings::IniFormat);
      s.beginGroup(QStringLiteral("FanControl"));
      s.setValue(QStringLiteral("mode"), QStringLiteral("performance"));
      s.setValue(QStringLiteral("manualSpeed"), 72);
      s.endGroup();
      s.beginGroup(QStringLiteral("Power"));
      s.setValue(QStringLiteral("Preset"), QStringLiteral("eco"));
      s.endGroup();
      s.sync();
    }

    const QString user2Ini = tempDir.filePath(QStringLiteral("user2.conf"));
    {
      QSettings s(user2Ini, QSettings::IniFormat);
      s.beginGroup(QStringLiteral("FanControl"));
      s.setValue(QStringLiteral("mode"), QStringLiteral("silent"));
      s.setValue(QStringLiteral("manualSpeed"), 25);
      s.endGroup();
      s.sync();
    }

    const QString machinePolicy =
        tempDir.filePath(QStringLiteral("policy.conf"));
    RoControl::PolicyStore store(machinePolicy);

    QVERIFY(store.migrateFromLegacyFile(user1Ini));
    QCOMPARE(store.schemaVersion(), 1);

    // Re-running migration (even from a second user profile) must NOT
    // overwrite.
    QVERIFY(!store.migrateFromLegacyFile(user2Ini));
    QVERIFY(!store.migrateFromLegacyFile(user1Ini));

    auto settings = store.openSettings();
    QCOMPARE(settings->value(QStringLiteral("FanControl/mode")).toString(),
             QStringLiteral("performance"));
    QCOMPARE(settings->value(QStringLiteral("FanControl/manualSpeed")).toInt(),
             72);
    QCOMPARE(settings->value(QStringLiteral("Power/Preset")).toString(),
             QStringLiteral("eco"));
  }
};

QTEST_MAIN(TestDBusService)
#include "test_dbus_service.moc"
