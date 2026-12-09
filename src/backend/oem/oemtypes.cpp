#include "oemtypes.h"

#include <QDateTime>

namespace RoControl {

QJsonObject OemCapabilityInfo::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("label"), label},
      {QStringLiteral("access"), capabilityAccessToString(access)},
      {QStringLiteral("status"), status},
      {QStringLiteral("currentValue"), currentValue},
      {QStringLiteral("availableValues"),
       QJsonArray::fromStringList(availableValues)},
      {QStringLiteral("source"), source},
      {QStringLiteral("reason"), reason},
      {QStringLiteral("canReuseExistingControl"), canReuseExistingControl},
      {QStringLiteral("controlTarget"), controlTarget},
      {QStringLiteral("hardwareVerified"), hardwareVerified},
      {QStringLiteral("controlMode"), controlMode},
      {QStringLiteral("recommendedToolId"), recommendedToolId},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("requiresUserConfirmation"), requiresUserConfirmation},
  };
}

QVariantMap OemCapabilityInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemCommunityToolInfo::toJson() const {
  return QJsonObject{
      {QStringLiteral("id"), id},
      {QStringLiteral("displayName"), displayName},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("supportedDeviceFamilies"),
       QJsonArray::fromStringList(supportedDeviceFamilies)},
      {QStringLiteral("installStatus"), installStatus},
      {QStringLiteral("version"), version},
      {QStringLiteral("serviceName"), serviceName},
      {QStringLiteral("serviceStatus"), serviceStatus},
      {QStringLiteral("serviceAvailable"), serviceAvailable},
      {QStringLiteral("hardwareCompatible"), hardwareCompatible},
      {QStringLiteral("compatibilityStatus"), compatibilityStatus},
      {QStringLiteral("compatibilityReason"), compatibilityReason},
      {QStringLiteral("verifiedCapabilities"),
       QJsonArray::fromStringList(verifiedCapabilities)},
      {QStringLiteral("packageName"), packageName},
      {QStringLiteral("packageAvailability"), packageAvailability},
      {QStringLiteral("requiredPrivileges"), requiredPrivileges},
      {QStringLiteral("supportLimitations"),
       QJsonArray::fromStringList(supportLimitations)},
      {QStringLiteral("minimumVersion"), minimumVersion},
      {QStringLiteral("versionMismatch"), versionMismatch},
      {QStringLiteral("versionStatus"), versionStatus},
      {QStringLiteral("readOnlyAccess"), readOnlyAccess},
      {QStringLiteral("supportedControlCapabilities"),
       QJsonArray::fromStringList(supportedControlCapabilities)},
      {QStringLiteral("availableInCurrentSession"), availableInCurrentSession},
      {QStringLiteral("sessionAvailabilityReason"), sessionAvailabilityReason},
      {QStringLiteral("launchMethod"), launchMethod},
      {QStringLiteral("desktopId"), desktopId},
      {QStringLiteral("canLaunch"), canLaunch},
      {QStringLiteral("launchReason"), launchReason},
      {QStringLiteral("upstreamReference"), upstreamReference},
  };
}

QVariantMap OemCommunityToolInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

RoStorePackageRecommendation
OemToolPackageRecommendation::toRoStoreRecommendation() const {
  RoStorePackageRecommendation rec;
  rec.packageId = packageId.isEmpty() ? QStringLiteral("unknown") : packageId;
  rec.componentCategory = QStringLiteral("oem_tool");
  rec.hardwareId = hardwareId;
  rec.installedVersion = installedVersion;
  rec.architecture = architecture;
  rec.architectureCompatibility = architectureCompatibility;
  rec.distributionCompatibility = distributionCompatibility;
  rec.packageSource = distroRepoAvailability;
  rec.verificationSource = QStringLiteral("oem_tool_catalog");
  rec.reason = reason;
  rec.userConfirmationRequired = userConfirmationRequired;
  rec.compatibilityStatus = compatibilityStatus;
  if (installStatus == QStringLiteral("installed")) {
    rec.availabilityStatus = QStringLiteral("installed");
  } else if (installStatus == QStringLiteral("not_installed")) {
    rec.availabilityStatus = QStringLiteral("missing");
  } else {
    rec.availabilityStatus = QStringLiteral("unverified");
  }
  rec.handoffTarget = handoffTarget;
  return rec;
}

