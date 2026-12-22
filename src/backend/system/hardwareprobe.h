#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtGlobal>

#include "capabilityprobe.h"

namespace RoControl {

// Shared, thread-safe, cache-aware hardware and platform discovery layer.
// Centralizes PCI, DMI, GPU identity, kernel/distro, RPM/module, and tool
// probes so NvidiaDetector, SystemInfoProvider, DriverTransactionManager,
// NvidiaUpdater, and future multi-vendor providers do not duplicate
// subprocesses or parsing.
namespace HardwareProbe {
QVariantMap readCpuHardwareMetrics();
QVariantMap readBatteryMetrics();

struct PciDeviceInfo {
  QString slot;        // e.g. "00:02.0" or "0000:01:00.0"
  QString deviceClass; // e.g. "VGA compatible controller"
  QString vendorName;  // e.g. "NVIDIA Corporation"
  QString deviceName;  // e.g. "AD104 [GeForce RTX 4070]"
  QString vendorId;    // e.g. "0x10de" (from sysfs when available)
  QString deviceId;    // e.g. "0x2786" (from sysfs when available)
  bool isDisplayController = false;

  QJsonObject toJson() const;
};

struct GpuHardwareIdentity {
  QString hardwareId;    // Stable ID: "pci:0000:01:00.0" or "drm:<canonical>"
  QString pciSlot;       // Normalized PCI slot (empty for non-PCI DRM)
  QString alternativeId; // Canonical DRM path or PCI address
  QString drmCard;       // Informational DRM card name (never used as ID)
  QString vendor;        // Canonical vendor: "NVIDIA", "AMD", "Intel", or raw
  QString vendorId;      // Hex PCI vendor ID if known (e.g. "0x10de")
  QString deviceId;      // Hex PCI device ID if known
  QString model;         // Cleaned display model name
  QString rawName;       // Raw lspci device field
  QString gpuClass;      // "integrated", "discrete", "virtual", "unknown"
  bool integrated = false;
  bool isPci = false;
  bool bootVga = false;
  bool bootVgaKnown = false;
  QString driver;
  QString kernelModule;
  QString runtimePowerStatus; // "active", "suspended", "unsupported", "unknown"
  QString runtimePowerControl; // "auto", "on", "unknown"

  QJsonObject toJson() const;
};

struct DmiInfo {
  QString boardVendor;
  QString boardName;
  QString sysVendor;
  QString productName;
  QString productFamily;
  QString productVersion;
  QString biosVendor;
  QString biosVersion;
  QString biosDate;
  QString chassisType;
  QString chassisVendor;

  QJsonObject toJson() const;
};

// Privacy-safe, normalized system brand/model identity derived from DMI,
// DeviceTree (ARM), and virtualization probes. Never reads or stores serial
// numbers, machine UUIDs, or hardware asset tags.
struct VendorHardwareIdentity {
  QString canonicalVendorId = QStringLiteral("generic");
  QString canonicalVendorName = QStringLiteral("Generic Linux");
  bool vendorRecognized = false;

  QString sysVendorRaw;
  QString sysVendorNormalized;
  QString productName;
  QString productModel;
  QString productFamily;
  QString productVersion;

  // Motherboard identity is intentionally kept separate from system brand.
  QString boardVendorRaw;
  QString boardVendorNormalized;
  QString boardCanonicalVendorId;
  QString boardName;

  QString biosVendor;
  QString biosVersion;
  QString biosDate;

  QString chassisTypeCode;
  QString deviceClass = QStringLiteral("unknown");
  bool isVirtualMachine = false;
  QString virtualizationType;
  bool isCustomBuild = false;
  bool isArmDevice = false;

