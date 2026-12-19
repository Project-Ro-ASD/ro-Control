#include "drivertransaction.h"

#include "detector.h"
#include "system/capabilityprobe.h"
#include "system/hardwareprobe.h"
#include "system/sessionutil.h"

#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <utility>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QMetaObject>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QUuid>
#ifdef Q_OS_LINUX
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace RoControl {

namespace {

constexpr qint64 kMinRootFreeMiB = 1024;
constexpr qint64 kMinBootFreeMiB = 128;

bool isValidFedoraReleaseNumber(const QString &value) {
  static const QRegularExpression kPattern(QStringLiteral("^[1-9][0-9]{1,2}$"));
  if (!kPattern.match(value).hasMatch()) {
    return false;
  }
  bool ok = false;
  const int num = value.toInt(&ok);
  return ok && num >= 30 && num <= 999;
}

bool operationMutatesPackages(DriverTransactionManager::Operation op) {
  using Op = DriverTransactionManager::Operation;
  return op == Op::InstallProprietary || op == Op::InstallOpenSource ||
         op == Op::UpdateDriver || op == Op::SwitchVersion ||
         op == Op::RemoveDriver || op == Op::DeepClean;
}

bool operationNeedsKernelBuild(DriverTransactionManager::Operation op) {
  using Op = DriverTransactionManager::Operation;
  return op == Op::InstallProprietary || op == Op::InstallOpenSource ||
         op == Op::UpdateDriver || op == Op::SwitchVersion ||
         op == Op::RebuildKernelModules;
}

// The install actions add kernel-devel for the running kernel themselves.
bool operationInstallsKernelHeaders(DriverTransactionManager::Operation op) {
  using Op = DriverTransactionManager::Operation;
  return op == Op::InstallProprietary || op == Op::InstallOpenSource;
}

bool operationIsInstallOrUpdate(DriverTransactionManager::Operation op) {
  using Op = DriverTransactionManager::Operation;
  return op == Op::InstallProprietary || op == Op::InstallOpenSource ||
         op == Op::UpdateDriver || op == Op::SwitchVersion;
}

bool checkMachineDriverLockHeld(QString *detail) {
#ifdef Q_OS_LINUX
  bool usingTestOverride = false;
  QString lockPath =
      QStringLiteral("/run/lock/ro-control/driver-transaction.lock");
  if (::geteuid() != 0 &&
      qEnvironmentVariable("RO_CONTROL_TEST_MODE") == QStringLiteral("1")) {
    const QString envPath =
        qEnvironmentVariable("RO_CONTROL_DRIVER_MACHINE_LOCK_PATH").trimmed();
    if (!envPath.isEmpty()) {
      lockPath = envPath;
      usingTestOverride = true;
    }
  }

  const QByteArray nativePath = QFile::encodeName(lockPath);
  const int fd =
      ::open(nativePath.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) {
    return false;
  }

  struct stat st{};
  if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
      (!usingTestOverride && st.st_uid != 0)) {
    ::close(fd);
    return false;
  }

  const int rc = ::flock(fd, LOCK_SH | LOCK_NB);
  const int savedErrno = errno;
  if (rc == 0) {
    ::flock(fd, LOCK_UN);
    ::close(fd);
    return false;
  }
  ::close(fd);
  if (savedErrno == EWOULDBLOCK || savedErrno == EAGAIN) {
    if (detail) {
      *detail =
          DriverTransactionManager::tr("Another user or process holds the "
                                       "machine-wide driver transaction "
                                       "lock (%1).")
              .arg(lockPath);
    }
    return true;
  }
#else
  Q_UNUSED(detail);
#endif
  return false;
}

bool checkActivePackageManagerProcess(QString *detail) {
  if (checkMachineDriverLockHeld(detail)) {
    return true;
  }

  // Check well-known DNF/RPM lock files without creating or modifying them.
  const QStringList lockFiles = {
      QStringLiteral("/var/cache/libdnf5/transaction_lock"),
      QStringLiteral("/var/lib/dnf/rpmdb_lock.pid"),
      QStringLiteral("/run/dnf/lock"),
  };
  for (const QString &path : lockFiles) {
    QFile file(path);
    if (file.exists() && file.open(QIODevice::ReadOnly | QIODevice::Text)) {
      const QString content = QString::fromUtf8(file.readAll()).trimmed();
      bool ok = false;
      const qint64 pid = content.toLongLong(&ok);
      if (ok && pid > 1 &&
          QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid))) {
        if (detail) {
          *detail = DriverTransactionManager::tr(
                        "Another package manager process (PID %1) holds %2.")
                        .arg(pid)
                        .arg(path);
        }
        return true;
      }
    }
  }
  return false;
}

QString defaultStateDirectory() {
  const QString base =
      QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  if (!base.isEmpty()) {
    return base;
  }
  return QDir::temp().filePath(QStringLiteral("ro-control"));
}

} // namespace

DriverTransactionManager::DriverTransactionManager(QObject *parent)
    : QObject(parent), m_stateDirectory(defaultStateDirectory()),
      m_systemProbe(&DriverTransactionManager::defaultSystemProbe),
      m_actionExecutor(&DriverTransactionManager::defaultActionExecutor) {
  loadPersistedState();
}

DriverTransactionManager::~DriverTransactionManager() {
  releaseConcurrencyLock();
}

void DriverTransactionManager::setStateDirectory(const QString &dirPath) {
  {
    QMutexLocker locker(&m_mutex);
    if (m_inProcessActive) {
      return;
    }
    ++m_reconciliationRevision;
    m_stateDirectory = dirPath.isEmpty() ? defaultStateDirectory() : dirPath;
  }
  loadPersistedState();
  emitStateChangedSafe();
}

QString DriverTransactionManager::stateFilePath() const {
  QMutexLocker locker(&m_mutex);
  return QDir(m_stateDirectory)
      .filePath(QStringLiteral("driver-transaction-state.json"));
}

QString DriverTransactionManager::lockFilePath() const {
  QMutexLocker locker(&m_mutex);
  return QDir(m_stateDirectory)
      .filePath(QStringLiteral("driver-transaction.lock"));
}

void DriverTransactionManager::setSystemProbe(SystemProbeFn probe) {
  QMutexLocker locker(&m_mutex);
  ++m_reconciliationRevision;
  m_systemProbe =
      probe ? std::move(probe)
            : SystemProbeFn(&DriverTransactionManager::defaultSystemProbe);
}

void DriverTransactionManager::setActionExecutor(ActionExecutorFn executor) {
  QMutexLocker locker(&m_mutex);
  m_actionExecutor =
      executor
          ? std::move(executor)
          : ActionExecutorFn(&DriverTransactionManager::defaultActionExecutor);
}

bool DriverTransactionManager::active() const {
  QMutexLocker locker(&m_mutex);
  return m_inProcessActive;
}

bool DriverTransactionManager::hasVisibleStatus() const {
  QMutexLocker locker(&m_mutex);
  return m_inProcessActive || m_stage != Stage::Idle;
}

QString DriverTransactionManager::operationId() const {
  QMutexLocker locker(&m_mutex);
  return operationToString(m_operation);
}

QString DriverTransactionManager::operationLabel() const {
  QMutexLocker locker(&m_mutex);
  return operationToLabel(m_operation);
}

QString DriverTransactionManager::stageId() const {
  QMutexLocker locker(&m_mutex);
  return stageToString(m_stage);
}

QString DriverTransactionManager::stageLabel() const {
  QMutexLocker locker(&m_mutex);
  return stageToLabel(m_stage);
}

QString DriverTransactionManager::statusTone() const {
  QMutexLocker locker(&m_mutex);
  switch (m_stage) {
  case Stage::Completed:
    return QStringLiteral("success");
  case Stage::CompletedRebootRequired:
  case Stage::PartialFailure:
  case Stage::Canceled:
    return QStringLiteral("warning");
  case Stage::Failed:
    return QStringLiteral("error");
  default:
    return QStringLiteral("info");
  }
}

int DriverTransactionManager::progressPercent() const {
  QMutexLocker locker(&m_mutex);
  switch (m_stage) {
  case Stage::Idle:
    return 0;
  case Stage::Preflight:
    return 10;
  case Stage::Authorization:
    return 20;
  case Stage::RepositorySetup:
    return 30;
  case Stage::PackageTransaction:
    return 45;
  case Stage::KernelModuleBuild:
    return 65;
  case Stage::InitramfsRebuild:
    return 80;
  case Stage::BootConfiguration:
    return 90;
  case Stage::PostVerification:
    return 95;
  case Stage::Completed:
  case Stage::CompletedRebootRequired:
    return 100;
  case Stage::PartialFailure:
    return qBound(25, static_cast<int>(m_completedStageIds.size() * 18), 85);
  case Stage::Failed:
  case Stage::Canceled:
    return qBound(10, static_cast<int>(m_completedStageIds.size() * 18), 85);
  }
  return 0;
}

