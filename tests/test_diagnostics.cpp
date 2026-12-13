#include "services/servicetypes.h"
#include "system/controltypes.h"
#include "system/diagnosticscenter.h"
#include "system/providercontract.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

using namespace RoControl;

namespace {
QVariantMap meta(const QString &state = QStringLiteral("ready"), int age = 0) {
  return {{"status", state},
          {"capturedAtUtcMs", QDateTime::currentMSecsSinceEpoch() - age}};
}

QVariantMap row(const DiagnosticsCenter &center, const QString &rule) {
  for (const auto &item : center.checks())
    if (const auto check = item.toMap(); check.value("rule") == rule)
      return check;
  return {};
}

QVariantMap firstEvent(const DiagnosticsCenter &center) {
  return center.events().value(0).toMap();
}

void setTemperature(DiagnosticsCenter &center, int value) {
  center.cpu({{"temperatureMeta", meta()}, {"temperatureC", value}}, 85, 95,
             1000);
}
} // namespace

class TestDiagnostics : public QObject {
  Q_OBJECT

private slots:
  void powerProfileEvidenceUsesFreshnessAndAggregateResults() {
    DiagnosticsCenter center;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    center.powerProfile({{"providerAvailable", false},
                         {"sampledAtUtcMs", now},
                         {"generation", 3}});
    QCOMPARE(row(center, "power.profile").value("severity").toString(),
             "unknown");

    center.powerProfile(
        {{"providerAvailable", false},
         {"sampledAtUtcMs", now},
         {"generation", 4},
         {"operation", QVariantMap{{"result", "unconfirmed"},
                                   {"requestedProfile", "private-token"}}}});
    const auto observation = row(center, "power.profile");
    QCOMPARE(observation.value("severity").toString(), "warning");
    QCOMPARE(observation.value("generation").toULongLong(), 4);
    QVERIFY(!QJsonDocument::fromVariant(observation)
                 .toJson()
                 .contains("private-token"));

    center.powerProfile({{"providerAvailable", true},
                         {"sampledAtUtcMs", now - 61000},
                         {"generation", 5}});
    QCOMPARE(row(center, "power.profile").value("validity").toString(),
             "stale");
  }

  void validity_data() {
    QTest::addColumn<QVariantMap>("input");
    QTest::addColumn<QString>("validity");
    QTest::addColumn<QString>("severity");
    QTest::addColumn<QVariant>("value");
    QTest::newRow("normal")
        << QVariantMap{{"temperatureMeta", meta()}, {"temperatureC", 52}}
        << QString("valid") << QString("normal") << QVariant(52.0);
    QTest::newRow("zero") << QVariantMap{{"temperatureMeta", meta()},
                                         {"temperatureC", 0}}
                          << QString("valid") << QString("normal")
                          << QVariant(0.0);
    QTest::newRow("missing") << QVariantMap{} << QString("missing")
                             << QString("unknown") << QVariant();
    QTest::newRow("unavailable")
        << QVariantMap{{"temperatureMeta", meta("unavailable")},
                       {"temperatureC", 120}}
        << QString("unavailable") << QString("unknown") << QVariant();
    QTest::newRow("stale") << QVariantMap{{"temperatureMeta",
                                           meta("ready", 30000)},
                                          {"temperatureC", 120}}
                           << QString("stale") << QString("unknown")
                           << QVariant();
    QTest::newRow("nonfinite")
        << QVariantMap{{"temperatureMeta", meta()}, {"temperatureC", qQNaN()}}
        << QString("invalid") << QString("unknown") << QVariant();
  }

  void validity() {
    QFETCH(QVariantMap, input);
    QFETCH(QString, validity);
    QFETCH(QString, severity);
    QFETCH(QVariant, value);
    DiagnosticsCenter center;
    center.cpu(input, 85, 95, 1000);
    const auto check = row(center, "cpu.temperature");
    QCOMPARE(check.value("severity").toString(), severity);
    QCOMPARE(check.value("validity").toString(), validity);
    QCOMPARE(check.value("measurements").toMap().value("temperatureC"), value);
    QVERIFY(center.events().isEmpty());
  }

