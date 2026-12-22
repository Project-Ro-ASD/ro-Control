// How often the system service asks the graphics card. Every nvidia-smi call is
// recorded by a stand-in, and the open app is a second process.

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingReply>
#include <QDBusVirtualObject>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fakenvidiadriver.h"
#include "fan/fancontroller.h"
#include "monitor/gpumonitor.h"
#include "power/powercontroller.h"
#include "system/controlclient.h"
#include "system/controltypes.h"
#include "system/dbusservice.h"
#include "system/healthguard.h"

namespace {

constexpr int kGuarded = 250;
constexpr int kClient = 1000;
constexpr int kIdle = 15000;

using StringMap = QMap<QString, QString>;

void writeFile(const QString &path, const QString &content) {
  QFile file(path);
  QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
  QVERIFY(file.write(content.toUtf8()) != -1);
}

QString readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly | QIODevice::Text)
             ? QString::fromUtf8(file.readAll()).trimmed()
             : QString();
}

// Stands in for polkitd and allows every request.
class AllowingAuthority : public QDBusVirtualObject {
public:
  QString introspect(const QString &) const override { return {}; }

  bool handleMessage(const QDBusMessage &message,
                     const QDBusConnection &bus) override {
    if (message.member() != QStringLiteral("CheckAuthorization"))
      return false;
    QDBusArgument result;
    result.beginStructure();
    result << true << false << StringMap{};
    result.endStructure();
    return bus.send(message.createReply(QVariant::fromValue(result)));
  }
};

// The parts of the service that take part in sampling, wired as in main().
struct Service {
  GpuMonitor gpu;
  FanController fan;
  PowerController power;
  HealthGuard guard;
  RoControlDBusService bus{nullptr, nullptr, &gpu,   nullptr, nullptr,
                           nullptr, &fan,    &power, &guard,  true};

  explicit Service(bool adaptive = true) {
    gpu.setUpdateInterval(kGuarded);
    if (adaptive)
      bus.enableAdaptiveSampling();
  }
};

qint64 validForMs(const GpuMonitor &gpu) {
  return gpu.thermalSample().isValid()
             ? gpu.thermalSample().deadline.remainingTime()
             : 0;
}

QDBusPendingReply<QString> ask(const QDBusConnection &client,
                               const QString &method) {
  return client.asyncCall(
      QDBusMessage::createMethodCall(
          RoControl::resolvedDBusServiceName(),
          QString::fromLatin1(RoControl::kDBusObjectPath),
          QString::fromLatin1(RoControl::kDBusLegacyInterface), method),
      4500);
}

QJsonObject object(const QDBusPendingReply<QString> &reply) {
  return QJsonDocument::fromJson(reply.value().toUtf8()).object();
}

// Like the open app: it reads the state once and then only listens.
int runApp(QCoreApplication &app) {
  RoControl::ControlClient client(
      &app, true, false, RoControl::ControlClient::ConnectionMode::Managed);
  FanController fan(nullptr, &client);
  PowerController power(nullptr, &client);
  return app.exec();
}

} // namespace

class TestSamplingPace : public QObject {
  Q_OBJECT

  QTemporaryDir m_root;
  QProcess m_bus;
  AllowingAuthority m_authority;

  QString path(const QString &name) const { return m_root.filePath(name); }

  QStringList calls(const QString &part = {}) const {
    const auto all =
        readFile(path("calls")).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return part.isEmpty() ? all : all.filter(part);
  }

  void setProcess(const QString &name) {
    writeFile(path("processes"),
              QStringLiteral("|    0   N/A  N/A    99999991      G   "
                             "/usr/bin/%1     100MiB |")
                  .arg(name));
  }

  // The graphics card fan that ro-Control can command.
  void addFan() {
    const auto hwmon = path("hwmon/hwmon0");
    QVERIFY(QDir().mkpath(hwmon));
    QVERIFY(QFile::link(path("0000:01:00.0"), hwmon + "/device"));
    writeFile(hwmon + "/name", QStringLiteral("amdgpu"));
    writeFile(hwmon + "/pwm1", QStringLiteral("128"));
    writeFile(hwmon + "/pwm1_enable", QStringLiteral("2"));
  }

  void removeFan() {
    QVERIFY(QFile::remove(path("hwmon/hwmon0/device")));
    QVERIFY(QDir(path("hwmon/hwmon0")).removeRecursively());
  }

  QDBusConnection connectClient() {
    return QDBusConnection::connectToBus(
        qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"),
        QStringLiteral("client"));
  }

