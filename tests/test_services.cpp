#include <QAbstractItemModelTester>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <QTranslator>
#include <QUrl>

#include "logs/logmanager.h"
#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/processmonitor.h"
#include "monitor/rammonitor.h"
#include "services/serviceguide.h"
#include "services/servicemanager.h"
#include "services/servicetypes.h"
#include "services/systemdprovider.h"
#include "system/healthguard.h"

#include <algorithm>
#include <memory>
#include <optional>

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

    ServiceListResult res =
        scope == ServiceScope::User && userServices
            ? ServiceListResult{true, scope,         ProviderErrorKind::None,
                                {},   *userServices, false}
            : nextListResult;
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
    if (detailsFromList) {
      const auto &services = nextListResult.services;
      const auto listed = std::find_if(
          services.cbegin(), services.cend(),
          [&](const auto &item) { return item.id == serviceId.toKey(); });
      res.ok = listed != services.cend();
      if (res.ok)
        res.detail.summary = *listed;
      else
        res.errorKind = ProviderErrorKind::NotFound;
      res.detail.canStart = res.detail.canStop = res.ok;
    }
    QMetaObject::invokeMethod(
        this,
        [this, requestId, res]() { emit serviceDetailFetched(requestId, res); },
        Qt::QueuedConnection);
  }

  bool runServiceAction(const ServiceId &id, const QString &action,
                        bool) override {
    actions.append(action + QLatin1Char(' ') + id.toKey());
    return true;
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
  std::optional<QVector<ServiceSummary>> userServices;
  ServiceDetailResult nextDetailResult;
  // Answers with what the list says about the service instead
  bool detailsFromList = false;
  QStringList actions;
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

ServiceSummary summaryOf(const QString &name, const QString &activeState,
                         const QString &subState = {},
                         ServiceScope scope = ServiceScope::System) {
  auto s =
      makeSummary(scope, name, name, activeState, QStringLiteral("enabled"));
  if (!subState.isEmpty())
    s.subState = subState;
  return s;
}

// The unit names in the order in which the list shows them
QStringList listed(ServiceManager &manager) {
  QStringList names;
  auto *model = manager.servicesModel();
  for (int row = 0; row < model->rowCount(); ++row)
    names << model->index(row, 0).data(ServiceListModel::NameRole).toString();
  return names;
}

} // namespace

// The page as it is, in a window of its own.
class ShownPage {
public:
  explicit ShownPage(ServiceManager &manager) {
    QQmlComponent component(&m_engine, QUrl::fromLocalFile(QStringLiteral(
                                           RO_CONTROL_SOURCE_DIR
                                           "/src/qml/pages/ServicesPage.qml")));
    m_page.reset(
        qobject_cast<QQuickItem *>(component.createWithInitialProperties(
            {{QStringLiteral("serviceManager"),
              QVariant::fromValue(&manager)}})));
    if (!m_page) {
      qWarning() << component.errors();
      return;
    }
    m_window.resize(1100, 700);
    m_page->setParentItem(m_window.contentItem());
    m_page->setSize(m_window.size());
    m_window.show();
  }

  explicit operator bool() const { return m_page != nullptr; }

  void resize(const QSize &size, double uiScale) {
    m_page->setProperty("uiScale", uiScale);
    m_window.resize(size);
    m_page->setSize(size);
  }

  QQuickItem *list() const { return find("servicesListView"); }

  // Popups are not children of the page.
  QQuickItem *find(const char *name) const {
    const QString wanted = QString::fromLatin1(name);
    if (auto *item = m_page->findChild<QQuickItem *>(wanted))
      return item;
    return m_window.findChild<QQuickItem *>(wanted);
  }

  bool shows(const char *name) const {
    const auto *item = find(name);
    return item && item->isVisible();
  }

  bool asks() const {
    const auto *dialog =
        m_page->findChild<QObject *>(QStringLiteral("serviceConfirmDialog"));
    return dialog && dialog->property("visible").toBool();
  }

  QString question() const {
    const auto *dialog =
        m_page->findChild<QObject *>(QStringLiteral("serviceConfirmDialog"));
    return dialog->property("question")
        .value<QJSValue>()
        .toVariant()
        .toMap()
        .value(QStringLiteral("lines"))
        .toStringList()
        .join(QLatin1Char('\n'));
  }

