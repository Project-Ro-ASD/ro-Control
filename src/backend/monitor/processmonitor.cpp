#include "processmonitor.h"

#include "linuxmetrics.h"
#include "services/servicetypes.h"
#include "services/systemdprovider.h"
#include "system/commandrunner.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QIcon>
#include <QLocale>
#include <QSet>
#include <QTextStream>
#include <QUrl>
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

// The unified cgroup of a process, or the systemd one on a hybrid layout.
QString readCgroup(const QString &procRoot, int pid) {
  QFile file(QStringLiteral("%1/%2/cgroup").arg(procRoot).arg(pid));
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return {};
  QString unified;
  QString systemd;
  for (const QString &line : RoControl::LinuxMetrics::lines(file)) {
    if (line.startsWith(QStringLiteral("0::")))
      unified = line.mid(3);
    else if (line.contains(QStringLiteral(":name=systemd:")))
      systemd = line.section(QLatin1Char(':'), 2);
  }
  return unified.size() > 1 ? unified : systemd;
}

RoControl::ProcessFacts processFacts(const ProcessMonitor::ProcessInfo &info,
                                     const QStringList &arguments,
                                     const QString &procRoot) {
  RoControl::ProcessFacts facts;
  facts.pid = info.pid;
  facts.ppid = info.ppid;
  facts.ownerId = info.ownerId;
  facts.kernelThread = info.kernelThread;
  facts.comm = info.name;
  facts.executable = arguments.value(0);
  if (!info.kernelThread && !facts.executable.startsWith(QLatin1Char('/'))) {
    // Readable for the user's own processes only.
    const QString program = QFile::symLinkTarget(
        QStringLiteral("%1/%2/exe").arg(procRoot).arg(info.pid));
    if (program.startsWith(QLatin1Char('/')) &&
        !program.endsWith(QStringLiteral(" (deleted)")))
      facts.executable = program;
  }
  for (qsizetype i = 1; i < arguments.size(); ++i) {
    const QString &argument = arguments.at(i);
    // What follows is code or a module name, not a file.
    if (argument == QStringLiteral("-c") || argument == QStringLiteral("-m") ||
        argument == QStringLiteral("-e"))
      break;
    if (!argument.startsWith(QLatin1Char('-'))) {
      facts.argument = argument;
      break;
    }
  }
  if (!info.kernelThread)
    facts.cgroup = readCgroup(procRoot, info.pid);
  return facts;
}

int stateWeight(QChar state) {
  // A group is as awake as the most awake of its processes: one paused helper
  // does not pause the application.
  const auto index = QStringLiteral("RDSIPTt").indexOf(state);
  return index < 0 ? 7 : int(index);
}

// The kernel tells the state at the very moment of the scan, so a program that
// works in short bursts nearly always looks asleep. What it did since the last
// scan says more.
QChar shownState(QChar state, double cpuPercent) {
  return cpuPercent >= 1.0 && QStringLiteral("SIP").contains(state)
             ? QLatin1Char('R')
             : state;
}

QString processRowId(int pid, qint64 startTimeTicks) {
  return QStringLiteral("p:%1:%2").arg(pid).arg(startTimeTicks);
}

QString processIconKind(const QString &name, bool kernelThread) {
  static const QSet<QString> shells{
      QStringLiteral("sh"),   QStringLiteral("bash"), QStringLiteral("dash"),
      QStringLiteral("zsh"),  QStringLiteral("fish"), QStringLiteral("nu"),
      QStringLiteral("tmux"), QStringLiteral("ssh"),  QStringLiteral("su"),
      QStringLiteral("sudo")};
  if (kernelThread)
    return QStringLiteral("kernel");
  return shells.contains(name) ? QStringLiteral("terminal")
                               : QStringLiteral("program");
}