QStringList DriverTransactionManager::completedStageLabels() const {
  QMutexLocker locker(&m_mutex);
  QStringList labels;
  labels.reserve(m_completedStageIds.size());
  for (const QString &id : m_completedStageIds) {
    labels.append(stageToLabel(stageFromString(id)));
  }
  return labels;
}

QString DriverTransactionManager::failedStageLabel() const {
  QMutexLocker locker(&m_mutex);
  if (m_failedStageId.isEmpty()) {
    return {};
  }
  return stageToLabel(stageFromString(m_failedStageId));
}

QString DriverTransactionManager::errorCategoryId() const {
  QMutexLocker locker(&m_mutex);
  return errorCategoryToString(m_errorCategory);
}

bool DriverTransactionManager::lastPersistenceSucceeded() const {
  QMutexLocker locker(&m_mutex);
  return m_lastPersistenceOk;
}

QVariantList DriverTransactionManager::preflightChecks() const {
  QMutexLocker locker(&m_mutex);
  QVariantList list;
  list.reserve(m_preflightChecks.size());
  for (const PreflightCheck &check : m_preflightChecks) {
    QVariantMap item;
    item.insert(QStringLiteral("id"), check.id);
    item.insert(QStringLiteral("label"), check.label);
    item.insert(QStringLiteral("passed"), check.passed);
    item.insert(QStringLiteral("warning"), check.warning);
    item.insert(QStringLiteral("detail"), check.detail);
    list.append(item);
  }
  return list;
}

QVariantList DriverTransactionManager::recoveryOptions() const {
  QMutexLocker locker(&m_mutex);
  QVariantList list;
  list.reserve(m_recoveryOptions.size());
  for (const RecoveryOption &opt : m_recoveryOptions) {
    QVariantMap item;
    item.insert(QStringLiteral("id"), opt.id);
    item.insert(QStringLiteral("label"), opt.label);
    item.insert(QStringLiteral("description"), opt.description);
    item.insert(QStringLiteral("requiresConfirmation"),
                opt.requiresConfirmation);
    item.insert(QStringLiteral("recommended"), opt.recommended);
    list.append(item);
  }
  return list;
}

QString DriverTransactionManager::readBootId() {
  QFile file(QStringLiteral("/proc/sys/kernel/random/boot_id"));
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  return QString::fromUtf8(file.readAll()).trimmed();
}

DriverTransactionManager::SystemSnapshot
DriverTransactionManager::defaultSystemProbe(Operation operation,
                                             const QString &targetVersion) {
  Q_UNUSED(targetVersion)
  SystemSnapshot snapshot;
  snapshot.architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  snapshot.bootId = readBootId();
  snapshot.runningKernel = QSysInfo::kernelVersion();
  snapshot.dnfAvailable =
      CapabilityProbe::isToolAvailable(QStringLiteral("dnf"));
  snapshot.rpmAvailable =
      CapabilityProbe::isToolAvailable(QStringLiteral("rpm"));

  CommandRunner runner;
  if (snapshot.rpmAvailable) {
    const auto relRes =
        runner.run(QStringLiteral("rpm"),
                   {QStringLiteral("-E"), QStringLiteral("%fedora")});
    if (relRes.success()) {
      snapshot.fedoraRelease = relRes.stdout.trimmed();
      snapshot.distroSupported =
          isValidFedoraReleaseNumber(snapshot.fedoraRelease);
    }

    if (!snapshot.runningKernel.isEmpty()) {
      // Headers for another kernel do not help: akmods builds for the running
      // kernel, so only kernel-devel-<running kernel> counts.
      const QString headersPackage =
          QStringLiteral("kernel-devel-%1").arg(snapshot.runningKernel);
      const auto kdevelRes = runner.run(QStringLiteral("rpm"),
                                        {QStringLiteral("-q"), headersPackage});
      snapshot.kernelHeadersInstalled = kdevelRes.success();

      // A fresh system has no kernel-devel; the install step adds the running
      // kernel's package. It only exists in the repositories while that kernel
      // is the current one, so check before changing anything.
      if (!snapshot.kernelHeadersInstalled &&
          operationInstallsKernelHeaders(operation) && snapshot.dnfAvailable) {
        static const QString kMarker =
            QStringLiteral("ro-control-kernel-devel|");
        CommandRunner::RunOptions queryOptions;
        queryOptions.timeoutMs = 120000;
        // --assumeno: an unprivileged query must never wait on a key prompt.
        const auto query =
            runner.run(QStringLiteral("dnf"),
                       {QStringLiteral("--quiet"), QStringLiteral("--assumeno"),
                        QStringLiteral("repoquery"),
                        QStringLiteral("--available"), QStringLiteral("--qf"),
                        kMarker + QStringLiteral("%{name}\\n"), headersPackage},
                       queryOptions);
        snapshot.kernelHeadersAvailabilityKnown = query.success();
        bool listed = false;
        for (const auto &line :
             query.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
          listed = listed || line.trimmed().startsWith(kMarker);
        }
        snapshot.kernelHeadersAvailable = query.success() && listed;
      }
    }

    const auto openPkg =
        runner.run(QStringLiteral("rpm"),
                   {QStringLiteral("-q"), QStringLiteral("akmod-nvidia-open")});
    snapshot.installedKernelPackage = openPkg.success()
                                          ? QStringLiteral("akmod-nvidia-open")
                                          : QStringLiteral("akmod-nvidia");
  }

  NvidiaDetector detector;
  const NvidiaDetector::GpuInfo gpuInfo = detector.detect();
  snapshot.gpuFound = gpuInfo.found;
  snapshot.driverPackageInstalled = gpuInfo.driverPackageInstalled;
  snapshot.driverLoaded = gpuInfo.driverLoaded;
  snapshot.installedDriverVersion = gpuInfo.driverVersion;
  snapshot.secureBootEnabled = gpuInfo.secureBootEnabled;
  snapshot.secureBootKnown = gpuInfo.secureBootKnown;

  if (gpuInfo.closedSourceDriverInstalled &&
      gpuInfo.openSourceDriverInstalled) {
    snapshot.installedDriverSource = QStringLiteral("mixed");
  } else if (gpuInfo.closedSourceDriverInstalled) {
    snapshot.installedDriverSource = QStringLiteral("closed-source");
  } else if (gpuInfo.openSourceDriverInstalled) {
    snapshot.installedDriverSource = QStringLiteral("open-source");
  } else {
    snapshot.installedDriverSource = QStringLiteral("none");
  }

  const SessionUtil::SessionInfo sessionInfo = SessionUtil::detectSessionInfo();
  snapshot.sessionType = sessionInfo.type.trimmed().toLower();
  snapshot.sessionSource = sessionInfo.source;

  const QStorageInfo rootStorage(QStringLiteral("/"));
  if (rootStorage.isValid() && rootStorage.isReady()) {
    snapshot.rootFreeMiB = rootStorage.bytesAvailable() / (1024 * 1024);
  }
  const QStorageInfo bootStorage(QStringLiteral("/boot"));
  if (bootStorage.isValid() && bootStorage.isReady()) {
    snapshot.bootFreeMiB = bootStorage.bytesAvailable() / (1024 * 1024);
  } else {
    snapshot.bootFreeMiB = snapshot.rootFreeMiB;
  }

  snapshot.packageManagerBusy =
      checkActivePackageManagerProcess(&snapshot.packageManagerBusyDetail);

  // Target package availability is satisfied when DNF is available (for fresh
  // installs RPM Fusion is enabled in the first step; for updates we also
  // verify DNF availability).
  snapshot.packageAvailable =
      !operationMutatesPackages(operation) || snapshot.dnfAvailable;

  return snapshot;
}

CommandRunner::Result DriverTransactionManager::defaultActionExecutor(
    const QList<CommandRunner::PrivilegedAction> &actions,
    const ExecutionCallbacks &callbacks) {
  CommandRunner runner;
  if (callbacks.onOutputLine) {
    QObject::connect(
        &runner, &CommandRunner::outputLine, &runner,
        [cb = callbacks.onOutputLine](const QString &line) { cb(line); });
  }
  if (callbacks.onErrorLine) {
    QObject::connect(
        &runner, &CommandRunner::errorLine, &runner,
        [cb = callbacks.onErrorLine](const QString &line) { cb(line); });
  }

  CommandRunner::RunOptions opts;
  opts.cancelRequested = callbacks.cancelRequested;
  opts.timeoutMs = callbacks.timeoutMs;

  if (actions.size() == 1) {
    return runner.runPrivilegedAction(actions.constFirst().action,
                                      actions.constFirst().args, opts);
  }
  return runner.runPrivilegedActionBatch(actions, opts);
}