  QString detectionSource = QStringLiteral("fallback_none");
  QString detectionConfidence = QStringLiteral("unverified");
  QStringList notes;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SystemPlatformInfo {
  QString osPrettyName;
  QString distroId;
  QStringList distroIdLike; // os-release ID_LIKE, space separated
  QString distroVersion;
  QString kernelRelease;
  QString architecture;
  QString executionEnvironment = QStringLiteral("unknown");
  QString containerType;
  QString virtualMachineType;
  bool isRoKernel = false;

  // True for Fedora itself, RO-ASD (ID=ro-asd) and any distribution that
  // declares Fedora in ID_LIKE.
  bool isFedoraFamily() const;

  QJsonObject toJson() const;
};

// Parses /etc/os-release style text into the distro fields of `info`.
void applyOsRelease(SystemPlatformInfo &info, const QString &osReleaseText);

struct RpmPackageSnapshot {
  QHash<QString, QString> installedVersions; // pkgName -> raw EVR string
  QSet<QString> installedPackages;
  bool rpmAvailable = false;
  qint64 capturedAtUtcMs = 0;
};

struct HardwareCapabilities {
  int gpuCount = 0;
  int integratedGpuCount = 0;
  int discreteGpuCount = 0;
  int virtualGpuCount = 0;
  bool hasNvidiaGpu = false;
  bool hasAmdGpu = false;
  bool hasIntelGpu = false;
  bool hasVirtualGpu = false;
  bool isHybridGraphics = false;
  bool hasNvidiaSmi = false;
  bool hasLspci = false;
  bool hasRpm = false;
  bool hasDnf = false;
  bool supportsRoAsdNvidiaDriverFlow = false;
  QString architecture;

  QJsonObject toJson() const;
};

struct ModuleSigningInfo {
  QString moduleName;
  bool verified = false;
  bool signedModule = false;
  QString signer;
  QString sigId;
  QString status =
      QStringLiteral("unverified"); // "signed", "unsigned", "unverified"
  QString reason;

  QJsonObject toJson() const;
};

// Detailed, read-only kernel module & signature evidence for running or pending
// kernel releases (ROC-DRV-001). Keeps module file availability, kernel load
// state, vermagic alignment, dependencies, signature presence, and trust-chain
// verification strictly orthogonal.
struct KernelModuleEvidence {
  QString moduleName;
  QString targetKernelRelease;
  bool moduleAvailable = false;
  bool loadedInKernel = false;
  bool builtIn = false;
  bool inTree = false;
  bool outOfTree = false;
  QString filename;
  QString moduleVersion;
  QString srcVersion;
  QString vermagic;
  QString vermagicKernelRelease;
  bool vermagicMatchesTarget = false;
  QStringList dependencies;

  // Signature state: "signed", "unsigned", "unreadable",
  // "builtin_not_applicable"
  QString signatureState = QStringLiteral("unreadable");
  bool signatureReadable = false;
  bool signedModule = false;
  QString signer;
  QString sigId;

