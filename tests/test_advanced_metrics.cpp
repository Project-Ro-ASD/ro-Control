#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/gpumonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/rammonitor.h"
#include "monitor/telemetrycontract.h"
#include "system/hardwareprobe.h"
#include "system/providercontract.h"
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
  void platformEvidenceDistinguishesNestedEnvironments() {
    Fixture fixture;
    fixture.use("RO_CONTROL_COMMAND_SYSTEMD_DETECT_VIRT", "detect-virt");
    const auto path = fixture.root.filePath("detect-virt");
    const auto configure = [&](const QByteArray &script) {
      return fixture.write("detect-virt", "#!/bin/sh\n" + script) &&
             QFile::setPermissions(path, QFileDevice::ReadOwner |
                                             QFileDevice::WriteOwner |
                                             QFileDevice::ExeOwner);
    };
    QVERIFY(configure("case \"$1\" in\n"
                      "--container) echo podman;;\n"
                      "--vm) echo qemu;;\n"
                      "esac\n"));
    auto platform = RoControl::HardwareProbe::queryPlatformInfo(true);
    QCOMPARE(platform.executionEnvironment, QStringLiteral("container"));
    QCOMPARE(platform.containerType, QStringLiteral("podman"));
    QCOMPARE(platform.virtualMachineType, QStringLiteral("qemu"));
    QVERIFY(configure("test \"$1\" = --vm && echo kvm\n"));
    platform = RoControl::HardwareProbe::queryPlatformInfo(true);
    QCOMPARE(platform.executionEnvironment, QStringLiteral("virtual_machine"));
    QCOMPARE(platform.virtualMachineType, QStringLiteral("kvm"));
    QVERIFY(configure("echo none\nexit 1\n"));
    platform = RoControl::HardwareProbe::queryPlatformInfo(true);
    QCOMPARE(platform.executionEnvironment, QStringLiteral("unknown"));
    QVERIFY(platform.containerType.isEmpty());
    QVERIFY(platform.virtualMachineType.isEmpty());
    RoControl::HardwareProbe::invalidateAllCaches();
  }

  void pciInventoryWithoutDrmOrPciutils() {
    Fixture fixture;
    fixture.use("RO_CONTROL_COMMAND_LSPCI", "no-pciutils");
    fixture.use("RO_CONTROL_DRM_ROOT", "no-drm");
    fixture.use("RO_CONTROL_PCI_SYSFS_ROOT", "pci");
    QVERIFY(fixture.write("pci/0001:65:00.0/class", "0x030200"));
    QVERIFY(fixture.write("pci/0001:65:00.0/vendor", "0x1002"));
    QVERIFY(fixture.write("pci/0001:65:00.0/device", "0x1234"));
    QVERIFY(fixture.write("pci/0000:00:01.0/class", "0x020000"));
    const auto devices = RoControl::HardwareProbe::queryAllGpuIdentities(true);
    QCOMPARE(devices.size(), 1);
    QCOMPARE(devices.first().hardwareId, QStringLiteral("pci:0001:65:00.0"));
    QCOMPARE(devices.first().vendor, QStringLiteral("AMD"));
    QCOMPARE(devices.first().gpuClass, QStringLiteral("unknown"));
    QVERIFY(devices.first().drmCard.isEmpty());
    QVERIFY(devices.first().driver.isEmpty());
    QVERIFY(
        QDir(fixture.root.filePath("pci/0001:65:00.0")).removeRecursively());
    QVERIFY(RoControl::HardwareProbe::queryAllGpuIdentities().isEmpty());
  }

  void cpuTopologyCountsKnownPackagesWithIncompleteCores() {
    Fixture fixture;
    fixture.use("RO_CONTROL_CPU_SYSFS_ROOT", "cpu");
    fixture.use("RO_CONTROL_POWERCAP_ROOT", "no-powercap");
    QVERIFY(fixture.write("cpu/cpu0/topology/physical_package_id", "0"));
    QVERIFY(fixture.write("cpu/cpu0/topology/core_id", "0"));
    QVERIFY(fixture.write("cpu/cpu1/topology/physical_package_id", "1"));
    QVERIFY(fixture.write("cpu/cpu1/topology/core_id", "-1"));
    QVERIFY(fixture.write("cpu/cpu1/cpu_capacity", "512"));
    QVERIFY(fixture.write("cpu/cpu2/online", "0"));
    auto hardware = RoControl::HardwareProbe::readCpuHardwareMetrics();
    QCOMPARE(hardware.value("threadCount").toInt(), 2);
    QCOMPARE(hardware.value("packageCount").toInt(), 2);
    QVERIFY(!hardware.contains("coreCount"));
    QCOMPARE(hardware.value("processors")
                 .toList()
                 .at(1)
                 .toMap()
                 .value("schedulerCapacity")
                 .toLongLong(),
             512);
    QVERIFY(fixture.write("cpu/cpu1/topology/core_id", "0"));
    hardware = RoControl::HardwareProbe::readCpuHardwareMetrics();
    QCOMPARE(hardware.value("coreCount").toInt(), 2);
  }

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
    QVERIFY(fixture.write("supply/BAT0/energy_now", "50000000"));
    snapshot = RoControl::HardwareProbe::readBatteryMetrics();
    QVERIFY(!snapshot.value("batteries")
                 .toList()
                 .first()
                 .toMap()
                 .contains("estimatedRemainingSeconds"));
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

  void linuxGpuProvidersAndRecovery() {
    Fixture fixture;
    fixture.use("RO_CONTROL_COMMAND_NVIDIA_SMI", "smi");
    fixture.use("RO_CONTROL_COMMAND_LSPCI", "lspci");
    fixture.use("RO_CONTROL_DRM_ROOT", "drm");
    fixture.use("RO_CONTROL_PROC_PATH", "proc");

    const auto executable = [&](const QString &path, const QByteArray &body) {
      return fixture.write(path, body) &&
             QFile::setPermissions(fixture.root.filePath(path),
                                   QFileDevice::ReadOwner |
                                       QFileDevice::WriteOwner |
                                       QFileDevice::ExeOwner);
    };
    const QByteArray smi = R"(#!/bin/sh
if test -f "$0.down"; then exit 1; fi
printf '%s\n' '0, GeForce, GPU-12345678-0000-0000-0000-000000000001, 0000:01:00.0, 51, 13, 256, 4096, [Not Supported], 18, N/A, 550, 700, 3, 4, 8, 16, N/A'
)";
    const QByteArray lspci = R"(#!/bin/sh