QList<DriverTransactionManager::PreflightCheck>
DriverTransactionManager::evaluatePreflight(Operation operation,
                                            const SystemSnapshot &snapshot,
                                            bool agreementAccepted,
                                            QString *blockingReason) {
  QList<PreflightCheck> checks;
  QString firstError;

  auto addCheck = [&](const QString &id, const QString &label, bool passed,
                      bool warning, const QString &detail) {
    checks.append({id, label, passed, warning, detail});
    if (!passed && !warning && firstError.isEmpty()) {
      firstError = detail;
    }
  };

  // 1. Architecture and supported Fedora release
  const bool archOk = snapshot.architectureSupportMessage.isEmpty();
  const bool distroOk = archOk && (!operationIsInstallOrUpdate(operation) ||
                                   snapshot.distroSupported);
  addCheck(QStringLiteral("distro"), tr("Supported distribution and platform"),
           distroOk, false,
           !archOk
               ? snapshot.architectureSupportMessage
               : (distroOk
                      ? tr("Fedora %1 detected.")
                            .arg(snapshot.fedoraRelease.isEmpty()
                                     ? tr("compatible")
                                     : snapshot.fedoraRelease)
                      : tr("Unsupported distribution or Fedora release could "
                           "not be verified.")));

  // 2. Hardware compatibility & driver source conflict
  if (operationIsInstallOrUpdate(operation)) {
    const bool hwOk = snapshot.gpuFound || snapshot.driverPackageInstalled;
    addCheck(QStringLiteral("hardware"), tr("NVIDIA hardware compatibility"),
             hwOk, false,
             hwOk ? tr("Compatible NVIDIA hardware detected.")
                  : tr("No NVIDIA GPU or installed NVIDIA driver was "
                       "detected."));

    if (operation == Operation::InstallProprietary &&
        snapshot.installedDriverSource == QStringLiteral("open-source")) {
      addCheck(QStringLiteral("driver_conflict"),
               tr("Driver stack conflict check"), false, false,
               tr("NVIDIA Open Kernel Modules detected. Run Deep Clean before "
                  "installing the proprietary NVIDIA kernel module."));
    } else if (operation == Operation::InstallOpenSource &&
               snapshot.installedDriverSource ==
                   QStringLiteral("closed-source")) {
      addCheck(
          QStringLiteral("driver_conflict"), tr("Driver stack conflict check"),
          false, false,
          tr("Proprietary NVIDIA kernel module detected. Run Deep Clean before "
             "installing NVIDIA Open Kernel Modules."));
    }

    const bool waylandOk = snapshot.sessionType == QStringLiteral("wayland");
    addCheck(QStringLiteral("session"), tr("Display session compatibility"),
             waylandOk, false,
             waylandOk
                 ? tr("Wayland session verified.")
                 : tr("The active display session could not be detected as "
                      "Wayland. ro-Control supports Wayland driver setup "
                      "only."));
  }

  // 3. Proprietary license agreement
  if (operation == Operation::InstallProprietary) {
    addCheck(QStringLiteral("license"), tr("NVIDIA license confirmation"),
             agreementAccepted, false,
             agreementAccepted
                 ? tr("Proprietary license terms accepted.")
                 : tr("NVIDIA license review confirmation is required before "
                      "installation."));
  }

  // 4. Required package tooling & package availability
  if (operationMutatesPackages(operation)) {
    const bool pkgOk = snapshot.dnfAvailable && snapshot.packageAvailable;
    addCheck(QStringLiteral("packages"), tr("Package availability"), pkgOk,
             false,
             !snapshot.dnfAvailable
                 ? tr("DNF package manager is not available.")
                 : (snapshot.packageAvailable
                        ? tr("Required package tooling and repositories are "
                             "available.")
                        : tr("Required NVIDIA driver packages are not "
                             "available in configured repositories.")));
  }

  // 5. Kernel compatibility (kernel-devel for akmods)
  if (operationNeedsKernelBuild(operation)) {
    const QString kernelLabel = snapshot.runningKernel.isEmpty()
                                    ? tr("(unknown)")
                                    : snapshot.runningKernel;
    const bool installsHeaders = operationInstallsKernelHeaders(operation);
    if (!snapshot.runningKernel.isEmpty() && snapshot.kernelHeadersInstalled) {
      addCheck(QStringLiteral("kernel"), tr("Kernel module compatibility"),
               true, false,
               tr("Kernel headers available for %1.").arg(kernelLabel));
    } else if (!snapshot.runningKernel.isEmpty() && installsHeaders &&
               snapshot.kernelHeadersAvailable) {
      addCheck(QStringLiteral("kernel"), tr("Kernel module compatibility"),
               true, false,
               tr("Kernel headers for %1 will be installed with the driver.")
                   .arg(kernelLabel));
    } else if (!snapshot.runningKernel.isEmpty() && installsHeaders &&
               !snapshot.kernelHeadersAvailabilityKnown) {
      // Repositories could not be queried (offline or metadata error). Let
      // the install report the real package-manager error.
      addCheck(QStringLiteral("kernel"), tr("Kernel module compatibility"),
               true, true,
               tr("Kernel headers for %1 will be installed with the driver; "
                  "their availability could not be checked in advance.")
                   .arg(kernelLabel));
    } else if (installsHeaders) {
      addCheck(QStringLiteral("kernel"), tr("Kernel module compatibility"),
               false, false,
               tr("Kernel development headers (kernel-devel) for the running "
                  "kernel %1 are not available in the configured "
                  "repositories. Update the system, restart into the new "
                  "kernel, and then install the driver.")
                   .arg(kernelLabel));
    } else {
      addCheck(QStringLiteral("kernel"), tr("Kernel module compatibility"),
               false, false,
               tr("Kernel development headers (kernel-devel) for running "
                  "kernel %1 were not found. Kernel module compilation "
                  "cannot proceed safely.")
                   .arg(kernelLabel));
    }
  }

  // 6. Secure Boot status (advisory warning, never silently ignored)
  if (operationNeedsKernelBuild(operation)) {
    if (!snapshot.secureBootKnown) {
      addCheck(QStringLiteral("secure_boot"), tr("Secure Boot status"), true,
               true,
               tr("Secure Boot state could not be read. Verify MOK signing "
                  "before rebooting."));
    } else if (snapshot.secureBootEnabled) {
      addCheck(QStringLiteral("secure_boot"), tr("Secure Boot status"), true,
               true,
               tr("Secure Boot is enabled. Ensure the akmods MOK key is "
                  "enrolled before restarting, or the NVIDIA kernel module "
                  "will not load."));
    } else {
      addCheck(QStringLiteral("secure_boot"), tr("Secure Boot status"), true,
               false,
               tr("Secure Boot is disabled; module signing not required."));
    }
  }

  // 7. Sufficient storage space
  if (operationIsInstallOrUpdate(operation) && snapshot.rootFreeMiB >= 0) {
    const bool rootSpaceOk = snapshot.rootFreeMiB >= kMinRootFreeMiB;
    addCheck(QStringLiteral("storage_root"), tr("Root filesystem free space"),
             rootSpaceOk, false,
             rootSpaceOk
                 ? tr("%1 MiB available on /.").arg(snapshot.rootFreeMiB)
                 : tr("Insufficient disk space on / (%1 MiB free, %2 MiB "
                      "required).")
                       .arg(snapshot.rootFreeMiB)
                       .arg(kMinRootFreeMiB));
  }
  if (operationNeedsKernelBuild(operation) && snapshot.bootFreeMiB >= 0) {
    const bool bootSpaceOk = snapshot.bootFreeMiB >= kMinBootFreeMiB;
    addCheck(QStringLiteral("storage_boot"), tr("Boot partition free space"),
             bootSpaceOk, false,
             bootSpaceOk
                 ? tr("%1 MiB available on /boot.").arg(snapshot.bootFreeMiB)
                 : tr("Insufficient disk space on /boot (%1 MiB free, %2 MiB "
                      "required for initramfs).")
                       .arg(snapshot.bootFreeMiB)
                       .arg(kMinBootFreeMiB));
  }

  // 8. Ongoing package operations
  if (operationMutatesPackages(operation)) {
    const bool noConflict = !snapshot.packageManagerBusy;
    addCheck(
        QStringLiteral("package_lock"), tr("Active package manager check"),
        noConflict, false,
        noConflict
            ? tr("No conflicting package operations detected.")
            : (snapshot.packageManagerBusyDetail.isEmpty()
                   ? tr("Another package manager operation is currently in "
                        "progress. Wait for it to finish before starting a "
                        "driver transaction.")
                   : snapshot.packageManagerBusyDetail));
  }

  if (blockingReason) {
    *blockingReason = firstError;
  }
  return checks;
}

