#pragma once

#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <atomic>
#include <functional>
#include <memory>

#include "system/commandrunner.h"

class QLockFile;

namespace RoControl {

class DriverTransactionManager : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool reconciliationPending READ reconciliationPending NOTIFY
                 reconciliationPendingChanged)

  Q_PROPERTY(bool active READ active NOTIFY stateChanged)
  Q_PROPERTY(bool hasVisibleStatus READ hasVisibleStatus NOTIFY stateChanged)
  Q_PROPERTY(QString operation READ operationId NOTIFY stateChanged)
  Q_PROPERTY(QString operationLabel READ operationLabel NOTIFY stateChanged)
  Q_PROPERTY(QString stage READ stageId NOTIFY stateChanged)
  Q_PROPERTY(QString stageLabel READ stageLabel NOTIFY stateChanged)
  Q_PROPERTY(QString statusTone READ statusTone NOTIFY stateChanged)
  Q_PROPERTY(int progressPercent READ progressPercent NOTIFY stateChanged)
  Q_PROPERTY(
      QStringList completedStages READ completedStageLabels NOTIFY stateChanged)
  Q_PROPERTY(
      QStringList completedStageIds READ completedStageIds NOTIFY stateChanged)
  Q_PROPERTY(QString failedStage READ failedStageId NOTIFY stateChanged)
  Q_PROPERTY(QString failedStageLabel READ failedStageLabel NOTIFY stateChanged)
  Q_PROPERTY(QString errorCategory READ errorCategoryId NOTIFY stateChanged)
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged)
  Q_PROPERTY(
      QString systemStateSummary READ systemStateSummary NOTIFY stateChanged)
  Q_PROPERTY(bool rebootRequired READ rebootRequired NOTIFY stateChanged)
  Q_PROPERTY(bool partialState READ partialState NOTIFY stateChanged)
  Q_PROPERTY(bool canRetry READ canRetry NOTIFY stateChanged)
  Q_PROPERTY(
      bool safeRollbackAvailable READ safeRollbackAvailable NOTIFY stateChanged)
  Q_PROPERTY(QString rollbackNotice READ rollbackNotice NOTIFY stateChanged)
  Q_PROPERTY(
      QVariantList preflightChecks READ preflightChecks NOTIFY stateChanged)
  Q_PROPERTY(
      QVariantList recoveryOptions READ recoveryOptions NOTIFY stateChanged)

