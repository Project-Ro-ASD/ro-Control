#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cerrno>
#include <csignal>
#include <unistd.h>

#include "monitor/processmonitor.h"
#include "services/servicetypes.h"
#include "services/systemdprovider.h"

namespace {

class MockSignalProcessMonitor : public ProcessMonitor {
  Q_OBJECT

public:
  using ProcessMonitor::SignalDispatchOutcome;
  using ProcessMonitor::SignalDispatchResult;

  explicit MockSignalProcessMonitor(QObject *parent = nullptr)
      : ProcessMonitor(parent) {}

  void setNextDispatch(SignalDispatchResult result) { m_nextDispatch = result; }

  int dispatchCalls() const { return m_dispatchCalls; }
  int lastPid() const { return m_lastPid; }
  qint64 lastExpectedStartTimeTicks() const {
    return m_lastExpectedStartTimeTicks;
  }
  int lastSignal() const { return m_lastSignal; }

protected:
  SignalDispatchResult
  deliverSignalToVerifiedPid(int pid, qint64 expectedStartTimeTicks, int signal,
                             const QString &procRoot) override {
    Q_UNUSED(procRoot)
    ++m_dispatchCalls;
    m_lastPid = pid;
    m_lastExpectedStartTimeTicks = expectedStartTimeTicks;
    m_lastSignal = signal;
    return m_nextDispatch;
  }

private:
  SignalDispatchResult m_nextDispatch{SignalDispatchOutcome::Delivered, true,
                                      0};
  int m_dispatchCalls = 0;
  int m_lastPid = -1;
  qint64 m_lastExpectedStartTimeTicks = 0;
  int m_lastSignal = 0;
};

class MockPidSystemdProvider : public RoControl::SystemdProvider {
  Q_OBJECT

public:
  explicit MockPidSystemdProvider(QObject *parent = nullptr)
      : RoControl::SystemdProvider(false, parent) {}

  void resolveServiceByPid(quint32 pid, quint64 requestId) override {
    lastPid = pid;
    lastRequestId = requestId;
    ++lookupCount;
    pendingRequests.append({pid, requestId});
  }

  void deliver(quint64 requestId,
               const RoControl::ProcessServiceResult &result) {
    emit processServiceResolved(requestId, result);
  }

  quint32 lastPid = 0;
  quint64 lastRequestId = 0;
  int lookupCount = 0;
  QVector<QPair<quint32, quint64>> pendingRequests;
};

} // namespace

// Creates a minimal fake procfs fixture so the test is independent of the
// host OS:
//
//   <tmp>/stat              -> totals line ("cpu  ...")
//   <tmp>/123/stat          -> process 123 (comm "fixture-a", utime+stime=800,
//   start=1000) <tmp>/123/cmdline       -> "/usr/bin/fixture-a\0--flag\0"
//   <tmp>/123/io            -> read_bytes/write_bytes
//   <tmp>/456/stat          -> process 456 (comm "fixture-b", utime+stime=100,
//   start=2000) <tmp>/456/cmdline       -> "/usr/bin/fixture-b\0" <tmp>/456/io
//   -> read_bytes/write_bytes
class TestProcessMonitor : public QObject {
  Q_OBJECT

private:
  void writeFile(const QString &relativePath, const QByteArray &contents) {
    const QString fullPath = m_procDir.filePath(relativePath);
    QDir().mkpath(QFileInfo(fullPath).absolutePath());
    QFile file(fullPath);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
    file.write(contents);
    file.close();
  }

  void resetBaseFixture() {
    QDir root(m_procDir.path());
    for (const QFileInfo &fi :
         root.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot)) {
      if (fi.isDir()) {
        QDir(fi.absoluteFilePath()).removeRecursively();
      } else {
        QFile::remove(fi.absoluteFilePath());
      }
    }

    writeFile(QStringLiteral("stat"),
              QByteArray("cpu  1000 200 300 400 100 0 50 0 0 0\n"));

    writeFile(QStringLiteral("123/stat"),
              QByteArray("123 (fixture-a) S 1 123 123 0 -1 4194304 "
                         "100 0 0 0 500 300 0 0 20 0 1 0 1000 1000000 "
                         "16384 0 0\n"));
    writeFile(QStringLiteral("123/cmdline"),
              QByteArray("/usr/bin/fixture-a\0--flag\0", 25));
    writeFile(QStringLiteral("123/io"),
              QByteArray("read_bytes: 4096\nwrite_bytes: 8192\n"));

