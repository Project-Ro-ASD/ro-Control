#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include "backend/fan/fancontroller.h"
#include "backend/monitor/cpumonitor.h"
#include "backend/monitor/diskmonitor.h"
#include "backend/monitor/gpumonitor.h"
#include "backend/monitor/networkmonitor.h"
#include "backend/monitor/rammonitor.h"
#include "backend/monitor/telemetrycontract.h"
#include "backend/nvidia/detector.h"
#include "backend/power/powercontroller.h"
#include "backend/system/controlclient.h"
#include "backend/system/hardwareprobe.h"
#include "backend/system/providercontract.h"
#include "backend/system/systeminfoprovider.h"
#include "backend/system/telemetryserializer.h"

namespace {

int readCounterFile(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return 0;
  }
  return QString::fromUtf8(f.readAll())
      .split(QLatin1Char('\n'), Qt::SkipEmptyParts)
      .size();
}

} // namespace

class FixtureControl1 : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.ProjectRoASD.rocontrol.Control1")

public slots:
  QString GetFanCapabilities(const QString &) { return {}; }
  QString GetFanStatus(const QString &) { return {}; }
  QString GetPowerStatus(const QString &) { return {}; }
};

class FixtureIncompatibleControl1 : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.ProjectRoASD.rocontrol.Control1")

public slots:
  QString GetFanCapabilities(const QString &) { return {}; }
  QString GetFanStatus(const QString &) { return {}; }
  int GetPowerStatus(const QString &) { return 0; }
};

class TestArchitecture : public QObject {
  Q_OBJECT

private slots:
  void testSharedHardwareProbeDeduplicatesLspciAndInvalidates() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString countFile = tmp.filePath(QStringLiteral("lspci.count"));
    const QString mockLspci = tmp.filePath(QStringLiteral("mock-lspci.sh"));
    {
      QFile f(mockLspci);
      QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
      f.write("#!/bin/sh\n");
      f.write(QStringLiteral("echo 1 >> \"%1\"\n").arg(countFile).toUtf8());
      f.write(
          "echo '01:00.0 \"VGA compatible controller\" \"NVIDIA Corporation\" "
          "\"AD104 [GeForce RTX 4070]\" -ra1'\n");
      f.write(
          "echo '00:02.0 \"VGA compatible controller\" \"Intel Corporation\" "
          "\"UHD Graphics 770\" -r0c'\n");
      f.close();
      QVERIFY(QFile::setPermissions(mockLspci, QFileDevice::ReadOwner |
                                                   QFileDevice::WriteOwner |
                                                   QFileDevice::ExeOwner));
    }

    const QByteArray prevLspci = qgetenv("RO_CONTROL_COMMAND_LSPCI");
    const QByteArray prevSmi = qgetenv("RO_CONTROL_COMMAND_NVIDIA_SMI");
    const auto restoreEnv = qScopeGuard([&] {
      if (prevLspci.isEmpty()) {
        qunsetenv("RO_CONTROL_COMMAND_LSPCI");
      } else {
        qputenv("RO_CONTROL_COMMAND_LSPCI", prevLspci);
      }
      if (prevSmi.isEmpty()) {
        qunsetenv("RO_CONTROL_COMMAND_NVIDIA_SMI");
      } else {
        qputenv("RO_CONTROL_COMMAND_NVIDIA_SMI", prevSmi);
      }
      RoControl::HardwareProbe::invalidateAllCaches();
    });

    qputenv("RO_CONTROL_COMMAND_LSPCI", mockLspci.toUtf8());
    qputenv("RO_CONTROL_COMMAND_NVIDIA_SMI",
            QByteArrayLiteral("/nonexistent/nvidia-smi"));
    RoControl::HardwareProbe::invalidateAllCaches();

    // Shared cache across NvidiaDetector, HardwareProbe, and SystemInfoProvider
    NvidiaDetector detector;
    const auto det = detector.detect();
    QVERIFY(det.found);

    const auto gpus = RoControl::HardwareProbe::queryGpuIdentities();
    QCOMPARE(gpus.size(), 2);
    QCOMPARE(gpus.at(0).vendor, QStringLiteral("NVIDIA"));
    QCOMPARE(gpus.at(0).hardwareId, QStringLiteral("pci:0000:01:00.0"));
    QVERIFY(!gpus.at(0).integrated);
    QCOMPARE(gpus.at(1).vendor, QStringLiteral("Intel"));
    QCOMPARE(gpus.at(1).hardwareId, QStringLiteral("pci:0000:00:02.0"));
    QVERIFY(gpus.at(1).integrated);