public:
  enum class Operation {
    None,
    InstallDriver,
    UpdateDriver,
    SwitchVersion,
    RemoveDriver,
    DeepClean,
    RebuildKernelModules,
  };
  Q_ENUM(Operation)

  enum class Stage {
    Idle,
    Preflight,
    Authorization,
    RepositorySetup,
    PackageTransaction,
    KernelModuleBuild,
    InitramfsRebuild,
    BootConfiguration,
    PostVerification,
    Completed,
    CompletedRebootRequired,
    Failed,
    PartialFailure,
    Canceled,
  };
  Q_ENUM(Stage)

  enum class ErrorCategory {
    None,
    PreflightFailed,
    AuthorizationDenied,
    AuthorizationCanceled,
    UserCanceled,
    PackageTransactionFailed,
    KernelModuleBuildFailed,
    InitramfsFailed,
    BootConfigFailed,
    VerificationFailed,
    SecureBootBlocked,
    ConcurrencyBlocked,
    Unknown,
  };
  Q_ENUM(ErrorCategory)

  struct PreflightCheck {
    QString id;
    QString label;
    bool passed = false;
    bool warning = false;
    QString detail;
  };

  struct RecoveryOption {
    QString id;
    QString label;
    QString description;
    bool requiresConfirmation = true;
    bool recommended = false;
  };

  struct SystemSnapshot {
    QString fedoraRelease;
    bool distroSupported = false;
    QString architectureSupportMessage;
    bool gpuFound = false;
    bool driverPackageInstalled = false;
    bool driverLoaded = false;
    // NvidiaSupport::branchId of the branch this system's GPU needs, and of
    // the installed one (empty when no driver is installed).
    QString requiredBranch = QStringLiteral("unknown");
    QString installedBranch;
    QString installedPackageVersion;
    // The kernel that starts next. The driver is built for that one.
    QString bootKernel;
    bool kernelModuleBuilt = false;
    QString secureBootKeyState = QStringLiteral("unknown");
    QString installedDriverVersion;
    QString sessionType = QStringLiteral("unknown");
    QString sessionSource;
    // kernel-devel for that kernel: installed, or offered by the repositories.
    // The operations that build the driver install it when it is missing.
    bool kernelHeadersInstalled = false;
    bool kernelHeadersAvailable = false;
    bool kernelHeadersAvailabilityKnown = false;
    bool dnfAvailable = false;
    bool rpmAvailable = false;
    bool packageAvailable = true;
    bool secureBootKnown = false;
    bool secureBootEnabled = false;
    qint64 rootFreeMiB = -1;
    bool packageManagerBusy = false;
    QString packageManagerBusyDetail;
    QString bootId;
  };

  struct ExecutionCallbacks {
    std::function<void(const QString &)> onOutputLine;
    std::function<void(const QString &)> onErrorLine;
    std::shared_ptr<std::atomic_bool> cancelRequested;
    int timeoutMs = -1;
  };

  struct TransactionResult {
    bool success = false;
    bool rebootRequired = false;
    bool partialFailure = false;
    bool noChange = false;
    Stage finalStage = Stage::Idle;
    ErrorCategory errorCategory = ErrorCategory::None;
    QString message;
    QString failedStageId;
    QStringList completedStageIds;
    QString systemStateSummary;
    CommandRunner::Result commandResult;
  };

  using SystemProbeFn =
      std::function<SystemSnapshot(Operation, const QString &targetVersion)>;
  using ActionExecutorFn = std::function<CommandRunner::Result(
      const QList<CommandRunner::PrivilegedAction> &,
      const ExecutionCallbacks &)>;

  explicit DriverTransactionManager(QObject *parent = nullptr);
  ~DriverTransactionManager() override;

  // Test/isolation hooks (default to production implementations).
  void setStateDirectory(const QString &dirPath);
  QString stateFilePath() const;
  QString lockFilePath() const;
  void setSystemProbe(SystemProbeFn probe);
  void setActionExecutor(ActionExecutorFn executor);

  // Properties exposed to QML & callers.
  bool active() const;
  bool hasVisibleStatus() const;
  Operation operation() const { return m_operation; }
  QString operationId() const;
  QString operationLabel() const;
  Stage stage() const { return m_stage; }
  QString stageId() const;
  QString stageLabel() const;
  QString statusTone() const;
  int progressPercent() const;
  QStringList completedStageIds() const { return m_completedStageIds; }
  QStringList completedStageLabels() const;
  QString failedStageId() const { return m_failedStageId; }
  QString failedStageLabel() const;
  ErrorCategory errorCategory() const { return m_errorCategory; }
  QString errorCategoryId() const;
  QString errorMessage() const { return m_errorMessage; }
  QString systemStateSummary() const { return m_systemStateSummary; }
  bool rebootRequired() const { return m_rebootRequired; }
  bool partialState() const { return m_partialState; }
  bool canRetry() const { return m_canRetry; }
  bool safeRollbackAvailable() const { return m_safeRollbackAvailable; }
  QString rollbackNotice() const { return m_rollbackNotice; }
  bool lastPersistenceSucceeded() const;
  QVariantList preflightChecks() const;
  QVariantList recoveryOptions() const;
  QString targetVersion() const { return m_targetVersion; }

  // Inspect persisted state and reconcile against current system (including
  // post-reboot checks).
  Q_INVOKABLE void reconcileWithSystem();
  Q_INVOKABLE void reconcileWithSystemAsync();
  bool reconciliationPending() const { return m_reconciliationPending; }
  Q_INVOKABLE void dismissStatus();

  // Synchronous execution entry point (intended to be called from a worker
  // thread by NvidiaInstaller / NvidiaUpdater, or directly in isolated tests).
  TransactionResult executeTransaction(
      Operation operation, const QString &targetVersion,
      const QList<CommandRunner::PrivilegedAction> &actions,
      const std::shared_ptr<std::atomic_bool> &cancelRequested,
      const std::function<void(const QString &)> &onProgress = {},
      bool agreementAccepted = true, int timeoutMs = -1);

  // The steps that make installed driver packages ready for the next start.
  static QList<CommandRunner::PrivilegedAction>
  preparationActions(bool rebuild = false);

  // Determine the safe retry operation and action list given the previous
  // failed/partial transaction state (taking completed stages into account).
  Operation recommendedRetryOperation() const;
  bool shouldResumeFromKernelRebuild() const;

  // Evaluate preflight checks without executing any privileged mutation.
  QList<PreflightCheck> evaluatePreflight(Operation operation,
                                          const SystemSnapshot &snapshot,
                                          bool agreementAccepted,
                                          QString *blockingReason = nullptr);

  // Helper converters.
  static QString operationToString(Operation op);
  static Operation operationFromString(const QString &id);
  static QString operationToLabel(Operation op);
  static QString stageToString(Stage stage);
  static Stage stageFromString(const QString &id);
  static QString stageToLabel(Stage stage);
  static Stage stageForHelperAction(const QString &actionId);
  static QString errorCategoryToString(ErrorCategory category);
  static ErrorCategory errorCategoryFromString(const QString &id);
  static SystemSnapshot defaultSystemProbe(Operation operation,
                                           const QString &targetVersion);
  static CommandRunner::Result
  defaultActionExecutor(const QList<CommandRunner::PrivilegedAction> &actions,
                        const ExecutionCallbacks &callbacks);

