#include "processmonitor.h"

#include "services/servicetypes.h"
#include "services/systemdprovider.h"
#include "system/commandrunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QSet>
#include <QTextStream>
#include <QtConcurrent>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

// /proc/<pid>/stat fields after the comm field are 0-indexed here:
//   0 state, 1 ppid, 11 utime, 12 stime, 15 priority, 16 nice,
//   17 num_threads, 19 starttime, 20 vsize, 21 rss
constexpr int kStatFieldCount = 22;
constexpr qint64 kMinimumSampleMs = 500;

qint64 toLongLong(const QString &value, bool &ok) {
  return value.trimmed().toLongLong(&ok);
}

QString procRootOrDefault() {
  const QString v = qEnvironmentVariable("RO_CONTROL_PROC_PATH").trimmed();
  return v.isEmpty() ? QStringLiteral("/proc") : v;
}

QVariantMap makeActionResult(ProcessMonitor::ActionStatus status,
                             const QString &message, bool usedPidfd = false) {
  QVariantMap map;
  map.insert(QStringLiteral("ok"),
             status == ProcessMonitor::ActionStatus::Success);
  map.insert(QStringLiteral("status"),
             ProcessMonitor::actionStatusToString(status));
  map.insert(QStringLiteral("message"), message);
  map.insert(QStringLiteral("usedPidfd"), usedPidfd);
  return map;
}

bool isAllowedProcessSignal(int signal) {
  switch (signal) {
  case 1:  // SIGHUP
  case 2:  // SIGINT
  case 9:  // SIGKILL
  case 15: // SIGTERM
  case 18: // SIGCONT
  case 19: // SIGSTOP
    return true;
  default:
    return false;
  }
}

bool isProtectedProcessId(int pid) {
  return pid <= 1 || static_cast<pid_t>(pid) == ::getpid();
}

} // namespace

namespace {
QPair<int, qint64> rowIdentity(const QVariant &row) {
  const auto map = row.toMap();
  return {map.value("pid").toInt(), map.value("startTimeTicks").toLongLong()};
}
} // namespace

int ProcessListModel::rowCount(const QModelIndex &parent) const {
  return parent.isValid() ? 0 : m_rows.size();
}

QVariant ProcessListModel::data(const QModelIndex &index, int role) const {
  if (!checkIndex(index, CheckIndexOption::IndexIsValid) ||
      role != Qt::UserRole)
    return {};
  return m_rows.at(index.row());
}

QHash<int, QByteArray> ProcessListModel::roleNames() const {
  return {{Qt::UserRole, "processData"}};
}

void ProcessListModel::updateRows(const QVariantList &rows) {
  QSet<QPair<int, qint64>> retained;
  retained.reserve(rows.size());
  for (const auto &row : rows)
    retained.insert(rowIdentity(row));
  for (int i = m_rows.size() - 1; i >= 0; --i) {
    if (retained.contains(rowIdentity(m_rows.at(i))))
      continue;
    beginRemoveRows({}, i, i);
    m_rows.removeAt(i);
    endRemoveRows();
  }

  for (int i = 0; i < rows.size(); ++i) {
    const auto &row = rows.at(i);
    const auto identity = rowIdentity(row);
    int previous = i;
    while (previous < m_rows.size() &&
           rowIdentity(m_rows.at(previous)) != identity)
      ++previous;
    if (previous == m_rows.size()) {
      beginInsertRows({}, i, i);
      m_rows.insert(i, row);
      endInsertRows();
      continue;
    }
    if (previous != i) {
      beginMoveRows({}, previous, previous, {}, i);
      m_rows.move(previous, i);
      endMoveRows();
    }
    if (m_rows.at(i) != row) {
      m_rows[i] = row;
      emit dataChanged(index(i), index(i), {Qt::UserRole});
    }
  }
}

qint64 ProcessMonitor::currentIdentity(int pid) {
  qint64 ticks = 0;
  return pid > 1 && readCurrentStartTimeTicks(pid, ticks, procPath()) ? ticks
                                                                      : 0;
}

bool ProcessMonitor::verifyIdentity(int pid, qint64 startTimeTicks) {
  return startTimeTicks > 0 && currentIdentity(pid) == startTimeTicks;
}

void ProcessMonitor::setUserFilter(const QString &user) {
  const auto filter = user.left(128).trimmed();
  if (m_userFilter == filter)
    return;
  m_userFilter = filter;
  m_resultPage = 0;
  emit userFilterChanged();
  rebuildFilteredProcesses();
}

ProcessMonitor::ProcessMonitor(QObject *parent, bool autoStart)
    : QObject(parent) {
  m_timer.setInterval(2000);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &ProcessMonitor::refreshAsync);

  m_sampleTimer.start();
  if (autoStart) {
    start();
    refresh();
  }
}

void ProcessMonitor::attachSystemdProvider(
    RoControl::SystemdProvider *provider) {
  if (m_systemdProvider == provider) {
    return;
  }

  if (m_systemdProvider) {
    disconnect(m_systemdProvider, nullptr, this, nullptr);
  }

  m_systemdProvider = provider;

  if (m_systemdProvider) {
    connect(m_systemdProvider,
            &RoControl::SystemdProvider::processServiceResolved, this,
            &ProcessMonitor::onProcessServiceResolved);
    connect(m_systemdProvider,
            &RoControl::SystemdProvider::connectionStateChanged, this,
            [this](RoControl::ServiceScope, bool connected) {
              if (hasSelection() && connected &&
                  m_selectedServiceState == QStringLiteral("disconnected")) {
                startSelectedServiceLookup();
              }
            });
    if (hasSelection()) {
      startSelectedServiceLookup();
    }
  } else {
    ++m_serviceLookupRequestId;
    setSelectedServiceState(QStringLiteral("idle"), QString(), QString(),
                            QString(), QString());
  }
}

