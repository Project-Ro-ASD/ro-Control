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
#include <QDBusMetaType>
#include <QDBusUnixFileDescriptor>
#include <QDir>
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

#ifdef Q_OS_LINUX
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "backend/monitor/processmonitor.h"
#include "backend/power/applicationprofilemanager.h"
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
  qint64 observedPid = 0;
  int processQueries = 0;

public slots:
  int QueryStatusByPIDFd(const QDBusUnixFileDescriptor &caller,
                         const QDBusUnixFileDescriptor &target) {
    ++processQueries;
    if (pidForDescriptor(caller) != QCoreApplication::applicationPid())
      return -1;
    observedPid = pidForDescriptor(target);
    return observedPid > 0 ? status : -1;
  }

  int QueryStatus(int pid) {
    if (deny) {
      sendErrorReply(QDBusError::AccessDenied, QStringLiteral("fixture"));
      return -1;
    }
    return pid == QCoreApplication::applicationPid() ? status : -1;
  }

private:
  static qint64 pidForDescriptor(const QDBusUnixFileDescriptor &descriptor) {
    QFile info(QStringLiteral("/proc/self/fdinfo/%1")
                   .arg(descriptor.fileDescriptor()));
    if (!info.open(QIODevice::ReadOnly))
      return 0;
    for (const auto &line : info.readAll().split('\n'))
      if (line.startsWith("Pid:"))
        return line.sliced(4).trimmed().toLongLong();
    return 0;
  }
};

class PowerProfilesHoldFixture : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.UPower.PowerProfiles")
  Q_PROPERTY(QString ActiveProfile READ activeProfile)
  Q_PROPERTY(QList<QVariantMap> Profiles READ profiles)
  Q_PROPERTY(QList<QVariantMap> ActiveProfileHolds READ activeProfileHolds)

public:
  struct HoldEntry {
    QString profile;
    QString reason;
    QString appId;
    bool external = false;
  };

  QString baseProfile = QStringLiteral("balanced");
  QStringList advertisedProfiles{QStringLiteral("power-saver"),
                                 QStringLiteral("balanced"),
                                 QStringLiteral("performance")};
  QHash<uint, HoldEntry> holds;
  uint nextCookie = 100;
  int releaseCalls = 0;

  QString activeProfile() const {
    bool hasPowerSaver = false;
    bool hasPerformance = false;
    bool hasBalanced = false;
    for (const auto &entry : holds) {
      if (entry.profile == QStringLiteral("power-saver"))
        hasPowerSaver = true;
      else if (entry.profile == QStringLiteral("performance"))
        hasPerformance = true;
      else if (entry.profile == QStringLiteral("balanced"))
        hasBalanced = true;
    }
    if (hasPowerSaver)
      return QStringLiteral("power-saver");
    if (hasPerformance)
      return QStringLiteral("performance");
    if (hasBalanced)
      return QStringLiteral("balanced");
    return baseProfile;
  }

  QList<QVariantMap> profiles() const {
    QList<QVariantMap> out;
    for (const QString &p : advertisedProfiles)
      out.append({{QStringLiteral("Profile"), p},
                  {QStringLiteral("Driver"), QStringLiteral("fixture")}});
    return out;
  }

  QList<QVariantMap> activeProfileHolds() const {
    QList<QVariantMap> out;
    for (auto it = holds.cbegin(); it != holds.cend(); ++it) {
      out.append({{QStringLiteral("Profile"), it.value().profile},
                  {QStringLiteral("Reason"), it.value().reason},
                  {QStringLiteral("ApplicationId"), it.value().appId}});
    }
    return out;
  }

  void simulateManualUserChange(const QString &newBase, QDBusConnection &conn) {
    baseProfile = newBase;
    QList<uint> released;
    for (auto it = holds.begin(); it != holds.end();) {
      if (!it.value().external) {
        released.append(it.key());
        it = holds.erase(it);
      } else {
        ++it;
      }
    }
    for (uint cookie : released) {
      auto sig = QDBusMessage::createSignal(
          QStringLiteral("/org/freedesktop/UPower/PowerProfiles"),
          QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
          QStringLiteral("ProfileReleased"));
      sig << cookie;
      conn.send(sig);
    }
  }

