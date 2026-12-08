#include "installer.h"

#include "asyncrunner.h"
#include "detector.h"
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

QString commandError(const CommandRunner::Result &result,
                     const QString &fallback = QString()) {
  const QString stderrText = result.stderr.trimmed();
  if (!stderrText.isEmpty()) {
    return stderrText;
  }

  const QString stdoutText = result.stdout.trimmed();
  if (!stdoutText.isEmpty()) {
    return stdoutText;
  }

  return fallback;
}

bool commandCanceled(const CommandRunner::Result &result) {
  return result.exitCode == -3;
}

QString missingNvidiaHardwareMessage() {
  NvidiaDetector detector;
  if (detector.hasNvidiaGpu() || detector.isDriverInstalled()) {
    return {};
  }

  return NvidiaInstaller::tr(
      "No NVIDIA GPU or installed NVIDIA driver was detected. In a virtual "
      "machine, attach or passthrough an NVIDIA GPU before starting driver "
      "installation.");
}

QString blockedDriverSwitchMessage(const QString &targetSource) {
  NvidiaDetector detector;
  const auto info = detector.detect();

  if (targetSource == QStringLiteral("closed-source") &&
      info.openSourceDriverInstalled) {
    return NvidiaInstaller::tr(
        "NVIDIA Open Kernel Modules detected. Run Deep Clean before installing "
        "the proprietary NVIDIA kernel module.");
  }
  if (targetSource == QStringLiteral("open-source") &&
      info.closedSourceDriverInstalled) {
    return NvidiaInstaller::tr(
        "Proprietary NVIDIA kernel module detected. Run Deep Clean before "
        "installing NVIDIA Open Kernel Modules.");
  }

  return {};
}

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

} // namespace

NvidiaInstaller::NvidiaInstaller(QObject *parent) : QObject(parent) {
  m_cancelRequested = std::make_shared<std::atomic_bool>(false);
  refreshProprietaryAgreement();
}

void NvidiaInstaller::setBusy(bool busy) {
  if (m_busy == busy) {
    return;
  }

  m_busy = busy;
  emit busyChanged();
}