bool ProcessMonitor::running() const { return m_timer.isActive(); }

bool ProcessMonitor::available() const { return m_available; }

int ProcessMonitor::processCount() const { return m_processes.size(); }

QVariantList ProcessMonitor::allProcesses() const {
  QVariantList list;
  list.reserve(m_processes.size());
  for (const ProcessInfo &info : m_processes) {
    list.append(processToMap(info));
  }
  return list;
}

QVariantList ProcessMonitor::filteredProcesses() const {
  return m_filteredProcesses;
}

int ProcessMonitor::matchedProcessCount() const {
  return m_matchedProcessCount;
}

int ProcessMonitor::displayedProcessCount() const {
  return m_filteredProcesses.size();
}

QString ProcessMonitor::searchText() const { return m_searchText; }

int ProcessMonitor::sortMode() const { return m_sortMode; }

int ProcessMonitor::listLimit() const { return m_listLimit; }

QVariantList ProcessMonitor::cpuTopProcesses() const {
  return topProcesses(false, 20);
}

QVariantList ProcessMonitor::memoryTopProcesses() const {
  return topProcesses(true, 20);
}

int ProcessMonitor::updateInterval() const { return m_timer.interval(); }

QString ProcessMonitor::statusMessage() const { return m_statusMessage; }

bool ProcessMonitor::hasSelection() const {
  return m_selectedPid > 0 && m_selectedStartTimeTicks > 0 &&
         !m_selectedProcess.isEmpty();
}

int ProcessMonitor::selectedPid() const { return m_selectedPid; }

qint64 ProcessMonitor::selectedStartTimeTicks() const {
  return m_selectedStartTimeTicks;
}

QVariantMap ProcessMonitor::selectedProcess() const {
  return m_selectedProcess;
}

QString ProcessMonitor::selectedServiceState() const {
  return m_selectedServiceState;
}

QString ProcessMonitor::selectedServiceId() const {
  return m_selectedServiceId;
}

QString ProcessMonitor::selectedServiceScope() const {
  return m_selectedServiceScope;
}

QString ProcessMonitor::selectedServiceName() const {
  return m_selectedServiceName;
}

QString ProcessMonitor::selectedServiceMessage() const {
  return m_selectedServiceMessage;
}

void ProcessMonitor::start() {
  if (m_timer.isActive()) {
    return;
  }

  m_timer.start();
  emit runningChanged();
}

void ProcessMonitor::stop() {
  if (!m_timer.isActive()) {
    return;
  }

  m_timer.stop();
  ++m_refreshGeneration;
  emit runningChanged();
}

void ProcessMonitor::setSearchText(const QString &text) {
  if (m_searchText == text) {
    return;
  }
  m_resultPage = 0;
  m_searchText = text;
  emit searchTextChanged();
  rebuildFilteredProcesses();
}

void ProcessMonitor::setSortMode(int mode) {
  const int clamped =
      (mode >= SortByCpu && mode <= SortByState) ? mode : SortByCpu;
  if (m_sortMode == clamped) {
    return;
  }
  m_sortMode = clamped;
  m_resultPage = 0;
  emit sortModeChanged();
  rebuildFilteredProcesses();
}

void ProcessMonitor::setListLimit(int limit) {
  const int normalized = limit > 0 ? limit : 50;
  if (m_listLimit == normalized) {
    return;
  }
  m_listLimit = normalized;
  m_resultPage = 0;
  emit listLimitChanged();
  rebuildFilteredProcesses();
}

void ProcessMonitor::setResultPage(int page) {
  const int last = qMax(0, m_matchedProcessCount - 1) / m_listLimit;
  const int next = qBound(0, page, last);
  if (next == m_resultPage)
    return;
  m_resultPage = next;
  rebuildFilteredProcesses();
}

void ProcessMonitor::selectProcess(int pid, qint64 startTimeTicks) {
  if (pid <= 0 || startTimeTicks <= 0) {
    clearSelection();
    return;
  }

  const ProcessInfo *found = nullptr;
  for (const ProcessInfo &info : m_processes) {
    if (info.pid == pid && info.startTimeTicks == startTimeTicks) {
      found = &info;
      break;
    }
  }

  if (!found) {
    clearSelection();
    return;
  }

  const bool identityChanged =
      (m_selectedPid != pid) || (m_selectedStartTimeTicks != startTimeTicks);
  m_selectedPid = pid;
  m_selectedStartTimeTicks = startTimeTicks;
  m_selectedProcess = selectedProcessToMap(*found);
  emit selectionChanged();

  if (identityChanged) {
    startSelectedServiceLookup();
  }
}

void ProcessMonitor::clearSelection() {
  const bool hadSelection =
      hasSelection() || m_selectedPid > 0 || m_selectedStartTimeTicks > 0;
  m_selectedPid = -1;
  m_selectedStartTimeTicks = 0;
  m_selectedProcess.clear();

  // Invalidate any in-flight systemd PID lookup.
  ++m_serviceLookupRequestId;
  m_lookupTargetPid = -1;
  m_lookupTargetStartTimeTicks = 0;

  if (hadSelection) {
    emit selectionChanged();
  }

  setSelectedServiceState(QStringLiteral("idle"), QString(), QString(),
                          QString(), QString());
}

void ProcessMonitor::refreshSelectedService() {
  if (!hasSelection()) {
    setSelectedServiceState(QStringLiteral("idle"), QString(), QString(),
                            QString(), QString());
    return;
  }
  startSelectedServiceLookup();
}