public slots:
  uint HoldProfile(const QString &profile, const QString &reason,
                   const QString &applicationId) {
    if (!advertisedProfiles.contains(profile)) {
      sendErrorReply(QDBusError::InvalidArgs,
                     QStringLiteral("Unsupported profile"));
      return 0;
    }
    const uint cookie = ++nextCookie;
    holds.insert(cookie, {profile, reason, applicationId, false});
    return cookie;
  }

  void ReleaseProfile(uint cookie) {
    ++releaseCalls;
    holds.remove(cookie);
  }
};

static void writeSimulatedProcEntry(const QString &procRoot, int pid,
                                    const QString &comm, qint64 startTicks,
                                    const QByteArray &environData,
                                    const QByteArray &cgroupData,
                                    const QByteArray &cmdlineData) {
  QDir dir(QStringLiteral("%1/%2").arg(procRoot).arg(pid));
  QVERIFY(dir.mkpath(QStringLiteral(".")));
  auto writeFile = [&](const QString &name, const QByteArray &bytes) {
    QFile f(dir.filePath(name));
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(bytes), bytes.size());
  };
  // 19 fields before starttime (field 22 => index 19 after "(comm) ").
  QByteArray statLine = QByteArray::number(pid) + " (" + comm.toUtf8() + ") S ";
  for (int i = 0; i < 18; ++i)
    statLine += "0 ";
  statLine += QByteArray::number(startTicks) + " 0 0\n";
  writeFile(QStringLiteral("stat"), statLine);
#ifdef Q_OS_LINUX
  writeFile(QStringLiteral("uid"),
            QByteArray::number(static_cast<uint>(geteuid())));
#else
  writeFile(QStringLiteral("uid"), QByteArrayLiteral("0"));
#endif
  writeFile(QStringLiteral("environ"), environData);
  writeFile(QStringLiteral("cgroup"), cgroupData);
  writeFile(QStringLiteral("cmdline"), cmdlineData);
}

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
#ifdef Q_OS_LINUX
    const auto pid = QCoreApplication::applicationPid();
    const auto startTime =
        ProcessMonitor::currentIdentity(static_cast<int>(pid));
    QVERIFY(startTime > 0);
    fixture.status = 2;
    status.inspectProcess(static_cast<int>(pid), startTime + 1);
    QCOMPARE(status.state(), QStringLiteral("unknown"));
    QCOMPARE(fixture.processQueries, 0);
    bool supportsPidfd = false;
#ifdef SYS_pidfd_open
    const auto fd = static_cast<int>(syscall(SYS_pidfd_open, pid, 0U));
    if (fd >= 0) {
      ::close(fd);
      supportsPidfd = bus.connectionCapabilities().testFlag(
          QDBusConnection::UnixFileDescriptorPassing);
    }
#endif
    status.inspectProcess(static_cast<int>(pid), startTime);
    if (supportsPidfd) {
      QTRY_COMPARE(status.state(), QStringLiteral("registered"));
      QCOMPARE(fixture.processQueries, 1);
      QCOMPARE(fixture.observedPid, pid);
      qInfo("GameMode fixture received the verified process descriptor.");
    } else {
      QTRY_COMPARE(status.state(), QStringLiteral("incompatible"));
      QCOMPARE(fixture.processQueries, 0);
    }
