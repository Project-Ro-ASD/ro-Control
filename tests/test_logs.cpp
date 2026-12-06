#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QUrl>

#include "logs/journalprovider.h"
#include "logs/journaltypes.h"
#include "logs/logmanager.h"
#include "services/servicemanager.h"
#include "services/systemdprovider.h"

using namespace RoControl;

namespace {

LogEntry makeEntry(const QString &cursor, quint64 tsUsec, int priority,
                   const QString &message, const QString &unit) {
  LogEntry e;
  e.cursor = cursor;
  e.realtimeUsec = tsUsec;
  e.formattedTime = formatJournalTimestamp(tsUsec);
  e.priority = priority;
  e.priorityLabel = journalPriorityToLabel(priority);
  e.message = message;
  e.unit = unit;
  return e;
}

class MockJournalProvider : public JournalProvider {
  Q_OBJECT

public:
  explicit MockJournalProvider(QObject *parent = nullptr)
      : JournalProvider(parent) {}

  void fetchPage(const JournalQuery &query, quint64 generation) override {
    recordedQueries.append(query);
    recordedGenerations.append(generation);
    ++fetchCount;

    if (manualDelivery) {
      return;
    }

    JournalPageResult res = nextResult;
    res.serviceId = query.serviceId;
    res.isOlderPage = !query.beforeCursor.isEmpty();
    QMetaObject::invokeMethod(
        this,
        [this, generation, res]() { emit pageFetched(generation, res); },
        Qt::QueuedConnection);
  }

  void deliver(quint64 generation, const JournalPageResult &res) {
    emit pageFetched(generation, res);
  }

  // Simulates cursor-based pagination over a controlled dataset (newest first).
  static JournalPageResult sliceDataset(const QVector<LogEntry> &dataset,
                                        const JournalQuery &query) {
    JournalPageResult res;
    res.serviceId = query.serviceId;
    res.isOlderPage = !query.beforeCursor.isEmpty();
    res.accessScope = (query.serviceId.scope == ServiceScope::User)
                          ? JournalAccessScope::CurrentUserOnly
                          : JournalAccessScope::UserPermissions;

    int startIdx = 0;
    if (res.isOlderPage) {
      int found = -1;
      for (int i = 0; i < dataset.size(); ++i) {
        if (dataset.at(i).cursor == query.beforeCursor) {
          found = i;
          break;
        }
      }
      if (found < 0) {
        res.ok = false;
        res.errorKind = JournalErrorKind::InvalidCursor;
        res.errorMessage = QStringLiteral("Cursor expired.");
        return res;
      }
      startIdx = found + 1;
    }

    const int endIdx = qMin(startIdx + query.pageSize, dataset.size());
    for (int i = startIdx; i < endIdx; ++i) {
      res.entries.append(dataset.at(i));
    }
    res.hasMore = (endIdx < dataset.size());
    if (!res.entries.isEmpty()) {
      res.nextCursor = res.entries.constLast().cursor;
    }
    res.ok = true;
    return res;
  }

  bool manualDelivery = false;
  int fetchCount = 0;
  QVector<JournalQuery> recordedQueries;
  QVector<quint64> recordedGenerations;
  JournalPageResult nextResult;
};

} // namespace

class LogsTest : public QObject {
  Q_OBJECT

private slots:
  void supportReportRequiresOptInForMessages();
  void sameTimestampEntriesPaginateWithoutSkippingOrDuplicating();
  void sameUnitNameInSystemAndUserScopesRemainIsolated();
  void filterChangeDuringInFlightQueryIgnoresStaleResponse();
  void concurrentLoadOlderRequestsAreSerialized();
  void emptyAccessDeniedAndSourceErrorStatesAreDistinct();
  void invalidatedCursorKeepsEntriesAndAllowsFreshRefresh();
  void logsPageAndServicesOpenLogsActionLoadCleanly();
  void liveJournaldSystemAndUserScopeVerification();
};

