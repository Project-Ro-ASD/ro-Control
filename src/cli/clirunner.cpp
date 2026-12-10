#include "clirunner.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTimer>

#include "backend/ai/airuntimecenter.h"
#include "backend/fan/fancontroller.h"
#include "backend/logs/logmanager.h"
#include "backend/monitor/cpumonitor.h"
#include "backend/monitor/devicemanagement.h"
#include "backend/monitor/diskmonitor.h"
#include "backend/monitor/gpumonitor.h"
#include "backend/monitor/networkmonitor.h"
#include "backend/monitor/processmonitor.h"
#include "backend/monitor/rammonitor.h"
#include "backend/nvidia/detector.h"
#include "backend/nvidia/installer.h"
#include "backend/nvidia/updater.h"
#include "backend/power/powercontroller.h"
#include "backend/services/servicemanager.h"
#include "backend/system/controlclient.h"
#include "backend/system/controltypes.h"
#include "backend/system/dnfmanager.h"
#include "backend/system/healthguard.h"
#include "backend/system/providercontract.h"
#include "backend/system/systeminfoprovider.h"

namespace RoControlCli {

namespace {

QJsonObject serviceSummaryJson(const RoControl::ServiceSummary &service) {
  return {{QStringLiteral("serviceId"), service.id},
          {QStringLiteral("name"), service.name},
          {QStringLiteral("description"), service.description},
          {QStringLiteral("activeState"), service.activeState},
          {QStringLiteral("subState"), service.subState},
          {QStringLiteral("unitFileState"), service.unitFileState}};
}

QString serviceReadResult(RoControl::ProviderErrorKind kind) {
  switch (kind) {
  case RoControl::ProviderErrorKind::None:
    return QStringLiteral("ok");
  case RoControl::ProviderErrorKind::NotFound:
    return QStringLiteral("not_found");
  case RoControl::ProviderErrorKind::AccessDenied:
    return QStringLiteral("access_denied");
  case RoControl::ProviderErrorKind::Disconnected:
    return QStringLiteral("disconnected");
  case RoControl::ProviderErrorKind::Other:
    return QStringLiteral("provider_error");
  }
  return QStringLiteral("provider_error");
}

CliExecutionResult
executeServicesCommand(const RoControlCli::ParsedCommand &command) {
  using namespace RoControl;
  SystemdProvider provider;
  QEventLoop loop;
  const ServiceId id{serviceScopeFromString(command.serviceScope),
                     command.payload};
  const bool list = command.serviceAction == QStringLiteral("list");
  const bool status = command.serviceAction == QStringLiteral("status");
  QString code = QStringLiteral("timeout");
  QString error;
  QStringList lines;
  QJsonObject result{{QStringLiteral("scope"), command.serviceScope},
                     {QStringLiteral("action"), command.serviceAction}};
  if (!list)
    result.insert(QStringLiteral("serviceId"), id.toKey());

  QObject::connect(&provider, &SystemdProvider::servicesFetched, &loop,
                   [&](quint64, const ServiceListResult &reply) {
                     code = serviceReadResult(reply.errorKind);
                     error = reply.errorMessage;
                     QJsonArray services;
                     for (const auto &service : reply.services) {
                       services.append(serviceSummaryJson(service));
                       lines.append(QStringLiteral("%1  %2  %3")
                                        .arg(service.name, service.activeState,
                                             service.unitFileState));
                     }
                     result.insert(QStringLiteral("services"), services);
                     loop.quit();
                   });
  QObject::connect(
      &provider, &SystemdProvider::serviceDetailFetched, &loop,
      [&](quint64, const ServiceDetailResult &reply) {
        const QString readResult = serviceReadResult(reply.errorKind);
        if (status) {
          code = readResult;
          error = reply.errorMessage;
        } else {
          result.insert(QStringLiteral("statusResult"), readResult);
          result.insert(QStringLiteral("statusError"), reply.errorMessage);
        }
        if (reply.ok) {
          auto unit = serviceSummaryJson(reply.detail.summary);
          unit.insert(QStringLiteral("mainPid"),
                      static_cast<qint64>(reply.detail.mainPid));
          unit.insert(QStringLiteral("serviceResult"), reply.detail.result);
          result.insert(QStringLiteral("service"), unit);
          lines.append(QStringLiteral("%1  %2  %3")
                           .arg(reply.detail.summary.name,
                                reply.detail.summary.activeState,
                                reply.detail.summary.unitFileState));
        } else if (!status) {
          lines.append(
              QStringLiteral("Current unit status: %1").arg(readResult));
        }
        loop.quit();
      });
  QObject::connect(
      &provider, &SystemdProvider::serviceActionFinished, &loop,
      [&](const QString &, const QString &, const QString &replyCode,
          const QString &jobResult, const QString &replyError) {
        code = replyCode;
        error = replyError;
        result.insert(QStringLiteral("jobResult"), jobResult);
        if (!jobResult.isEmpty())
          lines.append(QStringLiteral("systemd job: %1").arg(jobResult));
        provider.fetchServiceDetail(id, 1);
      });

  QTimer deadline;
  deadline.setSingleShot(true);
  QObject::connect(&deadline, &QTimer::timeout, &loop, [&] {
    if (!list && !status && !result.contains(QStringLiteral("jobResult")))
      code = QStringLiteral("outcome_unknown");
    else if (!list && !status)
      result.insert(QStringLiteral("statusResult"), QStringLiteral("timeout"));
    loop.quit();
  });
  QTimer::singleShot(0, &loop, [&] {
    deadline.start(list || status ? 20000 : 110000);
    if (list)
      provider.fetchServices(id.scope, 1);
    else if (status)
      provider.fetchServiceDetail(id, 1);
    else if (!provider.runServiceAction(id, command.serviceAction, false)) {
      code = QStringLiteral("invalid_target");
      loop.quit();
    }
  });
  loop.exec();
  result.insert(QStringLiteral("result"), code);
  if (!error.isEmpty())
    result.insert(QStringLiteral("error"), error);

  CliExecutionResult output;
  output.exitCode = code == QStringLiteral("ok") ? 0 : 1;
  if (command.json)
    output.stdoutText = QString::fromUtf8(QJsonDocument(result).toJson());
  else {
    output.stdoutText = lines.join(QLatin1Char('\n'));
    if (output.exitCode != 0)
      output.stderrText =
          error.isEmpty() ? code : QStringLiteral("%1: %2").arg(code, error);
  }
  return output;
}

} // namespace

CliExecutionResult executeCliCommand(const ParsedCommand &command,
                                     const QString &applicationName,
                                     const QString &applicationVersion) {
  if (command.action == RoControlCli::CommandAction::Services)
    return executeServicesCommand(command);

  CliExecutionResult result;

  if (command.action == RoControlCli::CommandAction::UpgradePreview) {
    const auto preview = DnfManager::previewUpgrade(command.refreshMetadata);
    const auto state = preview.value(QStringLiteral("state")).toString();
    result.exitCode = state == QStringLiteral("ready") ? 0 : 1;
    if (command.json) {
      result.stdoutText = QString::fromUtf8(
          QJsonDocument(QJsonObject::fromVariantMap(preview)).toJson());
    } else {
      result.stdoutText = preview.value(QStringLiteral("output")).toString();
      result.stderrText = preview.value(QStringLiteral("error")).toString();
      if (result.stdoutText.isEmpty() && result.stderrText.isEmpty())
        result.stderrText = state;
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::UpdateCandidates) {
    const QVariantMap updates =
        DnfManager::updateCandidates(command.refreshMetadata);
    const auto state = updates.value(QStringLiteral("state")).toString();
    result.exitCode = state == QStringLiteral("ready") ? 0 : 1;
    if (command.json) {
      result.stdoutText = QString::fromUtf8(
          QJsonDocument(QJsonObject::fromVariantMap(updates)).toJson());
    } else {
      QStringList lines{
          QStringLiteral("DNF5 update candidates (%1): %2")
              .arg(updates.value(QStringLiteral("source")).toString(), state)};
      for (const auto &candidate :
           updates.value(QStringLiteral("packages")).toList()) {
        const auto item = candidate.toMap();
        lines.append(
            QStringLiteral("%1.%2 %3")
                .arg(item.value(QStringLiteral("name")).toString(),
                     item.value(QStringLiteral("architecture")).toString(),
                     item.value(QStringLiteral("version")).toString()));
      }
      result.stdoutText = lines.join(QLatin1Char('\n'));
      result.stderrText = updates.value(QStringLiteral("error")).toString();
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintAiStatusText ||
      command.action == RoControlCli::CommandAction::PrintAiStatusJson) {
    RoControl::AiRuntimeCenter aiCenter;
    const auto aiJson = aiCenter.evaluateSnapshot(false, false).toJson();
    if (command.action == RoControlCli::CommandAction::PrintAiStatusJson) {
      result.stdoutText = QString::fromUtf8(
          QJsonDocument(aiJson).toJson(QJsonDocument::Indented));
    } else {
      result.stdoutText = RoControlCli::renderAiStatusText(aiJson);
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintStatusText ||
      command.action == RoControlCli::CommandAction::PrintStatusJson ||
      command.action == RoControlCli::CommandAction::PrintDiagnosticsText ||
      command.action == RoControlCli::CommandAction::PrintDiagnosticsJson) {
    const auto snapshot =
        RoControlCli::collectDiagnostics(applicationName, applicationVersion);

    if (command.action == RoControlCli::CommandAction::PrintStatusJson) {
      result.stdoutText = QString::fromUtf8(
          QJsonDocument(RoControlCli::renderStatusJsonObject(snapshot))
              .toJson(QJsonDocument::Indented));
    } else if (command.action == RoControlCli::CommandAction::PrintStatusText) {
      result.stdoutText = RoControlCli::renderStatusText(snapshot);
    } else if (command.action ==
               RoControlCli::CommandAction::PrintDiagnosticsJson) {
      result.stdoutText = QString::fromUtf8(
          QJsonDocument(RoControlCli::renderDiagnosticsJsonObject(snapshot))
              .toJson(QJsonDocument::Indented));
    } else {
      result.stdoutText = RoControlCli::renderDiagnosticsText(snapshot);
    }

    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintFanStatusText ||
      command.action == RoControlCli::CommandAction::PrintFanStatusJson) {
    RoControl::ControlClient client;
    const auto response = client.getFanStatus();
    if (!response.isOk()) {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
      return result;
    }

    const QJsonObject &data = response.data;
    if (command.action == RoControlCli::CommandAction::PrintFanStatusJson) {
      QJsonObject obj;
      obj.insert(QStringLiteral("command"), QStringLiteral("fan-status"));
      obj.insert(QStringLiteral("deviceId"),
                 data.value(QStringLiteral("deviceId")).toString());
      obj.insert(QStringLiteral("supported"),
                 data.value(QStringLiteral("supported")).toBool());
      obj.insert(QStringLiteral("controlSupported"),
                 data.value(QStringLiteral("controlSupported")).toBool());
      obj.insert(QStringLiteral("capability"),
                 data.value(QStringLiteral("capability")).toString());
      obj.insert(QStringLiteral("hardwareType"),
                 data.value(QStringLiteral("hardwareType")).toString());
      obj.insert(QStringLiteral("gpuFanSpeedPercent"),
                 data.value(QStringLiteral("gpuFanSpeedPercent")).toInt());
      obj.insert(QStringLiteral("fanRpm"),
                 data.value(QStringLiteral("fanRpm")).toInt());
      obj.insert(QStringLiteral("mode"),
                 data.value(QStringLiteral("mode")).toString());
      obj.insert(QStringLiteral("appliedMode"),
                 data.value(QStringLiteral("appliedMode")).toString());
      obj.insert(QStringLiteral("effectiveMode"),
                 data.value(QStringLiteral("effectiveMode")).toString());
      obj.insert(QStringLiteral("targetFanSpeedPercent"),
                 data.value(QStringLiteral("targetFanSpeedPercent")).toInt());
      obj.insert(QStringLiteral("safetyOverrideActive"),
                 data.value(QStringLiteral("safetyOverrideActive")).toBool());
      obj.insert(QStringLiteral("thermalThresholdC"),
                 data.value(QStringLiteral("thermalThresholdC")).toInt(85));
      obj.insert(QStringLiteral("gpuTemperatureC"),
                 data.value(QStringLiteral("gpuTemperatureC")).toInt());
      obj.insert(QStringLiteral("sampleAvailable"),
                 data.value(QStringLiteral("sampleAvailable")).toBool());
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      const QString mode =
          data.value(QStringLiteral("mode")).toString(QStringLiteral("auto"));
      const QString appliedMode =
          data.value(QStringLiteral("appliedMode")).toString(mode);
      result.stdoutText =
          QStringLiteral("device_id: %1\n"
                         "fan_supported: %2\n"
                         "fan_control_supported: %3\n"
                         "fan_capability: %4\n"
                         "fan_hardware_type: %5\n"
                         "gpu_fan_speed_percent: %6%\n"
                         "fan_rpm: %7\n"
                         "fan_mode: %8\n"
                         "fan_applied_mode: %9\n"
                         "fan_target_speed_percent: %10%\n"
                         "gpu_temperature_c: %11 C\n"
                         "thermal_threshold_c: %12 C\n"
                         "safety_override: %13\n"
                         "sample_available: %14\n")
              .arg(data.value(QStringLiteral("deviceId")).toString())
              .arg(data.value(QStringLiteral("supported")).toBool()
                       ? QStringLiteral("yes")
                       : QStringLiteral("no"))
              .arg(data.value(QStringLiteral("controlSupported")).toBool()
                       ? QStringLiteral("yes")
                       : QStringLiteral("no"))
              .arg(data.value(QStringLiteral("capability"))
                       .toString(QStringLiteral("unsupported")))
              .arg(data.value(QStringLiteral("hardwareType"))
                       .toString(QStringLiteral("None")))
              .arg(data.value(QStringLiteral("gpuFanSpeedPercent")).toInt())
              .arg(data.value(QStringLiteral("fanRpm")).toInt())
              .arg(mode)
              .arg(appliedMode)
              .arg(data.value(QStringLiteral("targetFanSpeedPercent")).toInt())
              .arg(data.value(QStringLiteral("gpuTemperatureC")).toInt())
              .arg(data.value(QStringLiteral("thermalThresholdC")).toInt(85))
              .arg(data.value(QStringLiteral("safetyOverrideActive")).toBool()
                       ? QStringLiteral("active")
                       : QStringLiteral("inactive"))
              .arg(data.value(QStringLiteral("sampleAvailable")).toBool()
                       ? QStringLiteral("yes")
                       : QStringLiteral("no"));
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::FanSetSpeed) {
    RoControl::ControlClient client;
    const int speed = command.payload.toInt();
    const auto response = client.setFanSpeed(QString(), speed);
    if (!response.isOk()) {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
      return result;
    }
    result.stdoutText =
        QStringLiteral("Fan speed set to %1% (manual mode).\n").arg(speed);
    result.exitCode = 0;
    return result;
  }

  if (command.action == RoControlCli::CommandAction::FanSetMode) {
    RoControl::ControlClient client;
    const auto response = client.setFanMode(QString(), command.payload);
    if (!response.isOk()) {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
      return result;
    }
    if (!response.appliedValue.isEmpty() &&
        response.appliedValue != response.requestedValue) {
      result.stdoutText =
          QStringLiteral("Fan mode requested '%1' (applied: '%2').\n")
              .arg(response.requestedValue, response.appliedValue);
    } else {
      result.stdoutText =
          QStringLiteral("Fan mode set to '%1'.\n").arg(command.payload);
    }
    result.exitCode = 0;
    return result;
  }

  if (command.action == RoControlCli::CommandAction::FanReset) {
    RoControl::ControlClient client;
    const auto response = client.resetFanToAuto(QString());
    if (!response.isOk()) {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
      return result;
    }
    result.stdoutText =
        QStringLiteral("Fan control reset to automatic driver/VBIOS mode.\n");
    result.exitCode = 0;
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintPowerStatusText ||
      command.action == RoControlCli::CommandAction::PrintPowerStatusJson) {
    RoControl::ControlClient client;
    const auto response = client.getPowerStatus();
    if (!response.isOk()) {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
      return result;
    }

    const QJsonObject &data = response.data;
    if (command.action == RoControlCli::CommandAction::PrintPowerStatusJson) {
      QJsonObject obj;
      obj.insert(QStringLiteral("command"), QStringLiteral("power-status"));
      obj.insert(QStringLiteral("deviceId"),
                 data.value(QStringLiteral("deviceId")).toString());
      obj.insert(QStringLiteral("supported"),
                 data.value(QStringLiteral("supported")).toBool());
      obj.insert(QStringLiteral("controlSupported"),
                 data.value(QStringLiteral("controlSupported")).toBool());
      obj.insert(QStringLiteral("powerDrawW"),
                 data.value(QStringLiteral("powerDrawW")).toDouble());
      obj.insert(QStringLiteral("powerLimitW"),
                 data.value(QStringLiteral("powerLimitW")).toDouble());
      obj.insert(QStringLiteral("minPowerLimitW"),
                 data.value(QStringLiteral("minPowerLimitW")).toDouble());
      obj.insert(QStringLiteral("maxPowerLimitW"),
                 data.value(QStringLiteral("maxPowerLimitW")).toDouble());
      obj.insert(QStringLiteral("defaultPowerLimitW"),
                 data.value(QStringLiteral("defaultPowerLimitW")).toDouble());
      obj.insert(QStringLiteral("persistenceMode"),
                 data.value(QStringLiteral("persistenceMode")).toBool());
      obj.insert(QStringLiteral("powerPreset"),
                 data.value(QStringLiteral("powerPreset"))
                     .toString(QStringLiteral("balanced")));
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      result.stdoutText =
          QStringLiteral("power_supported: %1\n"
                         "power_control_supported: %2\n"
                         "power_draw_w: %3 W\n"
                         "power_limit_w: %4 W\n"
                         "min_power_limit_w: %5 W\n"
                         "max_power_limit_w: %6 W\n"
                         "default_power_limit_w: %7 W\n"
                         "persistence_mode: %8\n"
                         "power_preset: %9\n")
              .arg(data.value(QStringLiteral("supported")).toBool()
                       ? QStringLiteral("yes")
                       : QStringLiteral("no"))
              .arg(data.value(QStringLiteral("controlSupported")).toBool()
                       ? QStringLiteral("yes")
                       : QStringLiteral("no"))
              .arg(data.value(QStringLiteral("powerDrawW")).toDouble(), 0, 'f',
                   1)
              .arg(data.value(QStringLiteral("powerLimitW")).toDouble(), 0, 'f',
                   1)
              .arg(data.value(QStringLiteral("minPowerLimitW")).toDouble(), 0,
                   'f', 1)
              .arg(data.value(QStringLiteral("maxPowerLimitW")).toDouble(), 0,
                   'f', 1)
              .arg(data.value(QStringLiteral("defaultPowerLimitW")).toDouble(),
                   0, 'f', 1)
              .arg(data.value(QStringLiteral("persistenceMode")).toBool()
                       ? QStringLiteral("enabled")
                       : QStringLiteral("disabled"))
              .arg(data.value(QStringLiteral("powerPreset"))
                       .toString(QStringLiteral("balanced")));
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PowerSetLimit) {
    RoControl::ControlClient client;
    const double watts = command.payload.toDouble();
    const auto response = client.setPowerLimit(QString(), watts);
    if (response.isOk()) {
      result.stdoutText = QStringLiteral("GPU power limit set to %1 W.\n")
                              .arg(watts, 0, 'f', 0);
      result.exitCode = 0;
    } else {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PowerSetPreset) {
    RoControl::ControlClient client;
    const auto response = client.setPowerPreset(QString(), command.payload);
    if (response.isOk()) {
      result.stdoutText =
          QStringLiteral("Power preset set to '%1'.\n").arg(command.payload);
      result.exitCode = 0;
    } else {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PowerSetPersistence) {
    RoControl::ControlClient client;
    const bool enable = (command.payload == QStringLiteral("1"));
    const auto response = client.setPersistenceMode(QString(), enable);
    if (response.isOk()) {
      result.stdoutText = QStringLiteral("Persistence mode set to %1.\n")
                              .arg(enable ? QStringLiteral("enabled")
                                          : QStringLiteral("disabled"));
      result.exitCode = 0;
    } else {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PowerSetClocks) {
    RoControl::ControlClient client;
    const QStringList parts = command.payload.split(QLatin1Char(':'));
    const int core = parts.value(0).toInt();
    const int mem = parts.value(1).toInt();
    const auto response = client.setClockOffsets(QString(), core, mem);
    if (response.isOk()) {
      const QString coreSign = core >= 0 ? QStringLiteral("+") : QString();
      const QString memSign = mem >= 0 ? QStringLiteral("+") : QString();
      result.stdoutText =
          QStringLiteral(
              "GPU clock offsets set to Core: %1%2 MHz, Memory: %3%4 MHz.\n")
              .arg(coreSign)
              .arg(core)
              .arg(memSign)
              .arg(mem);
      result.exitCode = 0;
    } else {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::FanSetSmoothing) {
    RoControl::ControlClient client;
    const QStringList parts = command.payload.split(QLatin1Char(':'));
    const bool on = (parts.value(0) == QStringLiteral("1"));
    const int rampUp =
        (parts.size() >= 2 && !parts.at(1).isEmpty()) ? parts.at(1).toInt() : 0;
    const int rampDown =
        (parts.size() >= 3 && !parts.at(2).isEmpty()) ? parts.at(2).toInt() : 0;
    const int hysteresis = (parts.size() >= 4 && !parts.at(3).isEmpty())
                               ? parts.at(3).toInt()
                               : -1;
    const auto response =
        client.setFanSmoothing(QString(), on, rampUp, rampDown, hysteresis);
    if (!response.isOk()) {
      result.stderrText = QStringLiteral("Error [%1]: %2\n")
                              .arg(RoControl::resultCodeToString(response.code),
                                   response.message);
      result.exitCode = 1;
      return result;
    }
    result.stdoutText = response.message + QLatin1Char('\n');
    result.exitCode = 0;
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintProcessesText ||
      command.action == RoControlCli::CommandAction::PrintProcessesJson) {
    GpuMonitor gpuMonitor;
    gpuMonitor.stop();
    gpuMonitor.refresh();
    const auto procs = gpuMonitor.gpuProcesses();
    if (command.action == RoControlCli::CommandAction::PrintProcessesJson) {
      QJsonObject obj;
      QJsonArray arr;
      for (const auto &p : procs) {
        arr.append(QJsonObject::fromVariantMap(p.toMap()));
      }
      obj.insert(QStringLiteral("command"), QStringLiteral("processes"));
      obj.insert(QStringLiteral("count"), procs.size());
      obj.insert(QStringLiteral("processes"), arr);
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      if (procs.isEmpty()) {
        result.stdoutText =
            QStringLiteral("No active GPU processes detected.\n");
      } else {
        result.stdoutText = QStringLiteral("PID\tNAME\t\t\tTYPE\t\t\tVRAM\n");
        result.stdoutText +=
            QStringLiteral("───────────────────────────────────────────────────"
                           "────────────────\n");
        for (const auto &p : procs) {
          const auto m = p.toMap();
          result.stdoutText +=
              QStringLiteral("%1\t%2\t%3\t%4 MiB\n")
                  .arg(m.value(QStringLiteral("pid")).toInt(), -6)
                  .arg(m.value(QStringLiteral("name")).toString(), -20)
                  .arg(m.value(QStringLiteral("type")).toString(), -20)
                  .arg(m.value(QStringLiteral("vramMiB")).toInt());
        }
      }
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::KillProcess) {
    GpuMonitor gpuMonitor;
    gpuMonitor.stop();
    const int pid = command.payload.toInt();
    if (gpuMonitor.killProcess(pid)) {
      result.stdoutText =
          QStringLiteral("Process %1 terminated successfully.\n").arg(pid);
      result.exitCode = 0;
    } else {
      const QString reason = gpuMonitor.statusMessage();
      if (!reason.isEmpty()) {
        result.stderrText =
            QStringLiteral("Failed to terminate process %1: %2\n")
                .arg(pid)
                .arg(reason);
      } else {
        result.stderrText =
            QStringLiteral("Failed to terminate process %1.\n").arg(pid);
      }
      result.exitCode = 1;
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintGpusText ||
      command.action == RoControlCli::CommandAction::PrintGpusJson) {
    GpuMonitor gpuMonitor;
    gpuMonitor.stop();
    gpuMonitor.refresh();
    const auto gpus = gpuMonitor.gpuDevices();
    const auto allProviders =
        RoControl::ProviderRegistry::describeAllGpuProviders(&gpuMonitor);
    const auto hybrid =
        RoControl::ProviderRegistry::analyzeHybridGraphics(&gpuMonitor);
    const auto compat =
        RoControl::ProviderRegistry::evaluateHardwareCompatibility(&gpuMonitor);
    if (command.action == RoControlCli::CommandAction::PrintGpusJson) {
      QJsonObject obj;
      QJsonArray arr;
      for (const auto &g : gpus) {
        arr.append(QJsonObject::fromVariantMap(g.toMap()));
      }
      QJsonArray invArr;
      for (const auto &p : allProviders) {
        invArr.append(p.toJson());
      }
      obj.insert(QStringLiteral("command"), QStringLiteral("gpus"));
      obj.insert(QStringLiteral("count"), gpus.size());
      obj.insert(QStringLiteral("inventoryCount"), allProviders.size());
      obj.insert(QStringLiteral("selectedIndex"),
                 gpuMonitor.selectedGpuIndex());
      obj.insert(QStringLiteral("devices"), arr);
      obj.insert(QStringLiteral("inventory"), invArr);
      obj.insert(QStringLiteral("hybridGraphics"), hybrid.toJson());
      obj.insert(QStringLiteral("compatibility"), compat.toJson());
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      result.stdoutText =
          QStringLiteral("INDEX\tNAME\t\t\t\tPCI BUS ID\t\tUUID\n");
      result.stdoutText +=
          QStringLiteral("─────────────────────────────────────────────────────"
                         "────────────────────────\n");
      for (const auto &g : gpus) {
        const auto m = g.toMap();
        const int idx = m.value(QStringLiteral("index")).toInt();
        const QString star = (idx == gpuMonitor.selectedGpuIndex())
                                 ? QStringLiteral("*")
                                 : QStringLiteral(" ");
        result.stdoutText +=
            QStringLiteral("%1%2\t%3\t%4\t%5\n")
                .arg(star)
                .arg(idx, -4)
                .arg(m.value(QStringLiteral("name")).toString(), -30)
                .arg(m.value(QStringLiteral("pciBusId")).toString(), -16)
                .arg(m.value(QStringLiteral("uuid")).toString());
      }
      if (!allProviders.isEmpty()) {
        result.stdoutText +=
            QStringLiteral("\nHybrid Topology: %1 (session: %2, offload: %3)\n")
                .arg(hybrid.topology, hybrid.sessionType,
                     hybrid.renderOffloadStatus);
        result.stdoutText += QStringLiteral("Compatibility: %1 — %2\n")
                                 .arg(compat.overallStatus, compat.summary);
        for (const auto &p : allProviders) {
          result.stdoutText +=
              QStringLiteral("  - %1 [%2] driver=%3 provider=%4 power=%5 "
                             "control=%6\n")
                  .arg(p.model.isEmpty() ? p.hardwareId : p.model,
                       p.gpuClass.isEmpty() ? QStringLiteral("unknown")
                                            : p.gpuClass,
                       p.driver.isEmpty() ? QStringLiteral("-") : p.driver,
                       p.providerId,
                       p.runtimePowerStatus.isEmpty()
                           ? QStringLiteral("unknown")
                           : p.runtimePowerStatus,
                       p.isControlTarget ? QStringLiteral("yes")
                                         : QStringLiteral("no"));
        }
      }
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::SelectGpu) {
    GpuMonitor gpuMonitor;
    gpuMonitor.stop();
    gpuMonitor.refresh();
    const int idx = command.payload.toInt();
    const auto selection = gpuMonitor.selectPresentGpu(
        idx, gpuMonitor.gpuUuidForIndex(idx), gpuMonitor.gpuDevices());
    if (selection != GpuMonitor::SelectionResult::Applied) {
      result.stderrText =
          selection == GpuMonitor::SelectionResult::SettingsError
              ? QStringLiteral(
                    "Error: GPU selection could not be saved atomically.\n")
              : QStringLiteral("Error: GPU index %1 is unavailable.\n")
                    .arg(idx);
      result.exitCode = 1;
      return result;
    }
    result.stdoutText =
        QStringLiteral("Active GPU set to index %1.\n").arg(idx);
    result.exitCode = 0;
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintProcessListText ||
      command.action == RoControlCli::CommandAction::PrintProcessListJson) {
    ProcessMonitor processMonitor;
    processMonitor.stop();
    processMonitor.refresh();
    // CPU% on first sample is 0; do a second sample to get real numbers.
    processMonitor.refresh();
    const auto all = processMonitor.allProcesses();
    if (command.action == RoControlCli::CommandAction::PrintProcessListJson) {
      QJsonObject obj;
      QJsonArray arr;
      for (const auto &p : all) {
        arr.append(QJsonObject::fromVariantMap(p.toMap()));
      }
      obj.insert(QStringLiteral("command"), QStringLiteral("process-list"));
      obj.insert(QStringLiteral("count"), all.size());
      obj.insert(QStringLiteral("processes"), arr);
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      if (all.isEmpty()) {
        result.stdoutText = QStringLiteral("No processes detected.\n");
      } else {
        // Sort by CPU% descending for the text output.
        QVariantList sorted = all;
        std::sort(
            sorted.begin(), sorted.end(),
            [](const QVariant &a, const QVariant &b) {
              return a.toMap().value(QStringLiteral("cpuPercent")).toDouble() >
                     b.toMap().value(QStringLiteral("cpuPercent")).toDouble();
            });
        result.stdoutText = QStringLiteral(
            "PID\tNAME\t\t\tCPU%\tMEM (MiB)\n"
            "───────────────────────────────────────────────────\n");
        const int limit = std::min(static_cast<int>(sorted.size()), 40);
        for (int i = 0; i < limit; ++i) {
          const auto m = sorted.at(i).toMap();
          result.stdoutText +=
              QStringLiteral("%1\t%2\t%3\t%4\n")
                  .arg(m.value(QStringLiteral("pid")).toInt(), -6)
                  .arg(m.value(QStringLiteral("name")).toString().left(20), -20)
                  .arg(m.value(QStringLiteral("cpuPercent")).toDouble(), 0, 'f',
                       1)
                  .arg(m.value(QStringLiteral("memoryMiB")).toInt());
        }
      }
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintDiskStatsText ||
      command.action == RoControlCli::CommandAction::PrintDiskStatsJson) {
    DiskMonitor diskMonitor;
    diskMonitor.stop();
    diskMonitor.refresh();
    const auto disks = diskMonitor.diskStats();
    if (command.action == RoControlCli::CommandAction::PrintDiskStatsJson) {
      QJsonObject obj;
      QJsonArray arr;
      for (const auto &d : disks) {
        arr.append(QJsonObject::fromVariantMap(d.toMap()));
      }
      obj.insert(QStringLiteral("command"), QStringLiteral("disk"));
      obj.insert(QStringLiteral("count"), disks.size());
      obj.insert(QStringLiteral("disks"), arr);
      obj.insert("metrics", QJsonObject::fromVariantMap(diskMonitor.metrics()));
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      if (disks.isEmpty()) {
        result.stdoutText = QStringLiteral("No mounted block devices found.\n");
      } else {
        result.stdoutText =
            QStringLiteral("DEVICE\t\t\tMOUNT\t\t\tFS\t\tTOTAL\tUSED\tUSE%\n"
                           "───────────────────────────────────────────────────"
                           "───────────────────\n");
        for (const auto &d : disks) {
          const auto m = d.toMap();
          const quint64 total =
              m.value(QStringLiteral("totalBytes")).toULongLong();
          const quint64 used =
              m.value(QStringLiteral("usedBytes")).toULongLong();
          const double usage =
              m.value(QStringLiteral("usagePercent")).toDouble();
          const double totalGiB =
              static_cast<double>(total) / (1024.0 * 1024.0 * 1024.0);
          const double usedGiB =
              static_cast<double>(used) / (1024.0 * 1024.0 * 1024.0);
          result.stdoutText +=
              QStringLiteral("%1\t%2\t%3\t%4\t%5\t%6%\n")
                  .arg(m.value(QStringLiteral("device")).toString().left(15),
                       -15)
                  .arg(
                      m.value(QStringLiteral("mountPoint")).toString().left(15),
                      -15)
                  .arg(m.value(QStringLiteral("fsType")).toString().left(8), -8)
                  .arg(totalGiB, 0, 'f', 1)
                  .arg(usedGiB, 0, 'f', 1)
                  .arg(usage, 0, 'f', 1);
        }
      }
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintNetworkStatsText ||
      command.action == RoControlCli::CommandAction::PrintNetworkStatsJson) {
    NetworkMonitor networkMonitor;
    networkMonitor.stop();
    networkMonitor.refresh();
    const auto ifaces = networkMonitor.interfaces();
    if (command.action == RoControlCli::CommandAction::PrintNetworkStatsJson) {
      QJsonObject obj;
      QJsonArray arr;
      for (const auto &n : ifaces) {
        arr.append(QJsonObject::fromVariantMap(n.toMap()));
      }
      obj.insert(QStringLiteral("command"), QStringLiteral("network"));
      obj.insert(QStringLiteral("count"), ifaces.size());
      obj.insert(QStringLiteral("interfaces"), arr);
      obj.insert("metrics",
                 QJsonObject::fromVariantMap(networkMonitor.metrics()));
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      if (ifaces.isEmpty()) {
        result.stdoutText = QStringLiteral("No network interfaces found.\n");
      } else {
        result.stdoutText =
            QStringLiteral("INTERFACE\t\tRX (MB/s)\tTX (MB/s)\tERRORS\tLINK\n"
                           "───────────────────────────────────────────────\n");
        for (const auto &n : ifaces) {
          const auto m = n.toMap();
          const double rxMbps =
              static_cast<double>(
                  m.value(QStringLiteral("rxBytesPerSec")).toULongLong()) /
              (1024.0 * 1024.0);
          const double txMbps =
              static_cast<double>(
                  m.value(QStringLiteral("txBytesPerSec")).toULongLong()) /
              (1024.0 * 1024.0);
          const quint64 errors =
              m.value(QStringLiteral("rxErrors")).toULongLong() +
              m.value(QStringLiteral("txErrors")).toULongLong();
          result.stdoutText +=
              QStringLiteral("%1\t%2\t%3\t%4\t%5\n")
                  .arg(m.value(QStringLiteral("name")).toString().left(15), -15)
                  .arg(rxMbps, 0, 'f', 2)
                  .arg(txMbps, 0, 'f', 2)
                  .arg(errors)
                  .arg(m.value(QStringLiteral("linkState")).toString());
        }
      }
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::PrintResourcesText ||
      command.action == RoControlCli::CommandAction::PrintResourcesJson) {
    const auto snapshot =
        RoControlCli::collectDiagnostics(applicationName, applicationVersion);
    DiskMonitor diskMonitor;
    diskMonitor.stop();
    NetworkMonitor networkMonitor;
    networkMonitor.stop();
    diskMonitor.refresh();
    networkMonitor.refresh();

    if (command.action == RoControlCli::CommandAction::PrintResourcesJson) {
      QJsonObject obj;
      obj.insert(QStringLiteral("command"), QStringLiteral("resources"));
      obj.insert("metrics", snapshot.resourceMetrics);
      obj.insert(QStringLiteral("cpuUsagePercent"), snapshot.cpuUsagePercent);
      obj.insert(QStringLiteral("cpuTemperatureC"), snapshot.cpuTemperatureC);
      obj.insert(QStringLiteral("ramUsedMiB"), snapshot.ramUsedMiB);
      obj.insert(QStringLiteral("ramTotalMiB"), snapshot.ramTotalMiB);
      obj.insert(QStringLiteral("ramUsagePercent"), snapshot.ramUsagePercent);
      obj.insert(QStringLiteral("diskCount"),
                 static_cast<int>(diskMonitor.diskStats().size()));
      obj.insert(QStringLiteral("networkInterfaceCount"),
                 static_cast<int>(networkMonitor.interfaces().size()));
      obj.insert(QStringLiteral("processCount"), snapshot.processCount);
      result.stdoutText =
          QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    } else {
      result.stdoutText = QStringLiteral("CPU: %1% (%2 C)\n"
                                         "RAM: %3 / %4 MiB (%5%)\n")
                              .arg(snapshot.cpuUsagePercent, 0, 'f', 1)
                              .arg(snapshot.cpuTemperatureC)
                              .arg(snapshot.ramUsedMiB)
                              .arg(snapshot.ramTotalMiB)
                              .arg(snapshot.ramUsagePercent);
      result.stdoutText += QStringLiteral("Disks:\n");
      for (const auto &d : diskMonitor.diskStats()) {
        const auto m = d.toMap();
        result.stdoutText +=
            QStringLiteral("  %1 %2 (%3%)\n")
                .arg(m.value(QStringLiteral("device")).toString())
                .arg(m.value(QStringLiteral("mountPoint")).toString())
                .arg(m.value(QStringLiteral("usagePercent")).toDouble(), 0, 'f',
                     1);
      }
      result.stdoutText += QStringLiteral("Network:\n");
      for (const auto &n : networkMonitor.interfaces()) {
        const auto m = n.toMap();
        result.stdoutText +=
            QStringLiteral("  %1 rx=%2 bytes tx=%3 bytes\n")
                .arg(m.value(QStringLiteral("name")).toString())
                .arg(m.value(QStringLiteral("rxBytes")).toULongLong())
                .arg(m.value(QStringLiteral("txBytes")).toULongLong());
      }
    }
    return result;
  }

  if (command.action == RoControlCli::CommandAction::SetProcessPriority) {
    const int colon = command.payload.indexOf(QLatin1Char(':'));
    if (colon <= 0) {
      result.stderrText = QStringLiteral("Error: Invalid `renice` payload.\n");
      result.exitCode = 2;
      return result;
    }
    bool ok = false;
    const int niceValue = command.payload.left(colon).toInt(&ok);
    if (!ok) {
      result.stderrText = QStringLiteral("Error: Invalid nice value.\n");
      result.exitCode = 2;
      return result;
    }
    const int pid = command.payload.mid(colon + 1).toInt(&ok);
    if (!ok || pid <= 0) {
      result.stderrText = QStringLiteral("Error: Invalid PID.\n");
      result.exitCode = 2;
      return result;
    }
    ProcessMonitor processMonitor;
    if (processMonitor.setProcessPriority(pid, niceValue)) {
      result.stdoutText =
          QStringLiteral("Process %1 reniced to %2.\n").arg(pid).arg(niceValue);
      result.exitCode = 0;
    } else {
      const QString reason = processMonitor.statusMessage();
      result.stderrText =
          reason.isEmpty()
              ? QStringLiteral("Error: Failed to renice process %1.\n").arg(pid)
              : QStringLiteral("Error: %1\n").arg(reason);
      result.exitCode = 1;
    }
    return result;
  }

  QTextStream progressStream(&result.stdoutText);
  auto appendProgress = [&](const QString &message) {
    if (!message.trimmed().isEmpty()) {
      progressStream << message.trimmed() << '\n';
    }
  };

  if (command.action == RoControlCli::CommandAction::InstallProprietaryDriver ||
      command.action == RoControlCli::CommandAction::InstallOpenSourceDriver ||
      command.action == RoControlCli::CommandAction::RemoveDriver ||
      command.action == RoControlCli::CommandAction::DeepCleanDriver) {
    NvidiaInstaller installer;
    QObject::connect(&installer, &NvidiaInstaller::progressMessage, &installer,
                     appendProgress);

    bool finished = false;
    bool success = false;
    QString finalMessage;
    QEventLoop loop;

    QObject::connect(&installer, &NvidiaInstaller::installFinished, &installer,
                     [&](bool ok, const QString &message) {
                       finished = true;
                       success = ok;
                       finalMessage = message;
                       loop.quit();
                     });
    QObject::connect(&installer, &NvidiaInstaller::removeFinished, &installer,
                     [&](bool ok, const QString &message) {
                       finished = true;
                       success = ok;
                       finalMessage = message;
                       loop.quit();
                     });

    if (command.action ==
        RoControlCli::CommandAction::InstallProprietaryDriver) {
      installer.installProprietary(command.acceptLicense);
    } else if (command.action ==
               RoControlCli::CommandAction::InstallOpenSourceDriver) {
      installer.installOpenSource();
    } else if (command.action == RoControlCli::CommandAction::RemoveDriver) {
      installer.remove();
    } else {
      installer.deepClean();
    }

    if (!finished) {
      loop.exec();
    }

    if (!finalMessage.isEmpty()) {
      if (success) {
        appendProgress(finalMessage);
      } else {
        result.stderrText = finalMessage;
      }
    }

    result.exitCode = finished && success ? 0 : 1;
    return result;
  }

  if (command.action == RoControlCli::CommandAction::UpdateDriver) {
    NvidiaUpdater updater;
    QObject::connect(&updater, &NvidiaUpdater::progressMessage, &updater,
                     appendProgress);

    bool finished = false;
    bool success = false;
    QString finalMessage;
    QEventLoop loop;

    QObject::connect(&updater, &NvidiaUpdater::updateFinished, &updater,
                     [&](bool ok, const QString &message) {
                       finished = true;
                       success = ok;
                       finalMessage = message;
                       loop.quit();
                     });

    updater.applyUpdate();

    if (!finished) {
      loop.exec();
    }

    if (!finalMessage.isEmpty()) {
      if (success) {
        appendProgress(finalMessage);
      } else {
        result.stderrText = finalMessage;
      }
    }

    result.exitCode = finished && success ? 0 : 1;
    return result;
  }

  result.exitCode = 2;
  result.stderrText = QStringLiteral("Unsupported CLI command.");
  return result;
}

} // namespace RoControlCli
