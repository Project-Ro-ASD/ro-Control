// Two-process Control1 owner handover (ROC-STAB-001).
//
// A reply sent by a Control1 owner that has since lost the bus name must not
// be reported as the current service's result. Each scenario runs real owner
// processes on a private dbus-daemon: owner A holds the name, owner B waits in
// the name queue. When A receives a request it releases the name, waits until
// B owns it, and only then answers, so the client always sees the reply after
// the owner change.

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <cstdio>
#include <memory>

#include "backend/system/controlclient.h"
#include "backend/system/controltypes.h"
#include "backend/system/gamemodestatus.h"

namespace {

const char kFixtureService[] = "io.github.ProjectRoASD.OwnerHandoverFixture";

QString replyJson(const QString &tag) {
  QJsonObject data;
  data.insert(QStringLiteral("owner"), tag);
  QJsonObject object;
  object.insert(QStringLiteral("code"), QStringLiteral("ok"));
  object.insert(QStringLiteral("message"), tag);
  object.insert(QStringLiteral("data"), data);
  return QString::fromUtf8(
      QJsonDocument(object).toJson(QJsonDocument::Compact));
}

} // namespace

// Control1 owner run in a child process. With releaseOnCall, the first
// request makes it give up the name and answer only once another connection
// owns it.
class OwnerControl1 : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.ProjectRoASD.rocontrol.Control1")

public:
  OwnerControl1(QString tag, bool releaseOnCall)
      : m_tag(std::move(tag)), m_releaseOnCall(releaseOnCall) {}

public slots:
  QString GetFanCapabilities(const QString &) { return replyJson(m_tag); }
  QString GetFanStatus(const QString &) { return answer(); }
  QString GetPowerStatus(const QString &) { return replyJson(m_tag); }
  QString GetAuditLog(int) { return answer(); }

private:
  QString answer() {
    if (!m_releaseOnCall || m_released)
      return replyJson(m_tag);
    m_released = true;
    setDelayedReply(true);
    const auto request = message();
    auto bus = connection();
    const auto service = QString::fromLatin1(kFixtureService);
    bus.interface()->unregisterService(service);

    auto *poll = new QTimer(this);
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    connect(poll, &QTimer::timeout, this,
            [this, poll, clock, request, bus, service]() mutable {
              const auto owner = bus.interface()->serviceOwner(service);
              const bool replaced = owner.isValid() &&
                                    !owner.value().isEmpty() &&
                                    owner.value() != bus.baseService();
              if (!replaced && clock->elapsed() < 5000)
                return;
              poll->stop();
              poll->deleteLater();
              bus.send(request.createReply(replyJson(m_tag)));
            });
    poll->start(10);
    return {};
  }

  QString m_tag;
  bool m_releaseOnCall = false;
  bool m_released = false;
};

static int runOwner(const QStringList &arguments) {
  // --owner <tag> <own|queue> <release|plain>
  const auto tag = arguments.value(2);
  const bool queue = arguments.value(3) == QStringLiteral("queue");
  const bool release = arguments.value(4) == QStringLiteral("release");
  auto bus = QDBusConnection::sessionBus();
  if (!bus.isConnected())
    return 2;
  OwnerControl1 owner(tag, release);
  if (!bus.registerObject(QString::fromLatin1(RoControl::kDBusObjectPath),
                          &owner, QDBusConnection::ExportAllSlots))
    return 3;
  const auto reply = bus.interface()->registerService(
      QString::fromLatin1(kFixtureService),
      queue ? QDBusConnectionInterface::QueueService
            : QDBusConnectionInterface::DontQueueService,
      QDBusConnectionInterface::DontAllowReplacement);
  const auto expected = queue ? QDBusConnectionInterface::ServiceQueued
                              : QDBusConnectionInterface::ServiceRegistered;
  if (!reply.isValid() || reply.value() != expected)
    return 4;
  std::puts("ready");
  std::fflush(stdout);
  return QCoreApplication::exec();
}

class GameModeFixture : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "com.feralinteractive.GameMode")
public:
  int status = 0;
  bool deny = false;

public slots:
  int QueryStatus(int pid) {
    if (deny) {
      sendErrorReply(QDBusError::AccessDenied, QStringLiteral("fixture"));
      return -1;
    }
    return pid == QCoreApplication::applicationPid() ? status : -1;
  }
};

class TestControlOwnerHandover : public QObject {
  Q_OBJECT

  QTemporaryDir m_environment;
  QProcess m_bus;
  std::vector<std::unique_ptr<QProcess>> m_owners;

  bool startOwner(const QString &tag, bool queue, bool release) {
    auto process = std::make_unique<QProcess>();
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process->start(
        QCoreApplication::applicationFilePath(),
        {QStringLiteral("--owner"), tag,
         queue ? QStringLiteral("queue") : QStringLiteral("own"),
         release ? QStringLiteral("release") : QStringLiteral("plain")});
    if (!process->waitForStarted() || !process->waitForReadyRead(10000))
      return false;
    const bool ready = process->readLine().trimmed() == "ready";
    m_owners.push_back(std::move(process));
    return ready;
  }