  // The row of a service, as long as all of it is on screen
  QQuickItem *rowInView(const QString &serviceId) const {
    const double top = list()->property("contentY").toDouble();
    const auto rows =
        list()->property("contentItem").value<QQuickItem *>()->childItems();
    for (QQuickItem *row : rows) {
      if (row->property("serviceId").toString() == serviceId &&
          row->isVisible() && row->y() >= top &&
          row->y() + row->height() <= top + list()->height())
        return row;
    }
    return nullptr;
  }

  void click(QQuickItem *item) {
    // A message that comes or goes moves what is below it.
    QTest::qWait(50);
    QTest::mouseClick(
        &m_window, Qt::LeftButton, {},
        item->mapToScene(QPointF(item->width() / 2, item->height() / 2))
            .toPoint());
  }
  void click(const char *name) { click(find(name)); }

private:
  QQmlEngine m_engine;
  QQuickWindow m_window;
  std::unique_ptr<QQuickItem> m_page;
};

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
  void guideDescribesKnownAndUnknownServices();
  void unitsNobodyCanUseAreLeftOut();
  void listIsDividedByWhatServicesDo();
  void listChangesInPlace();
  void searchFindsWordsWithoutTheirAccents();
  void failuresOfBothScopesAreReported();
  void openedServiceIsFoundInTheList();
  void detailStaysWhileItIsReadAgain();
  void startedServiceIsCheckedOnceMore();
  void anotherLanguageDescribesTheServicesAgain();
  void servicesPageQmlLoadsCleanly();
  void pageShowsTheServiceItIsAskedFor();
  void pageAsksOnlyWhereItMatters();
  void pageLeavesRoomForTheListAndTheFilters();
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
  QCOMPARE(manager.runningCount(), 1);
  QCOMPARE(manager.failedCount(), 1);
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

void ServicesTest::guideDescribesKnownAndUnknownServices() {
  const ServiceGuide guide;
  const auto describe = [&](const QString &name, const QString &description,
                            ServiceScope scope = ServiceScope::System) {
    return guide.describe(makeSummary(scope, name, description,
                                      QStringLiteral("active"),
                                      QStringLiteral("enabled")));
  };

  const auto printers = describe(QStringLiteral("cups.service"),
                                 QStringLiteral("CUPS Scheduler"));
  QVERIFY(printers.known);
  QCOMPARE(printers.title, QStringLiteral("Printers"));
  QCOMPARE(printers.purpose, QStringLiteral("Sends documents to the printer."));
  QVERIFY(!printers.stopEffect.isEmpty());
  QVERIFY(!printers.holdsSession);

  // One entry stands for all instances.
  const auto session = describe(QStringLiteral("user@1000.service"),
                                QStringLiteral("User Manager for UID 1000"));
  QVERIFY(session.known);
  QVERIFY(session.holdsSession);
  QVERIFY(session.delicate);
  QVERIFY(!session.stopEffect.isEmpty());

  // A restart is harmless for most services, but not for all.
  QVERIFY(!printers.delicate);
  QVERIFY(describe(QStringLiteral("fwupd.service"), {}).delicate);
  QVERIFY(describe(QStringLiteral("akmods@6.19.service"), {}).delicate);

  const auto off = describe(QStringLiteral("systemd-poweroff.service"), {});
  QVERIFY(!off.startEffect.isEmpty());

  // Nothing is made up about a service that is not in the guide.
  const auto unknown = describe(QStringLiteral("stratisd.service"),
                                QStringLiteral("Stratis daemon"));
  QVERIFY(!unknown.known);
  QCOMPARE(unknown.title, QStringLiteral("stratisd"));
  QVERIFY(unknown.purpose.isEmpty());

  const auto step = describe(QStringLiteral("systemd-sysctl.service"), {});
  QVERIFY(!step.known);
  QCOMPARE(step.title, QStringLiteral("systemd-sysctl"));
  QVERIFY(!step.purpose.isEmpty());

  // Applications that run as services of the session
  const QString autostart =
      QStringLiteral("app-org.kde.kgpg@autostart.service");
  const auto app =
      describe(autostart, QStringLiteral("KGpg"), ServiceScope::User);
  QVERIFY(app.program);
  QVERIFY(app.known);
  QCOMPARE(app.title, QStringLiteral("KGpg"));
  QVERIFY(!app.stopEffect.isEmpty());
  QVERIFY(app.delicate);
  QVERIFY(!describe(autostart, QStringLiteral("KGpg")).program);
  const auto unnamed =
      describe(QStringLiteral("app-nm\\x2dapplet@autostart.service"), {},
               ServiceScope::User);
  QCOMPARE(unnamed.title, QStringLiteral("nm-applet"));
  const auto opened =
      describe(QStringLiteral("app-org.kde.kate-4f2a9c.service"),
               QStringLiteral("Kate"), ServiceScope::User);
  QCOMPARE(opened.title, QStringLiteral("Kate"));
  QVERIFY(!opened.stopEffect.isEmpty());
  const auto helper =
      describe(QStringLiteral("dbus-:1.42-org.a11y.atspi.Registry@0.service"),
               {}, ServiceScope::User);
  QVERIFY(helper.program);
  QCOMPARE(helper.title, QStringLiteral("org.a11y.atspi.Registry"));
}

