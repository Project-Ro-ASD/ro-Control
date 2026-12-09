#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/gpumonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/rammonitor.h"
#include "monitor/telemetrycontract.h"
#include "system/hardwareprobe.h"
#include "system/telemetryserializer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

namespace {

struct Fixture {
  QTemporaryDir root;
  QHash<QByteArray, QByteArray> environment;

  ~Fixture() {
    for (auto it = environment.cbegin(); it != environment.cend(); ++it) {
      if (it.value().isNull())
        qunsetenv(it.key().constData());
      else
        qputenv(it.key().constData(), it.value());
    }
  }

  void use(const QByteArray &name, const QString &relative) {
    environment.insert(name, qgetenv(name.constData()));
    qputenv(name.constData(), root.filePath(relative).toUtf8());
  }

  bool write(const QString &relative, const QByteArray &value) {
    const QString path = root.filePath(relative);
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) &&
           file.open(QIODevice::WriteOnly) && file.write(value) == value.size();
  }
};

} // namespace

class TestAdvancedMetrics : public QObject {
  Q_OBJECT

private slots:
  void freshnessStates() {
    using RoControl::sampleMetadata;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    QCOMPARE(sampleMetadata(0, false, {}, 1000).value("status").toString(),
             QStringLiteral("missing"));
    QCOMPARE(sampleMetadata(now, false, {}, 1000).value("status").toString(),
             QStringLiteral("unavailable"));
    QVERIFY(sampleMetadata(now, true, {}, 1000).value("valid").toBool());
    const auto stale = sampleMetadata(now - 2000, true, {}, 1000);
    QCOMPARE(stale.value("status").toString(), QStringLiteral("stale"));
    QVERIFY(!stale.value("valid").toBool());
  }

  void cpuTopologyLoadAndCounterRegression() {
    Fixture fixture;
    fixture.use("RO_CONTROL_PROC_STAT_PATH", "stat");
    fixture.use("RO_CONTROL_LOADAVG_PATH", "load");
    fixture.use("RO_CONTROL_CPU_SYSFS_ROOT", "cpu");
    fixture.use("RO_CONTROL_POWERCAP_ROOT", "powercap");
    fixture.use("RO_CONTROL_POWER_SUPPLY_ROOT", "no-supply");
    fixture.use("RO_CONTROL_HWMON_ROOT", "no-hwmon");
    fixture.use("RO_CONTROL_THERMAL_ROOT", "no-thermal");
    fixture.use("RO_CONTROL_COMMAND_SENSORS", "no-sensors");
    fixture.use("RO_CONTROL_COMMAND_ACPI", "no-acpi");
    fixture.use("RO_CONTROL_COMMAND_VCGENCMD", "no-vcgencmd");
    QVERIFY(fixture.write(
        "stat", "cpu 100 0 20 700 10 0 0 0\ncpu0 100 0 20 700 10 0 0 0\n"));
    QVERIFY(fixture.write("load", "0.25 0.50 1.50 1/300 5\n"));
    for (const auto &cpu : {"cpu/cpu0", "cpu/cpu1"}) {
      QVERIFY(
          fixture.write(QString(cpu) + "/topology/physical_package_id", "0"));
      QVERIFY(fixture.write(QString(cpu) + "/topology/core_id", "2"));
    }
    QVERIFY(fixture.write("cpu/cpu0/cpufreq/scaling_cur_freq", "2400000"));
    QVERIFY(fixture.write("cpu/cpu0/cpufreq/cpuinfo_min_freq", "800000"));
    QVERIFY(fixture.write("cpu/cpu1/cpufreq/cpuinfo_max_freq", "broken"));
    QVERIFY(fixture.write("powercap/intel-rapl:0/name", "package-0"));
    QVERIFY(fixture.write("powercap/intel-rapl:0/energy_uj", "2500000"));
    QVERIFY(fixture.write("powercap/intel-rapl:0/max_energy_range_uj",
                          "100000000"));
    const auto hardware = RoControl::HardwareProbe::readCpuHardwareMetrics();
    QCOMPARE(hardware.value("threadCount").toInt(), 2);
    QCOMPARE(hardware.value("coreCount").toInt(), 1);
    QCOMPARE(hardware.value("packageCount").toInt(), 1);
    QCOMPARE(hardware.value("frequencyMHz").toDouble(), 2400.0);
    QCOMPARE(hardware.value("energyDomains")
                 .toList()
                 .first()
                 .toMap()
                 .value("energyJ")
                 .toDouble(),
             2.5);

    CpuMonitor cpu;
    cpu.stop();
    QTRY_VERIFY(cpu.metrics()
                    .value("hardware")
                    .toMap()
                    .value("meta")
                    .toMap()
                    .value("valid")
                    .toBool());
    QVERIFY(!cpu.metrics().contains("usagePercent"));
    QCOMPARE(cpu.metrics().value("load5").toDouble(), 0.50);
    QTest::qWait(660);
    QVERIFY(fixture.write(
        "stat", "cpu 130 0 30 750 20 0 0 0\ncpu0 130 0 30 750 20 0 0 0\n"));
    cpu.refresh();
    QCOMPARE(cpu.metrics().value("usagePercent").toDouble(), 40.0);
    const auto rows = cpu.metrics().value("logicalProcessors").toList();
    QCOMPARE(rows.first().toMap().value("usagePercent").toDouble(), 40.0);
    QTest::qWait(660);
    QVERIFY(
        fixture.write("stat", "cpu 1 0 1 1 1 0 0 0\ncpu1 1 0 1 1 1 0 0 0\n"));
    cpu.refresh();
    QVERIFY(!cpu.metrics().contains("usagePercent"));
    const auto replacement =
        cpu.metrics().value("logicalProcessors").toList().first().toMap();
    QCOMPARE(replacement.value("id").toInt(), 1);
    QVERIFY(!replacement.contains("usagePercent"));
    QVERIFY(fixture.write("stat", "cpu 1 0 nope 1 1 0 0 0\n"));
    cpu.refresh();
    QVERIFY(!cpu.available());
  }

