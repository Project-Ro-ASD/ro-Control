#include "updater.h"
#include "asyncrunner.h"
#include "detector.h"
#include "drivertransaction.h"
#include "nvidiasupport.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/hardwareprobe.h"
#include "system/sessionutil.h"
#include "versionparser.h"

#include <QStandardPaths>
#include <QThread>
#include <QVersionNumber>
#include <QtGlobal>

namespace {

QStringList commonVersionLockedDriverPackages() { return {}; }

QStringList floatingDriverPackages(const QString &kernelPackageName) {
  const QString suffix = kernelPackageName.mid(
      QStringLiteral("akmod-nvidia").size()); // "" or "-580xx"
  return {
      QStringLiteral("nvidia-modprobe"),
      QStringLiteral("nvidia-persistenced"),
      QStringLiteral("nvidia-settings") + suffix,
  };
}

QString quotedList(const QStringList &values) {
  QStringList quoted;
  quoted.reserve(values.size());
  for (const QString &value : values) {
    quoted << QStringLiteral("`%1`").arg(value);
  }
  return quoted.join(QStringLiteral(", "));
}

struct UpdateStatusSnapshot {
  QString currentVersion;
  QString latestVersion;
  QString latestPackageVersion;
  QStringList availableVersions;
  bool remoteCatalogAvailable = false;
  bool updateAvailable = false;
  QString message;
};

QString firstNonEmptyLine(const QString &text) {
  const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (const QString &line : lines) {
    const QString trimmedLine = line.trimmed();
    if (!trimmedLine.isEmpty()) {
      return trimmedLine;
    }
  }

  return {};
}

// The installed kernel package, or the one this system's GPU needs.
QString detectInstalledKernelPackageName() {
  const auto snap = RoControl::HardwareProbe::queryRpmPackages(
      NvidiaSupport::kernelPackages());
  for (const QString &package : NvidiaSupport::kernelPackages()) {
    if (package != QStringLiteral("akmod-nvidia-open") &&
        snap.installedPackages.contains(package))
      return package;
  }
  const QString needed =
      NvidiaSupport::kernelPackage(NvidiaSupport::systemBranch());
  return needed.isEmpty() ? QStringLiteral("akmod-nvidia") : needed;
}

QString queryLatestRemotePackageVersion(CommandRunner &runner,
                                        const QString &kernelPackageName) {
  const auto result = runner.run(
      QStringLiteral("dnf"),
      {QStringLiteral("--refresh"), QStringLiteral("repoquery"),
       QStringLiteral("--latest-limit"), QStringLiteral("1"),
       QStringLiteral("--qf"),
       QStringLiteral("%{epoch}:%{version}-%{release}\\n"), kernelPackageName});

  if (!result.success()) {
    return {};
  }

  return firstNonEmptyLine(result.stdout);
}

bool isNewerDriverVersion(const QString &currentVersion,
                          const QString &latestVersion) {
  const QString normalizedCurrent =
      NvidiaVersionParser::normalizedDriverVersion(currentVersion);
  const QString normalizedLatest =
      NvidiaVersionParser::normalizedDriverVersion(latestVersion);
  if (normalizedCurrent.isEmpty() || normalizedLatest.isEmpty()) {
    return false;
  }

  return QVersionNumber::compare(QVersionNumber::fromString(normalizedCurrent),
                                 QVersionNumber::fromString(normalizedLatest)) <
         0;
}

// "Latest" is what the package repositories offer: that is the only version
// ro-Control can install, whatever NVIDIA lists on its website.
UpdateStatusSnapshot collectUpdateStatus() {
  UpdateStatusSnapshot snapshot;
  NvidiaDetector detector;
  const QString kernelPackageName = detectInstalledKernelPackageName();
  // Compare packages: after an update the old module runs until a restart.
  snapshot.currentVersion = detector.detectDriverPackageVersion();

  const QString architectureSupportMessage =
      CapabilityProbe::roAsdNvidiaDriverFlowSupportMessage();
  if (!architectureSupportMessage.isEmpty()) {
    snapshot.message = architectureSupportMessage;
    return snapshot;
  }

  if (QStandardPaths::findExecutable(QStringLiteral("dnf")).isEmpty()) {
    snapshot.message = NvidiaUpdater::tr("dnf not found.");
    return snapshot;
  }

  CommandRunner runner;
  const auto listResult =
      runner.run(QStringLiteral("dnf"),
                 {QStringLiteral("--refresh"), QStringLiteral("list"),
                  QStringLiteral("--showduplicates"), kernelPackageName});
  if (listResult.success()) {
    snapshot.availableVersions =
        NvidiaVersionParser::parseAvailablePackageVersions(listResult.stdout,
                                                           kernelPackageName);
  }
  snapshot.latestPackageVersion =
      queryLatestRemotePackageVersion(runner, kernelPackageName);
  if (snapshot.latestPackageVersion.isEmpty() &&
      !snapshot.availableVersions.isEmpty()) {
    snapshot.latestPackageVersion = snapshot.availableVersions.constLast();
  }
  snapshot.latestVersion = NvidiaVersionParser::normalizedDriverVersion(
      snapshot.latestPackageVersion);
  snapshot.remoteCatalogAvailable = !snapshot.latestVersion.isEmpty();

  if (snapshot.latestVersion.isEmpty()) {
    snapshot.message =
        snapshot.currentVersion.isEmpty()
            ? NvidiaUpdater::tr("The driver is not in the enabled package "
                                "repositories yet. Installing it also enables "
                                "RPM Fusion.")
            : NvidiaUpdater::tr("The package repositories could not be "
                                "checked. Check your internet connection.");
    return snapshot;
  }

  snapshot.updateAvailable =
      isNewerDriverVersion(snapshot.currentVersion, snapshot.latestVersion);
  snapshot.message = snapshot.currentVersion.isEmpty()
                         ? NvidiaUpdater::tr("Version %1 is ready to install.")
                               .arg(snapshot.latestVersion)
                     : snapshot.updateAvailable
                         ? NvidiaUpdater::tr("Version %1 is available.")
                               .arg(snapshot.latestVersion)
                         : NvidiaUpdater::tr("The driver is up to date.");
  return snapshot;
}

} // namespace