ProcessMonitor::ScanSnapshot ProcessMonitor::scanSnapshot(
    const QString &procRoot,
    const QHash<QPair<int, qint64>, qint64> &prevCpuTicks,
    qint64 prevTotalCpuTicks, qint64 elapsedMs) {
  ScanSnapshot snapshot;
  const QByteArray root = QFile::encodeName(procRoot);
  if (::access(root.constData(), R_OK | X_OK) != 0) {
    snapshot.permissionDenied = errno == EACCES || errno == EPERM;
    return snapshot;
  }
  if (!QFileInfo(procRoot).isDir())
    return snapshot;

  const qint64 totalTicks = readTotalCpuTicks();
  const int cpuCount = onlineCpuCount();

  QDir procDir(procRoot);
  const QFileInfoList entries =
      procDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);

  snapshot.processes.reserve(entries.size());
  snapshot.cpuTicks.reserve(entries.size());
  QHash<uint, QString> uidOwnerCache;
  uidOwnerCache.reserve(16);

  for (const QFileInfo &entry : entries) {
    bool pidOk = false;
    const int pid = entry.fileName().toInt(&pidOk);
    if (!pidOk || pid <= 0) {
      continue;
    }

    ++snapshot.scannedProcessCount;
    ProcessInfo info;
    info.pid = pid;
    const uint ownerId = entry.ownerId();
    info.ownerId = ownerId;
    info.realProc = procRoot == QStringLiteral("/proc");
    const auto ownerIt = uidOwnerCache.constFind(ownerId);
    if (ownerIt != uidOwnerCache.cend()) {
      info.user = *ownerIt;
    } else {
      const QString resolved =
          entry.owner().isEmpty() ? QStringLiteral("?") : entry.owner();
      uidOwnerCache.insert(ownerId, resolved);
      info.user = resolved;
    }

    qint64 rssBytes = 0;
    if (!parseProcStat(pid, info, rssBytes, procRoot)) {
      continue;
    }

    info.memoryBytes = rssBytes;

    // Command line fallback to comm when /proc/<pid>/cmdline is empty
    // (kernel threads).
    QString cmdline =
        readFileText(QStringLiteral("%1/%2/cmdline").arg(procRoot).arg(pid));
    if (cmdline.isEmpty()) {
      cmdline = info.name;
    } else {
      cmdline = cmdline.replace(QLatin1Char('\0'), QLatin1Char(' ')).trimmed();
    }
    info.cmdline = cmdline;

    // Per-process I/O counters; kernel threads or restricted processes may
    // not expose them, leaving the values at zero.
    const QString ioText =
        readFileText(QStringLiteral("%1/%2/io").arg(procRoot).arg(pid));
    if (!ioText.isEmpty()) {
      const QStringList lines =
          ioText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
      for (const QString &line : lines) {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0) {
          continue;
        }
        const QString key = line.left(colon).trimmed();
        bool ok = false;
        const qint64 value = line.mid(colon + 1).trimmed().toLongLong(&ok);
        if (!ok) {
          continue;
        }
        if (key == QStringLiteral("read_bytes")) {
          info.readBytes = value;
        } else if (key == QStringLiteral("write_bytes")) {
          info.writeBytes = value;
        }
      }
    }

    // CPU percentage: delta of process ticks over delta of total ticks,
    // normalized per logical CPU (top/htop style, 100% == one full core).
    // Keyed by (pid, startTimeTicks) so PID reuse never produces bogus deltas.
    const QPair<int, qint64> identityKey(pid, info.startTimeTicks);
    const qint64 prevTicks = prevCpuTicks.value(identityKey, 0);
    if (prevTotalCpuTicks > 0 && totalTicks > prevTotalCpuTicks &&
        prevCpuTicks.contains(identityKey) && info.totalCpuTicks >= prevTicks &&
        elapsedMs > 0) {
      const qint64 deltaTotal = totalTicks - prevTotalCpuTicks;
      const qint64 deltaProc = info.totalCpuTicks - prevTicks;
      if (deltaTotal > 0) {
        const double value =
            (static_cast<double>(deltaProc) / static_cast<double>(deltaTotal)) *
            100.0 * cpuCount;
        info.cpuValid = true;
        info.cpuPercent = std::clamp(value, 0.0, 100.0 * cpuCount);
      }
    }

    snapshot.cpuTicks.insert(identityKey, info.totalCpuTicks);
    snapshot.processes.append(std::move(info));
  }

  snapshot.totalCpuTicks = totalTicks;
  snapshot.available = true;
  return snapshot;
}

void ProcessMonitor::applySnapshot(ScanSnapshot snapshot) {
  const bool scanStateChanged =
      !m_scanCompleted || m_scanPermissionDenied != snapshot.permissionDenied ||
      m_scannedProcessCount != snapshot.scannedProcessCount;
  m_scanCompleted = true;
  m_scanPermissionDenied = snapshot.permissionDenied;
  m_scannedProcessCount = snapshot.scannedProcessCount;
  if (!snapshot.available) {
    setAvailable(false);
    clearProcesses();
    if (scanStateChanged)
      emit processesChanged();
    return;
  }

  m_processes = std::move(snapshot.processes);
  m_prevCpuTicks = std::move(snapshot.cpuTicks);
  m_prevTotalCpuTicks = snapshot.totalCpuTicks;
  m_sampleTimer.restart();

  setAvailable(true);
  setStatusMessage(tr("Process telemetry is being read from /proc."));
  rebuildFilteredProcesses();
  reconcileSelection();
  emit processesChanged();
}

void ProcessMonitor::refresh() {
  ++m_refreshGeneration;
  const qint64 elapsedMs =
      m_sampleTimer.isValid() ? m_sampleTimer.elapsed() : kMinimumSampleMs;
  applySnapshot(
      scanSnapshot(procPath(), m_prevCpuTicks, m_prevTotalCpuTicks, elapsedMs));
}