bool DriverTransactionManager::tryAcquireConcurrencyLock(QString *reason) {
  QMutexLocker locker(&m_mutex);
  if (m_inProcessActive) {
    if (reason) {
      *reason = tr("Another driver transaction is already in progress.");
    }
    return false;
  }

  QDir().mkpath(m_stateDirectory);
  const QString lockPath =
      QDir(m_stateDirectory)
          .filePath(QStringLiteral("driver-transaction.lock"));
  auto lock = std::make_unique<QLockFile>(lockPath);
  lock->setStaleLockTime(0);
  if (!lock->tryLock(0)) {
    if (reason) {
      *reason = tr("Another ro-Control instance is currently running a driver "
                   "transaction.");
    }
    return false;
  }

  m_lockFile = std::move(lock);
  ++m_reconciliationRevision;
  m_inProcessActive = true;
  return true;
}

void DriverTransactionManager::releaseConcurrencyLock() {
  QMutexLocker locker(&m_mutex);
  m_inProcessActive = false;
  if (m_lockFile) {
    m_lockFile->unlock();
    m_lockFile.reset();
  }
}

bool DriverTransactionManager::isAuthorizationDenied(
    const CommandRunner::Result &res) {
  const QString combined =
      (res.stderr + QLatin1Char('\n') + res.stdout).toLower();
  if (combined.contains(QStringLiteral("not authorized")) ||
      combined.contains(QStringLiteral("authorization failed")) ||
      (combined.contains(QStringLiteral("polkit")) &&
       combined.contains(QStringLiteral("denied")))) {
    return true;
  }
  return res.exitCode == 127 && combined.contains(QStringLiteral(
                                    "error executing command as another user"));
}

bool DriverTransactionManager::isAuthorizationCanceled(
    const CommandRunner::Result &res) {
  const QString combined =
      (res.stderr + QLatin1Char('\n') + res.stdout).toLower();
  if (res.exitCode == 126) {
    return true;
  }
  return combined.contains(QStringLiteral("request dismissed")) ||
         combined.contains(
             QStringLiteral("authentication dialog was dismissed")) ||
         combined.contains(QStringLiteral("dismissed by user"));
}

bool DriverTransactionManager::isNoOpPackageOutput(
    const CommandRunner::Result &res) {
  const QString output =
      (res.stdout + QLatin1Char('\n') + res.stderr).toLower();
  return output.contains(QStringLiteral("nothing to do")) ||
         output.contains(QStringLiteral("no packages marked for upgrade")) ||
         output.contains(QStringLiteral("no packages marked for update")) ||
         output.contains(QStringLiteral("no packages marked for reinstall")) ||
         output.contains(QStringLiteral("package is already installed"));
}

DriverTransactionManager::ErrorCategory
DriverTransactionManager::classifyHelperFailure(
    const CommandRunner::Result &res, Stage failedStage) {
  if (res.exitCode == -3 || res.exitCode == 130) {
    return ErrorCategory::UserCanceled;
  }
  if (res.exitCode == 75 ||
      res.stderr.contains(
          QStringLiteral("another driver transaction is already in progress"),
          Qt::CaseInsensitive)) {
    return ErrorCategory::ConcurrencyBlocked;
  }
  if (isAuthorizationCanceled(res)) {
    return ErrorCategory::AuthorizationCanceled;
  }
  if (isAuthorizationDenied(res)) {
    return ErrorCategory::AuthorizationDenied;
  }

  switch (failedStage) {
  case Stage::RepositorySetup:
  case Stage::PackageTransaction:
    return ErrorCategory::PackageTransactionFailed;
  case Stage::KernelModuleBuild:
    return ErrorCategory::KernelModuleBuildFailed;
  case Stage::InitramfsRebuild:
    return ErrorCategory::InitramfsFailed;
  case Stage::BootConfiguration:
    return ErrorCategory::BootConfigFailed;
  case Stage::PostVerification:
    return ErrorCategory::VerificationFailed;
  default:
    return ErrorCategory::Unknown;
  }
}

QString DriverTransactionManager::buildSystemStateSummary(
    const SystemSnapshot &snapshot, bool partial) const {
  if (partial) {
    if (snapshot.driverPackageInstalled && !snapshot.driverLoaded) {
      return tr(
          "Partial driver state: NVIDIA packages are installed, but the "
          "kernel module or initramfs setup is incomplete or not loaded.");
    }
    return tr("Partial driver state: earlier transaction steps completed, but "
              "a subsequent step failed.");
  }

  if (snapshot.driverLoaded) {
    return snapshot.installedDriverVersion.isEmpty()
               ? tr("NVIDIA driver is installed and active.")
               : tr("NVIDIA driver %1 is installed and active.")
                     .arg(snapshot.installedDriverVersion);
  }
  if (snapshot.driverPackageInstalled) {
    return snapshot.installedDriverVersion.isEmpty()
               ? tr("NVIDIA driver packages are installed (reboot required to "
                    "activate).")
               : tr("NVIDIA driver packages (%1) are installed (reboot "
                    "required to activate).")
                     .arg(snapshot.installedDriverVersion);
  }
  return tr("No NVIDIA driver packages are currently installed.");
}

