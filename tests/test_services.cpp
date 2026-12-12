#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>
#include <QUrl>

#include "logs/logmanager.h"
#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/processmonitor.h"
#include "monitor/rammonitor.h"
#include "services/servicemanager.h"
#include "services/servicetypes.h"
#include "services/systemdprovider.h"
#include "system/healthguard.h"

using namespace RoControl;

namespace {

class MockSystemdProvider : public SystemdProvider {
  Q_OBJECT

public:
  explicit MockSystemdProvider(QObject *parent = nullptr)
      : SystemdProvider(false, parent) {}

  void fetchServices(ServiceScope scope, quint64 requestId) override {
    lastListScope = scope;
    lastListRequestId = requestId;
    ++listFetchCount;

    if (manualDelivery) {
      return;
    }

    ServiceListResult res = nextListResult;
    res.scope = scope;
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() { emit servicesFetched(requestId, res); },
        Qt::QueuedConnection);
  }

  void fetchServiceDetail(const ServiceId &serviceId,
                          quint64 requestId) override {
    lastDetailId = serviceId;
    lastDetailRequestId = requestId;
    ++detailFetchCount;

    if (manualDelivery) {
      return;
    }

    ServiceDetailResult res = nextDetailResult;
    res.serviceId = serviceId;
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() { emit serviceDetailFetched(requestId, res); },
        Qt::QueuedConnection);
  }

  bool isConnected(ServiceScope) const override { return connected; }

  void emitConnectionChanged(ServiceScope scope, bool isConn) {
    connected = isConn;
    emit connectionStateChanged(scope, isConn);
  }

  void deliverListResult(quint64 requestId, const ServiceListResult &res) {
    emit servicesFetched(requestId, res);
  }

  void deliverDetailResult(quint64 requestId, const ServiceDetailResult &res) {
    emit serviceDetailFetched(requestId, res);
  }

  bool connected = true;
  bool manualDelivery = false;
  int listFetchCount = 0;
  int detailFetchCount = 0;
  ServiceScope lastListScope = ServiceScope::System;
  quint64 lastListRequestId = 0;
  ServiceId lastDetailId;
  quint64 lastDetailRequestId = 0;
  ServiceListResult nextListResult;
  ServiceDetailResult nextDetailResult;
};

ServiceSummary makeSummary(ServiceScope scope, const QString &name,
                           const QString &desc, const QString &activeState,
                           const QString &unitFileState, bool loaded = true) {
  ServiceSummary s;
  s.id = makeServiceIdKey(scope, name);
  s.scope = scope;
  s.name = name;
  s.description = desc;
  s.loadState = loaded ? QStringLiteral("loaded") : QStringLiteral("unloaded");
  s.activeState = activeState;
  s.subState =
      activeState == QStringLiteral("active")
          ? QStringLiteral("running")
          : (activeState == QStringLiteral("failed") ? QStringLiteral("failed")
                                                     : QStringLiteral("dead"));
  s.unitFileState = unitFileState;
  s.loaded = loaded;
  return s;
}

} // namespace

class ServicesTest : public QObject {
  Q_OBJECT

private slots:
  void mergeUnitsAndUnitFilesCoversActiveDisabledFailedAndUnloaded();
  void compositeServiceIdPreventsSystemAndUserCollision();
  void searchAndStatusFiltersKeepRuntimeAndBootStatesSeparate();
  void serviceDetailPopulatesResultAndMainPid();
  void providerAndDetailErrorStatesAreDistinct();
  void disconnectAndReconnectReloadsWithoutFreezing();
  void initialFailureAndReconnectStateAreScopeSpecific();
  void staleAsyncResponsesAreIgnored();
  void resolveProcessServiceOutcomeRules();
  void openServiceAndOpenWithFilter();
  void servicesPageQmlLoadsCleanly();
  void systemMonitorAndOverviewPagesLoadAndNavigate();
  void liveSystemdDBusSmokeTest();
  void liveProcessToServiceToLogsChain();
};