void ServicesTest::unitsNobodyCanUseAreLeftOut() {
  auto missing =
      summaryOf(QStringLiteral("missing.service"), QStringLiteral("inactive"));
  missing.loadState = QStringLiteral("not-found");
  auto lost =
      summaryOf(QStringLiteral("lost.service"), QStringLiteral("failed"));
  lost.loadState = QStringLiteral("not-found");
  auto secondName = summaryOf(QStringLiteral("dbus-org.bluez.service"),
                              QStringLiteral("inactive"));
  secondName.unitFileState = QStringLiteral("alias");

  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextListResult.services = {
      missing, lost, secondName,
      summaryOf(QStringLiteral("getty@.service"), QStringLiteral("inactive")),
      summaryOf(QStringLiteral("getty@tty1.service"),
                QStringLiteral("active"))};
  ServiceManager manager(&provider);
  QSignalSpy snapshots(&manager, &ServiceManager::diagnosticSnapshot);
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));

  // A unit that is gone still shows up if it stopped with an error.
  QCOMPARE(listed(manager),
           QStringList({QStringLiteral("lost.service"),
                        QStringLiteral("getty@tty1.service")}));
  QCOMPARE(manager.totalCount(), 2);
  QCOMPARE(snapshots.count(), 1);
  QCOMPARE(snapshots.at(0).at(0).value<ServiceListResult>().services.size(), 5);
}

void ServicesTest::listIsDividedByWhatServicesDo() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextListResult.services = {
      summaryOf(QStringLiteral("aaa.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("bluetooth.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("cups.service"), QStringLiteral("inactive")),
      summaryOf(QStringLiteral("loop.service"), QStringLiteral("activating"),
                QStringLiteral("auto-restart")),
      summaryOf(QStringLiteral("once.service"), QStringLiteral("active"),
                QStringLiteral("exited")),
      summaryOf(QStringLiteral("slow.service"), QStringLiteral("activating"),
                QStringLiteral("start")),
      summaryOf(QStringLiteral("zzz.service"), QStringLiteral("failed"))};
  ServiceManager manager(&provider);
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));

  // Errors first, then what runs. Services with a plain name lead each part.
  QCOMPARE(
      listed(manager),
      QStringList(
          {QStringLiteral("loop.service"), QStringLiteral("zzz.service"),
           QStringLiteral("bluetooth.service"), QStringLiteral("aaa.service"),
           QStringLiteral("slow.service"), QStringLiteral("once.service"),
           QStringLiteral("cups.service")}));
  QCOMPARE(manager.sectionCounts(),
           QVariantMap({{QStringLiteral("failed"), 2},
                        {QStringLiteral("running"), 3},
                        {QStringLiteral("finished"), 1},
                        {QStringLiteral("stopped"), 1}}));
  QCOMPARE(manager.runningCount(), 3);
  // The same number as on the Overview and System Health pages
  QCOMPARE(manager.failedCount(), 1);

  manager.setStatusFilter(QStringLiteral("finished"));
  QCOMPARE(listed(manager), QStringList({QStringLiteral("once.service")}));
  QCOMPARE(manager.sectionCounts(),
           QVariantMap({{QStringLiteral("finished"), 1}}));
  manager.setStatusFilter(QStringLiteral("failed"));
  QCOMPARE(manager.filteredCount(), 2);
}

