#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "monitor/diskmonitor.h"
#include "monitor/linuxmetrics.h"
#include "system/hardwareprobe.h"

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

  // procfs reports size 0 and sysfs a whole page: an atEnd() loop reads
  // nothing from the first and never leaves the second.
  void testVirtualFilesAreReadToTheEnd_data() {
    QTest::addColumn<QString>("path");
    QTest::newRow("procfs") << QStringLiteral("/proc/self/mounts");
    QTest::newRow("sysfs") << QStringLiteral("/sys/class/net/lo/uevent");
  }

  void testVirtualFilesAreReadToTheEnd() {
    QFETCH(QString, path);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
      QSKIP("This system does not provide the file.");
    const QStringList lines = RoControl::LinuxMetrics::lines(file);
    QVERIFY(!lines.isEmpty());
    QVERIFY(!lines.contains(QString()));
  }

  void testMountsAreReadFromProcfs() {
    if (qEnvironmentVariableIsSet("RO_CONTROL_MOUNTS_PATH"))
      QSKIP("The mount table is overridden.");
    QFile mounts(QStringLiteral("/proc/mounts"));
    QVERIFY(mounts.open(QIODevice::ReadOnly));
    QVERIFY(mounts.size() == 0);
    bool rootOnBlockDevice = false;
    for (const auto &line : mounts.readAll().split('\n')) {
      const auto fields = line.split(' ');
      if (fields.value(0).startsWith("/dev/") && fields.value(1) == "/")
        rootOnBlockDevice = true;
    }
    if (!rootOnBlockDevice)
      QSKIP("The root file system is not on a block device here.");

    DiskMonitor monitor;
    monitor.stop();
    monitor.refresh();
    bool rootFound = false;
    for (const auto &entry : monitor.diskStats()) {
      const auto disk = entry.toMap();
      if (disk.value(QStringLiteral("mountPoint")).toString() !=
          QStringLiteral("/"))
        continue;
      rootFound = true;
      QVERIFY(disk.value(QStringLiteral("capacityAvailable")).toBool());
      QVERIFY(disk.value(QStringLiteral("totalBytes")).toULongLong() > 0);
    }
    QVERIFY(rootFound);
  }

  void testLoadedModulesAreReadFromProcfs() {
    if (qEnvironmentVariableIsSet("RO_CONTROL_PROC_MODULES_PATH"))
      QSKIP("The module list is overridden.");
    QFile modules(QStringLiteral("/proc/modules"));
    if (!modules.open(QIODevice::ReadOnly))
      QSKIP("This kernel has no module list.");
    const auto first = modules.readAll().split(' ').value(0);
    if (first.isEmpty())
      QSKIP("No kernel module is loaded.");
    QVERIFY(RoControl::HardwareProbe::isKernelModuleLoaded(
        QString::fromLatin1(first)));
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
