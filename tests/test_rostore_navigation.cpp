#include "store/rostoreclient.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QTest>
#include <QTimer>
#include <QtConcurrentRun>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

using namespace RoControl;

namespace {
const auto service = QStringLiteral("org.projectro.RoStore");
const auto path = QStringLiteral("/org/projectro/RoStore/Navigation");
const auto interface = QStringLiteral("org.projectro.RoStore.Navigation1");

class StoreFixture : public QDBusVirtualObject {
public:
  using QDBusVirtualObject::QDBusVirtualObject;

  QString introspect(const QString &) const override { return {}; }

  bool handleMessage(const QDBusMessage &request,
                     const QDBusConnection &bus) override {
    if (request.interface() != interface)
      return false;
    methods.append(request.member());
    if (request.member() == QStringLiteral("GetCapabilities")) {
      if (deferDiscovery) {
        QTimer::singleShot(1800, this,
                           [=] { bus.send(request.createReply()); });
        return true;
      }
      return bus.send(request.createReply(
          {version, QStringList{QStringLiteral("open_package"),
                                QStringLiteral("open_search"),
                                QStringLiteral("repository_hint")}}));
    }
    if (request.member() != QStringLiteral("OpenPackage") &&
        request.member() != QStringLiteral("OpenSearch"))
      return false;
    arguments = request.arguments();
    if (replaceOwner) {
      const auto replacement = QDBusConnection::connectToBus(
          QDBusConnection::SessionBus, QStringLiteral("store-replacement"));
      replaced = QDBusConnection(bus).unregisterService(service) &&
                 QDBusConnection(replacement).registerService(service);
    }
    if (!error.isEmpty())
      return bus.send(request.createErrorReply(
          interface + QStringLiteral(".Error.") + error,
          QStringLiteral("fixture")));
    return bus.send(request.createReply());
  }

  uint version = 1;
  bool deferDiscovery = false;
  bool replaceOwner = false;
  bool replaced = false;
  QString error;
  QStringList methods;
  QVariantList arguments;
};

QString status(const QVariantMap &result) {
  return result.value(QStringLiteral("status")).toString();
}

RoStorePackageRecommendation recommendation() {
  RoStorePackageRecommendation rec;
  rec.packageId = QStringLiteral("mesa-vulkan-drivers");
  rec.repositoryId = QStringLiteral("ro-asd-beta");
  rec.architectureCompatibility = QStringLiteral("supported");
  rec.distributionCompatibility = QStringLiteral("supported");
  rec.availabilityStatus = QStringLiteral("available");
  rec.verificationStatus = QStringLiteral("repository_match");
  rec.verificationSource = QStringLiteral("fixture");
  return rec;
}
} // namespace

class StoreNavigationTest : public QObject {
  Q_OBJECT

private slots:
  void sessionTransport() {
    auto bus = QDBusConnection::sessionBus();
    QVERIFY(bus.isConnected());
    StoreFixture fixture;
    QVERIFY(bus.registerVirtualObject(path, &fixture));
    QVERIFY(bus.registerService(service));

    const auto &client = RoStoreClient::system();
    const auto rec = recommendation();
    const auto boundary =
        QtConcurrent::run([&client] { return client.boundary(); });
    QTRY_VERIFY(boundary.isFinished());
    QVERIFY(boundary.result().contractVerified);
    QVERIFY(boundary.result().capabilities.contains(
        QStringLiteral("repository_hint")));

    auto rejected = client.open(rec, false);
    QCOMPARE(status(rejected), QStringLiteral("rejected"));
    QCOMPARE(fixture.methods, QStringList{QStringLiteral("GetCapabilities")});

    QVariantMap opened;
    QObject context;
    const auto complete = [&opened](QVariantMap result) { opened = result; };
    QCOMPARE(status(client.openInBackground(rec, true, &context, complete)),
             QStringLiteral("pending"));
    QCOMPARE(status(client.openInBackground(rec, true, &context, complete)),
             QStringLiteral("pending"));
    QVERIFY(opened.isEmpty());
    QTRY_COMPARE(status(opened), QStringLiteral("opened"));
    QCOMPARE(fixture.methods.count(QStringLiteral("OpenPackage")), 1);
    QCOMPARE(fixture.arguments,
             (QVariantList{rec.packageId, rec.repositoryId}));

    auto search =
        QtConcurrent::run([&client, rec] { return client.search(rec, true); });
    QTRY_VERIFY(search.isFinished());
    QCOMPARE(status(search.result()), QStringLiteral("opened"));
    QCOMPARE(fixture.methods.last(), QStringLiteral("OpenSearch"));
    QCOMPARE(fixture.arguments,
             (QVariantList{rec.packageId, rec.repositoryId}));

    fixture.error = QStringLiteral("NotFound");
    opened.clear();
    client.openInBackground(rec, true, &context, complete);
    QTRY_COMPARE(status(opened), QStringLiteral("not_found"));
    QCOMPARE(opened.value(QStringLiteral("searchPackageId")).toString(),
             rec.packageId);
    fixture.error.clear();

    fixture.version = 2;
    auto mismatch = QtConcurrent::run([&client] { return client.boundary(); });
    QTRY_VERIFY(mismatch.isFinished());
    QCOMPARE(mismatch.result().status, QStringLiteral("incompatible_contract"));
    fixture.version = 1;

    fixture.deferDiscovery = true;
    opened.clear();
    client.openInBackground(rec, true, &context, complete);
    QTRY_COMPARE(status(opened), QStringLiteral("temporarily_unavailable"));
    QCOMPARE(fixture.methods.last(), QStringLiteral("GetCapabilities"));
    fixture.deferDiscovery = false;

    fixture.replaceOwner = true;
    opened.clear();
    client.openInBackground(rec, true, &context, complete);
    QTRY_COMPARE(status(opened), QStringLiteral("temporarily_unavailable"));
    QVERIFY(fixture.replaced);
    auto replacement = QDBusConnection(QStringLiteral("store-replacement"));
    QVERIFY(replacement.registerVirtualObject(path, &fixture));
    fixture.replaceOwner = false;
    opened.clear();
    client.openInBackground(rec, true, &context, complete);
    QTRY_COMPARE(status(opened), QStringLiteral("opened"));

    QVERIFY(replacement.unregisterService(service));
    replacement.unregisterObject(path);
    QDBusConnection::disconnectFromBus(QStringLiteral("store-replacement"));
    bus.unregisterObject(path);
  }

  void coldActivation() {
#ifdef Q_OS_UNIX
    if (getuid() == 0 || geteuid() == 0)
      QSKIP("Ro-Store activation requires an unprivileged user");
#endif
    const auto &client = RoStoreClient::system();
    const auto before = client.boundary();
    QVERIFY(before.available);
    QVERIFY(!before.navigationResponded);
    QVariantMap opened;
    QObject context;
    client.openInBackground(recommendation(), true, &context,
                            [&opened](QVariantMap result) { opened = result; });
    QTRY_COMPARE(status(opened), QStringLiteral("opened"));
    QVERIFY(client.boundary().contractVerified);
  }
};

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (app.arguments().contains(QStringLiteral("--fixture"))) {
    StoreFixture fixture;
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerVirtualObject(path, &fixture) ||
        !bus.registerService(service))
      return 1;
    QTimer checkBus;
    QObject::connect(&checkBus, &QTimer::timeout, &app, [&] {
      if (!bus.isConnected())
        app.quit();
    });
    checkBus.start(100);
    return app.exec();
  }
  StoreNavigationTest test;
  return QTest::qExec(&test, argc, argv);
}
#include "test_rostore_navigation.moc"
