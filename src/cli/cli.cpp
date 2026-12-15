#include "cli.h"

#include "backend/ai/airuntimecenter.h"
#include "backend/drivers/drivercenter.h"
#include "backend/ecosystem/ecosystemcenter.h"

#include "backend/system/providercontract.h"
#include "backend/system/telemetryserializer.h"
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonObject>
#include <QLocale>
#include <QTextStream>

#include <cmath>
#include <limits>

#include "backend/fan/fancontroller.h"
#include "backend/monitor/cpumonitor.h"
#include "backend/monitor/diskmonitor.h"
#include "backend/monitor/gpumonitor.h"
#include "backend/monitor/networkmonitor.h"
#include "backend/monitor/processmonitor.h"
#include "backend/monitor/rammonitor.h"
#include "backend/nvidia/detector.h"
#include "backend/nvidia/updater.h"
#include "backend/power/powercontroller.h"

namespace RoControlCli {

namespace {

QString commandActionToString(CommandAction action) {
  switch (action) {
  case CommandAction::PrintStatusText:
  case CommandAction::PrintStatusJson:
    return QStringLiteral("status");
  case CommandAction::PrintDiagnosticsText:
  case CommandAction::PrintDiagnosticsJson:
    return QStringLiteral("diagnostics");
  case CommandAction::PrintFanStatusText:
  case CommandAction::PrintFanStatusJson:
    return QStringLiteral("fan-status");
  case CommandAction::PrintPowerStatusText:
  case CommandAction::PrintPowerStatusJson:
    return QStringLiteral("power-status");
  default:
    return QStringLiteral("unknown");
  }
}

QString boolText(bool value) {
  return value ? QStringLiteral("yes") : QStringLiteral("no");
}

QString dashIfEmpty(const QString &value) {
  return value.isEmpty() ? QStringLiteral("-") : value;
}

QString buildHelpText(const QString &applicationName,
                      const QString &applicationVersion,
                      const QString &applicationDescription) {
  QString help;
  QTextStream stream(&help);

  stream << applicationName << ' ' << applicationVersion << '\n';
  stream << applicationDescription << "\n\n";
  stream << "Usage:\n";
  stream << "  " << applicationName << " [command] [options]\n";
  stream << "  " << applicationName << " --diagnostics [--json]\n";
  stream << "  " << applicationName << " --version\n\n";
  stream << "Commands:\n";
  stream << "  help                       Show this help text.\n";
  stream << "  version                    Print the application version.\n";
  stream << "  status [--json]            Print a concise system and driver "
            "status.\n";
  stream << "  diagnostics [--json]       Print a full diagnostics snapshot.\n";
  stream << "  driver install [options]   Install the NVIDIA driver.\n";
  stream << "  driver remove              Remove installed NVIDIA packages.\n";
  stream
      << "  driver update              Update the installed NVIDIA driver.\n";
  stream << "  driver deep-clean          Remove legacy NVIDIA leftovers.\n";
  stream << "  fan status [--json]        Print current GPU fan status and "
            "profile.\n";
  stream
      << "  fan set-speed <percent>    Set manual fixed fan speed (0-100%).\n";
  stream << "  fan set-mode <profile>     Set fan profile (auto, silent, "
            "balanced, performance, manual, custom).\n";
  stream << "  fan set-smoothing <on|off> [ramp_up] [ramp_down] [hysteresis] "
            "Set fan smoothing and ramp rates.\n";
  stream << "  fan reset                  Reset fan control to automatic "
            "mode.\n";
  stream << "  power status [--json]      Print GPU power draw, limits and "
            "persistence mode.\n";
  stream << "  power set-limit <watts>    Set GPU power limit in Watts.\n";
  stream << "  power set-preset <preset>  Set power preset (eco, balanced, "
            "performance, custom).\n";
  stream << "  power set-clocks <core> <mem> Set GPU core and memory clock "
            "offsets in MHz.\n";
  stream << "  power set-persistence <on|off> Enable or disable persistence "
            "mode.\n";
  stream << "  processes [--json]         List active GPU compute and display "
            "processes.\n";
  stream << "  kill-process <pid>         Terminate a running GPU process.\n";
  stream << "  gpus [--json]              List detected GPU adapters.\n";
  stream << "  select-gpu <index>         Select active GPU device by index.\n";
  stream << "  renice <nice> <pid>        Adjust the scheduling priority "
            "(nice) of a process (-20 to 19).\n";
  stream << "  process-list [--json]      List all system processes sorted by "
            "CPU usage.\n";
  stream
      << "  disk [--json]              List mounted filesystems, I/O counters "
         "and usage.\n";
  stream << "  network [--json]           List network interfaces with "
            "rx/tx throughput and errors.\n";
  stream << "  updates preview [--refresh] [--json]  Show DNF5 transaction "
            "output with confirmation declined.\n";
  stream << "  updates status [--refresh] [--json]   List DNF5 update "
            "candidates.\n";
  stream << "  services list [--scope system|user] [--json]\n";
  stream << "  services status|start|stop|restart|enable|disable UNIT [--scope "
            "system|user] [--json]\n";
  stream << "  resources [--json]         Show a consolidated CPU / RAM / disk "
            "/ network / process overview.\n";
  stream << "  ai [--json]                Show read-only local AI hardware "
            "capabilities and runtime status.\n\n";
  stream << "Driver install options:\n";
  stream << "  --proprietary              Install the proprietary akmod-nvidia "
            "stack.\n";
  stream << "  --open-source              Install NVIDIA Open Kernel Modules "
            "(akmod-nvidia-open).\n";
  stream << "  --accept-license           Confirm NVIDIA license review for "
            "the proprietary install path.\n\n";
  stream << "Global options:\n";
  stream << "  -h, --help                 Show help and exit.\n";
  stream << "  -v, --version              Show version and exit.\n";
  stream << "  -d, --diagnostics          Legacy alias for `diagnostics`.\n";
  stream << "  --json                     Render output as JSON (status, "
            "diagnostics, fan status, power status, processes, gpus, "
            "process-list, disk, network, resources).\n";
  stream << "  --daemon                   Run headless in background with "
            "D-Bus service.\n\n";
  stream << "Examples:\n";
  stream << "  " << applicationName << " status\n";
  stream << "  " << applicationName << " diagnostics --json\n";
  stream << "  " << applicationName << " power status\n";
  stream << "  " << applicationName << " power set-limit 180\n";
  stream << "  " << applicationName
         << " driver install --proprietary --accept-license\n";
  stream << "  " << applicationName << " driver update\n";

  return help;
}

void configureParser(QCommandLineParser &parser, const QString &applicationName,
                     const QString &applicationVersion,
                     const QString &applicationDescription) {
  parser.setApplicationDescription(applicationDescription);
  parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);

  QCoreApplication::setApplicationName(applicationName);
  QCoreApplication::setApplicationVersion(applicationVersion);