    writeFile(QStringLiteral("456/stat"),
              QByteArray("456 (fixture-b) R 123 456 456 0 -1 4194304 "
                         "50 0 0 0 60 40 0 0 20 0 2 0 2000 2000000 "
                         "4096 0 0\n"));
    writeFile(QStringLiteral("456/cmdline"),
              QByteArray("/usr/bin/fixture-b\0", 18));
    writeFile(QStringLiteral("456/io"),
              QByteArray("read_bytes: 1024\nwrite_bytes: 2048\n"));
  }

private slots:
  void initTestCase() {
    QVERIFY(m_procDir.isValid());
    resetBaseFixture();
    qputenv("RO_CONTROL_PROC_PATH", m_procDir.path().toLocal8Bit());
  }

  void init() {
    resetBaseFixture();
    qputenv("RO_CONTROL_PROC_PATH", m_procDir.path().toLocal8Bit());
  }

  void cleanupTestCase() { qunsetenv("RO_CONTROL_PROC_PATH"); }

  void testConstructionAndRefresh() {
    ProcessMonitor pm;
    pm.stop();
    pm.refresh();

    QCOMPARE(pm.running(), false);
    QVERIFY(pm.available());
    QVERIFY(!pm.allProcesses().isEmpty());
    QVERIFY(pm.processCount() >= 2);
  }

  void testLifecycleAndMinimumInterval() {
    ProcessMonitor pm;
    const int initialInterval = pm.updateInterval();
    QVERIFY(initialInterval >= 250);

    pm.stop();
    QVERIFY(!pm.running());

    pm.setUpdateInterval(200); // below minimum
    QCOMPARE(pm.updateInterval(), initialInterval);

    pm.setUpdateInterval(500);
    QCOMPARE(pm.updateInterval(), 500);

    pm.start();
    QVERIFY(pm.running());
  }

  void testTopProcessesSortedDescending() {
    ProcessMonitor pm;
    pm.stop();
    pm.refresh();
    pm.refresh(); // second sample for non-zero CPU delta

    const auto cpuTop = pm.cpuTopProcesses();
    QVERIFY(!cpuTop.isEmpty());
    for (int i = 1; i < cpuTop.size(); ++i) {
      const double prev = cpuTop.at(i - 1)
                              .toMap()
                              .value(QStringLiteral("cpuPercent"))
                              .toDouble();
      const double cur =
          cpuTop.at(i).toMap().value(QStringLiteral("cpuPercent")).toDouble();
      QVERIFY(prev >= cur);
    }

    const auto memTop = pm.memoryTopProcesses();
    QVERIFY(!memTop.isEmpty());
    for (int i = 1; i < memTop.size(); ++i) {
      const qint64 prev = memTop.at(i - 1)
                              .toMap()
                              .value(QStringLiteral("memoryBytes"))
                              .toLongLong();
      const qint64 cur = memTop.at(i)
                             .toMap()
                             .value(QStringLiteral("memoryBytes"))
                             .toLongLong();
      QVERIFY(prev >= cur);
    }
  }

  void testKillInvalidPid() {
    ProcessMonitor pm;
    QVERIFY(!pm.killProcess(0, 15));
    QVERIFY(!pm.killProcess(-1, 15));
  }

  void testReniceBoundaryValidation() {
    ProcessMonitor pm;
    QVERIFY(!pm.setProcessPriority(1, -21)); // below range
    QVERIFY(!pm.setProcessPriority(1, 20));  // above range
    QVERIFY(!pm.setProcessPriority(0, 0));   // invalid pid
  }

  void testStatusMessageSignal() {
    ProcessMonitor pm;
    QSignalSpy spy(&pm, &ProcessMonitor::statusMessageChanged);
    QVERIFY(spy.isValid());
    pm.setProcessPriority(0, 99); // triggers status message
    QVERIFY(spy.count() >= 1 || !pm.statusMessage().isEmpty());
  }

  void testParsedFields() {
    ProcessMonitor pm;
    pm.stop();
    pm.refresh();

    QVariantList all = pm.allProcesses();
    QVERIFY(all.size() >= 2);

    QHash<int, QVariantMap> byPid;
    for (const QVariant &entry : all) {
      const QVariantMap map = entry.toMap();
      byPid.insert(map.value(QStringLiteral("pid")).toInt(), map);
    }

    QVERIFY(byPid.contains(123));
    QVERIFY(byPid.contains(456));

    const QVariantMap a = byPid.value(123);
    QCOMPARE(a.value(QStringLiteral("name")).toString(),
             QStringLiteral("fixture-a"));
    QCOMPARE(a.value(QStringLiteral("state")).toString(), QStringLiteral("S"));
    QCOMPARE(a.value(QStringLiteral("ppid")).toInt(), 1);
    QCOMPARE(a.value(QStringLiteral("startTimeTicks")).toLongLong(), 1000LL);
    QCOMPARE(a.value(QStringLiteral("memoryBytes")).toLongLong(),
             16384LL * sysconf(_SC_PAGESIZE));
    QCOMPARE(a.value(QStringLiteral("nice")).toInt(), 0);
    QCOMPARE(a.value(QStringLiteral("threadCount")).toInt(), 1);
    QVERIFY(a.value(QStringLiteral("cmdline"))
                .toString()
                .contains(QStringLiteral("fixture-a")));
    QCOMPARE(a.value(QStringLiteral("readBytes")).toLongLong(), 4096);
    QCOMPARE(a.value(QStringLiteral("writeBytes")).toLongLong(), 8192);
  }

  void testSearchBeforeLimitByNameAndPid() {
    // Add 3 extra processes with lower memory than 123/456.
    writeFile(QStringLiteral("701/stat"),
              QByteArray("701 (needle-daemon) S 1 701 701 0 -1 4194304 "
                         "10 0 0 0 10 10 0 0 20 0 1 0 3000 100000 "
                         "256 0 0\n"));
    writeFile(QStringLiteral("702/stat"),
              QByteArray("702 (other-worker) S 1 702 702 0 -1 4194304 "
                         "10 0 0 0 10 10 0 0 20 0 1 0 3001 100000 "
                         "128 0 0\n"));
    writeFile(QStringLiteral("703/stat"),
              QByteArray("703 (z-tail) S 1 703 703 0 -1 4194304 "
                         "10 0 0 0 10 10 0 0 20 0 1 0 3002 100000 "
                         "64 0 0\n"));

    ProcessMonitor pm;
    pm.stop();
    pm.setSortMode(ProcessMonitor::SortByMemory);
    pm.setListLimit(2);
    pm.refresh();

    // Without search, only top 2 by memory are shown (123 and 456).
    QCOMPARE(pm.processCount(), 5);
    QCOMPARE(pm.matchedProcessCount(), 5);
    QCOMPARE(pm.displayedProcessCount(), 2);

    pm.setSortMode(ProcessMonitor::SortByPid);
    pm.setResultPage(1);
    QCOMPARE(pm.resultPage(), 1);
    QCOMPARE(pm.filteredProcesses().first().toMap().value("pid").toInt(), 701);
    pm.setResultPage(2);
    QCOMPARE(pm.displayedProcessCount(), 1);
    QCOMPARE(pm.filteredProcesses().first().toMap().value("pid").toInt(), 703);
    QCOMPARE(pm.filteredProcesses()
                 .first()
                 .toMap()
                 .value("processActionTarget")
                 .toBool(),
             false);

    // Search by name finds a process outside the first page.
    pm.setSearchText(QStringLiteral("needle"));
    QCOMPARE(pm.resultPage(), 0);
    QCOMPARE(pm.matchedProcessCount(), 1);
    QCOMPARE(pm.displayedProcessCount(), 1);
    QCOMPARE(pm.filteredProcesses()
                 .first()
                 .toMap()
                 .value(QStringLiteral("pid"))
                 .toInt(),
             701);

    // Search by PID finds PID 703 even though it was outside top 2!
    pm.setSearchText(QStringLiteral("703"));
    QCOMPARE(pm.matchedProcessCount(), 1);
    QCOMPARE(pm.displayedProcessCount(), 1);
    QCOMPARE(pm.filteredProcesses()
                 .first()
                 .toMap()
                 .value(QStringLiteral("name"))
                 .toString(),
             QStringLiteral("z-tail"));
  }

  void testIncrementalUserFilterAndIdentity() {
    ProcessMonitor monitor(nullptr, false);
    QVERIFY(!monitor.running());
    QCOMPARE(monitor.processCount(), 0);
    auto *model = monitor.processModel();
    QSignalSpy reset(model, &QAbstractItemModel::modelReset);
    monitor.refresh();
    QCOMPARE(model->rowCount(), 2);
    const auto index = model->index(0, 0);
    QPersistentModelIndex original(index);
    const auto row = index.data(Qt::UserRole).toMap();
    const auto pid = row.value("pid").toInt();
    const auto ticks = row.value("startTimeTicks").toLongLong();
    monitor.selectProcess(pid, ticks);
    QVERIFY(monitor.verifyIdentity(pid, ticks));
    QVERIFY(!monitor.verifyIdentity(pid, ticks + 1));
    monitor.setSortMode(ProcessMonitor::SortByMemory);
    QVERIFY(original.isValid());
    QCOMPARE(original.data(Qt::UserRole).toMap().value("pid").toInt(), pid);
    QVERIFY(monitor.hasSelection());

    monitor.setUserFilter(row.value("user").toString());
    monitor.setSearchText(QString::number(pid));
    QCOMPARE(model->rowCount(), 1);
    monitor.setUserFilter(QStringLiteral("nonexistent-fixture-user"));
    QCOMPARE(model->rowCount(), 0);
    QVERIFY(monitor.hasSelection());
    QVERIFY(!original.isValid());
    QCOMPARE(reset.count(), 0);
  }

  void testPersistentSelectionSurvivesResort() {
    ProcessMonitor pm;
    pm.stop();
    pm.setSortMode(ProcessMonitor::SortByCpu);
    pm.refresh();

    // Select PID 456 (startTimeTicks = 2000).
    pm.selectProcess(456, 2000);
    QVERIFY(pm.hasSelection());
    QCOMPARE(pm.selectedPid(), 456);
    QCOMPARE(pm.selectedStartTimeTicks(), 2000LL);

    // Now bump total ticks and give PID 456 a huge CPU delta so it moves to
    // the top of the CPU-sorted list.
    writeFile(QStringLiteral("stat"),
              QByteArray("cpu  2000 200 300 400 100 0 50 0 0 0\n"));
    writeFile(QStringLiteral("456/stat"),
              QByteArray("456 (fixture-b) R 123 456 456 0 -1 4194304 "
                         "50 0 0 0 460 140 0 0 20 0 2 0 2000 2000000 "
                         "4096 0 0\n"));
    QTest::qWait(5);
    pm.refresh();

    // Verify 456 moved to row 0 AND selection is preserved.
    QCOMPARE(pm.filteredProcesses()
                 .first()
                 .toMap()
                 .value(QStringLiteral("pid"))
                 .toInt(),
             456);
    QVERIFY(pm.hasSelection());
    QCOMPARE(pm.selectedPid(), 456);
    QCOMPARE(pm.selectedStartTimeTicks(), 2000LL);
    QCOMPARE(pm.selectedProcess().value(QStringLiteral("name")).toString(),
             QStringLiteral("fixture-b"));
  }

  void testSelectionClearsOnExitAndPidReuse() {
    ProcessMonitor pm;
    pm.stop();
    pm.refresh();

    // 1. Exit case: remove /proc/456 -> selection must clear.
    pm.selectProcess(456, 2000);
    QVERIFY(pm.hasSelection());
    QVERIFY(
        QDir(m_procDir.filePath(QStringLiteral("456"))).removeRecursively());
    pm.refresh();
    QVERIFY(!pm.hasSelection());
    QCOMPARE(pm.selectedPid(), -1);
    QCOMPARE(pm.selectedStartTimeTicks(), 0LL);

    // 2. PID reuse case: select PID 123 (start=1000), then reuse PID 123 with
    //    a different startTimeTicks=9999 -> old selection must clear and NOT
    //    auto-select the new process.
    pm.selectProcess(123, 1000);
    QVERIFY(pm.hasSelection());
    writeFile(QStringLiteral("123/stat"),
              QByteArray("123 (reused-proc) S 1 123 123 0 -1 4194304 "
                         "100 0 0 0 10 10 0 0 20 0 1 0 9999 1000000 "
                         "4096 0 0\n"));
    pm.refresh();
    QVERIFY(!pm.hasSelection());
    QCOMPARE(pm.selectedPid(), -1);
    QCOMPARE(pm.selectedStartTimeTicks(), 0LL);
  }

  void testAsyncServiceLookupAndStaleResponseIgnored() {
    MockPidSystemdProvider provider;
    ProcessMonitor pm;
    pm.stop();
    pm.attachSystemdProvider(&provider);
    pm.refresh();

    // Select process 123 -> lookup #1 started.
    pm.selectProcess(123, 1000);
    QCOMPARE(pm.selectedServiceState(), QStringLiteral("loading"));
    QCOMPARE(provider.lookupCount, 1);
    const quint64 req1 = provider.lastRequestId;

    // Rapidly switch to process 456 -> lookup #2 started.
    pm.selectProcess(456, 2000);
    QCOMPARE(pm.selectedServiceState(), QStringLiteral("loading"));
    QCOMPARE(provider.lookupCount, 2);
    const quint64 req2 = provider.lastRequestId;
    QVERIFY(req2 > req1);

    // Deliver stale response for req1 (PID 123) -> MUST be ignored!
    RoControl::ProcessServiceResult staleRes;
    staleRes.pid = 123;
    staleRes.status = RoControl::ProcessServiceLookupStatus::Found;
    staleRes.serviceId = RoControl::ServiceId{RoControl::ServiceScope::System,
                                              QStringLiteral("stale.service")};
    staleRes.unitName = QStringLiteral("stale.service");
    provider.deliver(req1, staleRes);

    QCOMPARE(pm.selectedServiceState(), QStringLiteral("loading"));
    QVERIFY(pm.selectedServiceId().isEmpty());

    // Deliver fresh response for req2 (PID 456) -> applied!
    RoControl::ProcessServiceResult freshRes;
    freshRes.pid = 456;
    freshRes.status = RoControl::ProcessServiceLookupStatus::Found;
    freshRes.serviceId = RoControl::ServiceId{
        RoControl::ServiceScope::User, QStringLiteral("pipewire.service")};
    freshRes.unitName = QStringLiteral("pipewire.service");
    provider.deliver(req2, freshRes);

    QCOMPARE(pm.selectedServiceState(), QStringLiteral("found"));
    QCOMPARE(pm.selectedServiceId(), QStringLiteral("user:pipewire.service"));
    QCOMPARE(pm.selectedServiceScope(), QStringLiteral("user"));
    QCOMPARE(pm.selectedServiceName(), QStringLiteral("pipewire.service"));

    // Select 123 again, then simulate PID reuse BEFORE response arrives ->
    // response must be rejected and selection cleared.
    pm.selectProcess(123, 1000);
    const quint64 req3 = provider.lastRequestId;
    writeFile(QStringLiteral("123/stat"),
              QByteArray("123 (reused) S 1 123 123 0 -1 4194304 "
                         "10 0 0 0 10 10 0 0 20 0 1 0 8888 1000000 "
                         "4096 0 0\n"));
    provider.deliver(req3, staleRes);
    QVERIFY(!pm.hasSelection());
    QCOMPARE(pm.selectedServiceState(), QStringLiteral("idle"));
    QVERIFY(pm.selectedServiceId().isEmpty());
  }

  void testVerifiedKillAndReniceFakeProcValidation() {
    ProcessMonitor pm;
    pm.stop();
    pm.refresh();

    // Non-existent PID -> process_exited
    const QVariantMap exitedKill =
        pm.killProcessVerified(999999, 1000, SIGTERM);
    QVERIFY(!exitedKill.value(QStringLiteral("ok")).toBool());
    QCOMPARE(exitedKill.value(QStringLiteral("status")).toString(),
             QStringLiteral("process_exited"));

    // Identity mismatch (PID 123 has startTimeTicks 1000, not 5555)
    const QVariantMap mismatchKill = pm.killProcessVerified(123, 5555, SIGTERM);
    QVERIFY(!mismatchKill.value(QStringLiteral("ok")).toBool());
    QCOMPARE(mismatchKill.value(QStringLiteral("status")).toString(),
             QStringLiteral("identity_mismatch"));

    // Renice exited & mismatch
    const QVariantMap exitedRenice =
        pm.setProcessPriorityVerified(999999, 1000, 5);
    QCOMPARE(exitedRenice.value(QStringLiteral("status")).toString(),
             QStringLiteral("process_exited"));

    const QVariantMap mismatchRenice =
        pm.setProcessPriorityVerified(123, 5555, 5);
    QCOMPARE(mismatchRenice.value(QStringLiteral("status")).toString(),
             QStringLiteral("identity_mismatch"));

    QVERIFY(!pm.setProcessPriority(123, 5));

    // Default ProcessMonitor refuses signal delivery under simulated /proc.
    const QVariantMap simKill = pm.killProcessVerified(123, 1000, SIGTERM);
    QVERIFY(!simKill.value(QStringLiteral("ok")).toBool());
    QCOMPARE(simKill.value(QStringLiteral("status")).toString(),
             QStringLiteral("failed"));
  }

  void testVerifiedKillProviderOutcomesWithoutSystemSignals() {
    MockSignalProcessMonitor pm;
    pm.stop();
    pm.refresh();

    // Permission denied (EPERM) mapped without signaling PID 1 or any system
    // process (safe in PID namespaces and sandboxes).
    pm.setNextDispatch(
        {MockSignalProcessMonitor::SignalDispatchOutcome::PermissionDenied,
         true, EPERM});
    const QVariantMap denied = pm.killProcessVerified(123, 1000, SIGTERM);
    QVERIFY(!denied.value(QStringLiteral("ok")).toBool());
    QCOMPARE(denied.value(QStringLiteral("status")).toString(),
             QStringLiteral("permission_denied"));
    QVERIFY(denied.value(QStringLiteral("usedPidfd")).toBool());
    QCOMPARE(pm.dispatchCalls(), 1);
    QCOMPARE(pm.lastPid(), 123);
    QCOMPARE(pm.lastExpectedStartTimeTicks(), 1000LL);
    QCOMPARE(pm.lastSignal(), SIGTERM);

    // Pinned pidfd identity mismatch mapped cleanly.
    pm.setNextDispatch(
        {MockSignalProcessMonitor::SignalDispatchOutcome::IdentityMismatch,
         true, 0});
    const QVariantMap raceMismatch = pm.killProcessVerified(123, 1000, SIGTERM);
    QVERIFY(!raceMismatch.value(QStringLiteral("ok")).toBool());
    QCOMPARE(raceMismatch.value(QStringLiteral("status")).toString(),
             QStringLiteral("identity_mismatch"));
    QVERIFY(raceMismatch.value(QStringLiteral("usedPidfd")).toBool());

    // Process exited before signal delivery mapped cleanly.
    pm.setNextDispatch(
        {MockSignalProcessMonitor::SignalDispatchOutcome::ProcessExited, true,
         ESRCH});
    const QVariantMap exited = pm.killProcessVerified(123, 1000, SIGTERM);
    QVERIFY(!exited.value(QStringLiteral("ok")).toBool());
    QCOMPARE(exited.value(QStringLiteral("status")).toString(),
             QStringLiteral("process_exited"));

    // Pre-dispatch identity mismatch must abort before reaching the signal
    // provider.
    const int callsBefore = pm.dispatchCalls();
    const QVariantMap preMismatch = pm.killProcessVerified(123, 9999, SIGTERM);
    QVERIFY(!preMismatch.value(QStringLiteral("ok")).toBool());
    QCOMPARE(preMismatch.value(QStringLiteral("status")).toString(),
             QStringLiteral("identity_mismatch"));
    QCOMPARE(pm.dispatchCalls(), callsBefore);
  }

  void testVerifiedKillAndReniceRealProcessWithPidfd() {
    // Temporarily switch to real /proc to test real pidfd_open +
    // pidfd_send_signal + setpriority EXCLUSIVELY on a disposable child
    // process spawned by this test.
    qunsetenv("RO_CONTROL_PROC_PATH");

    QProcess child;
    child.start(QStringLiteral("/bin/sleep"), {QStringLiteral("30")});
    QVERIFY(child.waitForStarted(3000));
    const int childPid = static_cast<int>(child.processId());
    QVERIFY(childPid > 0);
    QVERIFY(childPid != 1);

    ProcessMonitor pm(nullptr, false);
    const qint64 childStartTicks = ProcessMonitor::currentIdentity(childPid);
    QVERIFY(childStartTicks > 0);

    // 1. Wrong startTimeTicks -> identity_mismatch, child remains alive!
    const QVariantMap badKill =
        pm.killProcessVerified(childPid, childStartTicks + 42, SIGTERM);
    QVERIFY(!badKill.value(QStringLiteral("ok")).toBool());
    QCOMPARE(badKill.value(QStringLiteral("status")).toString(),
             QStringLiteral("identity_mismatch"));
    QCOMPARE(child.state(), QProcess::Running);

    // 2. Renice with wrong startTimeTicks -> identity_mismatch.
    const QVariantMap badRenice =
        pm.setProcessPriorityVerified(childPid, childStartTicks + 42, 5);
    QVERIFY(!badRenice.value(QStringLiteral("ok")).toBool());
    QCOMPARE(badRenice.value(QStringLiteral("status")).toString(),
             QStringLiteral("identity_mismatch"));

    // 3. Valid renice to higher nice (+5) succeeds on the verified child.
    const QVariantMap okRenice =
        pm.setProcessPriorityVerified(childPid, childStartTicks, 5);
    QVERIFY(okRenice.value(QStringLiteral("ok")).toBool());
    QCOMPARE(okRenice.value(QStringLiteral("status")).toString(),
             QStringLiteral("success"));
    QVERIFY(!okRenice.value(QStringLiteral("usedPidfd")).toBool());

    // 4. Permission denied renice check on own child when running as non-root.
    if (geteuid() != 0) {
      const QVariantMap deniedRenice =
          pm.setProcessPriorityVerified(childPid, childStartTicks, -5);
      QVERIFY(!deniedRenice.value(QStringLiteral("ok")).toBool());
      QCOMPARE(deniedRenice.value(QStringLiteral("status")).toString(),
               QStringLiteral("permission_denied"));
    }

    // 5. Valid verified kill via pidfd terminates child cleanly.
    const QVariantMap okKill =
        pm.killProcessVerified(childPid, childStartTicks, SIGTERM);
    QVERIFY(okKill.value(QStringLiteral("ok")).toBool());
    QCOMPARE(okKill.value(QStringLiteral("status")).toString(),
             QStringLiteral("success"));
    QVERIFY(okKill.value(QStringLiteral("usedPidfd")).toBool());
    QVERIFY(child.waitForFinished(3000));

    // 6. Calling killProcessVerified again after exit -> process_exited.
    const QVariantMap afterExit =
        pm.killProcessVerified(childPid, childStartTicks, SIGTERM);
    QVERIFY(!afterExit.value(QStringLiteral("ok")).toBool());
    QCOMPARE(afterExit.value(QStringLiteral("status")).toString(),
             QStringLiteral("process_exited"));

    // Restore fake proc path for any subsequent tests.
    qputenv("RO_CONTROL_PROC_PATH", m_procDir.path().toLocal8Bit());
  }

  void testProtectedPidAndSignalAllowlistHardening() {
    ProcessMonitor pm(nullptr, false);
    const int selfPid = static_cast<int>(::getpid());

    // PID 1 and self PID must always be rejected across legacy and verified
    // APIs.
    QVERIFY(!pm.killProcess(1, SIGTERM));
    QVERIFY(!pm.killProcess(selfPid, SIGTERM));
    QVERIFY(!pm.setProcessPriority(1, 5));
    QVERIFY(!pm.setProcessPriority(selfPid, 5));

    for (const int protectedPid : {1, selfPid}) {
      const QVariantMap killRes =
          pm.killProcessVerified(protectedPid, 1000, SIGTERM);
      QVERIFY(!killRes.value(QStringLiteral("ok")).toBool());
      QCOMPARE(killRes.value(QStringLiteral("status")).toString(),
               QStringLiteral("invalid_argument"));

      const QVariantMap reniceRes =
          pm.setProcessPriorityVerified(protectedPid, 1000, 5);
      QVERIFY(!reniceRes.value(QStringLiteral("ok")).toBool());
      QCOMPARE(reniceRes.value(QStringLiteral("status")).toString(),
               QStringLiteral("invalid_argument"));
    }

    // Signals outside the explicit allowlist {1, 2, 9, 15, 18, 19} must be
    // rejected.
    for (const int badSignal : {10, 11, 31, 999}) {
      QVERIFY(!pm.killProcess(123, badSignal));
      const QVariantMap badSigRes =
          pm.killProcessVerified(123, 1000, badSignal);
      QVERIFY(!badSigRes.value(QStringLiteral("ok")).toBool());
      QCOMPARE(badSigRes.value(QStringLiteral("status")).toString(),
               QStringLiteral("invalid_argument"));
    }
  }

private:
  QTemporaryDir m_procDir;
};

QTEST_MAIN(TestProcessMonitor)
#include "test_processmonitor.moc"
