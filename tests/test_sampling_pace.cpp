// How often the system service asks the graphics card, and how long it runs.
// Every nvidia-smi call is recorded by a stand-in, and the open app is a second
// process.

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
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
#include <QTimer>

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
// No timer runs. This only says how long a sample stays valid.
constexpr int kIdle = 15000;
// Reads do not report a sample that is older.
constexpr int kFresh = 1000;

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

// Stands in for polkitd.
class Authority : public QDBusVirtualObject {
public:
  bool allows = true;

  QString introspect(const QString &) const override { return {}; }

  bool handleMessage(const QDBusMessage &message,
                     const QDBusConnection &bus) override {
    if (message.member() != QStringLiteral("CheckAuthorization"))
      return false;
    QDBusArgument result;
    result.beginStructure();
    result << allows << false << StringMap{};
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

  explicit Service(bool adaptive = true, int unusedAfterMs = 30000)
      : gpu(nullptr, !adaptive) {
    if (adaptive)
      bus.enableAdaptiveSampling(unusedAfterMs);
    else
      gpu.setUpdateInterval(kGuarded);
  }
};

qint64 validForMs(const GpuMonitor &gpu) {
  return gpu.thermalSample().isValid()
             ? gpu.thermalSample().deadline.remainingTime()
             : 0;
}

// Only the methods of the newer interface take an argument here.
QDBusPendingReply<QString> ask(const QDBusConnection &client,
                               const QString &method,
                               const QVariantList &arguments = {}) {
  auto call = QDBusMessage::createMethodCall(
      RoControl::resolvedDBusServiceName(),
      QString::fromLatin1(RoControl::kDBusObjectPath),
      QString::fromLatin1(arguments.isEmpty()
                              ? RoControl::kDBusLegacyInterface
                              : RoControl::kDBusControlInterface),
      method);
  call.setArguments(arguments);
  return client.asyncCall(call, 4500);
}

QJsonObject object(const QDBusPendingReply<QString> &reply) {
  return QJsonDocument::fromJson(reply.value().toUtf8()).object();
}

// Like the open app: it reads the state once and then only listens.
int runApp(QCoreApplication &app) {
  RoControl::ControlClient client(
      &app, true, false, RoControl::ControlClient::ConnectionMode::Managed);
  QObject::connect(
      &client, &RoControl::ControlClient::requestCompleted, &app,
      [](const QString &method, const RoControl::ControlResult &result) {
        if (result.isOk())
          QTextStream(stdout) << method << Qt::endl;
      });
  FanController fan(nullptr, &client);
  PowerController power(nullptr, &client);
  return app.exec();
}

int runBridge(QCoreApplication &app) {
  RoControl::ControlClient client(&app, true);
  RoControlSessionBridge bridge(&client);
  auto *reads = bridge.findChild<QTimer *>();
  // A sample is valid for longer than that.
  if (!reads->isActive() || reads->interval() != kIdle)
    return 1;
  // The test cannot wait that long.
  reads->start(100);
  return app.exec();
}

} // namespace

class TestSamplingPace : public QObject {
  Q_OBJECT

  QTemporaryDir m_root;
  QProcess m_bus;
  Authority m_authority;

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
    QCOMPARE(service.gpu.running(), interval == kGuarded);
    QTest::qWait(400);
  }

  // Waits until the last sample is too old for an answer.
  static void outlastSample() { QTest::qWait(kFresh + 100); }

