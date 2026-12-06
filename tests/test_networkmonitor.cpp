#include <QFile>
#include <QSignalSpy>
#include <QTemporaryFile>
#include <QTest>

#include "monitor/networkmonitor.h"

class TestNetworkMonitor : public QObject {
  Q_OBJECT

private slots:
  void testConstructionAndRefresh() {
    NetworkMonitor nm;
    nm.refresh();

    QCOMPARE(nm.running(), true);
  }

  void testLifecycleAndMinimumInterval() {
    NetworkMonitor nm;
    const int initialInterval = nm.updateInterval();
    QVERIFY(initialInterval >= 1000);

    nm.stop();
    QVERIFY(!nm.running());

    nm.setUpdateInterval(500);
    QCOMPARE(nm.updateInterval(), initialInterval);

    nm.setUpdateInterval(1500);
    QCOMPARE(nm.updateInterval(), 1500);

    nm.start();
    QVERIFY(nm.running());
  }

  void testInterfaceStructure() {
    NetworkMonitor nm;
    nm.refresh();

    const auto ifaces = nm.interfaces();
    for (const auto &entry : ifaces) {
      const auto map = entry.toMap();
      QVERIFY(map.contains(QStringLiteral("name")));
      QVERIFY(map.contains(QStringLiteral("linkState")));
      QVERIFY(map.contains(QStringLiteral("mtu")));
      QVERIFY(map.contains(QStringLiteral("addresses")));
      QVERIFY(map.contains(QStringLiteral("rxBytes")));
      QVERIFY(map.contains(QStringLiteral("txBytes")));
      QVERIFY(map.contains(QStringLiteral("rxBytesPerSec")));
      QVERIFY(map.contains(QStringLiteral("txBytesPerSec")));
      QVERIFY(map.contains(QStringLiteral("rxPackets")));
      QVERIFY(map.contains(QStringLiteral("txPackets")));
      QVERIFY(map.contains(QStringLiteral("rxErrors")));
      QVERIFY(map.contains(QStringLiteral("txErrors")));
      QVERIFY(map.contains(QStringLiteral("rxDropped")));
      QVERIFY(map.contains(QStringLiteral("txDropped")));
    }
  }

  void testTotalCountersNonNegative() {
    NetworkMonitor nm;
    nm.refresh();

    QVERIFY(nm.totalRxBytesPerSec() >= 0);
    QVERIFY(nm.totalTxBytesPerSec() >= 0);
    QVERIFY(nm.interfaceCount() >= 0);
  }

  void testInterfaceDisappearingResetsThroughputBaseline() {
    QTemporaryFile input;
    QVERIFY(input.open());
    const auto sample = [&](const QByteArray &row) {
      return input.resize(0) && input.seek(0) &&
             input.write("header one\nheader two\n" + row) >= 0 &&
             input.flush();
    };
    QVERIFY(sample(" ro-fixture: 5 0 0 0 0 0 0 0 5 0 0 0 0 0 0 0\n"));
    const auto original = qgetenv("RO_CONTROL_NET_DEV_PATH");
    qputenv("RO_CONTROL_NET_DEV_PATH", QFile::encodeName(input.fileName()));
    NetworkMonitor monitor;
    monitor.stop();
    QTest::qWait(5);
    const bool updated =
        sample(" ro-fixture: 20 0 0 0 0 0 0 0 20 0 0 0 0 0 0 0\n");
    monitor.refresh();
    const auto available = monitor.interfaces();
    const bool removed = sample({});
    monitor.refresh();
    QTest::qWait(5);
    const bool returned =
        sample(" ro-fixture: 50 0 0 0 0 0 0 0 50 0 0 0 0 0 0 0\n");
    monitor.refresh();
    if (original.isNull())
      qunsetenv("RO_CONTROL_NET_DEV_PATH");
    else
      qputenv("RO_CONTROL_NET_DEV_PATH", original);
    QVERIFY(updated && removed && returned);
    QCOMPARE(available.size(), 1);
    const auto first = available.constFirst().toMap();
    QCOMPARE(first.value(QStringLiteral("linkState")).toString(),
             QStringLiteral("unknown"));
    QVERIFY(first.value(QStringLiteral("rxBytesPerSec")).toULongLong() > 0);
    QCOMPARE(monitor.interfaceCount(), 1);
    QCOMPARE(monitor.totalRxBytesPerSec(), 0ULL);
  }

  void testStatsChangedSignal() {
    NetworkMonitor nm;
    QSignalSpy spy(&nm, &NetworkMonitor::networkStatsChanged);
    QVERIFY(spy.isValid());
    nm.refresh();
    QVERIFY(spy.count() >= 1);
  }
};

QTEST_MAIN(TestNetworkMonitor)
#include "test_networkmonitor.moc"