void ServicesTest::listChangesInPlace() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  auto &services = provider.nextListResult.services;
  services = {
      summaryOf(QStringLiteral("a.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("b.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("c.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("d.service"), QStringLiteral("inactive"))};
  ServiceManager manager(&provider);
  const QAbstractItemModelTester tester(
      manager.servicesModel(),
      QAbstractItemModelTester::FailureReportingMode::QtTest);
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));

  auto *model = manager.servicesModel();
  QSignalSpy reset(model, &QAbstractItemModel::modelReset);
  QSignalSpy layout(model, &QAbstractItemModel::layoutChanged);
  QSignalSpy removed(model, &QAbstractItemModel::rowsRemoved);
  QSignalSpy inserted(model, &QAbstractItemModel::rowsInserted);
  QSignalSpy changed(model, &QAbstractItemModel::dataChanged);

  // Nothing new, nothing to redraw
  manager.refresh();
  QTRY_VERIFY(!manager.loading());
  QCOMPARE(removed.count() + inserted.count() + changed.count(), 0);

  services[0].unitFileState = QStringLiteral("disabled");
  services[1] =
      summaryOf(QStringLiteral("b.service"), QStringLiteral("failed"));
  services[2] =
      summaryOf(QStringLiteral("e.service"), QStringLiteral("inactive"));
  manager.refresh();
  QTRY_VERIFY(!manager.loading());
  QCOMPARE(
      listed(manager),
      QStringList({QStringLiteral("b.service"), QStringLiteral("a.service"),
                   QStringLiteral("d.service"), QStringLiteral("e.service")}));
  QCOMPARE(changed.count(), 1);
  QCOMPARE(reset.count(), 0);
  QCOMPARE(layout.count(), 0);
}

void ServicesTest::searchFindsWordsWithoutTheirAccents() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextListResult.services = {
      makeSummary(ServiceScope::System, QStringLiteral("one.service"),
                  QStringLiteral("Yazıcı yönetimi"), QStringLiteral("active"),
                  QStringLiteral("enabled")),
      makeSummary(ServiceScope::System, QStringLiteral("two.service"),
                  QStringLiteral("Geräte im Netz"), QStringLiteral("active"),
                  QStringLiteral("enabled")),
      makeSummary(ServiceScope::System, QStringLiteral("cups.service"),
                  QStringLiteral("CUPS Scheduler"), QStringLiteral("active"),
                  QStringLiteral("enabled"))};
  ServiceManager manager(&provider);
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));

  const auto found = [&](const QString &text) {
    manager.setSearchText(text);
    return listed(manager);
  };
  const QStringList one{QStringLiteral("one.service")};
  QCOMPARE(found(QStringLiteral("yazici")), one);
  QCOMPARE(found(QStringLiteral("YAZICI")), one);
  QCOMPARE(found(QStringLiteral("  yonetim  yazıcı ")), one);
  QCOMPARE(found(QStringLiteral("yazıcı netz")), QStringList());
  QCOMPARE(found(QStringLiteral("gerate")),
           QStringList({QStringLiteral("two.service")}));
  // By its plain name, by what it does and by its unit
  const QStringList cups{QStringLiteral("cups.service")};
  QCOMPARE(found(QStringLiteral("printers")), cups);
  QCOMPARE(found(QStringLiteral("documents")), cups);
  QCOMPARE(found(QStringLiteral("cups")), cups);
}

