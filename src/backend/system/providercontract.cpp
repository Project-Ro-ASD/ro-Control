#include "providercontract.h"

#include "fan/fancontroller.h"
#include "monitor/cpumonitor.h"
#include "monitor/gpumonitor.h"
#include "oem/oemcenter.h"
#include "power/powercontroller.h"
#include "sessionutil.h"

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
  case ProviderDomain::OemDevice:
    return QStringLiteral("oem_device");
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
  if (!evidence.isEmpty())
    obj.insert(QStringLiteral("evidence"),
               QJsonObject::fromVariantMap(evidence));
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
  if (!drmCard.isEmpty())
    obj.insert(QStringLiteral("drmCard"), drmCard);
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

QJsonObject GraphicsOperatingOption::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("id"), id);
  obj.insert(QStringLiteral("label"), label);
  obj.insert(QStringLiteral("status"), status);
  obj.insert(QStringLiteral("active"), active);
  obj.insert(QStringLiteral("switchable"), switchable);
  if (!reason.isEmpty()) {
    obj.insert(QStringLiteral("reason"), reason);
  }
  return obj;
}

QJsonObject HybridGraphicsInfo::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("topology"), topology);
  obj.insert(QStringLiteral("isHybrid"), isHybrid);
  obj.insert(QStringLiteral("gpuCount"), gpuCount);
  obj.insert(QStringLiteral("integratedCount"), integratedCount);
  obj.insert(QStringLiteral("discreteCount"), discreteCount);
  obj.insert(QStringLiteral("virtualCount"), virtualCount);
  obj.insert(QStringLiteral("sessionType"), sessionType);
  obj.insert(QStringLiteral("sessionNotes"), sessionNotes);
  if (!bootGpuHardwareId.isEmpty()) {
    obj.insert(QStringLiteral("bootGpuHardwareId"), bootGpuHardwareId);
  }
  obj.insert(QStringLiteral("activeRenderGpu"), activeRenderGpu);
  obj.insert(QStringLiteral("muxSwitchState"), muxSwitchState);
  obj.insert(QStringLiteral("renderOffloadStatus"), renderOffloadStatus);
  if (!renderOffloadReason.isEmpty()) {
    obj.insert(QStringLiteral("renderOffloadReason"), renderOffloadReason);
  }
  QJsonArray runtimeArr;
  for (const auto &state : gpuRuntimeStates) {
    runtimeArr.append(QJsonObject::fromVariantMap(state.toMap()));
  }
  obj.insert(QStringLiteral("gpuRuntimeStates"), runtimeArr);
  QJsonArray optArr;
  for (const auto &opt : operatingOptions) {
    optArr.append(opt.toJson());
  }
  obj.insert(QStringLiteral("operatingOptions"), optArr);
  obj.insert(QStringLiteral("knownFacts"),
             QJsonArray::fromStringList(knownFacts));
  obj.insert(QStringLiteral("unknownAspects"),
             QJsonArray::fromStringList(unknownAspects));
  return obj;
}

QJsonObject HardwareCompatibilityItem::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("id"), id);
  obj.insert(QStringLiteral("category"), category);
  obj.insert(QStringLiteral("status"), status);
  obj.insert(QStringLiteral("summary"), summary);
  obj.insert(QStringLiteral("reasons"), QJsonArray::fromStringList(reasons));
  obj.insert(QStringLiteral("evidence"), QJsonArray::fromStringList(evidence));
  obj.insert(QStringLiteral("uncertainties"),
             QJsonArray::fromStringList(uncertainties));
  return obj;
}

