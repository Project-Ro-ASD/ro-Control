#include "providercontract.h"

#include "fan/fancontroller.h"
#include "monitor/cpumonitor.h"
#include "monitor/gpumonitor.h"
#include "power/powercontroller.h"

#include <QSet>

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

  if (domain == ProviderDomain::GpuTelemetry) {
    obj.insert("pciAddress", pciAddress);
    if (!alternativeId.isEmpty())
      obj.insert("alternativeId", alternativeId);
    obj.insert("deviceId", deviceId);
    obj.insert("driver", driver);
    obj.insert("kernelModule", kernelModule);
    obj.insert("gpuClass",
               gpuClass.isEmpty() ? QStringLiteral("unknown") : gpuClass);
    obj.insert("runtimePowerStatus", runtimePowerStatus.isEmpty()
                                         ? QStringLiteral("unknown")
                                         : runtimePowerStatus);
    obj.insert("availabilityState", availabilityState.isEmpty()
                                        ? providerStatusToString(status)
                                        : availabilityState);
    obj.insert("bootVgaKnown", bootVgaKnown);
    if (bootVgaKnown)
      obj.insert("bootVga", bootVga);
    obj.insert("isControlTarget", isControlTarget);
    if (!availableProviders.isEmpty())
      obj.insert("availableProviders",
                 QJsonArray::fromStringList(availableProviders));
    obj.insert("memoryKind", memoryKind);
    obj.insert("memoryScope", memoryScope);
    obj.insert("vendorId", vendorId);
    obj.insert("measurementGeneration",
               static_cast<qint64>(measurementGeneration));
    if (measurementValid)
      obj.insert("metrics", QJsonObject::fromVariantMap(metrics));
  }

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

QString drmGpuProviderId(const HardwareProbe::GpuHardwareIdentity &identity) {
  if (identity.vendorId == "0x1002" && identity.driver == "amdgpu")
    return "amd.amdgpu";
  if (identity.vendorId == "0x8086") {
    if (identity.driver == "i915")
      return "intel.i915";
    if (identity.driver == "xe")
      return "intel.xe";
  }
  return "linux.drm";
}

