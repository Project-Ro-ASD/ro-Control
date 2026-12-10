#include "telemetryserializer.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

#include "fan/fancontroller.h"
#include "healthguard.h"
#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/gpumonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/rammonitor.h"
#include "monitor/telemetrycontract.h"
#include "power/powercontroller.h"

namespace RoControl {
namespace TelemetrySerializer {

namespace {

QString toIndentedJson(const QJsonObject &obj) {
  return QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented));
}

} // namespace

QJsonObject buildFullTelemetryObject(const TelemetrySources &sources) {
  QJsonObject root;
  const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
  root.insert(QStringLiteral("timestamp"), nowUtc.toString(Qt::ISODate));
  root.insert(QStringLiteral("schemaVersion"), kTelemetrySchemaVersion);
  root.insert(QStringLiteral("scope"),
              telemetryScopeToString(TelemetryScope::General));
  root.insert(QStringLiteral("capturedAtUtcMs"), nowUtc.toMSecsSinceEpoch());

  QJsonObject cpuObj;
  if (sources.cpu) {
    cpuObj.insert("metrics",
                  QJsonObject::fromVariantMap(sources.cpu->metrics()));
    cpuObj.insert(QStringLiteral("available"), sources.cpu->available());
    cpuObj.insert(QStringLiteral("usagePercent"), sources.cpu->usagePercent());
    cpuObj.insert(QStringLiteral("temperatureC"), sources.cpu->temperatureC());
    cpuObj.insert(QStringLiteral("temperatureValid"),
                  sources.cpu->temperatureC() > 0);
  }

  QJsonObject gpuObj;
  if (sources.gpu) {
    gpuObj.insert("metrics",
                  QJsonObject::fromVariantMap(sources.gpu->metrics()));
    const auto thermal = sources.gpu->thermalSample();
    gpuObj.insert(QStringLiteral("available"), sources.gpu->available());
    gpuObj.insert(QStringLiteral("name"), sources.gpu->gpuName());
    gpuObj.insert(QStringLiteral("hardwareId"), thermal.deviceId);
    gpuObj.insert(QStringLiteral("pciAddress"), thermal.pciAddress);
    gpuObj.insert(QStringLiteral("temperatureC"), sources.gpu->temperatureC());
    gpuObj.insert(QStringLiteral("temperatureValid"), thermal.isValid());
    gpuObj.insert(QStringLiteral("hotspotTemperatureC"),
                  sources.gpu->hotspotTemperatureC());
    gpuObj.insert(QStringLiteral("memoryTemperatureC"),
                  sources.gpu->memoryTemperatureC());
    gpuObj.insert(QStringLiteral("utilizationPercent"),
                  sources.gpu->utilizationPercent());
    gpuObj.insert(QStringLiteral("memoryUsedMiB"),
                  sources.gpu->memoryUsedMiB());
    gpuObj.insert(QStringLiteral("memoryTotalMiB"),
                  sources.gpu->memoryTotalMiB());
    gpuObj.insert(QStringLiteral("memoryUsagePercent"),
                  sources.gpu->memoryUsagePercent());
    gpuObj.insert(QStringLiteral("fanSpeedPercent"),
                  sources.gpu->fanSpeedPercent());
    gpuObj.insert(QStringLiteral("powerDrawW"), sources.gpu->powerDrawW());
    gpuObj.insert(QStringLiteral("powerLimitW"), sources.gpu->powerLimitW());
    gpuObj.insert(QStringLiteral("graphicsClockMHz"),
                  sources.gpu->graphicsClockMHz());
    gpuObj.insert(QStringLiteral("memoryClockMHz"),
                  sources.gpu->memoryClockMHz());
    gpuObj.insert(QStringLiteral("pcieLinkStatus"),
                  sources.gpu->pcieLinkStatus());
    gpuObj.insert(QStringLiteral("processCount"),
                  sources.gpu->gpuProcessCount());
    gpuObj.insert(QStringLiteral("gpuCount"), sources.gpu->gpuCount());
    gpuObj.insert(QStringLiteral("selectedGpuIndex"),
                  sources.gpu->selectedGpuIndex());
  }

  QJsonObject ramObj;
  if (sources.ram) {
    ramObj.insert("metrics",
                  QJsonObject::fromVariantMap(sources.ram->metrics()));
    ramObj.insert(QStringLiteral("available"), sources.ram->available());
    ramObj.insert(QStringLiteral("totalMiB"), sources.ram->totalMiB());
    ramObj.insert(QStringLiteral("usedMiB"), sources.ram->usedMiB());
    ramObj.insert(QStringLiteral("usagePercent"), sources.ram->usagePercent());
    ramObj.insert(QStringLiteral("zramAvailable"),
                  sources.ram->zramAvailable());
    ramObj.insert(QStringLiteral("zramTotalMiB"), sources.ram->zramTotalMiB());
    ramObj.insert(QStringLiteral("zramUsedMiB"), sources.ram->zramUsedMiB());
    ramObj.insert(QStringLiteral("zramPhysicalMiB"),
                  sources.ram->zramPhysicalMiB());
    ramObj.insert(QStringLiteral("zramCompressionRatio"),
                  sources.ram->zramCompressionRatio());
    ramObj.insert(QStringLiteral("zswapEnabled"), sources.ram->zswapEnabled());
  }

  QJsonObject diskObj;
  if (sources.disk) {
    diskObj.insert("metrics",
                   QJsonObject::fromVariantMap(sources.disk->metrics()));
    const auto diskStats = sources.disk->diskStats();
    QJsonArray diskArray;
    for (const auto &stat : diskStats) {
      diskArray.append(QJsonObject::fromVariantMap(stat.toMap()));
    }
    diskObj.insert(QStringLiteral("available"), sources.disk->available());
    diskObj.insert(QStringLiteral("disks"), diskArray);
  }

  QJsonObject netObj;
  if (sources.network) {
    netObj.insert("metrics",
                  QJsonObject::fromVariantMap(sources.network->metrics()));
    const auto netIfaces = sources.network->interfaces();
    QJsonArray netArray;
    for (const auto &stat : netIfaces) {
      netArray.append(QJsonObject::fromVariantMap(stat.toMap()));
    }
    netObj.insert(QStringLiteral("available"), sources.network->available());
    netObj.insert(QStringLiteral("interfaces"), netArray);
  }

  QJsonObject fanObj;
  if (sources.fan) {
    fanObj.insert(QStringLiteral("supported"), sources.fan->supported());
    fanObj.insert(QStringLiteral("controlSupported"),
                  sources.fan->controlSupported());
    fanObj.insert(QStringLiteral("mode"), sources.fan->fanMode());
    fanObj.insert(QStringLiteral("appliedMode"), sources.fan->appliedMode());
    fanObj.insert(QStringLiteral("targetSpeedPercent"),
                  sources.fan->targetFanSpeedPercent());
    fanObj.insert(QStringLiteral("rpm"), sources.fan->currentRpm());
    fanObj.insert(QStringLiteral("safetyOverride"),
                  sources.fan->safetyOverrideActive());
    fanObj.insert(QStringLiteral("smoothingEnabled"),
                  sources.fan->smoothingEnabled());
    fanObj.insert(QStringLiteral("hysteresisTempC"),
                  sources.fan->hysteresisTempC());
  }

  QJsonObject powerObj;
  if (sources.power) {
    powerObj.insert(QStringLiteral("supported"), sources.power->supported());
    powerObj.insert(QStringLiteral("controlSupported"),
                    sources.power->controlSupported());
    powerObj.insert(QStringLiteral("powerDrawW"),
                    sources.power->currentPowerDrawW());
    powerObj.insert(QStringLiteral("powerLimitW"),
                    sources.power->powerLimitW());
    powerObj.insert(QStringLiteral("minLimitW"),
                    sources.power->minPowerLimitW());
    powerObj.insert(QStringLiteral("maxLimitW"),
                    sources.power->maxPowerLimitW());
    powerObj.insert(QStringLiteral("preset"), sources.power->powerPreset());
    powerObj.insert(QStringLiteral("persistenceMode"),
                    sources.power->persistenceModeEnabled());
    powerObj.insert(QStringLiteral("coreClockOffsetMHz"),
                    sources.power->coreClockOffsetMHz());
    powerObj.insert(QStringLiteral("memoryClockOffsetMHz"),
                    sources.power->memoryClockOffsetMHz());
  }

  root.insert(QStringLiteral("cpu"), cpuObj);
  root.insert(QStringLiteral("gpu"), gpuObj);
  root.insert(QStringLiteral("ram"), ramObj);
  root.insert(QStringLiteral("fan"), fanObj);
  root.insert(QStringLiteral("power"), powerObj);
  root.insert(QStringLiteral("disk"), diskObj);
  root.insert(QStringLiteral("network"), netObj);
  if (sources.cpu)
    root.insert("battery",
                QJsonObject::fromVariantMap(sources.cpu->batteryMetrics()));
  return root;
}