QJsonObject OemToolPackageRecommendation::toJson() const {
  const QJsonObject details{
      {QStringLiteral("toolId"), toolId},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceFamily"), deviceFamily},
      {QStringLiteral("packageRequirement"), packageRequirement},
      {QStringLiteral("installStatus"), installStatus},
      {QStringLiteral("upstreamReference"), upstreamReference},
      {QStringLiteral("distroRepoAvailability"), distroRepoAvailability},
      {QStringLiteral("roRepoRequired"), roRepoRequired},
      {QStringLiteral("roRepoStatus"), roRepoStatus},
      {QStringLiteral("supportedArchitectures"),
       QJsonArray::fromStringList(supportedArchitectures)},
      {QStringLiteral("supportedDistros"),
       QJsonArray::fromStringList(supportedDistros)},
      {QStringLiteral("requiredDependencies"),
       QJsonArray::fromStringList(requiredDependencies)},
      {QStringLiteral("license"), license},
      {QStringLiteral("distributionNotes"), distributionNotes},
      {QStringLiteral("missingMetadataOrVerification"),
       QJsonArray::fromStringList(missingMetadataOrVerification)},
      {QStringLiteral("updateStatus"), updateStatus},
      {QStringLiteral("handoffMode"), handoffMode},
      {QStringLiteral("handoffReason"), handoffReason},
      {QStringLiteral("packageIdValid"), packageIdValid},
  };
  auto result = toRoStoreRecommendation().toJson();
  for (auto it = details.constBegin(); it != details.constEnd(); ++it)
    result.insert(it.key(), it.value());
  return result;
}