  void cachedObservationTimes() {
    DiagnosticsCenter center;
    const auto at = meta("ready", 100);
    center.cpu({{"temperatureMeta", at}, {"temperatureC", 40}}, 85, 95, 1000);
    const auto captured = at.value("capturedAtUtcMs").toLongLong();
    auto check = row(center, "cpu.temperature");
    QCOMPARE(check.value("firstSeenUtcMs").toLongLong(), captured);
    QCOMPARE(check.value("lastSeenUtcMs").toLongLong(), captured);
    setTemperature(center, 41);
    const auto lastSeen =
        row(center, "cpu.temperature").value("lastSeenUtcMs").toLongLong();
    QVERIFY(lastSeen > captured);
    center.cpu({{"temperatureMeta", at}, {"temperatureC", 40}}, 85, 95, 1000);
    check = row(center, "cpu.temperature");
    QCOMPARE(check.value("firstSeenUtcMs").toLongLong(), captured);
    QCOMPARE(check.value("lastSeenUtcMs").toLongLong(), lastSeen);
  }

  void summaryChangesOnlyWithStatus() {
    DiagnosticsCenter center;
    QSignalSpy summary(&center, &DiagnosticsCenter::summaryChanged);
    QSignalSpy detail(&center, &DiagnosticsCenter::changed);
    setTemperature(center, 40);
    QTRY_COMPARE(summary.size(), 1);
    QCOMPARE(center.thermalState(), QString("clear"));
    setTemperature(center, 41);
    QTRY_COMPARE(detail.size(), 2);
    QCOMPARE(summary.size(), 1);
    setTemperature(center, 96);
    QTRY_COMPARE(summary.size(), 2);
    QCOMPARE(center.thermalState(), QString("critical"));
  }

  void incidentsAndVisibility() {
    DiagnosticsCenter center;
    setTemperature(center, 86);
    const auto id = firstEvent(center).value("eventId").toString();
    center.markSeen(id);
    center.setHidden(id, true);
    setTemperature(center, 83);
    QCOMPARE(center.events().size(), 1);
    QCOMPARE(firstEvent(center).value("eventId").toString(), id);
    QVERIFY(firstEvent(center).value("hidden").toBool());
    QVERIFY(firstEvent(center).value("seen").toBool());
    setTemperature(center, 95);
    QCOMPARE(firstEvent(center).value("severity").toString(),
             QString("critical"));
    QVERIFY(!firstEvent(center).value("hidden").toBool());
    center.cpu({}, 85, 95, 1000);
    QCOMPARE(firstEvent(center).value("state").toString(),
             QString("unverified"));
    setTemperature(center, 70);
    QCOMPARE(firstEvent(center).value("state").toString(), QString("resolved"));
    QCOMPARE(center.counts().value("critical").toInt(), 0);
  }

