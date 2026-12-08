#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QtTest>

#include "backend/monitor/cpumonitor.h"
#include "backend/monitor/diskmonitor.h"
#include "backend/monitor/gpumonitor.h"
#include "backend/monitor/networkmonitor.h"
#include "backend/monitor/processmonitor.h"
#include "backend/monitor/rammonitor.h"
#include "backend/monitor/telemetrycontract.h"
#include "backend/nvidia/detector.h"
#include "backend/system/dbusservice.h"

class TestPerformance : public QObject {
  Q_OBJECT

private slots:
  void testNvidiaDetectorCachesLspciCalls() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString countFile = tmp.filePath(QStringLiteral("lspci.count"));
    const QString mockLspci = tmp.filePath(QStringLiteral("mock-lspci.sh"));
    {
      QFile f(mockLspci);
      QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
      f.write("#!/bin/sh\n");
      f.write("echo 1 >> '");
      f.write(countFile.toUtf8());
      f.write("'\n");
      f.write(
          "echo '01:00.0 \"VGA compatible controller\" \"NVIDIA Corporation\" "
          "\"GA104 [GeForce RTX 3070]\"'\n");
      f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                       QFileDevice::ExeOwner);
    }

    qputenv("RO_CONTROL_COMMAND_LSPCI", mockLspci.toUtf8());
    qputenv("RO_CONTROL_COMMAND_NVIDIA_SMI",
            QByteArrayLiteral("/definitely/missing/nvidia-smi"));

    NvidiaDetector detector;
    const auto first = detector.detect();
    const auto second = detector.detect();

    qunsetenv("RO_CONTROL_COMMAND_LSPCI");
    qunsetenv("RO_CONTROL_COMMAND_NVIDIA_SMI");

    QVERIFY(!first.displayAdapterName.isEmpty());
    QCOMPARE(first.displayAdapterName, second.displayAdapterName);

    QFile cf(countFile);
    QVERIFY(cf.open(QIODevice::ReadOnly));
    const int calls = QString::fromUtf8(cf.readAll())
                          .split(QLatin1Char('\n'), Qt::SkipEmptyParts)
                          .size();
    QCOMPARE(calls, 1);
  }

  void testEventLoopLatencyDuringAsyncProcessRefresh() {
    ProcessMonitor proc;
    proc.stop();
    CpuMonitor cpu;
    cpu.stop();

    QElapsedTimer tickTimer;
    tickTimer.start();
    qint64 maxJitterMs = 0;
    int ticks = 0;

    QTimer heartbeat;
    heartbeat.setTimerType(Qt::PreciseTimer);
    heartbeat.setInterval(20);
    connect(&heartbeat, &QTimer::timeout, this, [&]() {
      const qint64 elapsed = tickTimer.restart();
      const qint64 jitter = qMax<qint64>(0, elapsed - 20);
      if (ticks > 0 && jitter > maxJitterMs) {
        maxJitterMs = jitter;
      }
      ++ticks;
    });

    QSignalSpy procSpy(&proc, &ProcessMonitor::processesChanged);
    heartbeat.start();
    proc.refreshAsync();
    cpu.refresh();
    QTRY_VERIFY_WITH_TIMEOUT(procSpy.count() >= 1 && ticks >= 10, 3000);
    heartbeat.stop();

    qInfo("Event loop max jitter during async ProcessMonitor + CpuMonitor: "
          "%lld ms (%d ticks)",
          static_cast<long long>(maxJitterMs), ticks);
    QVERIFY2(
        maxJitterMs < 250,
        qPrintable(
            QStringLiteral("Event loop stalled for %1 ms").arg(maxJitterMs)));
  }

  void testOnDemandDaemonTelemetryAndContractMetadata() {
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

    QObject host;
    RoControlDBusAdaptor adaptor(&host, &cpu, &gpu, &ram, &disk, &net, nullptr,
                                 nullptr, nullptr, nullptr);

    const QString jsonStr = adaptor.GetTelemetry();
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    QVERIFY(doc.isObject());
    const QJsonObject root = doc.object();

    QCOMPARE(root.value(QStringLiteral("schemaVersion")).toInt(),
             RoControl::kTelemetrySchemaVersion);
    QCOMPARE(root.value(QStringLiteral("scope")).toString(),
             QStringLiteral("general"));
    QVERIFY(root.value(QStringLiteral("capturedAtUtcMs")).toInteger() > 0);
    QVERIFY(!root.contains(QStringLiteral("processes")));
    QVERIFY(!root.contains(QStringLiteral("allProcesses")));

    // On-demand refresh populated RAM telemetry while keeping timer stopped.
    QVERIFY(!ram.running());
    const QJsonObject ramObj = root.value(QStringLiteral("ram")).toObject();
    QVERIFY(ramObj.contains(QStringLiteral("available")));
    QVERIFY(ramObj.contains(QStringLiteral("totalMiB")));

    const QJsonObject cpuObj = root.value(QStringLiteral("cpu")).toObject();
    QVERIFY(cpuObj.contains(QStringLiteral("temperatureValid")));
  }

  void testCachedProjectionsForDiskAndNetwork() {
    DiskMonitor disk;
    disk.stop();
    disk.refresh();
    const QVariantList d1 = disk.diskStats();
    const QVariantList d2 = disk.diskStats();
    QCOMPARE(d1, d2);

    NetworkMonitor net;
    net.stop();
    net.refresh();
    const QVariantList n1 = net.interfaces();
    const QVariantList n2 = net.interfaces();
    QCOMPARE(n1, n2);
  }

  void testTimeoutBudgetOrdering() {
    // Non-interactive reads: ServiceAuth < PolkitCall < ClientRead
    QVERIFY(RoControl::kNonInteractiveAuthTimeoutMs <
            RoControl::kPolkitNonInteractiveTimeoutMs);
    QVERIFY(RoControl::kPolkitNonInteractiveTimeoutMs <
            RoControl::kClientReadTimeoutMs);

    // Interactive mutations: ServiceAuth < PolkitCall < ClientInteractive
    QVERIFY(RoControl::kInteractiveAuthTimeoutMs <
            RoControl::kPolkitInteractiveTimeoutMs);
    QVERIFY(RoControl::kPolkitInteractiveTimeoutMs <
            RoControl::kClientInteractiveTimeoutMs);
  }
};

QTEST_MAIN(TestPerformance)
#include "test_performance.moc"