ProviderDescriptor describeGpuSample(const QVariantMap &metrics) {
  ProviderDescriptor desc;
  desc.domain = ProviderDomain::GpuTelemetry;
  const auto meta = metrics.value("meta").toMap();
  desc.providerId = metrics.value("providerId").toString();
  desc.hardwareId = metrics.value("hardwareId").toString();
  desc.pciAddress = metrics.value("pciAddress").toString();
  desc.alternativeId = metrics.value("alternativeId").toString();
  if (desc.alternativeId.isEmpty()) {
    desc.alternativeId =
        desc.pciAddress.isEmpty() ? desc.hardwareId : desc.pciAddress;
  }
  desc.deviceId = metrics.value("deviceId").toString();
  desc.model = metrics.value("name").toString();
  desc.vendor = metrics.value("vendor").toString();
  desc.gpuClass = metrics.value("gpuClass").toString();
  desc.driver = metrics.value("driver").toString();
  desc.kernelModule = metrics.value("kernelModule").toString();
  desc.memoryKind = metrics.value("memoryKind").toString();
  desc.memoryScope = metrics.value("memoryScope").toString();
  desc.vendorId = metrics.value("vendorId").toString();
  desc.runtimePowerStatus =
      metrics.value("runtimePowerStatus", QStringLiteral("unknown")).toString();
  desc.bootVgaKnown = metrics.value("bootVgaKnown", false).toBool();
  desc.bootVga = metrics.value("bootVga", false).toBool();
  desc.isControlTarget = metrics.value("isControlTarget", false).toBool();
  desc.availableProviders = metrics.value("availableProviders").toStringList();
  if (desc.availableProviders.isEmpty() && !desc.providerId.isEmpty()) {
    desc.availableProviders.append(desc.providerId);
  }
  desc.measuredAtUtcMs = meta.value("capturedAtUtcMs").toLongLong();
  desc.measurementGeneration = meta.value("generation").toULongLong();
  desc.errorMessage = metrics.value("providerError").toString();

  struct Metric {
    const char *id;
    const char *key;
    const char *unit;
    const char *legacyKey = nullptr;
  };
  constexpr Metric readOnly[] = {
      {"gpu.temperature", "temperatureC", "C"},
      {"gpu.hotspot_temperature", "hotspotTemperatureC", "C"},
      {"gpu.memory_temperature", "memoryTemperatureC", "C"},
      {"gpu.temperature_sensors", "temperatureSensors", "C"},
      {"gpu.utilization", "utilizationPercent", "%"},
      {"gpu.graphics_active", "graphicsActivePercent", "%"},
      {"gpu.vram", "vramTotalMiB", "MiB"},
      {"gpu.memory_capacity", "memoryTotalMiB", "MiB", "driverVramTotalMiB"},
      {"gpu.memory_used", "memoryUsedMiB", "MiB", "driverVramUsedMiB"},
      {"gpu.power_draw", "powerDrawW", "W"},
      {"gpu.power_limit", "powerLimitW", "W"},
      {"gpu.fan_percent", "fanSpeedPercent", "%"},
      {"gpu.fan_rpm", "fanRpm", "RPM"},
      {"gpu.graphics_clock", "graphicsClockMHz", "MHz"},
      {"gpu.memory_clock", "memoryClockMHz", "MHz"}};
  for (const auto &metric : readOnly) {
    auto value = metrics.value(metric.key);
    if (!value.isValid() && metric.legacyKey)
      value = metrics.value(metric.legacyKey);
    if (value.isValid())
      desc.metrics.insert(metric.key, value);
    desc.capabilities.append(
        {QString::fromLatin1(metric.id), CapabilityAccess::ReadOnly,
         value.isValid(), QString::fromLatin1(metric.unit),
         value.isValid() ? QString{} : QStringLiteral("Metric not reported")});
  }

  desc.measurementValid =
      meta.value("valid").toBool() && !desc.metrics.isEmpty();
  const bool suspended =
      desc.runtimePowerStatus == QStringLiteral("suspended") ||
      meta.value("status") == QVariant("suspended");
  if (suspended) {
    desc.measurementValid = false;
    desc.status = ProviderStatus::Degraded;
    desc.availabilityState = QStringLiteral("suspended");
  } else if (desc.measurementValid) {
    desc.status = metrics.value("providerStatus") == QVariant("degraded")
                      ? ProviderStatus::Degraded
                      : ProviderStatus::Ready;
    desc.availabilityState = desc.status == ProviderStatus::Ready
                                 ? QStringLiteral("available")
                                 : QStringLiteral("degraded");
  } else if (meta.value("status") == QVariant("stale")) {
    desc.status = ProviderStatus::Degraded;
    desc.availabilityState = QStringLiteral("stale");
  } else if (!desc.errorMessage.isEmpty() && desc.providerId == "nvidia.smi") {
    desc.status = ProviderStatus::Error;
    desc.availabilityState = QStringLiteral("error");
  } else {
    desc.status = ProviderStatus::Unavailable;
    desc.availabilityState = QStringLiteral("unavailable");
  }
  return desc;
}