void ServicesTest::failuresOfBothScopesAreReported() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextListResult.services = {
      summaryOf(QStringLiteral("cups.service"), QStringLiteral("active"))};
  provider.userServices = {
      summaryOf(QStringLiteral("pipewire.service"), QStringLiteral("failed"),
                {}, ServiceScope::User),
      summaryOf(QStringLiteral("loop.service"), QStringLiteral("activating"),
                QStringLiteral("auto-restart"), ServiceScope::User)};
  ServiceManager manager(&provider);
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));
  QVERIFY(manager.failures().isEmpty());
  QVERIFY(manager.lastChecked().isValid());

  // The list of the system stays while the other one is read.
  manager.refreshAll();
  QTRY_COMPARE(manager.failures().size(), 2);
  QCOMPARE(manager.activeScope(), QStringLiteral("system"));
  QCOMPARE(listed(manager), QStringList({QStringLiteral("cups.service")}));
  const auto loud = manager.failures().at(0).toMap();
  QCOMPARE(loud.value(QStringLiteral("serviceId")).toString(),
           QStringLiteral("user:pipewire.service"));
  QCOMPARE(loud.value(QStringLiteral("restarting")).toBool(), false);
  QVERIFY(loud.value(QStringLiteral("known")).toBool());
  const auto loop = manager.failures().at(1).toMap();
  QCOMPARE(loop.value(QStringLiteral("restarting")).toBool(), true);

  // What was read in the background is there at once.
  manager.setActiveScope(QStringLiteral("user"));
  QCOMPARE(manager.providerState(), QStringLiteral("ready"));
  QCOMPARE(manager.filteredCount(), 2);

  // They are named in the order in which the list shows them.
  auto &services = *provider.userServices;
  for (const auto *unit : {"a-strange.service", "wireplumber.service",
                           "plasma-krunner.service", "obex.service"})
    services.prepend(summaryOf(QString::fromLatin1(unit),
                               QStringLiteral("failed"), {},
                               ServiceScope::User));
  manager.refresh();
  QTRY_COMPARE(manager.failures().size(), 6);
  QStringList named;
  const auto failures = manager.failures();
  for (const auto &failure : failures)
    named.append(failure.toMap()
                     .value(QStringLiteral("serviceId"))
                     .toString()
                     .section(QLatin1Char(':'), 1));
  QCOMPARE(named, listed(manager));

  provider.emitConnectionChanged(ServiceScope::User, false);
  QVERIFY(manager.failures().isEmpty());
}

void ServicesTest::openedServiceIsFoundInTheList() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextListResult.services = {
      summaryOf(QStringLiteral("a.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("b.service"), QStringLiteral("inactive"))};
  ServiceManager manager(&provider);
  manager.refresh();
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));
  QSignalSpy opened(&manager, &ServiceManager::serviceOpened);

  manager.setSearchText(QStringLiteral("a.service"));
  QCOMPARE(manager.rowOf(QStringLiteral("system:b.service")), -1);
  manager.selectService(QStringLiteral("system:a.service"));
  QCOMPARE(opened.count(), 0);

  manager.openService(QStringLiteral("system:b.service"));
  QCOMPARE(opened.count(), 1);
  QCOMPARE(opened.at(0).at(0).toString(), QStringLiteral("system:b.service"));
  QCOMPARE(manager.rowOf(QStringLiteral("system:b.service")), 1);
}

void ServicesTest::detailStaysWhileItIsReadAgain() {
  MockSystemdProvider provider;
  provider.manualDelivery = true;
  ServiceManager manager(&provider);
  const QString id = QStringLiteral("system:cups.service");

  ServiceDetailResult result;
  result.ok = true;
  result.serviceId = ServiceId::fromKey(id);
  result.detail.summary =
      summaryOf(QStringLiteral("cups.service"), QStringLiteral("active"));
  result.detail.canStop = true;

  manager.selectService(id);
  QCOMPARE(manager.detail()->state(), QStringLiteral("loading"));
  QCOMPARE(manager.detail()->title(), QStringLiteral("Printers"));
  provider.deliverDetailResult(provider.lastDetailRequestId, result);
  QCOMPARE(manager.detail()->state(), QStringLiteral("ready"));
  QCOMPARE(manager.detail()->section(), QStringLiteral("running"));

  // The buttons do not blink each time the page looks again.
  const quint64 first = provider.lastDetailRequestId;
  manager.refresh();
  QVERIFY(provider.lastDetailRequestId > first);
  QCOMPARE(manager.detail()->state(), QStringLiteral("ready"));
  QVERIFY(manager.detail()->canStop());

  result.detail.summary.activeState = QStringLiteral("inactive");
  provider.deliverDetailResult(first, {});
  QCOMPARE(manager.detail()->state(), QStringLiteral("ready"));
  provider.deliverDetailResult(provider.lastDetailRequestId, result);
  QCOMPARE(manager.detail()->section(), QStringLiteral("stopped"));

  manager.selectService(QStringLiteral("system:other.service"));
  QCOMPARE(manager.detail()->state(), QStringLiteral("loading"));
  QVERIFY(!manager.detail()->canStop());
}