void LogsTest::supportReportRequiresOptInForMessages() {
  MockJournalProvider provider;
  provider.nextResult.ok = true;
  provider.nextResult.entries = {
      makeEntry(QStringLiteral("internal-cursor"), 1796580000123456ULL,
                6, QStringLiteral("example message"),
                QStringLiteral("demo.service"))};
  LogManager manager(&provider);
  manager.openForService(QStringLiteral("system:demo.service"));
  QTRY_COMPARE(manager.entryCount(), 1);

  const auto metadata =
      QJsonDocument::fromJson(manager.supportReport(false).toUtf8()).object();
  QCOMPARE(metadata.value(QStringLiteral("serviceId")).toString(),
           QStringLiteral("system:demo.service"));
  QVERIFY(!metadata.contains(QStringLiteral("records")));

  const QString report = manager.supportReport(true);
  const auto records = QJsonDocument::fromJson(report.toUtf8()).object()
                           .value(QStringLiteral("records")).toArray();
  QCOMPARE(records.size(), 1);
  QCOMPARE(records.first().toObject().value(QStringLiteral("message")).toString(),
           QStringLiteral("example message"));
  QVERIFY(!report.contains(QStringLiteral("internal-cursor")));

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  QFile saved(directory.filePath(QStringLiteral("support.json")));
  QVERIFY(manager.saveSupportReport(QUrl::fromLocalFile(saved.fileName()), report));
  QVERIFY(saved.open(QIODevice::ReadOnly));
  QCOMPARE(saved.readAll(), report.toUtf8());
  QVERIFY(!(saved.permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther)));
  QVERIFY(!manager.saveSupportReport(QUrl(QStringLiteral("https://example.org")), report));
}

void LogsTest::sameTimestampEntriesPaginateWithoutSkippingOrDuplicating() {
  // Five entries sharing the EXACT same timestamp across two pages (pageSize=3).
  const quint64 sharedTs = 1796580000123456ULL;
  const QVector<LogEntry> dataset = {
      makeEntry(QStringLiteral("c=5"), sharedTs, 6, QStringLiteral("msg-5"),
                QStringLiteral("demo.service")),
      makeEntry(QStringLiteral("c=4"), sharedTs, 6, QStringLiteral("msg-4"),
                QStringLiteral("demo.service")),
      makeEntry(QStringLiteral("c=3"), sharedTs, 6, QStringLiteral("msg-3"),
                QStringLiteral("demo.service")),
      makeEntry(QStringLiteral("c=2"), sharedTs, 6, QStringLiteral("msg-2"),
                QStringLiteral("demo.service")),
      makeEntry(QStringLiteral("c=1"), sharedTs, 6, QStringLiteral("msg-1"),
                QStringLiteral("demo.service")),
  };

  MockJournalProvider provider;
  provider.manualDelivery = true;
  LogManager manager(&provider);
  manager.setPageSize(3);

  manager.openForService(QStringLiteral("system:demo.service"));
  QCOMPARE(provider.fetchCount, 1);
  QVERIFY(provider.recordedQueries.last().beforeCursor.isEmpty());

  provider.deliver(provider.recordedGenerations.last(),
                   MockJournalProvider::sliceDataset(
                       dataset, provider.recordedQueries.last()));

  QCOMPARE(manager.state(), QStringLiteral("ready"));
  QCOMPARE(manager.entryCount(), 3);
  QVERIFY(manager.hasMore());
  QCOMPARE(manager.nextCursor(), QStringLiteral("c=3"));

  // Load older page using cursor (NOT timestamp).
  manager.loadOlder();
  QCOMPARE(provider.fetchCount, 2);
  QCOMPARE(provider.recordedQueries.last().beforeCursor, QStringLiteral("c=3"));

  provider.deliver(provider.recordedGenerations.last(),
                   MockJournalProvider::sliceDataset(
                       dataset, provider.recordedQueries.last()));

  QCOMPARE(manager.entryCount(), 5);
  QVERIFY(!manager.hasMore());

  // Verify exact order, zero duplicates, zero skips.
  const QStringList expectedMessages = {
      QStringLiteral("msg-5"), QStringLiteral("msg-4"), QStringLiteral("msg-3"),
      QStringLiteral("msg-2"), QStringLiteral("msg-1")};
  const QAbstractItemModel *model = manager.entriesModel();
  for (int i = 0; i < expectedMessages.size(); ++i) {
    QCOMPARE(model->data(model->index(i, 0), LogListModel::MessageRole)
                 .toString(),
             expectedMessages.at(i));
  }
}