  // Starts A (current owner, hands over on its first request) and B (queued).
  bool startHandoverPair() {
    return startOwner(QStringLiteral("A"), false, true) &&
           startOwner(QStringLiteral("B"), true, false);
  }

  static void waitConnected(RoControl::ControlClient &client) {
    client.probeConnection();
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(),
                              QStringLiteral("connected"), 10000);
  }

private slots:
  void initTestCase() {
    QVERIFY(m_environment.isValid());
    const auto config = m_environment.filePath(QStringLiteral("bus.conf"));
    QFile file(config);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(
        QStringLiteral("<busconfig><type>session</type>"
                       "<listen>unix:tmpdir=%1</listen>"
                       "<policy context='default'><allow send_destination='*'/>"
                       "<allow receive_sender='*'/><allow own='*'/>"
                       "</policy></busconfig>")
            .arg(m_environment.path())
            .toUtf8());
    file.close();
    m_bus.start(QStringLiteral("dbus-daemon"),
                {QStringLiteral("--nofork"),
                 QStringLiteral("--print-address=1"),
                 QStringLiteral("--config-file=") + config});
    if (!m_bus.waitForStarted())
      QSKIP("dbus-daemon is not available");
    QVERIFY(m_bus.waitForReadyRead(10000));
    const auto address = m_bus.readLine().trimmed();
    QVERIFY(!address.isEmpty());
    qputenv("DBUS_SESSION_BUS_ADDRESS", address);
    qputenv("RO_CONTROL_DBUS_SERVICE", kFixtureService);
    QVERIFY(QDBusConnection::sessionBus().isConnected());
  }

  void cleanup() {
    for (auto &process : m_owners) {
      process->terminate();
      if (!process->waitForFinished(3000)) {
        process->kill();
        process->waitForFinished(3000);
      }
    }
    m_owners.clear();
    auto *interface = QDBusConnection::sessionBus().interface();
    QTRY_VERIFY(
        !interface->isServiceRegistered(QString::fromLatin1(kFixtureService))
             .value());
  }

  void gameModeReadOnlyStatus() {
    const auto busAddress =
        QString::fromUtf8(qgetenv("DBUS_SESSION_BUS_ADDRESS"));
    auto provider = QDBusConnection::connectToBus(
        busAddress, QStringLiteral("game-fixture"));
    auto bus = QDBusConnection::sessionBus();
    const auto path = QStringLiteral("/com/feralinteractive/GameMode");
    const auto service = QStringLiteral("com.feralinteractive.GameMode");
    RoControl::GameModeStatus status(nullptr, bus);

    status.refresh();
    QTRY_VERIFY(status.state() == QStringLiteral("not_detected") ||
                status.state() == QStringLiteral("unreachable"));
    QVERIFY(provider.registerService(service));
    GameModeFixture fixture;
    QVERIFY(provider.registerObject(path, &fixture,
                                    QDBusConnection::ExportAllSlots));
    const QList<QPair<int, QString>> states{{0, QStringLiteral("available")},
                                            {1, QStringLiteral("external")},
                                            {2, QStringLiteral("registered")},
                                            {-1, QStringLiteral("error")},
                                            {99, QStringLiteral("unknown")}};
    for (const auto &[value, expected] : states) {
      fixture.status = value;
      status.refresh();
      QTRY_COMPARE(status.state(), expected);
    }
    fixture.deny = true;
    status.refresh();
    QTRY_COMPARE(status.state(), QStringLiteral("denied"));
    QVERIFY(provider.unregisterService(service));
    QTRY_COMPARE(status.state(), QStringLiteral("unknown"));
    provider.unregisterObject(path);
    QDBusConnection::disconnectFromBus(QStringLiteral("game-fixture"));
  }

  void thermalSeverityAndLegacyCompatibility() {
    const auto busAddress =
        QString::fromUtf8(qgetenv("DBUS_SESSION_BUS_ADDRESS"));
    auto provider = QDBusConnection::connectToBus(
        busAddress, QStringLiteral("thermal-fixture"));
    QVERIFY(provider.registerService(QString::fromLatin1(kFixtureService)));
    RoControl::ControlClient client(nullptr, false, true);
    QSignalSpy legacy(&client, &RoControl::ControlClient::thermalAlertReceived);
    QSignalSpy desktop(&client,
                       &RoControl::ControlClient::desktopThermalAlertReceived);
    auto send = [&](const QString &name, QVariantList args) {
      auto signal = QDBusMessage::createSignal(
          QString::fromLatin1(RoControl::kDBusObjectPath),
          QString::fromLatin1(RoControl::kDBusControlInterface), name);
      signal.setArguments(args);
      return provider.send(signal);
    };
    const QVariantList args{QStringLiteral("GPU"), 90, 85};
    QVERIFY(send(QStringLiteral("ThermalAlert"), args));
    QTRY_COMPARE(desktop.size(), 1);
    QCOMPARE(desktop.at(0).at(3).toString(), QString());
    auto detailed = args;
    detailed.append(QStringLiteral("critical"));
    QVERIFY(send(QStringLiteral("ThermalAlertDetailed"), detailed));
    QVERIFY(send(QStringLiteral("ThermalAlert"), args));
    QTRY_COMPARE(legacy.size(), 2);
    QCOMPARE(desktop.size(), 2);
    QCOMPARE(desktop.at(1).at(3).toString(), QStringLiteral("critical"));
    QVERIFY(provider.unregisterService(QString::fromLatin1(kFixtureService)));
    QDBusConnection::disconnectFromBus(QStringLiteral("thermal-fixture"));
  }

  void cleanupTestCase() {
    if (m_bus.state() != QProcess::NotRunning) {
      m_bus.terminate();
      m_bus.waitForFinished(3000);
    }
  }

  // Blocking request: the stale owner's reply arrives after the name moved.
  void testBlockingReplyFromReplacedOwnerIsRejected() {
    QVERIFY(startHandoverPair());
    RoControl::ControlClient client(nullptr, false, true);
    waitConnected(client);
    QStringList states;
    connect(&client, &RoControl::ControlClient::connectionStateChanged, this,
            [&] { states.append(client.connectionState()); });

    const auto stale = client.getAuditLog(5);
    QVERIFY2(stale.code == RoControl::ControlResultCode::ServiceUnavailable,
             qPrintable(QStringLiteral("code=%1 message=%2")
                            .arg(RoControl::resultCodeToString(stale.code),
                                 stale.message)));
    QVERIFY(stale.message.contains(QStringLiteral("owner changed")));

    QTRY_VERIFY_WITH_TIMEOUT(states.contains(QStringLiteral("reconnecting")) &&
                                 client.connectionState() ==
                                     QStringLiteral("connected"),
                             10000);
    const auto current = client.getAuditLog(5);
    QVERIFY2(current.isOk(),
             qPrintable(QStringLiteral("code=%1 message=%2")
                            .arg(RoControl::resultCodeToString(current.code),
                                 current.message)));
    QCOMPARE(current.message, QStringLiteral("B"));
  }

  // Cached async read: the in-flight request belongs to the old owner.
  void testAsyncReadFromReplacedOwnerIsRejected() {
    QVERIFY(startHandoverPair());
    RoControl::ControlClient client(nullptr, false, true);
    waitConnected(client);

    bool received = false;
    RoControl::ControlResult stale;
    client.getFanStatusAsync(QString(), this,
                             [&](const RoControl::ControlResult &result) {
                               received = true;
                               stale = result;
                             });
    QTRY_VERIFY_WITH_TIMEOUT(received, 10000);
    QVERIFY2(stale.code == RoControl::ControlResultCode::ServiceUnavailable,
             qPrintable(QStringLiteral("code=%1 message=%2")
                            .arg(RoControl::resultCodeToString(stale.code),
                                 stale.message)));
    QCOMPARE(client.inFlightReadCount(), 0);

    // The rejected result is not cached: the next read reaches owner B.
    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(),
                              QStringLiteral("connected"), 10000);
    received = false;
    RoControl::ControlResult current;
    client.getFanStatusAsync(QString(), this,
                             [&](const RoControl::ControlResult &result) {
                               received = true;
                               current = result;
                             });
    QTRY_VERIFY_WITH_TIMEOUT(received, 10000);
    QVERIFY(current.isOk());
    QCOMPARE(current.message, QStringLiteral("B"));
  }

  // Audit summary: async request whose owner changes before the reply.
  void testAuditSummaryFromReplacedOwnerIsRejected() {
    QVERIFY(startHandoverPair());
    RoControl::ControlClient client(nullptr, false, true);
    waitConnected(client);

    QList<RoControl::ControlResult> summaries;
    connect(&client, &RoControl::ControlClient::auditSummaryReceived, this,
            [&](const RoControl::ControlResult &result) {
              summaries.append(result);
            });
    client.requestAuditSummary();
    QTRY_COMPARE_WITH_TIMEOUT(summaries.size(), 1, 10000);
    QVERIFY2(summaries.first().code ==
                 RoControl::ControlResultCode::ServiceUnavailable,
             qPrintable(summaries.first().message));

    QTRY_COMPARE_WITH_TIMEOUT(client.connectionState(),
                              QStringLiteral("connected"), 10000);
    client.requestAuditSummary();
    QTRY_COMPARE_WITH_TIMEOUT(summaries.size(), 2, 10000);
    QVERIFY(summaries.last().isOk());
    QCOMPARE(summaries.last().message, QStringLiteral("B"));
  }
};

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (app.arguments().value(1) == QStringLiteral("--owner"))
    return runOwner(app.arguments());
  TestControlOwnerHandover test;
  return QTest::qExec(&test, argc, argv);
}

#include "test_control_owner_handover.moc"