void ServicesTest::startedServiceIsCheckedOnceMore() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextDetailResult.ok = true;
  auto &services = provider.nextListResult.services;
  const auto report = [&](const QString &badState, const QString &goodState) {
    services = {summaryOf(QStringLiteral("bad.service"), badState),
                summaryOf(QStringLiteral("good.service"), goodState)};
    provider.nextDetailResult.detail.summary = services.first();
  };
  const QString active = QStringLiteral("active");
  const QString failed = QStringLiteral("failed");
  const QString inactive = QStringLiteral("inactive");
  const QString bad = QStringLiteral("system:bad.service");
  const QString good = QStringLiteral("system:good.service");

  report(failed, failed);
  ServiceManager manager(&provider);
  manager.refresh();
  QTRY_COMPARE(manager.failures().size(), 2);
  manager.selectService(bad);
  const auto finish = [&](const QString &id, const QString &action,
                          const QString &result) {
    emit provider.serviceActionFinished(id, action, result, {}, {});
  };
  const auto resultOf = [&] {
    return manager.selectedAction().value(QStringLiteral("result")).toString();
  };

  // Both start, but one of them stops with an error a moment later.
  report(active, active);
  finish(bad, QStringLiteral("restart"), QStringLiteral("ok"));
  finish(good, QStringLiteral("restart"), QStringLiteral("ok"));
  // The job is done, but nobody has looked at the service yet.
  QCOMPARE(resultOf(), QStringLiteral("pending"));
  QTRY_COMPARE(resultOf(), QStringLiteral("settling"));
  QCOMPARE(manager.runningCount(), 2);
  // It is too early to say that all is well.
  QCOMPARE(manager.failures().size(), 2);

  report(failed, active);
  QTRY_COMPARE_WITH_TIMEOUT(resultOf(), QStringLiteral("crashed"), 6000);
  QTRY_COMPARE(manager.failures().size(), 1);
  QCOMPARE(manager.failures().at(0).toMap().value(QStringLiteral("result")),
           QStringLiteral("crashed"));

  // The message goes when the service is left.
  manager.clearSelection();
  manager.selectService(bad);
  QVERIFY(resultOf().isEmpty());

  // Starting a service that has failed is starting it again, also after the
  // list has moved on.
  const auto again = [&] {
    return manager.selectedAction().value(QStringLiteral("again")).toBool();
  };
  manager.runServiceAction(bad, QStringLiteral("start"));
  QVERIFY(again());
  report(active, active);
  finish(bad, QStringLiteral("start"), QStringLiteral("ok"));
  QTRY_COMPARE(resultOf(), QStringLiteral("settling"));
  QVERIFY(again());
  manager.runServiceAction(bad, QStringLiteral("start"));
  QVERIFY(!again());

  // A refusal is certain at once, and so is a stop once it shows.
  finish(bad, QStringLiteral("restart"), QStringLiteral("access_denied"));
  QCOMPARE(resultOf(), QStringLiteral("access_denied"));
  report(inactive, active);
  finish(bad, QStringLiteral("stop"), QStringLiteral("ok"));
  QCOMPARE(resultOf(), QStringLiteral("pending"));
  QTRY_COMPARE(resultOf(), QStringLiteral("ok"));
  QCOMPARE(manager.detail()->section(), QStringLiteral("stopped"));

  // So is a start that stops with an error before anyone looks.
  report(failed, active);
  finish(bad, QStringLiteral("start"), QStringLiteral("ok"));
  QTRY_COMPARE(resultOf(), QStringLiteral("crashed"));
}