// What a helper process of a browser or an application built on one is for.
QString helperRole(const QString &name, const QString &cmdline) {
  if (name.startsWith(QStringLiteral("chrome_crashpad")) ||
      name.startsWith(QStringLiteral("crash")))
    return QStringLiteral("crash");
  const auto has = [&](const char *text) {
    return cmdline.contains(QLatin1StringView(text));
  };
  if (has("--type=renderer"))
    return QStringLiteral("content");
  if (has("--type=gpu-process"))
    return QStringLiteral("graphics");
  if (has("--type=zygote") || has("--type=broker"))
    return QStringLiteral("starter");
  if (has("--type=utility"))
    return QStringLiteral("helper");
  if (has(" -contentproc ")) {
    if (cmdline.endsWith(QStringLiteral(" tab")))
      return QStringLiteral("content");
    return cmdline.endsWith(QStringLiteral(" gpu")) ? QStringLiteral("graphics")
                                                    : QStringLiteral("helper");
  }
  return {};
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
  rebuildGroups();
}

ProcessMonitor::ProcessMonitor(QObject *parent, bool autoStart)
    : QObject(parent) {
  m_timer.setInterval(2000);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &ProcessMonitor::refreshAsync);

  m_endTimer.setInterval(250);
  connect(&m_endTimer, &QTimer::timeout, this,
          &ProcessMonitor::updateEndRequest);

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
  m_collapsedMatches.clear();
  emit searchTextChanged();
  rebuildFilteredProcesses();
  rebuildGroups();
}

void ProcessMonitor::setSortMode(int mode) {
  const int clamped =
      (mode >= SortByCpu && mode <= SortByState) ? mode : SortByCpu;
  if (m_sortMode == clamped) {
    return;
  }
  m_sortMode = clamped;
  m_resultPage = 0;
  m_ranks.clear();
  emit sortModeChanged();
  rebuildFilteredProcesses();
  rebuildGroups();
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
  m_selectedGroupKey.clear();
  m_selectedGroup.clear();
  emit selectionChanged();

  if (identityChanged) {
    startSelectedServiceLookup();
  }
}

void ProcessMonitor::clearSelection() {
  const bool hadSelection = hasSelection() || m_selectedPid > 0 ||
                            m_selectedStartTimeTicks > 0 ||
                            !m_selectedGroupKey.isEmpty();
  m_selectedGroupKey.clear();
  m_selectedGroup.clear();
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
    qint64 prevTotalCpuTicks, qint64 elapsedMs, const QString &groupLanguage) {
  ScanSnapshot snapshot;
  const bool grouped = !groupLanguage.isNull();
  QVector<RoControl::ProcessFacts> facts;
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
    const QStringList arguments =
        grouped ? cmdline.split(QLatin1Char('\0'), Qt::SkipEmptyParts)
                : QStringList{};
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
    if (grouped)
      facts.append(processFacts(info, arguments, procRoot));
    snapshot.processes.append(std::move(info));
  }

  if (grouped) {
    snapshot.groups = RoControl::groupProcesses(facts, groupLanguage);
    for (qsizetype i = 0; i < facts.size(); ++i) {
      ProcessInfo &info = snapshot.processes[i];
      info.displayName = RoControl::processDisplayName(facts.at(i));
      info.groupKey = facts.at(i).groupKey;
      info.icon = facts.at(i).icon;
      info.sessionProcess = facts.at(i).sessionProcess;
    }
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
  m_groups = std::move(snapshot.groups);
  m_prevCpuTicks = std::move(snapshot.cpuTicks);
  m_prevTotalCpuTicks = snapshot.totalCpuTicks;
  m_sampleTimer.restart();

  setAvailable(true);
  setStatusMessage(tr("Process telemetry is being read from /proc."));
  rebuildFilteredProcesses();
  rebuildGroups();
  reconcileSelection();
  reconcileGroupSelection();
  emit processesChanged();
}

