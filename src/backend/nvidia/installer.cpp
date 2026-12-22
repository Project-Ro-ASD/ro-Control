#include "installer.h"

#include "asyncrunner.h"
#include "detector.h"
#include "drivertransaction.h"
#include "nvidiasupport.h"
#include "system/commandrunner.h"
#include "system/hardwareprobe.h"

#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QtGlobal>

namespace {

bool isValidFedoraRelease(const QString &value) {
  static const QRegularExpression kPattern(QStringLiteral("^[1-9][0-9]{1,2}$"));
  if (!kPattern.match(value).hasMatch()) {
    return false;
  }
  bool ok = false;
  const int num = value.toInt(&ok);
  return ok && num >= 30 && num <= 999;
}

QString detectFedoraReleaseVersion() {
  CommandRunner rpmRunner;
  const auto platformVersionResult = rpmRunner.run(
      QStringLiteral("rpm"), {QStringLiteral("-E"), QStringLiteral("%fedora")});
  const QString platformVersion = platformVersionResult.stdout.trimmed();
  return isValidFedoraRelease(platformVersion) ? platformVersion : QString();
}

// Building the kernel modules takes many minutes on slow processors.
constexpr int kRebuildTimeoutMs = 45 * 60 * 1000;

} // namespace

NvidiaInstaller::NvidiaInstaller(QObject *parent)
    : QObject(parent),
      m_transaction(new RoControl::DriverTransactionManager(this)) {
  m_cancelRequested = std::make_shared<std::atomic_bool>(false);
  refreshProprietaryAgreement();
}

void NvidiaInstaller::setTransactionManager(
    RoControl::DriverTransactionManager *manager) {
  if (!manager || m_transaction == manager) {
    return;
  }
  if (m_transaction && m_transaction->parent() == this) {
    m_transaction->deleteLater();
  }
  m_transaction = manager;
}

QObject *NvidiaInstaller::transaction() const { return m_transaction; }

void NvidiaInstaller::setBusy(bool busy) {
  if (m_busy == busy) {
    return;
  }

  m_busy = busy;
  emit busyChanged();
}

void NvidiaInstaller::runAsyncTask(const std::function<void()> &task) {
  if (m_busy || (m_transaction && m_transaction->active())) {
    emit progressMessage(tr("Another driver operation is already running."));
    return;
  }

  m_cancelRequested->store(false, std::memory_order_relaxed);
  setBusy(true);

  QThread *thread = QThread::create(task);
  connect(thread, &QThread::finished, this, [this, thread]() {
    setBusy(false);
    thread->deleteLater();
  });
  thread->start();
}

void NvidiaInstaller::cancelOperation() {
  if (!m_busy) {
    emit progressMessage(tr("No driver operation is running."));
    return;
  }

  m_cancelRequested->store(true, std::memory_order_relaxed);
  emit progressMessage(
      tr("Cancel requested. Waiting for the active command to stop safely..."));
}

void NvidiaInstaller::setProprietaryAgreement(bool required,
                                              const QString &text) {
  if (m_proprietaryAgreementRequired == required &&
      m_proprietaryAgreementText == text) {
    return;
  }

  m_proprietaryAgreementRequired = required;
  m_proprietaryAgreementText = text;
  emit proprietaryAgreementChanged();
}

void NvidiaInstaller::refreshProprietaryAgreement() {
  setProprietaryAgreement(
      true,
      tr("The NVIDIA driver is covered by NVIDIA's own software license.\n\n"
         "- The software is licensed to you, not sold.\n"
         "- You may install and use it only as the license and applicable law "
         "allow.\n"
         "- Its open-source parts, such as the open kernel modules, keep their "
         "own licenses.\n\n"
         "Continue only if you accept these terms."));
}