void ServicesTest::
    mergeUnitsAndUnitFilesCoversActiveDisabledFailedAndUnloaded() {
  QVector<SystemdUnitRecord> loaded;
  {
    SystemdUnitRecord activeUnit;
    activeUnit.name = QStringLiteral("sshd.service");
    activeUnit.description = QStringLiteral("OpenSSH server daemon");
    activeUnit.loadState = QStringLiteral("loaded");
    activeUnit.activeState = QStringLiteral("active");
    activeUnit.subState = QStringLiteral("running");
    activeUnit.objectPath =
        QDBusObjectPath(QStringLiteral("/org/freedesktop/systemd1/unit/sshd"));
    loaded.append(activeUnit);

    SystemdUnitRecord failedUnit;
    failedUnit.name = QStringLiteral("broken-test.service");
    failedUnit.description = QStringLiteral("Failing test service");
    failedUnit.loadState = QStringLiteral("loaded");
    failedUnit.activeState = QStringLiteral("failed");
    failedUnit.subState = QStringLiteral("failed");
    failedUnit.objectPath = QDBusObjectPath(
        QStringLiteral("/org/freedesktop/systemd1/unit/broken_test"));
    loaded.append(failedUnit);

    // Non-service unit should be excluded.
    SystemdUnitRecord socketUnit;
    socketUnit.name = QStringLiteral("dbus.socket");
    socketUnit.description = QStringLiteral("D-Bus System Message Bus Socket");
    socketUnit.loadState = QStringLiteral("loaded");
    socketUnit.activeState = QStringLiteral("active");
    socketUnit.subState = QStringLiteral("running");
    loaded.append(socketUnit);
  }

  QVector<SystemdUnitFileRecord> files;
  files.append({QStringLiteral("/usr/lib/systemd/system/sshd.service"),
                QStringLiteral("enabled")});
  files.append({QStringLiteral("/usr/lib/systemd/system/broken-test.service"),
                QStringLiteral("enabled")});
  // Never-started installed service (only in ListUnitFiles)
  files.append({QStringLiteral("/usr/lib/systemd/system/unloaded-app.service"),
                QStringLiteral("disabled")});
  // Masked installed service
  files.append({QStringLiteral("/etc/systemd/system/masked-app.service"),
                QStringLiteral("masked")});
  // Non-service file should be excluded.
  files.append({QStringLiteral("/usr/lib/systemd/system/fstrim.timer"),
                QStringLiteral("enabled")});

  const QVector<ServiceSummary> merged =
      mergeUnitsAndUnitFiles(ServiceScope::System, loaded, files);

  QCOMPARE(merged.size(), 4);

  auto findUnit = [&](const QString &name) -> const ServiceSummary * {
    for (const auto &s : merged) {
      if (s.name == name) {
        return &s;
      }
    }
    return nullptr;
  };

  const auto *sshd = findUnit(QStringLiteral("sshd.service"));
  QVERIFY(sshd != nullptr);
  QCOMPARE(sshd->id, QStringLiteral("system:sshd.service"));
  QCOMPARE(sshd->activeState, QStringLiteral("active"));
  QCOMPARE(sshd->unitFileState, QStringLiteral("enabled"));
  QCOMPARE(sshd->loaded, true);

  const auto *broken = findUnit(QStringLiteral("broken-test.service"));
  QVERIFY(broken != nullptr);
  QCOMPARE(broken->activeState, QStringLiteral("failed"));
  QCOMPARE(broken->unitFileState, QStringLiteral("enabled"));
  QCOMPARE(broken->loaded, true);

  const auto *unloaded = findUnit(QStringLiteral("unloaded-app.service"));
  QVERIFY(unloaded != nullptr);
  QCOMPARE(unloaded->activeState, QStringLiteral("inactive"));
  QCOMPARE(unloaded->unitFileState, QStringLiteral("disabled"));
  QCOMPARE(unloaded->loadState, QStringLiteral("unloaded"));
  QCOMPARE(unloaded->loaded, false);

  const auto *masked = findUnit(QStringLiteral("masked-app.service"));
  QVERIFY(masked != nullptr);
  QCOMPARE(masked->activeState, QStringLiteral("inactive"));
  QCOMPARE(masked->unitFileState, QStringLiteral("masked"));
  QCOMPARE(masked->loadState, QStringLiteral("masked"));
  QCOMPARE(masked->loaded, false);
}

void ServicesTest::compositeServiceIdPreventsSystemAndUserCollision() {
  const ServiceId sysId{ServiceScope::System, QStringLiteral("backup.service")};
  const ServiceId usrId{ServiceScope::User, QStringLiteral("backup.service")};

  QVERIFY(sysId.toKey() != usrId.toKey());
  QCOMPARE(sysId.toKey(), QStringLiteral("system:backup.service"));
  QCOMPARE(usrId.toKey(), QStringLiteral("user:backup.service"));

  const ServiceId parsedSys = ServiceId::fromKey(sysId.toKey());
  const ServiceId parsedUsr = ServiceId::fromKey(usrId.toKey());
  QCOMPARE(parsedSys, sysId);
  QCOMPARE(parsedUsr, usrId);

  ServiceListModel listModel;
  listModel.setServices({
      makeSummary(ServiceScope::System, QStringLiteral("backup.service"),
                  QStringLiteral("System backup"), QStringLiteral("active"),
                  QStringLiteral("enabled")),
      makeSummary(ServiceScope::User, QStringLiteral("backup.service"),
                  QStringLiteral("User backup"), QStringLiteral("inactive"),
                  QStringLiteral("disabled")),
  });

  QCOMPARE(listModel.rowCount(), 2);
  const auto *foundSys =
      listModel.findById(QStringLiteral("system:backup.service"));
  const auto *foundUsr =
      listModel.findById(QStringLiteral("user:backup.service"));
  QVERIFY(foundSys != nullptr);
  QVERIFY(foundUsr != nullptr);
  QCOMPARE(foundSys->description, QStringLiteral("System backup"));
  QCOMPARE(foundUsr->description, QStringLiteral("User backup"));
  QCOMPARE(foundSys->activeState, QStringLiteral("active"));
  QCOMPARE(foundUsr->activeState, QStringLiteral("inactive"));
}

