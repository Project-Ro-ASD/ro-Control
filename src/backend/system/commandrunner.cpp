#include "commandrunner.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace {

constexpr int kMaxBatchActions = 16;
constexpr int kMaxBatchLineBytes = 4096;

bool isRunningAsRoot() {
#ifdef Q_OS_UNIX
  return ::geteuid() == 0;
#else
  return false;
#endif
}

bool hasUnsafeControlChars(const QString &value) {
  for (const QChar ch : value) {
    if (ch == QLatin1Char('\0') || ch == QLatin1Char('\n') ||
        ch == QLatin1Char('\r') || ch == QLatin1Char('\t')) {
      return true;
    }
  }
  return false;
}

const QSet<QString> &allowedPrivilegedActions() {
  static const QSet<QString> kActions{
      QStringLiteral("auth-check"),
      QStringLiteral("dnf-version"),
      QStringLiteral("dnf-clean-all"),
      QStringLiteral("dnf-install"),
      QStringLiteral("dnf-remove"),
      QStringLiteral("dnf-update"),
      QStringLiteral("nvidia-enable-rpmfusion"),
      QStringLiteral("nvidia-install-proprietary"),
      QStringLiteral("nvidia-install-open"),
      QStringLiteral("nvidia-update-driver"),
      QStringLiteral("nvidia-install-wayland-support"),
      QStringLiteral("nvidia-remove-driver"),
      QStringLiteral("nvidia-deep-clean"),
      QStringLiteral("nvidia-build-akmods"),
      QStringLiteral("nvidia-rebuild-initramfs"),
      QStringLiteral("nvidia-configure-boot-args"),
      QStringLiteral("nvidia-enable-coolbits"),
      QStringLiteral("gpu-set-power-limit"),
      QStringLiteral("gpu-set-persistence-mode"),
      QStringLiteral("power-set-tuned-profile"),
      QStringLiteral("process-signal"),
      QStringLiteral("process-renice"),
      QStringLiteral("system-reboot"),
      QStringLiteral("system-reboot-firmware"),
  };
  return kActions;
}

const QSet<QString> &allowedBatchPrivilegedActions() {
  static const QSet<QString> kBatchActions{
      QStringLiteral("dnf-clean-all"),
      QStringLiteral("nvidia-enable-rpmfusion"),
      QStringLiteral("nvidia-install-proprietary"),
      QStringLiteral("nvidia-install-open"),
      QStringLiteral("nvidia-update-driver"),
      QStringLiteral("nvidia-install-wayland-support"),
      QStringLiteral("nvidia-remove-driver"),
      QStringLiteral("nvidia-deep-clean"),
      QStringLiteral("nvidia-build-akmods"),
      QStringLiteral("nvidia-rebuild-initramfs"),
      QStringLiteral("nvidia-configure-boot-args"),
  };
  return kBatchActions;
}

CommandRunner::Result normalizePrivilegedResult(CommandRunner::Result result) {
  if (result.exitCode == 126 && result.stderr.trimmed().isEmpty()) {
    result.stderr =
        QStringLiteral("Privileged authorization was dismissed or denied.");
  } else if (result.exitCode == 127 && result.stderr.trimmed().isEmpty()) {
    result.stderr =
        QStringLiteral("Privileged helper or required tool is unavailable.");
  }
  return result;
}

} // namespace

CommandRunner::CommandRunner(QObject *parent) : QObject(parent) {}

CommandRunner::Result CommandRunner::run(const QString &program,
                                         const QStringList &args) {
  return run(program, args, RunOptions{});
}

CommandRunner::Result CommandRunner::run(const QString &program,
                                         const QStringList &args,
                                         const RunOptions &options) {
  const int totalAttempts = std::max(1, options.retries + 1);
  Result lastResult{.exitCode = -1, .stdout = {}, .stderr = {}, .attempt = 1};

  for (int attempt = 1; attempt <= totalAttempts; ++attempt) {
    lastResult = runOnce(program, args, options, attempt);

    if (lastResult.success() || attempt == totalAttempts) {
      break;
    }

    if (options.retryDelayMs > 0) {
      QThread::msleep(static_cast<unsigned long>(options.retryDelayMs));
    }
  }

  return lastResult;
}

QString CommandRunner::overrideEnvironmentVariableName(const QString &program) {
  QString normalized = program.toUpper();
  normalized.replace(QLatin1Char('-'), QLatin1Char('_'));
  normalized.replace(QLatin1Char('.'), QLatin1Char('_'));
  normalized.replace(QLatin1Char('/'), QLatin1Char('_'));
  return QStringLiteral("RO_CONTROL_COMMAND_%1").arg(normalized);
}

