#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "monitor/diskmonitor.h"

class TestDiskMonitor : public QObject {
  Q_OBJECT

private slots:
  void testConstructionAndRefresh() {
    DiskMonitor dm;
    dm.refresh();

    // The host CI machine may not have mounted block devices in some
    // environments; at minimum we expect refresh() to return without crashing
    // and the signals to be emitted.
    QCOMPARE(dm.running(), true);
  }

  void testLifecycleAndMinimumInterval() {
    DiskMonitor dm;
    const int initialInterval = dm.updateInterval();
    QVERIFY(initialInterval >= 1000);

    dm.stop();
    QVERIFY(!dm.running());

    dm.setUpdateInterval(500);
    QCOMPARE(dm.updateInterval(), initialInterval);

    dm.setUpdateInterval(1500);
    QCOMPARE(dm.updateInterval(), 1500);

    dm.start();
    QVERIFY(dm.running());
  }

  void testDiskStatsFormat() {
    DiskMonitor dm;
    dm.refresh();

    const auto stats = dm.diskStats();
    for (const auto &entry : stats) {
      const auto map = entry.toMap();
      QVERIFY(map.contains(QStringLiteral("device")));
      QVERIFY(map.contains(QStringLiteral("mountPoint")));
      QVERIFY(map.contains(QStringLiteral("fsType")));
      QVERIFY(map.contains(QStringLiteral("totalBytes")));
      QVERIFY(map.contains(QStringLiteral("usedBytes")));
      QVERIFY(map.contains(QStringLiteral("usagePercent")));
    }
  }

  void testPartitionCountersAndMissingCapacity() {
    QTemporaryDir workspace;
    QVERIFY(workspace.isValid());
    QFile mounts(workspace.filePath(QStringLiteral("mounts")));
    QVERIFY(mounts.open(QIODevice::WriteOnly));
    mounts.write("/dev/ro-test-nvme0n1p2 / ext4 ro,relatime 0 0\n");
    mounts.write("/dev/ro-test-dm-3 /missing\\040mount ext4 rw 0 0\n");
    mounts.close();

    QFile counters(workspace.filePath(QStringLiteral("diskstats")));
    QVERIFY(counters.open(QIODevice::WriteOnly));
    counters.write("259 0 ro-test-nvme0n1 0 0 200 0 0 0 400 0 0 0 0\n");
    counters.write("259 2 ro-test-nvme0n1p2 0 0 20 0 0 0 40 0 0 0 0\n");
    counters.close();

    const auto previousMounts = qgetenv("RO_CONTROL_MOUNTS_PATH");
    const auto previousCounters = qgetenv("RO_CONTROL_DISKSTATS_PATH");
    qputenv("RO_CONTROL_MOUNTS_PATH", QFile::encodeName(mounts.fileName()));
    qputenv("RO_CONTROL_DISKSTATS_PATH",
            QFile::encodeName(counters.fileName()));
    DiskMonitor monitor;
    monitor.stop();
    const auto disks = monitor.diskStats();
    if (previousMounts.isNull())
      qunsetenv("RO_CONTROL_MOUNTS_PATH");
    else
      qputenv("RO_CONTROL_MOUNTS_PATH", previousMounts);
    if (previousCounters.isNull())
      qunsetenv("RO_CONTROL_DISKSTATS_PATH");
    else
      qputenv("RO_CONTROL_DISKSTATS_PATH", previousCounters);

    QCOMPARE(disks.size(), 2);
    const auto partition = disks.at(0).toMap();
    QCOMPARE(partition.value(QStringLiteral("blockDevice")).toString(),
             QStringLiteral("ro-test-nvme0n1p2"));
    QVERIFY(partition.value(QStringLiteral("readOnlyMount")).toBool());
    QVERIFY(partition.value(QStringLiteral("ioAvailable")).toBool());
    QCOMPARE(partition.value(QStringLiteral("readBytes")).toULongLong(),
             20ULL * 512);
    const auto missing = disks.at(1).toMap();
    QCOMPARE(missing.value(QStringLiteral("mountPoint")).toString(),
             QStringLiteral("/missing mount"));
    QVERIFY(!missing.value(QStringLiteral("capacityAvailable")).toBool());
    QVERIFY(!missing.value(QStringLiteral("ioAvailable")).toBool());
  }

  void testAvailableSignalEmission() {
    DiskMonitor dm;
    dm.refresh();
    QSignalSpy spy(&dm, &DiskMonitor::diskStatsChanged);
    QVERIFY(spy.isValid());
    dm.refresh();
    QVERIFY(spy.count() >= 1);
  }
};

QTEST_MAIN(TestDiskMonitor)
#include "test_diskmonitor.moc"