  // Waits until the start has settled and nothing is running any more.
  static void settle(Service &service, int interval) {
    QTRY_COMPARE(service.gpu.updateInterval(), interval);
    QTRY_VERIFY(validForMs(service.gpu) > interval);
    QTest::qWait(400);
  }

private slots:
  void initTestCase() {
    qDBusRegisterMetaType<StringMap>();
    QVERIFY(m_root.isValid());
    writeFile(
        path("bus.conf"),
        QStringLiteral("<busconfig><listen>unix:tmpdir=%1</listen>"
                       "<policy context='default'><allow send_destination='*'/>"
                       "<allow receive_sender='*'/><allow own='*'/>"
                       "</policy></busconfig>")
            .arg(m_root.path()));
    m_bus.start(QStringLiteral("dbus-daemon"),
                {QStringLiteral("--nofork"), QStringLiteral("--print-address"),
                 QStringLiteral("--config-file=") + path("bus.conf")});
    QVERIFY(m_bus.waitForStarted());
    QVERIFY(m_bus.waitForReadyRead());
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", m_bus.readLine().trimmed());

    auto authority = QDBusConnection::connectToBus(
        qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"),
        QStringLiteral("authority"));
    QVERIFY(authority.registerVirtualObject(
        QStringLiteral("/org/freedesktop/PolicyKit1/Authority"), &m_authority));
    QVERIFY(authority.registerService(
        QStringLiteral("org.freedesktop.PolicyKit1")));

    writeFile(path("nvidia-smi"), QStringLiteral(R"SH(#!/bin/sh
cd '%1' || exit 1
echo "$*" >> calls
case "$*" in
  *power.min_limit*) echo '12.00, 100.00, 5.00, 140.00, 80.00, Disabled' ;;
  *temperature.gpu*)
    echo "0, Test GPU, GPU-00000000-0000-0000-0000-000000000000, 0000:01:00.0, $(cat temperature), 10, 0, 100, 10, 10, 100, 100, 100, 3, 3, 8, 8, $((87 - $(cat temperature)))" ;;
  --id=*) cat processes ;;
  --query-gpu=name*) echo 'Test GPU' ;;
  *) exit 1 ;;