printf x >> "$0.calls"
printf '%s\n' '02:00.0 "VGA compatible controller" "AMD" "Raphael [Radeon Graphics]"' '03:00.0 "VGA compatible controller" "Intel" "UHD Graphics"' '04:00.0 "VGA compatible controller" "Intel" "Arc B580"'
)";
    QVERIFY(executable("smi", smi));
    QVERIFY(executable("lspci", lspci));
    const auto addCard = [&](int index, const QString &path,
                             const QByteArray &vendor, const QString &driver) {
      const auto card = QString("drm/card%1").arg(index);
      const auto module = "modules/" + driver;
      const auto driverPath = "drivers/" + driver;
      if (!QDir(fixture.root.path()).mkpath(driverPath) ||
          !QDir(fixture.root.path()).mkpath(module))
        return false;
      const auto moduleLink = fixture.root.filePath(driverPath + "/module");
      if (!QFileInfo::exists(moduleLink) &&
          !QFile::link(fixture.root.filePath(module), moduleLink))
        return false;
      return fixture.write(path + "/vendor", vendor) &&
             QDir(fixture.root.path()).mkpath(card) &&
             QFile::link(fixture.root.filePath(path),
                         fixture.root.filePath(card + "/device")) &&
             QFile::link(fixture.root.filePath(driverPath),
                         fixture.root.filePath(path + "/driver"));
    };

    QVERIFY(addCard(5, "0000:02:00.0", "0x1002", "amdgpu"));
    QVERIFY(addCard(2, "0000:03:00.0", "0x8086", "i915"));
    QVERIFY(addCard(7, "0000:04:00.0", "0x8086", "xe"));
    QVERIFY(addCard(4, "platform/gpu", "0x1002", "other"));
    QVERIFY(addCard(3, "0000:01:00.0", "0x10de", "nvidia"));

    const auto hwmon = QStringLiteral("0000:02:00.0/hwmon/hwmon0/");
    QVERIFY(fixture.write(hwmon + "temp1_input", "48500"));
    QVERIFY(fixture.write(hwmon + "temp1_label", "edge"));
    QVERIFY(fixture.write(hwmon + "temp2_input", "62000"));
    QVERIFY(fixture.write(hwmon + "temp2_label", "junction"));
    QVERIFY(fixture.write(hwmon + "temp3_input", "51000"));
    QVERIFY(fixture.write(hwmon + "temp3_label", "mem"));
    QVERIFY(fixture.write(hwmon + "freq1_input", "1450000000"));
    QVERIFY(fixture.write(hwmon + "freq2_input", "800000000"));
    QVERIFY(fixture.write(hwmon + "power1_average", "15250000"));
    QVERIFY(fixture.write(hwmon + "fan1_input", "1700"));
    QVERIFY(fixture.write("0000:02:00.0/gpu_busy_percent", "0"));
    QVERIFY(fixture.write("0000:02:00.0/mem_info_vram_total", "536870912"));
    QVERIFY(fixture.write("0000:02:00.0/mem_info_vram_used", "104857600"));
    QVERIFY(fixture.write("drm/card2/gt_act_freq_mhz", "950"));
    QVERIFY(fixture.write("0000:04:00.0/tile0/gt0/freq0/act_freq", "1800"));
    QVERIFY(
        fixture.write("0000:04:00.0/tile0/vram0/total_bytes", "12884901888"));
    QVERIFY(fixture.write("platform/gpu/hwmon/hwmon0/temp1_input", "32000"));

    const QString xeIdle = "0000:04:00.0/tile0/gt0/gtidle/idle_residency_ms";
    const QString intelEnergy = "0000:03:00.0/hwmon/hwmon0/energy1_input";
    QVERIFY(fixture.write(xeIdle, "1000"));
    QVERIFY(fixture.write(intelEnergy, "1000000"));

    const QString nvidiaId = "GPU-12345678-0000-0000-0000-000000000001";
    const QString amdId = "pci:0000:02:00.0";
    GpuMonitor gpu;
    gpu.stop();
    gpu.refresh();
    QCOMPARE(gpu.monitoringDevices().size(), 5);
    QCOMPARE(gpu.thermalSample().deviceId, nvidiaId);

    const auto amd = gpu.monitoringMetrics(amdId);
    QCOMPARE(amd.value("providerId").toString(), "amd.amdgpu");
    QCOMPARE(amd.value("kernelModule").toString(), "amdgpu");
    QCOMPARE(amd.value("drmCard").toString(), "card5");
    QCOMPARE(amd.value("temperatureC").toDouble(), 48.5);
    QCOMPARE(amd.value("hotspotTemperatureC").toDouble(), 62.0);
    QCOMPARE(amd.value("memoryTemperatureC").toDouble(), 51.0);
    QCOMPARE(amd.value("temperatureSensors").toList().size(), 3);
    QCOMPARE(amd.value("graphicsClockMHz").toDouble(), 1450.0);
    QCOMPARE(amd.value("memoryClockMHz").toDouble(), 800.0);
    QCOMPARE(amd.value("powerDrawW").toDouble(), 15.25);
    QCOMPARE(amd.value("fanRpm").toInt(), 1700);
    QVERIFY(amd.contains("utilizationPercent"));
    QCOMPARE(amd.value("utilizationPercent").toInt(), 0);
    QCOMPARE(amd.value("memoryKind").toString(), "shared");
    QCOMPARE(amd.value("memoryTotalMiB").toInt(), 512);
    QCOMPARE(amd.value("memoryUsedMiB").toInt(), 100);
    QVERIFY(!amd.contains("vramTotalMiB"));

    const auto intel = gpu.monitoringMetrics("pci:0000:03:00.0");
    QCOMPARE(intel.value("providerId").toString(), "intel.i915");
    QCOMPARE(intel.value("graphicsClockMHz").toInt(), 950);
    QCOMPARE(intel.value("memoryKind").toString(), "shared");
    QVERIFY(!intel.contains("memoryTotalMiB"));
    QVERIFY(!intel.contains("utilizationPercent"));
    const auto xe = gpu.monitoringMetrics("pci:0000:04:00.0");
    QCOMPARE(xe.value("providerId").toString(), "intel.xe");
    QCOMPARE(xe.value("graphicsClockMHz").toInt(), 1800);
    QCOMPARE(xe.value("memoryKind").toString(), "dedicated");
    QCOMPARE(xe.value("memoryTotalMiB").toInt(), 12288);
    QVERIFY(!xe.contains("memoryUsedMiB"));

    const auto generic =
        gpu.monitoringMetrics("drm:" + fixture.root.filePath("platform/gpu"));
    QCOMPARE(generic.value("providerId").toString(), "linux.drm");
    QCOMPARE(generic.value("temperatureC").toInt(), 32);
    QVERIFY(generic.value("pciAddress").toString().isEmpty());

    const auto desc = RoControl::ProviderRegistry::describeGpuSample(amd);
    const auto metricEvidence = [](const QVariantMap &sample,
                                   const QString &id) {
      const auto provider =
          RoControl::ProviderRegistry::describeGpuSample(sample);
      for (const auto &cap : provider.capabilities)
        if (cap.id == id)
          return cap.evidence;
      return QVariantMap{};
    };
    const auto utilization = metricEvidence(amd, "gpu.utilization");
    const auto nvidia = gpu.monitoringMetrics(nvidiaId);
    QCOMPARE(metricEvidence(nvidia, "gpu.fan_percent")
                 .value("supportState")
                 .toString(),
             "unsupported");
    QCOMPARE(metricEvidence(nvidia, "gpu.power_limit")
                 .value("measurementState")
                 .toString(),
             "unavailable");
    QCOMPARE(nvidia.value("drmCard").toString(), "card3");
    QCOMPARE(utilization.value("measurementState").toString(), "valid");
    QCOMPARE(utilization.value("hardwareId").toString(), amdId);
    QVERIFY(
        utilization.value("source").toString().endsWith("/gpu_busy_percent"));
    QVERIFY(utilization.value("capturedAtUtcMs").toLongLong() > 0);
    QCOMPARE(metricEvidence(intel, "gpu.utilization")
                 .value("measurementState")
                 .toString(),
             "unknown");
    auto staleAmd = amd;
    auto staleMeta = staleAmd.value("meta").toMap();
    staleMeta.insert("valid", false);
    staleMeta.insert("status", "stale");
    staleAmd.insert("meta", staleMeta);
    QCOMPARE(metricEvidence(staleAmd, "gpu.utilization")
                 .value("measurementState")
                 .toString(),
             "stale");
    QVERIFY(desc.measurementValid);
    QVERIFY(desc.supportsCapability("gpu.memory_capacity"));
    QVERIFY(desc.supportsCapability("gpu.utilization"));
    QVERIFY(!desc.supportsCapability("gpu.vram"));
    QVERIFY(desc.mutatingCapabilities().isEmpty());

    QTest::qWait(30);
    QVERIFY(fixture.write(xeIdle, "1010"));
    QVERIFY(fixture.write(intelEnergy, "2000000"));
    gpu.refresh();
    const auto active = gpu.monitoringMetrics("pci:0000:04:00.0")
                            .value("graphicsActivePercent")
                            .toDouble();
    QVERIFY(active > 0 && active < 100);
    QVERIFY(gpu.monitoringMetrics("pci:0000:03:00.0")
                .value("powerDrawW")
                .toDouble() > 0);

    // NVIDIA loss and invalid AMD readings are isolated.
    QVERIFY(fixture.write(xeIdle, "100"));
    QVERIFY(fixture.write(intelEnergy, "1000"));
    QVERIFY(fixture.write("smi.down", "1"));
    QVERIFY(fixture.write("0000:02:00.0/gpu_busy_percent", "125"));
    gpu.refresh();
    QVERIFY(!gpu.thermalSample().isValid());
    QVERIFY(!gpu.monitoringMetrics(nvidiaId)
                 .value("meta")
                 .toMap()
                 .value("valid")
                 .toBool());
    QCOMPARE(gpu.monitoringMetrics("pci:0000:01:00.0")
                 .value("providerStatus")
                 .toString(),
             "degraded");
    const auto nextAmd = gpu.monitoringMetrics(amdId);
    QVERIFY(!nextAmd.contains("utilizationPercent"));
    QCOMPARE(metricEvidence(nextAmd, "gpu.utilization")
                 .value("measurementState")
                 .toString(),
             "invalid");
    QCOMPARE(nextAmd.value("temperatureC").toDouble(), 48.5);
    QVERIFY(!gpu.monitoringMetrics("pci:0000:04:00.0")
                 .contains("graphicsActivePercent"));
    QVERIFY(!gpu.monitoringMetrics("pci:0000:03:00.0").contains("powerDrawW"));
    QVERIFY(nextAmd.value("meta").toMap().value("generation").toULongLong() >
            desc.measurementGeneration);

    // DRM renumbering preserves identity and restored NVIDIA is still pinned by
    // UUID.
    QVERIFY(QDir(fixture.root.path()).rename("drm/card5", "drm/card11"));
    QVERIFY(QFile::remove(fixture.root.filePath("smi.down")));
    gpu.refresh();
    QCOMPARE(gpu.monitoringDevices().size(), 5);
    QCOMPARE(gpu.thermalSample().deviceId, nvidiaId);
    QCOMPARE(gpu.monitoringMetrics(amdId).value("temperatureC").toDouble(),
             48.5);
    QCOMPARE(
        gpu.monitoringMetrics(nvidiaId).value("utilizationPercent").toInt(),
        13);
    QVERIFY(executable("smi", smi + "printf '%s\\n' 'malformed GPU row'\n"));
    gpu.refresh();
    QCOMPARE(
        gpu.monitoringMetrics(nvidiaId).value("utilizationPercent").toInt(),
        13);
    QVERIFY(!gpu.thermalSample().isValid());
    QFile probeCalls(fixture.root.filePath("lspci.calls"));
    QVERIFY(probeCalls.open(QIODevice::ReadOnly));
    QCOMPARE(probeCalls.readAll(), QByteArray("x"));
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

  void hybridAndMultiGpuTopologiesAndCompatibility() {
    auto executable = [](Fixture &f, const QString &name,
                         const QByteArray &script) {
      if (!f.write(name, script))
        return false;
      QFile file(f.root.filePath(name));
      return file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
    };

    // 1. Intel iGPU + NVIDIA dGPU hybrid on Wayland
    {
      Fixture fixture;
      fixture.use("RO_CONTROL_DRM_ROOT", "drm");
      fixture.use("RO_CONTROL_COMMAND_LSPCI", "lspci");
      fixture.use("RO_CONTROL_COMMAND_NVIDIA_SMI", "smi");
      qputenv("XDG_SESSION_TYPE", "wayland");
      qputenv("RO_CONTROL_SECURE_BOOT_STATE", "enabled");
      RoControl::HardwareProbe::invalidateAllCaches();

      QVERIFY(executable(fixture, "lspci",
                         "#!/bin/sh\n"
                         "printf '%s\\n' "
                         "'00:02.0 \"VGA compatible controller\" \"Intel "
                         "Corporation\" \"Iris Xe Graphics\"' "
                         "'01:00.0 \"3D controller\" \"NVIDIA Corporation\" "
                         "\"AD107 [GeForce RTX 4060]\"'\n"));
      QVERIFY(executable(
          fixture, "smi",
          "#!/bin/sh\n"
          "printf '%s\\n' '0, NVIDIA GeForce RTX 4060, "
          "GPU-11111111-0000-0000-0000-000000000001, 00000000:01:00.0, "
          "44, 10, 512, 8192, 0, 12.0, 115.0, 1500, 6000, 4, 4, 8, 8, 87'\n"));

      const auto addCard = [&](int num, const QString &path,
                               const QByteArray &vendor, const QString &driver,
                               const QByteArray &bootVga,
                               const QByteArray &rtStatus) {
        return fixture.write(path + "/vendor", vendor) &&
               fixture.write(path + "/device", "0x1234") &&
               fixture.write(path + "/boot_vga", bootVga) &&
               fixture.write(path + "/power/runtime_status", rtStatus) &&
               fixture.write(path + "/power/control", "auto") &&
               fixture.write("drivers/" + driver + "/module/version", "1") &&
               QDir().mkpath(fixture.root.filePath(
                   QStringLiteral("drm/card%1").arg(num))) &&
               QFile::link(fixture.root.filePath(path),
                           fixture.root.filePath(
                               QStringLiteral("drm/card%1/device").arg(num))) &&
               QFile::link(fixture.root.filePath("drivers/" + driver),
                           fixture.root.filePath(path + "/driver"));
      };

      QVERIFY(addCard(0, "0000:00:02.0", "0x8086", "i915", "1", "active"));
      QVERIFY(addCard(1, "0000:01:00.0", "0x10de", "nvidia", "0", "active"));
      QVERIFY(fixture.write("drm/card0/gt_act_freq_mhz", "600"));

      GpuMonitor gpu;
      gpu.stop();
      gpu.refresh();

      const auto hybrid =
          RoControl::ProviderRegistry::analyzeHybridGraphics(&gpu);
      QVERIFY(hybrid.isHybrid);
      QCOMPARE(hybrid.topology, QStringLiteral("hybrid_igpu_dgpu"));
      QCOMPARE(hybrid.integratedCount, 1);
      QCOMPARE(hybrid.discreteCount, 1);
      QCOMPARE(hybrid.sessionType, QStringLiteral("wayland"));
      QCOMPARE(hybrid.bootGpuHardwareId, QStringLiteral("pci:0000:00:02.0"));
      // boot_vga must NEVER be assumed to be active desktop render GPU, and
      // MUX switch must NEVER be inferred from GPU presence alone.
      QCOMPARE(hybrid.activeRenderGpu, QStringLiteral("unknown"));
      QCOMPARE(hybrid.muxSwitchState, QStringLiteral("unknown"));
      QCOMPARE(hybrid.renderOffloadStatus, QStringLiteral("supported"));
      QVERIFY(!hybrid.operatingOptions.isEmpty());
      for (const auto &opt : hybrid.operatingOptions) {
        QVERIFY(!opt.switchable);
      }

      const auto compat =
          RoControl::ProviderRegistry::evaluateHardwareCompatibility(&gpu);
      const auto compatJson = compat.toJson();
      QVERIFY(!compatJson.contains(QStringLiteral("score")));
      QVERIFY(!compatJson.contains(QStringLiteral("percentage")));
      QCOMPARE(compat.secureBootState, QStringLiteral("enabled"));
      QCOMPARE(compat.overallStatus, QStringLiteral("limited"));
      QVERIFY(compatJson.value(QStringLiteral("roKernel")).isObject());

      // Sentinel capabilities snapshot: multi-GPU inventory, no brand-inferred
      // AI runtime fields.
      const auto snap =
          RoControl::ProviderRegistry::buildCapabilitiesSnapshot(&gpu);
      const auto gpusArr = snap.value(QStringLiteral("gpus")).toArray();
      QCOMPARE(gpusArr.size(), 2);
      QVERIFY(snap.contains(QStringLiteral("hybridGraphics")));
      QVERIFY(snap.contains(QStringLiteral("compatibility")));
      for (const auto &item : gpusArr) {
        const auto obj = item.toObject();
        QVERIFY(!obj.value(QStringLiteral("hardwareId")).toString().isEmpty());
        QVERIFY(!obj.contains(QStringLiteral("cudaSupported")));
        QVERIFY(!obj.contains(QStringLiteral("rocmSupported")));
      }
      qunsetenv("RO_CONTROL_SECURE_BOOT_STATE");
      qunsetenv("XDG_SESSION_TYPE");
    }

    // 2. AMD iGPU + AMD dGPU hybrid on X11
    {
      Fixture fixture;
      fixture.use("RO_CONTROL_DRM_ROOT", "drm");
      fixture.use("RO_CONTROL_COMMAND_LSPCI", "lspci");
      fixture.use("RO_CONTROL_COMMAND_NVIDIA_SMI", "missing-smi");
      qputenv("XDG_SESSION_TYPE", "x11");
      RoControl::HardwareProbe::invalidateAllCaches();

      QVERIFY(executable(fixture, "lspci",
                         "#!/bin/sh\n"
                         "printf '%s\\n' "
                         "'06:00.0 \"VGA compatible controller\" \"AMD\" "
                         "\"Phoenix [Radeon Graphics]\"' "
                         "'03:00.0 \"VGA compatible controller\" \"AMD\" "
                         "\"Navi 32 [Radeon RX 7800 XT]\"'\n"));
      for (const auto &spec : QList<QPair<int, QString>>{{0, "0000:06:00.0"},
                                                         {1, "0000:03:00.0"}}) {
        QVERIFY(fixture.write(spec.second + "/vendor", "0x1002"));
        QVERIFY(fixture.write(spec.second + "/device", "0x747e"));
        QVERIFY(fixture.write(spec.second + "/power/runtime_status", "active"));
        QVERIFY(fixture.write("drivers/amdgpu/module/version", "1"));
        QVERIFY(QDir().mkpath(fixture.root.filePath(
            QStringLiteral("drm/card%1").arg(spec.first))));
        QVERIFY(QFile::link(
            fixture.root.filePath(spec.second),
            fixture.root.filePath(
                QStringLiteral("drm/card%1/device").arg(spec.first))));
        QVERIFY(QFile::link(fixture.root.filePath("drivers/amdgpu"),
                            fixture.root.filePath(spec.second + "/driver")));
      }
      QVERIFY(fixture.write("0000:03:00.0/gpu_busy_percent", "25"));

      GpuMonitor gpu;
      gpu.stop();
      gpu.refresh();
      const auto hybrid =
          RoControl::ProviderRegistry::analyzeHybridGraphics(&gpu);
      QVERIFY(hybrid.isHybrid);
      QCOMPARE(hybrid.topology, QStringLiteral("hybrid_igpu_dgpu"));
      QCOMPARE(hybrid.integratedCount, 1);
      QCOMPARE(hybrid.discreteCount, 1);
      QCOMPARE(hybrid.sessionType, QStringLiteral("x11"));
      QCOMPARE(hybrid.renderOffloadStatus, QStringLiteral("supported"));
      qunsetenv("XDG_SESSION_TYPE");
    }

    // 3. Virtual GPU (non-PCI DRM vkms / virtio-gpu)
    {
      Fixture fixture;
      fixture.use("RO_CONTROL_DRM_ROOT", "drm");
      fixture.use("RO_CONTROL_COMMAND_LSPCI", "lspci");
      fixture.use("RO_CONTROL_COMMAND_NVIDIA_SMI", "missing-smi");
      RoControl::HardwareProbe::invalidateAllCaches();

      QVERIFY(executable(fixture, "lspci", "#!/bin/sh\nexit 0\n"));
      QVERIFY(
          fixture.write("platform/vkms/power/runtime_status", "unsupported"));
      QVERIFY(fixture.write("drivers/vkms/module/version", "1"));
      QVERIFY(QDir().mkpath(fixture.root.filePath("drm/card0")));
      QVERIFY(QFile::link(fixture.root.filePath("platform/vkms"),
                          fixture.root.filePath("drm/card0/device")));
      QVERIFY(QFile::link(fixture.root.filePath("drivers/vkms"),
                          fixture.root.filePath("platform/vkms/driver")));

      GpuMonitor gpu;
      gpu.stop();
      gpu.refresh();
      const auto hybrid =
          RoControl::ProviderRegistry::analyzeHybridGraphics(&gpu);
      QVERIFY(!hybrid.isHybrid);
      QCOMPARE(hybrid.topology, QStringLiteral("single_virtual"));
      QCOMPARE(hybrid.virtualCount, 1);
      QCOMPARE(hybrid.renderOffloadStatus, QStringLiteral("unsupported"));
    }
  }

  void suspendedGpuAndLifecycleIsolation() {
    auto executable = [](Fixture &f, const QString &name,
                         const QByteArray &script) {
      if (!f.write(name, script))
        return false;
      QFile file(f.root.filePath(name));
      return file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
    };

    Fixture fixture;
    fixture.use("RO_CONTROL_DRM_ROOT", "drm");
    fixture.use("RO_CONTROL_COMMAND_LSPCI", "lspci");
    fixture.use("RO_CONTROL_COMMAND_NVIDIA_SMI", "smi");
    RoControl::HardwareProbe::invalidateAllCaches();

    QVERIFY(executable(
        fixture, "lspci",
        "#!/bin/sh\n"
        "printf '%s\\n' "
        "'00:02.0 \"VGA compatible controller\" \"Intel Corporation\" \"UHD "
        "Graphics\"' "
        "'01:00.0 \"3D controller\" \"AMD\" \"Navi 23 [Radeon RX 6600M]\"' "
        "'02:00.0 \"3D controller\" \"NVIDIA Corporation\" \"GA106 [GeForce "
        "RTX 3060]\"'\n"));
    const QByteArray smiScript =
        "#!/bin/sh\n"
        "[ -f \"" +
        fixture.root.filePath("smi.down").toUtf8() +
        "\" ] && exit 1\n"
        "printf '%s\\n' '0, NVIDIA GeForce RTX 3060, "
        "GPU-22222222-0000-0000-0000-000000000002, 00000000:02:00.0, "
        "58, 42, 1024, 12288, 30, 85.0, 170.0, 1750, 7500, 4, 4, 16, 16, 83'\n";
    QVERIFY(executable(fixture, "smi", smiScript));

    const auto addCard = [&](int num, const QString &path,
                             const QByteArray &vendor, const QString &driver,
                             const QByteArray &rtStatus) {
      return fixture.write(path + "/vendor", vendor) &&
             fixture.write(path + "/device", "0x2484") &&
             fixture.write(path + "/power/runtime_status", rtStatus) &&
             fixture.write(path + "/power/control", "auto") &&
             fixture.write("drivers/" + driver + "/module/version", "1") &&
             QDir().mkpath(fixture.root.filePath(
                 QStringLiteral("drm/card%1").arg(num))) &&
             QFile::link(fixture.root.filePath(path),
                         fixture.root.filePath(
                             QStringLiteral("drm/card%1/device").arg(num))) &&
             QFile::link(fixture.root.filePath("drivers/" + driver),
                         fixture.root.filePath(path + "/driver"));
    };

    QVERIFY(addCard(0, "0000:00:02.0", "0x8086", "i915", "active"));
    QVERIFY(addCard(1, "0000:01:00.0", "0x1002", "amdgpu", "suspended"));
    QVERIFY(addCard(2, "0000:02:00.0", "0x10de", "nvidia", "active"));
    // Even if sensor files exist on the suspended AMD dGPU, they must NOT be
    // read while runtime_status == suspended!
    QVERIFY(fixture.write("0000:01:00.0/hwmon/hwmon0/temp1_input", "47000"));
    QVERIFY(fixture.write("0000:01:00.0/gpu_busy_percent", "15"));
    QVERIFY(fixture.write("drm/card0/gt_act_freq_mhz", "750"));

    const QString nvidiaId = "GPU-22222222-0000-0000-0000-000000000002";
    const QString amdId = "pci:0000:01:00.0";

    GpuMonitor gpu;
    gpu.stop();
    gpu.refresh();

    // Suspended AMD GPU must NOT have live metrics read or fake zeros.
    const auto suspendedAmd = gpu.monitoringMetrics(amdId);
    QCOMPARE(suspendedAmd.value("runtimePowerStatus").toString(),
             QStringLiteral("suspended"));
    QCOMPARE(suspendedAmd.value("meta").toMap().value("status").toString(),
             QStringLiteral("suspended"));
    QVERIFY(!suspendedAmd.value("meta").toMap().value("valid").toBool());
    QVERIFY(!suspendedAmd.contains("temperatureC"));
    QVERIFY(!suspendedAmd.contains("utilizationPercent"));

    // Control target is NVIDIA GPU.
    QCOMPARE(gpu.thermalSample().deviceId, nvidiaId);
    QVERIFY(gpu.thermalSample().isValid());

    // Losing NVIDIA control target must NOT reassign control target to AMD or
    // Intel!
    QVERIFY(fixture.write("smi.down", "1"));
    gpu.refresh();
    QVERIFY(!gpu.thermalSample().isValid());
    QCOMPARE(gpu.thermalSample().deviceId, nvidiaId);

    // Resume from suspend invalidates stale samples and bumps generation.
    QVERIFY(QFile::remove(fixture.root.filePath("smi.down")));
    const auto prevGen =
        gpu.metrics().value("meta").toMap().value("generation").toULongLong();
    gpu.handleSystemResume();
    QVERIFY(!gpu.thermalSample().isValid());
    QVERIFY(!gpu.available());
    QVERIFY(
        gpu.metrics().value("meta").toMap().value("generation").toULongLong() >
        prevGen);

    // Recovery after resume restores NVIDIA control target by UUID.
    gpu.refresh();
    QVERIFY(gpu.thermalSample().isValid());
    QCOMPARE(gpu.thermalSample().deviceId, nvidiaId);
  }
};

QTEST_GUILESS_MAIN(TestAdvancedMetrics)
#include "test_advanced_metrics.moc"
