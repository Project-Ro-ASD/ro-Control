#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QXmlStreamReader>
#ifdef Q_OS_LINUX
#include <cerrno>
#include <sys/inotify.h>
#include <unistd.h>
#endif

#include "fakenvidiadriver.h"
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

QVariant ipcCall(const QString &interface, const QString &method,
                 const QVariantList &arguments, bool session = false,
                 QString *clientSender = nullptr, QString *errorName = nullptr,
                 QString *errorMessage = nullptr) {
  QByteArray request;
  QDataStream output(&request, QIODevice::WriteOnly);
  output << interface << method << arguments;
  QProcess child;
  QEventLoop loop;
  QTimer watchdog;
  watchdog.setSingleShot(true);
  QObject::connect(&child, &QProcess::finished, &loop, &QEventLoop::quit);
  QObject::connect(&child, &QProcess::errorOccurred, &loop, &QEventLoop::quit);
  QObject::connect(&watchdog, &QTimer::timeout, &loop, &QEventLoop::quit);
  child.start(QCoreApplication::applicationFilePath(),
              {QStringLiteral("--ipc-client"),
               QString::fromLatin1(request.toBase64()),
               session ? QStringLiteral("session") : QStringLiteral("system")});
  watchdog.start(5000);
  loop.exec();
  if (child.state() != QProcess::NotRunning) {
    child.kill();
    child.waitForFinished();
  }
  if (child.exitStatus() != QProcess::NormalExit || child.exitCode() != 0) {
    qWarning() << method << child.errorString() << child.readAllStandardError();
    return {};
  }
  QDataStream reply(child.readAllStandardOutput());
  bool isError = false;
  QVariant value;
  QString sender;
  QString errName;
  QString errMsg;
  reply >> isError >> value >> sender >> errName >> errMsg;
  if (clientSender) {
    *clientSender = sender;
  }
  if (errorName) {
    *errorName = errName;
  }
  if (errorMessage) {
    *errorMessage = errMsg;
  }
  if (isError) {
    if (!errorName) {
      qWarning() << method << errName << errMsg;
    }
    return {};
  }
  return value;
}

RoControl::ControlResult controlCall(const QString &method,
                                     const QVariantList &arguments = {},
                                     bool session = false) {
  return RoControl::ControlResult::fromJsonString(
      ipcCall(QString::fromLatin1(RoControl::kDBusControlInterface), method,
              arguments, session)
          .toString());
}

int runIpcClient(const QStringList &args) {
  QDataStream request(QByteArray::fromBase64(args.at(2).toLatin1()));
  QString interface;
  QString method;
  QVariantList values;
  request >> interface >> method >> values;
  auto call = QDBusMessage::createMethodCall(
      RoControl::resolvedDBusServiceName(),
      QString::fromLatin1(RoControl::kDBusObjectPath), interface, method);
  call.setArguments(values);
  const auto bus = args.at(3) == QStringLiteral("session")
                       ? QDBusConnection::sessionBus()
                       : QDBusConnection::systemBus();
  const auto result = bus.call(call, QDBus::Block, 4000);
  QFile stdoutFile;
  if (!stdoutFile.open(stdout, QIODevice::WriteOnly)) {
    return 1;
  }
  QDataStream reply(&stdoutFile);
  if (result.type() == QDBusMessage::ErrorMessage) {
    reply << true << QVariant() << bus.baseService() << result.errorName()
          << result.errorMessage();
    return 0;
  }
  if (result.type() != QDBusMessage::ReplyMessage ||
      result.arguments().size() != 1) {
    qWarning() << result.errorName() << result.errorMessage();
    return 1;
  }
  reply << false << result.arguments().first() << bus.baseService() << QString()
        << QString();
  return 0;
}

void stopChild(QProcess &process) {
  if (process.state() != QProcess::NotRunning) {
    process.terminate();
    if (!process.waitForFinished(1000)) {
      process.kill();
      process.waitForFinished();
    }
  }
}

QJsonObject auditObject(const QSignalSpy &audit) {
  return QJsonDocument::fromJson(audit.last().first().toString().toUtf8())
      .object();
}

class TestPowerProfiles : public QDBusVirtualObject {
public:
  QString introspect(const QString &) const override { return {}; }

  bool handleMessage(const QDBusMessage &message,
                     const QDBusConnection &bus) override {
    if (message.interface() != "org.freedesktop.DBus.Properties")
      return false;
    if (message.member() == "GetAll") {
      using Profiles = QList<QVariantMap>;
      qDBusRegisterMetaType<Profiles>();
      const Profiles profiles{{{"Profile", "balanced"}},
                              {{"Profile", "power-saver"}}};
      const QVariantMap properties{{"ActiveProfile", m_active},
                                   {"Profiles", QVariant::fromValue(profiles)}};
      return bus.send(message.createReply(QVariant::fromValue(properties)));
    }
    if (message.member() != "Set" || message.arguments().size() != 3)
      return false;
    const auto value = message.arguments().at(2).value<QDBusVariant>();
    QTimer::singleShot(900, this, [this, bus, message, value] {
      m_active = value.variant().toString();
      bus.send(message.createReply());
    });
    return true;
  }

private:
  QString m_active = QStringLiteral("balanced");
};

class TestAuthority : public QDBusVirtualObject {
public:
  explicit TestAuthority(QString mode) : m_mode(std::move(mode)) {}

  QString introspect(const QString &) const override { return {}; }

  bool handleMessage(const QDBusMessage &message,
                     const QDBusConnection &bus) override {
    if (message.member() == QStringLiteral("CancelCheckAuthorization")) {
      writeFile(qEnvironmentVariable("RO_CONTROL_TEST_AUTH_CANCEL"),
                message.arguments().first().toString());
      return bus.send(message.createReply());
    }
    if (message.interface() !=
            QStringLiteral("org.freedesktop.PolicyKit1.Authority") ||
        message.member() != QStringLiteral("CheckAuthorization") ||
        message.signature() != QStringLiteral("(sa{sv})sa{ss}us")) {
      return false;
    }

    const auto subject = message.arguments().first().value<QDBusArgument>();
    QString kind;
    QVariantMap attributes;
    subject.beginStructure();
    subject >> kind >> attributes;
    subject.endStructure();
    if (kind != QStringLiteral("system-bus-name") ||
        !bus.interface()
             ->serviceUid(attributes.value("name").toString())
             .isValid()) {
      return false;
    }

    const auto action = message.arguments().at(1).toString();
    const auto sender = attributes.value("name").toString();
    auto mode = m_mode;
    int delay = 0;
    if (mode == QStringLiteral("fixture")) {
      const auto fields =
          readFile(qEnvironmentVariable("RO_CONTROL_TEST_AUTH_MODE"))
              .split(QLatin1Char(' '));
      mode = fields.value(0);
      delay = fields.value(1).toInt();
      writeFile(qEnvironmentVariable("RO_CONTROL_TEST_AUTH_LOG"),
                sender + QLatin1Char(' ') + action);
      if (qEnvironmentVariableIsSet("RO_CONTROL_TEST_AUTH_FLAGS")) {
        writeFile(qEnvironmentVariable("RO_CONTROL_TEST_AUTH_FLAGS"),
                  QString::number(message.arguments().at(3).toUInt()));
      }
      if (mode == QStringLiteral("replace")) {
        writeFile(qEnvironmentVariable("RO_CONTROL_TEST_GPU_LIST"),
                  QStringLiteral(
                      "0, Test Zero, GPU-00000000-0000-0000-0000-000000000000, "
                      "0000:01:00.0\n"
                      "1, Replaced, GPU-00000000-0000-0000-0000-000000000002, "
                      "0000:02:00.0"));
        mode = QStringLiteral("allow");
      }
      if (mode == QStringLiteral("deny-writes") ||
          mode == QStringLiteral("dismiss-writes")) {
        mode = action == QString::fromLatin1(RoControl::kPolkitActionReadStatus)
                   ? QStringLiteral("allow")
               : mode == QStringLiteral("dismiss-writes")
                   ? QStringLiteral("dismissed")
                   : QStringLiteral("deny");
      }
      if (mode == QStringLiteral("read-only")) {
        mode = action == QString::fromLatin1(RoControl::kPolkitActionReadStatus)
                   ? QStringLiteral("allow")
                   : QStringLiteral("deny");
      }
    }
    auto send = [mode, bus, message] {
      QVariantList values;
      if (mode == QStringLiteral("invalid")) {
        values.append(true);
      } else if (mode != QStringLiteral("empty")) {
        QDBusArgument result;
        QMap<QString, QString> details;
        if (mode == QStringLiteral("dismissed")) {
          details.insert(QStringLiteral("polkit.dismissed"),
                         QStringLiteral("true"));
        }
        result.beginStructure();
        result << (mode == QStringLiteral("allow") ||
                   mode == QStringLiteral("challenge") || !details.isEmpty())
               << (mode == QStringLiteral("challenge")) << details;
        result.endStructure();
        values.append(QVariant::fromValue(result));
      }
      bus.send(message.createReply(values));
    };
    message.setDelayedReply(true);
    QTimer::singleShot(delay, this, send);
    return true;
  }

private:
  QString m_mode;
};

} // namespace

class AuditSignalListener : public QObject {
  Q_OBJECT
public:
  int count = 0;
public slots:
  void onAudit(const QString &) { ++count; }
};

class TestDBusService : public QObject {
  Q_OBJECT

  QTemporaryDir m_environment;
  QProcess m_systemBus;
  QProcess m_sessionBus;

  void writeGpuInventory() {
    writeFile(m_environment.filePath("gpu-devices"),
              QStringLiteral(
                  "0, Test Zero, GPU-00000000-0000-0000-0000-000000000000, "
                  "0000:01:00.0\n"
                  "1, Test One, GPU-00000000-0000-0000-0000-000000000001, "
                  "0000:02:00.0"));
  }

  void startAuthority(QProcess &authority, const QString &mode) {
    writeFile(m_environment.filePath("authority-mode"), mode);
    authority.start(QCoreApplication::applicationFilePath(),
                    {QStringLiteral("--authority"), QStringLiteral("fixture")});
    QVERIFY(authority.waitForStarted());
    QVERIFY(authority.waitForReadyRead());
    QCOMPARE(authority.readLine().trimmed(), QByteArray("ready"));
  }

  // Sampling events relative to the test clock, for gap budget failures.
  static QByteArray samplingTimelineReport(const GpuMonitor &gpu,
                                           const QElapsedTimer &clock) {
    const auto base = clock.msecsSinceReference();
    QStringList lines;
    for (const auto &entry : gpu.samplingTimeline()) {
      const auto event = entry.toMap();
      auto line = QStringLiteral("%1 ms %2 gen=%3")
                      .arg(event.value("monotonicMs").toLongLong() - base)
                      .arg(event.value("event").toString())
                      .arg(event.value("generation").toULongLong());
      if (event.contains("value"))
        line +=
            QStringLiteral(" value=%1").arg(event.value("value").toLongLong());
      lines.append(line);
    }
    const auto diagnostics = gpu.samplingDiagnostics();
    lines.append(QStringLiteral("deferredTicks=%1 discardedSamples=%2")
                     .arg(diagnostics.value("deferredTicks").toULongLong())
                     .arg(diagnostics.value("discardedSamples").toULongLong()));
    return lines.join(u'\n').toUtf8();
  }

  QDBusMessage selectCall(int index) {
    auto call = QDBusMessage::createMethodCall(
        RoControl::resolvedDBusServiceName(),
        QString::fromLatin1(RoControl::kDBusObjectPath),
        QString::fromLatin1(RoControl::kDBusLegacyInterface),
        QStringLiteral("SelectGpu"));
    call << index;
    return call;
  }