void ProcessMonitor::refreshAsync() {
  if (m_asyncRefreshInFlight) {
    return;
  }
  m_asyncRefreshInFlight = true;
  const QString root = procPath();
  const auto prevTicks = m_prevCpuTicks;
  const qint64 prevTotal = m_prevTotalCpuTicks;
  const qint64 elapsedMs =
      m_sampleTimer.isValid() ? m_sampleTimer.elapsed() : kMinimumSampleMs;

  auto *watcher = new QFutureWatcher<ScanSnapshot>(this);
  connect(watcher, &QFutureWatcher<ScanSnapshot>::finished, this,
          [this, watcher, generation = m_refreshGeneration]() {
            auto snapshot = watcher->result();
            watcher->deleteLater();
            m_asyncRefreshInFlight = false;
            if (generation == m_refreshGeneration)
              applySnapshot(std::move(snapshot));
          });
  watcher->setFuture(QtConcurrent::run(&ProcessMonitor::scanSnapshot, root,
                                       prevTicks, prevTotal, elapsedMs));
}

void ProcessMonitor::setUpdateInterval(int intervalMs) {
  if (intervalMs < 250 || m_timer.interval() == intervalMs) {
    return;
  }

  m_timer.setInterval(intervalMs);
  emit updateIntervalChanged();
}

QString ProcessMonitor::actionStatusToString(ActionStatus status) {
  switch (status) {
  case ActionStatus::Success:
    return QStringLiteral("success");
  case ActionStatus::InvalidArgument:
    return QStringLiteral("invalid_argument");
  case ActionStatus::ProcessExited:
    return QStringLiteral("process_exited");
  case ActionStatus::IdentityMismatch:
    return QStringLiteral("identity_mismatch");
  case ActionStatus::PermissionDenied:
    return QStringLiteral("permission_denied");
  case ActionStatus::Failed:
    return QStringLiteral("failed");
  }
  return QStringLiteral("failed");
}

bool ProcessMonitor::killProcess(int pid, int signal) {
  if (pid <= 0) {
    setStatusMessage(tr("Invalid process id."));
    return false;
  }
  if (!isAllowedProcessSignal(signal)) {
    setStatusMessage(tr("Unsupported process signal %1.").arg(signal));
    return false;
  }
  if (isProtectedProcessId(pid)) {
    setStatusMessage(
        tr("Refusing to signal protected process PID %1.").arg(pid));
    return false;
  }

  const QString procRoot = procPath();
  qint64 startTimeTicks = 0;
  const bool hasIdentity =
      readCurrentStartTimeTicks(pid, startTimeTicks, procRoot);
  if (!hasIdentity || startTimeTicks <= 0) {
    setStatusMessage(
        tr("Cannot verify process identity for PID %1; signal aborted.")
            .arg(pid));
    return false;
  }

  const SignalDispatchResult direct =
      deliverSignalToVerifiedPid(pid, startTimeTicks, signal, procRoot);
  if (direct.outcome == SignalDispatchOutcome::Delivered) {
    return true;
  }
  if (direct.outcome != SignalDispatchOutcome::PermissionDenied) {
    setStatusMessage(
        tr("Process PID %1 could not be verified for signal delivery.")
            .arg(pid));
    return false;
  }

  // If unprivileged pidfd signal delivery fails with permission denied (e.g.
  // process belongs to another user or daemon), retry via Polkit root helper
  // using the strict process-signal action with verified start-time identity.
  CommandRunner runner;
  const auto result =
      runner.runPrivilegedAction(QStringLiteral("process-signal"),
                                 {QString::number(signal), QString::number(pid),
                                  QString::number(startTimeTicks)});
  if (result.success()) {
    return true;
  }

  const QString detail = result.stderr.trimmed();
  setStatusMessage(
      detail.isEmpty()
          ? tr("Failed to send signal %1 to process %2.").arg(signal).arg(pid)
          : detail);
  return false;
}

QVariantMap ProcessMonitor::killProcessVerified(int pid,
                                                qint64 expectedStartTimeTicks,
                                                int signal) {
  if (pid <= 0 || expectedStartTimeTicks <= 0 ||
      !isAllowedProcessSignal(signal)) {
    const QString msg = tr("Invalid process termination parameters.");
    setStatusMessage(msg);
    return makeActionResult(ActionStatus::InvalidArgument, msg);
  }
  if (isProtectedProcessId(pid)) {
    const QString msg =
        tr("Refusing to terminate protected process PID %1.").arg(pid);
    setStatusMessage(msg);
    return makeActionResult(ActionStatus::InvalidArgument, msg);
  }

  const QString procRoot = procPath();
  qint64 currentStartTicks = 0;
  if (!readCurrentStartTimeTicks(pid, currentStartTicks, procRoot)) {
    const QString msg =
        tr("Process PID %1 has already exited. No signal was sent.").arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::ProcessExited, msg);
  }

  if (currentStartTicks != expectedStartTimeTicks) {
    const QString msg =
        tr("PID %1 now belongs to a different process. Termination aborted.")
            .arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::IdentityMismatch, msg);
  }

  const SignalDispatchResult dispatch =
      deliverSignalToVerifiedPid(pid, expectedStartTimeTicks, signal, procRoot);

  switch (dispatch.outcome) {
  case SignalDispatchOutcome::Delivered: {
    const QString msg =
        tr("Signal %1 sent to process PID %2.").arg(signal).arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::Success, msg, dispatch.usedPidfd);
  }
  case SignalDispatchOutcome::ProcessExited: {
    const QString msg =
        tr("Process PID %1 exited before the signal was delivered.").arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::ProcessExited, msg,
                            dispatch.usedPidfd);
  }
  case SignalDispatchOutcome::IdentityMismatch: {
    const QString msg =
        tr("PID %1 was reused by another process before signal delivery. "
           "Termination aborted.")
            .arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::IdentityMismatch, msg,
                            dispatch.usedPidfd);
  }
  case SignalDispatchOutcome::PermissionDenied: {
    const QString msg =
        tr("Permission denied while terminating process PID %1.").arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::PermissionDenied, msg,
                            dispatch.usedPidfd);
  }
  case SignalDispatchOutcome::DisabledInSimulatedProc: {
    const QString msg =
        tr("Signal delivery is disabled when using a simulated /proc root.");
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::Failed, msg, false);
  }
  case SignalDispatchOutcome::Failed:
  default: {
    const QString msg =
        tr("Failed to send signal %1 to PID %2: %3")
            .arg(signal)
            .arg(pid)
            .arg(QString::fromLocal8Bit(std::strerror(dispatch.errorNumber)));
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::Failed, msg, dispatch.usedPidfd);
  }
  }
}