NvidiaUpdater::NvidiaUpdater(QObject *parent)
    : QObject(parent),
      m_transaction(new RoControl::DriverTransactionManager(this)) {
  m_cancelRequested = std::make_shared<std::atomic_bool>(false);
}

void NvidiaUpdater::setTransactionManager(
    RoControl::DriverTransactionManager *manager) {
  if (!manager || m_transaction == manager) {
    return;
  }
  if (m_transaction && m_transaction->parent() == this) {
    m_transaction->deleteLater();
  }
  m_transaction = manager;
}

QObject *NvidiaUpdater::transaction() const { return m_transaction; }

void NvidiaUpdater::setBusy(bool busy) {
  if (m_busy == busy) {
    return;
  }

  m_busy = busy;
  emit busyChanged();
}

void NvidiaUpdater::runAsyncTask(const std::function<void()> &task) {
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

void NvidiaUpdater::cancelOperation() {
  if (!m_busy) {
    emit progressMessage(tr("No driver operation is running."));
    return;
  }

  m_cancelRequested->store(true, std::memory_order_relaxed);
  emit progressMessage(
      tr("Cancel requested. Waiting for the active command to stop safely..."));
}

void NvidiaUpdater::setLatestVersion(const QString &version) {
  if (m_latestVersion == version) {
    return;
  }

  m_latestVersion = version;
  emit latestVersionChanged();
}

void NvidiaUpdater::setAvailableVersions(const QStringList &versions) {
  if (m_availableVersions == versions) {
    return;
  }

  m_availableVersions = versions;
  emit availableVersionsChanged();
}

SessionUtil::SessionInfo NvidiaUpdater::detectSessionInfo() const {
  return SessionUtil::detectSessionInfo();
}

QString NvidiaUpdater::detectInstalledKernelPackageName() const {
  return ::detectInstalledKernelPackageName();
}

QStringList
NvidiaUpdater::buildDriverTargets(const QString &version,
                                  const QString &sessionType,
                                  const QString &kernelPackageName) const {
  Q_UNUSED(sessionType);
  QStringList versionLockedPackages;
  if (!kernelPackageName.isEmpty()) {
    versionLockedPackages.append(kernelPackageName);
  }
  const QStringList locked = commonVersionLockedDriverPackages();
  for (const QString &pkg : locked) {
    versionLockedPackages.append(pkg);
  }

  QStringList targets = NvidiaVersionParser::buildVersionedPackageSpecs(
      versionLockedPackages, version);
  const QStringList floating = floatingDriverPackages(kernelPackageName);
  for (const QString &pkg : floating) {
    targets.append(pkg);
  }
  return targets;
}

QStringList NvidiaUpdater::buildTransactionArguments(
    const QString &requestedVersion, const QString &installedVersion,
    const QString &sessionType, const QString &kernelPackageName) const {
  const QString normalizedRequestedVersion = requestedVersion.trimmed();
  const QString normalizedInstalledVersion = installedVersion.trimmed();
  const QString targetVersion = normalizedRequestedVersion.isEmpty()
                                    ? m_latestPackageVersion.trimmed()
                                    : normalizedRequestedVersion;

  QStringList args;
  if (normalizedInstalledVersion.isEmpty()) {
    args.append(QStringLiteral("install"));
  } else if (!targetVersion.isEmpty()) {
    args.append(QStringLiteral("distro-sync"));
  } else {
    // Installing the named NVIDIA package set keeps the transaction scoped to
    // the driver stack instead of invoking a broad system update.
    args.append(QStringLiteral("install"));
  }

  args.append(QStringLiteral("-y"));
  args.append(QStringLiteral("--refresh"));
  args.append(QStringLiteral("--best"));

  if (!normalizedInstalledVersion.isEmpty()) {
    args.append(QStringLiteral("--allowerasing"));
  }

  const QStringList driverTargets =
      buildDriverTargets(targetVersion, sessionType, kernelPackageName);
  for (const QString &target : driverTargets) {
    args.append(target);
  }
  return args;
}

void NvidiaUpdater::refreshAvailableVersions() {
  QPointer<NvidiaUpdater> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    UpdateStatusSnapshot snapshot = collectUpdateStatus();
    QMetaObject::invokeMethod(
        guard,
        [guard, snapshot]() {
          if (!guard) {
            return;
          }

          guard->m_latestPackageVersion = snapshot.latestPackageVersion;
          guard->setAvailableVersions(snapshot.availableVersions);
        },
        Qt::QueuedConnection);
  });
}