void LogsTest::sameUnitNameInSystemAndUserScopesRemainIsolated() {
  MockJournalProvider provider;
  provider.manualDelivery = true;
  LogManager manager(&provider);

  manager.openForService(QStringLiteral("system:dbus-broker.service"));
  QCOMPARE(manager.scope(), QStringLiteral("system"));
  QCOMPARE(manager.unitName(), QStringLiteral("dbus-broker.service"));
  QCOMPARE(provider.recordedQueries.last().serviceId.scope,
           ServiceScope::System);

  JournalPageResult sysRes;
  sysRes.ok = true;
  sysRes.serviceId = provider.recordedQueries.last().serviceId;
  sysRes.accessScope = JournalAccessScope::UserPermissions;
  sysRes.entries = {makeEntry(QStringLiteral("sys-1"), 1000, 6,
                              QStringLiteral("system-only-log"),
                              QStringLiteral("dbus-broker.service"))};
  sysRes.nextCursor = QStringLiteral("sys-1");
  provider.deliver(provider.recordedGenerations.last(), sysRes);

  QCOMPARE(manager.entryCount(), 1);
  QCOMPARE(manager.entriesModel()
               ->data(manager.entriesModel()->index(0, 0),
                      LogListModel::MessageRole)
               .toString(),
           QStringLiteral("system-only-log"));

  // Switch to user service with the exact same unit name.
  manager.openForService(QStringLiteral("user:dbus-broker.service"));
  QCOMPARE(manager.scope(), QStringLiteral("user"));
  QCOMPARE(manager.unitName(), QStringLiteral("dbus-broker.service"));
  QCOMPARE(manager.entryCount(), 0); // List reset immediately
  QCOMPARE(provider.recordedQueries.last().serviceId.scope, ServiceScope::User);

  JournalPageResult usrRes;
  usrRes.ok = true;
  usrRes.serviceId = provider.recordedQueries.last().serviceId;
  usrRes.accessScope = JournalAccessScope::CurrentUserOnly;
  usrRes.entries = {makeEntry(QStringLiteral("usr-1"), 2000, 6,
                              QStringLiteral("user-only-log"),
                              QStringLiteral("dbus-broker.service"))};
  usrRes.nextCursor = QStringLiteral("usr-1");
  provider.deliver(provider.recordedGenerations.last(), usrRes);

  QCOMPARE(manager.entryCount(), 1);
  QCOMPARE(manager.accessScope(), QStringLiteral("current_user_only"));
  QCOMPARE(manager.entriesModel()
               ->data(manager.entriesModel()->index(0, 0),
                      LogListModel::MessageRole)
               .toString(),
           QStringLiteral("user-only-log"));
}

void LogsTest::filterChangeDuringInFlightQueryIgnoresStaleResponse() {
  MockJournalProvider provider;
  provider.manualDelivery = true;
  LogManager manager(&provider);

  manager.openForService(QStringLiteral("system:demo.service"));
  const quint64 gen1 = provider.recordedGenerations.last();
  QCOMPARE(manager.state(), QStringLiteral("loading"));

  // User changes priority filter while gen1 is still running.
  manager.setMaxPriority(3);
  const quint64 gen2 = provider.recordedGenerations.last();
  QVERIFY(gen2 > gen1);
  QCOMPARE(provider.recordedQueries.last().maxPriority, 3);

  // Deliver stale gen1 response -> MUST be ignored.
  JournalPageResult staleRes;
  staleRes.ok = true;
  staleRes.entries = {makeEntry(QStringLiteral("stale-1"), 1000, 6,
                                QStringLiteral("stale-info-log"),
                                QStringLiteral("demo.service"))};
  staleRes.nextCursor = QStringLiteral("stale-1");
  provider.deliver(gen1, staleRes);

  QCOMPARE(manager.state(), QStringLiteral("loading"));
  QCOMPARE(manager.entryCount(), 0);

  // Deliver gen2 response -> accepted.
  JournalPageResult freshRes;
  freshRes.ok = true;
  freshRes.entries = {makeEntry(QStringLiteral("err-1"), 2000, 3,
                                QStringLiteral("fresh-error-log"),
                                QStringLiteral("demo.service"))};
  freshRes.nextCursor = QStringLiteral("err-1");
  provider.deliver(gen2, freshRes);

  QCOMPARE(manager.state(), QStringLiteral("ready"));
  QCOMPARE(manager.entryCount(), 1);
  QCOMPARE(manager.entriesModel()
               ->data(manager.entriesModel()->index(0, 0),
                      LogListModel::MessageRole)
               .toString(),
           QStringLiteral("fresh-error-log"));
}