  QByteArray startBus(QProcess &process) {
    process.start(QStringLiteral("dbus-daemon"),
                  {QStringLiteral("--nofork"),
                   QStringLiteral("--print-address=1"),
                   QStringLiteral("--config-file=") +
                       m_environment.filePath("bus.conf")});
    if (!process.waitForStarted() || !process.waitForReadyRead()) {
      qWarning() << process.errorString() << process.readAllStandardError();
      return {};
    }
    return process.readLine().trimmed();
  }

private slots:
  void initTestCase() {
    QVERIFY(m_environment.isValid());
    QVERIFY(QDir().mkpath(m_environment.filePath("hwmon")));
    writeFile(
        m_environment.filePath("bus.conf"),
        QStringLiteral("<busconfig><listen>unix:tmpdir=%1</listen>"
                       "<policy context='default'><allow send_destination='*'/>"
                       "<allow receive_sender='*'/><allow own='*'/>"
                       "</policy></busconfig>")
            .arg(m_environment.path()));
    const auto systemAddress = startBus(m_systemBus);
    QVERIFY(!systemAddress.isEmpty());
    const auto sessionAddress = startBus(m_sessionBus);
    QVERIFY(!sessionAddress.isEmpty());
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", systemAddress);
    qputenv("DBUS_SESSION_BUS_ADDRESS", sessionAddress);
    writeGpuInventory();
    qputenv("RO_CONTROL_TEST_AUTH_MODE",
            m_environment.filePath("authority-mode").toUtf8());
    qputenv("RO_CONTROL_TEST_AUTH_LOG",
            m_environment.filePath("authority-log").toUtf8());
    qputenv("RO_CONTROL_TEST_AUTH_FLAGS",
            m_environment.filePath("authority-flags").toUtf8());
    qputenv("RO_CONTROL_TEST_AUTH_CANCEL",
            m_environment.filePath("authority-cancel").toUtf8());
    qputenv("RO_CONTROL_TEST_GPU_DELAY",
            m_environment.filePath("gpu-delay").toUtf8());
    qputenv("RO_CONTROL_TEST_GPU_TEMP",
            m_environment.filePath("gpu-temp").toUtf8());
    qputenv("RO_CONTROL_TEST_TELEMETRY_DELAY",
            m_environment.filePath("telemetry-delay").toUtf8());
    const auto gpuCommand = m_environment.filePath("nvidia-smi");
    writeFile(gpuCommand, QStringLiteral(R"SH(#!/bin/sh
case "$1" in
  --query-gpu=index,name,uuid,pci.bus_id)
    echo probe >> "$RO_CONTROL_TEST_GPU_LOG"
    if [ -f "$RO_CONTROL_TEST_GPU_DELAY" ]; then sleep "$(cat "$RO_CONTROL_TEST_GPU_DELAY")"; fi
    exec cat "$RO_CONTROL_TEST_GPU_LIST" ;;
  --query-gpu=index,name,uuid,pci.bus_id,temperature.gpu,*)
    rows=$(cat "$RO_CONTROL_TEST_GPU_LIST")
    t=54
    if [ -f "$RO_CONTROL_TEST_GPU_TEMP" ]; then t=$(cat "$RO_CONTROL_TEST_GPU_TEMP"); fi
    if [ -f "$RO_CONTROL_TEST_TELEMETRY_DELAY" ]; then
      delay=$(cat "$RO_CONTROL_TEST_TELEMETRY_DELAY")
      echo captured >> "$RO_CONTROL_TEST_GPU_LOG"
      sleep "$delay"
    fi
    printf '%s\n' "$rows" | while IFS= read -r row; do
      row_temp=$t
      case "$row" in 1,*) if [ -f "${RO_CONTROL_TEST_GPU_TEMP}.secondary" ]; then
        row_temp=$(cat "${RO_CONTROL_TEST_GPU_TEMP}.secondary")
      fi ;; esac
      printf '%s, %s, 10, 0, 100, 10, 10, 100, 100, 100, 3, 3, 8, 8, 87\n' "$row" "$row_temp"
    done ;;
  *) exit 1 ;;
esac
)SH"));
    QVERIFY(QFile::setPermissions(gpuCommand, QFileDevice::ReadOwner |
                                                  QFileDevice::WriteOwner |
                                                  QFileDevice::ExeOwner));
    qputenv("RO_CONTROL_COMMAND_NVIDIA_SMI", gpuCommand.toUtf8());
    qputenv("RO_CONTROL_TEST_GPU_LIST",
            m_environment.filePath("gpu-devices").toUtf8());
    qputenv("RO_CONTROL_TEST_GPU_LOG",
            m_environment.filePath("gpu-probes").toUtf8());
    qputenv("PATH", m_environment.path().toUtf8() + ':' + qgetenv("PATH"));
    qputenv("RO_CONTROL_FAN_SYSFS_ROOT",
            m_environment.filePath("hwmon").toUtf8());
    qputenv("RO_CONTROL_POLICY_FILE",
            m_environment.filePath("policy.conf").toUtf8());
    qputenv("RO_CONTROL_MOCK_POWER_CONTROL", "1");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                       m_environment.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope,
                       m_environment.path());
    QCoreApplication::setOrganizationName(QStringLiteral("ro-control-test"));
  }

  void init() {
    // The 30 s production deadline scenario runs as its own CTest entry so its
    // deliberate wait does not consume the other scenarios' 60 s budget.
    static const auto group =
        qEnvironmentVariable("RO_CONTROL_DBUS_TEST_GROUP");
    const bool deadline =
        qstrcmp(QTest::currentTestFunction(), "testGpuSelectionLifecycle") == 0;
    if (group == QStringLiteral("deadline") && !deadline)
      QSKIP("Runs in the main D-Bus service group.");
    if (group == QStringLiteral("main") && deadline)
      QSKIP("Runs in the deadline D-Bus service group.");
  }

  void cleanupTestCase() {
    for (auto *process : {&m_sessionBus, &m_systemBus}) {
      if (process->state() != QProcess::NotRunning) {
        process->terminate();
        process->waitForFinished();
      }
    }
  }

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

    QVERIFY(!adaptor.SelectGpu(0));
    QVERIFY(!adaptor.SetFanMode(QStringLiteral("silent")));
    QCOMPARE(adaptor.GetFanModes().size(), 6);
  }

  void testNvidiaCardLimitsAreExplained() {
    FakeNvidiaDriver driver;
    driver.set("card0/temperature", 55);
    // The other tests use fans in sysfs and a card that accepts everything.
    qunsetenv("RO_CONTROL_FAN_SYSFS_ROOT");
    qunsetenv("RO_CONTROL_MOCK_POWER_CONTROL");
    const auto restoreEnvironment = qScopeGuard([this] {
      qputenv("RO_CONTROL_FAN_SYSFS_ROOT",
              m_environment.filePath("hwmon").toUtf8());
      qputenv("RO_CONTROL_MOCK_POWER_CONTROL", "1");
    });

    FanController fan;
    // Like a laptop card that sleeps while the service starts.
    driver.set("errors/nvmlDeviceGetClockOffsets", 999);
    PowerController power;
    QVERIFY(!power.clockOffsetSupported());
    driver.set("errors/nvmlDeviceGetClockOffsets", 0);
    RoControlDBusService service(this, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, &fan, &power, nullptr, true);
    QVERIFY2(service.isRegistered(), qPrintable(service.lastError()));
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow"));

    const auto tooSlow =
        controlCall(QStringLiteral("SetFanSpeed"), {QString(), 29});
    QCOMPARE(tooSlow.code, RoControl::ControlResultCode::InvalidArgument);
    QVERIFY(tooSlow.message.contains(QStringLiteral("30%")));
    QCOMPARE(driver.get("writes"), 0);
    QVERIFY(controlCall(QStringLiteral("SetFanSpeed"), {QString(), 30}).isOk());
    QCOMPARE(driver.get("card0/speed0"), 30);

    const auto tooFast =
        controlCall(QStringLiteral("SetClockOffsets"), {QString(), 301, 0});
    QCOMPARE(tooFast.code, RoControl::ControlResultCode::InvalidArgument);
    QVERIFY(tooFast.message.contains(QStringLiteral("-300 to 300")));
    QVERIFY(
        controlCall(QStringLiteral("SetClockOffsets"), {QString(), 300, 2500})
            .isOk());
    QCOMPARE(driver.get("card0/coreOffset"), 300);
    QCOMPARE(driver.get("card0/memoryOffset"), 2500);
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

    auto cleanupEnv = qScopeGuard([this]() {
      qputenv("RO_CONTROL_FAN_SYSFS_ROOT",
              m_environment.filePath("hwmon").toUtf8());
      qputenv("RO_CONTROL_POLICY_FILE",
              m_environment.filePath("policy.conf").toUtf8());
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
                                 nullptr, &fan, &power, &guard, true);
    QVERIFY2(service.isRegistered(), qPrintable(service.lastError()));

    // 1. Authorization scope separation: allow read, deny write.
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("read-only"));

    const auto statusOk =
        controlCall(QStringLiteral("GetFanStatus"), {QString()});
    QVERIFY(statusOk.isOk());
    QCOMPARE(statusOk.deviceId, QStringLiteral("hwmon:amdgpu:pwm1"));

    const auto deniedRes =
        controlCall(QStringLiteral("SetFanMode"),
                    {QString(), QStringLiteral("performance")});
    QCOMPARE(deniedRes.code, RoControl::ControlResultCode::Unauthorized);
    // Hardware must remain untouched on unauthorized request.
    QCOMPARE(readFile(hwmon0 + QStringLiteral("/pwm1_enable")),
             QStringLiteral("2"));

    fan.updateTemperature(54);

    // 2. Allow all actions and test validation & hwmon write + readback.
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("allow"));

    QCOMPARE(controlCall(QStringLiteral("SetFanMode"),
                         {QString(), QStringLiteral("turbo")})
                 .code,
             RoControl::ControlResultCode::InvalidArgument);
    QCOMPARE(controlCall(
                 QStringLiteral("SetFanMode"),
                 {QStringLiteral("nonexistent_dev"), QStringLiteral("silent")})
                 .code,
             RoControl::ControlResultCode::InvalidTarget);
    QCOMPARE(controlCall(QStringLiteral("SetFanSpeed"), {QString(), 150}).code,
             RoControl::ControlResultCode::InvalidArgument);

    RoControl::ControlClient guiClient(nullptr, true);
    QVERIFY(guiClient.isServiceAvailable());
    QSignalSpy fanState(&guiClient, &RoControl::ControlClient::fanStateChanged);
    const auto setModeOk = controlCall(
        QStringLiteral("SetFanMode"),
        {QStringLiteral("hwmon:amdgpu:pwm1"), QStringLiteral("performance")});
    QVERIFY(setModeOk.isOk());
    QCOMPARE(setModeOk.appliedValue, QStringLiteral("performance"));
    QTRY_VERIFY(!fanState.isEmpty());
    QCOMPARE(fanState.last().first().toString(), fan.primaryDeviceId());
    QCOMPARE(readFile(hwmon0 + QStringLiteral("/pwm1_enable")),
             QStringLiteral("1"));

    const auto setSpeedOk =
        controlCall(QStringLiteral("SetFanSpeed"), {QString(), 80});
    QVERIFY(setSpeedOk.isOk());
    QCOMPARE(readFile(hwmon0 + QStringLiteral("/pwm1")), QStringLiteral("204"));

    // 3. Readback mismatch reporting (both requested and applied returned).
    qputenv("RO_CONTROL_MOCK_FAN_READBACK_MISMATCH", QByteArrayLiteral("auto"));
    const auto mismatchRes = controlCall(QStringLiteral("SetFanMode"),
                                         {QString(), QStringLiteral("silent")});
    QVERIFY(mismatchRes.isOk());
    QCOMPARE(mismatchRes.requestedValue, QStringLiteral("silent"));
    QCOMPARE(mismatchRes.appliedValue, QStringLiteral("auto"));
    qunsetenv("RO_CONTROL_MOCK_FAN_READBACK_MISMATCH");

    // 4. Thermal safety override blocks mode/speed changes until recovery.
    fan.updateTemperature(90);
    QVERIFY(fan.safetyOverrideActive());
    const auto blockedMode = controlCall(QStringLiteral("SetFanMode"),
                                         {QString(), QStringLiteral("silent")});
    QCOMPARE(blockedMode.code,
             RoControl::ControlResultCode::ThermalOverrideActive);
    const auto blockedSpeed =
        controlCall(QStringLiteral("SetFanSpeed"), {QString(), 30});
    QCOMPARE(blockedSpeed.code,
             RoControl::ControlResultCode::ThermalOverrideActive);

    // Recovery below thermalThresholdC - 5 clears override.
    fan.updateTemperature(75);
    QVERIFY(!fan.safetyOverrideActive());
    QVERIFY(controlCall(QStringLiteral("SetFanMode"),
                        {QString(), QStringLiteral("balanced")})
                .isOk());

    // 5. Transient hardware error vs unsupported capability.
    const auto previousPolicy =
        readFile(qEnvironmentVariable("RO_CONTROL_POLICY_FILE"));
    qputenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR", QByteArrayLiteral("1"));
    const auto providerErr = controlCall(QStringLiteral("SetFanMode"),
                                         {QString(), QStringLiteral("silent")});
    QCOMPARE(providerErr.code, RoControl::ControlResultCode::ProviderError);
    QCOMPARE(controlCall(QStringLiteral("SetFanSpeed"), {QString(), 44}).code,
             RoControl::ControlResultCode::ProviderError);
    qunsetenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR");
    QCOMPARE(fan.fanMode(), QStringLiteral("balanced"));
    QCOMPARE(fan.manualFanSpeedPercent(), 80);
    QCOMPARE(readFile(qEnvironmentVariable("RO_CONTROL_POLICY_FILE")),
             previousPolicy);

    // 6. Power operations + audit log check.
    QVERIFY(controlCall(QStringLiteral("SetPowerLimit"), {QString(), 180.0})
                .isOk());
    QVERIFY(controlCall(QStringLiteral("SetPowerPreset"),
                        {QString(), QStringLiteral("eco")})
                .isOk());
    QVERIFY(controlCall(QStringLiteral("SetPersistenceMode"), {QString(), true})
                .isOk());

    const auto auditRes = controlCall(QStringLiteral("GetAuditLog"), {20});
    QVERIFY(auditRes.isOk());
    const QJsonArray entries =
        auditRes.data.value(QStringLiteral("entries")).toArray();
    QVERIFY(entries.size() >= 6);
    QVERIFY(entries.first().toObject().contains(QStringLiteral("timestamp")));
    QVERIFY(entries.first().toObject().contains(QStringLiteral("action")));
    QVERIFY(entries.first().toObject().contains(QStringLiteral("target")));
    QVERIFY(entries.first().toObject().contains(QStringLiteral("code")));
  }

  void testUniqueCallerNameValidation() {
    QVERIFY(RoControl::DBusCaller::isUniqueBusName(QStringLiteral(":1.42")));
    for (const auto &invalid :
         {QString(), QStringLiteral(":"), QStringLiteral(":1"),
          QStringLiteral(":1..2"), QStringLiteral(":1.2\n"),
          QStringLiteral("org.example.Caller"),
          QStringLiteral(":1.") + QString(253, QLatin1Char('1'))}) {
      QVERIFY(!RoControl::DBusCaller::isUniqueBusName(invalid));
    }
  }

  void testMutationDenialsAcrossInterfaces() {
    const auto hwmon = m_environment.filePath("hwmon/hwmon0");
    QVERIFY(QDir().mkpath(hwmon));
    writeFile(hwmon + "/name", QStringLiteral("amdgpu"));
    writeFile(hwmon + "/pwm1", QStringLiteral("128"));
    writeFile(hwmon + "/pwm1_enable", QStringLiteral("2"));
    const auto removeHwmon =
        qScopeGuard([&] { QDir(hwmon).removeRecursively(); });

    FanController fan;
    fan.stop();
    PowerController power;
    GpuMonitor gpu;
    gpu.stop();
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, &fan, &power, nullptr, true);
    QVERIFY(service.isRegistered());
    QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("deny"));

    QProcess bridge;
    bridge.start(QCoreApplication::applicationFilePath(),
                 {QStringLiteral("--bridge")});
    QTRY_VERIFY(bridge.canReadLine());
    const QString bridgeSender = QString::fromUtf8(bridge.readLine()).trimmed();
    QVERIFY(bridgeSender.startsWith(':'));
    const auto stopBridge = qScopeGuard([&] { stopChild(bridge); });

    const QString device;
    struct Mutation {
      const char *name;
      QVariantList args;
      const char *action = RoControl::kPolkitActionManageFan;
    };
    const QList<Mutation> control{
        {"SetFanMode", {device, QStringLiteral("silent")}},
        {"SetFanSpeed", {device, 90}},
        {"SetFanCurve", {device, QStringLiteral("[]")}},
        {"ApplyFanCurvePreset", {device, QStringLiteral("stealth")}},
        {"ResetFanCurve", {device}},
        {"SetFanSmoothing", {device, true, 25, 10, 3}},
        {"SetThermalThreshold", {device, 85}},
        {"ResetFanToAuto", {device}},
        {"SetPowerLimit", {device, 180.0}, RoControl::kPolkitActionManagePower},
        {"SetPowerPreset",
         {device, QStringLiteral("eco")},
         RoControl::kPolkitActionManagePower},
        {"SetPersistenceMode",
         {device, true},
         RoControl::kPolkitActionManagePower},
        {"SetClockOffsets",
         {device, 10, 10},
         RoControl::kPolkitActionManagePower},
    };
    const QList<Mutation> legacy{
        {"SetFanMode", {QStringLiteral("silent")}},
        {"CycleFanMode", {}},
        {"ApplyFanCurvePreset", {QStringLiteral("stealth")}},
        {"SetFanSpeed", {90}},
        {"SetFanSmoothing", {true, 25, 10, 3}},
        {"SetPowerLimit", {180.0}, RoControl::kPolkitActionManagePower},
        {"SetPersistenceMode", {true}, RoControl::kPolkitActionManagePower},
        {"SetClockOffsets", {10, 10}, RoControl::kPolkitActionManagePower},
        {"SelectGpu", {1}},
    };
    const auto fanBefore = fan.toStateJson();
    const auto powerBefore = power.toStateJson();
    const auto policyBefore = readFile(m_environment.filePath("policy.conf"));
    const auto selectionBefore = gpu.selectedGpuIndex();
    const auto settingBefore =
        QSettings().value(QStringLiteral("gpu/selectedIndex"));
    const auto probeBefore = readFile(m_environment.filePath("gpu-probes"));
