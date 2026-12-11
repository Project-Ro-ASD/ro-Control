#include "rostoreclient.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

namespace RoControl {
namespace {
const QString desktopId = QStringLiteral("org.projectro.RoStore.desktop");
const QString binary = QStringLiteral("ro-store");

QString desktopPath() {
  return QStandardPaths::locate(QStandardPaths::ApplicationsLocation,
                                desktopId);
}

bool installed() {
  // Serialize the cheap local lookup so concurrent center refreshes share it.
  static QMutex mutex;
  static QElapsedTimer age;
  static bool found = false;
  const QMutexLocker lock(&mutex);
  if (!age.isValid() || age.hasExpired(30'000)) {
    found = !desktopPath().isEmpty() ||
            !QStandardPaths::findExecutable(binary).isEmpty();
    age.start();
  }
  return found;
}

bool launch() {
#ifdef Q_OS_UNIX
  if (getuid() == 0 || geteuid() == 0)
    return false;
#endif
  const QString desktop = desktopPath();
  if (!desktop.isEmpty()) {
    const QString gtk =
        QStandardPaths::findExecutable(QStringLiteral("gtk-launch"));
    if (!gtk.isEmpty() && QProcess::startDetached(gtk, {desktopId}))
      return true;
    const QString kio =
        QStandardPaths::findExecutable(QStringLiteral("kioclient"));
    if (!kio.isEmpty() &&
        QProcess::startDetached(kio, {QStringLiteral("exec"), desktop}))
      return true;
  }
  const QString executable = QStandardPaths::findExecutable(binary);
  return !executable.isEmpty() && QProcess::startDetached(executable, {});
}

QVariantMap outcome(const QString &status, const QString &message,
                    bool success = false, const QString &manualSearch = {}) {
  return {{QStringLiteral("status"), status},
          {QStringLiteral("message"), message},
          {QStringLiteral("success"), success},
          {QStringLiteral("searchPackageId"), manualSearch}};
}
} // namespace

QJsonObject RoStorePackageRecommendation::toJson() const {
  return QJsonObject{
      {QStringLiteral("packageId"), packageId},
      {QStringLiteral("componentCategory"), componentCategory},
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("installedVersion"), installedVersion},
      {QStringLiteral("availableVersion"), availableVersion},
      {QStringLiteral("reason"), reason},
      {QStringLiteral("userConfirmationRequired"), userConfirmationRequired},
      {QStringLiteral("compatibilityStatus"), compatibilityStatus},
      {QStringLiteral("availabilityStatus"), availabilityStatus},
      {QStringLiteral("handoffTarget"), handoffTarget},
      {QStringLiteral("packageSource"), packageSource},
      {QStringLiteral("repositoryId"), repositoryId},
      {QStringLiteral("architecture"), architecture},
      {QStringLiteral("architectureCompatibility"), architectureCompatibility},
      {QStringLiteral("distributionCompatibility"), distributionCompatibility},
      {QStringLiteral("verificationSource"), verificationSource},
      {QStringLiteral("verificationStatus"), verificationStatus},
      {QStringLiteral("canOpenPackage"), canOpenPackage()},
  };
}

QVariantMap RoStorePackageRecommendation::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject RoStoreHandoffBoundary::toJson() const {
  return QJsonObject{
      {QStringLiteral("available"), available},
      {QStringLiteral("launchAvailable"), launchAvailable},
      {QStringLiteral("navigationResponded"), navigationResponded},
      {QStringLiteral("contractVerified"), contractVerified},
      {QStringLiteral("contractVersion"), contractVersion},
      {QStringLiteral("capabilities"),
       QJsonArray::fromStringList(capabilities)},
      {QStringLiteral("target"), target},
      {QStringLiteral("status"), status},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap RoStoreHandoffBoundary::toVariantMap() const {
  return toJson().toVariantMap();
}

RoStoreClient::RoStoreClient(Adapter adapter) : m_adapter(std::move(adapter)) {}

const RoStoreClient &RoStoreClient::system() {
  static const RoStoreClient client({installed, launch, {}, {}, {}});
  return client;
}

bool RoStoreClient::validPackageId(const QString &id) {
  static const QRegularExpression pattern(
      QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9._+-]{0,127}\z)"));
  return pattern.match(id).hasMatch() && !id.contains(QStringLiteral("..")) &&
         id.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) != 0;
}

bool RoStoreClient::validRepositoryId(const QString &id) {
  static const QRegularExpression pattern(
      QStringLiteral(R"(\A[A-Za-z0-9][A-Za-z0-9._:-]{0,127}\z)"));
  return pattern.match(id).hasMatch() && !id.contains(QStringLiteral(".."));
}

bool RoStorePackageRecommendation::canOpenPackage() const {
  return RoStoreClient::validPackageId(packageId) &&
         verificationStatus == QStringLiteral("repository_match") &&
         !verificationSource.isEmpty() &&
         availabilityStatus == QStringLiteral("available") &&
         architectureCompatibility == QStringLiteral("supported") &&
         distributionCompatibility == QStringLiteral("supported") &&
         (repositoryId.isEmpty() ||
          RoStoreClient::validRepositoryId(repositoryId));
}

RoStoreHandoffBoundary RoStoreClient::boundary() const {
  RoStoreHandoffBoundary boundary;
  if (!m_adapter.installed || !m_adapter.installed()) {
    boundary.reason = QStringLiteral("Ro-Store is not installed.");
    return boundary;
  }

  boundary.launchAvailable = bool(m_adapter.launch);
  boundary.available = boundary.launchAvailable;
  boundary.status = QStringLiteral("launch_app_only");
  boundary.reason = QStringLiteral("Open Ro-Store and search by package name.");
  if (!m_adapter.discover)
    return boundary;

  const auto contract = m_adapter.discover();
  if (contract.result == Result::Unsupported)
    return boundary;
  if (contract.result == Result::TemporarilyUnavailable) {
    boundary.status = QStringLiteral("temporarily_unavailable");
    boundary.reason =
        QStringLiteral("Ro-Store navigation is temporarily unavailable.");
    return boundary;
  }
  if (contract.result != Result::Opened) {
    boundary.status = QStringLiteral("failed");
    boundary.reason = QStringLiteral("Ro-Store capability discovery failed.");
    return boundary;
  }

  boundary.navigationResponded = true;
  boundary.contractVersion = contract.version;
  if (contract.version != 1) {
    boundary.status = QStringLiteral("incompatible_contract");
    boundary.reason =
        QStringLiteral("Ro-Store navigation contract version is unsupported.");
    return boundary;
  }
  for (const auto &feature : contract.features) {
    if ((feature == QStringLiteral("open_package") && m_adapter.openPackage) ||
        (feature == QStringLiteral("open_search") && m_adapter.openSearch) ||
        feature == QStringLiteral("repository_hint"))
      if (!boundary.capabilities.contains(feature))
        boundary.capabilities.append(feature);
  }
  boundary.contractVerified = true;
  if (boundary.capabilities.contains(QStringLiteral("open_package"))) {
    boundary.status = QStringLiteral("package_handoff_supported");
    boundary.reason = QStringLiteral(
        "Ro-Store supports opening verified package recommendations.");
    boundary.available = true;
  }
  return boundary;
}

QVariantMap RoStoreClient::open(const RoStorePackageRecommendation &rec,
                                bool confirmed) const {
  return navigate(rec, confirmed, false);
}

QVariantMap RoStoreClient::search(const RoStorePackageRecommendation &rec,
                                  bool confirmed) const {
  return navigate(rec, confirmed, true);
}

QVariantMap RoStoreClient::navigate(const RoStorePackageRecommendation &rec,
                                    bool confirmed, bool search) const {
  if (!confirmed || !validPackageId(rec.packageId) ||
      (!rec.repositoryId.isEmpty() && !validRepositoryId(rec.repositoryId)))
    return outcome(
        QStringLiteral("rejected"),
        QStringLiteral(
            "A valid recommendation and explicit confirmation are required."));

  const auto state = boundary();
  if (state.status == QStringLiteral("not_installed"))
    return outcome(state.status, state.reason);

  const auto feature =
      search ? QStringLiteral("open_search") : QStringLiteral("open_package");
  const bool repositoryHint =
      state.capabilities.contains(QStringLiteral("repository_hint"));
  if (rec.canOpenPackage() && state.capabilities.contains(feature) &&
      (rec.repositoryId.isEmpty() || repositoryHint)) {
    const auto result = (search ? m_adapter.openSearch : m_adapter.openPackage)(
        rec.packageId, rec.repositoryId);
    if (result == Result::Opened)
      return outcome(QStringLiteral("opened"),
                     QStringLiteral("Ro-Store opened the requested view."),
                     true);
    if (result == Result::TemporarilyUnavailable)
      return outcome(QStringLiteral("temporarily_unavailable"),
                     QStringLiteral("Ro-Store did not respond in time."), false,
                     rec.packageId);
    if (result == Result::InvalidArgument || result == Result::NotFound)
      return outcome(
          result == Result::NotFound ? QStringLiteral("not_found")
                                     : QStringLiteral("invalid_argument"),
          QStringLiteral("Ro-Store could not open the requested view."), false,
          rec.packageId);
    if (result == Result::Failed)
      return outcome(
          QStringLiteral("failed"),
          QStringLiteral("Ro-Store could not open the requested view."), false,
          rec.packageId);
  }

  if (m_adapter.launch && m_adapter.launch())
    return outcome(
        QStringLiteral("launched"),
        QStringLiteral(
            "Ro-Store launch requested. Search for '%1' in Ro-Store.")
            .arg(rec.packageId),
        true, rec.packageId);
  return outcome(QStringLiteral("failed"),
                 QStringLiteral("Failed to launch Ro-Store."), false,
                 rec.packageId);
}

} // namespace RoControl
