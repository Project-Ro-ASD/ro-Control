#include "providercontract.h"

#include "fan/fancontroller.h"
#include "monitor/cpumonitor.h"
#include "monitor/gpumonitor.h"
#include "power/powercontroller.h"

namespace RoControl {

QString providerStatusToString(ProviderStatus status) {
  switch (status) {
  case ProviderStatus::Ready:
    return QStringLiteral("ready");
  case ProviderStatus::Degraded:
    return QStringLiteral("degraded");
  case ProviderStatus::Unavailable:
    return QStringLiteral("unavailable");
  case ProviderStatus::Unsupported:
    return QStringLiteral("unsupported");
  case ProviderStatus::Error:
    return QStringLiteral("error");
  }
  return QStringLiteral("unavailable");
}

QString providerDomainToString(ProviderDomain domain) {
  switch (domain) {
  case ProviderDomain::GpuTelemetry:
    return QStringLiteral("gpu_telemetry");
  case ProviderDomain::CpuTelemetry:
    return QStringLiteral("cpu_telemetry");
  case ProviderDomain::FanControl:
    return QStringLiteral("fan_control");
  case ProviderDomain::PowerControl:
    return QStringLiteral("power_control");
  case ProviderDomain::DriverManagement:
    return QStringLiteral("driver_management");
  case ProviderDomain::SystemPlatform:
    return QStringLiteral("system_platform");
  }
  return QStringLiteral("system_platform");
}

QString capabilityAccessToString(CapabilityAccess access) {
  return access == CapabilityAccess::Mutating ? QStringLiteral("mutating")
                                              : QStringLiteral("read_only");
}

QJsonObject ProviderCapability::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("id"), id);
  obj.insert(QStringLiteral("access"), capabilityAccessToString(access));
  obj.insert(QStringLiteral("supported"), supported);
  if (!unit.isEmpty()) {
    obj.insert(QStringLiteral("unit"), unit);
  }
  if (!supported && !unsupportedReason.isEmpty()) {
    obj.insert(QStringLiteral("unsupportedReason"), unsupportedReason);
  }
  return obj;
}

QList<ProviderCapability> ProviderDescriptor::readOnlyCapabilities() const {
  QList<ProviderCapability> out;
  for (const auto &cap : capabilities) {
    if (cap.access == CapabilityAccess::ReadOnly) {
      out.append(cap);
    }
  }
  return out;
}

QList<ProviderCapability> ProviderDescriptor::mutatingCapabilities() const {
  QList<ProviderCapability> out;
  for (const auto &cap : capabilities) {
    if (cap.access == CapabilityAccess::Mutating) {
      out.append(cap);
    }
  }
  return out;
}

QStringList ProviderDescriptor::supportedCapabilityIds() const {
  QStringList ids;
  for (const auto &cap : capabilities) {
    if (cap.supported) {
      ids.append(cap.id);
    }
  }
  return ids;
}

QStringList ProviderDescriptor::unsupportedCapabilityIds() const {
  QStringList ids;
  for (const auto &cap : capabilities) {
    if (!cap.supported) {
      ids.append(cap.id);
    }
  }
  return ids;
}

bool ProviderDescriptor::supportsCapability(const QString &id) const {
  for (const auto &cap : capabilities) {
    if (cap.id == id) {
      return cap.supported;
    }
  }
  return false;
}

bool ProviderDescriptor::supportsMutatingCapability(const QString &id) const {
  for (const auto &cap : capabilities) {
    if (cap.id == id) {
      return cap.access == CapabilityAccess::Mutating && cap.supported;
    }
  }
  return false;
}