  parser.addOption(
      QCommandLineOption({QStringLiteral("h"), QStringLiteral("help")},
                         QStringLiteral("Display CLI usage information.")));
  parser.addOption(
      QCommandLineOption({QStringLiteral("v"), QStringLiteral("version")},
                         QStringLiteral("Display the application version.")));
  parser.addOption(QCommandLineOption(
      {QStringLiteral("d"), QStringLiteral("diagnostics")},
      QStringLiteral(
          "Print a one-shot system and driver diagnostics snapshot.")));
  parser.addOption(
      QCommandLineOption({QStringLiteral("json")},
                         QStringLiteral("Render command output as JSON.")));
  parser.addOption(QCommandLineOption(
      {QStringLiteral("daemon")},
      QStringLiteral("Run ro-Control in background daemon mode.")));
  parser.addOption(QCommandLineOption(
      {QStringLiteral("session-bridge")},
      QStringLiteral(
          "Run ro-Control user session D-Bus compatibility bridge.")));
  parser.addOption(
      QCommandLineOption({QStringLiteral("system")},
                         QStringLiteral("Bind daemon to the system D-Bus.")));
  parser.addOption(
      QCommandLineOption({QStringLiteral("session")},
                         QStringLiteral("Bind daemon to the session D-Bus.")));
  parser.addOption(QCommandLineOption(
      {QStringLiteral("proprietary")},
      QStringLiteral("Use the proprietary NVIDIA driver install path.")));
  parser.addOption(QCommandLineOption(
      {QStringLiteral("open-source")},
      QStringLiteral(
          "Install NVIDIA Open Kernel Modules (akmod-nvidia-open).")));
  parser.addOption(QCommandLineOption(
      {QStringLiteral("accept-license")},
      QStringLiteral("Confirm that the NVIDIA license was reviewed.")));
  parser.addOption(QCommandLineOption(
      QStringLiteral("scope"), QStringLiteral("Service manager scope."),
      QStringLiteral("system|user"), QStringLiteral("system")));
  parser.addOption(QCommandLineOption(
      QStringLiteral("refresh"),
      QStringLiteral("Refresh package repository metadata.")));
  parser.addPositionalArgument(QStringLiteral("command"),
                               QStringLiteral("CLI command to execute."));
  parser.addPositionalArgument(
      QStringLiteral("subcommand"),
      QStringLiteral("Optional command scope or action."),
      QStringLiteral("[subcommand]"));
}

ParsedCommand invalidCommand(const QString &message) {
  ParsedCommand command;
  command.action = CommandAction::Invalid;
  command.payload = message;
  return command;
}

ParsedCommand invalidJsonOption() {
  return invalidCommand(QStringLiteral(
      "--json can only be used with `status`, `diagnostics`, `fan status`, "
      "`power status`, `processes`, `gpus`, `process-list`, `disk`, "
      "`network`, `resources`, `services`, or `updates`."));
}

bool hasConflictingInstallModeOptions(const QCommandLineParser &parser) {
  return parser.isSet(QStringLiteral("proprietary")) &&
         parser.isSet(QStringLiteral("open-source"));
}

} // namespace