QJsonObject HardwareCompatibilityReport::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("schemaVersion"), schemaVersion);
  obj.insert(QStringLiteral("overallStatus"), overallStatus);
  obj.insert(QStringLiteral("summary"), summary);
  QJsonArray checkArr;
  for (const auto &check : checks) {
    checkArr.append(check.toJson());
  }
  obj.insert(QStringLiteral("checks"), checkArr);
  obj.insert(QStringLiteral("missingProviders"),
             QJsonArray::fromStringList(missingProviders));
  obj.insert(QStringLiteral("missingComponents"),
             QJsonArray::fromStringList(missingComponents));
  obj.insert(QStringLiteral("uncertainties"),
             QJsonArray::fromStringList(uncertainties));
  obj.insert(QStringLiteral("platform"), platform);
  obj.insert(QStringLiteral("roKernel"), roKernel);
  obj.insert(QStringLiteral("kernelInfo"), kernelInfo);
  obj.insert(QStringLiteral("runningKernelCompatibility"),
             runningKernelCompatibility);
  obj.insert(QStringLiteral("pendingKernelCompatibility"),
             pendingKernelCompatibility);
  obj.insert(QStringLiteral("kernelDevel"), kernelDevel);
  obj.insert(QStringLiteral("moduleSigning"), moduleSigning);
  obj.insert(QStringLiteral("firmware"), firmware);
  obj.insert(QStringLiteral("secureBootState"), secureBootState);
  obj.insert(QStringLiteral("rebootRequired"), rebootRequired);
  obj.insert(QStringLiteral("rebootReason"), rebootReason);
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
  desc.drmCard = metrics.value("drmCard").toString();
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
  const auto observations = metrics.value("metricEvidence").toMap();
  const auto sampleStatus = meta.value("status").toString();
  for (const auto &metric : readOnly) {
    auto value = metrics.value(metric.key);
    if (!value.isValid() && metric.legacyKey)
      value = metrics.value(metric.legacyKey);
    if (value.isValid())
      desc.metrics.insert(metric.key, value);
    if (meta.isEmpty())
      continue;
    auto evidence = observations.value(metric.key).toMap();
    const bool observed = value.isValid() || !evidence.isEmpty();
    const bool fresh = value.isValid() && meta.value("valid").toBool();
    auto state = evidence.value("measurementState").toString();
    if (sampleStatus == "suspended")
      state = QStringLiteral("unavailable");
    else if (observed && sampleStatus == "stale")
      state = QStringLiteral("stale");
    else if (fresh || state.isEmpty() || state == "valid")
      state = fresh      ? QStringLiteral("valid")
              : observed ? QStringLiteral("unavailable")
                         : QStringLiteral("unknown");
    evidence.insert("measurementState", state);
    if (!evidence.contains("supportState"))
      evidence.insert("supportState", observed ? QStringLiteral("reported")
                                               : QStringLiteral("unknown"));
    if (observed && !evidence.contains("source"))
      evidence.insert("source", desc.providerId);
    if (observed && !desc.hardwareId.isEmpty())
      evidence.insert("hardwareId", desc.hardwareId);
    if (observed && !evidence.contains("capturedAtUtcMs") &&
        desc.measuredAtUtcMs > 0)
      evidence.insert("capturedAtUtcMs", desc.measuredAtUtcMs);
    desc.capabilities.append({QString::fromLatin1(metric.id),
                              CapabilityAccess::ReadOnly,
                              value.isValid(),
                              QString::fromLatin1(metric.unit),
                              {},
                              std::move(evidence)});
  }

  if (!meta.isEmpty())
    desc.capabilities.append(
        {QStringLiteral("gpu.compute_runtime"),
         CapabilityAccess::ReadOnly,
         false,
         {},
         {},
         {{"supportState", "unknown"}, {"measurementState", "unknown"}}});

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
  const auto gpus = HardwareProbe::queryAllGpuIdentities();
  if (!gpus.isEmpty()) {
    const auto &primary = gpus.first();
    desc.providerId =
        primary.isPci ? QStringLiteral("linux.pci") : drmGpuProviderId(primary);
    desc.hardwareId = primary.hardwareId;
    desc.vendor = primary.vendor;
    desc.model = primary.model;
    desc.pciAddress = primary.pciSlot;
    desc.deviceId = primary.deviceId;
    desc.vendorId = primary.vendorId;
    desc.driver = primary.driver;
    desc.kernelModule = primary.kernelModule;
    desc.drmCard = primary.drmCard;
    desc.gpuClass = primary.gpuClass;
    desc.status = ProviderStatus::Unavailable;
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

QList<ProviderDescriptor> captureGpuProviders(const GpuMonitor *gpu) {
  QList<ProviderDescriptor> providers;
  QSet<QString> seen;
  if (gpu) {
    for (const auto &entry : gpu->monitoringDevices()) {
      const auto id = entry.toMap().value(QStringLiteral("uuid")).toString();
      if (id.isEmpty() || seen.contains(id))
        continue;
      providers.append(describeGpuSample(gpu->monitoringMetrics(id)));
      seen.insert(id);
    }
  }
  return providers;
}

static QList<ProviderDescriptor>
completeGpuProviders(QList<ProviderDescriptor> out) {
  QSet<QString> seenHardwareIds;
  QSet<QString> seenPciSlots;
  for (const auto &desc : out) {
    seenHardwareIds.insert(desc.hardwareId);
    if (!desc.pciAddress.isEmpty())
      seenPciSlots.insert(desc.pciAddress);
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
    desc.drmCard = hw.drmCard;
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
      desc.status = ProviderStatus::Unavailable;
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

QList<ProviderDescriptor> describeAllGpuProviders(const GpuMonitor *gpu) {
  return completeGpuProviders(captureGpuProviders(gpu));
}

static HybridGraphicsInfo
analyzeHybridGraphics(const QList<ProviderDescriptor> &gpus) {
  HybridGraphicsInfo info;
  info.gpuCount = static_cast<int>(gpus.size());

  const QString envSession =
      qEnvironmentVariable("XDG_SESSION_TYPE").trimmed().toLower();
  if (envSession == QStringLiteral("wayland") ||
      envSession == QStringLiteral("x11") ||
      envSession == QStringLiteral("tty")) {
    info.sessionType = envSession;
  } else {
    const QString rawSession =
        SessionUtil::detectSessionType().trimmed().toLower();
    if (rawSession == QStringLiteral("wayland") ||
        rawSession == QStringLiteral("x11") ||
        rawSession == QStringLiteral("tty")) {
      info.sessionType = rawSession;
    } else if (!qEnvironmentVariable("WAYLAND_DISPLAY").trimmed().isEmpty()) {
      info.sessionType = QStringLiteral("wayland");
    } else if (!qEnvironmentVariable("DISPLAY").trimmed().isEmpty()) {
      info.sessionType = QStringLiteral("x11");
    } else {
      info.sessionType = QStringLiteral("unknown");
    }
  }

  if (info.sessionType == QStringLiteral("wayland")) {
    info.sessionNotes = QStringLiteral(
        "Wayland session: compositor manages primary scanout; per-application "
        "render offload uses DRI_PRIME or NVIDIA PRIME offload environment "
        "variables.");
  } else if (info.sessionType == QStringLiteral("x11")) {
    info.sessionNotes = QStringLiteral(
        "X11 session: display server manages XRandR/PRIME providers; render "
        "offload depends on active X11 driver configuration.");
  } else {
    info.sessionNotes = QStringLiteral(
        "Display session type is unknown or non-graphical; compositor render "
        "routing cannot be verified.");
  }

  bool hasIntegratedDriver = false;
  bool hasDiscreteDriver = false;
  bool hasNvidiaDiscrete = false;
  bool hasDrmDiscrete = false;
  bool anyRuntimePmAuto = false;
  bool anySuspended = false;

  for (const auto &g : gpus) {
    const QString cls =
        g.gpuClass.isEmpty() ? QStringLiteral("unknown") : g.gpuClass;
    if (cls == QStringLiteral("integrated")) {
      ++info.integratedCount;
      if (!g.driver.isEmpty())
        hasIntegratedDriver = true;
    } else if (cls == QStringLiteral("discrete")) {
      ++info.discreteCount;
      if (!g.driver.isEmpty()) {
        hasDiscreteDriver = true;
        if (g.driver == QStringLiteral("nvidia"))
          hasNvidiaDiscrete = true;
        else
          hasDrmDiscrete = true;
      }
    } else if (cls == QStringLiteral("virtual")) {
      ++info.virtualCount;
    }

    if (g.bootVgaKnown && g.bootVga && info.bootGpuHardwareId.isEmpty()) {
      info.bootGpuHardwareId = g.hardwareId;
    }

    QString activity = QStringLiteral("unknown");
    if (g.runtimePowerStatus == QStringLiteral("suspended")) {
      activity = QStringLiteral("suspended");
      anySuspended = true;
      anyRuntimePmAuto = true;
    } else if (g.runtimePowerStatus == QStringLiteral("active")) {
      if (g.measurementValid) {
        if (g.metrics.contains(QStringLiteral("utilizationPercent"))) {
          activity =
              g.metrics.value(QStringLiteral("utilizationPercent")).toDouble() >
                      0.0
                  ? QStringLiteral("active")
                  : QStringLiteral("idle");
        } else if (g.metrics.contains(
                       QStringLiteral("graphicsActivePercent"))) {
          activity = g.metrics.value(QStringLiteral("graphicsActivePercent"))
                                 .toDouble() > 0.0
                         ? QStringLiteral("active")
                         : QStringLiteral("idle");
        } else {
          activity = QStringLiteral("active");
        }
      } else {
        activity = QStringLiteral("active");
      }
    }

    QVariantMap state;
    state.insert(QStringLiteral("hardwareId"), g.hardwareId);
    state.insert(QStringLiteral("model"), g.model);
    state.insert(QStringLiteral("vendor"), g.vendor);
    state.insert(QStringLiteral("gpuClass"), cls);
    state.insert(QStringLiteral("driver"), g.driver);
    state.insert(QStringLiteral("providerId"), g.providerId);
    state.insert(QStringLiteral("runtimePowerStatus"),
                 g.runtimePowerStatus.isEmpty() ? QStringLiteral("unknown")
                                                : g.runtimePowerStatus);
    state.insert(QStringLiteral("activityState"), activity);
    state.insert(QStringLiteral("bootVgaKnown"), g.bootVgaKnown);
    if (g.bootVgaKnown) {
      state.insert(QStringLiteral("bootVga"), g.bootVga);
    }
    info.gpuRuntimeStates.append(state);
  }

  for (const auto &hw : HardwareProbe::queryAllGpuIdentities()) {
    if (hw.runtimePowerControl == QStringLiteral("auto")) {
      anyRuntimePmAuto = true;
    }
  }

  info.isHybrid = info.integratedCount > 0 && info.discreteCount > 0;
  if (info.gpuCount == 0) {
    info.topology = QStringLiteral("none");
  } else if (info.isHybrid) {
    info.topology = QStringLiteral("hybrid_igpu_dgpu");
  } else if (info.discreteCount > 1) {
    info.topology = QStringLiteral("multi_discrete");
  } else if (info.gpuCount == 1 && info.integratedCount == 1) {
    info.topology = QStringLiteral("single_integrated");
  } else if (info.gpuCount == 1 && info.discreteCount == 1) {
    info.topology = QStringLiteral("single_discrete");
  } else if (info.gpuCount == 1 && info.virtualCount == 1) {
    info.topology = QStringLiteral("single_virtual");
  } else {
    info.topology = QStringLiteral("multi_gpu_other");
  }

  // Never infer active desktop render GPU from boot_vga alone, and never infer
  // a hardware MUX switch from the mere presence of multiple GPUs.
  info.activeRenderGpu = QStringLiteral("unknown");
  info.muxSwitchState = QStringLiteral("unknown");

  if (info.isHybrid) {
    info.knownFacts.append(
        QStringLiteral("Detected hybrid graphics topology (%1 integrated, %2 "
                       "discrete).")
            .arg(info.integratedCount)
            .arg(info.discreteCount));
    if (hasIntegratedDriver && hasDiscreteDriver) {
      info.renderOffloadStatus = QStringLiteral("supported");
      if (hasNvidiaDiscrete) {
        info.renderOffloadReason = QStringLiteral(
            "Both integrated and NVIDIA drivers are bound; PRIME render "
            "offload is available.");
      } else if (hasDrmDiscrete) {
        info.renderOffloadReason = QStringLiteral(
            "Both integrated and discrete DRM drivers are bound; DRI_PRIME "
            "render offload is available.");
      } else {
        info.renderOffloadReason =
            QStringLiteral("Integrated and discrete GPU drivers are bound.");
      }
      info.knownFacts.append(info.renderOffloadReason);
    } else {
      info.renderOffloadStatus = QStringLiteral("limited");
      info.renderOffloadReason = QStringLiteral(
          "One or more GPUs lack an active kernel graphics driver; render "
          "offload cannot be confirmed.");
    }
  } else if (info.gpuCount > 1) {
    info.renderOffloadStatus = hasDiscreteDriver ? QStringLiteral("limited")
                                                 : QStringLiteral("unknown");
    info.renderOffloadReason = QStringLiteral(
        "Multiple GPUs detected without an integrated+discrete hybrid pair.");
  } else {
    info.renderOffloadStatus = QStringLiteral("unsupported");
    info.renderOffloadReason =
        QStringLiteral("Render offload requires multiple GPUs.");
  }

  if (!info.bootGpuHardwareId.isEmpty()) {
    info.knownFacts.append(
        QStringLiteral("Firmware boot VGA device reported as %1 (informational "
                       "only; not assumed to be the active desktop render "
                       "GPU).")
            .arg(info.bootGpuHardwareId));
  }
  info.unknownAspects.append(QStringLiteral(
      "Active desktop compositor render GPU is not verified from boot_vga "
      "alone."));
  info.unknownAspects.append(QStringLiteral(
      "Hardware MUX switch capability cannot be inferred from GPU presence "
      "alone."));

  // Read-only operating options (Görev D: switchable is always false without a
  // verified, user-approved vendor control provider).
  const QString readOnlyNote = QStringLiteral(
      "Read-only detection; mode switching is not enabled without a verified "
      "control provider.");

  info.operatingOptions.append(
      {QStringLiteral("integrated"), QStringLiteral("Integrated GPU"),
       info.integratedCount > 0
           ? (hasIntegratedDriver ? QStringLiteral("supported")
                                  : QStringLiteral("limited"))
           : QStringLiteral("unsupported"),
       info.topology == QStringLiteral("single_integrated"), false,
       info.integratedCount > 0
           ? readOnlyNote
           : QStringLiteral("No integrated GPU detected.")});

  info.operatingOptions.append(
      {QStringLiteral("discrete"), QStringLiteral("Discrete GPU"),
       info.discreteCount > 0 ? (hasDiscreteDriver ? QStringLiteral("supported")
                                                   : QStringLiteral("limited"))
                              : QStringLiteral("unsupported"),
       info.topology == QStringLiteral("single_discrete") ||
           info.topology == QStringLiteral("multi_discrete"),
       false,
       info.discreteCount > 0 ? readOnlyNote
                              : QStringLiteral("No discrete GPU detected.")});

  info.operatingOptions.append(
      {QStringLiteral("hybrid"), QStringLiteral("Hybrid Graphics"),
       info.isHybrid ? (hasIntegratedDriver && hasDiscreteDriver
                            ? QStringLiteral("supported")
                            : QStringLiteral("limited"))
                     : QStringLiteral("unsupported"),
       info.isHybrid && hasIntegratedDriver && hasDiscreteDriver, false,
       info.isHybrid ? readOnlyNote
                     : QStringLiteral(
                           "Requires both an integrated and a discrete GPU.")});

  info.operatingOptions.append(
      {QStringLiteral("render_offload"), QStringLiteral("Render Offload"),
       info.renderOffloadStatus,
       info.isHybrid && info.renderOffloadStatus == QStringLiteral("supported"),
       false, info.renderOffloadReason});

  info.operatingOptions.append(
      {QStringLiteral("runtime_pm"), QStringLiteral("Runtime Power Management"),
       anyRuntimePmAuto ? QStringLiteral("supported")
                        : QStringLiteral("unknown"),
       anySuspended || anyRuntimePmAuto, false,
       anyRuntimePmAuto
           ? QStringLiteral(
                 "Kernel runtime PM is active (control=auto); suspended GPUs "
                 "are not woken for passive monitoring.")
           : QStringLiteral(
                 "Kernel runtime power management state could not be "
                 "confirmed.")});

  return info;
}

HybridGraphicsInfo analyzeHybridGraphics(const GpuMonitor *gpu) {
  return analyzeHybridGraphics(describeAllGpuProviders(gpu));
}

static HardwareCompatibilityReport
evaluateHardwareCompatibility(const QList<ProviderDescriptor> &gpus,
                              const HybridGraphicsInfo &hybrid,
                              bool cpuUnavailable, const FanController *fan,
                              const PowerController *power) {
  HardwareCompatibilityReport report;
  const auto platform = HardwareProbe::queryPlatformInfo();
  const auto kernelProbe = HardwareProbe::queryKernelCompatibilityProbe();
  const auto kernelInfo = HardwareProbe::queryKernelInfo();
  const auto vendorIdentity = HardwareProbe::queryVendorHardwareIdentity();
  report.platform = platform.toJson();
  report.kernelInfo = kernelInfo.toJson();
  report.secureBootState = HardwareProbe::querySecureBootState();

  bool hasNvidiaGpu = false;
  bool hasAmdGpu = false;
  bool hasIntelGpu = false;
  bool usesOutOfTreeNvidia = false;
  bool usesAmdgpu = false;
  bool usesIntelI915 = false;
  bool usesIntelXe = false;
  for (const auto &g : gpus) {
    if (g.vendor == QStringLiteral("NVIDIA") ||
        g.vendorId == QStringLiteral("0x10de")) {
      hasNvidiaGpu = true;
      if (g.driver == QStringLiteral("nvidia") ||
          g.kernelModule == QStringLiteral("nvidia")) {
        usesOutOfTreeNvidia = true;
      }
    } else if (g.vendor == QStringLiteral("AMD") ||
               g.vendorId == QStringLiteral("0x1002")) {
      hasAmdGpu = true;
      if (g.driver == QStringLiteral("amdgpu") ||
          g.kernelModule == QStringLiteral("amdgpu")) {
        usesAmdgpu = true;
      }
    } else if (g.vendor == QStringLiteral("Intel") ||
               g.vendorId == QStringLiteral("0x8086")) {
      hasIntelGpu = true;
      if (g.driver == QStringLiteral("i915") ||
          g.kernelModule == QStringLiteral("i915")) {
        usesIntelI915 = true;
      } else if (g.driver == QStringLiteral("xe") ||
                 g.kernelModule == QStringLiteral("xe")) {
        usesIntelXe = true;
      }
    }
  }

  const bool hasOutOfTreeModules =
      usesOutOfTreeNvidia || !kernelInfo.outOfTreeModules.isEmpty();

  QJsonObject roKernelObj;
  roKernelObj.insert(QStringLiteral("isRoKernel"),
                     kernelInfo.roKernelStatus == QStringLiteral("verified") ||
                         platform.isRoKernel);
  roKernelObj.insert(QStringLiteral("roKernelStatus"),
                     kernelInfo.roKernelStatus);
  roKernelObj.insert(QStringLiteral("roKernelBranch"),
                     kernelInfo.roKernelBranch);
  roKernelObj.insert(QStringLiteral("kernelProvider"),
                     kernelInfo.kernelProvider);
  roKernelObj.insert(QStringLiteral("kernelVendor"), kernelInfo.kernelVendor);
  roKernelObj.insert(QStringLiteral("verificationLevel"),
                     kernelInfo.verificationLevel);
  roKernelObj.insert(QStringLiteral("roKernelSourceRepo"),
                     kernelInfo.roKernelSourceRepo);
  roKernelObj.insert(QStringLiteral("kernelRelease"), platform.kernelRelease);
  roKernelObj.insert(
      QStringLiteral("installedKernelReleases"),
      QJsonArray::fromStringList(kernelProbe.installedKernelReleases));
  roKernelObj.insert(QStringLiteral("latestInstalledKernel"),
                     kernelProbe.latestInstalledKernel);
  roKernelObj.insert(QStringLiteral("newerKernelInstalled"),
                     kernelProbe.newerKernelInstalled);
  report.roKernel = roKernelObj;

  report.kernelDevel = QJsonObject{
      {QStringLiteral("present"), kernelInfo.kernelDevelPresent},
      {QStringLiteral("verified"), kernelInfo.kernelDevelVerified},
      {QStringLiteral("path"), kernelProbe.kernelDevelPath},
      {QStringLiteral("packageName"), kernelInfo.kernelDevelPackage},
      {QStringLiteral("latestInstalledPresent"),
       kernelInfo.latestKernelDevelPresent},
      {QStringLiteral("latestInstalledVerified"),
       kernelInfo.latestKernelDevelVerified},
      {QStringLiteral("requiredForOutOfTree"),
       hasNvidiaGpu || hasOutOfTreeModules},
  };

  // Explicit platform-level uncertainty: no external kernel compatibility DB.
  report.uncertainties.append(QStringLiteral(
      "No kernel compatibility database is bundled; compatibility is assessed "
      "from live system state rather than a definitive hardware matrix."));

  // 1. GPU & driver match
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("gpu_driver_match");
    item.category = QStringLiteral("graphics");
    if (gpus.isEmpty()) {
      item.status = QStringLiteral("unavailable");
      item.summary = QStringLiteral("No GPU adapters detected.");
      item.reasons.append(
          QStringLiteral("Neither PCI nor DRM display adapters were found."));
    } else {
      int boundCount = 0;
      int missingDriverCount = 0;
      int nouveauCount = 0;
      for (const auto &g : gpus) {
        if (g.driver.isEmpty()) {
          ++missingDriverCount;
          item.reasons.append(
              QStringLiteral("%1 (%2) has no bound kernel driver.")
                  .arg(g.model.isEmpty() ? g.hardwareId : g.model,
                       g.hardwareId));
        } else {
          ++boundCount;
          if (g.driver == QStringLiteral("nouveau")) {
            ++nouveauCount;
            item.reasons.append(
                QStringLiteral("%1 is using nouveau; telemetry and control "
                               "capabilities are limited.")
                    .arg(g.model.isEmpty() ? g.hardwareId : g.model));
          }
        }
      }
      if (missingDriverCount == 0 && nouveauCount == 0) {
        item.status = QStringLiteral("supported");
        item.summary =
            QStringLiteral("All %1 detected GPU(s) have active kernel drivers.")
                .arg(boundCount);
      } else if (boundCount > 0) {
        item.status = QStringLiteral("limited");
        item.summary =
            QStringLiteral("Some GPUs have missing or limited kernel drivers.");
      } else {
        item.status = QStringLiteral("unavailable");
        item.summary = QStringLiteral("No GPU has an active kernel driver.");
      }
    }
    report.checks.append(item);
  }

  // 2. Kernel & modules + RO-Kernel metadata
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("kernel_modules");
    item.category = QStringLiteral("kernel");
    if (platform.kernelRelease.isEmpty()) {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral("Kernel release could not be determined.");
      item.uncertainties.append(
          QStringLiteral("uname() kernel release was unavailable."));
    } else {
      item.status = QStringLiteral("supported");
      if (kernelInfo.roKernelStatus == QStringLiteral("verified")) {
        item.summary =
            QStringLiteral("RO-Kernel (%1) verified via RPM (%2).")
                .arg(kernelInfo.roKernelBranch, platform.kernelRelease);
        item.evidence.append(
            QStringLiteral("Kernel provider '%1' verified via RPM metadata.")
                .arg(kernelInfo.kernelProvider));
      } else if (kernelInfo.roKernelStatus ==
                 QStringLiteral("unverified_hint")) {
        item.summary = QStringLiteral("Kernel release (%1) hints RO-Kernel, "
                                      "but RPM origin is unverified.")
                           .arg(platform.kernelRelease);
        item.uncertainties.append(QStringLiteral(
            "Release string alone is not proof of official RO-Kernel origin."));
      } else {
        item.summary =
            QStringLiteral("Linux kernel (%1, provider: %2).")
                .arg(platform.kernelRelease, kernelInfo.kernelProvider);
        item.evidence.append(
            QStringLiteral("Data source: %1 (verification: %2).")
                .arg(kernelInfo.dataSource, kernelInfo.verificationLevel));
      }
      if (usesAmdgpu) {
        item.evidence.append(
            QStringLiteral("In-tree AMDGPU driver active for AMD GPU."));
      }
      if (usesIntelI915) {
        item.evidence.append(
            QStringLiteral("In-tree Intel i915 driver active for Intel GPU."));
      }
      if (usesIntelXe) {
        item.evidence.append(
            QStringLiteral("In-tree Intel Xe driver active for Intel GPU."));
      }
      if (usesOutOfTreeNvidia) {
        item.evidence.append(QStringLiteral(
            "Out-of-tree NVIDIA kernel module active; requires matching "
            "kernel-devel headers for rebuilds."));
      }
      item.uncertainties.append(QStringLiteral(
          "Loaded kernel modules indicate current binding, not a definitive "
          "hardware compatibility guarantee across all features."));
      QSet<QString> checkedModules;
      for (const auto &g : gpus) {
        if (!g.kernelModule.isEmpty() &&
            !checkedModules.contains(g.kernelModule)) {
          checkedModules.insert(g.kernelModule);
          const bool loaded =
              HardwareProbe::isKernelModuleLoaded(g.kernelModule);
          if (!loaded) {
            item.status = QStringLiteral("limited");
            item.reasons.append(
                QStringLiteral("Kernel module '%1' is not listed in "
                               "/proc/modules.")
                    .arg(g.kernelModule));
          }
        }
      }
    }
    report.checks.append(item);
  }

  // 3. Secure Boot
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("secure_boot");
    item.category = QStringLiteral("security");
    if (report.secureBootState == QStringLiteral("disabled")) {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral("Secure Boot is disabled.");
    } else if (report.secureBootState == QStringLiteral("enabled")) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral("Secure Boot is enabled.");
      item.reasons.append(QStringLiteral(
          "Out-of-tree kernel modules (such as akmod-nvidia) require MOK "
          "signing when Secure Boot is enabled."));
    } else {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral("Secure Boot state could not be read.");
    }
    report.checks.append(item);
  }

  // 4. Platform (distro & arch)
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("platform");
    item.category = QStringLiteral("platform");
    if (platform.distroId.isEmpty() && platform.architecture.isEmpty()) {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral("Platform metadata unavailable.");
    } else {
      const bool fedora = platform.distroId.compare(QStringLiteral("fedora"),
                                                    Qt::CaseInsensitive) == 0;
      item.status =
          fedora ? QStringLiteral("supported") : QStringLiteral("limited");
      item.summary = QStringLiteral("%1 (%2)").arg(
          platform.osPrettyName.isEmpty() ? platform.distroId
                                          : platform.osPrettyName,
          platform.architecture);
      if (!fedora) {
        item.reasons.append(QStringLiteral(
            "Primary target distribution is Fedora; non-Fedora systems use "
            "generic Linux providers where available."));
      }
    }
    report.checks.append(item);
  }

  // 5. Telemetry providers
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("telemetry_providers");
    item.category = QStringLiteral("telemetry");
    int readyCount = 0;
    int suspendedCount = 0;
    int degradedOrUnavailable = 0;
    for (const auto &g : gpus) {
      if (g.availabilityState == QStringLiteral("suspended")) {
        ++suspendedCount;
      } else if (g.status == ProviderStatus::Ready) {
        ++readyCount;
      } else {
        ++degradedOrUnavailable;
        const QString label = QStringLiteral("%1 (%2)").arg(
            g.providerId.isEmpty() ? QStringLiteral("unknown") : g.providerId,
            g.hardwareId);
        report.missingProviders.append(label);
        if (!g.errorMessage.isEmpty()) {
          item.reasons.append(
              QStringLiteral("%1: %2").arg(label, g.errorMessage));
        }
      }
    }
    if (gpus.isEmpty()) {
      item.status = QStringLiteral("unavailable");
      item.summary = QStringLiteral("No GPU telemetry providers active.");
    } else if (degradedOrUnavailable == 0) {
      item.status = QStringLiteral("supported");
      item.summary =
          suspendedCount > 0
              ? QStringLiteral(
                    "%1 active, %2 runtime-suspended GPU provider(s).")
                    .arg(readyCount)
                    .arg(suspendedCount)
              : QStringLiteral("All %1 GPU telemetry provider(s) ready.")
                    .arg(readyCount);
    } else if (readyCount > 0 || suspendedCount > 0) {
      item.status = QStringLiteral("limited");
      item.summary =
          QStringLiteral(
              "Partial GPU telemetry coverage (%1 ready, %2 suspended, %3 "
              "degraded/unavailable).")
              .arg(readyCount)
              .arg(suspendedCount)
              .arg(degradedOrUnavailable);
    } else {
      item.status = QStringLiteral("unavailable");
      item.summary = QStringLiteral("GPU telemetry providers are unavailable.");
    }
    if (cpuUnavailable) {
      report.missingProviders.append(QStringLiteral("linux.procfs (cpu:host)"));
      item.reasons.append(QStringLiteral("CPU telemetry monitor is inactive."));
    }
    report.checks.append(item);
  }

  // 6. Control capabilities (fan & power)
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("control_capabilities");
    item.category = QStringLiteral("control");
    const auto fanDesc = describeFanProvider(fan);
    const auto pwrDesc = describePowerProvider(power);
    const bool fanWrite =
        fanDesc.supportsMutatingCapability(QStringLiteral("fan.speed_write"));
    const bool pwrWrite =
        pwrDesc.supportsMutatingCapability(QStringLiteral("power.limit_write"));
    if (fanWrite && pwrWrite) {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral("Fan and power controls are supported.");
    } else if (fanWrite || pwrWrite ||
               fanDesc.status != ProviderStatus::Unavailable ||
               pwrDesc.status != ProviderStatus::Unavailable) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral(
          "Hardware control is read-only or partially supported.");
      if (!fanWrite) {
        item.reasons.append(
            QStringLiteral("Fan speed write control is unavailable."));
      }
      if (!pwrWrite) {
        item.reasons.append(
            QStringLiteral("GPU power limit write control is unavailable."));
      }
    } else {
      item.status = QStringLiteral("unavailable");
      item.summary =
          QStringLiteral("Fan and power write controls are unavailable.");
      item.reasons.append(
          QStringLiteral("Non-NVIDIA fan, voltage, and overclock controls are "
                         "not supported."));
    }
    report.checks.append(item);
  }

  // 7. Hybrid graphics
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("hybrid_graphics");
    item.category = QStringLiteral("graphics");
    if (hybrid.isHybrid) {
      item.status = hybrid.renderOffloadStatus == QStringLiteral("supported")
                        ? QStringLiteral("supported")
                        : QStringLiteral("limited");
      item.summary = QStringLiteral("Hybrid graphics detected (%1 session).")
                         .arg(hybrid.sessionType);
      item.reasons.append(hybrid.renderOffloadReason);
      item.reasons.append(QStringLiteral(
          "Graphics mode switching is read-only; MUX switching is not "
          "performed."));
    } else if (hybrid.gpuCount > 0) {
      item.status = QStringLiteral("supported");
      item.summary =
          QStringLiteral("Non-hybrid GPU topology (%1).").arg(hybrid.topology);
    } else {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral("Graphics topology could not be verified.");
    }
    report.checks.append(item);
  }

  // 8. Kernel-devel & out-of-tree module build readiness
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("kernel_devel");
    item.category = QStringLiteral("kernel");
    const bool required = hasNvidiaGpu || usesOutOfTreeNvidia;
    if (!kernelProbe.kernelDevelVerified) {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral(
          "Kernel headers (kernel-devel) availability could not be verified.");
      item.uncertainties.append(QStringLiteral(
          "Running kernel release or /lib/modules path was unavailable."));
    } else if (kernelProbe.kernelDevelPresent) {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral(
          "Matching kernel-devel headers are present for the running kernel.");
      item.evidence.append(QStringLiteral("Headers path exists: %1")
                               .arg(kernelProbe.kernelDevelPath));
    } else if (required) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral("Matching kernel-devel headers are missing "
                                    "for out-of-tree NVIDIA modules.");
      item.reasons.append(QStringLiteral("akmod-nvidia requires matching "
                                         "kernel-devel headers (%1) to build "
                                         "kernel modules after kernel updates.")
                              .arg(kernelProbe.runningKernel));
      report.missingComponents.append(QStringLiteral("kernel-devel"));
    } else {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral(
          "In-tree GPU drivers do not require kernel-devel headers.");
      item.evidence.append(
          QStringLiteral("No out-of-tree GPU kernel driver detected; "
                         "kernel-devel is optional."));
    }
    report.checks.append(item);
  }

  // 9. Kernel module signing verification (best-effort, never fabricated)
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("module_signing");
    item.category = QStringLiteral("security");
    QJsonArray modulesArr;
    QSet<QString> inspected;
    int signedCount = 0;
    int unsignedCount = 0;
    int unverifiedCount = 0;

    for (const auto &g : gpus) {
      const QString mod = !g.kernelModule.isEmpty() ? g.kernelModule : g.driver;
      if (mod.isEmpty() || inspected.contains(mod)) {
        continue;
      }
      inspected.insert(mod);
      const auto sig = HardwareProbe::queryModuleSigningInfo(mod);
      modulesArr.append(sig.toJson());
      if (sig.status == QStringLiteral("signed")) {
        ++signedCount;
        item.evidence.append(
            QStringLiteral("Module '%1' signed by: %2")
                .arg(mod, sig.signer.isEmpty() ? sig.sigId : sig.signer));
      } else if (sig.status == QStringLiteral("unsigned")) {
        ++unsignedCount;
        item.reasons.append(
            QStringLiteral("Module '%1' has no signature metadata.").arg(mod));
      } else {
        ++unverifiedCount;
        item.uncertainties.append(sig.reason);
      }
    }

    report.moduleSigning = QJsonObject{
        {QStringLiteral("modules"), modulesArr},
        {QStringLiteral("signedCount"), signedCount},
        {QStringLiteral("unsignedCount"), unsignedCount},
        {QStringLiteral("unverifiedCount"), unverifiedCount},
    };

    if (inspected.isEmpty()) {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral("No GPU kernel modules to verify signing.");
      item.uncertainties.append(
          QStringLiteral("No active GPU kernel module was identified."));
    } else if (unsignedCount > 0 &&
               report.secureBootState == QStringLiteral("enabled")) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral(
          "Unsigned GPU module(s) detected while Secure Boot is enabled.");
      item.reasons.append(QStringLiteral(
          "Secure Boot requires MOK or distribution-signed kernel modules."));
    } else if (unsignedCount > 0 &&
               report.secureBootState != QStringLiteral("disabled")) {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral(
          "Unsigned GPU module(s) detected. Secure Boot enforcement could not "
          "be verified.");
      item.uncertainties.append(
          QStringLiteral("Module loading depends on the Secure Boot state and "
                         "signing policy."));
    } else if (unverifiedCount > 0) {
      item.status = QStringLiteral("unknown");
      item.summary =
          QStringLiteral("Kernel module signing status could not be verified.");
      report.uncertainties.append(QStringLiteral(
          "GPU kernel module signing could not be verified on this host."));
    } else if (unsignedCount > 0) {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral("%1 signed, %2 unsigned GPU kernel "
                                    "module(s) (Secure Boot not blocking).")
                         .arg(signedCount)
                         .arg(unsignedCount);
    } else {
      item.status = QStringLiteral("supported");
      item.summary =
          QStringLiteral("Verified signed GPU kernel module(s) (%1).")
              .arg(signedCount);
    }
    report.checks.append(item);
  }

  // 10. Firmware & graphics stack presence (read-only; never initiates updates)
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("firmware_components");
    item.category = QStringLiteral("firmware");
    QStringList presentPkgs;
    QStringList missingPkgs;
    const bool hasGenericFw =
        kernelProbe.firmwarePackages.contains(QStringLiteral("linux-firmware"));
    if (hasGenericFw) {
      presentPkgs.append(QStringLiteral("linux-firmware"));
    }
    if (hasAmdGpu) {
      if (kernelProbe.firmwarePackages.contains(
              QStringLiteral("amd-gpu-firmware"))) {
        presentPkgs.append(QStringLiteral("amd-gpu-firmware"));
      } else if (!hasGenericFw && kernelProbe.rpmAvailable) {
        missingPkgs.append(QStringLiteral("amd-gpu-firmware"));
      }
    }
    if (hasIntelGpu) {
      if (kernelProbe.firmwarePackages.contains(
              QStringLiteral("intel-gpu-firmware"))) {
        presentPkgs.append(QStringLiteral("intel-gpu-firmware"));
      } else if (!hasGenericFw && kernelProbe.rpmAvailable) {
        missingPkgs.append(QStringLiteral("intel-gpu-firmware"));
      }
    }

    report.firmware = QJsonObject{
        {QStringLiteral("firmwareDirPresent"), kernelProbe.firmwareDirPresent},
        {QStringLiteral("installedPackages"),
         QJsonArray::fromStringList(presentPkgs)},
        {QStringLiteral("missingPackages"),
         QJsonArray::fromStringList(missingPkgs)},
        {QStringLiteral("autoUpdateSupported"), false},
    };

    if (!kernelProbe.firmwareDirPresent) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral(
          "System firmware directory (/lib/firmware) not found.");
      item.reasons.append(
          QStringLiteral("GPU microcode and display firmware loading may fail "
                         "without /lib/firmware."));
    } else if (!missingPkgs.isEmpty()) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral("Missing GPU firmware package(s): %1.")
                         .arg(missingPkgs.join(QStringLiteral(", ")));
      for (const QString &pkg : missingPkgs) {
        report.missingComponents.append(pkg);
        item.reasons.append(
            QStringLiteral("Package '%1' is not installed.").arg(pkg));
      }
    } else if (!kernelProbe.rpmAvailable) {
      item.status = QStringLiteral("unknown");
      item.summary =
          QStringLiteral("Firmware directory exists, but RPM firmware package "
                         "state could not be verified.");
      item.evidence.append(
          QStringLiteral("/lib/firmware directory is present."));
      item.uncertainties.append(QStringLiteral(
          "rpm is unavailable; firmware package versions are unverified."));
    } else {
      item.status = QStringLiteral("supported");
      item.summary =
          QStringLiteral("GPU firmware packages and directory are present.");
      for (const QString &pkg : presentPkgs) {
        item.evidence.append(
            QStringLiteral("Installed firmware package: %1 (%2)")
                .arg(pkg, kernelProbe.firmwarePackages.value(pkg)));
      }
    }
    report.checks.append(item);
  }

  // 11. Post-kernel-update driver compatibility & reboot requirement
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("post_kernel_update");
    item.category = QStringLiteral("kernel");
    if (kernelProbe.newerKernelInstalled) {
      item.status = QStringLiteral("limited");
      item.summary = QStringLiteral("A newer kernel (%1) is installed; reboot "
                                    "required for full driver alignment.")
                         .arg(kernelProbe.latestInstalledKernel);
      item.reasons.append(
          QStringLiteral("Running kernel is %1 while %2 is installed.")
              .arg(kernelProbe.runningKernel,
                   kernelProbe.latestInstalledKernel));
      item.evidence.append(
          QStringLiteral("RPM kernel-core reports newer release %1.")
              .arg(kernelProbe.latestInstalledKernel));
      report.rebootRequired = true;
      report.rebootReason =
          QStringLiteral(
              "System is running kernel %1, but newer kernel %2 is installed.")
              .arg(kernelProbe.runningKernel,
                   kernelProbe.latestInstalledKernel);
    } else if (kernelProbe.installedKernelReleases.isEmpty()) {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral("Installed kernel packages could not be "
                                    "compared against the running kernel.");
      item.uncertainties.append(
          QStringLiteral("Post-kernel-update alignment could not be verified "
                         "without kernel-core RPM metadata."));
    } else {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral("Running kernel (%1) matches the latest "
                                    "installed kernel package.")
                         .arg(kernelProbe.runningKernel);
      item.evidence.append(
          QStringLiteral(
              "Running kernel matches latest installed kernel-core (%1).")
              .arg(kernelProbe.latestInstalledKernel));
    }
    report.checks.append(item);
  }

  // 12. OEM platform drivers & out-of-tree modules
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("oem_platform_drivers");
    item.category = QStringLiteral("oem");
    QStringList detectedOemMods;
    for (const QString &mod : kernelInfo.loadedModules) {
      if (mod.startsWith(QStringLiteral("asus_")) ||
          mod.startsWith(QStringLiteral("ideapad")) ||
          mod.startsWith(QStringLiteral("thinkpad")) ||
          mod.startsWith(QStringLiteral("legion_")) ||
          mod.startsWith(QStringLiteral("msi_")) ||
          mod.startsWith(QStringLiteral("dell_")) ||
          mod.startsWith(QStringLiteral("hp_")) ||
          mod.startsWith(QStringLiteral("acer_")) ||
          mod.startsWith(QStringLiteral("cros_ec")) ||
          mod == QStringLiteral("framework_laptop")) {
        detectedOemMods.append(mod);
      }
    }
    if (vendorIdentity.isVirtualMachine) {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral(
          "Virtual machine detected; physical OEM platform drivers are not "
          "required.");
      item.evidence.append(QStringLiteral("Virtualization: %1")
                               .arg(vendorIdentity.virtualizationType));
    } else if (!detectedOemMods.isEmpty()) {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral("OEM platform kernel module(s) loaded: %1.")
                         .arg(detectedOemMods.join(QStringLiteral(", ")));
      item.evidence.append(QStringLiteral("Detected vendor: %1 (source: %2).")
                               .arg(vendorIdentity.canonicalVendorName,
                                    vendorIdentity.detectionSource));
      item.uncertainties.append(QStringLiteral(
          "Loaded OEM kernel modules do not guarantee every model-specific "
          "EC or WMI control is supported."));
    } else if (vendorIdentity.vendorRecognized) {
      item.status = QStringLiteral("limited");
      item.summary =
          QStringLiteral("No OEM platform kernel module detected for %1.")
              .arg(vendorIdentity.canonicalVendorName);
      item.reasons.append(QStringLiteral(
          "Vendor-specific thermal, charge-limit, or WMI controls may be "
          "unavailable without a matching platform driver."));
      item.uncertainties.append(QStringLiteral(
          "Some OEM systems expose standard ACPI/hwmon interfaces without a "
          "dedicated vendor module."));
    } else {
      item.status = QStringLiteral("unknown");
      item.summary = QStringLiteral(
          "Generic or unrecognized system vendor; OEM platform module "
          "requirements are unknown.");
      item.uncertainties.append(QStringLiteral(
          "No recognized physical OEM vendor matched DMI metadata."));
    }
    report.checks.append(item);
  }

  // 13. Out-of-tree kernel modules
  {
    HardwareCompatibilityItem item;
    item.id = QStringLiteral("out_of_tree_modules");
    item.category = QStringLiteral("kernel");
    if (!kernelInfo.outOfTreeModules.isEmpty()) {
      const bool missingDevel =
          kernelInfo.kernelDevelVerified && !kernelInfo.kernelDevelPresent;
      const bool sbBlocking =
          report.secureBootState == QStringLiteral("enabled") &&
          (kernelInfo.moduleSigningSummary == QStringLiteral("unsigned") ||
           kernelInfo.moduleSigningSummary == QStringLiteral("mixed"));
      item.status =
          (missingDevel || sbBlocking || kernelInfo.newerKernelInstalled)
              ? QStringLiteral("limited")
              : QStringLiteral("supported");
      item.summary =
          QStringLiteral("Out-of-tree module(s) active: %1.")
              .arg(kernelInfo.outOfTreeModules.join(QStringLiteral(", ")));
      item.evidence.append(
          QStringLiteral("Detected via /proc/modules (%1 module(s)).")
              .arg(kernelInfo.outOfTreeModules.size()));
      if (missingDevel) {
        item.reasons.append(QStringLiteral(
            "Matching kernel-devel headers are missing for out-of-tree module "
            "rebuilds."));
      }
      if (sbBlocking) {
        item.reasons.append(QStringLiteral(
            "Secure Boot is enabled while unsigned out-of-tree module(s) were "
            "detected."));
      }
      if (kernelInfo.newerKernelInstalled) {
        item.reasons.append(
            QStringLiteral(
                "A newer kernel (%1) is installed; out-of-tree modules must be "
                "rebuilt (akmods/dkms) for that kernel before rebooting.")
                .arg(kernelInfo.latestInstalledKernel));
      }
      item.uncertainties.append(QStringLiteral(
          "Out-of-tree module compatibility with future kernel updates cannot "
          "be guaranteed without live build verification."));
    } else {
      item.status = QStringLiteral("supported");
      item.summary = QStringLiteral(
          "No out-of-tree kernel modules detected in /proc/modules.");
      item.evidence.append(
          QStringLiteral("In-tree kernel modules reduce breakage risk across "
                         "kernel updates."));
    }
    report.checks.append(item);
  }

  // Running kernel vs installed-but-not-yet-running kernel compatibility split
  {
    QString runningStatus = QStringLiteral("supported");
    QStringList runningReasons;
    if (kernelInfo.runningKernel.isEmpty()) {
      runningStatus = QStringLiteral("unknown");
      runningReasons.append(
          QStringLiteral("Running kernel release could not be determined."));
    } else {
      if ((hasNvidiaGpu || hasOutOfTreeModules) &&
          kernelInfo.kernelDevelVerified && !kernelInfo.kernelDevelPresent) {
        runningStatus = QStringLiteral("limited");
        runningReasons.append(
            QStringLiteral("Matching kernel-devel headers are missing for the "
                           "running kernel."));
      }
      if (report.secureBootState == QStringLiteral("enabled") &&
          (kernelInfo.moduleSigningSummary == QStringLiteral("unsigned") ||
           kernelInfo.moduleSigningSummary == QStringLiteral("mixed"))) {
        runningStatus = QStringLiteral("limited");
        runningReasons.append(QStringLiteral(
            "Secure Boot is enabled with unsigned kernel module(s)."));
      }
    }
    report.runningKernelCompatibility = QJsonObject{
        {QStringLiteral("kernelRelease"), kernelInfo.runningKernel},
        {QStringLiteral("kernelProvider"), kernelInfo.kernelProvider},
        {QStringLiteral("roKernelStatus"), kernelInfo.roKernelStatus},
        {QStringLiteral("status"), runningStatus},
        {QStringLiteral("kernelDevelPresent"), kernelInfo.kernelDevelPresent},
        {QStringLiteral("kernelDevelVerified"), kernelInfo.kernelDevelVerified},
        {QStringLiteral("outOfTreeModules"),
         QJsonArray::fromStringList(kernelInfo.outOfTreeModules)},
        {QStringLiteral("reasons"), QJsonArray::fromStringList(runningReasons)},
    };

    QJsonObject pendingObj;
    pendingObj.insert(QStringLiteral("present"),
                      kernelInfo.newerKernelInstalled);
    pendingObj.insert(QStringLiteral("kernelRelease"),
                      kernelInfo.newerKernelInstalled
                          ? kernelInfo.latestInstalledKernel
                          : QString());
    if (kernelInfo.newerKernelInstalled) {
      QString pendingStatus = QStringLiteral("limited");
      QStringList pendingReasons;
      QStringList pendingUncertainties;
      pendingReasons.append(QStringLiteral("Kernel %1 is installed but not yet "
                                           "running; reboot is required to "
                                           "activate it.")
                                .arg(kernelInfo.latestInstalledKernel));
      if (hasNvidiaGpu || hasOutOfTreeModules) {
        if (kernelInfo.latestKernelDevelVerified &&
            !kernelInfo.latestKernelDevelPresent) {
          pendingReasons.append(
              QStringLiteral(
                  "Matching kernel-devel headers for the pending kernel (%1) "
                  "were "
                  "not found; out-of-tree modules may fail to build.")
                  .arg(kernelInfo.latestInstalledKernel));
        } else if (!kernelInfo.latestKernelDevelVerified) {
          pendingUncertainties.append(QStringLiteral(
              "Could not verify whether kernel-devel headers exist for the "
              "pending kernel."));
        }
      }
      pendingUncertainties.append(QStringLiteral(
          "Runtime GPU/OEM module behavior on the pending kernel cannot be "
          "verified until the system boots into it."));
      pendingObj.insert(QStringLiteral("status"), pendingStatus);
      pendingObj.insert(QStringLiteral("kernelDevelPresent"),
                        kernelInfo.latestKernelDevelPresent);
      pendingObj.insert(QStringLiteral("kernelDevelVerified"),
                        kernelInfo.latestKernelDevelVerified);
      pendingObj.insert(QStringLiteral("reasons"),
                        QJsonArray::fromStringList(pendingReasons));
      pendingObj.insert(QStringLiteral("uncertainties"),
                        QJsonArray::fromStringList(pendingUncertainties));
    } else {
      pendingObj.insert(QStringLiteral("status"),
                        QStringLiteral("not_applicable"));
    }
    report.pendingKernelCompatibility = pendingObj;
  }

  // Overall status without a misleading percentage
  bool anyUnavailable = false;
  bool anyLimited = false;
  bool anySupported = false;
  for (const auto &c : report.checks) {
    if (c.status == QStringLiteral("unavailable"))
      anyUnavailable = true;
    else if (c.status == QStringLiteral("limited"))
      anyLimited = true;
    else if (c.status == QStringLiteral("supported"))
      anySupported = true;
  }
  if (!anySupported && anyUnavailable) {
    report.overallStatus = QStringLiteral("unavailable");
    report.summary =
        QStringLiteral("Hardware telemetry and controls are unavailable.");
  } else if (anyUnavailable || anyLimited) {
    report.overallStatus = QStringLiteral("limited");
    report.summary = QStringLiteral(
        "Hardware is supported with partial or read-only capabilities.");
  } else if (anySupported) {
    report.overallStatus = QStringLiteral("supported");
    report.summary =
        QStringLiteral("Detected hardware and providers are supported.");
  } else {
    report.overallStatus = QStringLiteral("unknown");
    report.summary =
        QStringLiteral("Hardware compatibility could not be determined.");
  }

  return report;
}