void ProcessMonitor::refresh() {
  ++m_refreshGeneration;
  const qint64 elapsedMs =
      m_sampleTimer.isValid() ? m_sampleTimer.elapsed() : kMinimumSampleMs;
  applySnapshot(scanSnapshot(procPath(), m_prevCpuTicks, m_prevTotalCpuTicks,
                             elapsedMs, groupLanguage()));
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
                                       prevTicks, prevTotal, elapsedMs,
                                       groupLanguage()));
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
  if (m_groups.contains(info.groupKey))
    map.insert(
        QStringLiteral("group"),
        groupToMap(m_groups.value(info.groupKey), groupMembers(info.groupKey)));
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
  map.insert(QStringLiteral("shownState"),
             QString(shownState(info.state, info.cpuPercent)));
  map.insert(QStringLiteral("priority"), info.priority);
  map.insert(QStringLiteral("nice"), info.nice);
  map.insert(QStringLiteral("threadCount"), info.threadCount);
  map.insert(QStringLiteral("cmdline"), info.cmdline);
  if (!info.groupKey.isEmpty()) {
    map.insert(QStringLiteral("displayName"), info.displayName);
    map.insert(QStringLiteral("groupKey"), info.groupKey);
    map.insert(QStringLiteral("icon"), resolveIcon(info.icon));
    const QString kind = processIconKind(info.displayName, info.kernelThread);
    map.insert(QStringLiteral("iconKind"), kind);
    // The command line of a shell may quote anything.
    map.insert(QStringLiteral("helperRole"),
               kind == QStringLiteral("program")
                   ? helperRole(info.displayName, info.cmdline)
                   : QString());
    map.insert(QStringLiteral("sessionProcess"), info.sessionProcess);
  }
  return map;
}

// ── Groups ──────────────────────────────────────────────────────────────────

QAbstractItemModel *ProcessMonitor::groupModel() {
  if (!m_groupingEnabled) {
    m_groupingEnabled = true;
    if (m_scanCompleted)
      refreshAsync();
  }
  return &m_groupModel;
}

QString ProcessMonitor::groupLanguage() const {
  return m_groupingEnabled ? QLocale().name() : QString();
}

ProcessMonitor::Members ProcessMonitor::groupMembers(const QString &key) const {
  Members members;
  for (const ProcessInfo &info : m_processes) {
    if (!key.isEmpty() && info.groupKey == key)
      members.append(&info);
  }
  return members;
}

bool ProcessMonitor::canEndProcess(const ProcessInfo &info) {
  return !isProtectedProcessId(info.pid) && !info.kernelThread &&
         !info.sessionProcess && info.state != QLatin1Char('Z') &&
         info.state != QLatin1Char('X') && info.ownerId == geteuid();
}

QString ProcessMonitor::endObstacle(const RoControl::ProcessGroup &group,
                                    const Members &members) {
  if (group.kind == QStringLiteral("kernel") ||
      group.kind == QStringLiteral("session") ||
      group.kind == QStringLiteral("service"))
    return group.kind;
  QSet<int> pids;
  for (const ProcessInfo *info : members)
    pids.insert(info->pid);
  for (const ProcessInfo *info : members) {
    // This application and the helpers it started.
    if (info->pid == ::getpid() && !pids.contains(info->ppid))
      return QStringLiteral("self");
  }
  bool session = false;
  for (const ProcessInfo *info : members) {
    if (canEndProcess(*info))
      return QString();
    session = session || info->sessionProcess;
  }
  return session ? QStringLiteral("session") : QStringLiteral("other-user");
}

QString ProcessMonitor::groupName(const RoControl::ProcessGroup &group) const {
  if (group.kind == QStringLiteral("kernel"))
    return tr("Linux kernel");
  if (group.kind == QStringLiteral("session"))
    return tr("Desktop session");
  if (group.kind == QStringLiteral("container"))
    return tr("Container %1").arg(group.detail);
  if (group.detail == QStringLiteral("init.scope"))
    return tr("System manager (systemd)");
  return group.name;
}

