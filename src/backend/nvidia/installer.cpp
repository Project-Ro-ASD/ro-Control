#include "installer.h"

#include "asyncrunner.h"
#include "detector.h"
#include "drivertransaction.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/sessionutil.h"

#include <QRegularExpression>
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

const QStringList kCommonNvidiaUserspacePackages = {
    QStringLiteral("nvidia-modprobe"),
    QStringLiteral("nvidia-persistenced"),
    QStringLiteral("nvidia-settings"),
};

const QStringList kOpenSourceNvidiaUserspacePackages = {
    QStringLiteral("mesa-dri-drivers"),
    QStringLiteral("mesa-vulkan-drivers"),
};

QStringList buildDriverInstallTargets(const QString &kernelPackageName,
                                      const QString &) {
  QStringList packages{kernelPackageName};
  packages << kCommonNvidiaUserspacePackages;
  return packages;
}

QStringList buildOpenSourceDriverInstallTargets(const QString &) {
  QStringList packages{QStringLiteral("akmod-nvidia-open")};
  packages << kCommonNvidiaUserspacePackages;
  packages << kOpenSourceNvidiaUserspacePackages;
  return packages;
}

QString quotedList(const QStringList &values) {
  QStringList quoted;
  quoted.reserve(values.size());
  for (const QString &value : values) {
    quoted << QStringLiteral("`%1`").arg(value);
  }
  return quoted.join(QStringLiteral(", "));
}

QList<CommandRunner::PrivilegedAction>
buildSessionSpecificPrivilegedActions(const QString &sessionType) {
  Q_UNUSED(sessionType);
  QList<CommandRunner::PrivilegedAction> actions;
  actions.append({QStringLiteral("nvidia-rebuild-initramfs"), {}});
  actions.append({QStringLiteral("nvidia-install-wayland-support"), {}});
  actions.append({QStringLiteral("nvidia-configure-boot-args"), {}});
  return actions;
}

QString detectFedoraReleaseVersion() {
  CommandRunner rpmRunner;
  const auto platformVersionResult = rpmRunner.run(
      QStringLiteral("rpm"), {QStringLiteral("-E"), QStringLiteral("%fedora")});
  const QString platformVersion = platformVersionResult.stdout.trimmed();
  return isValidFedoraRelease(platformVersion) ? platformVersion : QString();
}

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
      tr("Closed-source NVIDIA driver license summary\n\n"
         "This closed-source NVIDIA driver is provided under NVIDIA's driver "
         "software license. By accepting, you confirm that you have authority "
         "to accept the license terms and that ro-Control may start installing "
         "the closed-source driver packages.\n\n"
         "Important points:\n"
         "- The software is licensed, not sold.\n"
         "- The license is limited, revocable, non-transferable, and "
         "non-sublicensable except where NVIDIA explicitly allows it.\n"
         "- You may install and use copies of the driver software only as "
         "permitted by the license and applicable law.\n"
         "- NVIDIA does not grant extra third-party patent, codec, standards, "
         "or content rights through this driver license.\n"
         "- Open-source components, if any, remain governed by their own "
         "separate open-source licenses.\n"
         "- If you do not accept the NVIDIA license terms, do not install or "
         "use the closed-source driver.\n\n"
         "Choose Accept to continue with the closed-source installation, or "
         "Reject to cancel."));
}

void NvidiaInstaller::install() { installProprietary(false); }

void NvidiaInstaller::installProprietary(bool agreementAccepted) {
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
    const QString sessionType = QStringLiteral("wayland");

    emitProgressAsync(
        guard, NvidiaInstaller::tr("Closed-source install packages for %1: %2")
                   .arg(NvidiaInstaller::tr("Wayland"))
                   .arg(quotedList(buildDriverInstallTargets(
                       QStringLiteral("akmod-nvidia"), sessionType))));

    QList<CommandRunner::PrivilegedAction> actions;
    if (!platformVersion.isEmpty()) {
      actions.append(
          {QStringLiteral("nvidia-enable-rpmfusion"), {platformVersion}});
    }
    actions.append({QStringLiteral("nvidia-install-proprietary"), {}});
    actions.append({QStringLiteral("nvidia-build-akmods"), {}});
    actions.append(buildSessionSpecificPrivilegedActions(sessionType));

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::InstallProprietary,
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

void NvidiaInstaller::installOpenSource() {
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

    const QString platformVersion = detectFedoraReleaseVersion();
    const QString sessionType = QStringLiteral("wayland");

    emitProgressAsync(
        guard,
        NvidiaInstaller::tr("NVIDIA Open Kernel Modules packages: %1")
            .arg(quotedList(buildOpenSourceDriverInstallTargets(sessionType))));

    QList<CommandRunner::PrivilegedAction> actions;
    if (!platformVersion.isEmpty()) {
      actions.append(
          {QStringLiteral("nvidia-enable-rpmfusion"), {platformVersion}});
    }
    actions.append({QStringLiteral("nvidia-install-open"), {}});
    actions.append({QStringLiteral("nvidia-build-akmods"), {}});
    actions.append(buildSessionSpecificPrivilegedActions(sessionType));

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::InstallOpenSource,
        QString(), actions, guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); }, true);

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

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append(
        {QStringLiteral("nvidia-build-akmods"), {QStringLiteral("--rebuild")}});
    actions.append({QStringLiteral("nvidia-rebuild-initramfs"), {}});

    const auto txResult = guard->m_transaction->executeTransaction(
        RoControl::DriverTransactionManager::Operation::RebuildKernelModules,
        QString(), actions, guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); }, true,
        180000);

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

void NvidiaInstaller::retryLastOperation(bool agreementAccepted) {
  if (!m_transaction) {
    return;
  }

  using Op = RoControl::DriverTransactionManager::Operation;
  const Op nextOp = m_transaction->recommendedRetryOperation();
  switch (nextOp) {
  case Op::InstallProprietary:
    installProprietary(agreementAccepted);
    break;
  case Op::InstallOpenSource:
    installOpenSource();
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
