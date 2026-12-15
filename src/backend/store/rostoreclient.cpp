#include "rostoreclient.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QMutex>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtConcurrentRun>
#include <atomic>
#include <climits>
#include <memory>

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

bool canActivateStore() {
#ifdef Q_OS_UNIX
  return getuid() != 0 && geteuid() != 0;
#else
  return true;
#endif
}

bool launch() {
  if (!canActivateStore())
    return false;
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

using Result = RoStoreClient::Result;

const QString service = QStringLiteral("org.projectro.RoStore");
const QString navigationPath =
    QStringLiteral("/org/projectro/RoStore/Navigation");
const QString navigation = QStringLiteral("org.projectro.RoStore.Navigation1");
const QString busService = QStringLiteral("org.freedesktop.DBus");
constexpr int discoveryTimeoutMs = 1500;
// The server allows up to 20 seconds for repository-backed navigation.
constexpr int navigationTimeoutMs = 22000;

Result replyError(const QDBusMessage &reply, bool discovery = false) {
  const auto name = reply.errorName();
  const auto prefix = navigation + QStringLiteral(".Error.");
  if (name == prefix + QStringLiteral("InvalidArgument"))
    return Result::InvalidArgument;
  if (name == prefix + QStringLiteral("NotFound"))
    return Result::NotFound;
  if (name == prefix + QStringLiteral("Unsupported"))
    return Result::Unsupported;
  if (name == prefix + QStringLiteral("TemporarilyUnavailable"))
    return Result::TemporarilyUnavailable;

  if (name == QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner"))
    return Result::TemporarilyUnavailable;

  switch (QDBusError(reply).type()) {
  case QDBusError::UnknownMethod:
  case QDBusError::UnknownInterface:
  case QDBusError::UnknownObject:
    return discovery ? Result::Unsupported : Result::Failed;
  case QDBusError::ServiceUnknown:
    return discovery ? Result::Unsupported : Result::TemporarilyUnavailable;
  case QDBusError::Disconnected:
  case QDBusError::NoReply:
  case QDBusError::Timeout:
  case QDBusError::TimedOut:
    return Result::TemporarilyUnavailable;
  default:
    return Result::Failed;
  }
}

// One connection and one unique service owner per operation. A new operation
// can reconnect after a bus restart and negotiates with the current service.
class NavigationSession {
public:
  explicit NavigationSession(bool activate)
      : m_activate(activate),
        m_connectionName(
            QStringLiteral("ro-control-navigation-%1").arg(++s_nextConnection)),
        m_bus(QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                            m_connectionName)),
        m_ownerWatcher(service, m_bus,
                       QDBusServiceWatcher::WatchForOwnerChange) {
    QObject::connect(
        &m_ownerWatcher, &QDBusServiceWatcher::serviceOwnerChanged,
        &m_ownerWatcher,
        [this](const QString &, const QString &oldOwner, const QString &) {
          if (!m_owner.isEmpty() && oldOwner == m_owner)
            m_ownerLost = true;
        });
  }

  ~NavigationSession() { QDBusConnection::disconnectFromBus(m_connectionName); }

  bool available() {
    if (!m_bus.isConnected())
      return installed();
    m_owner = owner();
    if (!m_owner.isEmpty() || installed())
      return true;
    const QDBusReply<QStringList> names =
        busCall(QStringLiteral("ListActivatableNames"));
    return names.isValid() && names.value().contains(service);
  }

  RoStoreClient::Capabilities discover() {
    if (m_owner.isEmpty()) {
      if (!m_bus.isConnected() || !m_activate || !canActivateStore())
        return {};
      // Allow D-Bus activation only for a confirmed handoff. Do not use the
      // unpinned capability reply to authorize navigation.
      const auto activation =
          navigationCall(service, QStringLiteral("GetCapabilities"), {}, true,
                         navigationTimeoutMs);
      if (activation.type() == QDBusMessage::ErrorMessage)
        return {replyError(activation, true), 0, {}};
      m_owner = owner();
      if (m_owner.isEmpty())
        return {Result::TemporarilyUnavailable, 0, {}};
    }

    const auto reply =
        navigationCall(m_owner, QStringLiteral("GetCapabilities"), {}, false,
                       discoveryTimeoutMs);
    if (!isCurrentOwner())
      return {Result::TemporarilyUnavailable, 0, {}};
    if (reply.type() == QDBusMessage::ErrorMessage)
      return {replyError(reply, true), 0, {}};
    if (reply.type() != QDBusMessage::ReplyMessage ||
        reply.signature() != QStringLiteral("uas"))
      return {Result::Failed, 0, {}};
    const QDBusPendingReply<uint, QStringList> capabilities(reply);
    const auto version = capabilities.argumentAt<0>();
    return {Result::Opened, int(qMin(version, uint(INT_MAX))),
            capabilities.argumentAt<1>()};
  }

  Result open(const QString &method, const QString &id, const QString &repo) {
    if (!isCurrentOwner())
      return Result::TemporarilyUnavailable;
    const auto reply =
        navigationCall(m_owner, method, {id, repo}, false, navigationTimeoutMs);
    if (!isCurrentOwner())
      return Result::TemporarilyUnavailable;
    if (reply.type() == QDBusMessage::ErrorMessage)
      return replyError(reply);
    return reply.type() == QDBusMessage::ReplyMessage &&
                   reply.arguments().isEmpty()
               ? Result::Opened
               : Result::Failed;
  }

private:
  QDBusMessage call(QDBusMessage request, bool activate, int timeout) const {
    request.setAutoStartService(activate);
    QDBusPendingCallWatcher pending(m_bus.asyncCall(request, timeout));
    if (!pending.isFinished()) {
      QEventLoop loop;
      QObject::connect(&pending, &QDBusPendingCallWatcher::finished, &loop,
                       &QEventLoop::quit);
      loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    return pending.reply();
  }

  QDBusMessage busCall(const QString &method,
                       const QVariantList &arguments = {}) const {
    auto request = QDBusMessage::createMethodCall(
        busService, QStringLiteral("/org/freedesktop/DBus"), busService,
        method);
    request.setArguments(arguments);
    return call(request, false, discoveryTimeoutMs);
  }

  QDBusMessage navigationCall(const QString &destination, const QString &method,
                              const QVariantList &arguments, bool activate,
                              int timeout) const {
    auto request = QDBusMessage::createMethodCall(destination, navigationPath,
                                                  navigation, method);
    request.setArguments(arguments);
    return call(request, activate, timeout);
  }

  QString owner() const {
    const QDBusReply<QString> reply =
        busCall(QStringLiteral("GetNameOwner"), {service});
    return reply.isValid() ? reply.value() : QString{};
  }

  bool isCurrentOwner() const {
    return !m_ownerLost && !m_owner.isEmpty() && owner() == m_owner &&
           !m_ownerLost;
  }

  inline static std::atomic_uint64_t s_nextConnection{0};
  bool m_activate;
  QString m_connectionName;
  QDBusConnection m_bus;
  QDBusServiceWatcher m_ownerWatcher;
  QString m_owner;
  bool m_ownerLost = false;
};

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
  static const RoStoreClient client = [] {
    RoStoreClient client;
    client.m_useSessionBus = true;
    return client;
  }();
  return client;
}

RoStoreClient::Adapter RoStoreClient::sessionAdapter(bool activate) const {
  const auto session = std::make_shared<NavigationSession>(activate);
  return {[session] { return session->available(); }, launch,
          [session] { return session->discover(); },
          [session](const QString &id, const QString &repo) {
            return session->open(QStringLiteral("OpenPackage"), id, repo);
          },
          [session](const QString &id, const QString &repo) {
            return session->open(QStringLiteral("OpenSearch"), id, repo);
          }};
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
  if (m_useSessionBus)
    return RoStoreClient(sessionAdapter(false)).boundary();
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

QVariantMap
RoStoreClient::openInBackground(const RoStorePackageRecommendation &rec,
                                bool confirmed, QObject *context,
                                Completion completed) const {
  const auto pending =
      outcome(QStringLiteral("pending"), QStringLiteral("Opening Ro-Store…"));
  const auto taskName = QStringLiteral("ro-store-handoff");
  if (context->findChild<QObject *>(taskName, Qt::FindDirectChildrenOnly))
    return pending;

  auto *watcher = new QFutureWatcher<QVariantMap>(context);
  watcher->setObjectName(taskName);
  QObject::connect(watcher, &QFutureWatcher<QVariantMap>::finished, context,
                   [watcher, completed = std::move(completed)] {
                     const auto result = watcher->result();
                     watcher->setObjectName({});
                     watcher->deleteLater();
                     completed(result);
                   });
  watcher->setFuture(QtConcurrent::run([client = *this, rec, confirmed] {
    return client.open(rec, confirmed);
  }));
  return pending;
}

QVariantMap RoStoreClient::navigate(const RoStorePackageRecommendation &rec,
                                    bool confirmed, bool search) const {
  if (!confirmed || !validPackageId(rec.packageId) ||
      (!rec.repositoryId.isEmpty() && !validRepositoryId(rec.repositoryId)))
    return outcome(
        QStringLiteral("rejected"),
        QStringLiteral(
            "A valid recommendation and explicit confirmation are required."));

  if (m_useSessionBus)
    return RoStoreClient(sessionAdapter(rec.canOpenPackage()))
        .navigate(rec, confirmed, search);

  const auto state = boundary();
  if (state.status == QStringLiteral("not_installed"))
    return outcome(state.status, state.reason);

  if (rec.canOpenPackage() &&
      (state.status == QStringLiteral("temporarily_unavailable") ||
       state.status == QStringLiteral("failed")))
    return outcome(state.status, state.reason, false, rec.packageId);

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