ProcessMonitor::SignalDispatchResult ProcessMonitor::deliverSignalToVerifiedPid(
    int pid, qint64 expectedStartTimeTicks, int signal,
    const QString &procRoot) {
  if (isProtectedProcessId(pid) || !isAllowedProcessSignal(signal)) {
    return {SignalDispatchOutcome::Failed, false, EINVAL};
  }
  if (procRoot != QStringLiteral("/proc")) {
    return {SignalDispatchOutcome::DisabledInSimulatedProc, false, 0};
  }

  bool usedPidfd = false;
  int sendResult = -1;
  int savedErrno = 0;

#if defined(__linux__) && defined(SYS_pidfd_open) &&                           \
    defined(SYS_pidfd_send_signal)
  const int pidfd =
      static_cast<int>(syscall(SYS_pidfd_open, static_cast<pid_t>(pid), 0U));
  if (pidfd >= 0) {
    // Re-check /proc/<pid>/stat while holding pidfd open to eliminate the
    // TOCTOU PID-reuse race completely.
    qint64 pinnedStartTicks = 0;
    if (!readCurrentStartTimeTicks(pid, pinnedStartTicks, procRoot)) {
      ::close(pidfd);
      return {SignalDispatchOutcome::ProcessExited, true, ESRCH};
    }

    if (pinnedStartTicks != expectedStartTimeTicks) {
      ::close(pidfd);
      return {SignalDispatchOutcome::IdentityMismatch, true, 0};
    }

    usedPidfd = true;
    sendResult = static_cast<int>(
        syscall(SYS_pidfd_send_signal, pidfd, signal, nullptr, 0U));
    savedErrno = errno;
    ::close(pidfd);
  } else {
    savedErrno = errno;
    if (savedErrno == ESRCH) {
      return {SignalDispatchOutcome::ProcessExited, false, savedErrno};
    }
    if (savedErrno == EPERM || savedErrno == EACCES) {
      return {SignalDispatchOutcome::PermissionDenied, false, savedErrno};
    }
    return {SignalDispatchOutcome::Failed, false, savedErrno};
  }
#else
  Q_UNUSED(pid)
  Q_UNUSED(expectedStartTimeTicks)
  Q_UNUSED(signal)
  return {SignalDispatchOutcome::Failed, false, ENOSYS};
#endif

  if (sendResult == 0) {
    return {SignalDispatchOutcome::Delivered, usedPidfd, 0};
  }
  if (savedErrno == ESRCH) {
    return {SignalDispatchOutcome::ProcessExited, usedPidfd, savedErrno};
  }
  if (savedErrno == EPERM || savedErrno == EACCES) {
    return {SignalDispatchOutcome::PermissionDenied, usedPidfd, savedErrno};
  }
  return {SignalDispatchOutcome::Failed, usedPidfd, savedErrno};
}

bool ProcessMonitor::setProcessPriority(int pid, int niceValue) {
  if (pid <= 0) {
    setStatusMessage(tr("Invalid process id."));
    return false;
  }

  if (niceValue < -20 || niceValue > 19) {
    setStatusMessage(tr("Nice value must be between -20 and 19."));
    return false;
  }

  if (isProtectedProcessId(pid)) {
    setStatusMessage(
        tr("Refusing to renice protected process PID %1.").arg(pid));
    return false;
  }

  qint64 startTimeTicks = 0;
  if (!readCurrentStartTimeTicks(pid, startTimeTicks, procPath()) ||
      startTimeTicks <= 0) {
    setStatusMessage(
        tr("Cannot verify process identity for PID %1; privileged renice "
           "aborted.")
            .arg(pid));
    return false;
  }
  const auto direct =
      setProcessPriorityVerified(pid, startTimeTicks, niceValue);
  if (direct.value(QStringLiteral("ok")).toBool()) {
    return true;
  }
  if (direct.value(QStringLiteral("status")).toString() !=
      QStringLiteral("permission_denied")) {
    return false;
  }

  CommandRunner runner;
  const auto result = runner.runPrivilegedAction(
      QStringLiteral("process-renice"),
      {QString::number(niceValue), QString::number(pid),
       QString::number(startTimeTicks)});
  if (result.success()) {
    return true;
  }

  const QString detail = result.stderr.trimmed();
  setStatusMessage(
      detail.isEmpty()
          ? tr("Failed to renice process %1 to %2.").arg(pid).arg(niceValue)
          : detail);
  return false;
}