QString CommandRunner::resolveProgramPath(const QString &program) {
  if (program.isEmpty()) {
    return {};
  }

  // Never honor command override environment variables when running as root.
  if (!isRunningAsRoot()) {
    const QString overridePath =
        qEnvironmentVariable(overrideEnvironmentVariableName(program).toUtf8())
            .trimmed();
    if (!overridePath.isEmpty()) {
      return overridePath;
    }
  }

  if (program.contains(QLatin1Char('/'))) {
    return program;
  }

  return QStandardPaths::findExecutable(program);
}

bool CommandRunner::isAllowedPrivilegedAction(const QString &action) {
  return allowedPrivilegedActions().contains(action);
}

bool CommandRunner::isAllowedBatchPrivilegedAction(const QString &action) {
  return allowedBatchPrivilegedActions().contains(action);
}

QString CommandRunner::resolvedHelperPath() { return helperPath(); }

QString CommandRunner::resolveProgram(const QString &program) const {
  return resolveProgramPath(program);
}

CommandRunner::Result CommandRunner::runOnce(const QString &program,
                                             const QStringList &args,
                                             const RunOptions &options,
                                             int attempt) {
  QProcess process;
  QByteArray stdoutBuffer;
  QByteArray stderrBuffer;
  QByteArray stdoutLineBuffer;
  QByteArray stderrLineBuffer;
  QElapsedTimer timer;

  auto emitBufferedLines = [](QByteArray &lineBuffer, const QByteArray &chunk,
                              const auto &emitLine) {
    lineBuffer.append(chunk);

    qsizetype newlineIndex = lineBuffer.indexOf('\n');
    while (newlineIndex >= 0) {
      const QString line =
          QString::fromUtf8(lineBuffer.left(newlineIndex)).trimmed();
      if (!line.isEmpty()) {
        emitLine(line);
      }
      lineBuffer.remove(0, newlineIndex + 1);
      newlineIndex = lineBuffer.indexOf('\n');
    }
  };

  auto flushBufferedLine = [](QByteArray &lineBuffer, const auto &emitLine) {
    const QString line = QString::fromUtf8(lineBuffer).trimmed();
    if (!line.isEmpty()) {
      emitLine(line);
    }
    lineBuffer.clear();
  };

  emit commandStarted(program, args, attempt);
  timer.start();

  const QString resolvedProgram = resolveProgram(program);
  if (resolvedProgram.isEmpty()) {
    const Result result{
        .exitCode = -1,
        .stdout = {},
        .stderr = QStringLiteral("Executable not found: %1").arg(program),
        .attempt = attempt,
    };
    emit commandFinished(program, result.exitCode, attempt,
                         static_cast<int>(timer.elapsed()));
    return result;
  }

  // Stdout'u anlik olarak yayinla ve sonucu korumak icin buffer'a biriktir.
  connect(&process, &QProcess::readyReadStandardOutput, this, [&]() {
    const QByteArray chunk = process.readAllStandardOutput();
    stdoutBuffer.append(chunk);
    emitBufferedLines(stdoutLineBuffer, chunk,
                      [this](const QString &line) { emit outputLine(line); });
  });

  connect(&process, &QProcess::readyReadStandardError, this, [&]() {
    const QByteArray chunk = process.readAllStandardError();
    stderrBuffer.append(chunk);
    emitBufferedLines(stderrLineBuffer, chunk,
                      [this](const QString &line) { emit errorLine(line); });
  });

  process.start(resolvedProgram, args);

  if (!process.waitForStarted(options.startTimeoutMs)) {
    const Result result{
        .exitCode = -1,
        .stdout = {},
        .stderr = QStringLiteral("Failed to start: %1").arg(program),
        .attempt = attempt,
    };
    emit commandFinished(program, result.exitCode, attempt,
                         static_cast<int>(timer.elapsed()));
    return result;
  }

  if (!options.stdinData.isEmpty()) {
    process.write(options.stdinData);
  }
  process.closeWriteChannel();

  bool finished = false;
  const int pollIntervalMs = 100;
  while (true) {
    if (options.cancelRequested &&
        options.cancelRequested->load(std::memory_order_relaxed)) {
      process.terminate();
      if (!process.waitForFinished(1500)) {
        process.kill();
        process.waitForFinished(1000);
      }
      flushBufferedLine(stdoutLineBuffer,
                        [this](const QString &line) { emit outputLine(line); });
      flushBufferedLine(stderrLineBuffer,
                        [this](const QString &line) { emit errorLine(line); });
      const Result result{
          .exitCode = -3,
          .stdout = QString::fromUtf8(stdoutBuffer),
          .stderr = QStringLiteral("Command canceled by user: %1").arg(program),
          .attempt = attempt,
      };
      emit commandFinished(program, result.exitCode, attempt,
                           static_cast<int>(timer.elapsed()));
      return result;
    }

    const int elapsedMs = static_cast<int>(timer.elapsed());
    if (options.timeoutMs >= 0 && elapsedMs >= options.timeoutMs) {
      finished = false;
      break;
    }

    const int waitMs =
        options.timeoutMs < 0
            ? pollIntervalMs
            : std::min(pollIntervalMs, options.timeoutMs - elapsedMs);
    finished = process.waitForFinished(std::max(0, waitMs));
    if (finished) {
      break;
    }
  }

  if (!finished) {
    process.kill();
    process.waitForFinished(1000);
    flushBufferedLine(stdoutLineBuffer,
                      [this](const QString &line) { emit outputLine(line); });
    flushBufferedLine(stderrLineBuffer,
                      [this](const QString &line) { emit errorLine(line); });
    const Result result{
        .exitCode = -2,
        .stdout = QString::fromUtf8(stdoutBuffer),
        .stderr = QStringLiteral("Timed out: %1").arg(program),
        .attempt = attempt,
    };
    emit commandFinished(program, result.exitCode, attempt,
                         static_cast<int>(timer.elapsed()));
    return result;
  }

  const QByteArray remainingStdout = process.readAllStandardOutput();
  const QByteArray remainingStderr = process.readAllStandardError();
  stdoutBuffer.append(remainingStdout);
  stderrBuffer.append(remainingStderr);
  emitBufferedLines(stdoutLineBuffer, remainingStdout,
                    [this](const QString &line) { emit outputLine(line); });
  emitBufferedLines(stderrLineBuffer, remainingStderr,
                    [this](const QString &line) { emit errorLine(line); });
  flushBufferedLine(stdoutLineBuffer,
                    [this](const QString &line) { emit outputLine(line); });
  flushBufferedLine(stderrLineBuffer,
                    [this](const QString &line) { emit errorLine(line); });

  const Result result{
      .exitCode = process.exitCode(),
      .stdout = QString::fromUtf8(stdoutBuffer),
      .stderr = QString::fromUtf8(stderrBuffer),
      .attempt = attempt,
  };

  emit commandFinished(program, result.exitCode, attempt,
                       static_cast<int>(timer.elapsed()));
  return result;
}