void ServicesTest::searchAndStatusFiltersKeepRuntimeAndBootStatesSeparate() {
  auto *provider = new MockSystemdProvider();
  provider->nextListResult.ok = true;
  provider->nextListResult.services = {
      makeSummary(ServiceScope::System, QStringLiteral("sshd.service"),
                  QStringLiteral("OpenSSH server daemon"),
                  QStringLiteral("active"), QStringLiteral("enabled"), true),
      makeSummary(ServiceScope::System, QStringLiteral("cups.service"),
                  QStringLiteral("CUPS Scheduler"), QStringLiteral("inactive"),
                  QStringLiteral("disabled"), false),
      makeSummary(ServiceScope::System, QStringLiteral("broken.service"),
                  QStringLiteral("Broken daemon"), QStringLiteral("failed"),
                  QStringLiteral("enabled"), true),
      makeSummary(ServiceScope::System, QStringLiteral("masked-svc.service"),
                  QStringLiteral("Masked test unit"),
                  QStringLiteral("inactive"), QStringLiteral("masked"), false),
  };

  ServiceManager manager(provider);
  provider->setParent(&manager);

  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));

  QCOMPARE(manager.totalCount(), 4);
  QCOMPARE(manager.activeCount(), 1);
  QCOMPARE(manager.failedCount(), 1);
  QCOMPARE(manager.inactiveCount(), 2);
  QCOMPARE(manager.filteredCount(), 4);

  // Search by description
  manager.setSearchText(QStringLiteral("scheduler"));
  QCOMPARE(manager.filteredCount(), 1);
  QCOMPARE(manager.servicesModel()
               ->data(manager.servicesModel()->index(0, 0),
                      ServiceListModel::NameRole)
               .toString(),
           QStringLiteral("cups.service"));

  // Search by name
  manager.setSearchText(QStringLiteral("sshd"));
  QCOMPARE(manager.filteredCount(), 1);

  manager.setSearchText(QString());

  // Runtime status filters
  manager.setStatusFilter(QStringLiteral("active"));
  QCOMPARE(manager.filteredCount(), 1);

  manager.setStatusFilter(QStringLiteral("failed"));
  QCOMPARE(manager.filteredCount(), 1);

  manager.setStatusFilter(QStringLiteral("inactive"));
  QCOMPARE(manager.filteredCount(), 2);

  // Boot status filters
  manager.setStatusFilter(QStringLiteral("enabled"));
  QCOMPARE(manager.filteredCount(), 2); // sshd (active) + broken (failed)

  manager.setStatusFilter(QStringLiteral("disabled"));
  QCOMPARE(manager.filteredCount(), 1);

  manager.setStatusFilter(QStringLiteral("masked"));
  QCOMPARE(manager.filteredCount(), 1);

  manager.setStatusFilter(QStringLiteral("unloaded"));
  QCOMPARE(manager.filteredCount(), 2);
}

void ServicesTest::serviceDetailPopulatesResultAndMainPid() {
  auto *provider = new MockSystemdProvider();
  provider->nextDetailResult.ok = true;
  provider->nextDetailResult.detail.summary =
      makeSummary(ServiceScope::System, QStringLiteral("sshd.service"),
                  QStringLiteral("OpenSSH server daemon"),
                  QStringLiteral("active"), QStringLiteral("enabled"), true);
  provider->nextDetailResult.detail.result = QStringLiteral("success");
  provider->nextDetailResult.detail.mainPid = 1234;
  provider->nextDetailResult.detail.fragmentPath =
      QStringLiteral("/usr/lib/systemd/system/sshd.service");

  ServiceManager manager(provider);
  provider->setParent(&manager);

  manager.selectService(QStringLiteral("system:sshd.service"));
  QCOMPARE(manager.detail()->state(), QStringLiteral("loading"));

  QTRY_COMPARE(manager.detail()->state(), QStringLiteral("ready"));
  QCOMPARE(manager.detail()->serviceId(),
           QStringLiteral("system:sshd.service"));
  QCOMPARE(manager.detail()->scope(), QStringLiteral("system"));
  QCOMPARE(manager.detail()->name(), QStringLiteral("sshd.service"));
  QCOMPARE(manager.detail()->result(), QStringLiteral("success"));
  QCOMPARE(manager.detail()->mainPid(), quint32(1234));
  QCOMPARE(manager.detail()->hasMainPid(), true);
  QCOMPARE(manager.detail()->fragmentPath(),
           QStringLiteral("/usr/lib/systemd/system/sshd.service"));
}