esac
)SH")
                                      .arg(m_root.path()));
    QVERIFY(QFile::setPermissions(
        path("nvidia-smi"), QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                QFileDevice::ExeOwner));
    // Root ignores the override and finds the stand-in through PATH.
    qputenv("RO_CONTROL_COMMAND_NVIDIA_SMI", path("nvidia-smi").toUtf8());
    qputenv("PATH", m_root.path().toUtf8() + ':' + qgetenv("PATH"));
    qputenv("RO_CONTROL_FAN_SYSFS_ROOT", path("hwmon").toUtf8());
    qputenv("RO_CONTROL_DRM_ROOT", path("drm").toUtf8());
    qputenv("RO_CONTROL_POLICY_FILE", path("policy.conf").toUtf8());

    // The PCI device of the card, and its DRM node.
    QVERIFY(QDir().mkpath(path("0000:01:00.0/power")));
    writeFile(path("0000:01:00.0/vendor"), QStringLiteral("0x10de"));
    QVERIFY(QDir().mkpath(path("drm/card0")));
    QVERIFY(QFile::link(path("0000:01:00.0"), path("drm/card0/device")));

    QSettings::setDefaultFormat(QSettings::IniFormat);
    for (const auto scope : {QSettings::UserScope, QSettings::SystemScope})
      QSettings::setPath(QSettings::IniFormat, scope, m_root.path());
    QCoreApplication::setOrganizationName(QStringLiteral("ro-control-test"));
  }

  void init() {
    QFile::remove(path("policy.conf"));
    QFile::remove(path("calls"));
    QVERIFY(QDir().mkpath(path("hwmon")));
    writeFile(path("temperature"), QStringLiteral("54"));
    QFile::remove(path("0000:01:00.0/power/runtime_status"));
    writeFile(path("0000:01:00.0/power/runtime_status"),
              QStringLiteral("active"));
    setProcess(QStringLiteral("first-app"));
  }

  void cleanup() {
    QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    if (QFile::exists(path("hwmon/hwmon0")))
      removeFan();
  }

  void cleanupTestCase() {
    m_bus.terminate();
    m_bus.waitForFinished();
  }

  // ─── Nobody is connected, no fan depends on the service ───────────────────

  void idleServiceLeavesTheCardAlone() {
    Service service;
    QVERIFY(!service.fan.needsFrequentTemperatures());
    settle(service, kIdle);
    const auto before = calls();

    // Longer than the client pace and than the timer of the power values.
    QTest::qWait(3600);
    QCOMPARE(calls(), before);
    // The last sample stays valid until the next one is due.
    QVERIFY(service.gpu.available());
    QCOMPARE(service.gpu.temperatureC(), 54);
    QVERIFY(validForMs(service.gpu) > kIdle);
  }

  void firstRequestGetsFreshValues() {
    Service service;
    settle(service, kIdle);
    writeFile(path("temperature"), QStringLiteral("71"));
    setProcess(QStringLiteral("second-app"));

    const auto client = connectClient();
    const auto thermal = ask(client, QStringLiteral("GetThermalStatus"));
    const auto processes = ask(client, QStringLiteral("GetGpuProcesses"));
    QTRY_VERIFY(thermal.isFinished() && processes.isFinished());
    QCOMPARE(object(thermal).value("gpuTemperatureC").toInt(), 71);
    QCOMPARE(object(processes)
                 .value("processes")
                 .toArray()
                 .first()
                 .toObject()
                 .value("name")
                 .toString(),
             QStringLiteral("second-app"));
    QCOMPARE(service.gpu.updateInterval(), kClient);
  }

  void stuckDriverDoesNotBlockRequests() {
    Service service;
    settle(service, kIdle);
    // A driver that hangs never lets go of the worker that asks it. Here the
    // worker waits for somebody to write to a FIFO.
    const auto status = path("0000:01:00.0/power/runtime_status").toUtf8();
    QVERIFY(QFile::remove(status));
    QCOMPARE(::mkfifo(status, 0600), 0);
    const auto release = qScopeGuard([&] {
      // The worker reads the state again later in the same sample. Without an
      // ordinary file by then, it would wait forever and so would the exit.
      const int fifo = ::open(status, O_RDWR | O_CLOEXEC);
      QFile::remove(status);
      writeFile(status, QStringLiteral("active"));
      ::close(fifo);
    });

    const auto thermal =
        ask(connectClient(), QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY_WITH_TIMEOUT(thermal.isFinished(), 3500);
    QVERIFY2(!thermal.isError(), qPrintable(thermal.error().message()));
    // The last sample is still valid.
    QCOMPARE(object(thermal).value("gpuTemperatureC").toInt(), 54);
  }

  void openAppIsServedWithoutAskingAgain() {
    Service service;
    settle(service, kIdle);
    QProcess app;
    app.start(QCoreApplication::applicationFilePath(),
              {QStringLiteral("--app")});
    const auto stop = qScopeGuard([&] {
      app.kill();
      app.waitForFinished();
    });
    QTRY_COMPARE(service.gpu.updateInterval(), kClient);

    const auto powerBefore = calls("power.min_limit").size();
    QSignalSpy sampled(&service.gpu, &GpuMonitor::temperatureSampled);
    QTRY_VERIFY_WITH_TIMEOUT(sampled.size() >= 4, 6000);
    QCOMPARE(service.gpu.updateInterval(), kClient);
    const auto powerCalls = calls("power.min_limit").size() - powerBefore;
    QVERIFY2(powerCalls >= 1 && powerCalls <= 3,
             qPrintable(QString::number(powerCalls)));

    // Even an app that crashes stops counting. Its last fast sample does not
    // expire before the slow pace has a sample of its own.
    QSignalSpy available(&service.gpu, &GpuMonitor::availableChanged);
    app.kill();
    QVERIFY(app.waitForFinished());
    QTRY_COMPARE(service.gpu.updateInterval(), kIdle);
    QTRY_VERIFY(validForMs(service.gpu) > kIdle);
    QVERIFY(available.isEmpty());
  }

  // ─── A sleeping card ──────────────────────────────────────────────────────

  void sleepingCardIsNotWoken() {
    const auto status = path("0000:01:00.0/power/runtime_status");
    Service service;
    settle(service, kIdle);
    const auto client = connectClient();
    const auto first = ask(client, QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY(first.isFinished());
    QCOMPARE(service.gpu.updateInterval(), kClient);
    QSignalSpy devices(&service.gpu, &GpuMonitor::gpuDevicesChanged);

    writeFile(status, QStringLiteral("suspended"));
    QTRY_VERIFY(service.gpu.gpuAsleep());
    QTest::qWait(400);
    const auto before = calls();
    // Several samples, and the timer of the power values.
    QTest::qWait(3600);
    const auto asleep = ask(client, QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY(asleep.isFinished());
    QCOMPARE(calls(), before);
    QVERIFY(!object(asleep).value("gpuTemperatureValid").toBool(true));
    QCOMPARE(object(asleep).value("gpuTemperatureStatus").toString(),
             QStringLiteral("The graphics card is asleep."));
    // It is still installed, so a pending change keeps its target.
    QVERIFY(devices.isEmpty());
    QVERIFY(!service.gpu.gpuUuidForIndex(0).isEmpty());

    writeFile(status, QStringLiteral("active"));
    QTRY_COMPARE(service.gpu.temperatureC(), 54);
    QTRY_VERIFY(calls("power.min_limit").size() >
                before.filter(QStringLiteral("power.min_limit")).size());
  }

  // ─── A fan that ro-Control can command ────────────────────────────────────

  void commandedFanIsProtectedAsFastAsBefore_data() {
    QTest::addColumn<bool>("adaptive");
    QTest::newRow("before: always 250 ms") << false;
    QTest::newRow("now: adaptive") << true;
  }

  void commandedFanIsProtectedAsFastAsBefore() {
    QFETCH(bool, adaptive);
    addFan();
    Service service(adaptive);
    QVERIFY(service.fan.controlSupported());
    const auto pwm = path("hwmon/hwmon0/pwm1");
    QTRY_VERIFY(service.fan.gpuTemperatureValid());
    service.fan.setManualFanSpeedPercent(30);
    service.fan.setFanMode(QStringLiteral("manual"));
    QCOMPARE(readFile(pwm), QStringLiteral("76"));

    QElapsedTimer clock;
    clock.start();
    QList<qint64> samples;
    qint64 fullSpeedAt = -1;
    connect(&service.gpu, &GpuMonitor::temperatureSampled, &service.gpu,
            [&] { samples.append(clock.elapsed()); });
    connect(&service.fan, &FanController::fanSpeedApplied, &service.fan,
            [&](int percent, bool success) {
              if (percent == 100 && success && fullSpeedAt < 0)
                fullSpeedAt = clock.elapsed();
            });

    // The heat arrives at a different point of the interval in every round.
    qint64 slowest = 0;
    for (int round = 0; round < 5; ++round) {
      QTest::qWait(300 + round * 50);
      fullSpeedAt = -1;
      const auto hotAt = clock.elapsed();
      writeFile(path("temperature"), QStringLiteral("95"));
      QTRY_VERIFY_WITH_TIMEOUT(fullSpeedAt >= 0, 900);
      QCOMPARE(readFile(pwm), QStringLiteral("255"));
      slowest = qMax(slowest, fullSpeedAt - hotAt);
      writeFile(path("temperature"), QStringLiteral("54"));
      QTRY_COMPARE_WITH_TIMEOUT(readFile(pwm), QStringLiteral("76"), 900);
    }

    qint64 longestGap = 0;
    for (qsizetype i = 1; i < samples.size(); ++i)
      longestGap = qMax(longestGap, samples.at(i) - samples.at(i - 1));
    qInfo() << "From heat to 100% (ms), slowest of 5 rounds:" << slowest
            << "Longest gap between two samples (ms):" << longestGap;
    QCOMPARE(service.gpu.updateInterval(), kGuarded);
    QVERIFY(samples.size() >= 8);
    // The budget of testGpuThermalContinuity() in test_dbus_service.cpp.
    QVERIFY2(longestGap < 375, qPrintable(QString::number(longestGap)));
  }

  void driverGuardsItsFansWithoutNvidiaSmi() {
    // Without this override the fans of an NVIDIA card are looked for.
    const auto hwmon = qgetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    const auto restore =
        qScopeGuard([&] { qputenv("RO_CONTROL_FAN_SYSFS_ROOT", hwmon); });
    FakeNvidiaDriver driver;
    driver.set("card0/uuid", "GPU-00000000-0000-0000-0000-000000000000");
    driver.set("card0/temperature", 54);

    Service service;
    QVERIFY(service.fan.needsFrequentTemperatures());
    // Lower than the limit of the fan itself, so only the service knows it.
    service.guard.setGpuWarningThresholdC(65);
    service.guard.setGpuCriticalThresholdC(70);
    settle(service, kIdle);
    service.fan.setManualFanSpeedPercent(40);
    service.fan.setFanMode(QStringLiteral("manual"));
    QCOMPARE(driver.get("card0/speed0"), 40);

    const auto before = calls();
    qint64 slowest = 0;
    for (int round = 0; round < 5; ++round) {
      QTest::qWait(300 + round * 50);
      QElapsedTimer clock;
      clock.start();
      driver.set("card0/temperature", 75);
      QTRY_COMPARE_WITH_TIMEOUT(driver.get("card0/speed0"), 100, 900);
      slowest = qMax(slowest, clock.elapsed());
      QCOMPARE(service.guard.lastAlertSeverity(), QStringLiteral("critical"));
      driver.set("card0/temperature", 54);
      QTRY_COMPARE_WITH_TIMEOUT(driver.get("card0/speed0"), 40, 900);
    }
    qInfo() << "From heat to 100% (ms), slowest of 5 rounds:" << slowest;
    QVERIFY2(slowest < 375, qPrintable(QString::number(slowest)));
    QCOMPARE(calls(), before);

    // A driver that stops answering is replaced by nvidia-smi at once.
    writeFile(path("temperature"), QStringLiteral("75"));
    driver.set("errors/nvmlDeviceGetTemperatureV", 999);
    driver.set("errors/nvmlDeviceGetTemperature", 999);
    QTRY_COMPARE_WITH_TIMEOUT(driver.get("card0/speed0"), 100, 900);
    QCOMPARE(service.gpu.updateInterval(), kGuarded);
    driver.set("errors/nvmlDeviceGetTemperatureV", 0);
    QTRY_COMPARE(service.gpu.updateInterval(), kIdle);
    QTRY_COMPARE_WITH_TIMEOUT(driver.get("card0/speed0"), 40, 900);
  }

  void driverGuardsItsFansWhileNvidiaSmiFails() {
    const auto hwmon = qgetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    const auto restore =
        qScopeGuard([&] { qputenv("RO_CONTROL_FAN_SYSFS_ROOT", hwmon); });
    // As after an update of the driver without a restart.
    writeFile(path("temperature"), QStringLiteral("0"));
    FakeNvidiaDriver driver;
    driver.set("card0/temperature", 60);

    Service service;
    service.fan.setThermalThresholdC(100);
    service.fan.setManualFanSpeedPercent(40);
    service.fan.setFanMode(QStringLiteral("manual"));
    QTRY_COMPARE(service.gpu.updateInterval(), kIdle);
    QVERIFY(!service.gpu.thermalSample().isValid());
    QCOMPARE(driver.get("card0/speed0"), 40);

    // The critical limit of the service is lower than that of the fan.
    driver.set("card0/temperature", 90);
    QTRY_COMPARE_WITH_TIMEOUT(driver.get("card0/speed0"), 100, 900);
    driver.set("card0/temperature", 60);
    QTRY_COMPARE_WITH_TIMEOUT(driver.get("card0/speed0"), 40, 900);
  }

  // nvidia-smi reports how far the card is from its limit, not the limit. A
  // cold card would seem to have a very low one.
  void coldCardKeepsItsLimit() {
    writeFile(path("temperature"), QStringLiteral("24"));
    addFan();
    Service service;
    QTRY_VERIFY(service.fan.gpuTemperatureValid());
    QCOMPARE(service.gpu.thermalLimitTemperatureC(), 87);
    QCOMPARE(service.fan.thermalThresholdC(), 85);
  }

  void newFanIsGuardedAtOnce() {
    Service service;
    settle(service, kIdle);
    addFan();
    service.fan.runHardwareSetup();
    QVERIFY(service.fan.controlSupported());
    QCOMPARE(service.gpu.updateInterval(), kGuarded);
    QTRY_VERIFY_WITH_TIMEOUT(service.fan.gpuTemperatureValid(), 900);
    QVERIFY(validForMs(service.gpu) <= kGuarded * 3 / 2);
  }

  void fanLeftInManualModeIsStillGuarded() {
    addFan();
    Service service;
    QTRY_VERIFY(service.fan.gpuTemperatureValid());
    service.fan.setManualFanSpeedPercent(30);
    service.fan.setFanMode(QStringLiteral("manual"));
    QCOMPARE(readFile(path("hwmon/hwmon0/pwm1")), QStringLiteral("76"));

    removeFan();
    service.fan.runHardwareSetup();
    QVERIFY(!service.fan.controlSupported());
    QSignalSpy sampled(&service.gpu, &GpuMonitor::temperatureSampled);
    QTRY_VERIFY(sampled.size() >= 3);
    QCOMPARE(service.gpu.updateInterval(), kGuarded);

    // Once it is back in automatic mode, losing it slows the service down.
    addFan();
    service.fan.runHardwareSetup();
    service.fan.setFanMode(QStringLiteral("auto"));
    QCOMPARE(readFile(path("hwmon/hwmon0/pwm1_enable")), QStringLiteral("2"));
    removeFan();
    service.fan.runHardwareSetup();
    QTRY_COMPARE(service.gpu.updateInterval(), kIdle);
  }
};

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (app.arguments().value(1) == QStringLiteral("--app"))
    return runApp(app);
  TestSamplingPace tests;
  return QTest::qExec(&tests, argc, argv);
}
#include "test_sampling_pace.moc"
