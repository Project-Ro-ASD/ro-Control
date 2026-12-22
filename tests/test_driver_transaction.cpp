#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>
#include <condition_variable>
#include <mutex>
#ifdef Q_OS_LINUX
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "nvidia/drivertransaction.h"

using RoControl::DriverTransactionManager;

namespace {

DriverTransactionManager::SystemSnapshot healthySnapshot(bool installed = false,
                                                         bool loaded = false) {
  DriverTransactionManager::SystemSnapshot s;
  s.fedoraRelease = QStringLiteral("44");
  s.distroSupported = true;
  s.gpuFound = true;
  s.driverPackageInstalled = installed;
  s.driverLoaded = loaded;
  s.requiredBranch = QStringLiteral("current");
  s.installedBranch = installed ? QStringLiteral("current") : QString();
  s.kernelModuleBuilt = installed;
  s.installedDriverVersion =
      installed ? QStringLiteral("580.126.18") : QString();
  s.installedPackageVersion = s.installedDriverVersion;
  s.sessionType = QStringLiteral("wayland");
  s.sessionSource = QStringLiteral("XDG_SESSION_TYPE");
  s.bootKernel = QStringLiteral("6.14.0-200.fc44.x86_64");
  s.kernelHeadersInstalled = true;
  s.dnfAvailable = true;
  s.rpmAvailable = true;
  s.packageAvailable = true;
  s.secureBootKnown = true;
  s.secureBootEnabled = false;
  s.rootFreeMiB = 8192;
  s.packageManagerBusy = false;
  s.bootId = QStringLiteral("boot-id-1111");
  return s;
}

QList<CommandRunner::PrivilegedAction> driverInstallActions() {
  return {
      {QStringLiteral("nvidia-enable-rpmfusion"), {QStringLiteral("44")}},
      {QStringLiteral("nvidia-install-driver"), {QStringLiteral("current")}},
      {QStringLiteral("nvidia-build-akmods"), {}},
      {QStringLiteral("nvidia-rebuild-initramfs"), {}},
      {QStringLiteral("nvidia-configure-boot-args"), {}},
  };
}

} // namespace