DriverTransactionManager::TransactionResult
DriverTransactionManager::executeTransaction(
    Operation operation, const QString &targetVersion,
    const QList<CommandRunner::PrivilegedAction> &actions,
    const std::shared_ptr<std::atomic_bool> &cancelRequested,
    const std::function<void(const QString &)> &onProgress,
    bool agreementAccepted, int timeoutMs) {
  TransactionResult result;
  QString lockError;
  if (!tryAcquireConcurrencyLock(&lockError)) {
    result.success = false;
    result.finalStage = Stage::Failed;
    result.errorCategory = ErrorCategory::ConcurrencyBlocked;
    result.message = lockError;
    emitProgressSafe(lockError, onProgress);
    return result;
  }

  // Ensure the concurrency lock is always released when leaving this function.
  struct LockGuard {
    DriverTransactionManager *mgr;
    ~LockGuard() { mgr->releaseConcurrencyLock(); }
  } lockGuard{this};

  SystemProbeFn probeFn;
  ActionExecutorFn execFn;
  {
    QMutexLocker locker(&m_mutex);
    probeFn = m_systemProbe;
    execFn = m_actionExecutor;

    m_transactionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_operation = operation;
    m_targetVersion = targetVersion;
    m_stage = Stage::Preflight;
    m_errorCategory = ErrorCategory::None;
    m_errorMessage.clear();
    m_completedStageIds.clear();
    m_failedStageId.clear();
    m_rebootRequired = false;
    m_partialState = false;
    m_canRetry = false;
    m_safeRollbackAvailable = false;
    m_rollbackNotice.clear();
    m_preflightChecks.clear();
    m_recoveryOptions.clear();
    m_bootId = readBootId();
    persistStateLocked();
  }
  emitStateChangedSafe();
  emitProgressSafe(
      tr("Running preflight checks for %1...").arg(operationToLabel(operation)),
      onProgress);

  // Stage 1: Preflight checks
  const SystemSnapshot preSnapshot = probeFn(operation, targetVersion);
  QString preflightBlockingReason;
  const QList<PreflightCheck> checks = evaluatePreflight(
      operation, preSnapshot, agreementAccepted, &preflightBlockingReason);

  {
    QMutexLocker locker(&m_mutex);
    m_preflightChecks = checks;
    m_bootId = preSnapshot.bootId.isEmpty() ? m_bootId : preSnapshot.bootId;
    m_systemStateSummary = buildSystemStateSummary(preSnapshot, false);
  }

  if (!preflightBlockingReason.isEmpty()) {
    {
      QMutexLocker locker(&m_mutex);
      m_stage = Stage::Failed;
      m_failedStageId = stageToString(Stage::Preflight);
      m_errorCategory = ErrorCategory::PreflightFailed;
      m_errorMessage = preflightBlockingReason;
      m_partialState = false;
      m_canRetry = true;
      m_safeRollbackAvailable = false;
      m_rollbackNotice = tr(
          "No system packages were modified because preflight checks failed.");
      updateRecoveryOptionsLocked();
      persistStateLocked();

      result.success = false;
      result.finalStage = m_stage;
      result.errorCategory = m_errorCategory;
      result.message = m_errorMessage;
      result.failedStageId = m_failedStageId;
      result.completedStageIds = m_completedStageIds;
      result.systemStateSummary = m_systemStateSummary;
    }
    emitStateChangedSafe();
    emitProgressSafe(preflightBlockingReason, onProgress);
    return result;
  }

  {
    QMutexLocker locker(&m_mutex);
    m_completedStageIds.append(stageToString(Stage::Preflight));
    m_stage = Stage::Authorization;
    persistStateLocked();
  }
  emitStateChangedSafe();
  emitProgressSafe(tr("Preflight checks passed. Requesting authorization..."),
                   onProgress);

  // Stage 2: Execute privileged actions with per-step tracking
  Stage currentObservedStage = Stage::Authorization;
  bool anyHelperActionStarted = false;

  ExecutionCallbacks callbacks;
  callbacks.cancelRequested = cancelRequested;
  callbacks.timeoutMs = timeoutMs;
  callbacks.onOutputLine = [this, &onProgress](const QString &line) {
    emitProgressSafe(line, onProgress);
  };
  callbacks.onErrorLine = [this, &onProgress, &currentObservedStage,
                           &anyHelperActionStarted](const QString &line) {
    const QString trimmed = line.trimmed();
    static const QString kActionPrefix =
        QStringLiteral("ro-control-helper: action: ");
    static const QString kActionDonePrefix =
        QStringLiteral("ro-control-helper: action-done: ");
    static const QString kActionFailedPrefix =
        QStringLiteral("ro-control-helper: action-failed: ");

    if (trimmed.startsWith(kActionPrefix)) {
      const QString actionId = trimmed.mid(kActionPrefix.size()).trimmed();
      const Stage st = stageForHelperAction(actionId);
      {
        QMutexLocker locker(&m_mutex);
        if (!anyHelperActionStarted) {
          anyHelperActionStarted = true;
          const QString authId = stageToString(Stage::Authorization);
          if (!m_completedStageIds.contains(authId)) {
            m_completedStageIds.append(authId);
          }
        }
        currentObservedStage = st;
        m_stage = st;
        persistStateLocked();
      }
      emitStateChangedSafe();
      emitProgressSafe(tr("Stage: %1").arg(stageToLabel(st)), onProgress);
      return;
    }

    if (trimmed.startsWith(kActionDonePrefix)) {
      const QString actionId = trimmed.mid(kActionDonePrefix.size()).trimmed();
      const Stage st = stageForHelperAction(actionId);
      const QString stId = stageToString(st);
      {
        QMutexLocker locker(&m_mutex);
        if (!m_completedStageIds.contains(stId)) {
          m_completedStageIds.append(stId);
        }
        persistStateLocked();
      }
      emitStateChangedSafe();
      return;
    }

    if (trimmed.startsWith(kActionFailedPrefix)) {
      const QString rest = trimmed.mid(kActionFailedPrefix.size()).trimmed();
      const QString actionId = rest.section(QLatin1Char(' '), 0, 0);
      const Stage st = stageForHelperAction(actionId);
      {
        QMutexLocker locker(&m_mutex);
        currentObservedStage = st;
        m_failedStageId = stageToString(st);
        persistStateLocked();
      }
      emitStateChangedSafe();
      return;
    }

    emitProgressSafe(line, onProgress);
  };

  const CommandRunner::Result cmdRes = execFn(actions, callbacks);
  RoControl::HardwareProbe::invalidateDriverCaches();
  result.commandResult = cmdRes;

  // Handle execution failure or cancellation
  if (!cmdRes.success()) {
    const SystemSnapshot postFailSnapshot = probeFn(operation, targetVersion);
    {
      QMutexLocker locker(&m_mutex);
      Stage failedStage = currentObservedStage;
      if (!m_failedStageId.isEmpty()) {
        failedStage = stageFromString(m_failedStageId);
      } else if (!anyHelperActionStarted) {
        failedStage = Stage::Authorization;
        m_failedStageId = stageToString(Stage::Authorization);
      } else {
        m_failedStageId = stageToString(failedStage);
      }

      const ErrorCategory cat = classifyHelperFailure(cmdRes, failedStage);
      m_errorCategory = cat;

      const bool packagesCompleted = m_completedStageIds.contains(
          stageToString(Stage::PackageTransaction));
      const bool laterStageFailed = failedStage == Stage::KernelModuleBuild ||
                                    failedStage == Stage::InitramfsRebuild ||
                                    failedStage == Stage::BootConfiguration;
      m_partialState = packagesCompleted && laterStageFailed;

      if (cat == ErrorCategory::UserCanceled) {
        m_stage = m_partialState ? Stage::PartialFailure : Stage::Canceled;
        m_errorMessage =
            m_partialState
                ? tr("Operation was canceled after package changes completed "
                     "(stopped at %1). Review recovery options before "
                     "restarting.")
                      .arg(stageToLabel(failedStage))
                : tr("Operation canceled by user.");
      } else if (cat == ErrorCategory::ConcurrencyBlocked) {
        m_stage = Stage::Failed;
        m_partialState = false;
        m_errorMessage =
            tr("Another user or process is already running a driver "
               "transaction. Wait for it to finish before retrying.");
      } else if (cat == ErrorCategory::AuthorizationCanceled) {
        m_stage = Stage::Canceled;
        m_errorMessage =
            tr("Authorization was canceled. No system changes were made.");
      } else if (cat == ErrorCategory::AuthorizationDenied) {
        m_stage = Stage::Failed;
        m_errorMessage =
            tr("Authorization was denied by PolicyKit. No system changes were "
               "made.");
      } else {
        m_stage = m_partialState ? Stage::PartialFailure : Stage::Failed;
        const QString detail = !cmdRes.stderr.trimmed().isEmpty()
                                   ? cmdRes.stderr.trimmed()
                                   : cmdRes.stdout.trimmed();
        m_errorMessage =
            tr("%1 failed at stage \"%2\"%3")
                .arg(operationToLabel(operation), stageToLabel(failedStage),
                     detail.isEmpty() ? QString()
                                      : QStringLiteral(": ") + detail);
      }

      m_systemStateSummary =
          buildSystemStateSummary(postFailSnapshot, m_partialState);
      m_canRetry = true;
      m_safeRollbackAvailable = false;
      if (m_partialState) {
        m_rollbackNotice = tr(
            "Automatic rollback is not performed because driver packages were "
            "already modified and cannot be safely reverted without "
            "verification. Choose Retry (Resume) to finish kernel module and "
            "initramfs preparation, or run Deep Clean after confirmation.");
      } else if (packagesCompleted ||
                 failedStage == Stage::PackageTransaction) {
        m_rollbackNotice = tr(
            "Automatic package rollback is not applied because partial DNF/RPM "
            "state cannot be safely verified automatically. Retry the "
            "operation or run Deep Clean if needed.");
      } else {
        m_rollbackNotice =
            tr("No driver packages were modified before failure.");
      }

      updateRecoveryOptionsLocked();
      persistStateLocked();

      result.success = false;
      result.partialFailure = m_partialState;
      result.finalStage = m_stage;
      result.errorCategory = m_errorCategory;
      result.message = m_errorMessage;
      result.failedStageId = m_failedStageId;
      result.completedStageIds = m_completedStageIds;
      result.systemStateSummary = m_systemStateSummary;
    }
    emitStateChangedSafe();
    emitProgressSafe(result.message, onProgress);
    return result;
  }

  // Mark all stages in the action list as completed if the helper ran without
  // explicit per-action markers (e.g., simplified test executor).
  {
    QMutexLocker locker(&m_mutex);
    const QString authId = stageToString(Stage::Authorization);
    if (!m_completedStageIds.contains(authId)) {
      m_completedStageIds.append(authId);
    }
    for (const auto &act : actions) {
      const QString stId = stageToString(stageForHelperAction(act.action));
      if (!m_completedStageIds.contains(stId)) {
        m_completedStageIds.append(stId);
      }
    }
    m_stage = Stage::PostVerification;
    persistStateLocked();
  }
  emitStateChangedSafe();
  emitProgressSafe(tr("Verifying system state after driver operation..."),
                   onProgress);

  // Stage 3: Post-operation verification (NEVER report success before this!)
  // Invalidate shared driver/RPM/module caches so post-verification and
  // subsequent detector/updater calls observe the freshly modified system.
  RoControl::HardwareProbe::invalidateDriverCaches();
  const SystemSnapshot postSnapshot = probeFn(operation, targetVersion);
  const bool noOpUpdate = (operation == Operation::UpdateDriver ||
                           operation == Operation::SwitchVersion) &&
                          isNoOpPackageOutput(cmdRes);

  bool verifiedOk = true;
  QString verifyError;
  if (operationIsInstallOrUpdate(operation) ||
      operation == Operation::RebuildKernelModules) {
    if (!postSnapshot.driverPackageInstalled && !postSnapshot.driverLoaded) {
      verifiedOk = false;
      verifyError = tr("Post-operation verification failed: NVIDIA driver "
                       "packages were not detected after the transaction.");
    }
  } else if (operation == Operation::RemoveDriver ||
             operation == Operation::DeepClean) {
    if (postSnapshot.driverPackageInstalled) {
      verifiedOk = false;
      verifyError = tr("Post-operation verification failed: NVIDIA driver "
                       "packages are still present after removal.");
    }
  }

  if (!verifiedOk) {
    {
      QMutexLocker locker(&m_mutex);
      m_stage = Stage::PartialFailure;
      m_failedStageId = stageToString(Stage::PostVerification);
      m_errorCategory = ErrorCategory::VerificationFailed;
      m_errorMessage = verifyError;
      m_partialState = true;
      m_canRetry = true;
      m_safeRollbackAvailable = false;
      m_rollbackNotice =
          tr("Post-operation verification did not confirm the expected driver "
             "state. Automatic rollback is disabled; review system state and "
             "choose a confirmed recovery action.");
      m_systemStateSummary = buildSystemStateSummary(postSnapshot, true);
      updateRecoveryOptionsLocked();
      persistStateLocked();

      result.success = false;
      result.partialFailure = true;
      result.finalStage = m_stage;
      result.errorCategory = m_errorCategory;
      result.message = m_errorMessage;
      result.failedStageId = m_failedStageId;
      result.completedStageIds = m_completedStageIds;
      result.systemStateSummary = m_systemStateSummary;
    }
    emitStateChangedSafe();
    emitProgressSafe(verifyError, onProgress);
    return result;
  }

  // Verified success!
  const bool needsReboot =
      !noOpUpdate && (operationIsInstallOrUpdate(operation) ||
                      operation == Operation::RebuildKernelModules ||
                      ((operation == Operation::RemoveDriver ||
                        operation == Operation::DeepClean) &&
                       postSnapshot.driverLoaded));

  {
    QMutexLocker locker(&m_mutex);
    m_completedStageIds.append(stageToString(Stage::PostVerification));
    m_rebootRequired = needsReboot;
    m_partialState = false;
    m_canRetry = false;
    m_failedStageId.clear();
    m_errorCategory = ErrorCategory::None;
    m_errorMessage.clear();
    m_rollbackNotice.clear();
    m_stage = needsReboot ? Stage::CompletedRebootRequired : Stage::Completed;
    m_systemStateSummary = buildSystemStateSummary(postSnapshot, false);
    m_bootId = postSnapshot.bootId.isEmpty() ? m_bootId : postSnapshot.bootId;
    updateRecoveryOptionsLocked();
    persistStateLocked();

    result.success = true;
    result.noChange = noOpUpdate;
    result.rebootRequired = needsReboot;
    result.finalStage = m_stage;
    result.completedStageIds = m_completedStageIds;
    result.systemStateSummary = m_systemStateSummary;
    result.message =
        noOpUpdate
            ? tr("Driver is already at the requested version.")
            : (needsReboot
                   ? tr("%1 completed and verified. Please restart the system "
                        "to activate the driver.")
                         .arg(operationToLabel(operation))
                   : tr("%1 completed and verified.")
                         .arg(operationToLabel(operation)));
  }
  emitStateChangedSafe();
  emitProgressSafe(result.message, onProgress);
  return result;
}

