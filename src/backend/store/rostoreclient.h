#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>
#include <functional>

namespace RoControl {

// Shared data contract preparing driver/package recommendations for future
// RO Store handoff (Rev03 roadmap). Never assumes an unverified IPC contract.
struct RoStorePackageRecommendation {
  QString packageId;
  QString componentCategory; // "driver", "mesa", "vulkan", "firmware",
                             // "kernel_devel"
  QString hardwareId;
  QString installedVersion;
  QString availableVersion;
  QString reason;
  QString packageSource;
  QString repositoryId;
  QString architecture;
  QString architectureCompatibility = QStringLiteral("unknown");
  QString distributionCompatibility = QStringLiteral("unknown");
  QString verificationSource;
  QString verificationStatus = QStringLiteral("unverified");

  bool canOpenPackage() const;
  bool userConfirmationRequired = true;
  QString compatibilityStatus = QStringLiteral(
      "unknown"); // "supported", "limited", "unavailable", "unknown"
  QString availabilityStatus = QStringLiteral(
      "unverified"); // "available", "installed", "missing", "unverified"
  QString handoffTarget =
      QStringLiteral("unavailable"); // "ro-store", "manual_dnf", "unavailable"

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct RoStoreHandoffBoundary {
  bool available = false;
  bool launchAvailable = false;
  bool navigationResponded = false;
  bool contractVerified = false;
  int contractVersion = 0;
  QStringList capabilities;
  QString target = QStringLiteral("ro-store");
  QString status = QStringLiteral("not_installed");
  QString reason;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

class RoStoreClient {
public:
  enum class Result {
    Opened,
    Unsupported,
    TemporarilyUnavailable,
    InvalidArgument,
    NotFound,
    Failed
  };
  struct Capabilities {
    Result result = Result::Unsupported;
    int version = 0;
    QStringList features;
  };
  struct Adapter {
    std::function<bool()> installed;
    std::function<bool()> launch;
    std::function<Capabilities()> discover;
    // A transport implementing these callbacks must enforce a short timeout.
    std::function<Result(const QString &, const QString &)> openPackage;
    std::function<Result(const QString &, const QString &)> openSearch;
  };

  explicit RoStoreClient(Adapter adapter = {});
  static const RoStoreClient &system();
  static bool validPackageId(const QString &id);
  static bool validRepositoryId(const QString &id);
  RoStoreHandoffBoundary boundary() const;
  QVariantMap open(const RoStorePackageRecommendation &recommendation,
                   bool confirmed) const;
  QVariantMap search(const RoStorePackageRecommendation &recommendation,
                     bool confirmed) const;

private:
  QVariantMap navigate(const RoStorePackageRecommendation &recommendation,
                       bool confirmed, bool search) const;

  Adapter m_adapter;
};

} // namespace RoControl