void NvidiaUpdater::checkForUpdate() {
  // TR: Her kontrol denemesinde UI'ye gorunur bir baslangic mesaji gonder.
  // EN: Always emit a visible start message for each check request.
  emit progressMessage(tr("Starting update check..."));

  QPointer<NvidiaUpdater> guard(this);
  runAsyncTask([guard]() {
    if (!guard) {
      return;
    }

    const UpdateStatusSnapshot snapshot = collectUpdateStatus();
    QMetaObject::invokeMethod(
        guard,
        [guard, snapshot]() {
          if (!guard) {
            return;
          }

          if (guard->m_currentVersion != snapshot.currentVersion) {
            guard->m_currentVersion = snapshot.currentVersion;
            emit guard->currentVersionChanged();
          }

          if (guard->m_updateAvailable != snapshot.updateAvailable) {
            guard->m_updateAvailable = snapshot.updateAvailable;
            emit guard->updateAvailableChanged();
          }

          guard->m_latestPackageVersion = snapshot.latestPackageVersion;
          guard->setLatestVersion(snapshot.latestVersion);
          guard->setAvailableVersions(snapshot.availableVersions);
          const bool success = snapshot.updateAvailable ||
                               !snapshot.latestVersion.isEmpty() ||
                               snapshot.remoteCatalogAvailable ||
                               snapshot.currentVersion.isEmpty();
          emit guard->checkFinished(success, snapshot.message);
        },
        Qt::QueuedConnection);
  });
}

void NvidiaUpdater::applyUpdate() { applyVersion(QString()); }