class TestDriverTransaction : public QObject {
  Q_OBJECT

private slots:
  void testSuccessfulInstallAndUpdateWithVerification() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());

    bool packagesInstalled = false;
    bool updated = false;
    mgr.setSystemProbe(
        [&](DriverTransactionManager::Operation, const QString &) {
          auto s = healthySnapshot(packagesInstalled, false);
          if (updated)
            s.installedPackageVersion = QStringLiteral("595.58.03");
          return s;
        });
    mgr.setActionExecutor(
        [&](const QList<CommandRunner::PrivilegedAction> &acts,
            const DriverTransactionManager::ExecutionCallbacks &cb) {
          for (const auto &a : acts) {
            cb.onErrorLine(QStringLiteral("ro-control-helper: action: ") +
                           a.action);
            if (a.action == QStringLiteral("nvidia-install-driver")) {
              packagesInstalled = true;
            }
            if (a.action == QStringLiteral("nvidia-update-driver")) {
              updated = true;
            }
            cb.onErrorLine(QStringLiteral("ro-control-helper: action-done: ") +
                           a.action);
          }
          CommandRunner::Result r;
          r.exitCode = 0;
          r.stdout = QStringLiteral("Complete!\n");
          return r;
        });

    const auto installRes = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);

    QVERIFY(installRes.success);
    QVERIFY(installRes.rebootRequired);
    QCOMPARE(installRes.finalStage,
             DriverTransactionManager::Stage::CompletedRebootRequired);
    QCOMPARE(mgr.stage(),
             DriverTransactionManager::Stage::CompletedRebootRequired);
    QVERIFY(mgr.rebootRequired());
    QVERIFY(!mgr.partialState());
    QVERIFY(mgr.completedStageIds().contains(QStringLiteral("preflight")));
    QVERIFY(mgr.completedStageIds().contains(
        QStringLiteral("package_transaction")));
    QVERIFY(mgr.completedStageIds().contains(
        QStringLiteral("kernel_module_build")));
    QVERIFY(
        mgr.completedStageIds().contains(QStringLiteral("initramfs_rebuild")));
    QVERIFY(
        mgr.completedStageIds().contains(QStringLiteral("post_verification")));
    QCOMPARE(mgr.progressPercent(), 100);

    // Update transaction succeeds and verifies.
    QList<CommandRunner::PrivilegedAction> updateActions = {
        {QStringLiteral("nvidia-update-driver"),
         {QStringLiteral("distro-sync"), QStringLiteral("akmod-nvidia"),
          QStringLiteral("3:580.126.18-1.fc44")}},
        {QStringLiteral("nvidia-build-akmods"), {}},
        {QStringLiteral("nvidia-rebuild-initramfs"), {}},
        {QStringLiteral("nvidia-configure-boot-args"), {}},
    };
    const auto updateRes = mgr.executeTransaction(
        DriverTransactionManager::Operation::UpdateDriver,
        QStringLiteral("3:580.126.18-1.fc44"), updateActions,
        std::make_shared<std::atomic_bool>(false), {}, true);
    QVERIFY(updateRes.success);
    QVERIFY(updateRes.rebootRequired);
    QCOMPARE(mgr.operation(),
             DriverTransactionManager::Operation::UpdateDriver);

    // Post-verification failure: helper returns 0, but packages not detected.
    packagesInstalled = false;
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &acts,
           const DriverTransactionManager::ExecutionCallbacks &cb) {
          for (const auto &a : acts) {
            cb.onErrorLine(QStringLiteral("ro-control-helper: action: ") +
                           a.action);
            cb.onErrorLine(QStringLiteral("ro-control-helper: action-done: ") +
                           a.action);
          }
          CommandRunner::Result r;
          r.exitCode = 0;
          return r;
        });
    const auto verifyFail = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);
    QVERIFY(!verifyFail.success);
    QCOMPARE(verifyFail.errorCategory,
             DriverTransactionManager::ErrorCategory::VerificationFailed);
    QCOMPARE(mgr.stage(), DriverTransactionManager::Stage::PartialFailure);
    QVERIFY(!mgr.rebootRequired());
  }

  void testPreflightChecksCatchAllRequirements() {
    DriverTransactionManager mgr;
    QString reason;

    // 1. Unsupported distro
    auto s = healthySnapshot();
    s.distroSupported = false;
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY(!reason.isEmpty());

    // 2. Missing GPU
    s = healthySnapshot();
    s.gpuFound = false;
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY(!reason.isEmpty());

    // 3. Missing Wayland
    s = healthySnapshot();
    s.sessionType = QStringLiteral("x11");
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY(!reason.isEmpty());

    // 4. License not accepted
    s = healthySnapshot();
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          false, &reason);
    QVERIFY(!reason.isEmpty());

    // 5. Missing kernel headers. A fresh install has no kernel-devel; the
    // build step adds it when the repositories offer it.
    s = healthySnapshot();
    s.kernelHeadersInstalled = false;
    s.kernelHeadersAvailabilityKnown = true;
    s.kernelHeadersAvailable = true;
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY2(reason.isEmpty(), qPrintable(reason));

    // 5b. Repositories could not be queried: install goes ahead with a warning
    s.kernelHeadersAvailabilityKnown = false;
    s.kernelHeadersAvailable = false;
    const auto unknownChecks = mgr.evaluatePreflight(
        DriverTransactionManager::Operation::InstallDriver, s, true, &reason);
    QVERIFY2(reason.isEmpty(), qPrintable(reason));
    bool kernelWarning = false;
    for (const auto &check : unknownChecks) {
      if (check.id == QStringLiteral("kernel")) {
        kernelWarning = check.passed && check.warning;
      }
    }
    QVERIFY(kernelWarning);

    // 5c. The installed kernel is older than the repositories'
    s.kernelHeadersAvailabilityKnown = true;
    s.kernelHeadersAvailable = false;
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY(reason.contains(QStringLiteral("system updates")));

    // 5d. Updates and rebuilds add missing headers too
    s = healthySnapshot(true, true);
    s.kernelHeadersInstalled = false;
    s.kernelHeadersAvailabilityKnown = true;
    s.kernelHeadersAvailable = true;
    for (const auto operation :
         {DriverTransactionManager::Operation::UpdateDriver,
          DriverTransactionManager::Operation::RebuildKernelModules}) {
      mgr.evaluatePreflight(operation, s, true, &reason);
      QVERIFY2(reason.isEmpty(), qPrintable(reason));
    }

    // 5e. A driver from NVIDIA's own installer cannot be removed as packages
    s = healthySnapshot(false, true);
    mgr.evaluatePreflight(DriverTransactionManager::Operation::RemoveDriver, s,
                          true, &reason);
    QVERIFY(reason.contains(QStringLiteral("nvidia-uninstall")));

    // 6. Insufficient disk space on /
    s = healthySnapshot();
    s.rootFreeMiB = 256;
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY(!reason.isEmpty());

    // 7. Ongoing package operation
    s = healthySnapshot();
    s.packageManagerBusy = true;
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY(!reason.isEmpty());

    // 3b. A text console is fine: that is where a broken desktop is repaired.
    s = healthySnapshot();
    s.sessionType = QStringLiteral("unknown");
    mgr.evaluatePreflight(DriverTransactionManager::Operation::InstallDriver, s,
                          true, &reason);
    QVERIFY2(reason.isEmpty(), qPrintable(reason));

    // 9. Secure Boot enabled produces advisory warning, not a hard block
    s = healthySnapshot();
    s.secureBootEnabled = true;
    const auto checks = mgr.evaluatePreflight(
        DriverTransactionManager::Operation::InstallDriver, s, true, &reason);
    QVERIFY(reason.isEmpty());
    bool foundSbWarning = false;
    for (const auto &c : checks) {
      if (c.id == QStringLiteral("secure_boot") && c.warning) {
        foundSbWarning = true;
      }
    }
    QVERIFY(foundSbWarning);
  }

  void testPreflightMatchesDriverToCard() {
    using Op = DriverTransactionManager::Operation;
    DriverTransactionManager mgr;
    const auto blockedReason = [&mgr](Op operation, const QString &required,
                                      const QString &installed) {
      auto s = healthySnapshot(!installed.isEmpty(), false);
      s.requiredBranch = required;
      s.installedBranch = installed;
      QString reason;
      mgr.evaluatePreflight(operation, s, true, &reason);
      return reason;
    };
    const QString current = QStringLiteral("current");
    const QString legacy = QStringLiteral("580xx");

    // GTX 10 and older get the 580 series, Kepler and older get nothing.
    QCOMPARE(blockedReason(Op::InstallDriver, legacy, {}), QString());
    for (const char *branch : {"470xx", "390xx", "unsupported"}) {
      QVERIFY(blockedReason(Op::InstallDriver, QString::fromLatin1(branch), {})
                  .contains(QStringLiteral("nouveau")));
    }
    QVERIFY(!blockedReason(Op::InstallDriver, QStringLiteral("unknown"), {})
                 .isEmpty());

    // The wrong driver is replaced by an install, never updated.
    QVERIFY(!blockedReason(Op::UpdateDriver, legacy, current).isEmpty());
    QVERIFY(!blockedReason(Op::UpdateDriver, current, QStringLiteral("mixed"))
                 .isEmpty());
    QCOMPARE(blockedReason(Op::InstallDriver, legacy, current), QString());
    QCOMPARE(blockedReason(Op::UpdateDriver, legacy, legacy), QString());
    QVERIFY(!blockedReason(Op::UpdateDriver, current, {}).isEmpty());
  }

  void testInstallWithoutBuiltModuleIsNotSuccess() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());
    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    bool installed = false;
    mgr.setSystemProbe(
        [&](DriverTransactionManager::Operation, const QString &) {
          auto s = healthySnapshot(installed, false);
          s.kernelModuleBuilt = false;
          return s;
        });
    mgr.setActionExecutor(
        [&](const QList<CommandRunner::PrivilegedAction> &,
            const DriverTransactionManager::ExecutionCallbacks &) {
          installed = true;
          CommandRunner::Result r;
          r.exitCode = 0;
          return r;
        });
    const auto res = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);
    QVERIFY(!res.success);
    QVERIFY(!mgr.rebootRequired());
    QCOMPARE(mgr.recommendedRetryOperation(),
             DriverTransactionManager::Operation::RebuildKernelModules);
  }

  void testFailedPackageTransaction() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    mgr.setSystemProbe(
        [](DriverTransactionManager::Operation, const QString &) {
          return healthySnapshot(false, false);
        });
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &,
           const DriverTransactionManager::ExecutionCallbacks &cb) {
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action: nvidia-enable-rpmfusion"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-done: nvidia-enable-rpmfusion"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action: nvidia-install-driver"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-failed: nvidia-install-driver 1"));
          CommandRunner::Result r;
          r.exitCode = 1;
          r.stderr =
              QStringLiteral("Error: Unable to find a match: akmod-nvidia");
          return r;
        });

    const auto res = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);

    QVERIFY(!res.success);
    QCOMPARE(res.errorCategory,
             DriverTransactionManager::ErrorCategory::PackageTransactionFailed);
    QCOMPARE(mgr.failedStageId(), QStringLiteral("package_transaction"));
    QVERIFY(
        mgr.completedStageIds().contains(QStringLiteral("repository_setup")));
    QVERIFY(!mgr.completedStageIds().contains(
        QStringLiteral("package_transaction")));
    QVERIFY(!mgr.safeRollbackAvailable());
    QVERIFY(!mgr.rollbackNotice().isEmpty());
    QVERIFY(mgr.canRetry());

    bool hasRetry = false;
    bool hasDeepClean = false;
    for (const QVariant &v : mgr.recoveryOptions()) {
      const QVariantMap m = v.toMap();
      if (m.value(QStringLiteral("id")).toString() == QStringLiteral("retry")) {
        hasRetry = true;
        QVERIFY(m.value(QStringLiteral("requiresConfirmation")).toBool());
      }
      if (m.value(QStringLiteral("id")).toString() ==
          QStringLiteral("deep_clean")) {
        hasDeepClean = true;
        QVERIFY(m.value(QStringLiteral("requiresConfirmation")).toBool());
      }
    }
    QVERIFY(hasRetry);
    QVERIFY(hasDeepClean);
  }

  void testFailedKernelModuleBuildProducesPartialStateAndSmartRetry() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());

    bool packagesInstalled = false;
    mgr.setSystemProbe(
        [&](DriverTransactionManager::Operation, const QString &) {
          return healthySnapshot(packagesInstalled, false);
        });
    mgr.setActionExecutor(
        [&](const QList<CommandRunner::PrivilegedAction> &,
            const DriverTransactionManager::ExecutionCallbacks &cb) {
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action: nvidia-enable-rpmfusion"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-done: nvidia-enable-rpmfusion"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action: nvidia-install-driver"));
          packagesInstalled = true;
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-done: nvidia-install-driver"));
          cb.onErrorLine(
              QStringLiteral("ro-control-helper: action: nvidia-build-akmods"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-failed: nvidia-build-akmods 1"));
          CommandRunner::Result r;
          r.exitCode = 1;
          r.stderr = QStringLiteral("akmodsbuild failed for kernel");
          return r;
        });

    const auto failRes = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);

    QVERIFY(!failRes.success);
    QVERIFY(failRes.partialFailure);
    QCOMPARE(mgr.stage(), DriverTransactionManager::Stage::PartialFailure);
    QCOMPARE(failRes.errorCategory,
             DriverTransactionManager::ErrorCategory::KernelModuleBuildFailed);
    QCOMPARE(mgr.failedStageId(), QStringLiteral("kernel_module_build"));
    QVERIFY(mgr.completedStageIds().contains(
        QStringLiteral("package_transaction")));
    QVERIFY(!mgr.safeRollbackAvailable());
    QVERIFY(mgr.shouldResumeFromKernelRebuild());
    QCOMPARE(mgr.recommendedRetryOperation(),
             DriverTransactionManager::Operation::RebuildKernelModules);

    bool hasRebuild = false;
    for (const QVariant &v : mgr.recoveryOptions()) {
      const QVariantMap m = v.toMap();
      if (m.value(QStringLiteral("id")).toString() ==
          QStringLiteral("rebuild_kernel_modules")) {
        hasRebuild = true;
        QVERIFY(m.value(QStringLiteral("recommended")).toBool());
        QVERIFY(m.value(QStringLiteral("requiresConfirmation")).toBool());
      }
    }
    QVERIFY(hasRebuild);

    // Safe retry resumes with RebuildKernelModules instead of reinstalling.
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &acts,
           const DriverTransactionManager::ExecutionCallbacks &cb) {
          for (const auto &a : acts) {
            cb.onErrorLine(QStringLiteral("ro-control-helper: action: ") +
                           a.action);
            cb.onErrorLine(QStringLiteral("ro-control-helper: action-done: ") +
                           a.action);
          }
          CommandRunner::Result r;
          r.exitCode = 0;
          return r;
        });
    const QList<CommandRunner::PrivilegedAction> rebuildActions = {
        {QStringLiteral("nvidia-build-akmods"), {QStringLiteral("--rebuild")}},
        {QStringLiteral("nvidia-rebuild-initramfs"), {}},
    };
    const auto retryRes = mgr.executeTransaction(
        mgr.recommendedRetryOperation(), QString(), rebuildActions,
        std::make_shared<std::atomic_bool>(false), {}, true);
    QVERIFY(retryRes.success);
    QVERIFY(retryRes.rebootRequired);
    QCOMPARE(mgr.stage(),
             DriverTransactionManager::Stage::CompletedRebootRequired);
    QVERIFY(!mgr.partialState());
  }

  void testFailedInitramfsProducesPartialState() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    mgr.setSystemProbe(
        [](DriverTransactionManager::Operation, const QString &) {
          return healthySnapshot(true, false);
        });
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &,
           const DriverTransactionManager::ExecutionCallbacks &cb) {
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action: nvidia-install-driver"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-done: nvidia-install-driver"));
          cb.onErrorLine(
              QStringLiteral("ro-control-helper: action: nvidia-build-akmods"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-done: nvidia-build-akmods"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action: nvidia-rebuild-initramfs"));
          cb.onErrorLine(QStringLiteral(
              "ro-control-helper: action-failed: nvidia-rebuild-initramfs 1"));
          CommandRunner::Result r;
          r.exitCode = 1;
          r.stderr = QStringLiteral("dracut: No space left on device");
          return r;
        });

    const auto res = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);
    QVERIFY(!res.success);
    QVERIFY(res.partialFailure);
    QCOMPARE(res.errorCategory,
             DriverTransactionManager::ErrorCategory::InitramfsFailed);
    QCOMPARE(mgr.failedStageId(), QStringLiteral("initramfs_rebuild"));
    QVERIFY(mgr.shouldResumeFromKernelRebuild());
  }

  void testAuthorizationDeniedAndCanceled() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    mgr.setSystemProbe(
        [](DriverTransactionManager::Operation, const QString &) {
          return healthySnapshot(false, false);
        });

    // Denied
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &,
           const DriverTransactionManager::ExecutionCallbacks &) {
          CommandRunner::Result r;
          r.exitCode = 127;
          r.stderr = QStringLiteral(
              "Error executing command as another user: Not authorized");
          return r;
        });
    const auto deniedRes = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);
    QVERIFY(!deniedRes.success);
    QVERIFY(!deniedRes.partialFailure);
    QCOMPARE(deniedRes.errorCategory,
             DriverTransactionManager::ErrorCategory::AuthorizationDenied);
    QCOMPARE(mgr.failedStageId(), QStringLiteral("authorization"));

    // Canceled / dismissed
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &,
           const DriverTransactionManager::ExecutionCallbacks &) {
          CommandRunner::Result r;
          r.exitCode = 126;
          r.stderr = QStringLiteral(
              "Error executing command as another user: Request dismissed");
          return r;
        });
    const auto canceledRes = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);
    QVERIFY(!canceledRes.success);
    QVERIFY(!canceledRes.partialFailure);
    QCOMPARE(canceledRes.errorCategory,
             DriverTransactionManager::ErrorCategory::AuthorizationCanceled);
    QCOMPARE(mgr.stage(), DriverTransactionManager::Stage::Canceled);
  }

  void testPersistenceAndPostRebootReconciliation() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    // 1. Complete an install (CompletedRebootRequired with bootId =
    // boot-id-1111)
    {
      DriverTransactionManager mgr;
      mgr.setStateDirectory(stateDir.path());
      bool installed = false;
      mgr.setSystemProbe(
          [&](DriverTransactionManager::Operation, const QString &) {
            return healthySnapshot(installed, false);
          });
      mgr.setActionExecutor(
          [&](const QList<CommandRunner::PrivilegedAction> &acts,
              const DriverTransactionManager::ExecutionCallbacks &cb) {
            for (const auto &a : acts) {
              cb.onErrorLine(QStringLiteral("ro-control-helper: action: ") +
                             a.action);
              if (a.action == QStringLiteral("nvidia-install-driver")) {
                installed = true;
              }
              cb.onErrorLine(
                  QStringLiteral("ro-control-helper: action-done: ") +
                  a.action);
            }
            CommandRunner::Result r;
            r.exitCode = 0;
            return r;
          });
      const auto res = mgr.executeTransaction(
          DriverTransactionManager::Operation::InstallDriver, QString(),
          driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
          true);
      QVERIFY(res.success);
      QVERIFY(res.rebootRequired);
    }

    // 2. Reload after reboot where driver IS loaded -> transitions to Completed
    {
      DriverTransactionManager reloaded;
      reloaded.setStateDirectory(stateDir.path());
      QCOMPARE(reloaded.stage(),
               DriverTransactionManager::Stage::CompletedRebootRequired);

      reloaded.setSystemProbe(
          [](DriverTransactionManager::Operation, const QString &) {
            auto s = healthySnapshot(true, true);
            s.bootId = QStringLiteral("boot-id-2222");
            return s;
          });
      reloaded.reconcileWithSystem();
      QCOMPARE(reloaded.stage(), DriverTransactionManager::Stage::Completed);
      QVERIFY(!reloaded.rebootRequired());
    }

    // 3. Reload after reboot where driver is installed but NOT loaded (e.g.
    // Secure Boot MOK) -> transitions to PartialFailure with recovery options
    {
      DriverTransactionManager mgr;
      mgr.setStateDirectory(stateDir.path());
      mgr.setSystemProbe(
          [](DriverTransactionManager::Operation, const QString &) {
            return healthySnapshot(true, false);
          });
      mgr.setActionExecutor(
          [](const QList<CommandRunner::PrivilegedAction> &,
             const DriverTransactionManager::ExecutionCallbacks &) {
            CommandRunner::Result r;
            r.exitCode = 0;
            return r;
          });
      QVERIFY(mgr.executeTransaction(
                     DriverTransactionManager::Operation::RebuildKernelModules,
                     QString(),
                     {{QStringLiteral("nvidia-build-akmods"),
                       {QStringLiteral("--rebuild")}},
                      {QStringLiteral("nvidia-rebuild-initramfs"), {}}},
                     std::make_shared<std::atomic_bool>(false), {}, true)
                  .success);

      DriverTransactionManager afterReboot;
      afterReboot.setStateDirectory(stateDir.path());
      afterReboot.setSystemProbe(
          [](DriverTransactionManager::Operation, const QString &) {
            auto s = healthySnapshot(true, false);
            s.bootId = QStringLiteral("boot-id-3333");
            s.secureBootEnabled = true;
            return s;
          });
      afterReboot.reconcileWithSystem();
      QCOMPARE(afterReboot.stage(),
               DriverTransactionManager::Stage::PartialFailure);
      QVERIFY(afterReboot.partialState());
      QVERIFY(
          afterReboot.errorMessage().contains(QStringLiteral("Secure Boot")));
      // Building again would not help: the key has to be approved.
      const auto options = afterReboot.recoveryOptions();
      QCOMPARE(options.first().toMap().value(QStringLiteral("id")).toString(),
               QStringLiteral("approve_key"));
      QVERIFY(options.first()
                  .toMap()
                  .value(QStringLiteral("recommended"))
                  .toBool());
    }

    // 4. The key was approved during another restart: the failure is over.
    {
      DriverTransactionManager approved;
      approved.setStateDirectory(stateDir.path());
      QCOMPARE(approved.errorCategory(),
               DriverTransactionManager::ErrorCategory::SecureBootBlocked);
      approved.setSystemProbe(
          [](DriverTransactionManager::Operation, const QString &) {
            auto s = healthySnapshot(true, true);
            s.bootId = QStringLiteral("boot-id-4444");
            return s;
          });
      approved.reconcileWithSystem();
      QCOMPARE(approved.stage(), DriverTransactionManager::Stage::Completed);
      QVERIFY(!approved.partialState());
      QVERIFY(approved.errorMessage().isEmpty());
      QVERIFY(approved.recoveryOptions().isEmpty());
    }
  }

  // Later steps can print "Nothing to do" for packages of their own. Only the
  // driver version tells whether an update changed something.
  void testUpdateResultFollowsTheInstalledVersion() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());
    for (const bool changes : {true, false}) {
      DriverTransactionManager mgr;
      mgr.setStateDirectory(stateDir.path());
      bool updated = false;
      mgr.setSystemProbe(
          [&](DriverTransactionManager::Operation, const QString &) {
            auto s = healthySnapshot(true, true);
            s.installedPackageVersion = updated && changes
                                            ? QStringLiteral("620.85.02")
                                            : QStringLiteral("620.70.06");
            return s;
          });
      mgr.setActionExecutor(
          [&](const QList<CommandRunner::PrivilegedAction> &,
              const DriverTransactionManager::ExecutionCallbacks &) {
            updated = true;
            CommandRunner::Result r;
            r.exitCode = 0;
            r.stdout = QStringLiteral("Complete!\nNothing to do.\n");
            return r;
          });
      const auto res = mgr.executeTransaction(
          DriverTransactionManager::Operation::UpdateDriver, QString(),
          DriverTransactionManager::preparationActions(),
          std::make_shared<std::atomic_bool>(false));
      QVERIFY(res.success);
      QCOMPARE(res.noChange, !changes);
      QCOMPARE(res.rebootRequired, changes);
    }
  }

  void testFailureShowsOnlyTheLastLines() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());
    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    mgr.setSystemProbe([](DriverTransactionManager::Operation,
                          const QString &) { return healthySnapshot(true); });
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &,
           const DriverTransactionManager::ExecutionCallbacks &) {
          CommandRunner::Result r;
          r.exitCode = 1;
          for (int i = 0; i < 40; ++i)
            r.stderr += QStringLiteral("output line %1\n").arg(i);
          r.stderr += QStringLiteral(
              "The driver could not be built for kernel 7.3.10.\n"
              "ro-control-helper: action-failed: nvidia-build-akmods 1\n");
          return r;
        });
    const auto res = mgr.executeTransaction(
        DriverTransactionManager::Operation::RebuildKernelModules, QString(),
        DriverTransactionManager::preparationActions(true),
        std::make_shared<std::atomic_bool>(false));
    QVERIFY(!res.success);
    QVERIFY(res.message.contains(
        QStringLiteral("The driver could not be built for kernel 7.3.10.")));
    QVERIFY(!res.message.contains(QStringLiteral("output line 10")));
    QVERIFY(!res.message.contains(QStringLiteral("ro-control-helper")));
  }

  void testConcurrentOperationBlocked() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    mgr.setSystemProbe(
        [](DriverTransactionManager::Operation, const QString &) {
          return healthySnapshot(true, false);
        });

    std::mutex mu;
    std::condition_variable cv;
    bool inExecutor = false;
    bool releaseExecutor = false;

    mgr.setActionExecutor(
        [&](const QList<CommandRunner::PrivilegedAction> &,
            const DriverTransactionManager::ExecutionCallbacks &) {
          {
            std::lock_guard<std::mutex> lk(mu);
            inExecutor = true;
          }
          cv.notify_all();

          std::unique_lock<std::mutex> lk(mu);
          cv.wait(lk, [&]() { return releaseExecutor; });

          CommandRunner::Result r;
          r.exitCode = 0;
          return r;
        });

    DriverTransactionManager::TransactionResult firstResult;
    QThread *worker = QThread::create([&]() {
      firstResult = mgr.executeTransaction(
          DriverTransactionManager::Operation::RebuildKernelModules, QString(),
          {{QStringLiteral("nvidia-build-akmods"),
            {QStringLiteral("--rebuild")}}},
          std::make_shared<std::atomic_bool>(false), {}, true);
    });
    worker->start();

    {
      std::unique_lock<std::mutex> lk(mu);
      QVERIFY(cv.wait_for(lk, std::chrono::seconds(3),
                          [&]() { return inExecutor; }));
    }

    // 1. Same manager rejects concurrent transaction.
    const auto secondRes = mgr.executeTransaction(
        DriverTransactionManager::Operation::DeepClean, QString(),
        {{QStringLiteral("nvidia-deep-clean"), {}}},
        std::make_shared<std::atomic_bool>(false), {}, true);
    QVERIFY(!secondRes.success);
    QCOMPARE(secondRes.errorCategory,
             DriverTransactionManager::ErrorCategory::ConcurrencyBlocked);
    QVERIFY(mgr.active());

    // 2. Separate manager sharing state directory is blocked by lockfile.
    DriverTransactionManager otherInstance;
    otherInstance.setStateDirectory(stateDir.path());
    const auto crossInstanceRes = otherInstance.executeTransaction(
        DriverTransactionManager::Operation::DeepClean, QString(),
        {{QStringLiteral("nvidia-deep-clean"), {}}},
        std::make_shared<std::atomic_bool>(false), {}, true);
    QVERIFY(!crossInstanceRes.success);
    QCOMPARE(crossInstanceRes.errorCategory,
             DriverTransactionManager::ErrorCategory::ConcurrencyBlocked);

    {
      std::lock_guard<std::mutex> lk(mu);
      releaseExecutor = true;
    }
    cv.notify_all();
    QVERIFY(worker->wait(3000));
    delete worker;

    QVERIFY(firstResult.success);
    QVERIFY(!mgr.active());
  }

  void testMachineWideLockAndHelperConcurrencyExit75() {
    QTemporaryDir stateDir;
    QVERIFY(stateDir.isValid());

    // 1. Helper exit code 75 maps cleanly to ConcurrencyBlocked with no partial
    // state.
    DriverTransactionManager mgr;
    mgr.setStateDirectory(stateDir.path());
    mgr.setSystemProbe(
        [](DriverTransactionManager::Operation, const QString &) {
          return healthySnapshot(false, false);
        });
    mgr.setActionExecutor(
        [](const QList<CommandRunner::PrivilegedAction> &,
           const DriverTransactionManager::ExecutionCallbacks &) {
          CommandRunner::Result r;
          r.exitCode = 75;
          r.stderr = QStringLiteral(
              "ro-control-helper: another driver transaction is already in "
              "progress");
          return r;
        });

    const auto res = mgr.executeTransaction(
        DriverTransactionManager::Operation::InstallDriver, QString(),
        driverInstallActions(), std::make_shared<std::atomic_bool>(false), {},
        true);
    QVERIFY(!res.success);
    QCOMPARE(res.errorCategory,
             DriverTransactionManager::ErrorCategory::ConcurrencyBlocked);
    QVERIFY(!res.partialFailure);
    QVERIFY(mgr.canRetry());
    QVERIFY(mgr.lastPersistenceSucceeded());

#ifdef Q_OS_LINUX
    // 2. Machine-wide flock held by another process is detected by preflight
    // probe in isolated test mode.
    const QString lockPath =
        stateDir.filePath(QStringLiteral("machine-driver.lock"));
    const int fd =
        ::open(QFile::encodeName(lockPath).constData(), O_CREAT | O_RDWR, 0644);
    QVERIFY(fd >= 0);
    QCOMPARE(::flock(fd, LOCK_EX | LOCK_NB), 0);
    qputenv("RO_CONTROL_TEST_MODE", "1");
    qputenv("RO_CONTROL_DRIVER_MACHINE_LOCK_PATH", lockPath.toUtf8());
    const auto cleanupLock = qScopeGuard([&] {
      ::flock(fd, LOCK_UN);
      ::close(fd);
      qunsetenv("RO_CONTROL_TEST_MODE");
      qunsetenv("RO_CONTROL_DRIVER_MACHINE_LOCK_PATH");
    });

    const auto snap = DriverTransactionManager::defaultSystemProbe(
        DriverTransactionManager::Operation::InstallDriver, QString());
    QVERIFY(snap.packageManagerBusy);
    QVERIFY(snap.packageManagerBusyDetail.contains(lockPath));
#endif
  }
};

QTEST_MAIN(TestDriverTransaction)
#include "test_driver_transaction.moc"