QVariantMap OemToolPackageRecommendation::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemPerformanceProfileSnapshot::toJson() const {
  return QJsonObject{
      {QStringLiteral("status"), status},
      {QStringLiteral("currentProfile"), currentProfile},
      {QStringLiteral("availableProfiles"),
       QJsonArray::fromStringList(availableProfiles)},
      {QStringLiteral("source"), source},
      {QStringLiteral("canControl"), canControl},
      {QStringLiteral("controlTarget"), controlTarget},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap OemPerformanceProfileSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemBatteryManagementSnapshot::toJson() const {
  return QJsonObject{
      {QStringLiteral("batteryPresent"), batteryPresent},
      {QStringLiteral("batteryName"), batteryName},
      {QStringLiteral("chargeLimitStatus"), chargeLimitStatus},
      {QStringLiteral("chargeEndThreshold"), chargeEndThreshold},
      {QStringLiteral("chargeStartThreshold"), chargeStartThreshold},
      {QStringLiteral("minSupportedChargeLimit"), minSupportedChargeLimit},
      {QStringLiteral("maxSupportedChargeLimit"), maxSupportedChargeLimit},
      {QStringLiteral("canControlChargeLimit"), canControlChargeLimit},
      {QStringLiteral("chargeLimitControlTarget"), chargeLimitControlTarget},
      {QStringLiteral("recommendedToolId"), recommendedToolId},
      {QStringLiteral("protectionStatus"), protectionStatus},
      {QStringLiteral("protectionMode"), protectionMode},
      {QStringLiteral("source"), source},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap OemBatteryManagementSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemKeyboardBacklightSnapshot::toJson() const {
  return QJsonObject{
      {QStringLiteral("status"), status},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("currentLevel"), currentLevel},
      {QStringLiteral("maxLevel"), maxLevel},
      {QStringLiteral("source"), source},
      {QStringLiteral("canControl"), canControl},
      {QStringLiteral("controlTarget"), controlTarget},
      {QStringLiteral("recommendedToolId"), recommendedToolId},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap OemKeyboardBacklightSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemCoolingSnapshot::toJson() const {
  return QJsonObject{
      {QStringLiteral("fanProfileStatus"), fanProfileStatus},
      {QStringLiteral("currentFanProfile"), currentFanProfile},
      {QStringLiteral("fanProfileSource"), fanProfileSource},
      {QStringLiteral("recommendedToolId"), recommendedToolId},
      {QStringLiteral("sensorCount"), sensorCount},
      {QStringLiteral("sensorSummary"), sensorSummary},
      {QStringLiteral("fanControllerBoundaryNote"), fanControllerBoundaryNote},
  };
}

QVariantMap OemCoolingSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemGraphicsSnapshot::toJson() const {
  return QJsonObject{
      {QStringLiteral("modeStatus"), modeStatus},
      {QStringLiteral("topology"), topology},
      {QStringLiteral("sessionType"), sessionType},
      {QStringLiteral("muxStatus"), muxStatus},
      {QStringLiteral("muxMode"), muxMode},
      {QStringLiteral("renderOffloadStatus"), renderOffloadStatus},
      {QStringLiteral("recommendedToolId"), recommendedToolId},
      {QStringLiteral("controlBoundaryNote"), controlBoundaryNote},
  };
}

QVariantMap OemGraphicsSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemActionResult::toJson() const {
  return QJsonObject{
      {QStringLiteral("success"), success},
      {QStringLiteral("actionId"), actionId},
      {QStringLiteral("status"), status},
      {QStringLiteral("targetId"), targetId},
      {QStringLiteral("requestedValue"), requestedValue},
      {QStringLiteral("verifiedValue"), verifiedValue},
      {QStringLiteral("message"), message},
      {QStringLiteral("errorDetail"), errorDetail},
      {QStringLiteral("userConfirmed"), userConfirmed},
  };
}

QVariantMap OemActionResult::toVariantMap() const {
  return toJson().toVariantMap();
}

ProviderDescriptor OemProviderDescriptor::toProviderDescriptor(
    const HardwareProbe::VendorHardwareIdentity &identity) const {
  ProviderDescriptor desc;
  desc.providerId = providerId;
  desc.domain = ProviderDomain::OemDevice;
  desc.hardwareId = QStringLiteral("oem:%1").arg(vendorId);
  desc.vendor = vendorName;
  desc.vendorId = vendorId;
  desc.model = !identity.productModel.isEmpty() ? identity.productModel
                                                : identity.boardName;
  desc.status = status;
  desc.availabilityState = providerStatusToString(status);
  desc.driver = activeKernelDriver;
  desc.kernelModule = activeKernelDriver;
  desc.isControlTarget = false;
  desc.measurementValid = true;
  desc.measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();

  for (const auto &cap : capabilities) {
    ProviderCapability pc;
    pc.id = cap.id;
    pc.access = cap.access;
    pc.supported = (cap.status == QStringLiteral("supported") ||
                    cap.status == QStringLiteral("read_only") ||
                    cap.status == QStringLiteral("limited"));
    if (!pc.supported) {
      pc.unsupportedReason = cap.reason;
    }
    desc.capabilities.append(pc);
  }
  return desc;
}

QJsonObject OemProviderDescriptor::toJson() const {
  QJsonArray capArr;
  QStringList roCaps;
  QStringList mutCaps;
  for (const auto &cap : capabilities) {
    capArr.append(cap.toJson());
    const bool usable = (cap.status == QStringLiteral("supported") ||
                         cap.status == QStringLiteral("read_only") ||
                         cap.status == QStringLiteral("limited"));
    if (usable) {
      if (cap.access == CapabilityAccess::Mutating) {
        mutCaps.append(cap.id);
      } else {
        roCaps.append(cap.id);
      }
    }
  }

  QJsonArray toolArr;
  for (const auto &tool : tools) {
    toolArr.append(tool.toJson());
  }

  return QJsonObject{
      {QStringLiteral("providerId"), providerId},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("vendorName"), vendorName},
      {QStringLiteral("displayName"), displayName},
      {QStringLiteral("supportedDeviceFamilies"),
       QJsonArray::fromStringList(supportedDeviceFamilies)},
      {QStringLiteral("isGenericFallback"), isGenericFallback},
      {QStringLiteral("dynamicTabEligible"), dynamicTabEligible},
      {QStringLiteral("hardwareCompatibility"), hardwareCompatibility},
      {QStringLiteral("expectedKernelDrivers"),
       QJsonArray::fromStringList(expectedKernelDrivers)},
      {QStringLiteral("loadedKernelDrivers"),
       QJsonArray::fromStringList(loadedKernelDrivers)},
      {QStringLiteral("activeKernelDriver"), activeKernelDriver},
      {QStringLiteral("status"), providerStatusToString(status)},
      {QStringLiteral("statusSummary"), statusSummary},
      {QStringLiteral("capabilities"), capArr},
      {QStringLiteral("readOnlyCapabilities"),
       QJsonArray::fromStringList(roCaps)},
      {QStringLiteral("mutatingCapabilities"),
       QJsonArray::fromStringList(mutCaps)},
      {QStringLiteral("tools"), toolArr},
      {QStringLiteral("missingDependencies"),
       QJsonArray::fromStringList(missingDependencies)},
      {QStringLiteral("requiredPrivileges"),
       QJsonArray::fromStringList(requiredPrivileges)},
      {QStringLiteral("unsupportedReasons"),
       QJsonArray::fromStringList(unsupportedReasons)},
  };
}

QVariantMap OemProviderDescriptor::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject OemCenterSnapshot::toJson() const {
  QJsonArray recArr;
  for (const auto &rec : packageRecommendations) {
    recArr.append(rec.toJson());
  }
  return QJsonObject{
      {QStringLiteral("schemaVersion"), schemaVersion},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
      {QStringLiteral("identity"), identity.toJson()},
      {QStringLiteral("activeProvider"), activeProvider.toJson()},
      {QStringLiteral("performanceProfile"), performanceProfile.toJson()},
      {QStringLiteral("batteryManagement"), batteryManagement.toJson()},
      {QStringLiteral("keyboardBacklight"), keyboardBacklight.toJson()},
      {QStringLiteral("cooling"), cooling.toJson()},
      {QStringLiteral("graphics"), graphics.toJson()},
      {QStringLiteral("packageRecommendations"), recArr},
      {QStringLiteral("roStoreBoundary"), roStoreBoundary.toJson()},
      {QStringLiteral("repositories"),
       QJsonArray::fromVariantList(repositories)},
  };
}

} // namespace RoControl