ParsedCommand parseArguments(const QStringList &arguments,
                             const QString &applicationName,
                             const QString &applicationVersion,
                             const QString &applicationDescription) {
  QCommandLineParser parser;
  configureParser(parser, applicationName, applicationVersion,
                  applicationDescription);

  if (!parser.parse(arguments)) {
    return invalidCommand(parser.errorText());
  }

  const QString helpText = buildHelpText(applicationName, applicationVersion,
                                         applicationDescription);

  const bool help = parser.isSet(QStringLiteral("help"));
  const bool version = parser.isSet(QStringLiteral("version"));
  const bool diagnosticsFlag = parser.isSet(QStringLiteral("diagnostics"));
  const bool json = parser.isSet(QStringLiteral("json"));
  const bool daemonFlag = parser.isSet(QStringLiteral("daemon"));
  const bool sessionBridgeFlag = parser.isSet(QStringLiteral("session-bridge"));
  const bool systemBusFlag = parser.isSet(QStringLiteral("system"));
  const bool sessionBusFlag = parser.isSet(QStringLiteral("session"));
  const bool proprietary = parser.isSet(QStringLiteral("proprietary"));
  const bool openSource = parser.isSet(QStringLiteral("open-source"));
  const bool acceptLicense = parser.isSet(QStringLiteral("accept-license"));
  const QStringList positional = parser.positionalArguments();

  const bool refreshMetadata = parser.isSet(QStringLiteral("refresh"));
  if (refreshMetadata &&
      (positional.value(0).toLower() != QStringLiteral("updates") ||
       (positional.value(1).toLower() != QStringLiteral("status") &&
        positional.value(1).toLower() != QStringLiteral("preview")) ||
       daemonFlag || sessionBridgeFlag || diagnosticsFlag))
    return invalidCommand(QStringLiteral(
        "--refresh requires updates status or updates preview."));

  if (parser.isSet(QStringLiteral("scope")) &&
      positional.value(0).compare(QStringLiteral("services"),
                                  Qt::CaseInsensitive) != 0)
    return invalidCommand(
        QStringLiteral("--scope requires the services command."));

  if (daemonFlag && sessionBridgeFlag) {
    return invalidCommand(QStringLiteral(
        "--daemon and --session-bridge cannot be used together."));
  }
  if (systemBusFlag && sessionBusFlag) {
    return invalidCommand(
        QStringLiteral("--system and --session cannot be used together."));
  }

  if (daemonFlag) {
    if (json) {
      return invalidJsonOption();
    }
    ParsedCommand command;
    command.action = CommandAction::RunDaemon;
    if (systemBusFlag) {
      command.payload = QStringLiteral("system");
    } else if (sessionBusFlag) {
      command.payload = QStringLiteral("session");
    }
    return command;
  }

  if (sessionBridgeFlag) {
    if (json) {
      return invalidJsonOption();
    }
    ParsedCommand command;
    command.action = CommandAction::RunSessionBridge;
    return command;
  }

  if (hasConflictingInstallModeOptions(parser)) {
    return invalidCommand(QStringLiteral(
        "--proprietary and --open-source cannot be used together."));
  }

  if (help) {
    if (json) {
      return invalidJsonOption();
    }
    ParsedCommand command;
    command.action = CommandAction::PrintHelp;
    command.payload = helpText;
    return command;
  }

  if (version && positional.isEmpty() && !diagnosticsFlag) {
    if (json) {
      return invalidJsonOption();
    }
    ParsedCommand command;
    command.action = CommandAction::PrintVersion;
    command.payload = applicationVersion;
    return command;
  }

  if (diagnosticsFlag) {
    if (!positional.isEmpty()) {
      return invalidCommand(QStringLiteral(
          "--diagnostics cannot be combined with positional commands."));
    }

    ParsedCommand command;
    command.action = json ? CommandAction::PrintDiagnosticsJson
                          : CommandAction::PrintDiagnosticsText;
    return command;
  }

  if (json && positional.isEmpty()) {
    return invalidJsonOption();
  }

  if (proprietary || openSource || acceptLicense) {
    const bool isDriverInstall =
        (positional.value(0) == QStringLiteral("driver") &&
         positional.value(1) == QStringLiteral("install")) ||
        positional.value(0) == QStringLiteral("install-driver");
    if (!isDriverInstall) {
      return invalidCommand(
          QStringLiteral("--proprietary, --open-source and --accept-license "
                         "can only be used with `driver install`."));
    }
  }

  if (positional.isEmpty()) {
    return ParsedCommand{};
  }

  const QString commandName = positional.at(0).toLower();
  const QString subcommand = positional.value(1).toLower();

  if (commandName == QStringLiteral("updates")) {
    const bool preview = subcommand == QStringLiteral("preview");
    if ((!preview && subcommand != QStringLiteral("status")) ||
        positional.size() != 2)
      return invalidCommand(
          QStringLiteral("Use updates status|preview [--refresh] [--json]."));
    ParsedCommand command;
    command.action = preview ? CommandAction::UpgradePreview
                             : CommandAction::UpdateCandidates;
    command.json = json;
    command.refreshMetadata = refreshMetadata;
    return command;
  }

  if (commandName == QStringLiteral("services")) {
    const QString scope = parser.value(QStringLiteral("scope"));
    if (scope != QStringLiteral("system") && scope != QStringLiteral("user"))
      return invalidCommand(
          QStringLiteral("Service scope must be system or user."));
    const bool list = subcommand == QStringLiteral("list");
    const QStringList actions{
        QStringLiteral("status"), QStringLiteral("start"),
        QStringLiteral("stop"),   QStringLiteral("restart"),
        QStringLiteral("enable"), QStringLiteral("disable")};
    if ((list && positional.size() != 2) ||
        (!list && (!actions.contains(subcommand) || positional.size() != 3 ||
                   !positional.value(2).endsWith(QStringLiteral(".service")))))
      return invalidCommand(QStringLiteral(
          "Use services list or services "
          "status|start|stop|restart|enable|disable UNIT.service."));
    ParsedCommand command;
    command.action = CommandAction::Services;
    command.payload = positional.value(2);
    command.serviceAction = subcommand;
    command.serviceScope = scope;
    command.json = json;
    return command;
  }

  if (json && commandName != QStringLiteral("status") &&
      commandName != QStringLiteral("diagnostics") &&
      commandName != QStringLiteral("processes") &&
      commandName != QStringLiteral("gpus") &&
      commandName != QStringLiteral("fan-status") &&
      commandName != QStringLiteral("process-list") &&
      commandName != QStringLiteral("disk") &&
      commandName != QStringLiteral("network") &&
      commandName != QStringLiteral("resources") &&
      commandName != QStringLiteral("ai") &&
      !(commandName == QStringLiteral("fan") &&
        subcommand == QStringLiteral("status")) &&
      !(commandName == QStringLiteral("power") &&
        subcommand == QStringLiteral("status"))) {
    return invalidJsonOption();
  }

  if (commandName == QStringLiteral("help")) {
    ParsedCommand command;
    command.action = CommandAction::PrintHelp;
    command.payload = helpText;
    return command;
  }

  if (commandName == QStringLiteral("version")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`version` does not take arguments."));
    }

    ParsedCommand command;
    command.action = CommandAction::PrintVersion;
    command.payload = applicationVersion;
    return command;
  }

  if (commandName == QStringLiteral("status")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`status` does not take arguments."));
    }

    ParsedCommand command;
    command.action =
        json ? CommandAction::PrintStatusJson : CommandAction::PrintStatusText;
    return command;
  }

  if (commandName == QStringLiteral("diagnostics")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`diagnostics` does not take arguments."));
    }

    ParsedCommand command;
    command.action = json ? CommandAction::PrintDiagnosticsJson
                          : CommandAction::PrintDiagnosticsText;
    return command;
  }

  if (commandName == QStringLiteral("ai")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`ai` does not take extra arguments."));
    }
    ParsedCommand command;
    command.action = json ? CommandAction::PrintAiStatusJson
                          : CommandAction::PrintAiStatusText;
    return command;
  }

  if (commandName == QStringLiteral("fan-status")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`fan-status` does not take extra arguments."));
    }

    ParsedCommand command;
    command.action = json ? CommandAction::PrintFanStatusJson
                          : CommandAction::PrintFanStatusText;
    return command;
  }

  if (commandName == QStringLiteral("check-updates")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`check-updates` does not take arguments."));
    }

    ParsedCommand command;
    command.action = CommandAction::UpdateDriver;
    return command;
  }

  if (commandName == QStringLiteral("install-driver")) {
    if (positional.size() != 1) {
      return invalidCommand(QStringLiteral(
          "`install-driver` does not take positional arguments."));
    }
    if (openSource && acceptLicense) {
      return invalidCommand(QStringLiteral(
          "--accept-license is only valid with the proprietary install path."));
    }
    ParsedCommand command;
    command.action = openSource ? CommandAction::InstallOpenSourceDriver
                                : CommandAction::InstallProprietaryDriver;
    command.acceptLicense = acceptLicense;
    return command;
  }

  if (commandName == QStringLiteral("fan")) {
    if (positional.size() < 2) {
      return invalidCommand(
          QStringLiteral("`fan` requires a subcommand: status, set-speed, "
                         "set-mode, reset."));
    }

    const QString fanAction = positional.at(1).toLower();
    if (fanAction == QStringLiteral("status")) {
      if (positional.size() != 2) {
        return invalidCommand(
            QStringLiteral("`fan status` does not take extra arguments."));
      }
      ParsedCommand command;
      command.action = json ? CommandAction::PrintFanStatusJson
                            : CommandAction::PrintFanStatusText;
      return command;
    }

    if (json) {
      return invalidJsonOption();
    }

    if (fanAction == QStringLiteral("set-speed")) {
      if (positional.size() != 3) {
        return invalidCommand(QStringLiteral(
            "`fan set-speed` requires a percentage argument (0-100)."));
      }
      bool ok = false;
      const int speed = positional.at(2).toInt(&ok);
      if (!ok || speed < 0 || speed > 100) {
        return invalidCommand(
            QStringLiteral("Fan speed must be an integer between 0 and 100."));
      }
      ParsedCommand command;
      command.action = CommandAction::FanSetSpeed;
      command.payload = QString::number(speed);
      return command;
    }

    if (fanAction == QStringLiteral("set-mode")) {
      if (positional.size() != 3) {
        return invalidCommand(QStringLiteral(
            "`fan set-mode` requires a profile argument (auto, silent, "
            "balanced, performance, manual, custom)."));
      }
      const QString mode = positional.at(2).toLower();
      const QStringList validModes = {
          QStringLiteral("auto"),     QStringLiteral("silent"),
          QStringLiteral("balanced"), QStringLiteral("performance"),
          QStringLiteral("manual"),   QStringLiteral("custom")};
      if (!validModes.contains(mode)) {
        return invalidCommand(QStringLiteral(
            "Invalid fan mode. Choose from: auto, silent, balanced, "
            "performance, manual, custom."));
      }
      ParsedCommand command;
      command.action = CommandAction::FanSetMode;
      command.payload = mode;
      return command;
    }

    if (fanAction == QStringLiteral("set-smoothing")) {
      if (positional.size() < 3 || positional.size() > 6) {
        return invalidCommand(QStringLiteral(
            "`fan set-smoothing` requires a state argument (on|off) and "
            "optional [ramp_up] [ramp_down] [hysteresis]."));
      }
      const QString state = positional.at(2).toLower();
      if (state != QStringLiteral("on") && state != QStringLiteral("off") &&
          state != QStringLiteral("1") && state != QStringLiteral("0") &&
          state != QStringLiteral("true") && state != QStringLiteral("false")) {
        return invalidCommand(QStringLiteral(
            "Invalid smoothing state. Choose from: on, off, 1, 0."));
      }
      const bool on =
          (state == QStringLiteral("on") || state == QStringLiteral("1") ||
           state == QStringLiteral("true"));
      QStringList params;
      params << (on ? QStringLiteral("1") : QStringLiteral("0"));
      if (positional.size() >= 4) {
        bool ok = false;
        const int rampUp = positional.at(3).toInt(&ok);
        if (!ok || rampUp < 1 || rampUp > 100) {
          return invalidCommand(QStringLiteral(
              "Ramp up rate must be an integer between 1 and 100."));
        }
        params << QString::number(rampUp);
      }
      if (positional.size() >= 5) {
        bool ok = false;
        const int rampDown = positional.at(4).toInt(&ok);
        if (!ok || rampDown < 1 || rampDown > 100) {
          return invalidCommand(QStringLiteral(
              "Ramp down rate must be an integer between 1 and 100."));
        }
        params << QString::number(rampDown);
      }
      if (positional.size() >= 6) {
        bool ok = false;
        const int hyst = positional.at(5).toInt(&ok);
        if (!ok || hyst < 0 || hyst > 15) {
          return invalidCommand(QStringLiteral(
              "Hysteresis must be an integer between 0 and 15 degrees."));
        }
        params << QString::number(hyst);
      }
      ParsedCommand command;
      command.action = CommandAction::FanSetSmoothing;
      command.payload = params.join(QLatin1Char(':'));
      return command;
    }

    if (fanAction == QStringLiteral("reset")) {
      if (positional.size() != 2) {
        return invalidCommand(
            QStringLiteral("`fan reset` does not take extra arguments."));
      }
      ParsedCommand command;
      command.action = CommandAction::FanReset;
      return command;
    }

    return invalidCommand(
        QStringLiteral("Unknown `fan` subcommand: %1").arg(fanAction));
  }

  if (commandName == QStringLiteral("power")) {
    if (positional.size() < 2) {
      return invalidCommand(
          QStringLiteral("`power` requires a subcommand: status, set-limit, "
                         "set-preset, set-clocks, set-persistence."));
    }

    const QString powerAction = positional.at(1).toLower();
    if (powerAction == QStringLiteral("status")) {
      if (positional.size() != 2) {
        return invalidCommand(
            QStringLiteral("`power status` does not take extra arguments."));
      }
      ParsedCommand command;
      command.action = json ? CommandAction::PrintPowerStatusJson
                            : CommandAction::PrintPowerStatusText;
      return command;
    }

    if (json) {
      return invalidJsonOption();
    }

    if (powerAction == QStringLiteral("set-limit")) {
      if (positional.size() != 3) {
        return invalidCommand(QStringLiteral(
            "`power set-limit` requires a wattage argument (e.g. 180)."));
      }
      bool ok = false;
      const double watts = positional.at(2).toDouble(&ok);
      if (!ok || !std::isfinite(watts) || watts <= 0.0) {
        return invalidCommand(
            QStringLiteral("Power limit must be a positive number."));
      }
      ParsedCommand command;
      command.action = CommandAction::PowerSetLimit;
      command.payload = QString::number(
          watts, 'g', std::numeric_limits<double>::max_digits10);
      return command;
    }

    if (powerAction == QStringLiteral("set-clocks")) {
      if (positional.size() != 4) {
        return invalidCommand(
            QStringLiteral("`power set-clocks` requires <core_mhz> and "
                           "<mem_mhz> arguments (e.g. 50 200)."));
      }
      bool ok1 = false, ok2 = false;
      const int core = positional.at(2).toInt(&ok1);
      const int mem = positional.at(3).toInt(&ok2);
      if (!ok1 || !ok2) {
        return invalidCommand(
            QStringLiteral("Clock offsets must be integers."));
      }
      ParsedCommand command;
      command.action = CommandAction::PowerSetClocks;
      command.payload = QStringLiteral("%1:%2").arg(core).arg(mem);
      return command;
    }

    if (powerAction == QStringLiteral("set-preset")) {
      if (positional.size() != 3) {
        return invalidCommand(QStringLiteral(
            "`power set-preset` requires a preset argument (eco, balanced, "
            "performance, custom)."));
      }
      const QString preset = positional.at(2).toLower();
      const QStringList validPresets = {
          QStringLiteral("eco"), QStringLiteral("balanced"),
          QStringLiteral("performance"), QStringLiteral("custom")};
      if (!validPresets.contains(preset)) {
        return invalidCommand(
            QStringLiteral("Invalid power preset. Choose from: eco, balanced, "
                           "performance, custom."));
      }
      ParsedCommand command;
      command.action = CommandAction::PowerSetPreset;
      command.payload = preset;
      return command;
    }

    if (powerAction == QStringLiteral("set-persistence")) {
      if (positional.size() != 3) {
        return invalidCommand(QStringLiteral(
            "`power set-persistence` requires a state argument (on, off, 1, 0, "
            "enable, disable)."));
      }
      const QString state = positional.at(2).toLower();
      if (state != QStringLiteral("on") && state != QStringLiteral("off") &&
          state != QStringLiteral("1") && state != QStringLiteral("0") &&
          state != QStringLiteral("enable") &&
          state != QStringLiteral("disable")) {
        return invalidCommand(QStringLiteral(
            "Invalid persistence state. Choose from: on, off, 1, 0."));
      }
      const bool enable =
          (state == QStringLiteral("on") || state == QStringLiteral("1") ||
           state == QStringLiteral("enable"));
      ParsedCommand command;
      command.action = CommandAction::PowerSetPersistence;
      command.payload = enable ? QStringLiteral("1") : QStringLiteral("0");
      return command;
    }

    return invalidCommand(
        QStringLiteral("Unknown `power` subcommand: %1").arg(powerAction));
  }

  if (commandName == QStringLiteral("processes")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`processes` does not take arguments."));
    }
    ParsedCommand command;
    command.action = json ? CommandAction::PrintProcessesJson
                          : CommandAction::PrintProcessesText;
    return command;
  }

  if (commandName == QStringLiteral("kill-process")) {
    if (positional.size() != 2) {
      return invalidCommand(
          QStringLiteral("`kill-process` requires a PID argument."));
    }
    bool ok = false;
    const int pid = positional.at(1).toInt(&ok);
    if (!ok || pid <= 1) {
      return invalidCommand(
          QStringLiteral("PID must be a valid process ID > 1."));
    }
    ParsedCommand command;
    command.action = CommandAction::KillProcess;
    command.payload = QString::number(pid);
    return command;
  }

  if (commandName == QStringLiteral("gpus")) {
    if (positional.size() != 1) {
      return invalidCommand(QStringLiteral("`gpus` does not take arguments."));
    }
    ParsedCommand command;
    command.action =
        json ? CommandAction::PrintGpusJson : CommandAction::PrintGpusText;
    return command;
  }

  if (commandName == QStringLiteral("select-gpu")) {
    if (positional.size() != 2) {
      return invalidCommand(QStringLiteral(
          "`select-gpu` requires a GPU index argument (e.g. 0)."));
    }
    bool ok = false;
    const int idx = positional.at(1).toInt(&ok);
    if (!ok || idx < 0) {
      return invalidCommand(QStringLiteral("GPU index must be >= 0."));
    }
    ParsedCommand command;
    command.action = CommandAction::SelectGpu;
    command.payload = QString::number(idx);
    return command;
  }

  if (commandName == QStringLiteral("process-list")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`process-list` does not take arguments."));
    }
    ParsedCommand command;
    command.action = json ? CommandAction::PrintProcessListJson
                          : CommandAction::PrintProcessListText;
    return command;
  }

  if (commandName == QStringLiteral("disk")) {
    if (positional.size() != 1) {
      return invalidCommand(QStringLiteral("`disk` does not take arguments."));
    }
    ParsedCommand command;
    command.action = json ? CommandAction::PrintDiskStatsJson
                          : CommandAction::PrintDiskStatsText;
    return command;
  }

  if (commandName == QStringLiteral("network")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`network` does not take arguments."));
    }
    ParsedCommand command;
    command.action = json ? CommandAction::PrintNetworkStatsJson
                          : CommandAction::PrintNetworkStatsText;
    return command;
  }

  if (commandName == QStringLiteral("resources")) {
    if (positional.size() != 1) {
      return invalidCommand(
          QStringLiteral("`resources` does not take arguments."));
    }
    ParsedCommand command;
    command.action = json ? CommandAction::PrintResourcesJson
                          : CommandAction::PrintResourcesText;
    return command;
  }

  if (commandName == QStringLiteral("renice")) {
    if (positional.size() != 3) {
      return invalidCommand(
          QStringLiteral("`renice` requires a nice value argument (-20 to 19) "
                         "and a PID argument."));
    }
    bool niceOk = false;
    const int niceValue = positional.at(1).toInt(&niceOk);
    if (!niceOk || niceValue < -20 || niceValue > 19) {
      return invalidCommand(
          QStringLiteral("Nice value must be an integer between -20 and 19."));
    }
    bool pidOk = false;
    const int pid = positional.at(2).toInt(&pidOk);
    if (!pidOk || pid <= 0) {
      return invalidCommand(
          QStringLiteral("PID must be a valid process ID > 0."));
    }
    ParsedCommand command;
    command.action = CommandAction::SetProcessPriority;
    command.payload = QStringLiteral("%1:%2").arg(niceValue).arg(pid);
    return command;
  }

  if (commandName != QStringLiteral("driver")) {
    return invalidCommand(
        QStringLiteral("Unknown command: %1").arg(commandName));
  }

  if (positional.size() < 2) {
    return invalidCommand(
        QStringLiteral("`driver` requires a subcommand: install, remove, "
                       "update, deep-clean."));
  }

  if (json) {
    return invalidJsonOption();
  }

  const QString driverAction = positional.at(1).toLower();
  if (driverAction == QStringLiteral("install")) {
    if (positional.size() != 2) {
      return invalidCommand(QStringLiteral(
          "`driver install` does not take positional arguments."));
    }

    ParsedCommand command;
    command.acceptLicense = acceptLicense;
    command.action = openSource ? CommandAction::InstallOpenSourceDriver
                                : CommandAction::InstallProprietaryDriver;

    if (openSource && acceptLicense) {
      return invalidCommand(QStringLiteral(
          "--accept-license is only valid with the proprietary install path."));
    }

    return command;
  }

  if (proprietary || openSource || acceptLicense) {
    return invalidCommand(QStringLiteral(
        "Install-specific options can only be used with `driver install`."));
  }

  if (positional.size() != 2) {
    return invalidCommand(
        QStringLiteral("`driver %1` does not take positional arguments.")
            .arg(driverAction));
  }

  if (driverAction == QStringLiteral("remove")) {
    ParsedCommand command;
    command.action = CommandAction::RemoveDriver;
    return command;
  }

  if (driverAction == QStringLiteral("update")) {
    ParsedCommand command;
    command.action = CommandAction::UpdateDriver;
    return command;
  }

  if (driverAction == QStringLiteral("deep-clean")) {
    ParsedCommand command;
    command.action = CommandAction::DeepCleanDriver;
    return command;
  }

  return invalidCommand(
      QStringLiteral("Unknown `driver` subcommand: %1").arg(driverAction));
}