QString ProcessMonitor::resolveIcon(const QString &icon) const {
  if (icon.isEmpty() ||
      !qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
    return {};
  if (m_iconTheme != QIcon::themeName()) {
    m_iconTheme = QIcon::themeName();
    m_icons.clear();
  }
  const auto known = m_icons.constFind(icon);
  if (known != m_icons.cend())
    return *known;
  QString resolved;
  if (icon.startsWith(QLatin1Char('/'))) {
    if (QFileInfo::exists(icon))
      resolved = QUrl::fromLocalFile(icon).toString();
  } else {
    // Some entries name the file of an icon rather than the icon.
    QString plain = icon;
    for (const char *suffix : {".png", ".svg", ".xpm"}) {
      if (plain.endsWith(QLatin1StringView(suffix)))
        plain.chop(4);
    }
    for (const QString &name : {icon, plain}) {
      if (resolved.isEmpty() && !QIcon::fromTheme(name).isNull())
        resolved = name;
    }
  }
  m_icons.insert(icon, resolved);
  return resolved;
}

QVariantMap ProcessMonitor::groupToMap(const RoControl::ProcessGroup &group,
                                       const Members &members) const {
  double cpu = 0;
  bool cpuValid = false;
  qint64 memory = 0;
  int endable = 0;
  const ProcessInfo *notable = nullptr;
  QString user;
  QHash<QString, int> names;
  for (const ProcessInfo *info : members) {
    cpu += info->cpuPercent;
    cpuValid = cpuValid || info->cpuValid;
    memory += info->memoryBytes;
    endable += canEndProcess(*info) ? 1 : 0;
    if (!notable || stateWeight(info->state) < stateWeight(notable->state))
      notable = info;
    if (user.isNull())
      user = info->user;
    else if (user != info->user)
      user = QStringLiteral("");
    if (!info->kernelThread)
      ++names[info->displayName];
  }

  QVariantMap map;
  map.insert(QStringLiteral("key"), group.key);
  map.insert(QStringLiteral("kind"), group.kind);
  map.insert(QStringLiteral("section"), group.section);
  map.insert(QStringLiteral("name"), groupName(group));
  map.insert(QStringLiteral("detail"), group.detail);
  map.insert(QStringLiteral("icon"), resolveIcon(group.icon));
  map.insert(QStringLiteral("processCount"), int(members.size()));
  map.insert(QStringLiteral("cpuPercent"), cpu);
  map.insert(QStringLiteral("cpuValid"), cpuValid);
  map.insert(QStringLiteral("memoryBytes"), QVariant::fromValue(memory));
  map.insert(QStringLiteral("user"), user);
  map.insert(QStringLiteral("shownState"),
             notable ? QString(shownState(notable->state, cpu)) : QString());
  map.insert(QStringLiteral("endObstacle"), endObstacle(group, members));
  map.insert(QStringLiteral("endableCount"), endable);
  if (group.kind == QStringLiteral("service"))
    map.insert(QStringLiteral("serviceId"),
               RoControl::makeServiceIdKey(
                   group.userUnit ? RoControl::ServiceScope::User
                                  : RoControl::ServiceScope::System,
                   group.detail));

  // "firefox ×12, crashhelper": what a confirmation has to name.
  QStringList programs = names.keys();
  std::sort(programs.begin(), programs.end(),
            [&](const QString &left, const QString &right) {
              return names[left] != names[right] ? names[left] > names[right]
                                                 : left < right;
            });
  for (QString &program : programs) {
    if (names[program] > 1)
      program = QStringLiteral("%1 ×%2").arg(program).arg(names[program]);
  }
  map.insert(QStringLiteral("programs"), programs);
  if (members.size() == 1)
    map.insert(QStringLiteral("process"), processToMap(*members.constFirst()));
  return map;
}

void ProcessMonitor::rebuildGroups() {
  if (!m_groupingEnabled)
    return;
  const QString query = m_searchText.trimmed();
  const auto matches = [&query](const QString &text) {
    return text.contains(query, Qt::CaseInsensitive);
  };

  QHash<QString, Members> members;
  for (const ProcessInfo &info : std::as_const(m_processes)) {
    if (!info.groupKey.isEmpty() &&
        (m_userFilter.isEmpty() || info.user == m_userFilter))
      members[info.groupKey].append(&info);
  }

  QHash<QString, QPair<double, double>> ranks;
  const auto rank = [&](const QString &id, double cpu, double memory) {
    auto value = m_ranks.value(id, {cpu, memory});
    if (qAbs(cpu - value.first) > qMax(1.0, value.first * 0.2))
      value.first = cpu;
    if (qAbs(memory - value.second) > qMax(8e6, value.second * 0.05))
      value.second = memory;
    ranks.insert(id, value);
    return value;
  };

  struct Entry {
    QString id;
    QVariantMap data;
    Members children;
    QPair<double, double> rank;
    QString name;
    int pid = 0;
    int section = 0;
    bool expanded = false;
  };
  const auto before = [mode = m_sortMode](const Entry &left,
                                          const Entry &right) {
    if (left.section != right.section)
      return left.section < right.section;
    if (mode == SortByCpu && left.rank.first != right.rank.first)
      return left.rank.first > right.rank.first;
    if ((mode == SortByCpu || mode == SortByMemory) &&
        left.rank.second != right.rank.second)
      return left.rank.second > right.rank.second;
    if (mode == SortByUser || mode == SortByState) {
      const QString key = mode == SortByUser ? QStringLiteral("user")
                                             : QStringLiteral("shownState");
      const QString a = left.data.value(key).toString();
      const QString b = right.data.value(key).toString();
      if (a != b)
        return mode == SortByUser
                   ? a.localeAwareCompare(b) < 0
                   : stateWeight(a.isEmpty() ? QChar() : a.at(0)) <
                         stateWeight(b.isEmpty() ? QChar() : b.at(0));
    }
    if (mode != SortByPid) {
      const int names = left.name.localeAwareCompare(right.name);
      if (names != 0)
        return names < 0;
    }
    return left.pid < right.pid;
  };

  static const QStringList sections{
      QStringLiteral("applications"), QStringLiteral("background"),
      QStringLiteral("services"), QStringLiteral("kernel")};
  QVector<Entry> groups;
  QVariantMap sectionSummary;
  int processTotal = 0;
  for (auto it = members.cbegin(); it != members.cend(); ++it) {
    const RoControl::ProcessGroup group = m_groups.value(it.key());
    Entry entry;
    entry.id = QStringLiteral("g:") + it.key();
    entry.name = groupName(group);
    entry.children = it.value();
    entry.expanded = m_expandedGroups.contains(it.key());
    if (!query.isEmpty() && !matches(entry.name) && !matches(group.detail)) {
      // Only some of its processes were searched for: show just those.
      entry.children.clear();
      for (const ProcessInfo *info : it.value()) {
        if (matches(info->name) || matches(info->displayName) ||
            matches(info->cmdline) || matches(QString::number(info->pid)))
          entry.children.append(info);
      }
      if (entry.children.isEmpty())
        continue;
      entry.expanded = !m_collapsedMatches.contains(it.key());
    }
    entry.data = groupToMap(group, it.value());
    entry.expanded = entry.expanded && it.value().size() > 1;
    entry.data.insert(QStringLiteral("expanded"), entry.expanded);
    entry.rank = rank(entry.id, entry.data["cpuPercent"].toDouble(),
                      entry.data["memoryBytes"].toDouble());
    entry.section = int(sections.indexOf(group.section));
    entry.pid = (*std::min_element(it.value().cbegin(), it.value().cend(),
                                   [](const auto *left, const auto *right) {
                                     return left->pid < right->pid;
                                   }))
                    ->pid;
    auto summary = sectionSummary.value(group.section).toMap();
    summary["groups"] = summary.value("groups").toInt() + 1;
    summary["processes"] =
        summary.value("processes").toInt() + int(it.value().size());
    sectionSummary.insert(group.section, summary);
    processTotal += int(it.value().size());
    groups.append(std::move(entry));
  }
  std::sort(groups.begin(), groups.end(), before);

  QVector<ProcessGroupList::Row> rows;
  for (const Entry &group : std::as_const(groups)) {
    const QString section = sections.value(group.section);
    rows.append({group.id, section, true, group.data});
    if (!group.expanded)
      continue;
    QVector<Entry> children;
    children.reserve(group.children.size());
    for (const ProcessInfo *info : group.children) {
      Entry entry;
      entry.id = processRowId(info->pid, info->startTimeTicks);
      entry.data = processToMap(*info);
      entry.name = info->displayName;
      entry.pid = info->pid;
      entry.rank = rank(entry.id, info->cpuPercent, double(info->memoryBytes));
      children.append(std::move(entry));
    }
    std::sort(children.begin(), children.end(), before);
    for (const Entry &child : std::as_const(children))
      rows.append({child.id, section, false, child.data});
  }
  m_ranks = std::move(ranks);
  m_groupModel.updateRows(rows);

  QStringList users;
  for (const ProcessInfo &info : std::as_const(m_processes)) {
    if (!users.contains(info.user))
      users.append(info.user);
  }
  users.sort(Qt::CaseInsensitive);
  const QVariantMap summary{
      {QStringLiteral("groups"), int(groups.size())},
      {QStringLiteral("processes"), processTotal},
      {QStringLiteral("sections"), sectionSummary},
      {QStringLiteral("users"), users},
  };
  if (summary != m_groupSummary) {
    m_groupSummary = summary;
    emit groupsChanged();
  }
}

void ProcessMonitor::setGroupExpanded(const QString &key, bool expanded) {
  if (expanded) {
    m_expandedGroups.insert(key);
    m_collapsedMatches.remove(key);
  } else {
    m_expandedGroups.remove(key);
    if (!m_searchText.trimmed().isEmpty())
      m_collapsedMatches.insert(key);
  }
  rebuildGroups();
}

void ProcessMonitor::selectGroup(const QString &key) {
  if (groupMembers(key).isEmpty()) {
    clearSelection();
    return;
  }
  // Leaves no process selected, so that nothing acts on the previous one.
  clearSelection();
  m_selectedGroupKey = key;
  reconcileGroupSelection();
}

void ProcessMonitor::reconcileGroupSelection() {
  if (m_selectedGroupKey.isEmpty())
    return;
  const Members members = groupMembers(m_selectedGroupKey);
  if (members.isEmpty()) {
    clearSelection();
    return;
  }
  const auto group = groupToMap(m_groups.value(m_selectedGroupKey), members);
  if (group != m_selectedGroup) {
    m_selectedGroup = group;
    emit selectionChanged();
  }
}

// ── Ending applications and processes ───────────────────────────────────────

bool ProcessMonitor::isAlive(const Identity &process) {
  ProcessInfo info;
  qint64 rssBytes = 0;
  return parseProcStat(process.first, info, rssBytes, procPath()) &&
         info.startTimeTicks == process.second &&
         info.state != QLatin1Char('Z') && info.state != QLatin1Char('X');
}

QVariantMap ProcessMonitor::endRequest() const {
  return {
      {QStringLiteral("state"), m_endRequest.state},
      {QStringLiteral("name"), m_endRequest.name},
      {QStringLiteral("remaining"), m_endRequest.remaining},
      {QStringLiteral("total"), int(m_endRequest.targets.size())},
  };
}

bool ProcessMonitor::signalAll(const QVector<Identity> &targets, int signal,
                               QVariantMap &lastFailure) {
  bool reached = false;
  for (const Identity &target : targets) {
    const auto result =
        killProcessVerified(target.first, target.second, signal);
    const QString status = result.value(QStringLiteral("status")).toString();
    if (result.value(QStringLiteral("ok")).toBool() ||
        status == actionStatusToString(ActionStatus::ProcessExited))
      reached = true;
    else
      lastFailure = result;
  }
  return reached;
}

QVariantMap ProcessMonitor::startEndRequest(const QString &name,
                                            const QVector<Identity> &targets,
                                            const QVector<Identity> &first) {
  if (targets.isEmpty())
    return makeActionResult(
        ActionStatus::InvalidArgument,
        tr("%1 has no process that you can end.").arg(name));
  QVariantMap failure;
  if (!signalAll(first, SIGTERM, failure))
    return failure;
  m_endRequest = {};
  m_endRequest.state = QStringLiteral("closing");
  m_endRequest.name = name;
  m_endRequest.targets = targets;
  m_endRequest.remaining = int(targets.size());
  m_endRequest.everyoneAsked = first.size() == targets.size();
  m_endRequest.since.start();
  m_endTimer.start();
  emit endRequestChanged();
  return makeActionResult(ActionStatus::Success,
                          tr("Asked %1 to close.").arg(name));
}

QVariantMap ProcessMonitor::endGroup(const QString &key) {
  const Members members = groupMembers(key);
  if (members.isEmpty())
    return makeActionResult(ActionStatus::ProcessExited,
                            tr("It has already closed."));
  const auto group = m_groups.value(key);
  QVector<Identity> targets;
  QVector<Identity> first;
  if (endObstacle(group, members).isEmpty()) {
    QSet<int> pids;
    for (const ProcessInfo *info : members) {
      if (canEndProcess(*info)) {
        targets.append({info->pid, info->startTimeTicks});
        pids.insert(info->pid);
      }
    }
    // The main process gets the chance to close its helpers in order.
    for (const ProcessInfo *info : members) {
      if (pids.contains(info->pid) && !pids.contains(info->ppid))
        first.append({info->pid, info->startTimeTicks});
    }
  }
  return startEndRequest(groupName(group), targets, first);
}

QVariantMap ProcessMonitor::endProcess(int pid, qint64 startTimeTicks) {
  QString name = QString::number(pid);
  for (const ProcessInfo &info : std::as_const(m_processes)) {
    if (info.pid == pid && info.startTimeTicks == startTimeTicks)
      name = info.displayName.isEmpty() ? info.name : info.displayName;
  }
  const QVector<Identity> target{{pid, startTimeTicks}};
  return startEndRequest(name, target, target);
}

QVariantMap ProcessMonitor::forceQuitRemaining() {
  if (m_endRequest.state != QStringLiteral("stuck"))
    return makeActionResult(ActionStatus::InvalidArgument,
                            tr("Nothing is waiting to be closed by force."));
  QVector<Identity> remaining;
  for (const Identity &target : std::as_const(m_endRequest.targets)) {
    if (isAlive(target))
      remaining.append(target);
  }
  QVariantMap failure;
  if (!remaining.isEmpty() && !signalAll(remaining, SIGKILL, failure))
    return failure;
  m_endRequest.forced = true;
  m_endRequest.state = QStringLiteral("closing");
  m_endRequest.since.restart();
  m_endTimer.start();
  emit endRequestChanged();
  return makeActionResult(ActionStatus::Success,
                          tr("Closing %1 by force.").arg(m_endRequest.name));
}

void ProcessMonitor::dismissEndRequest() {
  m_endTimer.stop();
  if (m_endRequest.state.isEmpty())
    return;
  m_endRequest = {};
  emit endRequestChanged();
}

void ProcessMonitor::updateEndRequest() {
  // How long the main process may take to close its helpers itself.
  constexpr int helperGraceMs = 1500;
  QVector<Identity> remaining;
  for (const Identity &target : std::as_const(m_endRequest.targets)) {
    if (isAlive(target))
      remaining.append(target);
  }

  QString state = m_endRequest.state;
  if (remaining.isEmpty()) {
    state = QStringLiteral("closed");
    m_endTimer.stop();
  } else if (state == QStringLiteral("closing")) {
    const qint64 elapsed = m_endRequest.since.elapsed();
    if (!m_endRequest.everyoneAsked &&
        elapsed >= qMin(helperGraceMs, m_endGraceMs / 2)) {
      m_endRequest.everyoneAsked = true;
      QVariantMap failure;
      signalAll(remaining, SIGTERM, failure);
    }
    // A forced end that does not work leaves nothing else to try.
    if (elapsed >= m_endGraceMs)
      state = m_endRequest.forced ? QStringLiteral("failed")
                                  : QStringLiteral("stuck");
  }

  if (state == m_endRequest.state && remaining.size() == m_endRequest.remaining)
    return;
  m_endRequest.state = state;
  m_endRequest.remaining = int(remaining.size());
  emit endRequestChanged();
  if (state == QStringLiteral("closed"))
    refreshAfterAction();
}

QVariantMap ProcessMonitor::resumeProcess(int pid, qint64 startTimeTicks) {
  auto result = killProcessVerified(pid, startTimeTicks, SIGCONT);
  if (result.value(QStringLiteral("ok")).toBool())
    result.insert(QStringLiteral("message"), tr("The process was resumed."));
  return result;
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
  m_groups.clear();
  m_filteredProcesses.clear();
  m_processModel.updateRows({});
  rebuildGroups();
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