HardwareCompatibilityReport
evaluateHardwareCompatibility(const GpuMonitor *gpu, const CpuMonitor *cpu,
                              const FanController *fan,
                              const PowerController *power) {
  const auto providers = describeAllGpuProviders(gpu);
  return evaluateHardwareCompatibility(providers,
                                       analyzeHybridGraphics(providers),
                                       cpu && !cpu->available(), fan, power);
}

QVariantMap collectHardwareOverview(QList<ProviderDescriptor> observed) {
  const auto providers = completeGpuProviders(std::move(observed));
  const auto hybrid = analyzeHybridGraphics(providers);
  const auto compatibility =
      evaluateHardwareCompatibility(providers, hybrid, false, nullptr, nullptr);
  return {
      {QStringLiteral("hybrid"), hybrid.toJson().toVariantMap()},
      {QStringLiteral("compatibility"), compatibility.toJson().toVariantMap()}};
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
  for (auto &cap : desc.capabilities)
    if (cap.access == CapabilityAccess::Mutating)
      cap.evidence = {{"controlVerified", cap.supported},
                      {"authorizationRequired", true}};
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
  for (auto &cap : desc.capabilities)
    if (cap.access == CapabilityAccess::Mutating)
      cap.evidence = {{"controlVerified", cap.supported},
                      {"authorizationRequired", true}};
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
  root.insert(QStringLiteral("kernelInfo"),
              HardwareProbe::queryKernelInfo().toJson());
  root.insert(QStringLiteral("hardware"),
              HardwareProbe::queryCapabilities().toJson());

  QJsonArray gpuArr;
  const auto allGpuProviders = describeAllGpuProviders(gpu);
  for (const auto &g : allGpuProviders) {
    QJsonObject entry;
    entry.insert(QStringLiteral("hardwareId"), g.hardwareId);
    entry.insert(QStringLiteral("pciSlot"), g.pciAddress);
    if (!g.drmCard.isEmpty())
      entry.insert(QStringLiteral("drmCard"), g.drmCard);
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
    if (g.measurementValid &&
        g.metrics.contains(QStringLiteral("memoryTotalMiB"))) {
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
  root.insert(QStringLiteral("hybridGraphics"),
              analyzeHybridGraphics(gpu).toJson());
  root.insert(QStringLiteral("compatibility"),
              evaluateHardwareCompatibility(gpu, cpu, fan, power).toJson());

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
  {
    OemCenter oemCenter;
    const auto oemSnap = oemCenter.evaluateSnapshot(false);
    root.insert(QStringLiteral("vendorIdentity"), oemSnap.identity.toJson());
    root.insert(QStringLiteral("oemProvider"), oemSnap.activeProvider.toJson());
    root.insert(
        QStringLiteral("oemProviderDescriptor"),
        oemSnap.activeProvider.toProviderDescriptor(oemSnap.identity).toJson());
  }

  return root;
}

} // namespace ProviderRegistry

} // namespace RoControl