DiagnosticsSnapshot collectDiagnostics(const QString &applicationName,
                                       const QString &applicationVersion) {
  DiagnosticsSnapshot snapshot;
  snapshot.applicationName = applicationName;
  snapshot.applicationVersion = applicationVersion;
  snapshot.locale = QLocale::system().name();

  NvidiaDetector detector;
  detector.refresh();

  snapshot.gpuFound = detector.gpuFound();
  snapshot.gpuName = detector.gpuName();
  snapshot.driverVersion = detector.driverVersion();
  snapshot.activeDriver = detector.activeDriver();
  snapshot.secureBootEnabled = detector.secureBootEnabled();
  snapshot.sessionType = detector.sessionType();
  snapshot.verificationReport = detector.verificationReport();

  NvidiaUpdater updater;
  QEventLoop updaterLoop;
  bool updaterStarted = false;
  QObject::connect(&updater, &NvidiaUpdater::busyChanged, &updater, [&]() {
    if (updater.busy()) {
      updaterStarted = true;
      return;
    }

    if (updaterStarted) {
      updaterLoop.quit();
    }
  });
  updater.checkForUpdate();
  if (updater.busy()) {
    updaterLoop.exec();
  }
  snapshot.currentDriverVersion = updater.currentVersion();
  snapshot.latestDriverVersion = updater.latestVersion();
  snapshot.updateAvailable = updater.updateAvailable();

  CpuMonitor cpuMonitor;
  cpuMonitor.stop();
  cpuMonitor.refresh();

  GpuMonitor gpuMonitor;
  gpuMonitor.stop();
  gpuMonitor.refresh();
  snapshot.gpuMonitorAvailable = gpuMonitor.available();
  snapshot.gpuMonitorName = gpuMonitor.gpuName();
  snapshot.gpuTemperatureC = gpuMonitor.temperatureC();
  snapshot.gpuHotspotTemperatureC = gpuMonitor.hotspotTemperatureC();
  snapshot.gpuMemoryTemperatureC = gpuMonitor.memoryTemperatureC();
  snapshot.gpuUtilizationPercent = gpuMonitor.utilizationPercent();
  snapshot.gpuMemoryUsedMiB = gpuMonitor.memoryUsedMiB();
  snapshot.gpuMemoryTotalMiB = gpuMonitor.memoryTotalMiB();
  snapshot.gpuMemoryUsagePercent = gpuMonitor.memoryUsagePercent();
  snapshot.gpuFanSpeedPercent = gpuMonitor.fanSpeedPercent();
  snapshot.gpuCount = gpuMonitor.gpuCount();
  snapshot.gpuProcessCount = gpuMonitor.gpuProcessCount();
  for (const auto &device : gpuMonitor.monitoringDevices()) {
    const auto id = device.toMap().value("uuid").toString();
    snapshot.gpuTelemetryProviders.append(
        RoControl::ProviderRegistry::describeGpuSample(
            gpuMonitor.monitoringMetrics(id))
            .toJson());
  }
  snapshot.hybridGraphics =
      RoControl::ProviderRegistry::analyzeHybridGraphics(&gpuMonitor).toJson();

  FanController fanController;
  fanController.stop();
  fanController.refresh();
  snapshot.fanSupported = fanController.supported();
  snapshot.fanControlSupported = fanController.controlSupported();
  snapshot.fanCapability = fanController.capabilityString();
  snapshot.fanHardwareType = fanController.hardwareType();
  snapshot.fanMode = fanController.fanMode();
  snapshot.fanTargetSpeedPercent = fanController.targetFanSpeedPercent();
  snapshot.fanRpm = fanController.currentRpm();
  snapshot.fanSafetyOverride = fanController.safetyOverrideActive();
  snapshot.fanThermalThresholdC = fanController.thermalThresholdC();
  snapshot.fanSmoothingEnabled = fanController.smoothingEnabled();

  RamMonitor ramMonitor;
  ramMonitor.stop();
  ramMonitor.refresh();
  snapshot.ramAvailable = ramMonitor.available();
  snapshot.ramTotalMiB = ramMonitor.totalMiB();
  snapshot.ramUsedMiB = ramMonitor.usedMiB();
  snapshot.ramUsagePercent = ramMonitor.usagePercent();

  ProcessMonitor processMonitor;
  processMonitor.stop();
  processMonitor.refresh();
  snapshot.processMonitorAvailable = processMonitor.available();
  snapshot.processCount = processMonitor.processCount();

  DiskMonitor diskMonitor;
  diskMonitor.stop();
  diskMonitor.refresh();
  snapshot.diskAvailable = diskMonitor.available();
  for (const auto &disk : diskMonitor.diskStats()) {
    const auto map = disk.toMap();
    snapshot.diskSummaryLines.append(
        QStringLiteral("%1 %2 %3%")
            .arg(map.value(QStringLiteral("device")).toString())
            .arg(map.value(QStringLiteral("mountPoint")).toString())
            .arg(map.value(QStringLiteral("usagePercent")).toDouble(), 0, 'f',
                 1));
  }

  NetworkMonitor networkMonitor;
  networkMonitor.stop();
  networkMonitor.refresh();
  snapshot.networkAvailable = networkMonitor.available();
  for (const auto &iface : networkMonitor.interfaces()) {
    const auto map = iface.toMap();
    snapshot.networkInterfaceLines.append(
        QStringLiteral("%1 rx=%2 tx=%3")
            .arg(map.value(QStringLiteral("name")).toString())
            .arg(map.value(QStringLiteral("rxBytes")).toULongLong())
            .arg(map.value(QStringLiteral("txBytes")).toULongLong()));
  }

  PowerController powerController;
  powerController.refresh();
  snapshot.powerSupported = powerController.supported();
  snapshot.powerControlSupported = powerController.controlSupported();
  snapshot.powerDrawW = powerController.currentPowerDrawW();
  snapshot.powerLimitW = powerController.powerLimitW();
  snapshot.minPowerLimitW = powerController.minPowerLimitW();
  snapshot.maxPowerLimitW = powerController.maxPowerLimitW();
  snapshot.defaultPowerLimitW = powerController.defaultPowerLimitW();
  snapshot.persistenceModeEnabled = powerController.persistenceModeEnabled();
  snapshot.powerPreset = powerController.powerPreset();
  snapshot.coreClockOffsetMHz = powerController.coreClockOffsetMHz();
  snapshot.memoryClockOffsetMHz = powerController.memoryClockOffsetMHz();

  cpuMonitor.refresh();
  QCoreApplication::processEvents();
  snapshot.cpuAvailable = cpuMonitor.available();
  snapshot.cpuUsagePercent = cpuMonitor.usagePercent();
  snapshot.cpuTemperatureC = cpuMonitor.temperatureC();
  const auto full = RoControl::TelemetrySerializer::buildFullTelemetryObject(
      {&cpuMonitor, &gpuMonitor, &ramMonitor, &diskMonitor, &networkMonitor});
  for (const auto &domain : {"cpu", "gpu", "ram", "disk", "network"})
    snapshot.resourceMetrics.insert(
        domain, full.value(domain).toObject().value("metrics"));
  snapshot.resourceMetrics.insert("battery", full.value("battery"));
  snapshot.hardwareCompatibility =
      RoControl::ProviderRegistry::evaluateHardwareCompatibility(
          &gpuMonitor, &cpuMonitor, &fanController, &powerController)
          .toJson();
  {
    RoControl::DriverCenter driverCenter;
    driverCenter.attachNvidiaBackends(&detector, nullptr, &updater);
    snapshot.driverCenter =
        driverCenter.evaluateSnapshot(false, false, false).toJson();
    RoControl::EcosystemCenter ecosystemCenter;
    ecosystemCenter.attachCenters(&driverCenter, nullptr);
    const auto ecoSnap = ecosystemCenter.evaluateSnapshot(false);
    snapshot.kernelInfo = ecoSnap.kernelInfo.toJson();
    snapshot.ecosystem = ecoSnap.toJson();
    RoControl::AiRuntimeCenter aiCenter;
    aiCenter.attachMonitors(&cpuMonitor, &gpuMonitor, &ramMonitor,
                            &driverCenter, &ecosystemCenter);
    snapshot.aiRuntime = aiCenter.evaluateSnapshot(false, false).toJson();
  }
  return snapshot;
}