    SystemInfoProvider sysInfo;
    QVERIFY(sysInfo.integratedGpuName().contains(QStringLiteral("Intel"),
                                                 Qt::CaseInsensitive));

    // All three consumers must have shared a single lspci execution!
    QCOMPARE(readCounterFile(countFile), 1);

    // Explicit invalidation must bump generation and re-run lspci.
    const quint64 genBefore =
        RoControl::HardwareProbe::hardwareCacheGeneration();
    RoControl::HardwareProbe::invalidateHardwareCaches();
    QVERIFY(RoControl::HardwareProbe::hardwareCacheGeneration() > genBefore);

    const auto gpusAfter = RoControl::HardwareProbe::queryGpuIdentities();
    QCOMPARE(gpusAfter.size(), 2);
    QCOMPARE(readCounterFile(countFile), 2);
  }

  void testSharedRpmCacheAndDriverInvalidation() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString countFile = tmp.filePath(QStringLiteral("rpm.count"));
    const QString mockRpm = tmp.filePath(QStringLiteral("mock-rpm.sh"));
    {
      QFile f(mockRpm);
      QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
      f.write("#!/bin/sh\n");
      f.write(QStringLiteral("echo 1 >> \"%1\"\n").arg(countFile).toUtf8());
      f.write("echo 'akmod-nvidia|3:570.124.04-1.fc44'\n");
      f.close();
      QVERIFY(QFile::setPermissions(mockRpm, QFileDevice::ReadOwner |
                                                 QFileDevice::WriteOwner |
                                                 QFileDevice::ExeOwner));
    }

    const QByteArray prevRpm = qgetenv("RO_CONTROL_COMMAND_RPM");
    const auto restoreEnv = qScopeGuard([&] {
      if (prevRpm.isEmpty()) {
        qunsetenv("RO_CONTROL_COMMAND_RPM");
      } else {
        qputenv("RO_CONTROL_COMMAND_RPM", prevRpm);
      }
      RoControl::HardwareProbe::invalidateAllCaches();
    });

    qputenv("RO_CONTROL_COMMAND_RPM", mockRpm.toUtf8());
    RoControl::HardwareProbe::invalidateDriverCaches();

    const QStringList pkgs = {QStringLiteral("akmod-nvidia"),
                              QStringLiteral("akmod-nvidia-open")};
    const auto s1 = RoControl::HardwareProbe::queryRpmPackages(pkgs);
    const auto s2 = RoControl::HardwareProbe::queryRpmPackages(pkgs);
    QVERIFY(s1.rpmAvailable);
    QVERIFY(s1.installedPackages.contains(QStringLiteral("akmod-nvidia")));
    QCOMPARE(s1.installedPackages, s2.installedPackages);
    QCOMPARE(readCounterFile(countFile), 1);

    const quint64 genBefore = RoControl::HardwareProbe::driverCacheGeneration();
    RoControl::HardwareProbe::invalidateDriverCaches();
    QVERIFY(RoControl::HardwareProbe::driverCacheGeneration() > genBefore);

    const auto s3 = RoControl::HardwareProbe::queryRpmPackages(pkgs);
    QVERIFY(s3.installedPackages.contains(QStringLiteral("akmod-nvidia")));
    QCOMPARE(readCounterFile(countFile), 2);
  }

  void testPlatformAndDmiProbeContracts() {
    const auto platform = RoControl::HardwareProbe::queryPlatformInfo();
    QVERIFY(!platform.architecture.isEmpty());
    QVERIFY(!platform.kernelRelease.isEmpty());

    const QJsonObject platformJson = platform.toJson();
    QVERIFY(platformJson.contains(QStringLiteral("architecture")));
    QVERIFY(platformJson.contains(QStringLiteral("kernelRelease")));
    QVERIFY(platformJson.contains(QStringLiteral("isRoKernel")));

    const QJsonObject capsJson =
        RoControl::HardwareProbe::queryCapabilities().toJson();
    QVERIFY(capsJson.contains(QStringLiteral("gpuCount")));
    QVERIFY(capsJson.contains(QStringLiteral("supportsRoAsdNvidiaDriverFlow")));
  }

  void testProviderDescriptorsAndCapabilitySeparation() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    FanController fan;
    PowerController power;
    cpu.stop();
    gpu.stop();
    fan.stop();

    const auto fanDesc = RoControl::ProviderRegistry::describeFanProvider(&fan);
    QCOMPARE(fanDesc.domain, RoControl::ProviderDomain::FanControl);
    QVERIFY(!fanDesc.hardwareId.isEmpty());
    QVERIFY(fanDesc.measuredAtUtcMs > 0);

    // Verify strict read-only vs mutating capability separation.
    const auto readCaps = fanDesc.readOnlyCapabilities();
    const auto writeCaps = fanDesc.mutatingCapabilities();
    QVERIFY(!readCaps.isEmpty());
    QVERIFY(!writeCaps.isEmpty());
    for (const auto &cap : readCaps) {
      QCOMPARE(cap.access, RoControl::CapabilityAccess::ReadOnly);
    }
    for (const auto &cap : writeCaps) {
      QCOMPARE(cap.access, RoControl::CapabilityAccess::Mutating);
      if (!cap.supported) {
        QVERIFY(!cap.unsupportedReason.isEmpty());
      }
    }

    const QJsonObject snapshot =
        RoControl::ProviderRegistry::buildCapabilitiesSnapshot(&gpu, &cpu, &fan,
                                                               &power);
    QCOMPARE(snapshot.value(QStringLiteral("schemaVersion")).toInt(),
             RoControl::kTelemetrySchemaVersion);
    QCOMPARE(snapshot.value(QStringLiteral("scope")).toString(),
             QStringLiteral("general"));
    QVERIFY(snapshot.value(QStringLiteral("platform")).isObject());
    QVERIFY(snapshot.value(QStringLiteral("hardware")).isObject());
    const QJsonArray providers =
        snapshot.value(QStringLiteral("providers")).toArray();
    QVERIFY(providers.size() >= 4);
    QStringList domains;
    for (const QJsonValue &entry : providers) {
      domains.append(
          entry.toObject().value(QStringLiteral("domain")).toString());
    }
    QVERIFY(domains.contains(QStringLiteral("gpu_telemetry")));
    QVERIFY(domains.contains(QStringLiteral("cpu_telemetry")));
    QVERIFY(domains.contains(QStringLiteral("fan_control")));
    QVERIFY(domains.contains(QStringLiteral("power_control")));
  }

  void testTelemetrySerializerMatchesContract() {
    CpuMonitor cpu;
    GpuMonitor gpu;
    RamMonitor ram;
    DiskMonitor disk;
    NetworkMonitor net;
    cpu.stop();
    gpu.stop();
    ram.stop();
    disk.stop();
    net.stop();
    ram.refresh();

    const QJsonObject full =
        RoControl::TelemetrySerializer::buildFullTelemetryObject(
            {&cpu, &gpu, &ram, &disk, &net, nullptr, nullptr, nullptr});
    QCOMPARE(full.value(QStringLiteral("schemaVersion")).toInt(),
             RoControl::kTelemetrySchemaVersion);
    QCOMPARE(full.value(QStringLiteral("scope")).toString(),
             QStringLiteral("general"));
    QVERIFY(full.value(QStringLiteral("capturedAtUtcMs")).toInteger() > 0);
    QVERIFY(full.contains(QStringLiteral("cpu")));
    QVERIFY(full.contains(QStringLiteral("gpu")));
    QVERIFY(full.contains(QStringLiteral("ram")));
    QVERIFY(!full.contains(QStringLiteral("processes")));

    const QJsonObject thermal =
        RoControl::TelemetrySerializer::buildThermalStatusObject(
            {&cpu, &gpu, &ram, &disk, &net, nullptr, nullptr, nullptr});
    QVERIFY(thermal.contains(QStringLiteral("gpuTemperatureC")));
    QVERIFY(thermal.contains(QStringLiteral("gpuTemperatureValid")));
  }

  void testControlConnectionProbesOwnerAndRecovers() {
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
      QSKIP("Requires an isolated session bus");
    const QByteArray previous = qgetenv("RO_CONTROL_DBUS_SERVICE");
    const auto restoreEnv = qScopeGuard([&] {
      if (previous.isNull())
        qunsetenv("RO_CONTROL_DBUS_SERVICE");
      else
        qputenv("RO_CONTROL_DBUS_SERVICE", previous);
    });
    const auto name =
        QStringLiteral("io.github.ProjectRoASD.ControlConnectionFixture");
    const auto path = QString::fromLatin1(RoControl::kDBusObjectPath);
    qputenv("RO_CONTROL_DBUS_SERVICE", name.toUtf8());
    const auto unregister = qScopeGuard([&] {
      bus.unregisterService(name);
      bus.unregisterObject(path);
    });

    RoControl::ControlClient client(nullptr, false, true);
    client.probeConnection();
    QCOMPARE(client.connectionState(), QStringLiteral("connecting"));
    QTRY_COMPARE(client.connectionState(), QStringLiteral("unavailable"));
    QVERIFY(!client.isServiceAvailable());

    FixtureIncompatibleControl1 incompatible;
    QVERIFY(bus.registerObject(path, &incompatible,
                               QDBusConnection::ExportAllSlots));
    QVERIFY(bus.registerService(name));
    QTRY_COMPARE(client.connectionState(),
                 QStringLiteral("protocol_incompatible"));
    QVERIFY(!client.isServiceAvailable());

    QVERIFY(bus.unregisterService(name));
    QTRY_COMPARE(client.connectionState(), QStringLiteral("unavailable"));
    bus.unregisterObject(path);
    FixtureControl1 compatible;
    QVERIFY(
        bus.registerObject(path, &compatible, QDBusConnection::ExportAllSlots));
    QVERIFY(bus.registerService(name));
    QTRY_COMPARE(client.connectionState(), QStringLiteral("connected"));
    QVERIFY(client.isServiceAvailable());
    QVERIFY(bus.unregisterService(name));
    QTRY_COMPARE(client.connectionState(), QStringLiteral("disconnected"));
    QVERIFY(!client.isServiceAvailable());

    client.probeConnection();
    QCOMPARE(client.connectionState(), QStringLiteral("reconnecting"));
    for (int i = 0; i < 5; ++i)
      client.probeConnection();
    QCOMPARE(client.connectionState(), QStringLiteral("reconnecting"));
    QVERIFY(bus.registerService(name));
    QTRY_COMPARE(client.connectionState(), QStringLiteral("connected"));

    RoControl::ControlClient clientWithExistingOwner(nullptr, false, true);
    clientWithExistingOwner.probeConnection();
    QCOMPARE(clientWithExistingOwner.connectionState(),
             QStringLiteral("connecting"));
    QVERIFY(!clientWithExistingOwner.isServiceAvailable());
    QTRY_COMPARE(clientWithExistingOwner.connectionState(),
                 QStringLiteral("connected"));
  }

  void testControlClientAsyncReadsNonBlockingAndContextSafe() {
    const QByteArray prevService = qgetenv("RO_CONTROL_DBUS_SERVICE");
    const auto restoreEnv = qScopeGuard([&] {
      if (prevService.isEmpty()) {
        qunsetenv("RO_CONTROL_DBUS_SERVICE");
      } else {
        qputenv("RO_CONTROL_DBUS_SERVICE", prevService);
      }
    });

    qputenv("RO_CONTROL_DBUS_SERVICE",
            QByteArrayLiteral(
                "io.github.ProjectRoASD.rocontrol.NonExistentArchTest"));
    RoControl::ControlClient client(nullptr, false, true);

    bool fanReceived = false;
    bool capsReceived = false;
    bool powerReceived = false;
    RoControl::ControlResult fanRes;

    // Destroyed caller context must not be invoked when async reply arrives.
    bool destroyedCallerInvoked = false;
    auto *ephemeral = new QObject();
    client.getFanStatusAsync(QString(), ephemeral,
                             [&](const RoControl::ControlResult &) {
                               destroyedCallerInvoked = true;
                             });
    delete ephemeral;

    // Coalesced second request for the same key + distinct requests.
    client.getFanStatusAsync(QString(), this,
                             [&](const RoControl::ControlResult &res) {
                               fanReceived = true;
                               fanRes = res;
                             });
    client.getFanCapabilitiesAsync(
        QString(), this,
        [&](const RoControl::ControlResult &) { capsReceived = true; });
    client.getPowerStatusAsync(
        QString(), this,
        [&](const RoControl::ControlResult &) { powerReceived = true; });

    QTRY_VERIFY_WITH_TIMEOUT(fanReceived && capsReceived && powerReceived,
                             5000);
    QVERIFY(!destroyedCallerInvoked);
    QCOMPARE(client.inFlightReadCount(), 0);
    QCOMPARE(fanRes.code, RoControl::ControlResultCode::ServiceUnavailable);
  }
};

QTEST_MAIN(TestArchitecture)
#include "test_architecture.moc"