  void ramBytesPressureAndSerializer() {
    Fixture fixture;
    fixture.use("RO_CONTROL_MEMINFO_PATH", "meminfo");
    fixture.use("RO_CONTROL_MEMORY_PSI_PATH", "memory");
    fixture.use("RO_CONTROL_ZRAM_SYSFS_ROOT", "block");
    fixture.use("RO_CONTROL_SWAPS_PATH", "swaps");
    QVERIFY(fixture.write("meminfo",
                          "MemTotal: 8192 kB\nMemAvailable: 4096 kB\n"
                          "Cached: 1024 kB\nBuffers: 64 kB\n"
                          "SwapTotal: 4096 kB\nSwapFree: 3072 kB\n"));
    QVERIFY(fixture.write("memory",
                          "some avg10=0.42 avg60=0.01 avg300=0.00 total=125\n"
                          "full avg10=broken total=0\n"));
    QVERIFY(fixture.write(
        "swaps",
        "Filename Type Size Used Priority\n/dev/zram0 partition 4096 0 100\n"));
    QVERIFY(fixture.write("block/zram0/disksize", "4194304"));
    QVERIFY(fixture.write("block/zram0/mm_stat", "4096 1024 2048 0 0 0 0 0\n"));
    RamMonitor ram;
    ram.stop();
    const auto metrics = ram.metrics();
    QCOMPARE(metrics.value("usedBytes").toLongLong(), 4194304);
    QCOMPARE(metrics.value("cacheBytes").toLongLong(), 1048576);
    QCOMPARE(metrics.value("swapUsedBytes").toLongLong(), 1048576);
    const auto zram = metrics.value("zram").toMap();
    QCOMPARE(zram.value("swapUsedBytes").toLongLong(), 0);
    QCOMPARE(zram.value("compressionRatio").toDouble(), 4.0);
    const auto pressure = metrics.value("pressure").toMap();
    QCOMPARE(pressure.value("some").toMap().value("avg10Percent").toDouble(),
             0.42);
    QVERIFY(!pressure.value("full").toMap().contains("avg10Percent"));
    QVERIFY(!ram.usageHistory().isEmpty());
    RoControl::TelemetrySerializer::TelemetrySources sources;
    sources.ram = &ram;
    const auto json =
        RoControl::TelemetrySerializer::buildFullTelemetryObject(sources);
    QCOMPARE(json.value("ram").toObject().value("usedMiB").toInt(), 4);
    QCOMPARE(json.value("ram")
                 .toObject()
                 .value("metrics")
                 .toObject()
                 .value("usedBytes")
                 .toInteger(),
             4194304);

    QVERIFY(fixture.write("meminfo",
                          "MemTotal: 8192 kB\nMemAvailable: invalid kB\n"));
    ram.refresh();
    QVERIFY(!ram.metrics().contains("usedBytes"));
    QVERIFY(!ram.metrics().value("meta").toMap().value("valid").toBool());
    QCOMPARE(ram.usageHistory().size(), 1);
  }