QString renderStatusText(const DiagnosticsSnapshot &snapshot) {
  QString output;
  output += QStringLiteral("application: %1\n").arg(snapshot.applicationName);
  output += QStringLiteral("version: %1\n").arg(snapshot.applicationVersion);
  output += QStringLiteral("gpu_found: %1\n").arg(boolText(snapshot.gpuFound));
  output += QStringLiteral("gpu_name: %1\n").arg(dashIfEmpty(snapshot.gpuName));
  output += QStringLiteral("gpu_count: %1\n").arg(snapshot.gpuCount);
  output += QStringLiteral("active_driver: %1\n")
                .arg(dashIfEmpty(snapshot.activeDriver));
  output += QStringLiteral("driver_version: %1\n")
                .arg(dashIfEmpty(snapshot.driverVersion));
  output += QStringLiteral("session_type: %1\n")
                .arg(dashIfEmpty(snapshot.sessionType));
  output += QStringLiteral("secure_boot_enabled: %1\n")
                .arg(boolText(snapshot.secureBootEnabled));
  output += QStringLiteral("update_available: %1\n")
                .arg(boolText(snapshot.updateAvailable));
  output += QStringLiteral("latest_driver_version: %1\n")
                .arg(dashIfEmpty(snapshot.latestDriverVersion));
  output += QStringLiteral("gpu_fan_speed_percent: %1\n")
                .arg(snapshot.gpuFanSpeedPercent);
  output += QStringLiteral("fan_control_supported: %1\n")
                .arg(boolText(snapshot.fanControlSupported));
  output += QStringLiteral("fan_mode: %1\n").arg(dashIfEmpty(snapshot.fanMode));
  return output;
}