QJsonObject ProviderDescriptor::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("schemaVersion"), schemaVersion);
  obj.insert(QStringLiteral("providerId"), providerId);
  obj.insert(QStringLiteral("domain"), providerDomainToString(domain));
  obj.insert(QStringLiteral("hardwareId"), hardwareId);
  obj.insert(QStringLiteral("vendor"), vendor);
  obj.insert(QStringLiteral("model"), model);
  obj.insert(QStringLiteral("status"), providerStatusToString(status));
  if (!errorMessage.isEmpty()) {
    obj.insert(QStringLiteral("errorMessage"), errorMessage);
  }
  obj.insert(QStringLiteral("measuredAtUtcMs"), measuredAtUtcMs);
  obj.insert(QStringLiteral("measurementValid"), measurementValid);

  QJsonArray readArr;
  QJsonArray writeArr;
  QJsonArray supportedArr;
  QJsonArray unsupportedArr;
  for (const auto &cap : capabilities) {
    if (cap.access == CapabilityAccess::Mutating) {
      writeArr.append(cap.toJson());
    } else {
      readArr.append(cap.toJson());
    }
    if (cap.supported) {
      supportedArr.append(cap.id);
    } else {
      unsupportedArr.append(cap.id);
    }
  }
  obj.insert(QStringLiteral("readCapabilities"), readArr);
  obj.insert(QStringLiteral("mutatingCapabilities"), writeArr);
  obj.insert(QStringLiteral("supportedFeatures"), supportedArr);
  obj.insert(QStringLiteral("unsupportedFeatures"), unsupportedArr);
  return obj;
}

