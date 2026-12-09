#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "store/rostoreclient.h"
#include "system/hardwareprobe.h"
#include "system/providercontract.h"

namespace RoControl {

// Read-only / controlled OEM hardware capability assessment.
// Distinguishes detection support, active control availability (reusing
// documented safe paths only), verified vendor tool handoff, and physical
// hardware verification.
struct OemCapabilityInfo {
  QString id;
  QString label;
  CapabilityAccess access = CapabilityAccess::ReadOnly;
  QString status =
      QStringLiteral("unsupported"); // "supported", "read_only", "limited",
                                     // "unavailable", "unsupported", "unknown"
  QString currentValue;
  QStringList availableValues;
  QString source;
  QString reason;
  bool canReuseExistingControl = false;
  QString controlTarget;
  bool hardwareVerified = false;

  // ROC-OEM-002 control & tool handoff classification
  QString controlMode =
      QStringLiteral("unsupported"); // "native_control", "tool_handoff",
                                     // "read_only", "unsupported"
  QString recommendedToolId;
  QString deviceId;
  bool requiresUserConfirmation = true;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Linux vendor community tool metadata and live probe state.
// Installing a tool does NOT imply hardware compatibility.
struct OemCommunityToolInfo {
  QString id;
  QString displayName;
  QString vendorId;
  QStringList supportedDeviceFamilies;
  QString installStatus =
      QStringLiteral("unknown"); // "installed", "not_installed", "unknown"
  QString version;
  QString serviceName;
  QString serviceStatus =
      QStringLiteral("unknown"); // "active", "inactive", "not_found",
                                 // "not_applicable", "unknown"
  bool hardwareCompatible = false;
  QString compatibilityStatus =
      QStringLiteral("unverified"); // "compatible", "incompatible_hardware",
                                    // "missing_driver", "unverified"
  QString compatibilityReason;
  QStringList verifiedCapabilities;
  QString packageName;
  QString packageAvailability = QStringLiteral(
      "unverified"); // "installed", "available_known_repo",
                     // "third_party_copr_or_upstream", "unverified"
  QString requiredPrivileges = QStringLiteral("unknown");
  QStringList supportLimitations;

  // ROC-OEM-002 detailed evaluation & verified launch metadata
  bool serviceAvailable = false;
  QString minimumVersion;
  bool versionMismatch = false;
  QString versionStatus =
      QStringLiteral("unknown"); // "compatible", "mismatch", "unknown"
  bool readOnlyAccess = true;
  QStringList supportedControlCapabilities;
  bool availableInCurrentSession = false;
  QString sessionAvailabilityReason;
  QString launchMethod =
      QStringLiteral("none"); // "desktop_entry", "allowlisted_binary", "none"
  QString desktopId;
  bool canLaunch = false;
  QString launchReason;
  QString upstreamReference;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// RO-ASD / RO Store package recommendation and RO-Repo readiness metadata for
// OEM community tools. Reuses RoStorePackageRecommendation semantics without
// fabricating unverified RO-Repo or Ro-Store IPC contracts.
struct OemToolPackageRecommendation {
  QString toolId;
  QString packageId;
  QString vendorId;
  QString deviceFamily;
  QString hardwareId;
  QString installedVersion;
  QString architecture;
  QString architectureCompatibility = QStringLiteral("unknown");
  QString distributionCompatibility = QStringLiteral("unknown");
  QString packageRequirement = QStringLiteral("optional_community_tool");
  QString reason;
  QString compatibilityStatus = QStringLiteral("unverified");
  QString installStatus = QStringLiteral("unknown");
  bool userConfirmationRequired = true;
  QString handoffTarget = QStringLiteral("unavailable");

  // ROC-OEM-002 RO-Repo & Ro-Store contract metadata
  QString upstreamReference = QStringLiteral("unknown");
  QString distroRepoAvailability =
      QStringLiteral("unknown"); // "official_fedora_repo", "third_party_copr",
                                 // "upstream_only", "unknown"
  bool roRepoRequired = false;
  QString roRepoStatus =
      QStringLiteral("unverified"); // "not_needed_official_repo",
                                    // "packaging_required", "unverified"
  QStringList supportedArchitectures;
  QStringList supportedDistros;
  QStringList requiredDependencies;
  QString license = QStringLiteral("unknown");
  QString distributionNotes;
  QStringList missingMetadataOrVerification;
  QString updateStatus =
      QStringLiteral("unknown"); // "up_to_date", "update_available",
                                 // "not_installed", "unknown"
  QString handoffMode = QStringLiteral(
      "not_integrated"); // "launch_app_only", "not_integrated", "unavailable"
  QString handoffReason;
  bool packageIdValid = false;