void ServicesTest::providerAndDetailErrorStatesAreDistinct() {
  auto *provider = new MockSystemdProvider();
  ServiceManager manager(provider);
  provider->setParent(&manager);

  // 1. Empty list
  provider->nextListResult.ok = true;
  provider->nextListResult.services.clear();
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("empty"));

  // 2. Access denied
  provider->nextListResult.ok = false;
  provider->nextListResult.errorKind = ProviderErrorKind::AccessDenied;
  provider->nextListResult.errorMessage = QStringLiteral("Access denied");
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("access_denied"));

  // 3. Disconnected
  provider->nextListResult.ok = false;
  provider->nextListResult.errorKind = ProviderErrorKind::Disconnected;
  provider->nextListResult.errorMessage = QStringLiteral("Bus disconnected");
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("disconnected"));

  // 4. Detail not found
  provider->nextDetailResult.ok = false;
  provider->nextDetailResult.errorKind = ProviderErrorKind::NotFound;
  provider->nextDetailResult.errorMessage = QStringLiteral("No such unit");
  manager.selectService(QStringLiteral("system:missing.service"));
  QTRY_COMPARE(manager.detail()->state(), QStringLiteral("not_found"));

  // 5. Detail access denied
  provider->nextDetailResult.ok = false;
  provider->nextDetailResult.errorKind = ProviderErrorKind::AccessDenied;
  provider->nextDetailResult.errorMessage = QStringLiteral("Denied");
  manager.selectService(QStringLiteral("system:secret.service"));
  QTRY_COMPARE(manager.detail()->state(), QStringLiteral("access_denied"));
}

void ServicesTest::initialFailureAndReconnectStateAreScopeSpecific() {
  MockSystemdProvider provider;
  ServiceManager manager(&provider);
  provider.nextListResult.errorKind = ProviderErrorKind::Disconnected;

  QCOMPARE(manager.providerState(), QStringLiteral("idle"));
  manager.refresh();
  QCOMPARE(manager.providerState(), QStringLiteral("connecting"));
  provider.emitConnectionChanged(ServiceScope::System, false);
  QTRY_COMPARE(manager.providerState(), QStringLiteral("unavailable"));

  provider.nextListResult.providerMissing = true;
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("not_found"));

  provider.nextListResult = {};
  provider.nextListResult.ok = true;
  provider.emitConnectionChanged(ServiceScope::System, true);
  QCOMPARE(manager.providerState(), QStringLiteral("connecting"));
  QTRY_COMPARE(manager.providerState(), QStringLiteral("empty"));

  provider.emitConnectionChanged(ServiceScope::System, false);
  QCOMPARE(manager.providerState(), QStringLiteral("disconnected"));
  provider.emitConnectionChanged(ServiceScope::System, true);
  QCOMPARE(manager.providerState(), QStringLiteral("reconnecting"));
  QTRY_COMPARE(manager.providerState(), QStringLiteral("empty"));

  provider.nextListResult = {};
  provider.nextListResult.errorKind = ProviderErrorKind::Disconnected;
  provider.nextListResult.providerMissing = true;
  manager.setActiveScope(QStringLiteral("user"));
  QCOMPARE(manager.providerState(), QStringLiteral("connecting"));
  QTRY_COMPARE(manager.providerState(), QStringLiteral("not_found"));
}

void ServicesTest::disconnectAndReconnectReloadsWithoutFreezing() {
  auto *provider = new MockSystemdProvider();
  provider->nextListResult.ok = true;
  provider->nextListResult.services = {
      makeSummary(ServiceScope::System, QStringLiteral("sshd.service"),
                  QStringLiteral("OpenSSH"), QStringLiteral("active"),
                  QStringLiteral("enabled"), true),
  };

  ServiceManager manager(provider);
  provider->setParent(&manager);

  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));
  const int initialFetches = provider->listFetchCount;

  // Simulate provider disconnect
  provider->emitConnectionChanged(ServiceScope::System, false);
  QCOMPARE(manager.providerState(), QStringLiteral("disconnected"));
  QCOMPARE(manager.loading(), false);

  // Simulate provider reconnect -> must auto-refresh
  provider->emitConnectionChanged(ServiceScope::System, true);
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));
  QVERIFY(provider->listFetchCount > initialFetches);
  QCOMPARE(manager.totalCount(), 1);
}

void ServicesTest::staleAsyncResponsesAreIgnored() {
  auto *provider = new MockSystemdProvider();
  provider->manualDelivery = true;

  ServiceManager manager(provider);
  provider->setParent(&manager);

  manager.refresh();
  const quint64 firstReq = provider->lastListRequestId;

  manager.refresh();
  const quint64 secondReq = provider->lastListRequestId;
  QVERIFY(secondReq > firstReq);

  // Deliver newer result first
  ServiceListResult newer;
  newer.ok = true;
  newer.scope = ServiceScope::System;
  newer.services = {
      makeSummary(ServiceScope::System, QStringLiteral("newer.service"),
                  QStringLiteral("Newer"), QStringLiteral("active"),
                  QStringLiteral("enabled"), true),
  };
  provider->deliverListResult(secondReq, newer);
  QCOMPARE(manager.providerState(), QStringLiteral("ready"));
  QCOMPARE(manager.totalCount(), 1);

  // Deliver stale older result -> must be ignored
  ServiceListResult stale;
  stale.ok = false;
  stale.scope = ServiceScope::System;
  stale.errorKind = ProviderErrorKind::Disconnected;
  stale.errorMessage = QStringLiteral("Stale error");
  provider->deliverListResult(firstReq, stale);

  QCOMPARE(manager.providerState(), QStringLiteral("ready"));
  QCOMPARE(manager.totalCount(), 1);
}