CommandRunner::Result
CommandRunner::runPrivilegedAction(const QString &action,
                                   const QStringList &args) {
  return runPrivilegedAction(action, args, RunOptions{});
}

CommandRunner::Result CommandRunner::runPrivilegedAction(
    const QString &action, const QStringList &args, const RunOptions &options) {
  if (!isAllowedPrivilegedAction(action)) {
    return Result{.exitCode = 64,
                  .stdout = {},
                  .stderr = QStringLiteral("Unsupported privileged action."),
                  .attempt = 1};
  }

  for (const QString &arg : args) {
    if (arg.isEmpty() || hasUnsafeControlChars(arg)) {
      return Result{.exitCode = 64,
                    .stdout = {},
                    .stderr =
                        QStringLiteral("Invalid privileged action argument."),
                    .attempt = 1};
    }
  }

  const QString helper = helperPath();
  if (helper.isEmpty() || !QFileInfo::exists(helper)) {
    return Result{.exitCode = 127,
                  .stdout = {},
                  .stderr = QStringLiteral("Privileged helper not found."),
                  .attempt = 1};
  }

  RunOptions privilegedOptions = options;
  privilegedOptions.retries = 0;

  QStringList pkexecArgs;
  pkexecArgs << helper << action << args;
  return normalizePrivilegedResult(
      run(QStringLiteral("pkexec"), pkexecArgs, privilegedOptions));
}

CommandRunner::Result CommandRunner::runPrivilegedActionBatch(
    const QList<PrivilegedAction> &actions) {
  return runPrivilegedActionBatch(actions, RunOptions{});
}