void ServicesTest::anotherLanguageDescribesTheServicesAgain() {
  class Turkish : public QTranslator {
  public:
    QString translate(const char *, const char *text, const char *,
                      int) const override {
      return qstrcmp(text, "Printers") == 0 ? QStringLiteral("Yazıcılar")
                                            : QString();
    }
    bool isEmpty() const override { return false; }
  } turkish;

  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.nextListResult.services = {
      summaryOf(QStringLiteral("cups.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("udisks2.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("upower.service"), QStringLiteral("active")),
      summaryOf(QStringLiteral("wireplumber.service"),
                QStringLiteral("active"))};
  provider.nextDetailResult.ok = true;
  provider.nextDetailResult.detail.summary =
      provider.nextListResult.services.first();
  ServiceManager manager(&provider);
  manager.refresh();
  manager.selectService(QStringLiteral("system:cups.service"));
  QTRY_COMPARE(manager.detail()->state(), QStringLiteral("ready"));
  QTRY_COMPARE(manager.rowOf(QStringLiteral("system:cups.service")), 3);

  QVERIFY(QCoreApplication::installTranslator(&turkish));
  manager.retranslate();
  QCOMPARE(manager.detail()->title(), QStringLiteral("Yazıcılar"));
  QCOMPARE(manager.servicesModel()
               ->index(3, 0)
               .data(ServiceListModel::TitleRole)
               .toString(),
           QStringLiteral("Yazıcılar"));
  QCoreApplication::removeTranslator(&turkish);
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

void ServicesTest::pageShowsTheServiceItIsAskedFor() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.detailsFromList = true;
  provider.userServices.emplace();
  auto &services = provider.nextListResult.services;
  for (int i = 10; i < 90; ++i)
    services.append(summaryOf(QStringLiteral("unit-%1.service").arg(i),
                              QStringLiteral("active")));
  const QString far = QStringLiteral("system:unit-70.service");
  const QString near = QStringLiteral("system:unit-12.service");

  // Another page names the service before this page exists.
  ServiceManager manager(&provider);
  manager.openService(far);
  ShownPage page(manager);
  QVERIFY(page);
  QTRY_VERIFY(page.rowInView(far));
  QTRY_VERIFY(page.shows("serviceDetailsPanel"));

  manager.setSearchText(QStringLiteral("unit-3"));
  QTRY_COMPARE(page.list()->property("count").toInt(), 10);
  manager.openService(near);
  QTest::qWait(50);
  QVERIFY(page.rowInView(near));
  QCOMPARE(page.list()->property("count").toInt(), 80);

  // Checking again leaves the list where the user has scrolled to.
  const auto checkAgain = [&] {
    QSignalSpy checked(&manager, &ServiceManager::stateChanged);
    manager.refreshAll();
    QTRY_VERIFY(checked.size() > 0 && !manager.loading());
    QTest::qWait(50);
  };
  const auto place = [&] {
    return page.list()->property("contentY").toDouble() -
           page.list()->property("originY").toDouble();
  };
  page.list()->setProperty("contentY",
                           page.list()->property("originY").toDouble() + 1500);
  QTest::qWait(50);
  const double scrolledTo = place();
  checkAgain();
  QCOMPARE(place(), scrolledTo);
  services[2].activeState = QStringLiteral("failed");
  checkAgain();
  QVERIFY(!page.rowInView(near));

  // A selected service that is on screen stays there, wherever it moves.
  manager.openService(far);
  QTRY_VERIFY(page.rowInView(far));
  const auto change = [&](const QString &state) {
    services[60].activeState = state;
    checkAgain();
    QTRY_VERIFY(page.rowInView(far));
  };
  change(QStringLiteral("failed"));
  QVERIFY(place() < 200);
  change(QStringLiteral("inactive"));
  QVERIFY(place() > 3000);
}

void ServicesTest::pageAsksOnlyWhereItMatters() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.detailsFromList = true;
  provider.userServices.emplace();
  auto &services = provider.nextListResult.services;
  const QString active = QStringLiteral("active");
  services = {summaryOf(QStringLiteral("cups.service"), active),
              summaryOf(QStringLiteral("fwupd.service"), active),
              summaryOf(QStringLiteral("strange.service"), active),
              summaryOf(QStringLiteral("strange-off.service"),
                        QStringLiteral("inactive")),
              summaryOf(QStringLiteral("systemd-suspend.service"),
                        QStringLiteral("failed"))};
  services[3].unitFileState = QStringLiteral("static");

  ServiceManager manager(&provider);
  ShownPage page(manager);
  QVERIFY(page);
  const auto done = [&] {
    QStringList actions = std::exchange(provider.actions, {});
    return actions.join(QLatin1Char(','));
  };
  const auto select = [&](const char *unit) {
    const QString id =
        QStringLiteral("system:%1.service").arg(QLatin1String(unit));
    manager.selectService(id);
    QTRY_COMPARE(manager.detail()->state(), QStringLiteral("ready"));
    QTest::qWait(20);
  };
  QTRY_COMPARE(manager.providerState(), QStringLiteral("ready"));

  // A restart that costs nothing just happens, a stop names what ends.
  select("cups");
  page.click("restartServiceButton");
  QVERIFY(!page.asks());
  QCOMPARE(done(), QStringLiteral("restart system:cups.service"));
  emit provider.serviceActionFinished(QStringLiteral("system:cups.service"),
                                      QStringLiteral("restart"),
                                      QStringLiteral("access_denied"), {}, {});
  QTRY_VERIFY(page.find("stopServiceButton")->isEnabled());
  page.click("stopServiceButton");
  QTRY_VERIFY(page.asks());
  QVERIFY(page.question().startsWith(QStringLiteral("Printing stops")));
  page.click("cancelServiceAction");
  QTRY_VERIFY(!page.asks());
  QCOMPARE(done(), QString());
  page.click("stopServiceButton");
  QTRY_VERIFY(page.asks());
  page.click("confirmServiceAction");
  QTRY_VERIFY(!page.asks());
  QCOMPARE(done(), QStringLiteral("stop system:cups.service"));

  // Interrupting an update does harm even if the service comes back.
  select("fwupd");
  page.click("restartServiceButton");
  QTRY_VERIFY(page.asks());
  QVERIFY(page.question().contains(QStringLiteral("damage the device")));
  page.click("cancelServiceAction");
  QTRY_VERIFY(!page.asks());

  // Nobody can say what an unknown service does when it starts.
  select("strange-off");
  page.click("startServiceButton");
  QTRY_VERIFY(page.asks());
  QVERIFY(page.question().contains(QStringLiteral("strange-off.service")));
  page.click("cancelServiceAction");
  QTRY_VERIFY(!page.asks());
  QCOMPARE(done(), QString());

  // Starting this one again sends the computer to sleep.
  page.click("statusCardAction");
  QTRY_VERIFY(page.asks());
  QVERIFY(page.question().contains(QStringLiteral("goes to sleep")));
  page.click("cancelServiceAction");
  QTRY_VERIFY(!page.asks());

  // The switch shows what the system says and not what was asked for.
  select("strange");
  auto *starts = page.find("serviceBootSwitch");
  QVERIFY(starts->property("checked").toBool());
  page.click(starts);
  QVERIFY(!page.asks());
  QCOMPARE(done(), QStringLiteral("disable system:strange.service"));
  QTRY_VERIFY(!starts->property("checked").toBool());
  emit provider.serviceActionFinished(QStringLiteral("system:strange.service"),
                                      QStringLiteral("disable"),
                                      QStringLiteral("access_denied"), {}, {});
  QTRY_VERIFY(starts->property("checked").toBool());
  QVERIFY(page.shows("serviceDetailBanner"));
}