void ServicesTest::servicesPageQmlLoadsCleanly() {
  auto *provider = new MockSystemdProvider();
  provider->nextListResult.ok = true;
  provider->nextListResult.services = {
      makeSummary(ServiceScope::System, QStringLiteral("sshd.service"),
                  QStringLiteral("OpenSSH"), QStringLiteral("active"),
                  QStringLiteral("enabled"), true),
  };

  ServiceManager manager(provider);
  provider->setParent(&manager);

  QQmlEngine engine;
  const QUrl pageUrl = QUrl::fromLocalFile(
      QStringLiteral(RO_CONTROL_SOURCE_DIR "/src/qml/pages/ServicesPage.qml"));
  QQmlComponent component(&engine, pageUrl);
  if (component.isError()) {
    qWarning() << component.errors();
  }
  QCOMPARE(component.status(), QQmlComponent::Ready);

  QVariantMap props;
  props.insert(QStringLiteral("serviceManager"), QVariant::fromValue(&manager));
  QObject *obj = component.createWithInitialProperties(props);
  QVERIFY(obj != nullptr);
  auto *item = qobject_cast<QQuickItem *>(obj);
  QVERIFY(item != nullptr);
  item->setWidth(1100);
  item->setHeight(700);

  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));
  delete obj;
}

void ServicesTest::liveSystemdDBusSmokeTest() {
  if (!QDBusConnection::systemBus().isConnected()) {
    QSKIP("System D-Bus is not connected in this test environment.");
  }

  SystemdProvider liveProvider;
  ServiceManager manager(&liveProvider);

  manager.refresh();
  QTRY_VERIFY_WITH_TIMEOUT(!manager.loading(), 5000);

  if (manager.providerState() == QStringLiteral("disconnected") ||
      manager.providerState() == QStringLiteral("unavailable") ||
      manager.providerState() == QStringLiteral("not_found") ||
      manager.providerState() == QStringLiteral("access_denied")) {
    QSKIP("systemd D-Bus service is unavailable or restricted in this "
          "environment.");
  }

  QCOMPARE(manager.providerState(), QStringLiteral("ready"));
  QVERIFY(manager.totalCount() > 0);

  // Pick the first service and fetch its detail over live D-Bus.
  const QString firstId = manager.servicesModel()
                              ->data(manager.servicesModel()->index(0, 0),
                                     ServiceListModel::ServiceIdRole)
                              .toString();
  QVERIFY(firstId.startsWith(QStringLiteral("system:")));

  manager.selectService(firstId);
  QTRY_VERIFY_WITH_TIMEOUT(
      manager.detail()->state() != QStringLiteral("loading"), 5000);
  QCOMPARE(manager.detail()->state(), QStringLiteral("ready"));
  QCOMPARE(manager.detail()->serviceId(), firstId);
  QVERIFY(!manager.detail()->name().isEmpty());
}

