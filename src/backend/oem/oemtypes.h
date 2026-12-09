#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "drivers/drivercenter.h"
#include "system/hardwareprobe.h"
#include "system/providercontract.h"

namespace RoControl {

// Read-only / controlled OEM hardware capability assessment.
// Distinguishes detection support, active control availability (reusing
// existing safe paths only), and physical hardware verification.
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

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// RO-ASD / RO Store package recommendation preparation for OEM community tools.
// Reuses RoStorePackageRecommendation semantics without fabricating unverified
// RO-Repo or RO Store IPC contracts.
struct OemToolPackageRecommendation {
  QString toolId;
  QString packageId;
  QString vendorId;
  QString deviceFamily;
  QString packageRequirement = QStringLiteral("optional_community_tool");
  QString reason;
  QString compatibilityStatus = QStringLiteral("unverified");
  QString installStatus = QStringLiteral("unknown");
  bool userConfirmationRequired = true;
  QString handoffTarget = QStringLiteral("unavailable");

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
  QString protectionStatus = QStringLiteral("unsupported");
  QString protectionMode;
  QString source;
  QString reason;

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
  int schemaVersion = 1;
  qint64 capturedAtUtcMs = 0;
  HardwareProbe::VendorHardwareIdentity identity;
  OemProviderDescriptor activeProvider;
  OemPerformanceProfileSnapshot performanceProfile;
  OemBatteryManagementSnapshot batteryManagement;
  QList<OemToolPackageRecommendation> packageRecommendations;
  RoStoreHandoffBoundary roStoreBoundary;

  QJsonObject toJson() const;
};

} // namespace RoControl