  // Trust-chain state: "verified_by_kernel_load", "unverified_key_enrollment",
  // "not_enforced_secure_boot_disabled", "unverified"
  QString trustChainState = QStringLiteral("unverified");
  bool trustChainVerified = false;
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Read-only Linux device & driver inventory entry across PCI, DRM, platform
// (ARM64 / ACPI / WMI), network, Bluetooth, audio, storage, USB, and virtual
// buses (ROC-DRV-001).
struct SystemDeviceDriverRecord {
  QString hardwareId;    // e.g. "pci:0000:00:14.3", "platform:fe200000.usb"
  QString busType;       // "pci", "drm", "platform", "usb", "virtual"
  QString busAddress;    // PCI BDF, sysfs node name, or canonical path
  QString hardwareClass; // "drm_pci_generic", "arm64_platform", "network_wifi",
                         // "network_ethernet", "bluetooth", "audio",
                         // "storage_nvme", "storage_sata", "usb_controller",
                         // "oem_platform", "virtual_device"
  QString vendor;
  QString vendorId;
  QString deviceId;
  QString model;
  QString subsystemName; // e.g. "wlan0", "hci0", "nvme0", "card0"
  QString activeDriver;
  QString kernelModule;
  bool driverBound = false;
  bool isVirtual = false;
  QString compatibleModalias; // DeviceTree compatible or modalias hint
  QString detectionSource;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct KernelCompatibilityProbe {
  QString runningKernel;
  QStringList installedKernelReleases;
  bool newerKernelInstalled = false;
  QString latestInstalledKernel;
  bool kernelDevelPresent = false;
  bool kernelDevelVerified = false;
  QString kernelDevelPath;
  bool firmwareDirPresent = false;
  QHash<QString, QString> firmwarePackages;
  bool rpmAvailable = false;

  QJsonObject toJson() const;
};

struct InstalledKernelPackage {
  QString packageName; // e.g. "ro-kernel-stable-core", "kernel-core"
  QString version;     // EVR string
  QString release;     // e.g. "6.19.13-105.fc44.ro_stable.x86_64"
  QString architecture;
  QString vendor;                               // RPM %{VENDOR}
  QString provider = QStringLiteral("unknown"); // "ro-kernel-stable",
                                                // "ro-kernel-experimental",
                                                // "fedora", "custom", "unknown"
  bool isRoKernel = false;
  QString verificationLevel =
      QStringLiteral("unverified"); // "verified_rpm_metadata",
                                    // "release_string_hint_only", "unverified"
  bool develInstalled = false;
  bool isRunning = false;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct KernelInfo {
  QString runningKernel;
  QString architecture;
  QList<InstalledKernelPackage> installedKernelPackages;
  QStringList installedKernelReleases;
  QString latestInstalledKernel;
  bool runningMatchesLatestInstalled = false;
  bool newerKernelInstalled = false;

  QString kernelProvider = QStringLiteral("unknown");
  QString kernelVendor = QStringLiteral("unknown");
  QString roKernelStatus = QStringLiteral(
      "unknown"); // "verified", "unverified_hint", "not_detected", "unknown"
  QString roKernelBranch =
      QStringLiteral("unknown"); // "stable", "experimental", "none", "unknown"
  QString roKernelSourceRepo;

  QString kernelConfigStatus =
      QStringLiteral("unknown"); // "available", "unavailable", "unknown"
  QVariantMap kernelConfigSummary;

  QStringList loadedModules;
  QStringList outOfTreeModules;

  bool kernelDevelPresent = false;
  bool kernelDevelVerified = false;
  QString kernelDevelPackage;
  bool latestKernelDevelPresent = false;
  bool latestKernelDevelVerified = false;

  QString secureBootState = QStringLiteral("unknown");
  QString moduleSigningSummary = QStringLiteral("unverified");

  bool rebootRequired = false;
  QString rebootReason;

  QString dataSource = QStringLiteral("unknown");
  QString verificationLevel =
      QStringLiteral("unverified"); // "verified", "partial", "unverified"
  QStringList notes;
  QStringList uncertainties;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Raw cached `lspci -mm` output (15s TTL, invalidated automatically when
// resolved lspci path changes or invalidateHardwareCaches() is called).
QString queryLspciMachineReadable(bool forceRefresh = false);

// Parsed PCI devices from shared lspci cache, enriched with sysfs vendor/device
// IDs when present.
QList<PciDeviceInfo> queryPciDevices(bool forceRefresh = false);

// Display / VGA / 3D controller identities with stable hardware IDs.
QList<GpuHardwareIdentity> queryGpuIdentities(bool forceRefresh = false);

// Identity of a canonical DRM device path, independent of the DRM card number.
GpuHardwareIdentity describeDrmGpu(const QString &devicePath,
                                   const QString &pciSlot);

// Combined PCI + non-PCI DRM GPU inventory with stable hardware IDs.
QList<GpuHardwareIdentity> queryAllGpuIdentities(bool forceRefresh = false);

// Read-only Secure Boot state ("enabled", "disabled", or "unknown").
QString querySecureBootState();

// Classify a GPU as "integrated", "discrete", "virtual", or "unknown".
QString classifyGpu(const GpuHardwareIdentity &gpu);

// Cached static DMI manufacturer/model/BIOS/chassis info (never reads serials
// or machine UUIDs).
DmiInfo queryDmiInfo(bool forceRefresh = false);

// DMI string sanitizer: trims, strips control characters and OEM placeholder
// sentinel strings ("To Be Filled By O.E.M.", "Default string", etc.).
QString normalizeDmiValue(const QString &raw);

// Normalize raw DMI manufacturer strings to a canonical vendor display name
// and optional canonical vendor ID ("asus", "lenovo", "msi", "dell", "hp",
// "acer", "framework", ..., or "generic").
QString normalizeSystemVendor(const QString &rawVendor,
                              QString *canonicalIdOut = nullptr);

// Pure builder for normalized system identity (used by
// queryVendorHardwareIdentity and deterministic unit tests).
VendorHardwareIdentity
buildVendorHardwareIdentity(const DmiInfo &dmi,
                            const QString &architecture = QString(),
                            const QString &deviceTreeModel = QString(),
                            const QString &virtualizationHint = QString());

// Cached static brand/model/board/BIOS/device-class identity.
VendorHardwareIdentity queryVendorHardwareIdentity(bool forceRefresh = false);

// Cached static OS/distro/kernel/architecture info.
SystemPlatformInfo queryPlatformInfo(bool forceRefresh = false);

// Kernel module state (/proc/modules with RO_CONTROL_PROC_MODULES_PATH
// override support) and version (/sys/module/<name>/version + cached modinfo).
bool isKernelModuleLoaded(const QString &moduleName);
QString queryModuleVersion(const QString &moduleName,
                           bool forceRefresh = false);
// The kernel that starts next: the newest installed one. After a system update
// it differs from the running kernel until the restart.
QString bootKernelRelease();
// akmods is building kernel modules in the background, which it starts by
// itself after a kernel or driver update.
bool kernelModuleBuildRunning(
    const QString &procRoot = QStringLiteral("/proc"));
ModuleSigningInfo queryModuleSigningInfo(const QString &moduleName);
KernelModuleEvidence
inspectKernelModule(const QString &moduleName,
                    const QString &targetKernelRelease = QString(),
                    const QString &secureBootState = QString());
QList<SystemDeviceDriverRecord>
querySystemDeviceDrivers(bool forceRefresh = false);

// Read-only kernel-devel, installed kernel versions, and firmware presence
// probe for compatibility evaluation. Never installs or mutates packages.
KernelCompatibilityProbe
queryKernelCompatibilityProbe(bool forceRefresh = false);

// Pure builder for the unified kernel info model (used by queryKernelInfo and
// deterministic fixture-based unit tests).
KernelInfo buildKernelInfo(
    const SystemPlatformInfo &platform,
    const QList<InstalledKernelPackage> &installedPackages,
    const QStringList &loadedModules, const QStringList &outOfTreeModules,
    bool runningDevelPresent, bool runningDevelVerified,
    const QString &runningDevelPackage, bool latestDevelPresent,
    bool latestDevelVerified, const QString &secureBootState,
    const QString &kernelConfigStatus, const QVariantMap &kernelConfigSummary,
    const QString &moduleSigningSummary = QStringLiteral("unverified"),
    bool rpmAvailable = true);

// Cached, read-only unified kernel info model (invalidated by driver/hardware
// cache invalidation hooks).
KernelInfo queryKernelInfo(bool forceRefresh = false);

// Batched RPM query with short TTL cache (5s), keyed on resolved rpm path and
// sorted package list. Safe for mock overrides in tests.
RpmPackageSnapshot queryRpmPackages(const QStringList &packageNames,
                                    bool forceRefresh = false);

// Tool availability via CapabilityProbe.
CapabilityProbe::ToolStatus probeTool(const QString &program);
bool isToolAvailable(const QString &program);

// Aggregated hardware & tooling capability snapshot.
HardwareCapabilities queryCapabilities(bool forceRefresh = false);

// Granular cache invalidation hooks.
void invalidateDriverCaches();
void invalidateHardwareCaches();
void invalidateAllCaches();

// Monotonic invalidation counters for diagnostics and unit tests.
quint64 driverCacheGeneration();
quint64 hardwareCacheGeneration();

} // namespace HardwareProbe

} // namespace RoControl