QVariantMap ProcessMonitor::setProcessPriorityVerified(
    int pid, qint64 expectedStartTimeTicks, int niceValue) {
  if (pid <= 0 || expectedStartTimeTicks <= 0) {
    const QString msg = tr("Invalid process priority parameters.");
    setStatusMessage(msg);
    return makeActionResult(ActionStatus::InvalidArgument, msg);
  }

  if (niceValue < -20 || niceValue > 19) {
    const QString msg = tr("Nice value must be between -20 and 19.");
    setStatusMessage(msg);
    return makeActionResult(ActionStatus::InvalidArgument, msg);
  }

  if (isProtectedProcessId(pid)) {
    const QString msg =
        tr("Refusing to change priority of protected process PID %1.").arg(pid);
    setStatusMessage(msg);
    return makeActionResult(ActionStatus::InvalidArgument, msg);
  }

  const QString procRoot = procPath();
  qint64 currentStartTicks = 0;
  if (!readCurrentStartTimeTicks(pid, currentStartTicks, procRoot)) {
    const QString msg =
        tr("Process PID %1 has already exited. Priority was not changed.")
            .arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::ProcessExited, msg);
  }

  if (currentStartTicks != expectedStartTimeTicks) {
    const QString msg =
        tr("PID %1 now belongs to a different process. Priority change "
           "aborted.")
            .arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::IdentityMismatch, msg);
  }

  if (procRoot != QStringLiteral("/proc")) {
    const QString msg =
        tr("Priority changes are disabled when using a simulated /proc root.");
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::Failed, msg);
  }

  // Linux setpriority() accepts a numeric PID. The preceding identity
  // check reduces the reuse window, but cannot bind this syscall to a pidfd.
  const int rc = ::setpriority(PRIO_PROCESS, static_cast<id_t>(pid), niceValue);
  const int savedErrno = errno;

  if (rc == 0) {
    const QString msg =
        tr("Process PID %1 priority set to nice %2.").arg(pid).arg(niceValue);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::Success, msg);
  }

  if (savedErrno == ESRCH) {
    const QString msg =
        tr("Process PID %1 exited before priority could be changed.").arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::ProcessExited, msg);
  }

  if (savedErrno == EPERM || savedErrno == EACCES) {
    const QString msg =
        tr("Permission denied while changing priority of PID %1.").arg(pid);
    setStatusMessage(msg);
    refreshAfterAction();
    return makeActionResult(ActionStatus::PermissionDenied, msg);
  }

  const QString msg =
      tr("Failed to change priority of PID %1: %2")
          .arg(pid)
          .arg(QString::fromLocal8Bit(std::strerror(savedErrno)));
  setStatusMessage(msg);
  refreshAfterAction();
  return makeActionResult(ActionStatus::Failed, msg);
}

void ProcessMonitor::refreshAfterAction() {
  if (running())
    refreshAsync();
}

QString ProcessMonitor::procPath() { return procRootOrDefault(); }

QString ProcessMonitor::readFileText(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }

  return QString::fromUtf8(file.readAll()).trimmed();
}

bool ProcessMonitor::parseProcStat(int pid, ProcessInfo &info, qint64 &rssBytes,
                                   const QString &procRoot) {
  const QString statText =
      readFileText(QStringLiteral("%1/%2/stat").arg(procRoot).arg(pid));
  if (statText.isEmpty()) {
    return false;
  }

  const int lp = statText.indexOf(QLatin1Char('('));
  const int rp = statText.lastIndexOf(QLatin1Char(')'));
  if (lp < 0 || rp <= lp) {
    return false;
  }

  info.name = statText.mid(lp + 1, rp - lp - 1);
  const QString rest = statText.mid(rp + 1).trimmed();
  const QStringList fields = rest.split(QLatin1Char(' '), Qt::SkipEmptyParts);
  if (fields.size() < kStatFieldCount) {
    return false;
  }

  bool ok = false;
  info.state =
      fields.value(0).isEmpty() ? QLatin1Char('?') : fields.value(0).at(0);
  info.ppid = fields.value(1).toInt(&ok);
  if (!ok) {
    return false;
  }

  const qint64 utime = toLongLong(fields.value(11), ok);
  const qint64 stime = toLongLong(fields.value(12), ok);
  if (!ok) {
    return false;
  }

  constexpr quint64 kernelThreadFlag = 0x00200000;
  info.kernelThread = (fields.value(6).toULongLong() & kernelThreadFlag) != 0;
  info.totalCpuTicks = utime + stime;
  info.priority = fields.value(15).toInt();
  info.nice = fields.value(16).toInt();
  info.threadCount = fields.value(17).toInt();
  info.startTimeTicks = toLongLong(fields.value(19), ok);
  if (!ok) {
    return false;
  }
  info.virtualMemoryBytes = toLongLong(fields.value(20), ok);
  const qint64 rssPages = toLongLong(fields.value(21), ok);
  if (!ok) {
    return false;
  }

  const long pageSize = sysconf(_SC_PAGESIZE);
  rssBytes = rssPages * pageSize;
  return true;
}

bool ProcessMonitor::readCurrentStartTimeTicks(int pid, qint64 &startTimeTicks,
                                               const QString &procRoot) {
  ProcessInfo info;
  qint64 rssBytes = 0;
  if (!parseProcStat(pid, info, rssBytes, procRoot)) {
    return false;
  }
  startTimeTicks = info.startTimeTicks;
  return startTimeTicks > 0;
}

qint64 ProcessMonitor::readTotalCpuTicks() {
  QFile statFile(QStringLiteral("%1/stat").arg(procPath()));
  if (!statFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return 0;
  }

  QTextStream stream(&statFile);
  const QString firstLine = stream.readLine();
  if (!firstLine.startsWith(QStringLiteral("cpu "))) {
    return 0;
  }

  const QStringList parts =
      firstLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
  qint64 total = 0;
  for (int i = 1; i < parts.size(); ++i) {
    bool ok = false;
    total += parts.at(i).toLongLong(&ok);
    if (!ok) {
      return 0;
    }
  }

  return total;
}

int ProcessMonitor::onlineCpuCount() {
  const long count = sysconf(_SC_NPROCESSORS_ONLN);
  return count > 0 ? static_cast<int>(count) : 1;
}