namespace ProviderRegistry {

ProviderDescriptor describeGpuProvider(const GpuMonitor *gpu) {
  ProviderDescriptor desc;
  desc.domain = ProviderDomain::GpuTelemetry;
  desc.measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();

  const auto metrics = gpu ? gpu->metrics() : QVariantMap{};
  if (metrics.contains("providerId")) {
    const auto meta = metrics.value("meta").toMap();
    desc.providerId = metrics.value("providerId").toString();
    desc.hardwareId = metrics.value("hardwareId").toString();
    desc.model = metrics.value("name").toString();
    if (desc.providerId == "nvidia.smi")
      desc.vendor = "NVIDIA";
    desc.measuredAtUtcMs = meta.value("capturedAtUtcMs").toLongLong();
    desc.measurementValid = meta.value("valid").toBool();
    desc.status = desc.measurementValid && metrics.contains("temperatureC")
                      ? ProviderStatus::Ready
                      : ProviderStatus::Degraded;
    if (desc.status != ProviderStatus::Ready)
      desc.errorMessage = gpu->statusMessage();
    struct Metric {
      const char *id;
      const char *key;
      const char *unit;
    };
    constexpr Metric readOnly[] = {
        {"gpu.temperature", "temperatureC", "C"},
        {"gpu.utilization", "utilizationPercent", "%"},
        {"gpu.vram", "vramTotalMiB", "MiB"},
        {"gpu.power_draw", "powerDrawW", "W"},
        {"gpu.power_limit", "powerLimitW", "W"},
        {"gpu.fan_percent", "fanSpeedPercent", "%"},
        {"gpu.fan_rpm", "fanRpm", "RPM"},
        {"gpu.graphics_clock", "graphicsClockMHz", "MHz"},
        {"gpu.memory_clock", "memoryClockMHz", "MHz"}};
    for (const auto &metric : readOnly) {
      const bool supported = metrics.contains(metric.key);
      desc.capabilities.append(
          {QString::fromLatin1(metric.id), CapabilityAccess::ReadOnly,
           supported, QString::fromLatin1(metric.unit),
           supported ? QString{} : QStringLiteral("Metric not reported")});
    }
    return desc;
  }

  const auto gpus = HardwareProbe::queryGpuIdentities();
  const auto *primaryPci = !gpus.isEmpty() ? &gpus.first() : nullptr;
  if (primaryPci) {
    desc.providerId = QStringLiteral("linux.pci");
    desc.hardwareId = primaryPci->hardwareId;
    desc.vendor = primaryPci->vendor;
    desc.model = primaryPci->model;
    desc.status = (primaryPci->vendor == QStringLiteral("NVIDIA"))
                      ? ProviderStatus::Unavailable
                      : ProviderStatus::Unsupported;
    desc.errorMessage =
        gpu && !gpu->statusMessage().isEmpty()
            ? gpu->statusMessage()
            : QStringLiteral("Active vendor telemetry provider unavailable.");
  } else {
    desc.providerId = QStringLiteral("linux.pci");
    desc.hardwareId = QStringLiteral("gpu:none");
    desc.status = ProviderStatus::Unavailable;
    desc.errorMessage = QStringLiteral("No display adapter detected.");
  }

  desc.capabilities = {
      {QStringLiteral("gpu.temperature"), CapabilityAccess::ReadOnly, false,
       QStringLiteral("C"), desc.errorMessage},
      {QStringLiteral("gpu.utilization"), CapabilityAccess::ReadOnly, false,
       QStringLiteral("%"), desc.errorMessage},
      {QStringLiteral("gpu.vram"), CapabilityAccess::ReadOnly, false,
       QStringLiteral("MiB"), desc.errorMessage},
  };
  return desc;
}

ProviderDescriptor describeCpuProvider(const CpuMonitor *cpu) {
  ProviderDescriptor desc;
  desc.providerId = QStringLiteral("linux.procfs");
  desc.domain = ProviderDomain::CpuTelemetry;
  desc.hardwareId = QStringLiteral("cpu:host");
  desc.vendor = QStringLiteral("Linux");
  desc.model = HardwareProbe::queryPlatformInfo().architecture;
  desc.measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();

  const bool avail = cpu && cpu->available();
  const bool tempValid = avail && cpu->temperatureC() > 0;
  desc.measurementValid = avail;
  desc.status = avail ? (tempValid ? ProviderStatus::Ready
                                   : ProviderStatus::Degraded)
                      : ProviderStatus::Unavailable;
  if (cpu && !tempValid && !cpu->statusMessage().isEmpty()) {
    desc.errorMessage = cpu->statusMessage();
  }

  desc.capabilities = {
      {QStringLiteral("cpu.usage"), CapabilityAccess::ReadOnly, avail,
       QStringLiteral("%"),
       avail ? QString() : QStringLiteral("CPU usage monitor inactive")},
      {QStringLiteral("cpu.temperature"), CapabilityAccess::ReadOnly, tempValid,
       QStringLiteral("C"),
       tempValid ? QString()
                 : QStringLiteral("CPU thermal sensor unavailable")},
  };
  return desc;
}

ProviderDescriptor describeFanProvider(const FanController *fan) {
  ProviderDescriptor desc;
  desc.domain = ProviderDomain::FanControl;
  desc.measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();

  if (!fan) {
    desc.providerId = QStringLiteral("linux.hwmon");
    desc.hardwareId = QStringLiteral("fan:none");
    desc.status = ProviderStatus::Unavailable;
    desc.errorMessage = QStringLiteral("Fan controller not initialized.");
    return desc;
  }

  const QString hwType = fan->hardwareType();
  desc.providerId = hwType.contains(QStringLiteral("nvidia"), Qt::CaseInsensitive)
                        ? QStringLiteral("nvidia.fan")
                        : QStringLiteral("linux.hwmon");
  desc.hardwareId = fan->primaryDeviceId().isEmpty() ? QStringLiteral("fan:0")
                                                     : fan->primaryDeviceId();
  desc.vendor = hwType.contains(QStringLiteral("nvidia"), Qt::CaseInsensitive)
                    ? QStringLiteral("NVIDIA")
                    : QStringLiteral("Linux");
  desc.model = hwType.isEmpty() ? QStringLiteral("Generic Fan") : hwType;
  desc.measurementValid = fan->sampleAvailable();

  const bool canRead = fan->supported();
  const bool canWrite = fan->controlSupported();
  if (canWrite) {
    desc.status = ProviderStatus::Ready;
  } else if (canRead) {
    desc.status = ProviderStatus::Degraded;
    desc.errorMessage = fan->statusMessage();
  } else {
    desc.status = ProviderStatus::Unavailable;
    desc.errorMessage = fan->statusMessage();
  }

  const QString writeUnavailableReason =
      canWrite ? QString()
               : (fan->statusMessage().isEmpty()
                      ? QStringLiteral("Fan speed write control unsupported")
                      : fan->statusMessage());

  desc.capabilities = {
      {QStringLiteral("fan.rpm"), CapabilityAccess::ReadOnly, canRead,
       QStringLiteral("RPM"),
       canRead ? QString() : QStringLiteral("No fan telemetry channel found")},
      {QStringLiteral("fan.percent"), CapabilityAccess::ReadOnly, canRead,
       QStringLiteral("%"),
       canRead ? QString() : QStringLiteral("No fan telemetry channel found")},
      {QStringLiteral("fan.mode_write"), CapabilityAccess::Mutating, canWrite,
       {}, writeUnavailableReason},
      {QStringLiteral("fan.speed_write"), CapabilityAccess::Mutating, canWrite,
       QStringLiteral("%"), writeUnavailableReason},
      {QStringLiteral("fan.curve_write"), CapabilityAccess::Mutating, canWrite,
       QStringLiteral("C:%"), writeUnavailableReason},
  };
  return desc;
}

ProviderDescriptor describePowerProvider(const PowerController *power) {
  ProviderDescriptor desc;
  desc.domain = ProviderDomain::PowerControl;
  desc.measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();

  if (!power) {
    desc.providerId = QStringLiteral("nvidia.power");
    desc.hardwareId = QStringLiteral("power:none");
    desc.status = ProviderStatus::Unavailable;
    desc.errorMessage = QStringLiteral("Power controller not initialized.");
    return desc;
  }

  desc.providerId = power->supported() ? QStringLiteral("nvidia.power")
                                       : QStringLiteral("linux.power");
  desc.hardwareId = power->primaryDeviceId().isEmpty()
                        ? QStringLiteral("power:0")
                        : power->primaryDeviceId();
  desc.vendor = power->supported() ? QStringLiteral("NVIDIA")
                                   : QStringLiteral("Linux");
  desc.model = QStringLiteral("GPU Power Management");
  desc.measurementValid = power->supported();

  const bool canRead = power->supported();
  const bool canWriteLimit = power->controlSupported();
  const bool canWriteClocks = power->clockOffsetSupported();
  if (canWriteLimit) {
    desc.status = ProviderStatus::Ready;
  } else if (canRead) {
    desc.status = ProviderStatus::Degraded;
    desc.errorMessage = power->statusMessage();
  } else {
    desc.status = ProviderStatus::Unavailable;
    desc.errorMessage = power->statusMessage();
  }

  desc.capabilities = {
      {QStringLiteral("power.draw"), CapabilityAccess::ReadOnly, canRead,
       QStringLiteral("W"),
       canRead ? QString() : QStringLiteral("Power draw reading unavailable")},
      {QStringLiteral("power.limit_read"), CapabilityAccess::ReadOnly, canRead,
       QStringLiteral("W"),
       canRead ? QString() : QStringLiteral("Power limit reading unavailable")},
      {QStringLiteral("power.limit_write"), CapabilityAccess::Mutating,
       canWriteLimit, QStringLiteral("W"),
       canWriteLimit ? QString()
                     : QStringLiteral("Power limit write control unavailable")},
      {QStringLiteral("power.persistence_write"), CapabilityAccess::Mutating,
       canWriteLimit, {},
       canWriteLimit
           ? QString()
           : QStringLiteral("Persistence mode write control unavailable")},
      {QStringLiteral("power.clock_offsets_write"), CapabilityAccess::Mutating,
       canWriteClocks, QStringLiteral("MHz"),
       canWriteClocks ? QString()
                      : QStringLiteral("Clock offset control unsupported")},
  };
  return desc;
}

QJsonObject buildCapabilitiesSnapshot(const GpuMonitor *gpu,
                                      const CpuMonitor *cpu,
                                      const FanController *fan,
                                      const PowerController *power) {
  QJsonObject root;
  root.insert(QStringLiteral("schemaVersion"), kTelemetrySchemaVersion);
  root.insert(QStringLiteral("scope"),
              telemetryScopeToString(TelemetryScope::General));
  root.insert(QStringLiteral("capturedAtUtcMs"),
              QDateTime::currentMSecsSinceEpoch());
  root.insert(QStringLiteral("platform"),
              HardwareProbe::queryPlatformInfo().toJson());
  root.insert(QStringLiteral("hardware"),
              HardwareProbe::queryCapabilities().toJson());

  QJsonArray gpuArr;
  for (const auto &g : HardwareProbe::queryGpuIdentities()) {
    gpuArr.append(g.toJson());
  }
  root.insert(QStringLiteral("gpus"), gpuArr);

  QJsonArray providersArr;
  providersArr.append(describeGpuProvider(gpu).toJson());
  providersArr.append(describeCpuProvider(cpu).toJson());
  providersArr.append(describeFanProvider(fan).toJson());
  providersArr.append(describePowerProvider(power).toJson());
  root.insert(QStringLiteral("providers"), providersArr);

  return root;
}

} // namespace ProviderRegistry

} // namespace RoControl
