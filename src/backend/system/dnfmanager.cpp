// DNF paket yoneticisi

#include "dnfmanager.h"
#include "capabilityprobe.h"
#include "commandrunner.h"

#include <QRegularExpression>

namespace {

constexpr int kMaxPackageArguments = 64;

bool isValidPackageName(const QString &packageName) {
  static const QRegularExpression kPattern(
      QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,127}$"));
  return kPattern.match(packageName).hasMatch();
}

CommandRunner::Result validatePackageList(const QStringList &packages,
                                          bool requireNonEmpty,
                                          const QString &emptyError) {
  if (requireNonEmpty && packages.isEmpty()) {
    return CommandRunner::Result{
        .exitCode = -1, .stdout = {}, .stderr = emptyError};
  }
  if (packages.size() > kMaxPackageArguments) {
    return CommandRunner::Result{
        .exitCode = 64,
        .stdout = {},
        .stderr = QStringLiteral("Too many package arguments provided.")};
  }
  for (const QString &pkg : packages) {
    if (!isValidPackageName(pkg)) {
      return CommandRunner::Result{
          .exitCode = 64,
          .stdout = {},
          .stderr = QStringLiteral("Invalid package name provided.")};
    }
  }
  return CommandRunner::Result{.exitCode = 0, .stdout = {}, .stderr = {}};
}

CommandRunner::Result dnfUnavailableResult() {
  return CommandRunner::Result{
      .exitCode = -1,
      .stdout = {},
      .stderr = QStringLiteral("dnf not found."),
  };
}

} // namespace

DnfManager::DnfManager(QObject *parent) : QObject(parent) {
  connect(&m_runner, &CommandRunner::outputLine, this,
          &DnfManager::progressMessage);
  connect(&m_runner, &CommandRunner::errorLine, this,
          &DnfManager::progressMessage);
}

bool DnfManager::isAvailable() const {
  return CapabilityProbe::isToolAvailable(QStringLiteral("dnf"));
}

QVariantMap DnfManager::updateCandidates(bool refreshMetadata) {
  const QString source =
      refreshMetadata ? QStringLiteral("repository") : QStringLiteral("cache");
  const QString dnf = QStringLiteral("dnf5");
  if (CommandRunner::resolveProgramPath(dnf).isEmpty())
    return {{QStringLiteral("state"), QStringLiteral("unsupported")},
            {QStringLiteral("source"), source}};

  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = refreshMetadata ? 90000 : 20000;
  const auto reply = runner.run(
      dnf,
      {refreshMetadata ? QStringLiteral("--refresh")
                       : QStringLiteral("--cacheonly"),
       QStringLiteral("--quiet"), QStringLiteral("repoquery"),
       QStringLiteral("--upgrades"), QStringLiteral("--latest-limit=1"),
       QStringLiteral("--queryformat"),
       QStringLiteral("ro-control-package|%{name}|%{evr}|%{arch}\\n")},
      options);
  if (!reply.success())
    return {{QStringLiteral("state"), QStringLiteral("unavailable")},
            {QStringLiteral("error"), reply.stderr.trimmed()},
            {QStringLiteral("source"), source}};

  QVariantList packages;
  for (const auto &line :
       reply.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
    const auto fields = line.split(QLatin1Char('|'));
    if (fields.size() != 4 ||
        fields.first() != QStringLiteral("ro-control-package") ||
        fields.at(1).isEmpty() || fields.at(2).isEmpty() ||
        fields.at(3).isEmpty())
      return {{QStringLiteral("state"), QStringLiteral("invalid_response")},
              {QStringLiteral("source"), source}};
    packages.append(
        QVariantMap{{QStringLiteral("name"), fields.at(1)},
                    {QStringLiteral("version"), fields.at(2)},
                    {QStringLiteral("architecture"), fields.at(3)}});
  }
  // Missing or skipped repositories must not be reported as a clean system.
  return {{QStringLiteral("state"), reply.stderr.trimmed().isEmpty()
                                        ? QStringLiteral("ready")
                                        : QStringLiteral("partial")},
          {QStringLiteral("error"), reply.stderr.trimmed()},
          {QStringLiteral("source"), source},
          {QStringLiteral("packages"), packages}};
}

QVariantMap DnfManager::previewUpgrade(bool refreshMetadata) {
  const QString dnf = QStringLiteral("dnf5");
  QVariantMap preview{
      {QStringLiteral("source"), refreshMetadata ? QStringLiteral("repository")
                                                 : QStringLiteral("cache")}};
  if (CommandRunner::resolveProgramPath(dnf).isEmpty()) {
    preview.insert(QStringLiteral("state"), QStringLiteral("unsupported"));
    return preview;
  }

  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = refreshMetadata ? 90000 : 30000;
  const auto result =
      runner.run(dnf,
                 {refreshMetadata ? QStringLiteral("--refresh")
                                  : QStringLiteral("--cacheonly"),
                  QStringLiteral("--assumeno"), QStringLiteral("--color=never"),
                  QStringLiteral("upgrade")},
                 options);
  preview.insert(QStringLiteral("state"),
                 result.exitCode == 0 ? QStringLiteral("ready")
                                      : QStringLiteral("not_completed"));
  preview.insert(QStringLiteral("providerExitCode"), result.exitCode);
  preview.insert(QStringLiteral("output"), result.stdout.trimmed());
  preview.insert(QStringLiteral("error"), result.stderr.trimmed());
  return preview;
}

CommandRunner::Result DnfManager::checkUpdates(const QStringList &packages) {
  if (!isAvailable()) {
    return dnfUnavailableResult();
  }

  const auto validation = validatePackageList(packages, false, {});
  if (!validation.success()) {
    return validation;
  }

  QStringList args{QStringLiteral("check-update")};
  if (!packages.isEmpty()) {
    args << QStringLiteral("--") << packages;
  }
  return m_runner.run(QStringLiteral("dnf"), args);
}

CommandRunner::Result DnfManager::installPackages(const QStringList &packages) {
  if (!isAvailable()) {
    return dnfUnavailableResult();
  }

  const auto validation = validatePackageList(
      packages, true, QStringLiteral("No packages provided for install."));
  if (!validation.success()) {
    return validation;
  }

  return m_runner.runPrivilegedAction(QStringLiteral("dnf-install"), packages);
}

CommandRunner::Result DnfManager::removePackages(const QStringList &packages) {
  if (!isAvailable()) {
    return dnfUnavailableResult();
  }

  const auto validation = validatePackageList(
      packages, true, QStringLiteral("No packages provided for remove."));
  if (!validation.success()) {
    return validation;
  }

  return m_runner.runPrivilegedAction(QStringLiteral("dnf-remove"), packages);
}

CommandRunner::Result DnfManager::updatePackages(const QStringList &packages) {
  if (!isAvailable()) {
    return dnfUnavailableResult();
  }

  const auto validation = validatePackageList(packages, false, {});
  if (!validation.success()) {
    return validation;
  }

  return m_runner.runPrivilegedAction(QStringLiteral("dnf-update"), packages);
}

CommandRunner::Result DnfManager::cleanAll() {
  if (!isAvailable()) {
    return dnfUnavailableResult();
  }

  return m_runner.runPrivilegedAction(QStringLiteral("dnf-clean-all"));
}