signals:
  void stateChanged();
  void reconciliationPendingChanged();
  void progressMessage(const QString &message);

private:
  struct Reconciliation {
    SystemProbeFn probe;
    Operation operation = Operation::None;
    Stage stage = Stage::Idle;
    QString targetVersion;
    QString bootId;
    quint64 revision = 0;
  };
  Reconciliation reconciliation() const;
  void applyReconciliation(const Reconciliation &request,
                           const SystemSnapshot &snapshot);
  bool m_reconciliationPending = false;
  bool m_reconciliationQueued = false;
  quint64 m_reconciliationRevision = 0;

  bool tryAcquireConcurrencyLock(QString *reason);
  void releaseConcurrencyLock();
  bool persistStateLocked();
  void loadPersistedState();
  void updateRecoveryOptionsLocked();
  void emitStateChangedSafe();
  void emitProgressSafe(const QString &message,
                        const std::function<void(const QString &)> &onProgress);
  QString buildSystemStateSummary(const SystemSnapshot &snapshot,
                                  bool partial) const;
  static ErrorCategory classifyHelperFailure(const CommandRunner::Result &res,
                                             Stage failedStage);
  static bool isAuthorizationDenied(const CommandRunner::Result &res);
  static bool isAuthorizationCanceled(const CommandRunner::Result &res);
  static QString readBootId();

  mutable QMutex m_mutex;
  QString m_stateDirectory;
  std::unique_ptr<QLockFile> m_lockFile;
  bool m_inProcessActive = false;

  SystemProbeFn m_systemProbe;
  ActionExecutorFn m_actionExecutor;

  QString m_transactionId;
  Operation m_operation = Operation::None;
  QString m_targetVersion;
  Stage m_stage = Stage::Idle;
  ErrorCategory m_errorCategory = ErrorCategory::None;
  QString m_errorMessage;
  QStringList m_completedStageIds;
  QString m_failedStageId;
  QString m_systemStateSummary;
  QString m_bootId;
  bool m_rebootRequired = false;
  bool m_partialState = false;
  bool m_canRetry = false;
  bool m_safeRollbackAvailable = false;
  QString m_rollbackNotice;
  bool m_lastPersistenceOk = true;
  QList<PreflightCheck> m_preflightChecks;
  QList<RecoveryOption> m_recoveryOptions;
};

} // namespace RoControl