DriverTransactionManager::Reconciliation
DriverTransactionManager::reconciliation() const {
  QMutexLocker locker(&m_mutex);
  if (m_inProcessActive ||
      (m_stage != Stage::Idle && m_stage != Stage::CompletedRebootRequired &&
       m_stage != Stage::PartialFailure))
    return {};
  return {m_systemProbe,   m_operation, m_stage,
          m_targetVersion, m_bootId,    m_reconciliationRevision};
}

void DriverTransactionManager::reconcileWithSystem() {
  const auto request = reconciliation();
  if (request.probe)
    applyReconciliation(
        request, request.probe(request.operation, request.targetVersion));
}

void DriverTransactionManager::reconcileWithSystemAsync() {
  if (m_reconciliationPending) {
    m_reconciliationQueued = true;
    return;
  }
  const auto request = reconciliation();
  if (!request.probe)
    return;

  m_reconciliationPending = true;
  emit reconciliationPendingChanged();
  auto *watcher = new QFutureWatcher<SystemSnapshot>(this);
  connect(watcher, &QFutureWatcher<SystemSnapshot>::finished, this,
          [this, watcher, request] {
            m_reconciliationPending = false;
            watcher->deleteLater();
            applyReconciliation(request, watcher->result());
            if (std::exchange(m_reconciliationQueued, false))
              reconcileWithSystemAsync();
            if (!m_reconciliationPending)
              emit reconciliationPendingChanged();
          });
  watcher->setFuture(QtConcurrent::run([request] {
    return request.probe(request.operation, request.targetVersion);
  }));
}

void DriverTransactionManager::applyReconciliation(
    const Reconciliation &request, const SystemSnapshot &snapshot) {
  const Operation op = request.operation;
  const Stage stage = request.stage;
  const QString &persistedBootId = request.bootId;
  const QString currentBootId =
      snapshot.bootId.isEmpty() ? readBootId() : snapshot.bootId;
  const bool rebootedSinceTransaction = !persistedBootId.isEmpty() &&
                                        !currentBootId.isEmpty() &&
                                        persistedBootId != currentBootId;

  bool changed = false;
  {
    QMutexLocker locker(&m_mutex);
    if (m_inProcessActive || request.revision != m_reconciliationRevision ||
        stage != m_stage || op != m_operation ||
        request.targetVersion != m_targetVersion || persistedBootId != m_bootId)
      return;

    if (stage == Stage::CompletedRebootRequired && rebootedSinceTransaction) {
      if (operationIsInstallOrUpdate(op) ||
          op == Operation::RebuildKernelModules) {
        if (snapshot.driverLoaded) {
          m_stage = Stage::Completed;
          m_rebootRequired = false;
          m_partialState = false;
          m_errorCategory = ErrorCategory::None;
          m_errorMessage.clear();
          m_systemStateSummary = buildSystemStateSummary(snapshot, false);
          m_bootId = currentBootId;
          updateRecoveryOptionsLocked();
          persistStateLocked();
          changed = true;
        } else if (snapshot.driverPackageInstalled) {
          m_stage = Stage::PartialFailure;
          m_rebootRequired = false;
          m_partialState = true;
          m_failedStageId = stageToString(Stage::PostVerification);
          m_errorCategory = ErrorCategory::VerificationFailed;
          m_errorMessage =
              snapshot.secureBootEnabled
                  ? tr("System restarted, but the NVIDIA kernel module did not "
                       "load. Secure Boot is enabled — verify MOK enrollment "
                       "or rebuild kernel modules.")
                  : tr("System restarted, but the NVIDIA kernel module did not "
                       "load. Rebuilding kernel modules and initramfs is "
                       "recommended.");
          m_canRetry = true;
          m_safeRollbackAvailable = false;
          m_rollbackNotice = tr(
              "Automatic rollback is not performed after reboot. Use Rebuild "
              "Kernel Modules or Deep Clean with your confirmation.");
          m_systemStateSummary = buildSystemStateSummary(snapshot, true);
          m_bootId = currentBootId;
          updateRecoveryOptionsLocked();
          persistStateLocked();
          changed = true;
        }
      } else if (op == Operation::RemoveDriver || op == Operation::DeepClean) {
        if (!snapshot.driverLoaded && !snapshot.driverPackageInstalled) {
          m_stage = Stage::Completed;
          m_rebootRequired = false;
          m_partialState = false;
          m_systemStateSummary = buildSystemStateSummary(snapshot, false);
          m_bootId = currentBootId;
          updateRecoveryOptionsLocked();
          persistStateLocked();
          changed = true;
        }
      }
    } else if (stage == Stage::PartialFailure) {
      m_systemStateSummary = buildSystemStateSummary(snapshot, true);
      updateRecoveryOptionsLocked();
      changed = true;
    } else if (stage == Stage::Idle &&
               snapshot.installedDriverSource == QStringLiteral("mixed")) {
      m_stage = Stage::PartialFailure;
      m_partialState = true;
      m_errorCategory = ErrorCategory::VerificationFailed;
      m_errorMessage = tr("Mixed proprietary and open NVIDIA driver packages "
                          "were detected on the system.");
      m_canRetry = false;
      m_safeRollbackAvailable = false;
      m_rollbackNotice = tr("Automatic rollback is not available for mixed "
                            "driver packages. Run Deep Clean after "
                            "confirmation.");
      m_systemStateSummary = buildSystemStateSummary(snapshot, true);
      updateRecoveryOptionsLocked();
      changed = true;
    }
  }

  if (changed) {
    emitStateChangedSafe();
  }
}

void DriverTransactionManager::dismissStatus() {
  {
    QMutexLocker locker(&m_mutex);
    if (m_inProcessActive) {
      return;
    }
    ++m_reconciliationRevision;
    m_stage = Stage::Idle;
    m_operation = Operation::None;
    m_targetVersion.clear();
    m_errorCategory = ErrorCategory::None;
    m_errorMessage.clear();
    m_completedStageIds.clear();
    m_failedStageId.clear();
    m_rebootRequired = false;
    m_partialState = false;
    m_canRetry = false;
    m_safeRollbackAvailable = false;
    m_rollbackNotice.clear();
    m_preflightChecks.clear();
    m_recoveryOptions.clear();
    persistStateLocked();
  }
  emitStateChangedSafe();
}

bool DriverTransactionManager::shouldResumeFromKernelRebuild() const {
  QMutexLocker locker(&m_mutex);
  if (!m_partialState) {
    return false;
  }
  const bool pkgDone =
      m_completedStageIds.contains(stageToString(Stage::PackageTransaction));
  const Stage failed = stageFromString(m_failedStageId);
  return pkgDone && (failed == Stage::KernelModuleBuild ||
                     failed == Stage::InitramfsRebuild ||
                     failed == Stage::BootConfiguration ||
                     failed == Stage::PostVerification);
}