void ServicesTest::pageLeavesRoomForTheListAndTheFilters() {
  MockSystemdProvider provider;
  provider.nextListResult.ok = true;
  provider.detailsFromList = true;
  provider.userServices.emplace();
  for (int i = 10; i < 40; ++i)
    provider.nextListResult.services.append(summaryOf(
        QStringLiteral("unit-%1.service").arg(i),
        i == 10 ? QStringLiteral("failed") : QStringLiteral("active")));
  ServiceManager manager(&provider);
  ShownPage page(manager);
  QVERIFY(page);
  QTRY_COMPARE(manager.failures().size(), 1);

  // The box is as wide as its longest entry, not only as the one it shows.
  auto *filterBox = page.find("servicesFilterBox");
  const QFontMetricsF metrics(filterBox->property("font").value<QFont>());
  const auto filters = filterBox->property("model").toList();
  QCOMPARE(filters.size(), 10);
  QTRY_VERIFY(filterBox->width() > 0);
  for (const QVariant &filter : filters) {
    const QString label =
        filter.toMap().value(QStringLiteral("label")).toString();
    QVERIFY2(metrics.horizontalAdvance(label) <=
                 filterBox->property("availableWidth").toDouble(),
             qPrintable(label));
  }

  // Usually only the list scrolls. Large letters in a small window leave it no
  // room, so all of the page does.
  auto *view = page.find("servicesScroll")
                   ->property("contentItem")
                   .value<QQuickItem *>();
  const auto hidden = [&] {
    return view->property("contentHeight").toDouble() - view->height();
  };
  QTest::qWait(50);
  QVERIFY(hidden() <= 0);
  page.resize(QSize(820, 420), 1.5);
  QTRY_VERIFY(hidden() > 0);
  QTRY_VERIFY(page.list()->height() > 3 * 52 * 1.5);
  QTest::qWait(100);
  const QString far = QStringLiteral("system:unit-35.service");
  manager.openService(far);
  QTRY_COMPARE(view->property("contentY").toDouble(), hidden());
  QVERIFY(page.rowInView(far));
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