  void passiveExpiry() {
    DiagnosticsCenter center;
    center.cpu(
        {{"temperatureMeta", meta("ready", 14900)}, {"temperatureC", 96}}, 85,
        95, 1000);
    QCOMPARE(center.events().size(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(
        row(center, "cpu.temperature").value("validity").toString(),
        QString("stale"), 1500);
    QCOMPARE(firstEvent(center).value("state").toString(),
             QString("unverified"));
  }

  void boundedHistory() {
    DiagnosticsCenter center;
    for (int i = 0; i < 1200; ++i) {
      setTemperature(center, 96);
      setTemperature(center, 30);
    }
    QCOMPARE(center.events().size(), DiagnosticsCenter::MaxEvents);
    QCOMPARE(firstEvent(center).value("eventId").toString(), QString("1200"));
  }

  void multiDeviceAndOptionalHardware() {
    DiagnosticsCenter center;
    center.gpu({}, true, 1000);
    QCOMPARE(row(center, "gpu.inventory")
                 .value("measurements")
                 .toMap()
                 .value("gpuCount")
                 .toInt(),
             0);
    center.battery({{"meta", meta()}, {"batteries", QVariantList{}}});
    QCOMPARE(row(center, "battery.inventory")
                 .value("measurements")
                 .toMap()
                 .value("batteryCount")
                 .toInt(),
             0);
    QList<ProviderDescriptor> gpus;
    for (const auto &id :
         {QString("GPU-private-0"), QString("GPU-private-1")}) {
      auto sample = meta();
      sample.insert("valid", true);
      sample.insert("generation", 4);
      gpus.append(
          ProviderRegistry::describeGpuSample({{"meta", sample},
                                               {"hardwareId", id},
                                               {"providerId", "nvidia.smi"},
                                               {"fanSpeedPercent", 0}}));
    }
    center.gpu(gpus, true, 1000);
    QCOMPARE(row(center, "gpu.inventory")
                 .value("measurements")
                 .toMap()
                 .value("gpuCount")
                 .toInt(),
             2);
    QCOMPARE(row(center, "gpu.telemetry").value("generation").toULongLong(), 4);
    QCOMPARE(row(center, "gpu.telemetry")
                 .value("measurements")
                 .toMap()
                 .value("fanSpeedPercent")
                 .toDouble(),
             0.0);
    const QVariantList packs{
        QVariantMap{{"id", "BAT-private-1"}, {"chargePercent", 0}},
        QVariantMap{{"id", "BAT-private-2"}, {"chargePercent", 100}}};
    center.battery(
        {{"meta", meta()}, {"batteries", packs}, {"acOnline", false}});
    QCOMPARE(row(center, "battery.inventory")
                 .value("measurements")
                 .toMap()
                 .value("batteryCount")
                 .toInt(),
             2);
    QCOMPARE(row(center, "battery.capacity")
                 .value("measurements")
                 .toMap()
                 .value("chargePercent")
                 .toDouble(),
             0.0);
    QVERIFY(center.events().isEmpty());
  }

  void disconnectedAndScope() {
    DiagnosticsCenter center;
    center.connection(false);
    QVERIFY(center.events().isEmpty());
    center.connection(true);
    center.connection(false);
    center.connection(false);
    QCOMPARE(firstEvent(center).value("state").toString(), QString("active"));
    center.connection(true);
    QCOMPARE(firstEvent(center).value("state").toString(), QString("resolved"));
    const auto counters =
        row(center, "control.connection").value("measurements").toMap();
    QCOMPARE(counters.value("connectionsLost").toULongLong(), 1);
    QCOMPARE(counters.value("reconnections").toULongLong(), 1);

    ServiceSummary unit;
    unit.id = "user:fixture.service";
    unit.scope = ServiceScope::User;
    unit.activeState = "failed";
    ServiceListResult result;
    result.ok = true;
    result.scope = ServiceScope::User;
    result.services.append(unit);
    center.services(result);
    QCOMPARE(row(center, "service.unit").value("subject").toString(), unit.id);
    center.serviceDisconnected("user");
    QCOMPARE(row(center, "service.inventory").value("validity").toString(),
             QString("disconnected"));
    QCOMPARE(firstEvent(center).value("state").toString(),
             QString("unverified"));
    result.services[0].activeState = "active";
    center.services(result);
    QCOMPARE(firstEvent(center).value("state").toString(), QString("resolved"));
  }

  void virtualized_data() {
    QTest::addColumn<QString>("kind");
    QTest::newRow("vm") << QString("virtual_machine");
    QTest::newRow("container") << QString("container");
  }

  void virtualized() {
    QFETCH(QString, kind);
    DiagnosticsCenter center;
    center.platform({{"kind", kind}, {"containerType", "private-label"}});
    const auto details =
        row(center, "system.environment").value("measurements").toMap();
    QCOMPARE(details.value("environment").toString(), kind);
    QCOMPARE(details.value("resourceBasis").toString(),
             QString("visible_proc_sysfs"));
    QVERIFY(!details.contains("containerType"));
  }

  void privacyAndExport() {
    DiagnosticsCenter center;
    const QVariantMap mount{{"device", "/dev/private-serial"},
                            {"mountPoint", "/home/private-user"},
                            {"capacityAvailable", true},
                            {"usagePercent", 96.0}};
    center.storage({{"meta", meta()}}, {mount}, 2000);
    center.network({{"meta", meta()}},
                   {QVariantMap{{"name", "private-iface"},
                                {"addresses", "192.168.243.190"},
                                {"mac", "78:fe:af:90:4d:00"},
                                {"rxErrors", 0}}},
                   2000);
    center.smart({{"smart", QVariantMap{{"deviceId", "private-serial"},
                                        {"passed", false},
                                        {"capturedAtUtcMs",
                                         QDateTime::currentMSecsSinceEpoch()},
                                        {"detail", "secret-password"}}}});
    const auto aiPreview = center.aiAnalysisPreview();
    const auto aiSnapshot =
        QJsonDocument::fromJson(aiPreview.toUtf8()).object();
    QCOMPARE(aiSnapshot.value("schemaVersion").toInt(), 1);
    QVERIFY(!aiSnapshot.value("checks").toArray().isEmpty());
    QVERIFY(!aiSnapshot.contains("events"));
    QVERIFY(!aiPreview.contains("kernelErrorsInSample"));
    QVERIFY(!aiPreview.contains("private-serial"));
    QVERIFY(!aiPreview.contains("secret-password"));
    const auto preview = center.reportPreview();
    for (const auto secret :
         {"private", "192.168", "78:fe", "secret-password", "/home/"})
      QVERIFY2(!preview.contains(QLatin1StringView(secret)), secret);
    QVERIFY(preview.contains("subject-"));
    QVERIFY(preview.contains("storage.smart"));
    QTemporaryDir destination;
    QVERIFY(destination.isValid());
    const auto json = destination.filePath("report.json");
    const auto markdown = destination.filePath("report.md");
    center.connection(true);
    QVERIFY(!center.saveReport(QUrl("https://example.invalid/report"), "json"));
    QVERIFY(center.saveReport(QUrl::fromLocalFile(json), "json"));
    QVERIFY(center.saveReport(QUrl::fromLocalFile(markdown), "markdown"));
    QFile input(json);
    QVERIFY(input.open(QIODevice::ReadOnly));
    QCOMPARE(QString::fromUtf8(input.readAll()), preview);
    QVERIFY(!(input.permissions() &
              (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
    QFile human(markdown);
    QVERIFY(human.open(QIODevice::ReadOnly));
    QVERIFY(human.readAll().contains("storage.smart"));
  }

  void auditSummary() {
    DiagnosticsCenter center;
    ControlResult result;
    result.data.insert(
        "entries",
        QJsonArray{QJsonObject{{"code", resultCodeToString(
                                            ControlResultCode::Unauthorized)},
                               {"caller", "private-owner"}},
                   QJsonObject{{"code", resultCodeToString(
                                            ControlResultCode::ProviderError)},
                               {"detail", "Policy storage error."}}});
    center.controlResult(result, true);
    const auto values =
        row(center, "control.audit").value("measurements").toMap();
    QCOMPARE(values.value("authorizationDenied").toInt(), 1);
    QCOMPARE(values.value("policyPersistenceErrors").toInt(), 1);
    QVERIFY(!center.reportPreview().contains("private-owner"));
  }

  void performanceDiagnosticsPreservePrivacyAndAvoidHighLoadFalseFault() {
    DiagnosticsCenter center;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // Normal high gaming/inference CPU load on a single sample must not be
    // reported as a warning or critical hardware fault.
    center.cpu({{"meta", meta()},
                {"usagePercent", 94.0},
                {"temperatureMeta", meta()},
                {"temperatureC", 68}},
               85, 95, 1000);
    QCOMPARE(row(center, "cpu.usage").value("severity").toString(),
             QStringLiteral("informational"));
    QCOMPARE(row(center, "cpu.temperature").value("severity").toString(),
             QStringLiteral("normal"));

    // Uninstalled or inactive GameMode and clean provider holds are Normal.
    center.performanceManagement({{"sampledAtUtcMs", now},
                                  {"generation", 1},
                                  {"providerAvailable", true},
                                  {"holdSupported", true},
                                  {"ownedHoldCount", 0},
                                  {"externalHoldCount", 0},
                                  {"conflictActive", false},
                                  {"readbackMismatch", false},
                                  {"thermalSafetyActive", false},
                                  {"unexpectedRelease", false},
                                  {"lastOperationCode", "idle"}},
                                 QStringLiteral("not_detected"));
    QCOMPARE(
        row(center, "power.application_profiles").value("severity").toString(),
        QStringLiteral("normal"));
    QCOMPARE(row(center, "power.gamemode").value("severity").toString(),
             QStringLiteral("normal"));

    // Thermal safety override blocking a performance hold + GameMode access
    // denial raise Warnings without leaking private app details in exports.
    center.performanceManagement(
        {{"sampledAtUtcMs", now},
         {"generation", 2},
         {"providerAvailable", true},
         {"holdSupported", true},
         {"ownedHoldCount", 0},
         {"externalHoldCount", 1},
         {"conflictActive", true},
         {"readbackMismatch", false},
         {"thermalSafetyActive", true},
         {"unexpectedRelease", false},
         {"lastOperationCode", "thermal_safety_blocked"},
         {"privateAppPath", "/home/secret-user/games/private.exe"}},
        QStringLiteral("denied"));
    QCOMPARE(
        row(center, "power.application_profiles").value("severity").toString(),
        QStringLiteral("warning"));
    QCOMPARE(row(center, "power.gamemode").value("severity").toString(),
             QStringLiteral("warning"));

    const QString preview = center.reportPreview();
    QVERIFY(!preview.contains(QStringLiteral("secret-user")));
    QVERIFY(!preview.contains(QStringLiteral("private.exe")));
    QVERIFY(preview.contains(QStringLiteral("power.application_profiles")));
    QVERIFY(preview.contains(QStringLiteral("power.gamemode")));
  }
};

QTEST_GUILESS_MAIN(TestDiagnostics)
#include "test_diagnostics.moc"