void ServicesTest::resolveProcessServiceOutcomeRules() {
  // 1. User service wins over system-scope user@1000.service.
  {
    ScopePidProbeResult userProbe{true, QStringLiteral("pipewire.service"),
                                  ProviderErrorKind::None, QString()};
    ScopePidProbeResult sysProbe{true, QStringLiteral("user@1000.service"),
                                 ProviderErrorKind::None, QString()};
    const ProcessServiceResult res =
        resolveProcessServiceOutcome(1337, userProbe, sysProbe);
    QVERIFY(res.isFound());
    QCOMPARE(res.status, ProcessServiceLookupStatus::Found);
    QCOMPARE(res.serviceId.toKey(), QStringLiteral("user:pipewire.service"));
  }

  // 2. Direct system service when user manager reports NotFound.
  {
    ScopePidProbeResult userProbe{false, QString(), ProviderErrorKind::NotFound,
                                  QString()};
    ScopePidProbeResult sysProbe{true,
                                 QStringLiteral("systemd-journald.service"),
                                 ProviderErrorKind::None, QString()};
    const ProcessServiceResult res =
        resolveProcessServiceOutcome(461, userProbe, sysProbe);
    QVERIFY(res.isFound());
    QCOMPARE(res.serviceId.toKey(),
             QStringLiteral("system:systemd-journald.service"));
  }

  // 3. User .scope unit (e.g. app-konsole.scope) under user@1000.service MUST
  //    NOT fabricate a service link.
  {
    ScopePidProbeResult userProbe{
        true, QStringLiteral("app-org.kde.konsole-2107.scope"),
        ProviderErrorKind::None, QString()};
    ScopePidProbeResult sysProbe{true, QStringLiteral("user@1000.service"),
                                 ProviderErrorKind::None, QString()};
    const ProcessServiceResult res =
        resolveProcessServiceOutcome(2107, userProbe, sysProbe);
    QVERIFY(!res.isFound());
    QCOMPARE(res.status, ProcessServiceLookupStatus::ScopeOnly);
    QVERIFY(!res.serviceId.isValid());
    QCOMPARE(res.unitName, QStringLiteral("app-org.kde.konsole-2107.scope"));
  }

  // 4. System .scope unit only -> ScopeOnly, no broken service link.
  {
    ScopePidProbeResult userProbe{false, QString(), ProviderErrorKind::NotFound,
                                  QString()};
    ScopePidProbeResult sysProbe{true, QStringLiteral("session-2.scope"),
                                 ProviderErrorKind::None, QString()};
    const ProcessServiceResult res =
        resolveProcessServiceOutcome(999, userProbe, sysProbe);
    QVERIFY(!res.isFound());
    QCOMPARE(res.status, ProcessServiceLookupStatus::ScopeOnly);
    QVERIFY(!res.serviceId.isValid());
  }

  // 5. systemd --user itself (init.scope + user@1000.service) -> resolves to
  //    system:user@1000.service.
  {
    ScopePidProbeResult userProbe{true, QStringLiteral("init.scope"),
                                  ProviderErrorKind::None, QString()};
    ScopePidProbeResult sysProbe{true, QStringLiteral("user@1000.service"),
                                 ProviderErrorKind::None, QString()};
    const ProcessServiceResult res =
        resolveProcessServiceOutcome(1001, userProbe, sysProbe);
    QVERIFY(res.isFound());
    QCOMPARE(res.serviceId.toKey(), QStringLiteral("system:user@1000.service"));
  }

  // 6. Both managers disconnected -> Disconnected.
  {
    ScopePidProbeResult userProbe{false, QString(),
                                  ProviderErrorKind::Disconnected,
                                  QStringLiteral("session bus offline")};
    ScopePidProbeResult sysProbe{false, QString(),
                                 ProviderErrorKind::Disconnected,
                                 QStringLiteral("system bus offline")};
    const ProcessServiceResult res =
        resolveProcessServiceOutcome(500, userProbe, sysProbe);
    QCOMPARE(res.status, ProcessServiceLookupStatus::Disconnected);
  }
}

void ServicesTest::openServiceAndOpenWithFilter() {
  auto *provider = new MockSystemdProvider();
  provider->nextListResult.ok = true;
  provider->nextListResult.services = {
      makeSummary(ServiceScope::System, QStringLiteral("good.service"),
                  QStringLiteral("Healthy"), QStringLiteral("active"),
                  QStringLiteral("enabled"), true),
      makeSummary(ServiceScope::System, QStringLiteral("broken.service"),
                  QStringLiteral("Failed daemon"), QStringLiteral("failed"),
                  QStringLiteral("enabled"), true),
  };
  provider->nextDetailResult.ok = true;
  provider->nextDetailResult.detail.summary =
      makeSummary(ServiceScope::User, QStringLiteral("pipewire.service"),
                  QStringLiteral("PipeWire"), QStringLiteral("active"),
                  QStringLiteral("enabled"), true);

  ServiceManager manager(provider);
  provider->setParent(&manager);

  // Open with failed filter from Overview.
  manager.openWithFilter(QString(), QStringLiteral("failed"));
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));
  QCOMPARE(manager.statusFilter(), QStringLiteral("failed"));
  QCOMPARE(manager.filteredCount(), 1);
  QCOMPARE(manager.servicesModel()
               ->data(manager.servicesModel()->index(0, 0),
                      ServiceListModel::NameRole)
               .toString(),
           QStringLiteral("broken.service"));

  // Open a user service directly from a process: switches scope, resets filter,
  // and loads detail.
  manager.openService(QStringLiteral("user:pipewire.service"));
  QCOMPARE(manager.activeScope(), QStringLiteral("user"));
  QCOMPARE(manager.statusFilter(), QStringLiteral("all"));
  QCOMPARE(manager.selectedServiceId(),
           QStringLiteral("user:pipewire.service"));
  QTRY_COMPARE(manager.detail()->state(), QStringLiteral("ready"));
  QCOMPARE(manager.detail()->name(), QStringLiteral("pipewire.service"));
}