QString renderDiagnosticsText(const DiagnosticsSnapshot &snapshot) {
  QString output;
  output += renderStatusText(snapshot);
  output += QStringLiteral("locale: %1\n").arg(snapshot.locale);
  output += QStringLiteral("current_driver_version: %1\n")
                .arg(dashIfEmpty(snapshot.currentDriverVersion));
  output += QStringLiteral("cpu_available: %1\n")
                .arg(boolText(snapshot.cpuAvailable));
  output += QStringLiteral("cpu_usage_percent: %1\n")
                .arg(snapshot.cpuUsagePercent, 0, 'f', 1);
  output +=
      QStringLiteral("cpu_temperature_c: %1\n").arg(snapshot.cpuTemperatureC);
  output += QStringLiteral("gpu_monitor_available: %1\n")
                .arg(boolText(snapshot.gpuMonitorAvailable));
  output += QStringLiteral("gpu_monitor_name: %1\n")
                .arg(dashIfEmpty(snapshot.gpuMonitorName));
  output +=
      QStringLiteral("gpu_temperature_c: %1\n").arg(snapshot.gpuTemperatureC);
  output += QStringLiteral("gpu_hotspot_temperature_c: %1\n")
                .arg(snapshot.gpuHotspotTemperatureC);
  output += QStringLiteral("gpu_memory_temperature_c: %1\n")
                .arg(snapshot.gpuMemoryTemperatureC);
  output += QStringLiteral("gpu_utilization_percent: %1\n")
                .arg(snapshot.gpuUtilizationPercent);
  output += QStringLiteral("gpu_memory_used_mib: %1\n")
                .arg(snapshot.gpuMemoryUsedMiB);
  output += QStringLiteral("gpu_memory_total_mib: %1\n")
                .arg(snapshot.gpuMemoryTotalMiB);
  output += QStringLiteral("gpu_memory_usage_percent: %1\n")
                .arg(snapshot.gpuMemoryUsagePercent);
  output += QStringLiteral("gpu_fan_speed_percent: %1\n")
                .arg(snapshot.gpuFanSpeedPercent);
  output +=
      QStringLiteral("gpu_process_count: %1\n").arg(snapshot.gpuProcessCount);
  output += QStringLiteral("fan_supported: %1\n")
                .arg(boolText(snapshot.fanSupported));
  output += QStringLiteral("fan_control_supported: %1\n")
                .arg(boolText(snapshot.fanControlSupported));
  output += QStringLiteral("fan_capability: %1\n")
                .arg(dashIfEmpty(snapshot.fanCapability));
  output += QStringLiteral("fan_hardware_type: %1\n")
                .arg(dashIfEmpty(snapshot.fanHardwareType));
  output += QStringLiteral("fan_mode: %1\n").arg(dashIfEmpty(snapshot.fanMode));
  output += QStringLiteral("fan_target_speed_percent: %1\n")
                .arg(snapshot.fanTargetSpeedPercent);
  output += QStringLiteral("fan_rpm: %1\n").arg(snapshot.fanRpm);
  output += QStringLiteral("fan_safety_override: %1\n")
                .arg(boolText(snapshot.fanSafetyOverride));
  output += QStringLiteral("fan_thermal_threshold_c: %1\n")
                .arg(snapshot.fanThermalThresholdC);
  output += QStringLiteral("fan_smoothing_enabled: %1\n")
                .arg(boolText(snapshot.fanSmoothingEnabled));
  output += QStringLiteral("ram_available: %1\n")
                .arg(boolText(snapshot.ramAvailable));
  output += QStringLiteral("ram_total_mib: %1\n").arg(snapshot.ramTotalMiB);
  output += QStringLiteral("ram_used_mib: %1\n").arg(snapshot.ramUsedMiB);
  output +=
      QStringLiteral("ram_usage_percent: %1\n").arg(snapshot.ramUsagePercent);
  output += QStringLiteral("process_monitor_available: %1\n")
                .arg(boolText(snapshot.processMonitorAvailable));
  output += QStringLiteral("process_count: %1\n").arg(snapshot.processCount);
  output += QStringLiteral("disk_available: %1\n")
                .arg(boolText(snapshot.diskAvailable));
  if (!snapshot.diskSummaryLines.isEmpty()) {
    output += QStringLiteral("disks:\n");
    for (const auto &line : snapshot.diskSummaryLines) {
      output += QStringLiteral("  %1\n").arg(line);
    }
  }
  output += QStringLiteral("network_available: %1\n")
                .arg(boolText(snapshot.networkAvailable));
  if (!snapshot.networkInterfaceLines.isEmpty()) {
    output += QStringLiteral("network_interfaces:\n");
    for (const auto &line : snapshot.networkInterfaceLines) {
      output += QStringLiteral("  %1\n").arg(line);
    }
  }
  output += QStringLiteral("power_supported: %1\n")
                .arg(boolText(snapshot.powerSupported));
  output += QStringLiteral("power_control_supported: %1\n")
                .arg(boolText(snapshot.powerControlSupported));
  output +=
      QStringLiteral("power_draw_w: %1\n").arg(snapshot.powerDrawW, 0, 'f', 1);
  output += QStringLiteral("power_limit_w: %1\n")
                .arg(snapshot.powerLimitW, 0, 'f', 1);
  output += QStringLiteral("min_power_limit_w: %1\n")
                .arg(snapshot.minPowerLimitW, 0, 'f', 1);
  output += QStringLiteral("max_power_limit_w: %1\n")
                .arg(snapshot.maxPowerLimitW, 0, 'f', 1);
  output += QStringLiteral("default_power_limit_w: %1\n")
                .arg(snapshot.defaultPowerLimitW, 0, 'f', 1);
  output += QStringLiteral("persistence_mode: %1\n")
                .arg(boolText(snapshot.persistenceModeEnabled));
  output += QStringLiteral("power_preset: %1\n")
                .arg(dashIfEmpty(snapshot.powerPreset));
  output += QStringLiteral("core_clock_offset_mhz: %1\n")
                .arg(snapshot.coreClockOffsetMHz);
  output += QStringLiteral("memory_clock_offset_mhz: %1\n")
                .arg(snapshot.memoryClockOffsetMHz);

  if (!snapshot.verificationReport.isEmpty()) {
    output += QStringLiteral("verification_report:\n%1\n")
                  .arg(snapshot.verificationReport);
  }

  return output;
}