QVariantMap
ProcessMonitor::selectedProcessToMap(const ProcessInfo &info) const {
  auto map = processToMap(info);
  bool allowed = false;
#ifdef Q_OS_LINUX
  if (map.value(QStringLiteral("processActionTarget")).toBool() &&
      info.ownerId == geteuid()) {
    struct rlimit limit{};
    if (::prlimit(info.pid, RLIMIT_NICE, nullptr, &limit) == 0) {
      const int requested = info.nice - 1;
      allowed = geteuid() == 0 || limit.rlim_cur >= rlim_t(20 - requested);
    }
  }
#endif
  map.insert(QStringLiteral("canRaisePriority"), allowed);
  return map;
}

QVariantMap ProcessMonitor::processToMap(const ProcessInfo &info) const {
  QVariantMap map;
  map.insert(QStringLiteral("pid"), info.pid);
  const bool actionable = info.pid > 1 && info.pid != getpid() &&
                          !info.kernelThread &&
                          info.state != QLatin1Char('Z') &&
                          info.state != QLatin1Char('X') && info.realProc;
  map.insert(QStringLiteral("processActionTarget"), actionable);
  map.insert(QStringLiteral("ownedByCurrentUser"), info.ownerId == geteuid());
  map.insert(QStringLiteral("ppid"), info.ppid);
  map.insert(QStringLiteral("startTimeTicks"),
             QVariant::fromValue<qint64>(info.startTimeTicks));
  map.insert(QStringLiteral("name"), info.name);
  map.insert(QStringLiteral("user"), info.user);
  map.insert(QStringLiteral("cpuValid"), info.cpuValid);
  map.insert(QStringLiteral("cpuPercent"), info.cpuPercent);
  map.insert(QStringLiteral("memoryBytes"),
             QVariant::fromValue<qint64>(info.memoryBytes));
  map.insert(QStringLiteral("memoryMiB"),
             static_cast<int>(info.memoryBytes / (1024 * 1024)));
  map.insert(QStringLiteral("virtualMemoryMiB"),
             static_cast<int>(info.virtualMemoryBytes / (1024 * 1024)));
  map.insert(QStringLiteral("readBytes"),
             QVariant::fromValue<qint64>(info.readBytes));
  map.insert(QStringLiteral("writeBytes"),
             QVariant::fromValue<qint64>(info.writeBytes));
  map.insert(QStringLiteral("state"), QString(info.state));
  map.insert(QStringLiteral("priority"), info.priority);
  map.insert(QStringLiteral("nice"), info.nice);
  map.insert(QStringLiteral("threadCount"), info.threadCount);
  map.insert(QStringLiteral("cmdline"), info.cmdline);
  return map;
}

QVariantList ProcessMonitor::topProcesses(bool byMemory, int limit) const {
  QVector<ProcessInfo> sorted = m_processes;
  std::sort(sorted.begin(), sorted.end(),
            [byMemory](const ProcessInfo &a, const ProcessInfo &b) {
              return byMemory ? (a.memoryBytes > b.memoryBytes)
                              : (a.cpuPercent > b.cpuPercent);
            });

  QVariantList list;
  const qsizetype count =
      limit > 0 ? std::min(static_cast<qsizetype>(limit), sorted.size())
                : sorted.size();
  list.reserve(count);
  for (qsizetype i = 0; i < count; ++i) {
    list.append(processToMap(sorted.at(i)));
  }
  return list;
}

void ProcessMonitor::rebuildFilteredProcesses() {
  const QString query = m_searchText.trimmed();

  // Filter BEFORE applying list limit so users can search across all running
  // processes, not only the top N.
  QVector<const ProcessInfo *> matched;
  matched.reserve(m_processes.size());
  for (const ProcessInfo &info : m_processes) {
    if (!m_userFilter.isEmpty() && info.user != m_userFilter)
      continue;
    if (!query.isEmpty()) {
      const bool nameMatch = info.name.contains(query, Qt::CaseInsensitive);
      const bool pidMatch =
          QString::number(info.pid).contains(query, Qt::CaseInsensitive);
      if (!nameMatch && !pidMatch) {
        continue;
      }
    }
    matched.append(&info);
  }

  m_matchedProcessCount = matched.size();
  m_resultPage =
      qMin(m_resultPage, qMax(0, m_matchedProcessCount - 1) / m_listLimit);
  const qsizetype offset = qsizetype(m_resultPage) * m_listLimit;
  const auto count = std::min<qsizetype>(m_listLimit, matched.size() - offset);
  std::partial_sort(
      matched.begin(), matched.begin() + offset + count, matched.end(),
      [mode = m_sortMode](const ProcessInfo *a, const ProcessInfo *b) {
        if (mode == SortByMemory) {
          if (a->memoryBytes != b->memoryBytes) {
            return a->memoryBytes > b->memoryBytes;
          }
        } else if (mode == SortByName || mode == SortByUser) {
          const int comparison =
              mode == SortByName
                  ? a->name.compare(b->name, Qt::CaseInsensitive)
                  : a->user.compare(b->user, Qt::CaseInsensitive);
          if (comparison != 0)
            return comparison < 0;
        } else if (mode == SortByState) {
          if (a->state != b->state)
            return a->state < b->state;
        } else if (mode == SortByPid) {
          if (a->pid != b->pid) {
            return a->pid < b->pid;
          }
        } else {
          if (a->cpuValid != b->cpuValid)
            return a->cpuValid;
          if (a->cpuPercent != b->cpuPercent) {
            return a->cpuPercent > b->cpuPercent;
          }
        }
        return a->pid < b->pid;
      });

  QVariantList list;
  list.reserve(count);
  for (qsizetype i = 0; i < count; ++i) {
    list.append(processToMap(*matched.at(offset + i)));
  }

  m_processModel.updateRows(list);
  m_filteredProcesses = list;
  emit filteredProcessesChanged();
}

