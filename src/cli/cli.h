#pragma once

#include <QJsonArray>
#include <QJsonObject>

#include <QString>
#include <QStringList>

class QJsonObject;

namespace RoControlCli {

enum class CommandAction {
  LaunchGui,
  PrintHelp,
  PrintVersion,
  PrintStatusText,
  PrintStatusJson,
  PrintDiagnosticsText,
  PrintDiagnosticsJson,
  InstallProprietaryDriver,
  InstallOpenSourceDriver,
  RemoveDriver,
  UpdateDriver,
  DeepCleanDriver,
  FanSetMode,
  FanSetSpeed,
  FanReset,
  PrintFanStatusText,
  PrintFanStatusJson,
  PrintPowerStatusText,
  PrintPowerStatusJson,
  PowerSetLimit,
  PowerSetPersistence,
  PowerSetPreset,
  PowerSetClocks,
  PrintProcessesText,
  PrintProcessesJson,
  KillProcess,
  PrintGpusText,
  PrintGpusJson,
  SelectGpu,
  FanSetSmoothing,
  RunDaemon,
  RunSessionBridge,
  PrintProcessListText,
  PrintProcessListJson,
  PrintDiskStatsText,
  PrintDiskStatsJson,
  PrintNetworkStatsText,
  PrintNetworkStatsJson,
  PrintResourcesText,
  PrintResourcesJson,
  SetProcessPriority,
  Services,
  UpdateCandidates,
  UpgradePreview,
  PrintAiStatusText,
  PrintAiStatusJson,
  Invalid,
};

struct ParsedCommand {
  CommandAction action = CommandAction::LaunchGui;
  QString payload;
  bool acceptLicense = false;
  QString serviceAction;
  QString serviceScope;
  bool json = false;
  bool refreshMetadata = false;
};

struct DiagnosticsSnapshot {
  QString applicationName;
  QString applicationVersion;
  QString locale;

  bool gpuFound = false;
  QString gpuName;
  QString driverVersion;
  QString activeDriver;
  bool secureBootEnabled = false;
  QString sessionType;
  QString verificationReport;

  QString currentDriverVersion;
  QString latestDriverVersion;
  bool updateAvailable = false;

  bool cpuAvailable = false;
  double cpuUsagePercent = 0.0;
  int cpuTemperatureC = 0;

  bool gpuMonitorAvailable = false;
  QString gpuMonitorName;
  int gpuTemperatureC = 0;
  int gpuHotspotTemperatureC = 0;
  int gpuMemoryTemperatureC = 0;
  int gpuUtilizationPercent = 0;
  int gpuMemoryUsedMiB = 0;
  int gpuMemoryTotalMiB = 0;
  QJsonArray gpuTelemetryProviders;
  QJsonObject hybridGraphics;
  QJsonObject hardwareCompatibility;
  QJsonObject driverCenter;
  QJsonObject kernelInfo;
  QJsonObject ecosystem;
  QJsonObject aiRuntime;
  int gpuMemoryUsagePercent = 0;
  int gpuFanSpeedPercent = 0;
  int gpuCount = 1;
  int gpuProcessCount = 0;

  bool fanSupported = false;
  bool fanControlSupported = false;
  QString fanCapability;
  QString fanHardwareType;
  QString fanMode;
  int fanTargetSpeedPercent = 0;
  int fanRpm = 0;
  bool fanSafetyOverride = false;
  int fanThermalThresholdC = 85;
  bool fanSmoothingEnabled = true;

  bool ramAvailable = false;
  int ramTotalMiB = 0;
  int ramUsedMiB = 0;
  int ramUsagePercent = 0;

  bool powerSupported = false;
  bool powerControlSupported = false;
  double powerDrawW = 0.0;
  double powerLimitW = 0.0;
  double minPowerLimitW = 0.0;
  double maxPowerLimitW = 0.0;
  double defaultPowerLimitW = 0.0;
  bool persistenceModeEnabled = false;
  QString powerPreset;
  int coreClockOffsetMHz = 0;
  int memoryClockOffsetMHz = 0;

  bool processMonitorAvailable = false;
  int processCount = 0;

  bool diskAvailable = false;
  QStringList diskSummaryLines;

  QJsonObject resourceMetrics;

  bool networkAvailable = false;
  QStringList networkInterfaceLines;
};

ParsedCommand parseArguments(const QStringList &arguments,
                             const QString &applicationName,
                             const QString &applicationVersion,
                             const QString &applicationDescription);

DiagnosticsSnapshot collectDiagnostics(const QString &applicationName,
                                       const QString &applicationVersion);

QString renderStatusText(const DiagnosticsSnapshot &snapshot);
QString renderDiagnosticsText(const DiagnosticsSnapshot &snapshot);
QJsonObject renderDiagnosticsJsonObject(const DiagnosticsSnapshot &snapshot);
QJsonObject renderStatusJsonObject(const DiagnosticsSnapshot &snapshot);
QString renderAiStatusText(const QJsonObject &aiRuntime);

} // namespace RoControlCli