void LogsTest::concurrentLoadOlderRequestsAreSerialized() {
  MockJournalProvider provider;
  provider.manualDelivery = true;
  LogManager manager(&provider);

  manager.openForService(QStringLiteral("system:demo.service"));
  JournalPageResult p1;
  p1.ok = true;
  p1.hasMore = true;
  p1.entries = {makeEntry(QStringLiteral("c=10"), 1000, 6,
                          QStringLiteral("entry-10"),
                          QStringLiteral("demo.service"))};
  p1.nextCursor = QStringLiteral("c=10");
  provider.deliver(provider.recordedGenerations.last(), p1);

  QCOMPARE(provider.fetchCount, 1);

  // Call loadOlder() three times rapidly while the first older request is still
  // in flight -> only ONE provider request must be dispatched.
  manager.loadOlder();
  manager.loadOlder();
  manager.loadOlder();

  QCOMPARE(provider.fetchCount, 2);
  QVERIFY(manager.loadingOlder());

  // Complete the in-flight older request.
  JournalPageResult p2;
  p2.ok = true;
  p2.isOlderPage = true;
  p2.hasMore = true;
  p2.entries = {makeEntry(QStringLiteral("c=9"), 900, 6,
                          QStringLiteral("entry-9"),
                          QStringLiteral("demo.service"))};
  p2.nextCursor = QStringLiteral("c=9");
  provider.deliver(provider.recordedGenerations.last(), p2);

  QVERIFY(!manager.loadingOlder());
  QCOMPARE(manager.entryCount(), 2);

  // Now another loadOlder() is permitted.
  manager.loadOlder();
  QCOMPARE(provider.fetchCount, 3);
}

void LogsTest::emptyAccessDeniedAndSourceErrorStatesAreDistinct() {
  MockJournalProvider provider;
  provider.manualDelivery = true;
  LogManager manager(&provider);

  // 1. Empty result
  manager.openForService(QStringLiteral("system:quiet.service"));
  JournalPageResult emptyRes;
  emptyRes.ok = true;
  emptyRes.hasMore = false;
  provider.deliver(provider.recordedGenerations.last(), emptyRes);
  QCOMPARE(manager.state(), QStringLiteral("empty"));
  QCOMPARE(manager.entryCount(), 0);

  // 2. Access denied
  manager.refresh();
  JournalPageResult deniedRes;
  deniedRes.ok = false;
  deniedRes.errorKind = JournalErrorKind::AccessDenied;
  deniedRes.errorMessage = QStringLiteral("Permission denied");
  provider.deliver(provider.recordedGenerations.last(), deniedRes);
  QCOMPARE(manager.state(), QStringLiteral("access_denied"));
  QCOMPARE(manager.errorMessage(), QStringLiteral("Permission denied"));

  // 3. Source error
  manager.refresh();
  JournalPageResult errRes;
  errRes.ok = false;
  errRes.errorKind = JournalErrorKind::SourceError;
  errRes.errorMessage = QStringLiteral("Corrupted journal file");
  provider.deliver(provider.recordedGenerations.last(), errRes);
  QCOMPARE(manager.state(), QStringLiteral("error"));
  QCOMPARE(manager.errorMessage(), QStringLiteral("Corrupted journal file"));
}

