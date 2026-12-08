// PolicyKit helper wiring.

#include "polkit.h"

#include "capabilityprobe.h"

PolkitHelper::PolkitHelper(QObject *parent) : QObject(parent) {
  connect(&m_runner, &CommandRunner::outputLine, this,
          &PolkitHelper::progressMessage);
  connect(&m_runner, &CommandRunner::errorLine, this,
          &PolkitHelper::progressMessage);
}

bool PolkitHelper::isPkexecAvailable() const {
  return CapabilityProbe::isToolAvailable(QStringLiteral("pkexec"));
}

CommandRunner::Result
PolkitHelper::runPrivilegedAction(const QString &action,
                                  const QStringList &args) {
  if (!isPkexecAvailable()) {
    return CommandRunner::Result{.exitCode = -1,
                                 .stdout = {},
                                 .stderr = QStringLiteral("pkexec not found.")};
  }

  return m_runner.runPrivilegedAction(action, args);
}

CommandRunner::Result PolkitHelper::runPrivileged(const QString &program,
                                                  const QStringList &args) {
  return runPrivilegedAction(program, args);
}

bool PolkitHelper::canAcquirePrivilege() {
  if (!isPkexecAvailable()) {
    return false;
  }

  const QString helper = CommandRunner::resolvedHelperPath();
  if (helper.isEmpty()) {
    return false;
  }

  CommandRunner::RunOptions options;
  options.timeoutMs = 4000;
  options.retries = 0;
  const auto result = m_runner.run(QStringLiteral("pkexec"),
                                   {QStringLiteral("--disable-internal-agent"),
                                    helper, QStringLiteral("auth-check")},
                                   options);

  // Success means privilege was acquired. Exit code 126 means authorization was
  // dismissed/denied and 127 means not authorized or executable not found.
  return result.exitCode == 0;
}