void NvidiaInstaller::runAsyncTask(const std::function<void()> &task) {
  if (m_busy) {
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

  const QString hardwareMessage = missingNvidiaHardwareMessage();
  if (!hardwareMessage.isEmpty()) {
    emit installFinished(false, hardwareMessage);
    return;
  }

  const QString switchMessage =
      blockedDriverSwitchMessage(QStringLiteral("closed-source"));
  if (!switchMessage.isEmpty()) {
    emit installFinished(false, switchMessage);
    return;
  }

  if (m_proprietaryAgreementRequired && !agreementAccepted) {
    emit installFinished(
        false, tr("NVIDIA license review confirmation is required before "
                  "installation."));
    return;
  }

  const QString architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  if (!architectureSupportMessage.isEmpty()) {
    emit installFinished(false, architectureSupportMessage);
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    CommandRunner runner;
    attachRunnerLogging(runner, guard);
    CommandRunner::RunOptions runOptions;
    runOptions.cancelRequested = guard->m_cancelRequested;

    emitProgressAsync(
        guard, NvidiaInstaller::tr("Checking RPM Fusion repositories..."));

    CommandRunner rpmRunner;
    const auto platformVersionResult =
        rpmRunner.run(QStringLiteral("rpm"),
                      {QStringLiteral("-E"), QStringLiteral("%fedora")});

    const QString platformVersion = platformVersionResult.stdout.trimmed();
    if (!isValidFedoraRelease(platformVersion)) {
      QMetaObject::invokeMethod(
          guard,
          [guard]() {
            if (guard) {
              emit guard->installFinished(
                  false, NvidiaInstaller::tr(
                             "Platform version could not be detected."));
            }
          },
          Qt::QueuedConnection);
      return;
    }

    const SessionUtil::SessionInfo sessionInfo =
        SessionUtil::detectSessionInfo();
    const QString sessionType = sessionInfo.type.trimmed().toLower();
    if (sessionType != QStringLiteral("wayland")) {
      QMetaObject::invokeMethod(
          guard,
          [guard]() {
            if (guard) {
              emit guard->installFinished(
                  false, NvidiaInstaller::tr(
                             "The active display session could not be detected "
                             "as Wayland. ro-Control supports Wayland driver "
                             "setup only."));
            }
          },
          Qt::QueuedConnection);
      return;
    }

    emitProgressAsync(
        guard,
        NvidiaInstaller::tr(
            "Installing the closed-source NVIDIA driver with one privileged "
            "authorization..."));
    const QString installPackagesMessage =
        NvidiaInstaller::tr("Closed-source install packages for %1: %2")
            .arg(NvidiaInstaller::tr("Wayland"))
            .arg(quotedList(buildDriverInstallTargets(
                QStringLiteral("akmod-nvidia"), sessionType)));
    emitProgressAsync(guard, installPackagesMessage);

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append(
        {QStringLiteral("nvidia-enable-rpmfusion"), {platformVersion}});
    actions.append({QStringLiteral("nvidia-install-proprietary"), {}});
    actions.append({QStringLiteral("nvidia-build-akmods"), {}});
    actions.append(buildSessionSpecificPrivilegedActions(sessionType));

    const QString detectedSessionMessage =
        NvidiaInstaller::tr("Detected %1 session via %2.")
            .arg(sessionType == QStringLiteral("wayland")
                     ? NvidiaInstaller::tr("Wayland")
                     : sessionType,
                 sessionInfo.source.isEmpty()
                     ? NvidiaInstaller::tr("session probe")
                     : sessionInfo.source);
    emitProgressAsync(guard, detectedSessionMessage);

    auto result = runner.runPrivilegedActionBatch(actions, runOptions);
    if (!result.success()) {
      const QString error =
          commandCanceled(result)
              ? NvidiaInstaller::tr("Operation canceled by user.")
              : NvidiaInstaller::tr("Installation failed: ") +
                    commandError(result);
      QMetaObject::invokeMethod(
          guard,
          [guard, error]() {
            if (guard) {
              emit guard->installFinished(false, error);
            }
          },
          Qt::QueuedConnection);
      return;
    }

    QMetaObject::invokeMethod(
        guard,
        [guard]() {
          if (guard) {
            emit guard->installFinished(
                true, NvidiaInstaller::tr(
                          "The closed-source NVIDIA driver was installed "
                          "successfully. Please restart the system."));
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::installOpenSource() {
  const QString hardwareMessage = missingNvidiaHardwareMessage();
  if (!hardwareMessage.isEmpty()) {
    emit installFinished(false, hardwareMessage);
    return;
  }

  const QString switchMessage =
      blockedDriverSwitchMessage(QStringLiteral("open-source"));
  if (!switchMessage.isEmpty()) {
    emit installFinished(false, switchMessage);
    return;
  }

  const QString architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  if (!architectureSupportMessage.isEmpty()) {
    emit installFinished(false, architectureSupportMessage);
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    CommandRunner runner;
    attachRunnerLogging(runner, guard);
    CommandRunner::RunOptions runOptions;
    runOptions.cancelRequested = guard->m_cancelRequested;

    emitProgressAsync(
        guard, NvidiaInstaller::tr("Installing NVIDIA Open Kernel Modules..."));

    CommandRunner rpmRunner;
    const auto platformVersionResult =
        rpmRunner.run(QStringLiteral("rpm"),
                      {QStringLiteral("-E"), QStringLiteral("%fedora")});
    const QString platformVersion = platformVersionResult.stdout.trimmed();
    if (!isValidFedoraRelease(platformVersion)) {
      QMetaObject::invokeMethod(
          guard,
          [guard]() {
            if (guard)
              emit guard->installFinished(
                  false, NvidiaInstaller::tr(
                             "Platform version could not be detected."));
          },
          Qt::QueuedConnection);
      return;
    }

    const SessionUtil::SessionInfo sessionInfo =
        SessionUtil::detectSessionInfo();
    const QString sessionType = sessionInfo.type.trimmed().toLower();
    if (sessionType != QStringLiteral("wayland")) {
      QMetaObject::invokeMethod(
          guard,
          [guard]() {
            if (guard) {
              emit guard->installFinished(
                  false, NvidiaInstaller::tr(
                             "The active display session could not be detected "
                             "as Wayland. ro-Control supports Wayland driver "
                             "setup only."));
            }
          },
          Qt::QueuedConnection);
      return;
    }

    emitProgressAsync(
        guard,
        NvidiaInstaller::tr("NVIDIA Open Kernel Modules packages: %1")
            .arg(quotedList(buildOpenSourceDriverInstallTargets(sessionType))));

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append(
        {QStringLiteral("nvidia-enable-rpmfusion"), {platformVersion}});
    actions.append({QStringLiteral("nvidia-install-open"), {}});
    actions.append({QStringLiteral("nvidia-build-akmods"), {}});
    actions.append(buildSessionSpecificPrivilegedActions(sessionType));

    const QString detectedSessionMessage =
        NvidiaInstaller::tr("Detected %1 session via %2.")
            .arg(sessionType == QStringLiteral("wayland")
                     ? NvidiaInstaller::tr("Wayland")
                     : sessionType,
                 sessionInfo.source.isEmpty()
                     ? NvidiaInstaller::tr("session probe")
                     : sessionInfo.source);
    emitProgressAsync(guard, detectedSessionMessage);

    auto result = runner.runPrivilegedActionBatch(actions, runOptions);
    if (!result.success()) {
      const QString error =
          commandCanceled(result)
              ? NvidiaInstaller::tr("Operation canceled by user.")
              : NvidiaInstaller::tr(
                    "NVIDIA Open Kernel Modules installation failed: ") +
                    commandError(result, NvidiaInstaller::tr("unknown error"));
      QMetaObject::invokeMethod(
          guard,
          [guard, error]() {
            if (guard) {
              emit guard->installFinished(false, error);
            }
          },
          Qt::QueuedConnection);
      return;
    }

    QMetaObject::invokeMethod(
        guard,
        [guard]() {
          if (guard) {
            emit guard->installFinished(
                true, NvidiaInstaller::tr(
                          "NVIDIA Open Kernel Modules were prepared "
                          "successfully. Please restart the system."));
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::remove() {
  const QString architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  if (!architectureSupportMessage.isEmpty()) {
    emit removeFinished(false, architectureSupportMessage);
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    CommandRunner runner;
    attachRunnerLogging(runner, guard);
    CommandRunner::RunOptions runOptions;
    runOptions.cancelRequested = guard->m_cancelRequested;

    emitProgressAsync(guard,
                      NvidiaInstaller::tr("Removing the NVIDIA driver..."));

    const auto result = runner.runPrivilegedAction(
        QStringLiteral("nvidia-remove-driver"), {}, runOptions);

    const bool success = result.success();
    const QString message =
        success ? NvidiaInstaller::tr("Driver removed successfully.")
                : (commandCanceled(result)
                       ? NvidiaInstaller::tr("Operation canceled by user.")
                       : NvidiaInstaller::tr("Removal failed: ") +
                             result.stderr.trimmed());
    QMetaObject::invokeMethod(
        guard,
        [guard, success, message]() {
          if (guard) {
            emit guard->removeFinished(success, message);
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::deepClean() {
  const QString architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  if (!architectureSupportMessage.isEmpty()) {
    emit removeFinished(false, architectureSupportMessage);
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    CommandRunner runner;
    attachRunnerLogging(runner, guard);
    CommandRunner::RunOptions runOptions;
    runOptions.cancelRequested = guard->m_cancelRequested;

    emitProgressAsync(
        guard, NvidiaInstaller::tr("Cleaning legacy driver leftovers..."));

    const auto cleanResult = runner.runPrivilegedAction(
        QStringLiteral("nvidia-deep-clean"), {}, runOptions);

    if (!cleanResult.success()) {
      const QString error =
          commandCanceled(cleanResult)
              ? NvidiaInstaller::tr("Operation canceled by user.")
              : NvidiaInstaller::tr("Deep clean failed: ") +
                    commandError(cleanResult,
                                 NvidiaInstaller::tr("unknown error"));
      QMetaObject::invokeMethod(
          guard,
          [guard, error]() {
            if (guard) {
              emit guard->removeFinished(false, error);
            }
          },
          Qt::QueuedConnection);
      return;
    }

    QMetaObject::invokeMethod(
        guard,
        [guard]() {
          if (guard) {
            emit guard->progressMessage(
                NvidiaInstaller::tr("Deep clean completed."));
            emit guard->removeFinished(
                true, NvidiaInstaller::tr("Legacy NVIDIA cleanup completed."));
          }
        },
        Qt::QueuedConnection);
  });
}

void NvidiaInstaller::rebuildKernelModules() {
  const QString architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  if (!architectureSupportMessage.isEmpty()) {
    emit installFinished(false, architectureSupportMessage);
    return;
  }

  QPointer<NvidiaInstaller> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    CommandRunner runner;
    attachRunnerLogging(runner, guard);
    CommandRunner::RunOptions runOptions;
    runOptions.timeoutMs = 180000;
    runOptions.cancelRequested = guard->m_cancelRequested;

    emitProgressAsync(guard,
                      NvidiaInstaller::tr(
                          "Rebuilding NVIDIA kernel modules and initramfs..."));

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append(
        {QStringLiteral("nvidia-build-akmods"), {QStringLiteral("--rebuild")}});
    actions.append({QStringLiteral("nvidia-rebuild-initramfs"), {}});

    const auto batchResult =
        runner.runPrivilegedActionBatch(actions, runOptions);
    if (!batchResult.success()) {
      const QString error =
          commandCanceled(batchResult)
              ? NvidiaInstaller::tr("Kernel module rebuild canceled by user.")
              : NvidiaInstaller::tr("Kernel module rebuild failed: ") +
                    batchResult.stderr.trimmed();
      QMetaObject::invokeMethod(
          guard,
          [guard, error]() {
            if (guard) {
              emit guard->installFinished(false, error);
            }
          },
          Qt::QueuedConnection);
      return;
    }

    QMetaObject::invokeMethod(
        guard,
        [guard]() {
          if (guard) {
            emit guard->progressMessage(NvidiaInstaller::tr(
                "Kernel modules and initramfs rebuilt successfully."));
            emit guard->installFinished(
                true, NvidiaInstaller::tr(
                          "NVIDIA kernel modules rebuilt successfully."));
          }
        },
        Qt::QueuedConnection);
  });
}