void LogsTest::invalidatedCursorKeepsEntriesAndAllowsFreshRefresh() {
  MockJournalProvider provider;
  provider.manualDelivery = true;
  LogManager manager(&provider);

  manager.openForService(QStringLiteral("system:rotating.service"));
  JournalPageResult p1;
  p1.ok = true;
  p1.hasMore = true;
  p1.entries = {makeEntry(QStringLiteral("c=100"), 5000, 6,
                          QStringLiteral("newest"),
                          QStringLiteral("rotating.service"))};
  p1.nextCursor = QStringLiteral("c=100");
  provider.deliver(provider.recordedGenerations.last(), p1);

  QCOMPARE(manager.entryCount(), 1);
  QVERIFY(!manager.cursorInvalidated());

  // Attempt loadOlder -> journal rotated, cursor invalidated.
  manager.loadOlder();
  JournalPageResult invalidRes;
  invalidRes.ok = false;
  invalidRes.isOlderPage = true;
  invalidRes.errorKind = JournalErrorKind::InvalidCursor;
  invalidRes.errorMessage = QStringLiteral("Cursor rotated away");
  provider.deliver(provider.recordedGenerations.last(), invalidRes);

  QVERIFY(manager.cursorInvalidated());
  QVERIFY(!manager.loadingOlder());
  QVERIFY(!manager.hasMore());
  QCOMPARE(manager.state(), QStringLiteral("ready"));
  QCOMPARE(manager.entryCount(), 1); // Existing entries remain visible!
  QCOMPARE(manager.cursorErrorMessage(), QStringLiteral("Cursor rotated away"));

  // Fresh refresh clears cursorInvalidated and fetches from tail again.
  manager.refresh();
  QVERIFY(!manager.cursorInvalidated());
  QVERIFY(provider.recordedQueries.last().beforeCursor.isEmpty());

  JournalPageResult freshP1;
  freshP1.ok = true;
  freshP1.hasMore = false;
  freshP1.entries = {makeEntry(QStringLiteral("c=200"), 6000, 6,
                               QStringLiteral("fresh-newest"),
                               QStringLiteral("rotating.service"))};
  freshP1.nextCursor = QStringLiteral("c=200");
  provider.deliver(provider.recordedGenerations.last(), freshP1);

  QCOMPARE(manager.state(), QStringLiteral("ready"));
  QCOMPARE(manager.entryCount(), 1);
  QVERIFY(!manager.cursorInvalidated());
}

void LogsTest::logsPageAndServicesOpenLogsActionLoadCleanly() {
  MockJournalProvider journalProvider;
  journalProvider.manualDelivery = true;
  LogManager logManager(&journalProvider);

  QQmlEngine engine;
  const QUrl logsUrl = QUrl::fromLocalFile(
      QStringLiteral(RO_CONTROL_SOURCE_DIR "/src/qml/pages/LogsPage.qml"));
  QQmlComponent logsComp(&engine, logsUrl);
  QVERIFY2(logsComp.status() == QQmlComponent::Ready,
           qPrintable(logsComp.errorString()));

  QVariantMap logsProps;
  logsProps.insert(QStringLiteral("logManager"),
                   QVariant::fromValue(&logManager));
  std::unique_ptr<QObject> logsObj(
      logsComp.createWithInitialProperties(logsProps));
  QVERIFY2(logsObj != nullptr, qPrintable(logsComp.errorString()));

  // Verify ServicesPage has openLogsRequested signal and loads cleanly.
  class DummySystemdProvider : public SystemdProvider {
  public:
    explicit DummySystemdProvider(QObject *parent = nullptr)
        : SystemdProvider(false, parent) {}
  };
  DummySystemdProvider dummySystemd;
  ServiceManager serviceManager(&dummySystemd);
  const QUrl svcUrl = QUrl::fromLocalFile(
      QStringLiteral(RO_CONTROL_SOURCE_DIR "/src/qml/pages/ServicesPage.qml"));
  QQmlComponent svcComp(&engine, svcUrl);
  QVERIFY2(svcComp.status() == QQmlComponent::Ready,
           qPrintable(svcComp.errorString()));

  QVariantMap svcProps;
  svcProps.insert(QStringLiteral("serviceManager"),
                  QVariant::fromValue(&serviceManager));
  std::unique_ptr<QObject> svcObj(
      svcComp.createWithInitialProperties(svcProps));
  QVERIFY2(svcObj != nullptr, qPrintable(svcComp.errorString()));

  QVERIFY(svcObj->findChild<QObject *>(
              QStringLiteral("openServiceLogsButton")) != nullptr);
  QVERIFY(logsObj->findChild<QObject *>(QStringLiteral("logsListView")) !=
          nullptr);
  QVERIFY(logsObj->findChild<QObject *>(QStringLiteral("logsScopeBadge")) !=
          nullptr);
}