void ProcessMonitor::reconcileSelection() {
  if (m_selectedPid <= 0 || m_selectedStartTimeTicks <= 0) {
    return;
  }

  for (const ProcessInfo &info : m_processes) {
    if (info.pid == m_selectedPid &&
        info.startTimeTicks == m_selectedStartTimeTicks) {
      m_selectedProcess = selectedProcessToMap(info);
      emit selectionChanged();
      return;
    }
  }

  // Process exited or its PID was reused by a new process with a different
  // startTimeTicks: clear selection and invalidate pending lookups.
  clearSelection();
}

void ProcessMonitor::startSelectedServiceLookup() {
  if (!hasSelection()) {
    setSelectedServiceState(QStringLiteral("idle"), QString(), QString(),
                            QString(), QString());
    return;
  }

  if (!m_systemdProvider) {
    setSelectedServiceState(QStringLiteral("disconnected"), QString(),
                            QString(), QString(),
                            tr("Systemd provider is not attached."));
    return;
  }

  ++m_serviceLookupRequestId;
  m_lookupTargetPid = m_selectedPid;
  m_lookupTargetStartTimeTicks = m_selectedStartTimeTicks;

  setSelectedServiceState(QStringLiteral("loading"), QString(), QString(),
                          QString(), tr("Resolving systemd service..."));

  m_systemdProvider->resolveServiceByPid(static_cast<quint32>(m_selectedPid),
                                         m_serviceLookupRequestId);
}

void ProcessMonitor::setSelectedServiceState(const QString &state,
                                             const QString &serviceId,
                                             const QString &scope,
                                             const QString &unitName,
                                             const QString &message) {
  if (m_selectedServiceState == state && m_selectedServiceId == serviceId &&
      m_selectedServiceScope == scope && m_selectedServiceName == unitName &&
      m_selectedServiceMessage == message) {
    return;
  }

  m_selectedServiceState = state;
  m_selectedServiceId = serviceId;
  m_selectedServiceScope = scope;
  m_selectedServiceName = unitName;
  m_selectedServiceMessage = message;
  emit selectedServiceChanged();
}

void ProcessMonitor::onProcessServiceResolved(
    quint64 requestId, const RoControl::ProcessServiceResult &result) {
  // Ignore stale responses if another lookup was started or selection changed.
  if (requestId != m_serviceLookupRequestId) {
    return;
  }
  if (!hasSelection() || m_selectedPid != m_lookupTargetPid ||
      m_selectedStartTimeTicks != m_lookupTargetStartTimeTicks ||
      static_cast<int>(result.pid) != m_selectedPid) {
    return;
  }

  // Re-verify process identity in /proc so a response for an exited or
  // PID-reused process is never shown as active.
  qint64 currentStartTicks = 0;
  if (!readCurrentStartTimeTicks(m_selectedPid, currentStartTicks,
                                 procPath()) ||
      currentStartTicks != m_selectedStartTimeTicks) {
    clearSelection();
    return;
  }

  switch (result.status) {
  case RoControl::ProcessServiceLookupStatus::Found:
    setSelectedServiceState(
        QStringLiteral("found"), result.serviceId.toKey(),
        RoControl::serviceScopeToString(result.serviceId.scope),
        result.serviceId.unitName, QString());
    break;
  case RoControl::ProcessServiceLookupStatus::ScopeOnly:
    setSelectedServiceState(
        QStringLiteral("scope_only"), QString(), QString(), result.unitName,
        tr("Process belongs to scope unit '%1' (not a systemd service).")
            .arg(result.unitName));
    break;
  case RoControl::ProcessServiceLookupStatus::NotFound:
    setSelectedServiceState(
        QStringLiteral("not_found"), QString(), QString(), QString(),
        tr("No systemd service is associated with this process."));
    break;
  case RoControl::ProcessServiceLookupStatus::AccessDenied:
    setSelectedServiceState(QStringLiteral("access_denied"), QString(),
                            QString(), QString(),
                            result.errorMessage.isEmpty()
                                ? tr("Access denied while querying systemd.")
                                : result.errorMessage);
    break;
  case RoControl::ProcessServiceLookupStatus::Disconnected:
    setSelectedServiceState(QStringLiteral("disconnected"), QString(),
                            QString(), QString(),
                            result.errorMessage.isEmpty()
                                ? tr("Connection to systemd is unavailable.")
                                : result.errorMessage);
    break;
  case RoControl::ProcessServiceLookupStatus::Error:
    setSelectedServiceState(
        QStringLiteral("error"), QString(), QString(), QString(),
        result.errorMessage.isEmpty()
            ? tr("Failed to query systemd for this process.")
            : result.errorMessage);
    break;
  }
}

void ProcessMonitor::setAvailable(bool value) {
  if (m_available == value) {
    return;
  }

  m_available = value;
  emit availableChanged();
}

void ProcessMonitor::setStatusMessage(const QString &value) {
  if (m_statusMessage == value) {
    return;
  }

  m_statusMessage = value;
  emit statusMessageChanged();
}

void ProcessMonitor::clearProcesses() {
  const bool hadAny = !m_processes.isEmpty() || !m_filteredProcesses.isEmpty();
  m_processes.clear();
  m_filteredProcesses.clear();
  m_processModel.updateRows({});
  m_matchedProcessCount = 0;
  m_resultPage = 0;
  m_prevCpuTicks.clear();
  m_prevTotalCpuTicks = 0;
  clearSelection();
  if (hadAny) {
    emit filteredProcessesChanged();
    emit processesChanged();
  }
}
