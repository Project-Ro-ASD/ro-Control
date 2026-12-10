#pragma once

#include <QString>

#include "cli.h"

namespace RoControlCli {

struct CliExecutionResult {
  int exitCode = 0;
  QString stdoutText;
  QString stderrText;
};

CliExecutionResult executeCliCommand(const ParsedCommand &command,
                                     const QString &applicationName,
                                     const QString &applicationVersion);

} // namespace RoControlCli