#endif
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

  void applicationDiscoveryRequiresVerifiedIdentity() {
    QTemporaryDir fakeProc;
    QVERIFY(fakeProc.isValid());
    const QString root = fakeProc.path();

    writeSimulatedProcEntry(
        root, 4100, QStringLiteral(" game.exe "), 91000,
        QByteArrayLiteral("STEAM_COMPAT_APP_ID=1091500\0"
                          "STEAM_COMPAT_DATA_PATH=/pfx\0"),
        QByteArrayLiteral("0::/user.slice/app.slice/steam.scope\n"),
        QByteArrayLiteral("proton\0waitforexitandrun\0game.exe\0"));
    writeSimulatedProcEntry(
        root, 4101, QStringLiteral("portal2_linux"), 91005,
        QByteArrayLiteral("SteamAppId=620\0"),
        QByteArrayLiteral("0::/user.slice/app.slice/steam.scope\n"),
        QByteArrayLiteral("./portal2_linux\0"));
    writeSimulatedProcEntry(
        root, 4102, QStringLiteral("prismlauncher"), 91010,
        QByteArrayLiteral("FLATPAK_ID=org.prismlauncher.PrismLauncher\0"),
        QByteArrayLiteral("0::/user.slice\n"),
        QByteArrayLiteral("prismlauncher\0"));
    writeSimulatedProcEntry(
        root, 4103, QStringLiteral("blender"), 91015,
        QByteArrayLiteral("PATH=/usr/bin\0"),
        QByteArrayLiteral("0::/user.slice/user-1000.slice/user@1000.service/"
                          "app.slice/app-org.blender.Blender-1a2b3c4d.scope\n"),
        QByteArrayLiteral("/usr/bin/blender\0"));
    writeSimulatedProcEntry(
        root, 4104, QStringLiteral("cyberpunk2077"), 91020,
        QByteArrayLiteral("WINEPREFIX=/home/user/.wine\0"),
        QByteArrayLiteral("0::/user.slice/session-2.scope\n"),
        QByteArrayLiteral("wine64\0cyberpunk2077.exe\0"));

    const auto proton =
        RoControl::ApplicationProfileManager::inspectProcessIdentity(
            4100, 91000, QStringLiteral("game.exe"), root);
    QVERIFY(proton.identityVerified);
    QCOMPARE(proton.appId, QStringLiteral("steam:app:1091500"));
    QCOMPARE(proton.sourceKind, QStringLiteral("proton_game"));

    const auto reusedPid =
        RoControl::ApplicationProfileManager::inspectProcessIdentity(
            4100, 91001, QStringLiteral("game.exe"), root);
    QVERIFY(!reusedPid.identityVerified);

    const auto nativeSteam =
        RoControl::ApplicationProfileManager::inspectProcessIdentity(
            4101, 91005, QStringLiteral("portal2_linux"), root);
    QVERIFY(nativeSteam.identityVerified);
    QCOMPARE(nativeSteam.appId, QStringLiteral("steam:app:620"));
    QCOMPARE(nativeSteam.sourceKind, QStringLiteral("steam_game"));

    const auto flatpak =
        RoControl::ApplicationProfileManager::inspectProcessIdentity(
            4102, 91010, QStringLiteral("prismlauncher"), root);
    QVERIFY(flatpak.identityVerified);
    QCOMPARE(flatpak.appId,
             QStringLiteral("flatpak:org.prismlauncher.PrismLauncher"));
    QCOMPARE(flatpak.sourceKind, QStringLiteral("flatpak_app"));

    const auto desktop =
        RoControl::ApplicationProfileManager::inspectProcessIdentity(
            4103, 91015, QStringLiteral("blender"), root);
    QVERIFY(desktop.identityVerified);
    QCOMPARE(desktop.appId, QStringLiteral("desktop:org.blender.Blender"));
    QCOMPARE(desktop.sourceKind, QStringLiteral("desktop_app"));

    // Process name or raw WINEPREFIX alone must stay read-only/unverified.
    const auto unverified =
        RoControl::ApplicationProfileManager::inspectProcessIdentity(
            4104, 91020, QStringLiteral("cyberpunk2077"), root);
    QVERIFY(!unverified.identityVerified);
    QCOMPARE(unverified.sourceKind, QStringLiteral("wine_unverified"));
    QVERIFY(!RoControl::ApplicationProfileManager::isValidVerifiedAppId(
        QStringLiteral("cyberpunk2077")));
  }

  void applicationProfileHoldLifecycleAndSafetyPriority() {
    qDBusRegisterMetaType<QList<QVariantMap>>();
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString procRoot = tempDir.filePath(QStringLiteral("proc"));
    const QString settingsPath =
        tempDir.filePath(QStringLiteral("app-profiles.ini"));

    writeSimulatedProcEntry(procRoot, 5100, QStringLiteral("game.exe"), 77001,
                            QByteArrayLiteral("STEAM_COMPAT_APP_ID=1091500\0"
                                              "STEAM_COMPAT_DATA_PATH=/pfx\0"),
                            QByteArrayLiteral("0::/user.slice\n"),
                            QByteArrayLiteral("proton\0game.exe\0"));
    writeSimulatedProcEntry(
        procRoot, 5200, QStringLiteral("eco-reader"), 77002,
        QByteArrayLiteral("FLATPAK_ID=org.example.EcoReader\0"),
        QByteArrayLiteral("0::/user.slice\n"),
        QByteArrayLiteral("eco-reader\0"));

    const auto busAddress =
        QString::fromUtf8(qgetenv("DBUS_SESSION_BUS_ADDRESS"));
    auto providerConn = QDBusConnection::connectToBus(
        busAddress, QStringLiteral("ppd-hold-fixture"));
    auto clientBus = QDBusConnection::sessionBus();
    const auto ppdService =
        QStringLiteral("org.freedesktop.UPower.PowerProfiles");
    const auto ppdPath =
        QStringLiteral("/org/freedesktop/UPower/PowerProfiles");

    RoControl::ApplicationProfileManager manager(
        nullptr, clientBus, settingsPath, procRoot,
        RoControl::ApplicationProfileManager::HoldMode::Fixture);
    // Auto-apply must default to false.
    RoControl::ApplicationProfileManager observer(nullptr, clientBus,
                                                  settingsPath, procRoot);
    observer.setAutoApplyEnabled(true);
    QVERIFY(!observer.autoApplyEnabled());
    observer.requestHoldForApplication(QStringLiteral("steam:app:1091500"),
                                       5100, 77001);
    QCOMPARE(observer.lastOperationCode(), QStringLiteral("hold_unsupported"));

    QVERIFY(!manager.autoApplyEnabled());
    QVERIFY(manager.acOnlyPerformance());

    // Provider absent initially.
    manager.refreshProvider();
    QTRY_VERIFY(!manager.requestInFlight());
    QVERIFY(!manager.providerAvailable());

    PowerProfilesHoldFixture fixture;
    // Inject an external client's hold that ro-Control does not own.
    fixture.holds.insert(7, {QStringLiteral("balanced"),
                             QStringLiteral("external session"),
                             QStringLiteral("org.external.Client"), true});
    // Start without 'performance' to verify unsupported profile rejection.
    fixture.advertisedProfiles = {QStringLiteral("power-saver"),
                                  QStringLiteral("balanced")};
    QVERIFY(
        providerConn.registerObject(ppdPath, &fixture,
                                    QDBusConnection::ExportAllSlots |
                                        QDBusConnection::ExportAllProperties));
    QVERIFY(providerConn.registerService(ppdService));

    manager.refreshProvider();
    QTRY_VERIFY(manager.providerAvailable() && manager.holdSupported() &&
                !manager.requestInFlight());
    QCOMPARE(manager.externalHoldCount(), 1);

    QVERIFY(manager.setApplicationRule(
        QStringLiteral("steam:app:1091500"), QStringLiteral("Test Game"),
        QStringLiteral("gaming"), QString(), true, true, false));
    manager.requestHoldForApplication(QStringLiteral("steam:app:1091500"), 5100,
                                      77001);
    QCOMPARE(manager.lastOperationCode(),
             QStringLiteral("unsupported_provider_profile"));

    // Advertise performance and re-probe.
    fixture.advertisedProfiles.append(QStringLiteral("performance"));
    manager.refreshProvider();
    QTRY_VERIFY(manager.supportedProviderProfiles().contains(
                    QStringLiteral("performance")) &&
                !manager.requestInFlight());

    // Inventory scan while autoApplyEnabled is false must NOT auto-hold.
    const QVariantList bothProcs{
        QVariantMap{{QStringLiteral("pid"), 5100},
                    {QStringLiteral("startTimeTicks"), 77001LL},
                    {QStringLiteral("name"), QStringLiteral("game.exe")},
                    {QStringLiteral("ownedByCurrentUser"), true}},
        QVariantMap{{QStringLiteral("pid"), 5200},
                    {QStringLiteral("startTimeTicks"), 77002LL},
                    {QStringLiteral("name"), QStringLiteral("eco-reader")},
                    {QStringLiteral("ownedByCurrentUser"), true}}};
    manager.updateProcessInventory(bothProcs);
    QCOMPARE(manager.runningApplications().size(), 2);
    QCOMPARE(fixture.holds.size(), 1); // Only external hold #7

    // Opt in to auto-apply: Steam game hold activates -> performance.
    manager.setAutoApplyEnabled(true);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("performance"));
    QCOMPARE(fixture.holds.size(), 2);

    // Second concurrent app requests power_saver -> conflictActive, PPD gives
    // power-saver priority without false readbackMismatch, external hold kept.
    QVERIFY(manager.setApplicationRule(
        QStringLiteral("flatpak:org.example.EcoReader"),
        QStringLiteral("Eco Reader"), QStringLiteral("power_saver"), QString(),
        true, true, true));
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("power-saver"));
    QVERIFY(manager.conflictActive());
    QVERIFY(!manager.readbackMismatch());
    QVERIFY(fixture.holds.contains(7)); // External hold untouched

    // EcoReader exits -> its cookie is released -> Steam game's performance
    // hold becomes effective again!
    QVERIFY(QDir(QStringLiteral("%1/5200").arg(procRoot)).removeRecursively());
    manager.updateProcessInventory({bothProcs.first()});
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("performance"));
    QVERIFY(fixture.holds.contains(7));

    // User manually changes profile -> provider emits ProfileReleased ->
    // ro-Control clears hold, suppresses re-trigger for this running instance,
    // and never overwrites user's manual choice!
    fixture.simulateManualUserChange(QStringLiteral("balanced"), providerConn);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.lastOperationCode() ==
                    QStringLiteral("released_by_user_or_provider"));
    QCOMPARE(manager.activeSystemProfile(), QStringLiteral("balanced"));
    manager.updateProcessInventory({bothProcs.first()});
    QCOMPARE(fixture.holds.size(), 1); // Still only external hold #7!

    // Explicit manual hold request by user re-acquires hold, then thermal
    // safety override immediately releases performance hold and blocks new
    // ones!
    manager.requestHoldForApplication(QStringLiteral("steam:app:1091500"), 5100,
                                      77001);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("performance"));
    manager.setThermalSafetyActive(true);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("balanced"));
    QCOMPARE(manager.lastOperationCode(),
             QStringLiteral("released_thermal_safety"));
    manager.requestHoldForApplication(QStringLiteral("steam:app:1091500"), 5100,
                                      77001);
    QCOMPARE(manager.lastOperationCode(),
             QStringLiteral("thermal_safety_blocked"));
    manager.setThermalSafetyActive(false);

    // Battery transition with AC-only policy releases performance hold.
    manager.requestHoldForApplication(QStringLiteral("steam:app:1091500"), 5100,
                                      77001);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("performance"));
    manager.setOnBattery(true);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("balanced"));
    QCOMPARE(manager.lastOperationCode(),
             QStringLiteral("released_on_battery"));
    manager.setOnBattery(false);

    // Suspend / resume releases hold before sleep and re-probes on resume.
    manager.requestHoldForApplication(QStringLiteral("steam:app:1091500"), 5100,
                                      77001);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("performance"));
    manager.handleSuspend(true);
    QTRY_VERIFY(!manager.requestInFlight());
    QCOMPARE(fixture.holds.size(), 1); // External hold only
    manager.handleSuspend(false);
    QTRY_VERIFY(manager.providerAvailable() && !manager.requestInFlight());

    // Service disconnect invalidates owned holds without calling ReleaseProfile
    // on a subsequent owner.
    manager.setAutoApplyEnabled(false);
    manager.requestHoldForApplication(QStringLiteral("steam:app:1091500"), 5100,
                                      77001);
    QTRY_VERIFY(!manager.requestInFlight() &&
                manager.activeSystemProfile() == QStringLiteral("performance"));
    const int releasesBeforeDrop = fixture.releaseCalls;
    QVERIFY(providerConn.unregisterService(ppdService));
    QTRY_VERIFY(!manager.providerAvailable());
    QCOMPARE(manager.lastOperationCode(),
             QStringLiteral("provider_disconnected"));
    QCOMPARE(fixture.releaseCalls, releasesBeforeDrop);

    providerConn.unregisterObject(ppdPath);
    QDBusConnection::disconnectFromBus(QStringLiteral("ppd-hold-fixture"));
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