ProviderDescriptor describeGpuProvider(const GpuMonitor *gpu) {
  const auto metrics = gpu ? gpu->metrics() : QVariantMap{};
  if (metrics.contains("providerId")) {
    const auto id = metrics.value("hardwareId").toString();
    const auto inventory = gpu->monitoringMetrics(id);
    if (inventory.contains("providerId"))
      return describeGpuSample(inventory);
    return describeGpuSample(metrics);
  }
  if (gpu && !gpu->monitoringDevices().isEmpty()) {
    const auto id =
        gpu->monitoringDevices().first().toMap().value("uuid").toString();
    return describeGpuSample(gpu->monitoringMetrics(id));
  }

  ProviderDescriptor desc;
  desc.domain = ProviderDomain::GpuTelemetry;
  const auto gpus = HardwareProbe::queryGpuIdentities();
  const auto *primaryPci = !gpus.isEmpty() ? &gpus.first() : nullptr;
  if (primaryPci) {
    desc.providerId = QStringLiteral("linux.pci");
    desc.hardwareId = primaryPci->hardwareId;
    desc.vendor = primaryPci->vendor;
    desc.model = primaryPci->model;
    desc.pciAddress = primaryPci->pciSlot;
    desc.deviceId = primaryPci->deviceId;
    desc.vendorId = primaryPci->vendorId;
    desc.driver = primaryPci->driver;
    desc.kernelModule = primaryPci->kernelModule;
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

QList<ProviderDescriptor> describeAllGpuProviders(const GpuMonitor *gpu) {
  QList<ProviderDescriptor> out;
  QSet<QString> seenHardwareIds;
  QSet<QString> seenPciSlots;

  if (gpu) {
    for (const auto &entry : gpu->monitoringDevices()) {
      const auto id = entry.toMap().value(QStringLiteral("uuid")).toString();
      if (id.isEmpty() || seenHardwareIds.contains(id)) {
        continue;
      }
      const auto desc = describeGpuSample(gpu->monitoringMetrics(id));
      out.append(desc);
      seenHardwareIds.insert(id);
      if (!desc.pciAddress.isEmpty()) {
        seenPciSlots.insert(desc.pciAddress);
      }
    }
  }

  for (const auto &hw : HardwareProbe::queryAllGpuIdentities()) {
    if (seenHardwareIds.contains(hw.hardwareId) ||
        (!hw.pciSlot.isEmpty() && seenPciSlots.contains(hw.pciSlot))) {
      continue;
    }
    ProviderDescriptor desc;
    desc.domain = ProviderDomain::GpuTelemetry;
    desc.providerId =
        hw.isPci ? QStringLiteral("linux.pci") : drmGpuProviderId(hw);
    desc.hardwareId = hw.hardwareId;
    desc.alternativeId = hw.alternativeId;
    desc.pciAddress = hw.pciSlot;
    desc.vendor = hw.vendor;
    desc.vendorId = hw.vendorId;
    desc.deviceId = hw.deviceId;
    desc.model = hw.model;
    desc.gpuClass = hw.gpuClass;
    desc.driver = hw.driver;
    desc.kernelModule = hw.kernelModule;
    desc.bootVga = hw.bootVga;
    desc.bootVgaKnown = hw.bootVgaKnown;
    desc.runtimePowerStatus = hw.runtimePowerStatus;
    desc.availableProviders = {desc.providerId};
    if (hw.runtimePowerStatus == QStringLiteral("suspended")) {
      desc.status = ProviderStatus::Degraded;
      desc.availabilityState = QStringLiteral("suspended");
      desc.errorMessage =
          QStringLiteral("GPU is runtime-suspended; live telemetry skipped to "
                         "avoid waking device.");
    } else {
      desc.status = (hw.vendor == QStringLiteral("NVIDIA"))
                        ? ProviderStatus::Unavailable
                        : ProviderStatus::Unsupported;
      desc.availabilityState = QStringLiteral("unavailable");
      desc.errorMessage =
          QStringLiteral("Active telemetry provider unavailable.");
    }
    desc.capabilities = {
        {QStringLiteral("gpu.temperature"), CapabilityAccess::ReadOnly, false,
         QStringLiteral("C"), desc.errorMessage},
        {QStringLiteral("gpu.utilization"), CapabilityAccess::ReadOnly, false,
         QStringLiteral("%"), desc.errorMessage},
        {QStringLiteral("gpu.memory_capacity"), CapabilityAccess::ReadOnly,
         false, QStringLiteral("MiB"), desc.errorMessage},
    };
    out.append(desc);
    seenHardwareIds.insert(hw.hardwareId);
    if (!hw.pciSlot.isEmpty()) {
      seenPciSlots.insert(hw.pciSlot);
    }
  }

  return out;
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
  desc.status =
      avail ? (tempValid ? ProviderStatus::Ready : ProviderStatus::Degraded)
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
  desc.providerId =
      hwType.contains(QStringLiteral("nvidia"), Qt::CaseInsensitive)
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
      {QStringLiteral("fan.mode_write"),
       CapabilityAccess::Mutating,
       canWrite,
       {},
       writeUnavailableReason},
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
  desc.vendor =
      power->supported() ? QStringLiteral("NVIDIA") : QStringLiteral("Linux");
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
      {QStringLiteral("power.persistence_write"),
       CapabilityAccess::Mutating,
       canWriteLimit,
       {},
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
  const auto allGpuProviders = describeAllGpuProviders(gpu);
  for (const auto &g : allGpuProviders) {
    QJsonObject entry;
    entry.insert(QStringLiteral("hardwareId"), g.hardwareId);
    entry.insert(QStringLiteral("pciSlot"), g.pciAddress);
    if (!g.alternativeId.isEmpty()) {
      entry.insert(QStringLiteral("alternativeId"), g.alternativeId);
    }
    entry.insert(QStringLiteral("vendor"), g.vendor);
    if (!g.vendorId.isEmpty()) {
      entry.insert(QStringLiteral("vendorId"), g.vendorId);
    }
    if (!g.deviceId.isEmpty()) {
      entry.insert(QStringLiteral("deviceId"), g.deviceId);
    }
    entry.insert(QStringLiteral("model"), g.model);
    entry.insert(QStringLiteral("gpuClass"),
                 g.gpuClass.isEmpty() ? QStringLiteral("unknown") : g.gpuClass);
    entry.insert(QStringLiteral("integrated"),
                 g.gpuClass == QStringLiteral("integrated"));
    entry.insert(QStringLiteral("driver"), g.driver);
    entry.insert(QStringLiteral("kernelModule"), g.kernelModule);
    entry.insert(QStringLiteral("providerId"), g.providerId);
    entry.insert(QStringLiteral("availableProviders"),
                 QJsonArray::fromStringList(g.availableProviders));
    entry.insert(QStringLiteral("providerStatus"),
                 providerStatusToString(g.status));
    entry.insert(QStringLiteral("availabilityState"),
                 g.availabilityState.isEmpty()
                     ? providerStatusToString(g.status)
                     : g.availabilityState);
    entry.insert(QStringLiteral("runtimePowerStatus"),
                 g.runtimePowerStatus.isEmpty() ? QStringLiteral("unknown")
                                                : g.runtimePowerStatus);
    entry.insert(QStringLiteral("measurementValid"), g.measurementValid);
    entry.insert(QStringLiteral("isControlTarget"), g.isControlTarget);
    entry.insert(QStringLiteral("memoryKind"), g.memoryKind);
    if (!g.memoryScope.isEmpty()) {
      entry.insert(QStringLiteral("memoryScope"), g.memoryScope);
    }
    if (g.metrics.contains(QStringLiteral("memoryTotalMiB"))) {
      entry.insert(
          QStringLiteral("memoryTotalMiB"),
          g.metrics.value(QStringLiteral("memoryTotalMiB")).toDouble());
    }
    entry.insert(QStringLiteral("bootVgaKnown"), g.bootVgaKnown);
    if (g.bootVgaKnown) {
      entry.insert(QStringLiteral("bootVga"), g.bootVga);
    }
    gpuArr.append(entry);
  }
  root.insert(QStringLiteral("gpus"), gpuArr);

  QJsonArray providersArr;
  const auto primaryGpu = describeGpuProvider(gpu);
  providersArr.append(primaryGpu.toJson());
  for (const auto &desc : allGpuProviders) {
    if (desc.hardwareId != primaryGpu.hardwareId &&
        (desc.pciAddress.isEmpty() ||
         desc.pciAddress != primaryGpu.pciAddress)) {
      providersArr.append(desc.toJson());
    }
  }
  providersArr.append(describeCpuProvider(cpu).toJson());
  providersArr.append(describeFanProvider(fan).toJson());
  providersArr.append(describePowerProvider(power).toJson());
  root.insert(QStringLiteral("providers"), providersArr);

  return root;
}

} // namespace ProviderRegistry

} // namespace RoControl