void LogsTest::liveJournaldSystemAndUserScopeVerification() {
  // 1. Live System service query (dbus-broker.service)
  JournalQuery sysQ;
  sysQ.serviceId = ServiceId{ServiceScope::System,
                             QStringLiteral("dbus-broker.service")};
  sysQ.bootFilter = JournalBootFilter::Current;
  sysQ.pageSize = 5;

  const JournalPageResult sysPage1 = JournalProvider::executeQuerySync(sysQ);
  if (sysPage1.errorKind == JournalErrorKind::AccessDenied) {
    qInfo() << "System journal access denied for current user (expected on "
               "restricted accounts):"
            << sysPage1.errorMessage;
  } else {
    QVERIFY2(sysPage1.ok, qPrintable(sysPage1.errorMessage));
    if (!sysPage1.entries.isEmpty()) {
      // Verify newest-to-oldest order
      for (int i = 1; i < sysPage1.entries.size(); ++i) {
        QVERIFY(sysPage1.entries.at(i - 1).realtimeUsec >=
                sysPage1.entries.at(i).realtimeUsec);
      }
      // If more pages exist, verify cursor pagination has no duplicate of
      // nextCursor.
      if (sysPage1.hasMore && !sysPage1.nextCursor.isEmpty()) {
        JournalQuery sysQ2 = sysQ;
        sysQ2.beforeCursor = sysPage1.nextCursor;
        const JournalPageResult sysPage2 =
            JournalProvider::executeQuerySync(sysQ2);
        QVERIFY2(sysPage2.ok, qPrintable(sysPage2.errorMessage));
        for (const auto &e : sysPage2.entries) {
          QVERIFY(e.cursor != sysPage1.nextCursor);
        }
      }
    }
  }

  // 2. Live User service query (dbus-broker.service)
  JournalQuery usrQ;
  usrQ.serviceId =
      ServiceId{ServiceScope::User, QStringLiteral("dbus-broker.service")};
  usrQ.bootFilter = JournalBootFilter::Current;
  usrQ.pageSize = 5;

  const JournalPageResult usrPage1 = JournalProvider::executeQuerySync(usrQ);
  QVERIFY2(usrPage1.ok, qPrintable(usrPage1.errorMessage));
  QCOMPARE(usrPage1.accessScope, JournalAccessScope::CurrentUserOnly);

  // 3. Real libsystemd invalid cursor detection
  JournalQuery badCursorQ = usrQ;
  badCursorQ.beforeCursor = QStringLiteral(
      "s=00000000000000000000000000000000;i=1;"
      "b=00000000000000000000000000000000;m=1;t=1;x=0");
  const JournalPageResult badRes =
      JournalProvider::executeQuerySync(badCursorQ);
  QVERIFY(!badRes.ok);
  QCOMPARE(badRes.errorKind, JournalErrorKind::InvalidCursor);
}

int main(int argc, char *argv[]) {
  QGuiApplication app(argc, argv);
  LogsTest test;
  QTEST_SET_MAIN_SOURCE_PATH
  return QTest::qExec(&test, argc, argv);
}

#include "test_logs.moc"