QString serializeFullTelemetry(const TelemetrySources &sources) {
  return toIndentedJson(buildFullTelemetryObject(sources));
}

QJsonObject buildThermalStatusObject(const TelemetrySources &sources) {
  QJsonObject root;
  root.insert(QStringLiteral("gpuTemperatureC"),
              sources.gpu ? sources.gpu->temperatureC() : 0);
  root.insert(QStringLiteral("gpuTemperatureValid"),
              sources.gpu && sources.gpu->thermalSample().isValid());
  root.insert(QStringLiteral("fanControlTemperatureValid"),
              sources.fan && sources.fan->gpuTemperatureValid());
  root.insert(QStringLiteral("gpuTemperatureStatus"),
              sources.gpu ? sources.gpu->statusMessage()
                          : QStringLiteral("GPU monitor unavailable."));
  root.insert(QStringLiteral("gpuHotspotTemperatureC"),
              sources.gpu ? sources.gpu->hotspotTemperatureC() : 0);
  root.insert(QStringLiteral("gpuMemoryTemperatureC"),
              sources.gpu ? sources.gpu->memoryTemperatureC() : 0);
  root.insert(QStringLiteral("cpuTemperatureC"),
              sources.cpu ? sources.cpu->temperatureC() : 0);
  root.insert(QStringLiteral("fanRpm"),
              sources.fan ? sources.fan->currentRpm() : 0);
  root.insert(QStringLiteral("fanSpeedPercent"),
              sources.fan ? sources.fan->currentFanSpeedPercent() : 0);
  root.insert(QStringLiteral("alertActive"),
              sources.guard ? sources.guard->alertActive() : false);
  root.insert(QStringLiteral("lastAlertTitle"),
              sources.guard ? sources.guard->lastAlertTitle() : QString{});
  root.insert(QStringLiteral("lastAlertSeverity"),
              sources.guard ? sources.guard->lastAlertSeverity()
                            : QStringLiteral("normal"));
  return root;
}