void ServicesTest::systemMonitorAndOverviewPagesLoadAndNavigate() {
  auto *provider = new MockSystemdProvider();
  provider->nextListResult.ok = true;
  provider->nextListResult.services = {
      makeSummary(ServiceScope::System, QStringLiteral("ok.service"),
                  QStringLiteral("OK"), QStringLiteral("active"),
                  QStringLiteral("enabled"), true),
      makeSummary(ServiceScope::System, QStringLiteral("fail.service"),
                  QStringLiteral("Broken"), QStringLiteral("failed"),
                  QStringLiteral("enabled"), true),
  };

  ServiceManager serviceManager(provider);
  provider->setParent(&serviceManager);

  ProcessMonitor processMonitor;
  processMonitor.stop();
  DiskMonitor diskMonitor;
  diskMonitor.stop();
  NetworkMonitor networkMonitor;
  networkMonitor.stop();
  CpuMonitor cpuMonitor;
  cpuMonitor.stop();
  RamMonitor ramMonitor;
  ramMonitor.stop();
  HealthGuard healthGuard;

  QQmlEngine engine;

  // 1. Load SystemMonitorPage.qml
  {
    const QUrl url = QUrl::fromLocalFile(QStringLiteral(
        RO_CONTROL_SOURCE_DIR "/src/qml/pages/SystemMonitorPage.qml"));
    QQmlComponent comp(&engine, url);
    if (comp.isError()) {
      qWarning() << comp.errors();
    }
    QCOMPARE(comp.status(), QQmlComponent::Ready);

    QVariantMap props;
    props.insert(QStringLiteral("processMonitor"),
                 QVariant::fromValue(&processMonitor));
    props.insert(QStringLiteral("diskMonitor"),
                 QVariant::fromValue(&diskMonitor));
    props.insert(QStringLiteral("networkMonitor"),
                 QVariant::fromValue(&networkMonitor));
    QObject *obj = comp.createWithInitialProperties(props);
    QVERIFY(obj != nullptr);
    QVERIFY(obj->findChild<QObject *>(QStringLiteral("processSearchField")) !=
            nullptr);
    QVERIFY(obj->findChild<QObject *>(QStringLiteral("processDetailPanel")) !=
            nullptr);
    delete obj;
  }

  // 2. Load OverviewPage.qml and verify click-through to failed services.
  {
    const QUrl url = QUrl::fromLocalFile(QStringLiteral(
        RO_CONTROL_SOURCE_DIR "/src/qml/pages/OverviewPage.qml"));
    QQmlComponent comp(&engine, url);
    if (comp.isError()) {
      qWarning() << comp.errors();
    }
    QCOMPARE(comp.status(), QQmlComponent::Ready);

    QVariantMap props;
    props.insert(QStringLiteral("cpuMonitor"),
                 QVariant::fromValue(&cpuMonitor));
    props.insert(QStringLiteral("ramMonitor"),
                 QVariant::fromValue(&ramMonitor));
    props.insert(QStringLiteral("diskMonitor"),
                 QVariant::fromValue(&diskMonitor));
    props.insert(QStringLiteral("networkMonitor"),
                 QVariant::fromValue(&networkMonitor));
    props.insert(QStringLiteral("processMonitor"),
                 QVariant::fromValue(&processMonitor));
    props.insert(QStringLiteral("healthGuard"),
                 QVariant::fromValue(&healthGuard));
    props.insert(QStringLiteral("serviceManager"),
                 QVariant::fromValue(&serviceManager));
    QObject *obj = comp.createWithInitialProperties(props);
    QVERIFY(obj != nullptr);

    QTRY_COMPARE(serviceManager.providerState(), QStringLiteral("ready"));
    QCOMPARE(serviceManager.failedCount(), 1);

    QSignalSpy openServicesSpy(obj, SIGNAL(openServicesRequested(QString)));
    QVERIFY(openServicesSpy.isValid());

    QObject *failedCard =
        obj->findChild<QObject *>(QStringLiteral("overviewFailedServicesCard"));
    QVERIFY(failedCard != nullptr);
    QMetaObject::invokeMethod(failedCard, "activated");

    QCOMPARE(openServicesSpy.count(), 1);
    QCOMPARE(openServicesSpy.at(0).at(0).toString(), QStringLiteral("failed"));

    serviceManager.openWithFilter(QString(),
                                  openServicesSpy.at(0).at(0).toString());
    QCOMPARE(serviceManager.statusFilter(), QStringLiteral("failed"));
    QCOMPARE(serviceManager.filteredCount(), 1);

    delete obj;
  }
}