DriverTransactionManager::Operation
DriverTransactionManager::recommendedRetryOperation() const {
  if (shouldResumeFromKernelRebuild()) {
    return Operation::RebuildKernelModules;
  }
  QMutexLocker locker(&m_mutex);
  return m_operation;
}

void DriverTransactionManager::updateRecoveryOptionsLocked() {
  m_recoveryOptions.clear();

  if (m_stage == Stage::CompletedRebootRequired) {
    m_recoveryOptions.append(
        {QStringLiteral("restart"), tr("Restart Now"),
         tr("Restart the system to activate the newly prepared NVIDIA driver."),
         true, true});
    return;
  }

  if (m_stage == Stage::PartialFailure) {
    if (m_completedStageIds.contains(
            stageToString(Stage::PackageTransaction)) ||
        m_failedStageId == stageToString(Stage::KernelModuleBuild) ||
        m_failedStageId == stageToString(Stage::InitramfsRebuild) ||
        m_failedStageId == stageToString(Stage::PostVerification)) {
      m_recoveryOptions.append(
          {QStringLiteral("rebuild_kernel_modules"),
           tr("Rebuild Kernel Modules & Initramfs"),
           tr("Resume from kernel module compilation and initramfs generation "
              "without reinstalling packages."),
           true, true});
    }
    m_recoveryOptions.append(
        {QStringLiteral("deep_clean"), tr("Run Deep Clean"),
         tr("Remove partial NVIDIA driver packages and clear DNF metadata so "
            "you can start cleanly."),
         true, false});
    return;
  }

  if (m_stage == Stage::Failed || m_stage == Stage::Canceled) {
    if (m_canRetry && m_operation != Operation::None) {
      m_recoveryOptions.append({QStringLiteral("retry"), tr("Retry Operation"),
                                tr("Re-run preflight checks and retry %1.")
                                    .arg(operationToLabel(m_operation)),
                                true, true});
    }
    if (m_errorCategory == ErrorCategory::PackageTransactionFailed ||
        m_errorCategory == ErrorCategory::KernelModuleBuildFailed ||
        m_errorCategory == ErrorCategory::InitramfsFailed) {
      m_recoveryOptions.append(
          {QStringLiteral("deep_clean"), tr("Run Deep Clean"),
           tr("Clear partial NVIDIA packages and cached DNF metadata."), true,
           false});
    }
  }
}

bool DriverTransactionManager::persistStateLocked() {
  if (m_stateDirectory.isEmpty() || !QDir().mkpath(m_stateDirectory)) {
    m_lastPersistenceOk = false;
    return false;
  }
  const QString path =
      QDir(m_stateDirectory)
          .filePath(QStringLiteral("driver-transaction-state.json"));

  QJsonObject obj;
  obj.insert(QStringLiteral("version"), 1);
  obj.insert(QStringLiteral("transactionId"), m_transactionId);
  obj.insert(QStringLiteral("operation"), operationToString(m_operation));
  obj.insert(QStringLiteral("targetVersion"), m_targetVersion);
  obj.insert(QStringLiteral("stage"), stageToString(m_stage));
  obj.insert(QStringLiteral("errorCategory"),
             errorCategoryToString(m_errorCategory));
  obj.insert(QStringLiteral("errorMessage"), m_errorMessage);
  obj.insert(QStringLiteral("completedStages"),
             QJsonArray::fromStringList(m_completedStageIds));
  obj.insert(QStringLiteral("failedStage"), m_failedStageId);
  obj.insert(QStringLiteral("systemStateSummary"), m_systemStateSummary);
  obj.insert(QStringLiteral("bootId"), m_bootId);
  obj.insert(QStringLiteral("rebootRequired"), m_rebootRequired);
  obj.insert(QStringLiteral("partialState"), m_partialState);
  obj.insert(QStringLiteral("canRetry"), m_canRetry);
  obj.insert(QStringLiteral("safeRollbackAvailable"), m_safeRollbackAvailable);
  obj.insert(QStringLiteral("rollbackNotice"), m_rollbackNotice);
  obj.insert(QStringLiteral("updatedAtUtc"),
             QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    m_lastPersistenceOk = false;
    return false;
  }
  const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
  if (file.write(payload) != payload.size()) {
    file.cancelWriting();
    m_lastPersistenceOk = false;
    return false;
  }
  const bool committed = file.commit();
  m_lastPersistenceOk = committed;
  return committed;
}

void DriverTransactionManager::loadPersistedState() {
  QMutexLocker locker(&m_mutex);
  const QString path =
      QDir(m_stateDirectory)
          .filePath(QStringLiteral("driver-transaction-state.json"));
  QFile file(path);
  if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
    return;
  }

  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) {
    return;
  }

  const QJsonObject obj = doc.object();
  m_transactionId = obj.value(QStringLiteral("transactionId")).toString();
  m_operation =
      operationFromString(obj.value(QStringLiteral("operation")).toString());
  m_targetVersion = obj.value(QStringLiteral("targetVersion")).toString();
  m_stage = stageFromString(obj.value(QStringLiteral("stage")).toString());
  m_errorCategory = errorCategoryFromString(
      obj.value(QStringLiteral("errorCategory")).toString());
  m_errorMessage = obj.value(QStringLiteral("errorMessage")).toString();
  m_failedStageId = obj.value(QStringLiteral("failedStage")).toString();
  m_systemStateSummary =
      obj.value(QStringLiteral("systemStateSummary")).toString();
  m_bootId = obj.value(QStringLiteral("bootId")).toString();
  m_rebootRequired = obj.value(QStringLiteral("rebootRequired")).toBool(false);
  m_partialState = obj.value(QStringLiteral("partialState")).toBool(false);
  m_canRetry = obj.value(QStringLiteral("canRetry")).toBool(false);
  m_safeRollbackAvailable =
      obj.value(QStringLiteral("safeRollbackAvailable")).toBool(false);
  m_rollbackNotice = obj.value(QStringLiteral("rollbackNotice")).toString();

  m_completedStageIds.clear();
  const QJsonArray arr = obj.value(QStringLiteral("completedStages")).toArray();
  for (const QJsonValue &val : arr) {
    if (val.isString()) {
      m_completedStageIds.append(val.toString());
    }
  }

  // If the app crashed mid-transaction (in-progress stage persisted), treat as
  // an interrupted partial/failed state rather than falsely claiming active.
  if (m_stage == Stage::Preflight || m_stage == Stage::Authorization ||
      m_stage == Stage::RepositorySetup ||
      m_stage == Stage::PackageTransaction ||
      m_stage == Stage::KernelModuleBuild ||
      m_stage == Stage::InitramfsRebuild ||
      m_stage == Stage::BootConfiguration ||
      m_stage == Stage::PostVerification) {
    m_failedStageId = stageToString(m_stage);
    m_partialState =
        m_completedStageIds.contains(stageToString(Stage::PackageTransaction));
    m_stage = m_partialState ? Stage::PartialFailure : Stage::Failed;
    m_errorCategory = ErrorCategory::Unknown;
    m_errorMessage =
        tr("A previous driver transaction was interrupted during stage \"%1\".")
            .arg(stageToLabel(stageFromString(m_failedStageId)));
    m_canRetry = true;
    m_safeRollbackAvailable = false;
    m_rollbackNotice =
        tr("Previous operation ended unexpectedly. Review system status and "
           "choose a safe recovery action.");
  }

  updateRecoveryOptionsLocked();
}

void DriverTransactionManager::emitStateChangedSafe() {
  QMetaObject::invokeMethod(
      this, [this]() { emit stateChanged(); }, Qt::AutoConnection);
}

void DriverTransactionManager::emitProgressSafe(
    const QString &message,
    const std::function<void(const QString &)> &onProgress) {
  if (onProgress) {
    onProgress(message);
  }
  QMetaObject::invokeMethod(
      this, [this, message]() { emit progressMessage(message); },
      Qt::AutoConnection);
}

QString DriverTransactionManager::operationToString(Operation op) {
  switch (op) {
  case Operation::InstallProprietary:
    return QStringLiteral("install_proprietary");
  case Operation::InstallOpenSource:
    return QStringLiteral("install_open_source");
  case Operation::UpdateDriver:
    return QStringLiteral("update_driver");
  case Operation::SwitchVersion:
    return QStringLiteral("switch_version");
  case Operation::RemoveDriver:
    return QStringLiteral("remove_driver");
  case Operation::DeepClean:
    return QStringLiteral("deep_clean");
  case Operation::RebuildKernelModules:
    return QStringLiteral("rebuild_kernel_modules");
  case Operation::None:
  default:
    return QStringLiteral("none");
  }
}