void NvidiaUpdater::applyVersion(const QString &version) {
  if (m_busy || (m_transaction && m_transaction->active())) {
    emit updateFinished(false,
                        tr("Another driver operation is already running."));
    return;
  }

  const QString trimmedVersion = version.trimmed();
  const QStringList knownVersions = m_availableVersions;
  QPointer<NvidiaUpdater> guard(this);

  runAsyncTask([guard, trimmedVersion, knownVersions]() {
    if (!guard || !guard->m_transaction) {
      return;
    }

    if (!trimmedVersion.isEmpty() && !knownVersions.contains(trimmedVersion)) {
      QMetaObject::invokeMethod(
          guard,
          [guard]() {
            if (guard) {
              emit guard->updateFinished(
                  false, NvidiaUpdater::tr(
                             "Selected version not found in the repository."));
            }
          },
          Qt::QueuedConnection);
      return;
    }

    NvidiaDetector detector;
    const QString installedVersion = detector.installedDriverVersion();
    const QString sessionType = QStringLiteral("wayland");
    const QString kernelPackageName = guard->detectInstalledKernelPackageName();

    emitProgressAsync(
        guard, trimmedVersion.isEmpty()
                   ? NvidiaUpdater::tr(
                         "Updating NVIDIA driver to the latest version...")
                   : NvidiaUpdater::tr(
                         "Switching NVIDIA driver to selected version: %1")
                         .arg(trimmedVersion));

    QString targetVersion = trimmedVersion.isEmpty()
                                ? guard->m_latestPackageVersion.trimmed()
                                : trimmedVersion;
    if (targetVersion.isEmpty()) {
      CommandRunner runner;
      targetVersion =
          queryLatestRemotePackageVersion(runner, kernelPackageName);
    }
    const QString transactionMode =
        installedVersion.trimmed().isEmpty()
            ? QStringLiteral("install")
            : (!targetVersion.isEmpty() ? QStringLiteral("distro-sync")
                                        : QStringLiteral("install"));
    emitProgressAsync(
        guard, NvidiaUpdater::tr("Driver transaction kernel package: `%1`")
                   .arg(kernelPackageName));
    const QString transactionPackagesMessage =
        NvidiaUpdater::tr("Driver transaction packages for %1: %2")
            .arg(NvidiaUpdater::tr("Wayland"))
            .arg(quotedList(guard->buildDriverTargets(
                targetVersion, sessionType, kernelPackageName)));
    emitProgressAsync(guard, transactionPackagesMessage);

    QStringList updateActionArgs{transactionMode, kernelPackageName};
    if (!targetVersion.isEmpty()) {
      updateActionArgs.append(targetVersion);
    }

    QList<CommandRunner::PrivilegedAction> actions;
    actions.append({QStringLiteral("nvidia-update-driver"), updateActionArgs});
    actions.append(RoControl::DriverTransactionManager::preparationActions());

    const auto op =
        trimmedVersion.isEmpty()
            ? RoControl::DriverTransactionManager::Operation::UpdateDriver
            : RoControl::DriverTransactionManager::Operation::SwitchVersion;
    const auto txResult = guard->m_transaction->executeTransaction(
        op, targetVersion, actions, guard->m_cancelRequested,
        [guard](const QString &line) { emitProgressAsync(guard, line); }, true);

    if (!txResult.success) {
      const QString error = txResult.message;
      QMetaObject::invokeMethod(
          guard,
          [guard, error]() {
            if (guard) {
              emit guard->updateFinished(false, error);
            }
          },
          Qt::QueuedConnection);
      return;
    }

    if (txResult.noChange) {
      const UpdateStatusSnapshot snapshot = collectUpdateStatus();
      const QString noChangeMessage =
          trimmedVersion.isEmpty()
              ? NvidiaUpdater::tr(
                    "Driver is already at the latest available version.")
              : NvidiaUpdater::tr(
                    "Selected driver version is already installed.");

      QMetaObject::invokeMethod(
          guard,
          [guard, snapshot, noChangeMessage]() {
            if (!guard) {
              return;
            }

            if (guard->m_currentVersion != snapshot.currentVersion) {
              guard->m_currentVersion = snapshot.currentVersion;
              emit guard->currentVersionChanged();
            }
            if (guard->m_updateAvailable != snapshot.updateAvailable) {
              guard->m_updateAvailable = snapshot.updateAvailable;
              emit guard->updateAvailableChanged();
            }
            guard->m_latestPackageVersion = snapshot.latestPackageVersion;
            guard->setLatestVersion(snapshot.latestVersion);
            guard->setAvailableVersions(snapshot.availableVersions);
            emit guard->progressMessage(noChangeMessage);
            emit guard->updateFinished(true, noChangeMessage);
          },
          Qt::QueuedConnection);
      return;
    }

    const UpdateStatusSnapshot snapshot = collectUpdateStatus();
    const QString successMessage = txResult.message;

    QMetaObject::invokeMethod(
        guard,
        [guard, snapshot, successMessage]() {
          if (!guard) {
            return;
          }

          if (guard->m_currentVersion != snapshot.currentVersion) {
            guard->m_currentVersion = snapshot.currentVersion;
            emit guard->currentVersionChanged();
          }
          if (guard->m_updateAvailable != snapshot.updateAvailable) {
            guard->m_updateAvailable = snapshot.updateAvailable;
            emit guard->updateAvailableChanged();
          }
          guard->m_latestPackageVersion = snapshot.latestPackageVersion;
          guard->setLatestVersion(snapshot.latestVersion);
          guard->setAvailableVersions(snapshot.availableVersions);
          emit guard->progressMessage(snapshot.message);
          emit guard->updateFinished(true, successMessage);
        },
        Qt::QueuedConnection);
  });
}