QString serializeThermalStatus(const TelemetrySources &sources) {
  return toIndentedJson(buildThermalStatusObject(sources));
}

QJsonObject buildGpuHealthObject(const GpuMonitor *gpu) {
  QJsonObject root;
  if (gpu) {
    root.insert(QStringLiteral("gpuName"), gpu->gpuName());
    root.insert(QStringLiteral("temperatureC"), gpu->temperatureC());
    root.insert(QStringLiteral("temperatureValid"),
                gpu->thermalSample().isValid());
    root.insert(QStringLiteral("hotspotTemperatureC"),
                gpu->hotspotTemperatureC());
    root.insert(QStringLiteral("memoryTemperatureC"),
                gpu->memoryTemperatureC());
    root.insert(QStringLiteral("utilizationPercent"),
                gpu->utilizationPercent());
    root.insert(QStringLiteral("powerDrawW"), gpu->powerDrawW());
    root.insert(QStringLiteral("powerLimitW"), gpu->powerLimitW());
    root.insert(QStringLiteral("pcieLinkStatus"), gpu->pcieLinkStatus());
    root.insert(QStringLiteral("processCount"), gpu->gpuProcessCount());
    root.insert(QStringLiteral("gpuCount"), gpu->gpuCount());
  }
  return root;
}

QString serializeGpuHealth(const GpuMonitor *gpu) {
  return toIndentedJson(buildGpuHealthObject(gpu));
}

QJsonObject buildGpuProcessesObject(const GpuMonitor *gpu) {
  QJsonObject root;
  QJsonArray arr;
  if (gpu) {
    const auto procs = gpu->gpuProcesses();
    for (const auto &p : procs) {
      arr.append(QJsonObject::fromVariantMap(p.toMap()));
    }
  }
  root.insert(QStringLiteral("processes"), arr);
  root.insert(QStringLiteral("count"), arr.size());
  return root;
}

QString serializeGpuProcesses(const GpuMonitor *gpu) {
  return toIndentedJson(buildGpuProcessesObject(gpu));
}

QJsonObject buildGpuDevicesObject(const GpuMonitor *gpu) {
  QJsonObject root;
  QJsonArray arr;
  if (gpu) {
    const auto devs = gpu->gpuDevices();
    for (const auto &d : devs) {
      arr.append(QJsonObject::fromVariantMap(d.toMap()));
    }
  }
  root.insert(QStringLiteral("devices"), arr);
  root.insert(QStringLiteral("count"), arr.size());
  root.insert(QStringLiteral("selectedIndex"),
              gpu ? gpu->selectedGpuIndex() : 0);
  return root;
}

QString serializeGpuDevices(const GpuMonitor *gpu) {
  return toIndentedJson(buildGpuDevicesObject(gpu));
}

} // namespace TelemetrySerializer
} // namespace RoControl