DriverTransactionManager::Operation
DriverTransactionManager::operationFromString(const QString &id) {
  if (id == QStringLiteral("install_proprietary")) {
    return Operation::InstallProprietary;
  }
  if (id == QStringLiteral("install_open_source")) {
    return Operation::InstallOpenSource;
  }
  if (id == QStringLiteral("update_driver")) {
    return Operation::UpdateDriver;
  }
  if (id == QStringLiteral("switch_version")) {
    return Operation::SwitchVersion;
  }
  if (id == QStringLiteral("remove_driver")) {
    return Operation::RemoveDriver;
  }
  if (id == QStringLiteral("deep_clean")) {
    return Operation::DeepClean;
  }
  if (id == QStringLiteral("rebuild_kernel_modules")) {
    return Operation::RebuildKernelModules;
  }
  return Operation::None;
}

QString DriverTransactionManager::operationToLabel(Operation op) {
  switch (op) {
  case Operation::InstallProprietary:
    return tr("Proprietary Driver Installation");
  case Operation::InstallOpenSource:
    return tr("Open Kernel Modules Installation");
  case Operation::UpdateDriver:
    return tr("Driver Update");
  case Operation::SwitchVersion:
    return tr("Driver Version Switch");
  case Operation::RemoveDriver:
    return tr("Driver Removal");
  case Operation::DeepClean:
    return tr("Driver Deep Clean");
  case Operation::RebuildKernelModules:
    return tr("Kernel Module & Initramfs Rebuild");
  case Operation::None:
  default:
    return tr("Idle");
  }
}

QString DriverTransactionManager::stageToString(Stage stage) {
  switch (stage) {
  case Stage::Preflight:
    return QStringLiteral("preflight");
  case Stage::Authorization:
    return QStringLiteral("authorization");
  case Stage::RepositorySetup:
    return QStringLiteral("repository_setup");
  case Stage::PackageTransaction:
    return QStringLiteral("package_transaction");
  case Stage::KernelModuleBuild:
    return QStringLiteral("kernel_module_build");
  case Stage::InitramfsRebuild:
    return QStringLiteral("initramfs_rebuild");
  case Stage::BootConfiguration:
    return QStringLiteral("boot_configuration");
  case Stage::PostVerification:
    return QStringLiteral("post_verification");
  case Stage::Completed:
    return QStringLiteral("completed");
  case Stage::CompletedRebootRequired:
    return QStringLiteral("completed_reboot_required");
  case Stage::Failed:
    return QStringLiteral("failed");
  case Stage::PartialFailure:
    return QStringLiteral("partial_failure");
  case Stage::Canceled:
    return QStringLiteral("canceled");
  case Stage::Idle:
  default:
    return QStringLiteral("idle");
  }
}

DriverTransactionManager::Stage
DriverTransactionManager::stageFromString(const QString &id) {
  if (id == QStringLiteral("preflight")) {
    return Stage::Preflight;
  }
  if (id == QStringLiteral("authorization")) {
    return Stage::Authorization;
  }
  if (id == QStringLiteral("repository_setup")) {
    return Stage::RepositorySetup;
  }
  if (id == QStringLiteral("package_transaction")) {
    return Stage::PackageTransaction;
  }
  if (id == QStringLiteral("kernel_module_build")) {
    return Stage::KernelModuleBuild;
  }
  if (id == QStringLiteral("initramfs_rebuild")) {
    return Stage::InitramfsRebuild;
  }
  if (id == QStringLiteral("boot_configuration")) {
    return Stage::BootConfiguration;
  }
  if (id == QStringLiteral("post_verification")) {
    return Stage::PostVerification;
  }
  if (id == QStringLiteral("completed")) {
    return Stage::Completed;
  }
  if (id == QStringLiteral("completed_reboot_required")) {
    return Stage::CompletedRebootRequired;
  }
  if (id == QStringLiteral("failed")) {
    return Stage::Failed;
  }
  if (id == QStringLiteral("partial_failure")) {
    return Stage::PartialFailure;
  }
  if (id == QStringLiteral("canceled")) {
    return Stage::Canceled;
  }
  return Stage::Idle;
}

QString DriverTransactionManager::stageToLabel(Stage stage) {
  switch (stage) {
  case Stage::Preflight:
    return tr("Preflight Checks");
  case Stage::Authorization:
    return tr("Authorization");
  case Stage::RepositorySetup:
    return tr("Repository Setup");
  case Stage::PackageTransaction:
    return tr("Package Transaction");
  case Stage::KernelModuleBuild:
    return tr("Kernel Module Build");
  case Stage::InitramfsRebuild:
    return tr("Initramfs Preparation");
  case Stage::BootConfiguration:
    return tr("Boot & Wayland Configuration");
  case Stage::PostVerification:
    return tr("Post-Operation Verification");
  case Stage::Completed:
    return tr("Completed");
  case Stage::CompletedRebootRequired:
    return tr("Completed (Restart Required)");
  case Stage::Failed:
    return tr("Failed");
  case Stage::PartialFailure:
    return tr("Partial Failure — Recovery Required");
  case Stage::Canceled:
    return tr("Canceled");
  case Stage::Idle:
  default:
    return tr("Ready");
  }
}

DriverTransactionManager::Stage
DriverTransactionManager::stageForHelperAction(const QString &actionId) {
  if (actionId == QStringLiteral("nvidia-enable-rpmfusion")) {
    return Stage::RepositorySetup;
  }
  if (actionId == QStringLiteral("nvidia-install-proprietary") ||
      actionId == QStringLiteral("nvidia-install-open") ||
      actionId == QStringLiteral("nvidia-update-driver") ||
      actionId == QStringLiteral("nvidia-remove-driver") ||
      actionId == QStringLiteral("nvidia-deep-clean")) {
    return Stage::PackageTransaction;
  }
  if (actionId == QStringLiteral("nvidia-build-akmods")) {
    return Stage::KernelModuleBuild;
  }
  if (actionId == QStringLiteral("nvidia-rebuild-initramfs")) {
    return Stage::InitramfsRebuild;
  }
  if (actionId == QStringLiteral("nvidia-install-wayland-support") ||
      actionId == QStringLiteral("nvidia-configure-boot-args")) {
    return Stage::BootConfiguration;
  }
  return Stage::PackageTransaction;
}

QString DriverTransactionManager::errorCategoryToString(ErrorCategory cat) {
  switch (cat) {
  case ErrorCategory::PreflightFailed:
    return QStringLiteral("preflight_failed");
  case ErrorCategory::AuthorizationDenied:
    return QStringLiteral("authorization_denied");
  case ErrorCategory::AuthorizationCanceled:
    return QStringLiteral("authorization_canceled");
  case ErrorCategory::UserCanceled:
    return QStringLiteral("user_canceled");
  case ErrorCategory::PackageTransactionFailed:
    return QStringLiteral("package_transaction_failed");
  case ErrorCategory::KernelModuleBuildFailed:
    return QStringLiteral("kernel_module_build_failed");
  case ErrorCategory::InitramfsFailed:
    return QStringLiteral("initramfs_failed");
  case ErrorCategory::BootConfigFailed:
    return QStringLiteral("boot_config_failed");
  case ErrorCategory::VerificationFailed:
    return QStringLiteral("verification_failed");
  case ErrorCategory::ConcurrencyBlocked:
    return QStringLiteral("concurrency_blocked");
  case ErrorCategory::Unknown:
    return QStringLiteral("unknown");
  case ErrorCategory::None:
  default:
    return QStringLiteral("none");
  }
}

DriverTransactionManager::ErrorCategory
DriverTransactionManager::errorCategoryFromString(const QString &id) {
  if (id == QStringLiteral("preflight_failed")) {
    return ErrorCategory::PreflightFailed;
  }
  if (id == QStringLiteral("authorization_denied")) {
    return ErrorCategory::AuthorizationDenied;
  }
  if (id == QStringLiteral("authorization_canceled")) {
    return ErrorCategory::AuthorizationCanceled;
  }
  if (id == QStringLiteral("user_canceled")) {
    return ErrorCategory::UserCanceled;
  }
  if (id == QStringLiteral("package_transaction_failed")) {
    return ErrorCategory::PackageTransactionFailed;
  }
  if (id == QStringLiteral("kernel_module_build_failed")) {
    return ErrorCategory::KernelModuleBuildFailed;
  }
  if (id == QStringLiteral("initramfs_failed")) {
    return ErrorCategory::InitramfsFailed;
  }
  if (id == QStringLiteral("boot_config_failed")) {
    return ErrorCategory::BootConfigFailed;
  }
  if (id == QStringLiteral("verification_failed")) {
    return ErrorCategory::VerificationFailed;
  }
  if (id == QStringLiteral("concurrency_blocked")) {
    return ErrorCategory::ConcurrencyBlocked;
  }
  if (id == QStringLiteral("unknown")) {
    return ErrorCategory::Unknown;
  }
  return ErrorCategory::None;
}

} // namespace RoControl