#ifdef Q_OS_LINUX
    const int writes = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    QVERIFY(writes >= 0);
    const auto closeWrites = qScopeGuard([&] { close(writes); });
    for (const auto &name :
         {QStringLiteral("/pwm1"), QStringLiteral("/pwm1_enable")}) {
      QVERIFY(inotify_add_watch(writes,
                                QFile::encodeName(hwmon + name).constData(),
                                IN_MODIFY | IN_CLOSE_WRITE) >= 0);
    }
#endif
    const auto pwmBefore = readFile(hwmon + "/pwm1");
    const auto pwmModeBefore = readFile(hwmon + "/pwm1_enable");
    QSet<QString> externalSenders;
    int mutationCalls = 0;
    for (const bool cancel : {false, true}) {
      writeFile(m_environment.filePath("authority-mode"),
                cancel ? QStringLiteral("dismiss-writes")
                       : QStringLiteral("deny-writes"));
      for (int route = 0; route < 3; ++route) {
        const auto &methods = route == 0 ? control : legacy;
        for (const auto &method : methods) {
          const QString name = QString::fromLatin1(method.name);
          if (route == 2 && name == QStringLiteral("SelectGpu")) {
            continue;
          }
          ++mutationCalls;
          audit.clear();
          QFile::remove(m_environment.filePath("authority-log"));
          QString clientSender;
          QString errName;
          QString errMessage;
          const auto reply = ipcCall(
              QString::fromLatin1(route == 0 ? RoControl::kDBusControlInterface
                                             : RoControl::kDBusLegacyInterface),
              name, method.args, route == 2, &clientSender, &errName,
              &errMessage);
          if (route == 2) {
            // Session bridge must reject all privileged state-mutating calls
            // locally with AccessDenied, without forwarding to the system bus
            // or invoking Polkit under the bridge's identity.
            QVERIFY(!reply.isValid());
            QCOMPARE(errName,
                     QStringLiteral("org.freedesktop.DBus.Error.AccessDenied"));
            QVERIFY(errMessage.contains(QStringLiteral("Control1")));
            QVERIFY(
                readFile(m_environment.filePath("authority-log")).isEmpty());
            QCOMPARE(audit.size(), 0);
          } else {
            QVERIFY2(reply.isValid(), method.name);
            if (route == 0) {
              const auto result =
                  RoControl::ControlResult::fromJsonString(reply.toString());
              QCOMPARE(result.code, RoControl::ControlResultCode::Unauthorized);
              QVERIFY(result.message.contains(
                  cancel ? QStringLiteral("canceled")
                         : QStringLiteral("Not authorized")));
            } else if (name == QStringLiteral("CycleFanMode")) {
              QCOMPARE(reply.toString(), fan.fanMode());
            } else {
              QCOMPARE(reply.metaType(), QMetaType::fromType<bool>());
              QVERIFY(!reply.toBool());
            }
            const auto checked =
                readFile(m_environment.filePath("authority-log"))
                    .split(QLatin1Char(' '));
            QCOMPARE(checked.size(), 2);
            const auto checkedSender = checked.first();
            QCOMPARE(checked.last(), QString::fromLatin1(method.action));
            QCOMPARE(audit.size(), 1);
            const auto event = auditObject(audit);
            QCOMPARE(event.value("caller").toString(), checkedSender);
            QCOMPARE(event.value("code").toString(),
                     QStringLiteral("unauthorized"));
            QCOMPARE(checkedSender, clientSender);
            QVERIFY(!externalSenders.contains(checkedSender));
            externalSenders.insert(checkedSender);
          }
          QCOMPARE(fan.toStateJson(), fanBefore);
          QCOMPARE(power.toStateJson(), powerBefore);
          QCOMPARE(readFile(m_environment.filePath("policy.conf")),
                   policyBefore);
          QCOMPARE(gpu.selectedGpuIndex(), selectionBefore);
          QCOMPARE(QSettings().value(QStringLiteral("gpu/selectedIndex")),
                   settingBefore);
          QCOMPARE(readFile(m_environment.filePath("gpu-probes")), probeBefore);
          QCOMPARE(readFile(hwmon + "/pwm1"), pwmBefore);
          QCOMPARE(readFile(hwmon + "/pwm1_enable"), pwmModeBefore);
#ifdef Q_OS_LINUX
          char eventBuffer[4096];
          QCOMPARE(read(writes, eventBuffer, sizeof(eventBuffer)), ssize_t(-1));
          QCOMPARE(errno, EAGAIN);
#endif
        }
      }
    }

    QCOMPARE(mutationCalls, 58);
    audit.clear();
    auto *adaptor = service.control1Adaptor();
    const auto missing = RoControl::ControlResult::fromJsonString(
        adaptor->SetFanMode(device, QStringLiteral("silent")));
    QCOMPARE(missing.code, RoControl::ControlResultCode::Unauthorized);
    QCOMPARE(auditObject(audit).value("caller").toString(),
             QStringLiteral("unverified"));
    QCOMPARE(fan.toStateJson(), fanBefore);

    fan.setExternalThermalOverride(true,
                                   QStringLiteral("Fixture thermal alarm"));
    QVERIFY(fan.safetyOverrideActive());
    fan.setExternalThermalOverride(false);
  }

  void testGpuSelection() {
    GpuMonitor gpu;
    gpu.stop();
    QCOMPARE(gpu.gpuUuidForIndex(1),
             QStringLiteral("GPU-00000000-0000-0000-0000-000000000001"));
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, nullptr, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    QSignalSpy selected(&gpu, &GpuMonitor::selectedGpuIndexChanged);
    QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow"));
    const auto restoreDevices = qScopeGuard([this] { writeGpuInventory(); });
    const auto settingBefore =
        QSettings().value(QStringLiteral("gpu/selectedIndex"));
    const auto probesBefore = readFile(m_environment.filePath("gpu-probes"));
    auto select = [&](int index) {
      audit.clear();
      return ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface),
                     QStringLiteral("SelectGpu"), {index});
    };
    for (const int index : {-1, 2}) {
      QCOMPARE(select(index), QVariant(false));
      QCOMPARE(audit.size(), 1);
      QCOMPARE(auditObject(audit).value("action").toString(),
               QStringLiteral("gpu.select"));
    }
    QCOMPARE(readFile(m_environment.filePath("gpu-probes")), probesBefore);
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("replace"));
    QCOMPARE(select(1), QVariant(false));
    QCOMPARE(audit.size(), 1);
    QCOMPARE(gpu.selectedGpuIndex(), 0);
    QCOMPARE(selected.size(), 0);
    QCOMPARE(QSettings().value(QStringLiteral("gpu/selectedIndex")),
             settingBefore);
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("allow"));
    writeGpuInventory();
    {
      const auto unusablePath = m_environment.filePath("gpu-devices");
      QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                         unusablePath);
      const auto restoreSettings = qScopeGuard([this] {
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                           m_environment.path());
      });
      QCOMPARE(select(1), QVariant(false));
      QCOMPARE(audit.size(), 1);
      QCOMPARE(auditObject(audit).value("code").toString(),
               QStringLiteral("provider_error"));
      QCOMPARE(gpu.selectedGpuIndex(), 0);
      QCOMPARE(selected.size(), 0);
    }
    QCOMPARE(select(1), QVariant(true));
    QCOMPARE(audit.size(), 1);
    QCOMPARE(auditObject(audit).value("code").toString(), QStringLiteral("ok"));
    QCOMPARE(gpu.selectedGpuIndex(), 1);
    QCOMPARE(selected.size(), 1);
    const auto path = QSettings().fileName() + QStringLiteral(".gpu-selection");
    const auto cleanup = qScopeGuard([&] { QFile::remove(path); });
    QCOMPARE(readFile(path),
             QStringLiteral("1 GPU-00000000-0000-0000-0000-000000000001"));
    QCOMPARE(auditObject(audit).value("target").toString(),
             gpu.gpuUuidForIndex(1));
    GpuMonitor restarted;
    restarted.stop();
    QCOMPARE(restarted.selectedGpuIndex(), 1);
    QCOMPARE(restarted.gpuName(), QStringLiteral("NVIDIA Test One"));
  }

  void testGpuTelemetryIdentity() {
    const auto file = QSettings().fileName() + QStringLiteral(".gpu-selection");
    const auto delay = m_environment.filePath("telemetry-delay");
    const auto temp = m_environment.filePath("gpu-temp");
    const auto inventory = m_environment.filePath("gpu-devices");
    const auto log = m_environment.filePath("gpu-probes");
    const auto cleanup = qScopeGuard([&] {
      for (const auto &path : {file, delay, temp}) {
        QFile::remove(path);
      }
      writeGpuInventory();
    });
    GpuMonitor gpu;
    gpu.stop();
    QCOMPARE(gpu.temperatureC(), 54);
    QSignalSpy samples(&gpu, &GpuMonitor::temperatureSampled);
    QSignalSpy selected(&gpu, &GpuMonitor::selectedGpuIndexChanged);
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow"));
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, nullptr, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    const auto select = [&](int index) {
      return ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface),
                     QStringLiteral("SelectGpu"), {index});
    };
    writeFile(temp, QStringLiteral("97"));
    writeFile(delay, QStringLiteral("0.9"));
    const auto before = readFile(log);
    gpu.requestRefresh();
    QTRY_VERIFY_WITH_TIMEOUT(readFile(log) != before, 500);
    writeFile(temp, QStringLiteral("62"));
    QVERIFY(QFile::remove(delay));
    QCOMPARE(select(1), QVariant(true));
    // The new selection's query no longer waits for the superseded one
    // (ROC-STAB-001), so its 62 C sample may already be published. The
    // previous GPU's in-flight 97 C sample must never appear.
    QVERIFY(gpu.temperatureC() == 0 || gpu.temperatureC() == 62);
    QTRY_COMPARE_WITH_TIMEOUT(gpu.temperatureC(), 62, 1500);
    QCOMPARE(samples.size(), 1);
    QCOMPARE(samples.first().first().toInt(), 62);
    QCOMPARE(selected.size(), 1);
    const auto committed = readFile(file);

    const QString backup = file + QStringLiteral(".backup");
    QVERIFY(QFile::rename(file, backup));
    {
      const auto restore = qScopeGuard([&] {
        QDir().rmdir(file);
        QFile::rename(backup, file);
      });
      // A directory at the destination blocks QSaveFile even in root CI.
      QVERIFY(QDir().mkdir(file));
      QCOMPARE(select(0), QVariant(false));
      QCOMPARE(gpu.selectedGpuIndex(), 1);
      QCOMPARE(gpu.temperatureC(), 62);
      QCOMPARE(readFile(backup), committed);
    }
    QCOMPARE(readFile(file), committed);

    const auto first = QStringLiteral(
        "0, Test Zero, GPU-00000000-0000-0000-0000-000000000000, "
        "0000:01:00.0\n");
    const auto remapped =
        QStringLiteral("4, Test One, GPU-00000000-0000-0000-0000-000000000001, "
                       "0000:02:00.0\n");
    writeFile(inventory, first + remapped);
    gpu.refresh();
    QCOMPARE(gpu.selectedGpuIndex(), 4);
    QCOMPARE(gpu.temperatureC(), 62);
    {
      GpuMonitor restarted;
      restarted.stop();
      QCOMPARE(restarted.selectedGpuIndex(), 4);
      QCOMPARE(restarted.temperatureC(), 62);
    }
    writeFile(temp, QStringLiteral("N/A"));
    gpu.refresh();
    QVERIFY(!gpu.available());
    QCOMPARE(gpu.temperatureC(), 0);
    writeFile(temp, QStringLiteral("61"));

    writeFile(inventory,
              first + remapped +
                  QStringLiteral(
                      "8, Duplicate, GPU-00000000-0000-0000-0000-000000000001, "
                      "0000:03:00.0\n"));
    gpu.refresh();
    QVERIFY(!gpu.available());
    QCOMPARE(gpu.temperatureC(), 0);
    QCOMPARE(select(4), QVariant(false));
    writeFile(inventory, first);
    gpu.refresh();
    QVERIFY(!gpu.available());
    QCOMPARE(gpu.temperatureC(), 0);
    QCOMPARE(gpu.selectedGpuIndex(), 4);
    writeFile(inventory, first + remapped);
    gpu.refresh();
    QCOMPARE(gpu.temperatureC(), 61);
  }

  void testGpuThermalContinuity() {
    const auto temp = m_environment.filePath("gpu-temp");
    const auto delay = m_environment.filePath("gpu-delay");
    const auto probes = m_environment.filePath("gpu-probes");
    const auto saved =
        QSettings().fileName() + QStringLiteral(".gpu-selection");
    const auto cleanup = qScopeGuard([&] {
      for (const auto &file : {temp, delay, saved}) {
        QFile::remove(file);
      }
      qunsetenv("RO_CONTROL_MOCK_FAN_RPM");
    });
    const auto hwmon = m_environment.filePath("hwmon/hwmon9");
    QVERIFY(QDir().mkpath(hwmon));
    const auto cleanupFan =
        qScopeGuard([&] { QDir(hwmon).removeRecursively(); });
    writeFile(hwmon + "/name", QStringLiteral("amdgpu"));
    writeFile(hwmon + "/pwm1", QStringLiteral("128"));
    writeFile(hwmon + "/pwm1_enable", QStringLiteral("2"));
    qputenv("RO_CONTROL_MOCK_FAN_RPM", "1000");
    const auto pci = m_environment.filePath("0000:01:00.0");
    QVERIFY(QDir().mkpath(pci));
    QVERIFY(QFile::link(pci, hwmon + "/device"));
    GpuMonitor gpu;
    gpu.setUpdateInterval(250);
    FanController fan;
    fan.stop();
    HealthGuard guard;
    guard.setGpuCriticalThresholdC(90);
    guard.setNotificationsEnabled(true);
    QSignalSpy alerts(&guard, &HealthGuard::thermalAlertTriggered);
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, &fan, nullptr, &guard, true);
    QVERIFY(service.isRegistered());
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow 2700"));

    QElapsedTimer clock;
    clock.start();
    QList<qint64> samples;
    connect(&gpu, &GpuMonitor::temperatureSampled, &gpu,
            [&] { samples.append(clock.elapsed()); });
    QTRY_VERIFY_WITH_TIMEOUT(samples.size() >= 4, 1600);
    const auto lastBaseline = samples.size() - 1;
    const auto bus = QDBusConnection::connectToBus(
        qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"),
        QStringLiteral("thermal-client"));
    const auto disconnect = qScopeGuard([] {
      QDBusConnection::disconnectFromBus(QStringLiteral("thermal-client"));
    });

    fan.start();
    qputenv("RO_CONTROL_MOCK_FAN_RPM", "1200");
    const auto thresholdInjectedAt = clock.elapsed();
    writeFile(temp, QStringLiteral("92"));
    QDBusPendingCallWatcher auth(bus.asyncCall(selectCall(1), 5000));
    QSignalSpy authorized(&auth, &QDBusPendingCallWatcher::finished);
    QTRY_VERIFY_WITH_TIMEOUT(!alerts.isEmpty(), 900);
    QVERIFY(fan.safetyOverrideActive());
    QCOMPARE(readFile(hwmon + "/pwm1"), QStringLiteral("255"));
    qInfo() << "Fixture threshold injection to verified PWM (ms):"
            << clock.elapsed() - thresholdInjectedAt;
    QTRY_COMPARE_WITH_TIMEOUT(fan.currentRpm(), 1200, 2300);
    QVERIFY(authorized.isEmpty());
    QTRY_COMPARE_WITH_TIMEOUT(authorized.size(), 1, 1300);
    QCOMPARE(QDBusPendingReply<bool>(auth).value(), true);
    const auto lastAuth = samples.size() - 1;

    // Start the probe ~700 ms before a normal 2 s fan tick (allowing for 5%
    // coarse-timer jitter and D-Bus/Polkit startup latency) while keeping the
    // 1 s probe delay within GpuMonitor::probeGpuDevices()'s 1.2 s timeout.
    fan.stop();
    fan.start();
    QTest::qWait(1300);
    QCOMPARE(fan.currentRpm(), 1200);
    qputenv("RO_CONTROL_MOCK_FAN_RPM", "1400");
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("allow"));
    writeFile(delay, QStringLiteral("1"));
    const auto beforeProbe = readFile(probes);
    QDBusPendingCallWatcher probe(bus.asyncCall(selectCall(0), 5000));
    QSignalSpy finished(&probe, &QDBusPendingCallWatcher::finished);
    QTRY_VERIFY_WITH_TIMEOUT(readFile(probes) != beforeProbe, 700);
    const auto firstProbe = samples.size();
    QTRY_COMPARE_WITH_TIMEOUT(fan.currentRpm(), 1400, 1100);
    QVERIFY(finished.isEmpty());
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 1500);
    QCOMPARE(QDBusPendingReply<bool>(probe).value(), true);

    const auto maxGap = [&](qsizetype first, qsizetype last) {
      qint64 gap = 0;
      for (auto i = first; i <= last; ++i) {
        gap = qMax(gap, samples.at(i) - samples.at(i - 1));
      }
      return gap;
    };
    QVERIFY(lastAuth - lastBaseline >= 8);
    QVERIFY(samples.size() - firstProbe >= 3);
    const auto baselineGap = maxGap(1, lastBaseline);
    const auto authGap = maxGap(lastBaseline + 1, lastAuth);
    const auto probeGap = maxGap(firstProbe, samples.size() - 1);
    qInfo() << "Maximum GPU sampling gaps (ms), baseline/auth/inventory:"
            << baselineGap << authGap << probeGap;
    // 250 ms cadence, 5% coarse-timer allowance and ~100 ms for the provider
    // fixture and CI scheduling. A missed 250 ms tick exceeds this budget.
    const auto timeline = samplingTimelineReport(gpu, clock);
    if (qEnvironmentVariableIsSet("ROC_THERMAL_TIMELINE") ||
        qMax(baselineGap, qMax(authGap, probeGap)) >= 375)
      qInfo().noquote() << "GPU sampling timeline:\n" << timeline;
    QVERIFY2(baselineGap < 375, timeline.constData());
    QVERIFY2(authGap < 375, timeline.constData());
    QVERIFY2(probeGap < 375, timeline.constData());
  }

  // ROC-STAB-001: a query slower than the interval, or a GPU selection while a
  // query runs, must not leave the thermal source idle until a later tick.
  // Event order is asserted, not wall-clock gaps, so load cannot hide a
  // regression and cannot cause a false failure.
  void testGpuSamplingDoesNotWaitForSupersededQuery() {
    const auto delay = m_environment.filePath("telemetry-delay");
    const auto probes = m_environment.filePath("gpu-probes");
    const auto saved =
        QSettings().fileName() + QStringLiteral(".gpu-selection");
    const auto cleanup = qScopeGuard([&] {
      QFile::remove(delay);
      QFile::remove(saved);
    });
    writeGpuInventory();
    GpuMonitor gpu;
    gpu.setUpdateInterval(250);
    QCOMPARE(gpu.selectedGpuIndex(), 0);
    QElapsedTimer clock;
    clock.start();
    QSignalSpy sampled(&gpu, &GpuMonitor::temperatureSampled);
    QTRY_VERIFY_WITH_TIMEOUT(sampled.size() >= 2, 2000);

    // Each query now outlasts the 250 ms interval.
    writeFile(delay, QStringLiteral("0.8"));
    QTRY_VERIFY_WITH_TIMEOUT(
        gpu.samplingDiagnostics().value("deferredTicks").toULongLong() >= 2,
        3000);
    const auto inventory =
        GpuMonitor::probeGpuDevices(std::make_shared<std::atomic_bool>(false));
    const auto uuid = gpu.gpuUuidForIndex(1);
    QVERIFY(!uuid.isEmpty());

    // Select while a query of the previous selection is sleeping.
    const auto capturedBefore =
        readFile(probes).count(QStringLiteral("captured"));
    QTRY_VERIFY_WITH_TIMEOUT(
        readFile(probes).count(QStringLiteral("captured")) > capturedBefore,
        3000);
    quint64 previousGeneration = 0;
    for (const auto &entry : gpu.samplingTimeline())
      previousGeneration = qMax(
          previousGeneration, entry.toMap().value("generation").toULongLong());
    QCOMPARE(gpu.selectPresentGpu(1, uuid, inventory),
             GpuMonitor::SelectionResult::Applied);
    QTRY_VERIFY_WITH_TIMEOUT(
        gpu.samplingDiagnostics().value("discardedSamples").toULongLong() >= 1,
        2000);
    QFile::remove(delay);
    sampled.clear();
    QTRY_VERIFY_WITH_TIMEOUT(sampled.size() >= 2, 3000);
    QCOMPARE(gpu.selectedGpuIndex(), 1);

    const auto timeline = gpu.samplingTimeline();
    const auto report = samplingTimelineReport(gpu, clock);
    qInfo().noquote() << "GPU sampling timeline:\n" << report;
    auto event = [&](qsizetype i) {
      return timeline.at(i).toMap().value("event").toString();
    };
    auto generation = [&](qsizetype i) {
      return timeline.at(i).toMap().value("generation").toULongLong();
    };

    // 1. The new selection submitted its query before the superseded query
    //    finished, and that query's sample was discarded, not published.
    qsizetype selectionSubmit = -1;
    qsizetype discard = -1;
    for (qsizetype i = 0; i < timeline.size(); ++i) {
      if (selectionSubmit < 0 && event(i) == QStringLiteral("submit") &&
          generation(i) > previousGeneration)
        selectionSubmit = i;
      if (discard < 0 && event(i) == QStringLiteral("discard"))
        discard = i;
    }
    QVERIFY2(selectionSubmit >= 0, report.constData());
    QVERIFY2(discard > selectionSubmit, report.constData());
    for (qsizetype i = 0; i < timeline.size(); ++i) {
      if (event(i) == QStringLiteral("publish"))
        QVERIFY2(generation(i) != previousGeneration || i < selectionSubmit,
                 report.constData());
    }

    // 2. A tick deferred behind a running query starts the next query as soon
    //    as that query is published instead of waiting for the next tick.
    bool queued = false;
    int catchUps = 0;
    for (qsizetype i = 0; i < timeline.size(); ++i) {
      if (event(i) == QStringLiteral("deferred")) {
        queued = true;
      } else if (event(i) == QStringLiteral("publish") && queued) {
        QVERIFY2(i + 1 < timeline.size() &&
                     event(i + 1) == QStringLiteral("submit"),
                 report.constData());
        queued = false;
        ++catchUps;
      } else if (event(i) == QStringLiteral("submit") &&
                 generation(i) > previousGeneration) {
        queued = false; // selection submitted a fresh query
      }
    }
    QVERIFY2(catchUps >= 1, report.constData());
  }

  void testPowerProfileProviderDelayKeepsThermalSampling() {
    qunsetenv("RO_CONTROL_MOCK_POWER_CONTROL");
    const auto restoreMock =
        qScopeGuard([] { qputenv("RO_CONTROL_MOCK_POWER_CONTROL", "1"); });
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto oldPolicy = qgetenv("RO_CONTROL_POLICY_FILE");
    QVERIFY(QDir().mkdir(dir.filePath("blocked-policy")));
    qputenv("RO_CONTROL_POLICY_FILE", dir.filePath("blocked-policy").toUtf8());
    const auto restorePolicy = qScopeGuard([&] {
      if (oldPolicy.isNull())
        qunsetenv("RO_CONTROL_POLICY_FILE");
      else
        qputenv("RO_CONTROL_POLICY_FILE", oldPolicy);
    });
    QProcess provider;
    const auto stopProvider = qScopeGuard([&] { stopChild(provider); });
    provider.start(QCoreApplication::applicationFilePath(),
                   {"--power-profiles"});
    QVERIFY(provider.waitForStarted());
    QVERIFY(provider.waitForReadyRead());
    QCOMPARE(provider.readLine().trimmed(), QByteArray("ready"));
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow"));
    GpuMonitor gpu;
    gpu.setUpdateInterval(250);
    PowerController power;
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, nullptr, &power, nullptr, true);
    QVERIFY(service.isRegistered());

    QElapsedTimer clock;
    clock.start();
    QList<qint64> samples;
    connect(&gpu, &GpuMonitor::temperatureSampled, &gpu,
            [&] { samples.append(clock.elapsed()); });
    QTRY_VERIFY_WITH_TIMEOUT(samples.size() >= 2, 1500);
    const auto first = samples.size() - 1;
    const auto result = controlCall("SetPowerPreset", {QString(), "eco"});
    QCOMPARE(result.code, RoControl::ControlResultCode::ProviderError);
    QCOMPARE(result.appliedValue, "power-saver");
    QCOMPARE(result.data.value("policyPersistence").toString(), "failed");
    QCOMPARE(result.data.value("rollback").toString(), "unverified");
    QCOMPARE(result.data.value("profileOperation")
                 .toObject()
                 .value("readback")
                 .toString(),
             "matched");
    QVERIFY(samples.size() - first >= 4);
    qint64 maxGap = 0;
    for (auto i = first + 1; i < samples.size(); ++i)
      maxGap = qMax(maxGap, samples.at(i) - samples.at(i - 1));
    qInfo() << "Maximum GPU sampling gap during 900 ms profile Set:" << maxGap;
    const auto timeline = samplingTimelineReport(gpu, clock);
    if (qEnvironmentVariableIsSet("ROC_THERMAL_TIMELINE") || maxGap >= 375)
      qInfo().noquote() << "GPU sampling timeline:\n" << timeline;
    QVERIFY2(maxGap < 375, timeline.constData());
    stopChild(provider);
    QTRY_VERIFY(!power.systemPowerProfileSupported());
    QVERIFY(power.activePreset().isEmpty());
  }

  void testGpuThermalValidity() {
    const auto temp = m_environment.filePath("gpu-temp");
    const auto secondary = temp + QStringLiteral(".secondary");
    const auto delay = m_environment.filePath("telemetry-delay");
    const auto probes = m_environment.filePath("gpu-probes");
    const auto saved =
        QSettings().fileName() + QStringLiteral(".gpu-selection");
    const auto hwmon = m_environment.filePath("hwmon/hwmon9");
    const auto cleanup = qScopeGuard([&] {
      for (const auto &path : {temp, secondary, delay, saved}) {
        QFile::remove(path);
      }
      QDir(hwmon).removeRecursively();
    });
    QVERIFY(QDir().mkpath(hwmon));
    const auto pci = m_environment.filePath("0000:01:00.0");
    QVERIFY(QDir().mkpath(pci));
    QVERIFY(QFile::link(pci, hwmon + "/device"));
    writeFile(hwmon + "/name", QStringLiteral("amdgpu"));
    writeFile(hwmon + "/pwm1", QStringLiteral("128"));
    writeFile(hwmon + "/pwm1_enable", QStringLiteral("2"));

    GpuMonitor gpu;
    gpu.setUpdateInterval(250);
    FanController fan;
    fan.setThermalThresholdC(85);
    fan.setFanMode(QStringLiteral("balanced"));
    HealthGuard guard;
    guard.setGpuCriticalThresholdC(90);
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, &fan, nullptr, &guard, true);
    QVERIFY(service.isRegistered());
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow"));
    QTRY_VERIFY(fan.gpuTemperatureValid());
    QCOMPARE(fan.appliedMode(), QStringLiteral("balanced"));

    const auto select = [&](int index) {
      return ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface),
                     QStringLiteral("SelectGpu"), {index});
    };
    const auto primary = gpu.thermalSample();
    writeFile(secondary, QStringLiteral("63"));
    QCOMPARE(select(1), QVariant(true));
    QTRY_COMPARE(gpu.temperatureC(), 63);
    QCOMPARE(gpu.thermalSample().deviceId, gpu.gpuUuidForIndex(1));
    QVERIFY(gpu.thermalSample().generation > primary.generation);
    QVERIFY(!fan.gpuTemperatureValid());
    QCOMPARE(readFile(hwmon + "/pwm1_enable"), QStringLiteral("2"));

    writeFile(secondary, QStringLiteral("N/A"));
    QTRY_VERIFY(!gpu.thermalSample().isValid());
    QCOMPARE(gpu.thermalSample().deviceId, gpu.gpuUuidForIndex(1));
    QVERIFY(!fan.gpuTemperatureValid());
    const auto policy =
        readFile(qEnvironmentVariable("RO_CONTROL_POLICY_FILE"));
    QCOMPARE(controlCall(QStringLiteral("SetFanSpeed"), {QString(), 25}).code,
             RoControl::ControlResultCode::ServiceUnavailable);
    QCOMPARE(controlCall(QStringLiteral("SetFanMode"),
                         {QString(), QStringLiteral("silent")})
                 .code,
             RoControl::ControlResultCode::ServiceUnavailable);
    QCOMPARE(readFile(qEnvironmentVariable("RO_CONTROL_POLICY_FILE")), policy);

    QCOMPARE(select(0), QVariant(true));
    QTRY_VERIFY(fan.gpuTemperatureValid());
    QCOMPARE(fan.appliedMode(), QStringLiteral("balanced"));

    // Selecting a device with no measurement invalidates the old one even
    // when the provider has not returned a sample for the new device yet.
    QCOMPARE(select(1), QVariant(true));
    QCOMPARE(gpu.thermalSample().deviceId, gpu.gpuUuidForIndex(1));
    QVERIFY(!gpu.thermalSample().isValid());
    QVERIFY(!fan.gpuTemperatureValid());
    QCOMPARE(readFile(hwmon + "/pwm1_enable"), QStringLiteral("2"));
    QCOMPARE(select(0), QVariant(true));
    QTRY_VERIFY(fan.gpuTemperatureValid());

    qputenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR", "1");
    const auto restoreWrites =
        qScopeGuard([] { qunsetenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR"); });
    writeFile(temp, QStringLiteral("N/A"));
    QTRY_VERIFY(
        fan.statusMessage().contains(QStringLiteral("Failed to restore")));
    QVERIFY(!fan.gpuTemperatureValid());
    QCOMPARE(readFile(hwmon + "/pwm1_enable"), QStringLiteral("1"));
    qunsetenv("RO_CONTROL_MOCK_FAN_WRITE_ERROR");
    fan.refresh();
    QCOMPARE(readFile(hwmon + "/pwm1_enable"), QStringLiteral("2"));

    writeFile(temp, QStringLiteral("54"));
    QTRY_VERIFY(fan.gpuTemperatureValid());
    const auto generation = gpu.thermalSample().generation;
    writeFile(temp, QStringLiteral("97"));
    writeFile(delay, QStringLiteral("0.65"));
    const auto before = readFile(probes);
    QSignalSpy samples(&gpu, &GpuMonitor::temperatureSampled);
    QTRY_VERIFY_WITH_TIMEOUT(readFile(probes) != before, 500);
    writeFile(temp, QStringLiteral("55"));
    QVERIFY(QFile::remove(delay));
    QTRY_COMPARE_WITH_TIMEOUT(readFile(hwmon + "/pwm1_enable"),
                              QStringLiteral("2"), 500);
    QVERIFY(!fan.gpuTemperatureValid());
    QCOMPARE(gpu.thermalSample().generation, generation);
    QTRY_COMPARE_WITH_TIMEOUT(fan.gpuTemperatureC(), 55, 1500);
    for (const auto &args : samples) {
      QVERIFY(args.first().toInt() != 97);
    }
    QVERIFY(!guard.alertActive());

    // Overheat protection must also act on the decimals that newer drivers
    // print (issue #107).
    writeFile(temp, QStringLiteral("91.70"));
    QTRY_VERIFY(fan.safetyOverrideActive());
    QCOMPARE(readFile(hwmon + "/pwm1"), QStringLiteral("255"));
    writeFile(temp, QStringLiteral("N/A"));
    QTRY_VERIFY(!fan.gpuTemperatureValid());
    QVERIFY(fan.safetyOverrideActive());
    QCOMPARE(readFile(hwmon + "/pwm1"), QStringLiteral("255"));
    writeFile(temp, QStringLiteral("55"));
    QTRY_VERIFY(!fan.safetyOverrideActive());
    QCOMPARE(fan.appliedMode(), QStringLiteral("balanced"));
  }

  void testGpuSelectionLifecycle() {
    const auto mode = m_environment.filePath("authority-mode");
    const auto authLog = m_environment.filePath("authority-log");
    const auto canceled = m_environment.filePath("authority-cancel");
    QFile::remove(canceled);
    GpuMonitor gpu;
    gpu.stop();
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, nullptr, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);
    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow 1000"));
    const auto address = qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS");
    const auto bus = QDBusConnection::connectToBus(
        address, QStringLiteral("lifecycle-client"));
    const auto disconnect = qScopeGuard([] {
      QDBusConnection::disconnectFromBus(QStringLiteral("lifecycle-client"));
    });

    QByteArray childRequest;
    QDataStream request(&childRequest, QIODevice::WriteOnly);
    request << QString::fromLatin1(RoControl::kDBusLegacyInterface)
            << QStringLiteral("SelectGpu") << QVariantList{1};
    QProcess child;
    const auto stopClient = qScopeGuard([&] { stopChild(child); });
    const auto previousCaller = readFile(authLog);
    child.start(QCoreApplication::applicationFilePath(),
                {QStringLiteral("--ipc-client"),
                 QString::fromLatin1(childRequest.toBase64()),
                 QStringLiteral("system")});
    QVERIFY(child.waitForStarted());
    QTRY_VERIFY_WITH_TIMEOUT(readFile(authLog) != previousCaller, 700);

    QDBusPendingCallWatcher busy(bus.asyncCall(selectCall(0), 2000));
    QSignalSpy busyFinished(&busy, &QDBusPendingCallWatcher::finished);
    QTRY_COMPARE_WITH_TIMEOUT(busyFinished.size(), 1, 700);
    const QDBusPendingReply<bool> busyReply = busy;
    QVERIFY(!busyReply.isError());
    QVERIFY(!busyReply.value());
    QCOMPARE(auditObject(audit).value("code").toString(),
             QStringLiteral("busy"));

    stopChild(child);
    QTRY_COMPARE_WITH_TIMEOUT(audit.size(), 2, 700);
    QTRY_VERIFY_WITH_TIMEOUT(!readFile(canceled).isEmpty(), 700);
    QCOMPARE(gpu.selectedGpuIndex(), 0);

    // The authority deliberately replies after the service's 30 s deadline.
    writeFile(mode, QStringLiteral("allow 30800"));
    QDBusPendingCallWatcher timeout(bus.asyncCall(selectCall(1), 33000));
    QSignalSpy timedOut(&timeout, &QDBusPendingCallWatcher::finished);
    QTRY_COMPARE_WITH_TIMEOUT(timedOut.size(), 1, 31500);
    const QDBusPendingReply<bool> timeoutReply = timeout;
    QVERIFY(!timeoutReply.isError());
    QVERIFY(!timeoutReply.value());
    QCOMPARE(audit.size(), 3);
    QCOMPARE(auditObject(audit).value("detail").toString(),
             QStringLiteral("GPU selection timed out."));
    QTest::qWait(1100);
    QCOMPARE(audit.size(), 3);
    QCOMPARE(gpu.selectedGpuIndex(), 0);
  }

  void testGpuIntrospection() {
    RoControlDBusService service(nullptr, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, nullptr, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    const auto xml =
        ipcCall(QStringLiteral("org.freedesktop.DBus.Introspectable"),
                QStringLiteral("Introspect"), {})
            .toString();
    QXmlStreamReader reader(xml);
    QString iface;
    QString method;
    QStringList signature;
    bool found = false;
    bool control1 = false;
    while (!reader.atEnd()) {
      reader.readNext();
      if (reader.isStartElement()) {
        const auto attrs = reader.attributes();
        if (reader.name() == QStringLiteral("interface")) {
          iface = attrs.value("name").toString();
          control1 |=
              iface == QString::fromLatin1(RoControl::kDBusControlInterface);
        } else if (reader.name() == QStringLiteral("method")) {
          method = attrs.value("name").toString();
          if (method == QStringLiteral("SelectGpu")) {
            QCOMPARE(iface,
                     QString::fromLatin1(RoControl::kDBusLegacyInterface));
            QVERIFY(!found);
            found = true;
          }
        } else if (reader.name() == QStringLiteral("arg") &&
                   method == QStringLiteral("SelectGpu")) {
          signature.append(attrs.value("direction").toString() +
                           QLatin1Char(':') + attrs.value("type").toString());
        }
      } else if (reader.isEndElement() &&
                 reader.name() == QStringLiteral("method")) {
        method.clear();
      }
    }
    QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
    QVERIFY(found && control1);
    QCOMPARE(signature,
             QStringList({QStringLiteral("out:b"), QStringLiteral("in:i")}));
  }

  void testProductionAuthorizer() {
    const auto method = QStringLiteral("SetFanMode");
    const QVariantList args{QString(), QStringLiteral("silent")};
    {
      RoControlDBusService wrongBus(nullptr, nullptr, nullptr, nullptr, nullptr,
                                    nullptr, nullptr, nullptr, nullptr, false,
                                    true);
      QVERIFY(wrongBus.isRegistered());
      const auto result = controlCall(method, args, true);
      QCOMPARE(result.code, RoControl::ControlResultCode::Unauthorized);
      QVERIFY(result.message.contains(QStringLiteral("requires system D-Bus")));
    }

    FanController fan;
    fan.stop();
    const auto fanBefore = fan.toStateJson();
    RoControlDBusService service(nullptr, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, &fan, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    const auto restoreEnv =
        qScopeGuard([] { qunsetenv("RO_CONTROL_POLKIT_MOCK"); });
    for (const char *mode :
         {"allow", "deny", "dismissed", "allow_read_deny_write"}) {
      qputenv("RO_CONTROL_POLKIT_MOCK", mode);
      const auto result = controlCall(method, args);
      QCOMPARE(result.code, RoControl::ControlResultCode::Unauthorized);
      QVERIFY(result.message.contains(QStringLiteral("Polkit authority")));
      QCOMPARE(controlCall(QStringLiteral("GetFanStatus"), {QString()}).code,
               RoControl::ControlResultCode::Unauthorized);
      QCOMPARE(fan.toStateJson(), fanBefore);
    }

    for (const auto &mode :
         {QStringLiteral("empty"), QStringLiteral("invalid"),
          QStringLiteral("deny"), QStringLiteral("dismissed"),
          QStringLiteral("challenge"), QStringLiteral("allow")}) {
      QProcess authority;
      authority.start(QCoreApplication::applicationFilePath(),
                      {QStringLiteral("--authority"), mode});
      QVERIFY(authority.waitForStarted());
      const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
      QVERIFY(authority.waitForReadyRead());
      QCOMPARE(authority.readLine().trimmed(), QByteArray("ready"));
      qputenv("RO_CONTROL_POLKIT_MOCK", "deny");
      const auto result =
          controlCall(QStringLiteral("GetFanStatus"), {QString()});
      if (mode == QStringLiteral("allow")) {
        QVERIFY2(result.isOk(), qPrintable(result.message));
      } else {
        QCOMPARE(result.code, RoControl::ControlResultCode::Unauthorized);
        if (mode == QStringLiteral("empty") ||
            mode == QStringLiteral("invalid")) {
          QVERIFY(result.message.contains(QStringLiteral("Invalid response")));
        } else if (mode == QStringLiteral("dismissed")) {
          QVERIFY(result.message.contains(QStringLiteral("canceled")));
        }
      }
      QCOMPARE(fan.toStateJson(), fanBefore);
    }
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

  void testSessionBridgePrivilegeSeparationAndReadOnlyTelemetry() {
    FanController fan;
    fan.stop();
    PowerController power;
    GpuMonitor gpu;
    gpu.stop();
    RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                 nullptr, &fan, &power, nullptr, true);
    QVERIFY(service.isRegistered());
    QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);

    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    // Even if Polkit would allow everything for the bridge's system identity,
    // the session bridge must refuse every state-mutating call locally.
    startAuthority(authority, QStringLiteral("allow"));

    QProcess bridge;
    bridge.start(QCoreApplication::applicationFilePath(),
                 {QStringLiteral("--bridge")});
    QTRY_VERIFY(bridge.canReadLine());
    const QString bridgeSender = QString::fromUtf8(bridge.readLine()).trimmed();
    QVERIFY(bridgeSender.startsWith(':'));
    const auto stopBridge = qScopeGuard([&] { stopChild(bridge); });

    const auto fanBefore = fan.toStateJson();
    const auto powerBefore = power.toStateJson();

    const QList<QPair<QString, QVariantList>> mutations{
        {QStringLiteral("SetFanMode"), {QStringLiteral("performance")}},
        {QStringLiteral("CycleFanMode"), {}},
        {QStringLiteral("ApplyFanCurvePreset"), {QStringLiteral("stealth")}},
        {QStringLiteral("SetFanSpeed"), {80}},
        {QStringLiteral("SetPowerLimit"), {180.0}},
        {QStringLiteral("SetPersistenceMode"), {true}},
        {QStringLiteral("SetClockOffsets"), {10, 10}},
        {QStringLiteral("SetFanSmoothing"), {true, 20, 10, 3}},
    };

    for (const auto &[method, args] : mutations) {
      audit.clear();
      QFile::remove(m_environment.filePath("authority-log"));
      QString errName;
      QString errMsg;
      const auto reply =
          ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface), method,
                  args, true, nullptr, &errName, &errMsg);
      QVERIFY2(!reply.isValid(), qPrintable(method));
      QCOMPARE(errName,
               QStringLiteral("org.freedesktop.DBus.Error.AccessDenied"));
      QVERIFY(errMsg.contains(QStringLiteral("Control1")));
      QVERIFY(readFile(m_environment.filePath("authority-log")).isEmpty());
      QCOMPARE(audit.size(), 0);
    }

    QCOMPARE(fan.toStateJson(), fanBefore);
    QCOMPARE(power.toStateJson(), powerBefore);

    // Read-only session bridge operations continue to work under read-only
    // Polkit policy without triggering interactive authentication.
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("read-only"));
    QFile::remove(m_environment.filePath("authority-flags"));

    QString errName;
    const auto telemetry =
        ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface),
                QStringLiteral("GetTelemetry"), {}, true, nullptr, &errName);
    QVERIFY2(telemetry.isValid(), qPrintable(errName));
    const auto telemetryObj =
        QJsonDocument::fromJson(telemetry.toString().toUtf8()).object();
    QVERIFY(telemetryObj.contains(QStringLiteral("timestamp")));
    QVERIFY(telemetryObj.contains(QStringLiteral("fan")));
    QVERIFY(telemetryObj.contains(QStringLiteral("power")));
    QCOMPARE(readFile(m_environment.filePath("authority-flags")),
             QStringLiteral("0"));

    const auto thermal = ipcCall(
        QString::fromLatin1(RoControl::kDBusLegacyInterface),
        QStringLiteral("GetThermalStatus"), {}, true, nullptr, &errName);
    QVERIFY2(thermal.isValid(), qPrintable(errName));
    QVERIFY(QJsonDocument::fromJson(thermal.toString().toUtf8())
                .object()
                .contains(QStringLiteral("fanRpm")));

    const auto modes =
        ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface),
                QStringLiteral("GetFanModes"), {}, true, nullptr, &errName);
    QVERIFY2(modes.isValid(), qPrintable(errName));
    QCOMPARE(modes.toStringList().size(), 6);

    // Direct in-process calls without a verified session D-Bus context must
    // fail closed.
    RoControl::ControlClient directClient(nullptr, true);
    RoControlSessionBridge directBridge(&directClient);
    QVERIFY(directBridge.GetTelemetry().isEmpty());
    QVERIFY(directBridge.GetThermalStatus().isEmpty());
    QVERIFY(directBridge.GetFanModes().isEmpty());
    QVERIFY(!directBridge.SetFanMode(QStringLiteral("silent")));
  }

  void testTelemetryAccessPolicyTiers() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    gpu.stop();
    RamMonitor ram;
    DiskMonitor disk;
    NetworkMonitor network;
    FanController fan;
    fan.stop();
    PowerController power;
    HealthGuard guard;

    RoControlDBusService service(nullptr, &cpu, &gpu, &ram, &disk, &network,
                                 &fan, &power, &guard, true);
    QVERIFY(service.isRegistered());
    QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);

    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("read-only"));

    // 1. General telemetry on Control1 and legacy system bus must succeed in
    // read-only mode with allowUserInteraction == false (flags == 0).
    for (const QString &method :
         {QStringLiteral("GetFanCapabilities"), QStringLiteral("GetFanStatus"),
          QStringLiteral("GetPowerStatus")}) {
      QFile::remove(m_environment.filePath("authority-flags"));
      const auto res = controlCall(method, {QString()});
      QVERIFY2(res.isOk(), qPrintable(method + ": " + res.message));
      QCOMPARE(readFile(m_environment.filePath("authority-flags")),
               QStringLiteral("0"));
    }

    for (const QString &method :
         {QStringLiteral("GetTelemetry"), QStringLiteral("GetThermalStatus"),
          QStringLiteral("GetGpuHealth"), QStringLiteral("GetGpuDevices"),
          QStringLiteral("GetFanModes")}) {
      QFile::remove(m_environment.filePath("authority-flags"));
      QString errName;
      const auto reply =
          ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface), method,
                  {}, false, nullptr, &errName);
      QVERIFY2(reply.isValid(), qPrintable(method + ": " + errName));
      QCOMPARE(readFile(m_environment.filePath("authority-flags")),
               QStringLiteral("0"));
    }

    // 2. Sensitive process telemetry (GetGpuProcesses) must be denied in
    // read-only mode, require read-processes, and audit the verified caller.
    audit.clear();
    QString clientSender;
    QString errName;
    const auto deniedProcs = ipcCall(
        QString::fromLatin1(RoControl::kDBusLegacyInterface),
        QStringLiteral("GetGpuProcesses"), {}, false, &clientSender, &errName);
    QVERIFY(!deniedProcs.isValid());
    QCOMPARE(errName,
             QStringLiteral("org.freedesktop.DBus.Error.AccessDenied"));
    const auto checked = readFile(m_environment.filePath("authority-log"))
                             .split(QLatin1Char(' '));
    QCOMPARE(checked.size(), 2);
    QCOMPARE(checked.first(), clientSender);
    QCOMPARE(checked.last(),
             QString::fromLatin1(RoControl::kPolkitActionReadProcesses));
    QCOMPARE(readFile(m_environment.filePath("authority-flags")),
             QStringLiteral("1"));
    QCOMPARE(audit.size(), 1);
    QCOMPARE(auditObject(audit).value(QStringLiteral("caller")).toString(),
             clientSender);
    QCOMPARE(auditObject(audit).value(QStringLiteral("code")).toString(),
             QStringLiteral("unauthorized"));

    // 3. When Polkit denies all actions, even general legacy telemetry must be
    // denied fail-closed.
    writeFile(m_environment.filePath("authority-mode"), QStringLiteral("deny"));
    for (const QString &method :
         {QStringLiteral("GetTelemetry"), QStringLiteral("GetThermalStatus"),
          QStringLiteral("GetGpuHealth"), QStringLiteral("GetGpuDevices"),
          QStringLiteral("GetFanModes"), QStringLiteral("GetGpuProcesses")}) {
      QString denyErr;
      const auto reply =
          ipcCall(QString::fromLatin1(RoControl::kDBusLegacyInterface), method,
                  {}, false, nullptr, &denyErr);
      QVERIFY2(!reply.isValid(), qPrintable(method));
      QCOMPARE(denyErr,
               QStringLiteral("org.freedesktop.DBus.Error.AccessDenied"));
    }

    // 4. When authorized, GetGpuProcesses succeeds and returns valid JSON.
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("allow"));
    QString allowErr;
    const auto allowedProcs = ipcCall(
        QString::fromLatin1(RoControl::kDBusLegacyInterface),
        QStringLiteral("GetGpuProcesses"), {}, false, nullptr, &allowErr);
    QVERIFY2(allowedProcs.isValid(), qPrintable(allowErr));
    const auto procObj =
        QJsonDocument::fromJson(allowedProcs.toString().toUtf8()).object();
    QVERIFY(procObj.contains(QStringLiteral("processes")));
    QVERIFY(procObj.contains(QStringLiteral("count")));
  }

  void testAuditAccessControlNoPublicBroadcastAndSanitization() {
    FanController fan;
    fan.stop();
    RoControlDBusService service(nullptr, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, &fan, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    QSignalSpy internalAudit(&service,
                             &RoControlDBusService::auditEventBroadcast);

    // Subscribe an independent listener on the isolated system bus to verify
    // AuditEvent is never broadcast publicly to unauthorized clients.
    const auto address = qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS");
    auto listenerBus = QDBusConnection::connectToBus(
        address, QStringLiteral("audit-eavesdropper"));
    const auto disconnectListener = qScopeGuard([] {
      QDBusConnection::disconnectFromBus(QStringLiteral("audit-eavesdropper"));
    });
    AuditSignalListener eavesdropper;
    QVERIFY(listenerBus.connect(
        RoControl::resolvedDBusServiceName(),
        QString::fromLatin1(RoControl::kDBusObjectPath),
        QString::fromLatin1(RoControl::kDBusControlInterface),
        QStringLiteral("AuditEvent"), &eavesdropper, SLOT(onAudit(QString))));

    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("read-only"));

    // 1. GetAuditLog must be denied in read-only mode (requires read-audit).
    const auto deniedAudit = controlCall(QStringLiteral("GetAuditLog"), {20});
    QCOMPARE(deniedAudit.code, RoControl::ControlResultCode::Unauthorized);
    QVERIFY(deniedAudit.data.isEmpty());
    const auto checked = readFile(m_environment.filePath("authority-log"))
                             .split(QLatin1Char(' '));
    QCOMPARE(checked.size(), 2);
    QCOMPARE(checked.last(),
             QString::fromLatin1(RoControl::kPolkitActionReadAudit));

    // 2. Sanitization: pass untrusted sensitive/multiline arguments and verify
    // they are not leaked into audit records and field lengths stay bounded.
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("allow"));
    const QString secretMode =
        QStringLiteral("token=super-secret-123\r\nFAKE_LOG_ENTRY ") +
        QString(400, QLatin1Char('X'));
    const QString badDevice =
        QStringLiteral("dev-secret-456\n\t") + QString(300, QLatin1Char('Y'));

    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("read-only"));
    const auto deniedTarget = controlCall(QStringLiteral("SetFanMode"),
                                          {badDevice, QStringLiteral("auto")});
    QCOMPARE(deniedTarget.code, RoControl::ControlResultCode::Unauthorized);
    writeFile(m_environment.filePath("authority-mode"),
              QStringLiteral("allow"));

    const auto invalidModeRes =
        controlCall(QStringLiteral("SetFanMode"), {QString(), secretMode});
    QCOMPARE(invalidModeRes.code,
             RoControl::ControlResultCode::InvalidArgument);

    const auto invalidTargetRes = controlCall(
        QStringLiteral("SetFanMode"), {badDevice, QStringLiteral("auto")});
    QCOMPARE(invalidTargetRes.code,
             RoControl::ControlResultCode::InvalidTarget);

    // Process events to ensure any D-Bus signal would have been delivered.
    QTest::qWait(150);
    QCOMPARE(eavesdropper.count, 0);
    QVERIFY(internalAudit.size() >= 3);

    // 3. Authorized GetAuditLog returns sanitized entries with verified caller
    // attribution and no leaked raw secrets or control characters.
    const auto allowedAudit = controlCall(QStringLiteral("GetAuditLog"), {20});
    QVERIFY2(allowedAudit.isOk(), qPrintable(allowedAudit.message));
    const QJsonArray entries =
        allowedAudit.data.value(QStringLiteral("entries")).toArray();
    QVERIFY(entries.size() >= 3);
    for (const QJsonValue &val : entries) {
      const QJsonObject obj = val.toObject();
      const QString action = obj.value(QStringLiteral("action")).toString();
      const QString target = obj.value(QStringLiteral("target")).toString();
      const QString detail = obj.value(QStringLiteral("detail")).toString();
      const QString caller = obj.value(QStringLiteral("caller")).toString();
      QVERIFY(action.size() <= 64);
      QVERIFY(target.size() <= 128);
      QVERIFY(detail.size() <= 256);
      QVERIFY(!detail.contains(QStringLiteral("super-secret-123")));
      QVERIFY(!detail.contains(QStringLiteral("FAKE_LOG_ENTRY")));
      QVERIFY(!target.contains(QStringLiteral("dev-secret-456")));
      QVERIFY(!detail.contains(QLatin1Char('\n')));
      QVERIFY(!detail.contains(QLatin1Char('\r')));
      QVERIFY(caller.startsWith(QLatin1Char(':')) ||
              caller == QStringLiteral("unverified"));
    }

    // 4. Ring buffer cap: record > 205 entries and verify GetAuditLog stays
    // bounded at 200 entries.
    for (int i = 0; i < 205; ++i) {
      service.control1Adaptor()->SetFanMode(QString(), QStringLiteral("auto"));
    }
    const auto boundedAudit = controlCall(QStringLiteral("GetAuditLog"), {500});
    QVERIFY(boundedAudit.isOk());
    QCOMPARE(boundedAudit.data.value(QStringLiteral("count")).toInt(), 200);
    QCOMPARE(
        boundedAudit.data.value(QStringLiteral("entries")).toArray().size(),
        200);
  }

  void testAsyncAuthContinuityDisconnectAndPersistenceFailure() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString policyPath = dir.filePath(QStringLiteral("policy.conf"));
    qputenv("RO_CONTROL_POLICY_FILE", policyPath.toUtf8());
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    const auto restoreEnv = qScopeGuard([] {
      qunsetenv("RO_CONTROL_POLICY_FILE");
      qunsetenv("RO_CONTROL_MOCK_FAN_CAPABILITY");
    });

    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow 600"));
    FanController fan;
    fan.stop();
    fan.updateTemperature(48);
    RoControlDBusService service(nullptr, nullptr, nullptr, nullptr, nullptr,
                                 nullptr, &fan, nullptr, nullptr, true);
    QVERIFY(service.isRegistered());
    QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);

    // 1. Slow Polkit authorization (600 ms) must NOT block the daemon event
    // loop (thermal/safety timers keep firing smoothly).
    QTimer tickTimer;
    tickTimer.setInterval(40);
    int ticks = 0;
    QElapsedTimer gapTimer;
    qint64 maxGapMs = 0;
    gapTimer.start();
    QObject::connect(&tickTimer, &QTimer::timeout, [&] {
      maxGapMs = std::max(maxGapMs, gapTimer.restart());
      ++ticks;
    });
    tickTimer.start();

    const auto modeRes = controlCall(QStringLiteral("SetFanMode"),
                                     {QString(), QStringLiteral("balanced")});
    tickTimer.stop();
    qInfo() << "Event-loop ticks and maximum gap (ms) during 600 ms authorizer "
               "delay:"
            << ticks << maxGapMs;
    QVERIFY2(modeRes.isOk(), qPrintable(modeRes.message));
    QCOMPARE(fan.fanMode(), QStringLiteral("balanced"));
    QVERIFY2(ticks >= 6,
             qPrintable(QStringLiteral("Expected >= 6 event-loop ticks during "
                                       "600ms auth wait, got %1")
                            .arg(ticks)));
    QVERIFY2(maxGapMs < 350,
             qPrintable(QStringLiteral("Event loop stalled for %1 ms during "
                                       "async auth")
                            .arg(maxGapMs)));

    // 2. Caller disconnecting during pending Polkit auth cancels the check and
    // leaves controller state unchanged.
    const QString modePath = m_environment.filePath("authority-mode");
    const QString logPath = m_environment.filePath("authority-log");
    const QString cancelPath = m_environment.filePath("authority-cancel");
    writeFile(modePath, QStringLiteral("allow 2500"));
    QFile::remove(logPath);
    QFile::remove(cancelPath);
    QByteArray payload;
    QDataStream out(&payload, QIODevice::WriteOnly);
    out << QString::fromLatin1(RoControl::kDBusControlInterface)
        << QStringLiteral("SetFanMode")
        << QVariantList{QString(), QStringLiteral("performance")};
    QProcess client;
    client.start(QCoreApplication::applicationFilePath(),
                 {QStringLiteral("--ipc-client"),
                  QString::fromLatin1(payload.toBase64()),
                  QStringLiteral("system")});
    QVERIFY(client.waitForStarted());
    QTRY_VERIFY_WITH_TIMEOUT(readFile(logPath).contains(QString::fromLatin1(
                                 RoControl::kPolkitActionManageFan)),
                             2000);
    client.kill();
    QVERIFY(client.waitForFinished(2000));
    QTRY_VERIFY_WITH_TIMEOUT(!readFile(cancelPath).isEmpty(), 2000);
    QCOMPARE(fan.fanMode(), QStringLiteral("balanced"));

    // 3. Unwritable policy file must fail atomically and NOT report Ok.
    writeFile(modePath, QStringLiteral("allow"));
    const QString blockedPolicy =
        dir.filePath(QStringLiteral("blocked-policy"));
    QVERIFY(QDir().mkdir(blockedPolicy));
    const auto restorePolicy = qScopeGuard(
        [&] { qputenv("RO_CONTROL_POLICY_FILE", policyPath.toUtf8()); });
    qputenv("RO_CONTROL_POLICY_FILE", blockedPolicy.toUtf8());
    const auto failPersist = controlCall(QStringLiteral("SetFanMode"),
                                         {QString(), QStringLiteral("silent")});
    QCOMPARE(failPersist.code, RoControl::ControlResultCode::ProviderError);
    QVERIFY(failPersist.message.contains(QStringLiteral("persisted")));
    QCOMPARE(auditObject(audit).value(QStringLiteral("code")).toString(),
             QStringLiteral("provider_error"));

    // 4. Restoring writable policy file allows SetFanSmoothing to persist once
    // and succeed cleanly.
    qputenv("RO_CONTROL_POLICY_FILE", policyPath.toUtf8());
    const auto smoothRes = controlCall(QStringLiteral("SetFanSmoothing"),
                                       {QString(), true, 12, 6, 3});
    QVERIFY2(smoothRes.isOk(), qPrintable(smoothRes.message));
    QCOMPARE(fan.rampUpRatePercent(), 12);
    QCOMPARE(fan.rampDownRatePercent(), 6);
    QCOMPARE(fan.hysteresisTempC(), 3);
  }

  void testDefensiveInputValidationAuditCoverageAndResumeLifecycle() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString policyPath = dir.filePath(QStringLiteral("policy.conf"));
    qputenv("RO_CONTROL_POLICY_FILE", policyPath.toUtf8());
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "controllable");
    qputenv("RO_CONTROL_MOCK_POWER_CONTROL", "1");
    const auto restoreEnv = qScopeGuard([] {
      qunsetenv("RO_CONTROL_POLICY_FILE");
      qunsetenv("RO_CONTROL_MOCK_FAN_CAPABILITY");
      qunsetenv("RO_CONTROL_MOCK_POWER_CONTROL");
    });

    QProcess authority;
    const auto stopAuthority = qScopeGuard([&] { stopChild(authority); });
    startAuthority(authority, QStringLiteral("allow"));

    {
      GpuMonitor gpu;
      gpu.stop();
      FanController fan;
      fan.stop();
      PowerController power;
      RoControlDBusService service(nullptr, nullptr, &gpu, nullptr, nullptr,
                                   nullptr, &fan, &power, nullptr, true);
      QVERIFY(service.isRegistered());
      fan.updateTemperature(50);
      QSignalSpy audit(&service, &RoControlDBusService::auditEventBroadcast);

      // 1. IEEE-754 NaN and Inf power limits must fail closed with
      // InvalidArgument and emit sanitized audit records.
      const double beforeWatts = power.powerLimitW();
      for (const double badWatts : {std::numeric_limits<double>::quiet_NaN(),
                                    std::numeric_limits<double>::infinity(),
                                    -std::numeric_limits<double>::infinity()}) {
        audit.clear();
        const auto nanRes =
            controlCall(QStringLiteral("SetPowerLimit"), {QString(), badWatts});
        QCOMPARE(nanRes.code, RoControl::ControlResultCode::InvalidArgument);
        QCOMPARE(power.powerLimitW(), beforeWatts);
        QCOMPARE(audit.size(), 1);
        QCOMPARE(auditObject(audit).value(QStringLiteral("action")).toString(),
                 QStringLiteral("power.set_limit"));
        QCOMPARE(auditObject(audit).value(QStringLiteral("code")).toString(),
                 QStringLiteral("invalid_argument"));
      }

      // 2. Oversized SetFanCurve JSON (> 16 KiB) must be rejected before parse
      // and audited.
      audit.clear();
      const QString hugeCurve =
          QStringLiteral("[") + QString(17000, QLatin1Char(' ')) +
          QStringLiteral(
              "{\"temp\":40,\"speed\":40},{\"temp\":80,\"speed\":90}]");
      const auto hugeRes =
          controlCall(QStringLiteral("SetFanCurve"), {QString(), hugeCurve});
      QCOMPARE(hugeRes.code, RoControl::ControlResultCode::InvalidArgument);
      QCOMPARE(audit.size(), 1);
      QCOMPARE(auditObject(audit).value(QStringLiteral("action")).toString(),
               QStringLiteral("fan.set_curve"));
      QCOMPARE(auditObject(audit).value(QStringLiteral("code")).toString(),
               QStringLiteral("invalid_argument"));

      // 3. Unknown fan curve preset must be rejected (no silent fallback) and
      // must NOT echo untrusted preset input into audit records.
      audit.clear();
      const auto curveBefore = fan.customCurvePoints();
      const auto badPreset =
          controlCall(QStringLiteral("ApplyFanCurvePreset"),
                      {QString(), QStringLiteral("unknown-secret-preset-999")});
      QCOMPARE(badPreset.code, RoControl::ControlResultCode::InvalidArgument);
      QCOMPARE(fan.customCurvePoints(), curveBefore);
      QCOMPARE(audit.size(), 1);
      QCOMPARE(auditObject(audit).value(QStringLiteral("code")).toString(),
               QStringLiteral("invalid_argument"));
      QVERIFY(!auditObject(audit)
                   .value(QStringLiteral("detail"))
                   .toString()
                   .contains(QStringLiteral("unknown-secret-preset-999")));

      // 4. Unknown fan target on SetFanSmoothing must fail closed with
      // InvalidTarget and record a sanitized invalid_target audit entry.
      audit.clear();
      const auto badTargetSmooth = controlCall(
          QStringLiteral("SetFanSmoothing"),
          {QStringLiteral("unknown-fan-secret-777"), true, 15, 5, 2});
      QCOMPARE(badTargetSmooth.code,
               RoControl::ControlResultCode::InvalidTarget);
      QCOMPARE(audit.size(), 1);
      QCOMPARE(auditObject(audit).value(QStringLiteral("target")).toString(),
               QStringLiteral("invalid_target"));
      QVERIFY(!auditObject(audit)
                   .value(QStringLiteral("detail"))
                   .toString()
                   .contains(QStringLiteral("unknown-fan-secret-777")));

      // 5. Symlink policy target must be refused fail-closed without modifying
      // the symlink destination.
      const QString victimFile = dir.filePath(QStringLiteral("victim.conf"));
      writeFile(victimFile, QStringLiteral("DO_NOT_OVERWRITE"));
      const QString symlinkPolicy =
          dir.filePath(QStringLiteral("symlink-policy.conf"));
      QVERIFY(QFile::link(victimFile, symlinkPolicy));
      QVERIFY(!RoControl::PolicyStore(symlinkPolicy).openSettings());
      qputenv("RO_CONTROL_POLICY_FILE", symlinkPolicy.toUtf8());
      audit.clear();
      const auto symRes = controlCall(QStringLiteral("SetFanMode"),
                                      {QString(), QStringLiteral("balanced")});
      QCOMPARE(symRes.code, RoControl::ControlResultCode::ProviderError);
      QCOMPARE(readFile(victimFile), QStringLiteral("DO_NOT_OVERWRITE"));
      QCOMPARE(auditObject(audit).value(QStringLiteral("code")).toString(),
               QStringLiteral("provider_error"));
      qputenv("RO_CONTROL_POLICY_FILE", policyPath.toUtf8());

      // 6. systemd-logind PrepareForSleep(false) signal on the system bus must
      // trigger GpuMonitor::handleSystemResume() and bump telemetry generation.
      const quint64 genBefore = gpu.metrics()
                                    .value(QStringLiteral("meta"))
                                    .toMap()
                                    .value(QStringLiteral("generation"))
                                    .toULongLong();
      const auto busAddr = qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS");
      auto loginBus = QDBusConnection::connectToBus(
          busAddr, QStringLiteral("mock-logind-resume"));
      const auto disconnectLogin = qScopeGuard([] {
        QDBusConnection::disconnectFromBus(
            QStringLiteral("mock-logind-resume"));
      });
      QVERIFY(loginBus.isConnected());
      QVERIFY(
          loginBus.registerService(QStringLiteral("org.freedesktop.login1")));
      QDBusMessage resumeSig = QDBusMessage::createSignal(
          QStringLiteral("/org/freedesktop/login1"),
          QStringLiteral("org.freedesktop.login1.Manager"),
          QStringLiteral("PrepareForSleep"));
      resumeSig << false;
      const QString authorityMode = m_environment.filePath("authority-mode");
      const QString authorityLog = m_environment.filePath("authority-log");
      writeFile(authorityMode, QStringLiteral("allow 600"));
      QFile::remove(authorityLog);
      bool resumeSent = false;
      QTimer resumeTimer;
      QObject::connect(&resumeTimer, &QTimer::timeout, [&] {
        if (!readFile(authorityLog)
                 .contains(
                     QString::fromLatin1(RoControl::kPolkitActionManageFan))) {
          return;
        }
        resumeTimer.stop();
        resumeSent = loginBus.send(resumeSig);
      });
      resumeTimer.start(10);
      const int beforeRamp = fan.rampUpRatePercent();
      const auto stale = controlCall(QStringLiteral("SetFanSmoothing"),
                                     {QString(), true, 17, 5, 2});
      QVERIFY(resumeSent);
      QCOMPARE(stale.code, RoControl::ControlResultCode::InvalidTarget);
      QCOMPARE(fan.rampUpRatePercent(), beforeRamp);
      writeFile(authorityMode, QStringLiteral("allow"));
      QTRY_VERIFY_WITH_TIMEOUT(gpu.metrics()
                                       .value(QStringLiteral("meta"))
                                       .toMap()
                                       .value(QStringLiteral("generation"))
                                       .toULongLong() > genBefore,
                               1500);
    }

    // 7. Read-only (telemetry_only) fan targets must reject ResetFanCurve,
    // SetFanSmoothing, and SetThermalThreshold consistently with Unsupported
    // and record an audit entry for each rejected mutation.
    qputenv("RO_CONTROL_MOCK_FAN_CAPABILITY", "telemetry_only");
    FanController roFan;
    roFan.stop();
    RoControlDBusService roService(nullptr, nullptr, nullptr, nullptr, nullptr,
                                   nullptr, &roFan, nullptr, nullptr, true);
    QVERIFY(roService.isRegistered());
    QSignalSpy roAudit(&roService, &RoControlDBusService::auditEventBroadcast);

    for (const auto &[method, args] : QList<QPair<QString, QVariantList>>{
             {QStringLiteral("ResetFanCurve"), {QString()}},
             {QStringLiteral("SetFanSmoothing"), {QString(), true, 15, 5, 2}},
             {QStringLiteral("SetThermalThreshold"), {QString(), 85}}}) {
      roAudit.clear();
      const auto res = controlCall(method, args);
      QCOMPARE(res.code, RoControl::ControlResultCode::Unsupported);
      QCOMPARE(roAudit.size(), 1);
      QCOMPARE(auditObject(roAudit).value(QStringLiteral("code")).toString(),
               QStringLiteral("unsupported"));
    }
  }
};

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (app.arguments().size() == 4 &&
      app.arguments().at(1) == QStringLiteral("--ipc-client")) {
    return runIpcClient(app.arguments());
  }
  if (app.arguments().value(1) == QStringLiteral("--bridge")) {
    RoControl::ControlClient client(nullptr, true);
    RoControlSessionBridge bridge(&client);
    if (!bridge.isRegistered()) {
      return 1;
    }
    // Once this is answered, so is the read that the bridge begins with.
    client.getFanStatusAsync({}, &app, [](const RoControl::ControlResult &) {
      puts(qPrintable(QDBusConnection::systemBus().baseService()));
      fflush(stdout);
    });
    return app.exec();
  }
  if (app.arguments().value(1) == QStringLiteral("--power-profiles")) {
    TestPowerProfiles provider;
    auto bus = QDBusConnection::systemBus();
    if (!bus.registerVirtualObject(
            QStringLiteral("/org/freedesktop/UPower/PowerProfiles"),
            &provider) ||
        !bus.registerService(
            QStringLiteral("org.freedesktop.UPower.PowerProfiles")))
      return 1;
    puts("ready");
    fflush(stdout);
    return app.exec();
  }
  if (app.arguments().value(1) == QStringLiteral("--authority")) {
    TestAuthority authority(app.arguments().value(2));
    auto bus = QDBusConnection::systemBus();
    if (!bus.registerVirtualObject(
            QStringLiteral("/org/freedesktop/PolicyKit1/Authority"),
            &authority) ||
        !bus.registerService(QStringLiteral("org.freedesktop.PolicyKit1"))) {
      return 1;
    }
    puts("ready");
    fflush(stdout);
    return app.exec();
  }
  TestDBusService tests;
  return QTest::qExec(&tests, argc, argv);
}
#include "test_dbus_service.moc"
