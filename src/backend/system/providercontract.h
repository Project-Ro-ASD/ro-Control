#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtGlobal>

#include "hardwareprobe.h"
#include "monitor/telemetrycontract.h"

class GpuMonitor;
class CpuMonitor;
class FanController;
class PowerController;

namespace RoControl {

enum class ProviderStatus { Ready, Degraded, Unavailable, Unsupported, Error };

enum class ProviderDomain {
  GpuTelemetry,
  CpuTelemetry,
  FanControl,
  PowerControl,
  DriverManagement,
  SystemPlatform,
  OemDevice
};

enum class CapabilityAccess { ReadOnly, Mutating };

QString providerStatusToString(ProviderStatus status);
QString providerDomainToString(ProviderDomain domain);
QString capabilityAccessToString(CapabilityAccess access);

struct ProviderCapability {
  QString id;
  CapabilityAccess access = CapabilityAccess::ReadOnly;
  bool supported = false;
  QString unit;
  QString unsupportedReason;
  QVariantMap evidence = {};

  QJsonObject toJson() const;
};

// Vendor-neutral hardware provider descriptor.
// Represents stable identity, vendor/model, read-only vs mutating capability
// separation, units, measurement timestamp/validity, unsupported features, and
// provider health/error state so future AMD/Intel/OEM providers plug into the
// same contract as existing NVIDIA and generic Linux providers.
struct ProviderDescriptor {
  int schemaVersion = kTelemetrySchemaVersion;
  QString providerId;
  ProviderDomain domain = ProviderDomain::SystemPlatform;
  QString hardwareId;
  QString alternativeId;
  QString vendor;
  QString model;
  QString gpuClass;
  ProviderStatus status = ProviderStatus::Unavailable;
  QString availabilityState;
  QString runtimePowerStatus;
  QString errorMessage;
  QString pciAddress;
  QString drmCard;
  QString deviceId;
  QString driver;
  QString kernelModule;
  QString memoryKind;
  QString memoryScope;
  QString vendorId;
  QStringList availableProviders;
  bool bootVga = false;
  bool bootVgaKnown = false;
  bool isControlTarget = false;
  QVariantMap metrics;
  quint64 measurementGeneration = 0;
  qint64 measuredAtUtcMs = 0;
  bool measurementValid = false;
  QList<ProviderCapability> capabilities;

  QList<ProviderCapability> readOnlyCapabilities() const;
  QList<ProviderCapability> mutatingCapabilities() const;
  QStringList supportedCapabilityIds() const;
  QStringList unsupportedCapabilityIds() const;
  bool supportsCapability(const QString &id) const;
  bool supportsMutatingCapability(const QString &id) const;

  QJsonObject toJson() const;
};

struct GraphicsOperatingOption {
  QString
      id; // "integrated", "discrete", "hybrid", "render_offload", "runtime_pm"
  QString label;
  QString status; // "supported", "limited", "unsupported", "unknown"
  bool active = false;
  bool switchable = false;
  QString reason;

  QJsonObject toJson() const;
};

struct HybridGraphicsInfo {
  QString topology = QStringLiteral("none");
  bool isHybrid = false;
  int gpuCount = 0;
  int integratedCount = 0;
  int discreteCount = 0;
  int virtualCount = 0;
  QString sessionType = QStringLiteral("unknown");
  QString sessionNotes;
  QString bootGpuHardwareId;
  QString activeRenderGpu = QStringLiteral("unknown");
  QString muxSwitchState = QStringLiteral("unknown");
  QString renderOffloadStatus = QStringLiteral("unknown");
  QString renderOffloadReason;
  QVariantList gpuRuntimeStates;
  QList<GraphicsOperatingOption> operatingOptions;
  QStringList knownFacts;
  QStringList unknownAspects;

  QJsonObject toJson() const;
};

struct HardwareCompatibilityItem {
  QString id;
  QString category;
  QString status; // "supported", "limited", "unavailable", "unknown"
  QString summary;
  QStringList reasons;
  QStringList evidence;
  QStringList uncertainties;

  QJsonObject toJson() const;
};

struct HardwareCompatibilityReport {
  int schemaVersion = kTelemetrySchemaVersion;
  QString overallStatus = QStringLiteral("unknown");
  QString summary;
  QList<HardwareCompatibilityItem> checks;
  QStringList missingProviders;
  QStringList missingComponents;
  QStringList uncertainties;
  QJsonObject platform;
  QJsonObject roKernel;
  QJsonObject kernelInfo;
  QJsonObject runningKernelCompatibility;
  QJsonObject pendingKernelCompatibility;
  QJsonObject kernelDevel;
  QJsonObject moduleSigning;
  QJsonObject firmware;
  QString secureBootState = QStringLiteral("unknown");
  bool rebootRequired = false;
  QString rebootReason;

  QJsonObject toJson() const;
};

// Concrete provider selection & descriptor builders reusing existing NVIDIA and
// generic Linux backends without adding empty abstract boilerplate.
namespace ProviderRegistry {

QString drmGpuProviderId(const HardwareProbe::GpuHardwareIdentity &identity);
ProviderDescriptor describeGpuSample(const QVariantMap &metrics);
ProviderDescriptor describeGpuProvider(const GpuMonitor *gpu = nullptr);
// Capture GUI-owned samples before evaluating the read-only hardware report.
QList<ProviderDescriptor> captureGpuProviders(const GpuMonitor *gpu);
QVariantMap collectHardwareOverview(QList<ProviderDescriptor> observed);
QList<ProviderDescriptor>
describeAllGpuProviders(const GpuMonitor *gpu = nullptr);

// Read-only hybrid graphics topology, session, runtime power, and operating
// options analysis based strictly on detected Linux/provider facts.
HybridGraphicsInfo analyzeHybridGraphics(const GpuMonitor *gpu = nullptr);

// Structured hardware compatibility assessment (supported/limited/unavailable/
// unknown with explicit reasons; never a single misleading percentage).
HardwareCompatibilityReport evaluateHardwareCompatibility(
    const GpuMonitor *gpu = nullptr, const CpuMonitor *cpu = nullptr,
    const FanController *fan = nullptr, const PowerController *power = nullptr);

// Generic Linux CPU telemetry provider descriptor (/proc/stat + hwmon/thermal).
ProviderDescriptor describeCpuProvider(const CpuMonitor *cpu = nullptr);

// Fan control provider descriptor (NVIDIA / hwmon / read-only fallback) with
// strict separation between read-only telemetry and mutating fan controls.
ProviderDescriptor describeFanProvider(const FanController *fan = nullptr);

// Power control provider descriptor (NVIDIA / generic Linux) with strict
// separation between read-only power telemetry and mutating limits/clocks.
ProviderDescriptor
describePowerProvider(const PowerController *power = nullptr);

// Aggregated, versioned ecosystem readiness snapshot (platform, RO-Kernel
// info, hardware capabilities, and active provider descriptors) for future
// Sentinel / RO Store / dynamic vendor tool consumers.
QJsonObject buildCapabilitiesSnapshot(const GpuMonitor *gpu = nullptr,
                                      const CpuMonitor *cpu = nullptr,
                                      const FanController *fan = nullptr,
                                      const PowerController *power = nullptr);

} // namespace ProviderRegistry

} // namespace RoControl