  void multiBatteryAndAc() {
    Fixture fixture;
    fixture.use("RO_CONTROL_POWER_SUPPLY_ROOT", "supply");
    QVERIFY(fixture.write("supply/AC/type", "Mains"));
    QVERIFY(fixture.write("supply/AC/online", "0"));
    auto snapshot = RoControl::HardwareProbe::readBatteryMetrics();
    QVERIFY(snapshot.value("batteries").toList().isEmpty());
    QVERIFY(snapshot.contains("acOnline"));
    QVERIFY(!snapshot.value("acOnline").toBool());
    QVERIFY(fixture.write("supply/BAT0/type", "Battery"));
    QVERIFY(fixture.write("supply/BAT0/status", "Discharging"));
    QVERIFY(fixture.write("supply/BAT0/capacity", "50"));
    QVERIFY(fixture.write("supply/BAT0/energy_now", "20000000"));
    QVERIFY(fixture.write("supply/BAT0/energy_full", "40000000"));
    QVERIFY(fixture.write("supply/BAT0/energy_full_design", "50000000"));
    QVERIFY(fixture.write("supply/BAT0/power_now", "10000000"));
    QVERIFY(fixture.write("supply/BAT1/type", "Battery"));
    QVERIFY(fixture.write("supply/BAT1/status", "Unknown"));
    QVERIFY(fixture.write("supply/BAT1/cycle_count", "invalid"));
    snapshot = RoControl::HardwareProbe::readBatteryMetrics();
    const auto batteries = snapshot.value("batteries").toList();
    QCOMPARE(batteries.size(), 2);
    QCOMPARE(batteries.first().toMap().value("healthPercent").toDouble(), 80.0);
    QCOMPARE(
        batteries.first().toMap().value("estimatedRemainingSeconds").toDouble(),
        7200.0);
    QVERIFY(!batteries.last().toMap().contains("healthPercent"));
    QVERIFY(!batteries.last().toMap().contains("estimatedRemainingSeconds"));
    QVERIFY(!batteries.last().toMap().contains("cycleCount"));
  }

  void diskDeltasAndLayering() {
    Fixture fixture;
    fixture.use("RO_CONTROL_DISKSTATS_PATH", "diskstats");
    fixture.use("RO_CONTROL_MOUNTS_PATH", "mounts");
    fixture.use("RO_CONTROL_BLOCK_SYSFS_ROOT", "block");
    QVERIFY(fixture.write("mounts", "/dev/dm-0 / ext4 rw 0 0\n"));
    QVERIFY(fixture.write("block/nvme0n1/size", "2048"));
    QVERIFY(fixture.write("block/nvme0n1/device/hwmon/hwmon0/temp1_input",
                          "42000"));
    QVERIFY(fixture.write("block/dm-0/size", "1024"));
    QVERIFY(QDir().mkpath(fixture.root.filePath("block/dm-0/slaves/nvme0n1")));
    QVERIFY(fixture.write("diskstats", "259 0 nvme0n1 2 0 4 6 3 0 5 9 0 10 0\n"
                                       "253 0 dm-0 2 0 4 6 3 0 5 9 0 10 0\n"));
    DiskMonitor disk;
    disk.stop();
    disk.refresh();
    const auto devices = disk.blockDevices();
    QCOMPARE(devices.size(), 2);
    QCOMPARE(devices.first().toMap().value("temperatureC").toDouble(), 42.0);
    QCOMPARE(devices.first().toMap().value("capacityBytes").toULongLong(),
             1048576ULL);
    QCOMPARE(devices.last().toMap().value("kind").toString(),
             QStringLiteral("logical"));
    QCOMPARE(devices.last().toMap().value("mountPoints").toStringList(),
             QStringList{"/"});
    QTest::qWait(20);
    QVERIFY(
        fixture.write("diskstats", "253 0 dm-0 4 0 8 14 4 0 7 14 0 20 0\n"));
    disk.refresh();
    const auto io = disk.diskStats().first().toMap().value("io").toMap();
    QCOMPARE(io.value("readBytes").toULongLong(), 4096ULL);
    QVERIFY(io.value("readIops").toDouble() > 0);
    QCOMPARE(io.value("readLatencyMs").toDouble(), 4.0);
    QVERIFY(fixture.write("diskstats", "253 0 dm-0 0 0 0 0 0 0 0 0 0 0 0\n"));
    disk.refresh();
    QVERIFY(!disk.diskStats()
                 .first()
                 .toMap()
                 .value("io")
                 .toMap()
                 .value("rateValid")
                 .toBool());
  }