  RoStorePackageRecommendation toRoStoreRecommendation() const;
  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct OemPerformanceProfileSnapshot {
  QString status = QStringLiteral("unsupported");
  QString currentProfile;
  QStringList availableProfiles;
  QString source;
  bool canControl = false;
  QString controlTarget;
  QString deviceId = QStringLiteral("platform_profile");
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct OemBatteryManagementSnapshot {
  bool batteryPresent = false;
  QString batteryName;
  QString chargeLimitStatus = QStringLiteral("unsupported");
  int chargeEndThreshold = -1;
  int chargeStartThreshold = -1;
  int minSupportedChargeLimit = 40;
  int maxSupportedChargeLimit = 100;
  bool canControlChargeLimit = false;
  QString chargeLimitControlTarget;
  QString recommendedToolId;
  QString protectionStatus = QStringLiteral("unsupported");
  QString protectionMode;
  QString source;
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct OemKeyboardBacklightSnapshot {
  QString status = QStringLiteral("unsupported");
  QString deviceId;
  int currentLevel = -1;
  int maxLevel = -1;
  QString source;
  bool canControl = false;
  QString controlTarget;
  QString recommendedToolId;
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct OemCoolingSnapshot {
  QString fanProfileStatus = QStringLiteral("unsupported");
  QString currentFanProfile;
  QString fanProfileSource;
  QString recommendedToolId;
  int sensorCount = 0;
  QString sensorSummary;
  QString fanControllerBoundaryNote;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct OemGraphicsSnapshot {
  QString modeStatus = QStringLiteral("unknown");
  QString topology;
  QString sessionType;
  QString muxStatus = QStringLiteral("unsupported");
  QString muxMode;
  QString renderOffloadStatus = QStringLiteral("unknown");
  QString recommendedToolId;
  QString controlBoundaryNote;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Result of any explicit user-confirmed OEM control, tool launch, or Ro-Store
// handoff request.
struct OemActionResult {
  bool success = false;
  QString actionId;
  QString status = QStringLiteral(
      "rejected"); // "applied", "launched", "rejected", "not_integrated",
                   // "failed", "verification_failed"
  QString targetId;
  QString requestedValue;
  QString verifiedValue;
  QString message;
  QString errorDetail;
  bool userConfirmed = false;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Extensible OEM provider descriptor layered onto ProviderRegistry &
// ProviderDescriptor. Generic Linux is always available as a safe fallback.
struct OemProviderDescriptor {
  QString providerId = QStringLiteral("oem.generic");
  QString vendorId = QStringLiteral("generic");
  QString vendorName = QStringLiteral("Generic Linux");
  QString displayName = QStringLiteral("Generic Linux");
  QStringList supportedDeviceFamilies;
  bool isGenericFallback = true;
  bool dynamicTabEligible = false;

  QString hardwareCompatibility = QStringLiteral("limited");
  QStringList expectedKernelDrivers;
  QStringList loadedKernelDrivers;
  QString activeKernelDriver;

  ProviderStatus status = ProviderStatus::Degraded;
  QString statusSummary;

  QList<OemCapabilityInfo> capabilities;
  QList<OemCommunityToolInfo> tools;
  QStringList missingDependencies;
  QStringList requiredPrivileges;
  QStringList unsupportedReasons;

  ProviderDescriptor toProviderDescriptor(
      const HardwareProbe::VendorHardwareIdentity &identity) const;
  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct OemCenterSnapshot {
  int schemaVersion = 2;
  qint64 capturedAtUtcMs = 0;
  HardwareProbe::VendorHardwareIdentity identity;
  OemProviderDescriptor activeProvider;
  OemPerformanceProfileSnapshot performanceProfile;
  OemBatteryManagementSnapshot batteryManagement;
  OemKeyboardBacklightSnapshot keyboardBacklight;
  OemCoolingSnapshot cooling;
  OemGraphicsSnapshot graphics;
  QList<OemToolPackageRecommendation> packageRecommendations;
  RoStoreHandoffBoundary roStoreBoundary;
  QVariantList repositories;

  QJsonObject toJson() const;
};

} // namespace RoControl