CommandRunner::Result
CommandRunner::runPrivilegedActionBatch(const QList<PrivilegedAction> &actions,
                                        const RunOptions &options) {
  if (actions.isEmpty()) {
    return Result{.exitCode = 64,
                  .stdout = {},
                  .stderr = QStringLiteral("No privileged actions provided."),
                  .attempt = 1};
  }

  if (actions.size() > kMaxBatchActions) {
    return Result{.exitCode = 64,
                  .stdout = {},
                  .stderr =
                      QStringLiteral("Privileged action batch limit exceeded."),
                  .attempt = 1};
  }

  QByteArray stdinData;
  for (const PrivilegedAction &item : actions) {
    if (!isAllowedBatchPrivilegedAction(item.action)) {
      return Result{.exitCode = 64,
                    .stdout = {},
                    .stderr = QStringLiteral(
                        "Unsupported privileged action in batch mode."),
                    .attempt = 1};
    }

    QByteArray line = item.action.toUtf8();
    for (const QString &arg : item.args) {
      if (arg.isEmpty() || hasUnsafeControlChars(arg)) {
        return Result{.exitCode = 64,
                      .stdout = {},
                      .stderr = QStringLiteral(
                          "Invalid privileged batch action argument."),
                      .attempt = 1};
      }
      line += '\t';
      line += arg.toUtf8();
    }

    if (line.size() > kMaxBatchLineBytes) {
      return Result{
          .exitCode = 64,
          .stdout = {},
          .stderr = QStringLiteral("Privileged batch line exceeds size limit."),
          .attempt = 1};
    }

    stdinData += line;
    stdinData += '\n';
  }

  const QString helper = helperPath();
  if (helper.isEmpty() || !QFileInfo::exists(helper)) {
    return Result{.exitCode = 127,
                  .stdout = {},
                  .stderr = QStringLiteral("Privileged helper not found."),
                  .attempt = 1};
  }

  RunOptions batchOptions = options;
  batchOptions.retries = 0;
  batchOptions.stdinData = stdinData;

  QStringList pkexecArgs;
  pkexecArgs << helper << QStringLiteral("--batch");
  return normalizePrivilegedResult(
      run(QStringLiteral("pkexec"), pkexecArgs, batchOptions));
}

CommandRunner::Result CommandRunner::runAsRoot(const QString &program,
                                               const QStringList &args) {
  return runPrivilegedAction(program, args, RunOptions{});
}

CommandRunner::Result CommandRunner::runAsRoot(const QString &program,
                                               const QStringList &args,
                                               const RunOptions &options) {
  return runPrivilegedAction(program, args, options);
}

CommandRunner::Result
CommandRunner::runAsRootBatch(const QList<RootCommand> &commands) {
  return runAsRootBatch(commands, RunOptions{});
}

CommandRunner::Result
CommandRunner::runAsRootBatch(const QList<RootCommand> &commands,
                              const RunOptions &options) {
  QList<PrivilegedAction> actions;
  actions.reserve(commands.size());
  for (const RootCommand &command : commands) {
    actions.append(PrivilegedAction{command.program, command.args});
  }
  return runPrivilegedActionBatch(actions, options);
}

QString CommandRunner::helperPath() {
  if (!isRunningAsRoot() &&
      qEnvironmentVariable("RO_CONTROL_TEST_MODE") == QStringLiteral("1")) {
    const QString testHelper =
        qEnvironmentVariable("RO_CONTROL_HELPER_TEST_PATH").trimmed();
    if (!testHelper.isEmpty()) {
      const QFileInfo testInfo(testHelper);
      if (testInfo.exists() && testInfo.isFile() && testInfo.isExecutable()) {
        return testInfo.absoluteFilePath();
      }
    }
  }

  const QString buildPath = QStringLiteral(RO_CONTROL_HELPER_BUILD_PATH);
  const QString installPath = QStringLiteral(RO_CONTROL_HELPER_INSTALL_PATH);

  if (QCoreApplication::instance() != nullptr) {
    const QFileInfo buildInfo(buildPath);
    if (buildInfo.exists() && buildInfo.isFile() && buildInfo.isExecutable()) {
      const QString buildDir =
          QDir::cleanPath(buildInfo.absoluteDir().canonicalPath());
      const QString appDir =
          QDir::cleanPath(QFileInfo(QCoreApplication::applicationDirPath())
                              .canonicalFilePath());
      if (!buildDir.isEmpty() &&
          (appDir == buildDir ||
           appDir.startsWith(buildDir + QLatin1Char('/')))) {
        return buildInfo.absoluteFilePath();
      }
    }
    return installPath;
  }

  if (QFileInfo::exists(installPath)) {
    return installPath;
  }
  return buildPath;
}