void NvidiaInstaller::install(bool agreementAccepted) {
  refreshProprietaryAgreement();

  if (m_busy || (m_transaction && m_transaction->active())) {
    emit installFinished(false,
                         tr("Another driver operation is already running."));
    return;
  }

  const bool accepted = !m_proprietaryAgreementRequired || agreementAccepted;
  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard, accepted]() {
    if (!guard || !guard->m_transaction) {
      return;
    }

    const QString platformVersion = detectFedoraReleaseVersion();

    // An unsupported or unidentified card gets no package here; the preflight
    // checks stop the transaction and say why.
    const NvidiaSupport::Branch branch = NvidiaSupport::systemBranch();
    if (NvidiaSupport::hasInstallableDriver(branch)) {
      emitProgressAsync(guard,
                        NvidiaInstaller::tr("Driver package for this card: %1")
                            .arg(NvidiaSupport::kernelPackage(branch)));
    }

    QList<CommandRunner::PrivilegedAction> actions;
    if (!platformVersion.isEmpty()) {
      actions.append(
          {QStringLiteral("nvidia-enable-rpmfusion"), {platformVersion}});
    }
    actions.append({QStringLiteral("nvidia-install-driver"),
                    {NvidiaSupport::helperBranchArgument(branch)}});
    actions.append(RoControl::DriverTransactionManager::preparationActions());

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::InstallDriver,
        QString(), actions, guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); },
        accepted);

    QMetaObject::invokeMethod(
        guard,
        [guard, txResult]() {
          if (guard) {
            emit guard->installFinished(txResult.success, txResult.message);
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::remove() {
  if (m_busy || (m_transaction && m_transaction->active())) {
    emit removeFinished(false,
                        tr("Another driver operation is already running."));
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard || !guard->m_transaction) {
      return;
    }

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append({QStringLiteral("nvidia-remove-driver"), {}});
    actions.append({QStringLiteral("nvidia-rebuild-initramfs"), {}});
    actions.append({QStringLiteral("nvidia-configure-boot-args"),
                    {QStringLiteral("--remove")}});

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::RemoveDriver, QString(),
        actions, guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); }, true);

    QMetaObject::invokeMethod(
        guard,
        [guard, txResult]() {
          if (guard) {
            emit guard->removeFinished(txResult.success, txResult.message);
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::deepClean() {
  if (m_busy || (m_transaction && m_transaction->active())) {
    emit removeFinished(false,
                        tr("Another driver operation is already running."));
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard || !guard->m_transaction) {
      return;
    }

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append({QStringLiteral("nvidia-deep-clean"), {}});
    actions.append({QStringLiteral("nvidia-rebuild-initramfs"), {}});
    actions.append({QStringLiteral("nvidia-configure-boot-args"),
                    {QStringLiteral("--remove")}});

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::DeepClean, QString(),
        actions, guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); }, true);

    QMetaObject::invokeMethod(
        guard,
        [guard, txResult]() {
          if (guard) {
            emit guard->removeFinished(txResult.success, txResult.message);
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::rebuildKernelModules() {
  if (m_busy || (m_transaction && m_transaction->active())) {
    emit installFinished(false,
                         tr("Another driver operation is already running."));
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard || !guard->m_transaction) {
      return;
    }

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::RebuildKernelModules,
        QString(),
        RoControl::DriverTransactionManager::preparationActions(true),
        guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); }, true,
        kRebuildTimeoutMs);

    QMetaObject::invokeMethod(
        guard,
        [guard, txResult]() {
          if (guard) {
            emit guard->installFinished(txResult.success, txResult.message);
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::installVideoCodecs(const QString &vendor) {
  if (m_busy || (m_transaction && m_transaction->active())) {
    emit installFinished(false,
                         tr("Another driver operation is already running."));
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard, vendor]() {
    if (!guard) {
      return;
    }
    emitProgressAsync(
        guard, NvidiaInstaller::tr("Installing hardware video decoding..."));

    QList<CommandRunner::PrivilegedAction> actions;
    const QString platformVersion = detectFedoraReleaseVersion();
    if (!platformVersion.isEmpty()) {
      actions.append(
          {QStringLiteral("nvidia-enable-rpmfusion"), {platformVersion}});
    }
    actions.append({QStringLiteral("gpu-install-video-codecs"), {vendor}});

    CommandRunner runner;
    CommandRunner::RunOptions options;
    options.cancelRequested = guard->m_cancelRequested;
    const auto result = runner.runPrivilegedActionBatch(actions, options);
    RoControl::HardwareProbe::invalidateDriverCaches();
    const QString message =
        result.success()
            ? NvidiaInstaller::tr("Hardware video decoding is installed. "
                                  "Restart open browsers and video players to "
                                  "use it.")
            : NvidiaInstaller::tr("Hardware video decoding could not be "
                                  "installed: %1")
                  .arg(result.stderr.trimmed().section(QLatin1Char('\n'), -1));
    QMetaObject::invokeMethod(
        guard,
        [guard, ok = result.success(), message]() {
          if (guard) {
            emit guard->installFinished(ok, message);
          }
        },
        Qt::QueuedConnection);
  });
}

QString NvidiaInstaller::secureBootEnrollCommand() {
  return QStringLiteral(
      "sudo mokutil --import /etc/pki/akmods/certs/public_key.der");
}

bool NvidiaInstaller::openSecureBootEnrollTerminal() {
  const QString konsole =
      QStandardPaths::findExecutable(QStringLiteral("konsole"));
  if (konsole.isEmpty()) {
    return false;
  }
  return QProcess::startDetached(
      konsole, QStringList{QStringLiteral("--hold"), QStringLiteral("-e")} +
                   secureBootEnrollCommand().split(QLatin1Char(' ')));
}

void NvidiaInstaller::retryLastOperation(bool agreementAccepted) {
  if (!m_transaction) {
    return;
  }

  using Op = RoControl::DriverTransactionManager::Operation;
  const Op nextOp = m_transaction->recommendedRetryOperation();
  switch (nextOp) {
  case Op::InstallDriver:
    install(agreementAccepted);
    break;
  case Op::RemoveDriver:
    remove();
    break;
  case Op::DeepClean:
    deepClean();
    break;
  case Op::RebuildKernelModules:
    rebuildKernelModules();
    break;
  default:
    emit progressMessage(tr("No retryable installer operation is recorded."));
    break;
  }
}
