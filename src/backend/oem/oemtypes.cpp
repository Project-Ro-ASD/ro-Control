#include "oemtypes.h"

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
  };
}

QVariantMap OemCommunityToolInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

RoStorePackageRecommendation
OemToolPackageRecommendation::toRoStoreRecommendation() const {
  RoStorePackageRecommendation rec;
  rec.packageId = packageId.isEmpty() ? toolId : packageId;
  rec.componentCategory = QStringLiteral("oem_tool");
  rec.hardwareId = QStringLiteral("oem:%1").arg(vendorId);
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
  return QJsonObject{
      {QStringLiteral("toolId"), toolId},
      {QStringLiteral("packageId"), packageId},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceFamily"), deviceFamily},
      {QStringLiteral("packageRequirement"), packageRequirement},
      {QStringLiteral("reason"), reason},
      {QStringLiteral("compatibilityStatus"), compatibilityStatus},
      {QStringLiteral("installStatus"), installStatus},
      {QStringLiteral("userConfirmationRequired"), userConfirmationRequired},
      {QStringLiteral("handoffTarget"), handoffTarget},
  };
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
      {QStringLiteral("protectionStatus"), protectionStatus},
      {QStringLiteral("protectionMode"), protectionMode},
      {QStringLiteral("source"), source},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap OemBatteryManagementSnapshot::toVariantMap() const {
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
      {QStringLiteral("packageRecommendations"), recArr},
      {QStringLiteral("roStoreBoundary"), roStoreBoundary.toJson()},
  };
}

} // namespace RoControl