QJsonObject renderStatusJsonObject(const DiagnosticsSnapshot &snapshot) {
  QJsonObject object;
  object.insert(QStringLiteral("command"),
                commandActionToString(CommandAction::PrintStatusJson));
  object.insert(QStringLiteral("application"), snapshot.applicationName);
  object.insert(QStringLiteral("version"), snapshot.applicationVersion);
  object.insert(QStringLiteral("gpuFound"), snapshot.gpuFound);
  object.insert(QStringLiteral("gpuName"), snapshot.gpuName);
  object.insert(QStringLiteral("gpuCount"), snapshot.gpuCount);
  object.insert(QStringLiteral("activeDriver"), snapshot.activeDriver);
  object.insert(QStringLiteral("driverVersion"), snapshot.driverVersion);
  object.insert(QStringLiteral("sessionType"), snapshot.sessionType);
  object.insert(QStringLiteral("secureBootEnabled"),
                snapshot.secureBootEnabled);
  object.insert(QStringLiteral("updateAvailable"), snapshot.updateAvailable);
  object.insert(QStringLiteral("latestDriverVersion"),
                snapshot.latestDriverVersion);
  object.insert(QStringLiteral("gpuFanSpeedPercent"),
                snapshot.gpuFanSpeedPercent);
  object.insert(QStringLiteral("fanControlSupported"),
                snapshot.fanControlSupported);
  object.insert(QStringLiteral("fanMode"), snapshot.fanMode);
  object.insert(QStringLiteral("gpuTelemetryProviders"),
                snapshot.gpuTelemetryProviders);
  if (!snapshot.hybridGraphics.isEmpty()) {
    object.insert(QStringLiteral("hybridGraphics"), snapshot.hybridGraphics);
  }
  if (!snapshot.hardwareCompatibility.isEmpty()) {
    object.insert(QStringLiteral("hardwareCompatibility"),
                  snapshot.hardwareCompatibility);
  }
  if (!snapshot.driverCenter.isEmpty()) {
    object.insert(QStringLiteral("driverCenter"), snapshot.driverCenter);
  }
  return object;
}