void ServicesTest::liveProcessToServiceToLogsChain() {
  if (!QDBusConnection::systemBus().isConnected() ||
      !QDBusConnection::sessionBus().isConnected()) {
    QSKIP("Both system and session D-Bus are required for live chain test.");
  }

  SystemdProvider liveProvider;
  ServiceManager serviceManager(&liveProvider);
  LogManager logManager;
  ProcessMonitor processMonitor;
  processMonitor.stop();
  processMonitor.attachSystemdProvider(&liveProvider);
  processMonitor.refresh();

  auto findProcessStartTicks = [&](int pid) -> qint64 {
    for (const QVariant &entry : processMonitor.allProcesses()) {
      const QVariantMap m = entry.toMap();
      if (m.value(QStringLiteral("pid")).toInt() == pid) {
        return m.value(QStringLiteral("startTimeTicks")).toLongLong();
      }
    }
    return 0;
  };

  // --- 1. Live System Service chain: systemd-journald.service ---
  serviceManager.openService(QStringLiteral("system:systemd-journald.service"));
  QTRY_VERIFY_WITH_TIMEOUT(
      serviceManager.detail()->state() != QStringLiteral("loading"), 5000);
  if (serviceManager.detail()->state() != QStringLiteral("ready") ||
      serviceManager.detail()->mainPid() == 0) {
    QSKIP("systemd-journald.service MainPID unavailable in this environment.");
  }
  const int sysPid = static_cast<int>(serviceManager.detail()->mainPid());
  const qint64 sysStartTicks = findProcessStartTicks(sysPid);
  QVERIFY(sysStartTicks > 0);

  processMonitor.selectProcess(sysPid, sysStartTicks);
  QTRY_VERIFY_WITH_TIMEOUT(
      processMonitor.selectedServiceState() != QStringLiteral("loading"), 5000);
  QCOMPARE(processMonitor.selectedServiceState(), QStringLiteral("found"));
  QCOMPARE(processMonitor.selectedServiceScope(), QStringLiteral("system"));
  QCOMPARE(processMonitor.selectedServiceId(),
           QStringLiteral("system:systemd-journald.service"));

  serviceManager.openService(processMonitor.selectedServiceId());
  QCOMPARE(serviceManager.activeScope(), QStringLiteral("system"));
  QTRY_COMPARE_WITH_TIMEOUT(serviceManager.detail()->state(),
                            QStringLiteral("ready"), 5000);

  logManager.openForService(serviceManager.selectedServiceId());
  QTRY_VERIFY_WITH_TIMEOUT(!logManager.loading(), 5000);
  QCOMPARE(logManager.serviceId(),
           QStringLiteral("system:systemd-journald.service"));
  QVERIFY(logManager.state() == QStringLiteral("ready") ||
          logManager.state() == QStringLiteral("empty") ||
          logManager.state() == QStringLiteral("access_denied"));

  // --- 2. Live User Service chain (find any active user service with MainPID)
  // ---
  serviceManager.setActiveScope(QStringLiteral("user"));
  QTRY_VERIFY_WITH_TIMEOUT(!serviceManager.loading(), 5000);
  if (serviceManager.providerState() != QStringLiteral("ready")) {
    QSKIP("User systemd manager unavailable in this environment.");
  }

  int userPid = 0;
  QString expectedUserServiceId;
  const int rows = serviceManager.servicesModel()->rowCount();
  for (int i = 0; i < rows && userPid == 0; ++i) {
    const QModelIndex idx = serviceManager.servicesModel()->index(i, 0);
    if (serviceManager.servicesModel()
            ->data(idx, ServiceListModel::ActiveStateRole)
            .toString() != QStringLiteral("active")) {
      continue;
    }
    const QString candidateId = serviceManager.servicesModel()
                                    ->data(idx, ServiceListModel::ServiceIdRole)
                                    .toString();
    serviceManager.selectService(candidateId);
    QTRY_VERIFY_WITH_TIMEOUT(
        serviceManager.detail()->state() != QStringLiteral("loading"), 5000);
    if (serviceManager.detail()->state() == QStringLiteral("ready") &&
        serviceManager.detail()->mainPid() > 0) {
      const int pid = static_cast<int>(serviceManager.detail()->mainPid());
      if (findProcessStartTicks(pid) > 0) {
        userPid = pid;
        expectedUserServiceId = candidateId;
      }
    }
  }

  if (userPid == 0) {
    QSKIP("No active user service with MainPID found in this session.");
  }

  const qint64 userStartTicks = findProcessStartTicks(userPid);
  processMonitor.selectProcess(userPid, userStartTicks);
  QTRY_VERIFY_WITH_TIMEOUT(
      processMonitor.selectedServiceState() != QStringLiteral("loading"), 5000);
  QCOMPARE(processMonitor.selectedServiceState(), QStringLiteral("found"));
  QCOMPARE(processMonitor.selectedServiceScope(), QStringLiteral("user"));
  QCOMPARE(processMonitor.selectedServiceId(), expectedUserServiceId);

  // Switch back to system first so we prove openService switches scope to user.
  serviceManager.setActiveScope(QStringLiteral("system"));
  QCOMPARE(serviceManager.activeScope(), QStringLiteral("system"));

  serviceManager.openService(processMonitor.selectedServiceId());
  QCOMPARE(serviceManager.activeScope(), QStringLiteral("user"));
  QTRY_COMPARE_WITH_TIMEOUT(serviceManager.detail()->state(),
                            QStringLiteral("ready"), 5000);

  logManager.openForService(serviceManager.selectedServiceId());
  QTRY_VERIFY_WITH_TIMEOUT(!logManager.loading(), 5000);
  QCOMPARE(logManager.serviceId(), expectedUserServiceId);
  QVERIFY(logManager.state() == QStringLiteral("ready") ||
          logManager.state() == QStringLiteral("empty"));
}

int main(int argc, char *argv[]) {
  QGuiApplication app(argc, argv);
  ServicesTest test;
  QTEST_SET_MAIN_SOURCE_PATH
  return QTest::qExec(&test, argc, argv);
}

#include "test_services.moc"