  void gpuInventoryAndVisibility() {
    Fixture fixture;
    fixture.use("RO_CONTROL_COMMAND_NVIDIA_SMI", "smi");
    fixture.use("RO_CONTROL_DRM_ROOT", "drm");
    fixture.use("RO_CONTROL_PROC_PATH", "proc");
    QVERIFY(fixture.write("smi", R"(#!/bin/sh
case "$1" in
    --query-gpu=*) cat <<'ROWS'
0, GPU A, GPU-00000000-0000-0000-0000-000000000001, 0000:01:00.0, 41, 0, 256, 4096, 0, 18, 60, 550, 700, 3, 4, 8, 16, N/A
2, GPU B, GPU-00000000-0000-0000-0000-000000000002, 0000:02:00.0, 55, 80, 1024, 8192, 22, 120, 200, 1900, 1400, 4, 4, 16, 16, N/A
ROWS
    ;;
esac
)"));
    QVERIFY(
        QFile::setPermissions(fixture.root.filePath("smi"),
                              QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QVERIFY(fixture.write("0000:03:00.0/vendor", "0x8086"));
    QVERIFY(fixture.write("0000:03:00.0/device", "0x1234"));
    QVERIFY(QDir(fixture.root.path()).mkpath("drm/card0"));
    QVERIFY(QFile::link(fixture.root.filePath("0000:03:00.0"),
                        fixture.root.filePath("drm/card0/device")));

    GpuMonitor gpu(nullptr, false);
    gpu.stop();
    QCOMPARE(gpu.gpuDevices().size(), 2);
    QVERIFY(gpu.monitoringDevices().isEmpty());
    QCOMPARE(gpu.gpuProcessCount(), 0);
    gpu.setProcessSamplingEnabled(true);
    gpu.refresh();
    QCOMPARE(gpu.monitoringDevices().size(), 3);
    const auto second =
        gpu.monitoringMetrics("GPU-00000000-0000-0000-0000-000000000002");
    QCOMPARE(second.value("utilizationPercent").toInt(), 80);
    QCOMPARE(second.value("powerDrawW").toDouble(), 120.0);
    const auto unsupported = gpu.monitoringMetrics("pci:0000:03:00.0");
    QVERIFY(unsupported.value("inventoryOnly").toBool());
    QVERIFY(!unsupported.contains("utilizationPercent"));
    QCOMPARE(gpu.selectedGpuIndex(), 0);
    QCOMPARE(gpu.metrics().value("utilizationPercent").toInt(), 0);
    gpu.setProcessSamplingEnabled(false);
    gpu.refresh();
    QVERIFY(gpu.monitoringDevices().isEmpty());
  }

  void netIdentityResetAndLinkInfo() {
    Fixture fixture;
    fixture.use("RO_CONTROL_NET_DEV_PATH", "netdev");
    fixture.use("RO_CONTROL_NET_SYSFS_ROOT", "net");
    QVERIFY(fixture.write("net/fixture0/operstate", "up"));
    QVERIFY(fixture.write("net/fixture0/ifindex", "8"));
    QVERIFY(fixture.write("net/fixture0/speed", "1000"));
    QVERIFY(fixture.write("net/fixture0/type", "1"));
    QVERIFY(fixture.write("net/fixture0/device/model", "fixture"));
    const auto sample = [&](int bytes) {
      return fixture.write(
          "netdev", "heading\nheading\nfixture0: " + QByteArray::number(bytes) +
                        " 1 0 0 0 0 0 0 5 1 0 0 0 0 0 0\n");
    };
    QVERIFY(sample(5));
    NetworkMonitor net;
    net.stop();
    QTest::qWait(20);
    QVERIFY(sample(1029));
    net.refresh();
    auto row = net.interfaces().first().toMap();
    QVERIFY(row.value("rateValid").toBool());
    QCOMPARE(row.value("linkSpeedMbps").toInt(), 1000);
    QCOMPARE(row.value("kind").toString(), QStringLiteral("physical"));
    QVERIFY(!net.rateHistory()
                 .last()
                 .toMap()
                 .value("interfaces")
                 .toList()
                 .isEmpty());
    QTest::qWait(20);
    QVERIFY(sample(2));
    net.refresh();
    QVERIFY(!net.interfaces().first().toMap().value("rateValid").toBool());
    QTest::qWait(20);
    QVERIFY(fixture.write("net/fixture0/ifindex", "9"));
    QVERIFY(sample(500));
    net.refresh();
    QVERIFY(!net.interfaces().first().toMap().value("rateValid").toBool());
    QVERIFY(fixture.write("net/fixture0/operstate", "down"));
    net.refresh();
    row = net.interfaces().first().toMap();
    QVERIFY(!row.contains("linkSpeedMbps"));
    QVERIFY(!row.value("rateValid").toBool());
  }
};

QTEST_GUILESS_MAIN(TestAdvancedMetrics)
#include "test_advanced_metrics.moc"