QJsonObject renderDiagnosticsJsonObject(const DiagnosticsSnapshot &snapshot) {
  QJsonObject object = renderStatusJsonObject(snapshot);
  object.insert(QStringLiteral("command"),
                commandActionToString(CommandAction::PrintDiagnosticsJson));
  object.insert(QStringLiteral("locale"), snapshot.locale);
  object.insert(QStringLiteral("verificationReport"),
                snapshot.verificationReport);
  object.insert(QStringLiteral("currentDriverVersion"),
                snapshot.currentDriverVersion);
  object.insert(QStringLiteral("cpuAvailable"), snapshot.cpuAvailable);
  object.insert(QStringLiteral("cpuUsagePercent"), snapshot.cpuUsagePercent);
  object.insert(QStringLiteral("cpuTemperatureC"), snapshot.cpuTemperatureC);
  object.insert(QStringLiteral("gpuMonitorAvailable"),
                snapshot.gpuMonitorAvailable);
  object.insert(QStringLiteral("gpuMonitorName"), snapshot.gpuMonitorName);
  object.insert(QStringLiteral("gpuTemperatureC"), snapshot.gpuTemperatureC);
  object.insert(QStringLiteral("gpuHotspotTemperatureC"),
                snapshot.gpuHotspotTemperatureC);
  object.insert(QStringLiteral("gpuMemoryTemperatureC"),
                snapshot.gpuMemoryTemperatureC);
  object.insert(QStringLiteral("gpuUtilizationPercent"),
                snapshot.gpuUtilizationPercent);
  object.insert(QStringLiteral("gpuMemoryUsedMiB"), snapshot.gpuMemoryUsedMiB);
  object.insert(QStringLiteral("gpuMemoryTotalMiB"),
                snapshot.gpuMemoryTotalMiB);
  object.insert(QStringLiteral("gpuMemoryUsagePercent"),
                snapshot.gpuMemoryUsagePercent);
  object.insert(QStringLiteral("gpuFanSpeedPercent"),
                snapshot.gpuFanSpeedPercent);
  object.insert(QStringLiteral("gpuProcessCount"), snapshot.gpuProcessCount);
  object.insert(QStringLiteral("fanSupported"), snapshot.fanSupported);
  object.insert(QStringLiteral("fanControlSupported"),
                snapshot.fanControlSupported);
  object.insert(QStringLiteral("fanCapability"), snapshot.fanCapability);
  object.insert(QStringLiteral("fanHardwareType"), snapshot.fanHardwareType);
  object.insert(QStringLiteral("fanMode"), snapshot.fanMode);
  object.insert(QStringLiteral("fanTargetSpeedPercent"),
                snapshot.fanTargetSpeedPercent);
  object.insert(QStringLiteral("fanRpm"), snapshot.fanRpm);
  object.insert(QStringLiteral("fanSafetyOverride"),
                snapshot.fanSafetyOverride);
  object.insert(QStringLiteral("fanThermalThresholdC"),
                snapshot.fanThermalThresholdC);
  object.insert(QStringLiteral("fanSmoothingEnabled"),
                snapshot.fanSmoothingEnabled);
  object.insert(QStringLiteral("ramAvailable"), snapshot.ramAvailable);
  object.insert(QStringLiteral("ramTotalMiB"), snapshot.ramTotalMiB);
  object.insert(QStringLiteral("ramUsedMiB"), snapshot.ramUsedMiB);
  object.insert(QStringLiteral("ramUsagePercent"), snapshot.ramUsagePercent);
  object.insert(QStringLiteral("processMonitorAvailable"),
                snapshot.processMonitorAvailable);
  object.insert(QStringLiteral("processCount"), snapshot.processCount);
  object.insert(QStringLiteral("diskAvailable"), snapshot.diskAvailable);
  QJsonArray diskLines;
  for (const auto &line : snapshot.diskSummaryLines) {
    diskLines.append(line);
  }
  object.insert(QStringLiteral("diskSummaryLines"), diskLines);
  object.insert(QStringLiteral("networkAvailable"), snapshot.networkAvailable);
  QJsonArray networkLines;
  for (const auto &line : snapshot.networkInterfaceLines) {
    networkLines.append(line);
  }
  object.insert(QStringLiteral("networkInterfaceLines"), networkLines);
  object.insert(QStringLiteral("powerSupported"), snapshot.powerSupported);
  object.insert(QStringLiteral("powerControlSupported"),
                snapshot.powerControlSupported);
  object.insert(QStringLiteral("powerDrawW"), snapshot.powerDrawW);
  object.insert(QStringLiteral("powerLimitW"), snapshot.powerLimitW);
  object.insert(QStringLiteral("minPowerLimitW"), snapshot.minPowerLimitW);
  object.insert(QStringLiteral("maxPowerLimitW"), snapshot.maxPowerLimitW);
  object.insert(QStringLiteral("defaultPowerLimitW"),
                snapshot.defaultPowerLimitW);
  object.insert(QStringLiteral("persistenceMode"),
                snapshot.persistenceModeEnabled);
  object.insert(QStringLiteral("powerPreset"), snapshot.powerPreset);
  object.insert(QStringLiteral("coreClockOffsetMHz"),
                snapshot.coreClockOffsetMHz);
  object.insert(QStringLiteral("memoryClockOffsetMHz"),
                snapshot.memoryClockOffsetMHz);
  if (!snapshot.kernelInfo.isEmpty()) {
    object.insert(QStringLiteral("kernelInfo"), snapshot.kernelInfo);
  }
  if (!snapshot.ecosystem.isEmpty()) {
    object.insert(QStringLiteral("ecosystem"), snapshot.ecosystem);
  }
  if (!snapshot.aiRuntime.isEmpty()) {
    object.insert(QStringLiteral("aiRuntime"), snapshot.aiRuntime);
  }
  return object;
}

QString renderAiStatusText(const QJsonObject &aiRuntime) {
  QString output;
  QTextStream out(&output);
  out << "Local AI Hardware & Runtimes\n";
  out << "summary: "
      << dashIfEmpty(
             aiRuntime.value(QStringLiteral("overallSummary")).toString())
      << '\n';
  const auto cpu = aiRuntime.value(QStringLiteral("cpu")).toObject();
  out << "cpu: "
      << dashIfEmpty(cpu.value(QStringLiteral("architecture")).toString())
      << " (" << cpu.value(QStringLiteral("physicalCores")).toInt() << "C/"
      << cpu.value(QStringLiteral("logicalThreads")).toInt() << "T)\n";
  const auto mem = aiRuntime.value(QStringLiteral("memory")).toObject();
  out << "memory: " << mem.value(QStringLiteral("totalRamMiB")).toInteger()
      << " MiB total, "
      << mem.value(QStringLiteral("availableRamMiB")).toInteger()
      << " MiB available\n";
  const auto gpus = aiRuntime.value(QStringLiteral("gpus")).toArray();
  out << "gpus: " << gpus.size() << '\n';
  for (const auto &gpuVal : gpus) {
    const auto g = gpuVal.toObject();
    out << "  - " << g.value(QStringLiteral("vendor")).toString() << ' '
        << g.value(QStringLiteral("model")).toString() << " ["
        << g.value(QStringLiteral("hardwareId")).toString()
        << "] memory=" << g.value(QStringLiteral("memoryKind")).toString();
    if (g.value(QStringLiteral("dedicatedVramKnown")).toBool()) {
      out << " vram="
          << g.value(QStringLiteral("dedicatedVramTotalMiB")).toInteger()
          << "MiB";
    }
    out << '\n';
  }
  out << "runtimes:\n";
  for (const auto &rtVal :
       aiRuntime.value(QStringLiteral("runtimes")).toArray()) {
    const auto r = rtVal.toObject();
    out << "  - " << r.value(QStringLiteral("id")).toString()
        << ": status=" << r.value(QStringLiteral("status")).toString()
        << " inference="
        << dashIfEmpty(
               r.value(QStringLiteral("inferenceVerification")).toString())
        << " install="
        << r.value(QStringLiteral("installationState")).toString()
        << " sentinel="
        << r.value(QStringLiteral("sentinelCompatibility")).toString() << '\n';
  }
  const auto sentinelConn =
      aiRuntime.value(QStringLiteral("sentinelConnection")).toObject();
  const auto sentinel = aiRuntime.value(QStringLiteral("sentinel")).toObject();
  out << "sentinel: installed="
      << boolText(
             sentinelConn.value(QStringLiteral("installed"))
                 .toBool(sentinel.value(QStringLiteral("installed")).toBool()))
      << " state="
      << dashIfEmpty(
             sentinelConn.value(QStringLiteral("connectionState"))
                 .toString(sentinel.value(QStringLiteral("connectionState"))
                               .toString()))
      << " protocol="
      << dashIfEmpty(
             sentinelConn.value(QStringLiteral("protocolVersion")).toString())
      << " models="
      << sentinelConn.value(QStringLiteral("models")).toArray().size() << '\n';
  const auto activeModel =
      sentinelConn.value(QStringLiteral("activeModelId")).toString();
  if (!activeModel.isEmpty()) {
    out << "active_model: "
        << dashIfEmpty(sentinelConn.value(QStringLiteral("activeProviderId"))
                           .toString())
        << '/' << activeModel << '\n';
  }
  const auto perms =
      sentinelConn.value(QStringLiteral("permissions")).toObject();
  if (!perms.isEmpty()) {
    out << "permissions: verified="
        << boolText(perms.value(QStringLiteral("verified")).toBool())
        << " policy="
        << dashIfEmpty(perms.value(QStringLiteral("policyState")).toString())
        << " network="
        << dashIfEmpty(perms.value(QStringLiteral("networkMode")).toString())
        << " polkit_authoritative="
        << boolText(
               perms.value(QStringLiteral("polkitAuthoritative")).toBool(true))
        << '\n';
  }
  return output;
}

} // namespace RoControlCli