private slots:
  void initTestCase() {
    qDBusRegisterMetaType<StringMap>();
    QVERIFY(m_root.isValid());
    writeFile(
        path("bus.conf"),
        QStringLiteral("<busconfig><listen>unix:tmpdir=%1</listen>"
                       "<servicedir>%1</servicedir>"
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
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");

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
    [ -e slow ] && sleep 0.3
    echo "0, Test GPU, GPU-00000000-0000-0000-0000-000000000000, 0000:01:00.0, $(cat temperature), 10, 0, 100, 10, 10, 100, 100, 100, 3, 3, 8, 8, $((87 - $(cat temperature)))"
    if [ -e second-card ]; then
      echo "1, Other GPU, GPU-11111111-1111-1111-1111-111111111111, 0000:02:00.0, 48, 10, 0, 100, 10, 10, 100, 100, 100, 3, 3, 8, 8, 39"
    fi ;;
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
    m_authority.allows = true;
  }

  void cleanup() {
    QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    QFile::remove(path("second-card"));
    QFile::remove(path("slow"));
    QFile::remove(QSettings().fileName() + QStringLiteral(".gpu-selection"));
    if (QFile::exists(path("hwmon/hwmon0")))
      removeFan();
  }

  void cleanupTestCase() {
    m_bus.terminate();
    m_bus.waitForFinished();
  }

  // ─── No fan depends on the service ────────────────────────────────────────

  void readsAskTheCardOnlyForWhatTheyReport() {
    Service service;
    QVERIFY(!service.fan.needsFrequentTemperatures());
    settle(service, kIdle);
    // The start asks once.
    QCOMPARE(calls("temperature.gpu").size(), 1);
    writeFile(path("temperature"), QStringLiteral("71"));
    setProcess(QStringLiteral("second-app"));

    struct Read {
      QString method;
      QVariantList arguments;
      int samples;
      int processLists;
      int powerValues;
    };
    const QString any;
    const QList<Read> reads{
        {QStringLiteral("GetThermalStatus"), {}, 1, 0, 0},
        {QStringLiteral("GetGpuDevices"), {}, 1, 0, 0},
        {QStringLiteral("GetGpuProcesses"), {}, 1, 1, 0},
        {QStringLiteral("GetGpuHealth"), {}, 1, 1, 0},
        {QStringLiteral("GetFanStatus"), {any}, 1, 0, 0},
        {QStringLiteral("GetPowerStatus"), {any}, 1, 0, 1},
        {QStringLiteral("GetFanCapabilities"), {any}, 0, 0, 0},
        {QStringLiteral("GetAuditLog"), {10}, 0, 0, 0},
        {QStringLiteral("GetTelemetry"), {}, 1, 1, 1},
    };
    const auto client = connectClient();
    QHash<QString, QString> answers;
    for (const auto &read : reads) {
      outlastSample();
      QFile::remove(path("calls"));
      const auto reply = ask(client, read.method, read.arguments);
      QTRY_VERIFY(reply.isFinished());
      QVERIFY2(!reply.isError(), qPrintable(reply.error().message()));
      answers.insert(read.method, reply.value());
      const auto counts = QStringLiteral("%1: %2 %3 %4");
      QCOMPARE(counts.arg(read.method)
                   .arg(calls("temperature.gpu").size())
                   .arg(calls("--id=").size())
                   .arg(calls("power.min_limit").size()),
               counts.arg(read.method)
                   .arg(read.samples)
                   .arg(read.processLists)
                   .arg(read.powerValues));
    }
    const auto answer = [&answers](const char *method) {
      return QJsonDocument::fromJson(
                 answers.value(QString::fromLatin1(method)).toUtf8())
          .object();
    };
    QCOMPARE(answer("GetThermalStatus").value("gpuTemperatureC").toInt(), 71);
    QCOMPARE(answer("GetGpuHealth").value("temperatureC").toInt(), 71);
    QCOMPARE(answer("GetGpuHealth").value("processCount").toInt(), 1);
    QCOMPARE(answer("GetGpuProcesses")
                 .value("processes")
                 .toArray()
                 .first()
                 .toObject()
                 .value("name")
                 .toString(),
             QStringLiteral("second-app"));

    // The next reads are answered from these values.
    const auto before = calls();
    QList<QDBusPendingReply<QString>> replies;
    for (const auto &read : reads)
      replies.append(ask(client, read.method, read.arguments));
    for (const auto &reply : std::as_const(replies))
      QTRY_VERIFY(reply.isFinished());
    QCOMPARE(calls(), before);
  }

  void openAppDoesNotKeepTheCardBusy() {
    Service service(true, 300);
    QSignalSpy unused(&service.bus, &RoControlDBusService::unused);
    QProcess app;
    app.start(QCoreApplication::applicationFilePath(),
              {QStringLiteral("--app")});
    const auto stop = qScopeGuard([&] {
      app.kill();
      app.waitForFinished();
    });
    QByteArray answered;
    QTRY_VERIFY(
        (answered += app.readAllStandardOutput()).contains("GetPowerStatus") &&
        answered.contains("GetFanStatus"));
    settle(service, kIdle);
    const auto before = calls();

    // Longer than a read counts as recent and than the timer of the power
    // values.
    QTest::qWait(3600);
    QCOMPARE(calls(), before);
    QVERIFY(unused.isEmpty());

    // Even an app that crashes stops counting. The name is free then, so that
    // D-Bus starts a new service for the next call.
    app.kill();
    QVERIFY(app.waitForFinished());
    QTRY_COMPARE(unused.size(), 1);
    QVERIFY(!service.bus.isRegistered());
    QVERIFY(!connectClient()
                 .interface()
                 ->isServiceRegistered(RoControl::resolvedDBusServiceName())
                 .value());
    QCOMPARE(calls(), before);
  }

  // It may be started with the computer, before the driver of the fan.
  void serviceThatNobodyUsesEndsLater() {
    Service service(true, 300);
    QSignalSpy unused(&service.bus, &RoControlDBusService::unused);
    QTest::qWait(1000);
    QVERIFY(unused.isEmpty());
    QTRY_COMPARE(unused.size(), 1);
    QCOMPARE(calls("temperature.gpu").size(), 1);
  }

  void refusedCallerDoesNotKeepTheServiceRunning() {
    Service service(true, 300);
    QSignalSpy unused(&service.bus, &RoControlDBusService::unused);
    settle(service, kIdle);

    outlastSample();
    const auto before = calls();
    m_authority.allows = false;
    const auto refused =
        ask(connectClient(), QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY(refused.isFinished());
    QVERIFY(refused.isError());
    QTRY_COMPARE_WITH_TIMEOUT(unused.size(), 1, 1000);
    QCOMPARE(calls(), before);
  }

  void serviceStaysForAProfileOfAMissingFan() {
    Service service(true, 100);
    QSignalSpy unused(&service.bus, &RoControlDBusService::unused);
    service.fan.setFanMode(QStringLiteral("silent"));
    m_authority.allows = false;
    const auto refused =
        ask(connectClient(), QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY(refused.isFinished());
    QTest::qWait(500);
    QVERIFY(unused.isEmpty());
    QVERIFY(service.bus.isRegistered());

    service.fan.setFanMode(QStringLiteral("auto"));
    QTRY_COMPARE(unused.size(), 1);
  }

  void stuckDriverDoesNotBlockRequests() {
    Service service;
    settle(service, kIdle);
    outlastSample();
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
    // An old temperature must not look like the current one.
    QVERIFY(!object(thermal).value("gpuTemperatureValid").toBool(true));
  }

  // The bridge can start long after the unused service has ended.
  void sessionBridgeStartsTheService() {
    writeFile(
        path("start"),
        QStringLiteral("#!/bin/sh\ntouch '%1'\nexit 1\n").arg(path("started")));
    QVERIFY(QFile::setPermissions(path("start"), QFileDevice::ReadOwner |
                                                     QFileDevice::ExeOwner));
    writeFile(path("ro-control.service"),
              QStringLiteral("[D-BUS Service]\nName=%1\nExec=%2\n")
                  .arg(RoControl::resolvedDBusServiceName(), path("start")));
    QProcess bridge;
    const auto stop = qScopeGuard([&] {
      bridge.kill();
      bridge.waitForFinished();
      QFile::remove(path("ro-control.service"));
    });
    bridge.start(QCoreApplication::applicationFilePath(),
                 {QStringLiteral("--bridge")});
    QTRY_VERIFY(QFile::exists(path("started")));
    // It does not bring back a service that was stopped.
    QVERIFY(QFile::remove(path("started")));
    QTest::qWait(500);
    QVERIFY(!QFile::exists(path("started")));
  }

  void sessionBridgeStillGetsHeatAlerts() {
    Service service(true, 300);
    QSignalSpy unused(&service.bus, &RoControlDBusService::unused);
    QSignalSpy alerts(&service.guard, &HealthGuard::thermalAlertTriggered);
    QProcess bridge;
    bridge.start(QCoreApplication::applicationFilePath(),
                 {QStringLiteral("--bridge")});
    const auto stop = qScopeGuard([&] {
      bridge.kill();
      bridge.waitForFinished();
    });
    writeFile(path("temperature"), QStringLiteral("95"));
    QTRY_COMPARE(alerts.size(), 1);
    // A sample stays valid until the next read. A gap would raise the alert
    // again.
    QTest::qWait(2500);
    QCOMPARE(alerts.size(), 1);
    writeFile(path("temperature"), QStringLiteral("54"));
    QTRY_VERIFY(!service.guard.alertActive());

    // Another client that comes and goes does not end the service.
    {
      const auto read =
          ask(connectClient(), QStringLiteral("GetThermalStatus"));
      QTRY_VERIFY(read.isFinished());
    }
    QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    QTest::qWait(600);
    QVERIFY(unused.isEmpty());
    bridge.kill();
    QTRY_COMPARE(unused.size(), 1);
  }

  void sampleOfAnotherCardOrBeforeSleepIsNotReused() {
    writeFile(path("second-card"), QString());
    // A read must not be faster than the sample that it needs.
    writeFile(path("slow"), QString());
    Service service;
    const auto client = connectClient();
    const auto temperature = [&] {
      const auto reply = ask(client, QStringLiteral("GetThermalStatus"));
      [&] { QTRY_VERIFY(reply.isFinished()); }();
      return object(reply).value("gpuTemperatureC").toInt();
    };
    QCOMPARE(temperature(), 54);
    service.gpu.setSelectedGpuIndex(1);
    QCOMPARE(temperature(), 48);
    service.gpu.setSelectedGpuIndex(0);
    QCOMPARE(temperature(), 54);
    writeFile(path("temperature"), QStringLiteral("37"));
    service.gpu.handleSystemResume();
    QCOMPARE(temperature(), 37);
  }

  // The open app asks rarely while no page shows the values of the card.
  void newPaceStartsWithASample() {
    GpuMonitor gpu(nullptr, false);
    QVERIFY(gpu.running());
    QCOMPARE(gpu.updateInterval(), 1000);
    gpu.setUpdateInterval(kIdle);
    // Until the next sample, or HealthGuard would lose the temperature.
    QTRY_VERIFY(validForMs(gpu) > kIdle);

    writeFile(path("temperature"), QStringLiteral("71"));
    gpu.setUpdateInterval(1000);
    QTRY_COMPARE_WITH_TIMEOUT(gpu.temperatureC(), 71, 700);
  }

  // ─── A sleeping card ──────────────────────────────────────────────────────

  void sleepingCardIsNotWoken() {
    const auto status = path("0000:01:00.0/power/runtime_status");
    Service service;
    settle(service, kIdle);
    const auto client = connectClient();
    QSignalSpy devices(&service.gpu, &GpuMonitor::gpuDevicesChanged);

    writeFile(status, QStringLiteral("suspended"));
    outlastSample();
    const auto before = calls();
    // This one reports everything there is.
    const auto telemetry = ask(client, QStringLiteral("GetTelemetry"));
    const auto asleep = ask(client, QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY(telemetry.isFinished() && asleep.isFinished());
    QCOMPARE(calls(), before);
    QVERIFY(service.gpu.gpuAsleep());
    QVERIFY(!object(asleep).value("gpuTemperatureValid").toBool(true));
    QCOMPARE(object(asleep).value("gpuTemperatureStatus").toString(),
             QStringLiteral("The graphics card is asleep."));
    // It is still installed, so a pending change keeps its target.
    QVERIFY(devices.isEmpty());
    QVERIFY(!service.gpu.gpuUuidForIndex(0).isEmpty());

    writeFile(status, QStringLiteral("active"));
    outlastSample();
    const auto awake = ask(client, QStringLiteral("GetThermalStatus"));
    QTRY_VERIFY(awake.isFinished());
    QCOMPARE(object(awake).value("gpuTemperatureC").toInt(), 54);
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
      // The sample of nvidia-smi is too old after a while.
      if (round == 2)
        service.gpu.handleSystemResume();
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

  void limitOfTheCardIsAskedForUntilItIsKnown() {
    const auto hwmon = qgetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    const auto restore =
        qScopeGuard([&] { qputenv("RO_CONTROL_FAN_SYSFS_ROOT", hwmon); });
    writeFile(path("temperature"), QStringLiteral("0"));
    FakeNvidiaDriver driver;
    driver.set("card0/uuid", "GPU-00000000-0000-0000-0000-000000000000");
    driver.set("card0/temperature", 54);

    Service service;
    service.fan.setThermalThresholdC(100);
    settle(service, kIdle);
    QCOMPARE(service.fan.thermalThresholdC(), 100);

    writeFile(path("temperature"), QStringLiteral("54"));
    // Forgets when the card was last asked, which saves the test the wait.
    service.gpu.handleSystemResume();
    QTRY_COMPARE(service.fan.thermalThresholdC(), 87);

    const auto before = calls();
    service.gpu.handleSystemResume();
    QTest::qWait(600);
    QCOMPARE(calls(), before);
    QCOMPARE(service.fan.thermalThresholdC(), 87);
  }

  void serviceStaysForAFan() {
    addFan();
    Service service(true, 100);
    QSignalSpy unused(&service.bus, &RoControlDBusService::unused);
    {
      const auto thermal =
          ask(connectClient(), QStringLiteral("GetThermalStatus"));
      QTRY_VERIFY(thermal.isFinished());
      QVERIFY(!thermal.isError());
    }
    QDBusConnection::disconnectFromBus(QStringLiteral("client"));
    QTest::qWait(500);
    QVERIFY(unused.isEmpty());
    QCOMPARE(service.gpu.updateInterval(), kGuarded);
    QVERIFY(service.gpu.running());

    removeFan();
    service.fan.runHardwareSetup();
    QTRY_COMPARE(unused.size(), 1);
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
  if (app.arguments().value(1) == QStringLiteral("--bridge"))
    return runBridge(app);
  TestSamplingPace tests;
  return QTest::qExec(&tests, argc, argv);
}
#include "test_sampling_pace.moc"
