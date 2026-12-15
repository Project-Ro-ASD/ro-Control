#include "applicationprofilemanager.h"

#include "monitor/processmonitor.h"

#include <QDBusArgument>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QXmlStreamReader>

#include <algorithm>
#include <memory>

#if defined(Q_OS_LINUX)
#include <unistd.h>
#endif

namespace RoControl {
namespace {

const auto kPpdService = QStringLiteral("org.freedesktop.UPower.PowerProfiles");
const auto kPpdPath = QStringLiteral("/org/freedesktop/UPower/PowerProfiles");
const auto kDBusService = QStringLiteral("org.freedesktop.DBus");
const auto kDBusPath = QStringLiteral("/org/freedesktop/DBus");
const auto kPropertiesIface = QStringLiteral("org.freedesktop.DBus.Properties");
const auto kIntrospectIface =
    QStringLiteral("org.freedesktop.DBus.Introspectable");
const auto kLogin1Service = QStringLiteral("org.freedesktop.login1");
const auto kLogin1Path = QStringLiteral("/org/freedesktop/login1");
const auto kLogin1ManagerIface =
    QStringLiteral("org.freedesktop.login1.Manager");
constexpr int kDBusTimeoutMs = 3000;

QList<QVariantMap> decodeVariantMapArray(const QVariant &raw) {
  QList<QVariantMap> out;
  if (raw.metaType() == QMetaType::fromType<QDBusArgument>()) {
    out = qdbus_cast<QList<QVariantMap>>(raw.value<QDBusArgument>());
    return out;
  }
  for (const auto &item : raw.toList()) {
    if (item.metaType() == QMetaType::fromType<QDBusArgument>()) {
      QVariantMap map;
      item.value<QDBusArgument>() >> map;
      out.append(map);
    } else {
      out.append(item.toMap());
    }
  }
  return out;
}

bool readStatStartTime(const QString &procRoot, int pid, qint64 &outTicks) {
  QFile statFile(QStringLiteral("%1/%2/stat").arg(procRoot).arg(pid));
  if (!statFile.open(QIODevice::ReadOnly))
    return false;
  const QByteArray raw = statFile.read(4096);
  const int closeParen = raw.lastIndexOf(')');
  if (closeParen < 0 || closeParen + 2 >= raw.size())
    return false;
  const QList<QByteArray> afterComm = raw.mid(closeParen + 2).split(' ');
  // Field 22 in /proc/<pid>/stat is index 19 after "(comm) ".
  if (afterComm.size() <= 19)
    return false;
  bool ok = false;
  const qint64 ticks = afterComm.at(19).trimmed().toLongLong(&ok);
  if (!ok || ticks <= 0)
    return false;
  outTicks = ticks;
  return true;
}

bool isOwnedByEffectiveUser(const QString &procRoot, int pid) {
  QFile uidOverride(QStringLiteral("%1/%2/uid").arg(procRoot).arg(pid));
  if (uidOverride.open(QIODevice::ReadOnly)) {
    bool ok = false;
    const uint simulatedUid = uidOverride.read(64).trimmed().toUInt(&ok);
#if defined(Q_OS_LINUX)
    return ok && simulatedUid == static_cast<uint>(geteuid());
#else
    return ok && simulatedUid == 0U;
#endif
  }
#if defined(Q_OS_LINUX)
  const QFileInfo entry(QStringLiteral("%1/%2").arg(procRoot).arg(pid));
  return entry.exists() && entry.ownerId() == static_cast<uint>(geteuid());
#else
  Q_UNUSED(procRoot);
  Q_UNUSED(pid);
  return true;
#endif
}

QHash<QString, QString> readBoundedEnviron(const QString &procRoot, int pid) {
  QHash<QString, QString> env;
  QFile file(QStringLiteral("%1/%2/environ").arg(procRoot).arg(pid));
  if (!file.open(QIODevice::ReadOnly))
    return env;
  const QByteArray raw = file.read(65536);
  for (const QByteArray &entry : raw.split('\0')) {
    const int eq = entry.indexOf('=');
    if (eq <= 0)
      continue;
    env.insert(QString::fromUtf8(entry.left(eq)),
               QString::fromUtf8(entry.mid(eq + 1)));
  }
  return env;
}

QString readBoundedText(const QString &path, qint64 maxBytes = 8192) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    return {};
  QByteArray raw = file.read(maxBytes);
  for (char &ch : raw) {
    if (ch == '\0')
      ch = ' ';
  }
  return QString::fromUtf8(raw).trimmed();
}

int profilePriorityRank(const QString &profile) {
  if (profile == QStringLiteral("power-saver"))
    return 3;
  if (profile == QStringLiteral("performance"))
    return 2;
  if (profile == QStringLiteral("balanced"))
    return 1;
  return 0;
}

QString unescapeSystemdUnitToken(const QString &token) {
  QString out;
  out.reserve(token.size());
  for (int i = 0; i < token.size(); ++i) {
    if (token.at(i) == QLatin1Char('\\') && i + 3 < token.size() &&
        token.at(i + 1) == QLatin1Char('x')) {
      bool ok = false;
      const int byte = token.mid(i + 2, 2).toInt(&ok, 16);
      if (ok && byte > 0 && byte < 128) {
        out.append(QLatin1Char(static_cast<char>(byte)));
        i += 3;
        continue;
      }
    }
    out.append(token.at(i));
  }
  return out;
}

std::unique_ptr<QSettings> openProfileSettings(const QString &overridePath) {
  if (!overridePath.isEmpty())
    return std::make_unique<QSettings>(overridePath, QSettings::IniFormat);
  return std::make_unique<QSettings>();
}

} // namespace

QVariantMap
ApplicationProfileManager::ProcessApplicationIdentity::toVariantMap() const {
  return {{QStringLiteral("identityVerified"), identityVerified},
          {QStringLiteral("ownedByCurrentUser"), ownedByCurrentUser},
          {QStringLiteral("appId"), appId},
          {QStringLiteral("displayName"), displayName},
          {QStringLiteral("sourceKind"), sourceKind},
          {QStringLiteral("evidenceSource"), evidenceSource},
          {QStringLiteral("steamAppId"), steamAppId},
          {QStringLiteral("runtimeHint"), runtimeHint}};
}

QVariantMap ApplicationProfileManager::Rule::toVariantMap(
    const QStringList &supportedProfiles, bool holdCapable) const {
  const QString mapped =
      mapIntentToProviderProfile(intent, customProviderProfile);
  const bool noHoldIntent = intent == QStringLiteral("system_default");
  const bool supported = noHoldIntent || (holdCapable && !mapped.isEmpty() &&
                                          supportedProfiles.contains(mapped));
  return {{QStringLiteral("appId"), appId},
          {QStringLiteral("displayName"),
           displayName.isEmpty() ? appId : displayName},
          {QStringLiteral("intent"), intent},
          {QStringLiteral("customProviderProfile"), customProviderProfile},
          {QStringLiteral("requestedProviderProfile"), mapped},
          {QStringLiteral("providerSupported"), supported},
          {QStringLiteral("userApproved"), userApproved},
          {QStringLiteral("autoApply"), autoApply},
          {QStringLiteral("allowOnBattery"), allowOnBattery},
          {QStringLiteral("persistence"), QStringLiteral("user_preference")}};
}

ApplicationProfileManager::ApplicationProfileManager(QObject *parent,
                                                     QDBusConnection bus,
                                                     QString settingsFilePath,
                                                     QString procRoot,
                                                     HoldMode holdMode)
    : QObject(parent), m_bus(std::move(bus)), m_watcher(this),
      m_settingsFilePath(std::move(settingsFilePath)),
      m_procRoot(procRoot.isEmpty() ? QStringLiteral("/proc")
                                    : std::move(procRoot)),
      m_holdMode(holdMode) {
  m_watcher.setConnection(m_bus);
  m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
  connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this](const QString &serviceName, const QString &,
                 const QString &newOwner) {
            if (serviceName != kPpdService)
              return;
            ++m_ownerGeneration;
            const bool hadActiveHolds = !m_ownedHolds.isEmpty();
            m_ownedHolds.clear();
            m_providerHoldsRaw.clear();
            m_externalHoldCount = 0;
            m_conflictActive = false;
            m_readbackMismatch = false;
            m_introspectedHoldMethod = false;
            if (newOwner.isEmpty()) {
              m_providerOwner.clear();
              m_providerId.clear();
              m_providerAvailable = false;
              m_holdSupported = false;
              m_activeSystemProfile.clear();
              m_supportedProviderProfiles.clear();
              if (hadActiveHolds) {
                m_unexpectedReleaseObserved = true;
                setOperationOutcome(QStringLiteral("provider_disconnected"));
              }
              emit stateChanged();
              emit diagnosticsUpdated();
              return;
            }
            m_providerOwner = newOwner;
            queryOwnerAndProperties(m_ownerGeneration);
          });
}

ApplicationProfileManager::~ApplicationProfileManager() = default;

void ApplicationProfileManager::ensurePreferencesLoaded() const {
  if (m_preferencesLoaded)
    return;
  m_preferencesLoaded = true;
  auto settings = openProfileSettings(m_settingsFilePath);
  settings->beginGroup(QStringLiteral("ApplicationProfiles"));
  m_autoApplyEnabled =
      holdActionsEnabled() &&
      settings->value(QStringLiteral("autoApplyEnabled"), false).toBool();
  m_acOnlyPerformance =
      settings->value(QStringLiteral("acOnlyPerformance"), true).toBool();
  const QByteArray rawJson =
      settings->value(QStringLiteral("rulesJson")).toByteArray();
  settings->endGroup();
  if (rawJson.isEmpty())
    return;
  const QJsonDocument doc = QJsonDocument::fromJson(rawJson);
  if (!doc.isArray())
    return;
  for (const QJsonValue &val : doc.array()) {
    const QJsonObject obj = val.toObject();
    const QString id = obj.value(QStringLiteral("appId")).toString().trimmed();
    if (!isValidVerifiedAppId(id))
      continue;
    Rule rule;
    rule.appId = id;
    rule.displayName =
        obj.value(QStringLiteral("displayName")).toString().trimmed();
    rule.intent = obj.value(QStringLiteral("intent"))
                      .toString(QStringLiteral("system_default"));
    rule.customProviderProfile =
        obj.value(QStringLiteral("customProviderProfile")).toString();
    rule.userApproved = obj.value(QStringLiteral("userApproved")).toBool(false);
    rule.autoApply = obj.value(QStringLiteral("autoApply")).toBool(false);
    rule.allowOnBattery =
        obj.value(QStringLiteral("allowOnBattery")).toBool(false);
    m_rules.insert(id, rule);
  }
}

bool ApplicationProfileManager::savePreferences() const {
  ensurePreferencesLoaded();
  QJsonArray rulesArray;
  QStringList keys = m_rules.keys();
  keys.sort();
  for (const QString &key : keys) {
    const Rule &rule = m_rules[key];
    QJsonObject obj;
    obj.insert(QStringLiteral("appId"), rule.appId);
    obj.insert(QStringLiteral("displayName"), rule.displayName);
    obj.insert(QStringLiteral("intent"), rule.intent);
    obj.insert(QStringLiteral("customProviderProfile"),
               rule.customProviderProfile);
    obj.insert(QStringLiteral("userApproved"), rule.userApproved);
    obj.insert(QStringLiteral("autoApply"), rule.autoApply);
    obj.insert(QStringLiteral("allowOnBattery"), rule.allowOnBattery);
    rulesArray.append(obj);
  }
  auto settings = openProfileSettings(m_settingsFilePath);
  settings->beginGroup(QStringLiteral("ApplicationProfiles"));
  settings->setValue(QStringLiteral("autoApplyEnabled"), m_autoApplyEnabled);
  settings->setValue(QStringLiteral("acOnlyPerformance"), m_acOnlyPerformance);
  settings->setValue(QStringLiteral("rulesJson"),
                     QJsonDocument(rulesArray).toJson(QJsonDocument::Compact));
  settings->endGroup();
  settings->sync();
  return settings->status() == QSettings::NoError;
}

bool ApplicationProfileManager::autoApplyEnabled() const {
  ensurePreferencesLoaded();
  return m_autoApplyEnabled;
}

void ApplicationProfileManager::setAutoApplyEnabled(bool enabled) {
  if (!holdActionsEnabled())
    return;
  ensurePreferencesLoaded();
  if (m_autoApplyEnabled == enabled)
    return;
  m_autoApplyEnabled = enabled;
  savePreferences();
  emit preferencesChanged();
  if (enabled) {
    ensureBusSubscriptions();
    if (!m_providerAvailable)
      refreshProvider();
    else
      evaluateAutoHoldsForInventory();
  }
}

bool ApplicationProfileManager::acOnlyPerformance() const {
  ensurePreferencesLoaded();
  return m_acOnlyPerformance;
}

void ApplicationProfileManager::setAcOnlyPerformance(bool acOnly) {
  ensurePreferencesLoaded();
  if (m_acOnlyPerformance == acOnly)
    return;
  m_acOnlyPerformance = acOnly;
  savePreferences();
  emit preferencesChanged();
  if (acOnly && m_onBattery) {
    const auto holds = m_ownedHolds.values();
    for (const auto &hold : holds) {
      if (hold.requestedProfile == QStringLiteral("performance") &&
          !hold.allowOnBattery)
        releaseCookie(hold, QStringLiteral("released_on_battery"));
    }
  }
}

QVariantList ApplicationProfileManager::availableIntents() const {
  return {
      QVariantMap{{QStringLiteral("id"), QStringLiteral("system_default")},
                  {QStringLiteral("providerProfile"), QString()}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("balanced")},
          {QStringLiteral("providerProfile"), QStringLiteral("balanced")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("gaming")},
          {QStringLiteral("providerProfile"), QStringLiteral("performance")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("performance")},
          {QStringLiteral("providerProfile"), QStringLiteral("performance")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("development")},
          {QStringLiteral("providerProfile"), QStringLiteral("balanced")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("power_saver")},
          {QStringLiteral("providerProfile"), QStringLiteral("power-saver")}},
      QVariantMap{
          {QStringLiteral("id"), QStringLiteral("ai_workload")},
          {QStringLiteral("providerProfile"), QStringLiteral("performance")}},
      QVariantMap{{QStringLiteral("id"), QStringLiteral("custom")},
                  {QStringLiteral("providerProfile"), QString()}},
  };
}

QString ApplicationProfileManager::mapIntentToProviderProfile(
    const QString &intent, const QString &customProfile) {
  if (intent == QStringLiteral("system_default"))
    return {};
  if (intent == QStringLiteral("balanced") ||
      intent == QStringLiteral("development"))
    return QStringLiteral("balanced");
  if (intent == QStringLiteral("gaming") ||
      intent == QStringLiteral("performance") ||
      intent == QStringLiteral("ai_workload"))
    return QStringLiteral("performance");
  if (intent == QStringLiteral("power_saver"))
    return QStringLiteral("power-saver");
  if (intent == QStringLiteral("custom")) {
    if (customProfile == QStringLiteral("power-saver") ||
        customProfile == QStringLiteral("balanced") ||
        customProfile == QStringLiteral("performance"))
      return customProfile;
  }
  return {};
}

bool ApplicationProfileManager::isValidVerifiedAppId(const QString &appId) {
  static const QRegularExpression steamRe(
      QStringLiteral("^steam:app:[1-9][0-9]{0,9}$"));
  static const QRegularExpression flatpakRe(
      QStringLiteral("^flatpak:[A-Za-z0-9_]+(\\.[A-Za-z0-9_-]+){2,}$"));
  static const QRegularExpression desktopRe(
      QStringLiteral("^desktop:[A-Za-z0-9_][A-Za-z0-9_.-]{1,127}$"));
  return steamRe.match(appId).hasMatch() || flatpakRe.match(appId).hasMatch() ||
         desktopRe.match(appId).hasMatch();
}

ApplicationProfileManager::ProcessApplicationIdentity
ApplicationProfileManager::inspectProcessIdentity(int pid,
                                                  qint64 startTimeTicks,
                                                  const QString &fallbackName,
                                                  const QString &procRoot) {
  ProcessApplicationIdentity result;
  result.displayName = fallbackName;
  if (pid <= 0 || startTimeTicks <= 0)
    return result;

  qint64 observedTicks = 0;
  if (!readStatStartTime(procRoot, pid, observedTicks) ||
      observedTicks != startTimeTicks)
    return result;

  result.ownedByCurrentUser = isOwnedByEffectiveUser(procRoot, pid);
  if (!result.ownedByCurrentUser)
    return result;

  const auto env = readBoundedEnviron(procRoot, pid);
  const QString cmdline =
      readBoundedText(QStringLiteral("%1/%2/cmdline").arg(procRoot).arg(pid));
  const QString cgroup =
      readBoundedText(QStringLiteral("%1/%2/cgroup").arg(procRoot).arg(pid));

  const bool protonEvidence =
      env.contains(QStringLiteral("STEAM_COMPAT_DATA_PATH")) ||
      env.contains(QStringLiteral("PROTON_VERSION")) ||
      cmdline.contains(QStringLiteral("proton"), Qt::CaseInsensitive) ||
      cmdline.contains(QStringLiteral("wine"), Qt::CaseInsensitive);
  const bool wineEvidence = protonEvidence ||
                            env.contains(QStringLiteral("WINEPREFIX")) ||
                            env.contains(QStringLiteral("WINELOADER"));
  if (protonEvidence)
    result.runtimeHint = QStringLiteral("proton");
  else if (wineEvidence)
    result.runtimeHint = QStringLiteral("wine");

  static const QRegularExpression digitsRe(QStringLiteral("^[1-9][0-9]{0,9}$"));
  QString steamId = env.value(QStringLiteral("SteamAppId")).trimmed();
  if (!digitsRe.match(steamId).hasMatch())
    steamId = env.value(QStringLiteral("STEAM_COMPAT_APP_ID")).trimmed();
  if (digitsRe.match(steamId).hasMatch()) {
    result.identityVerified = true;
    result.steamAppId = steamId;
    result.appId = QStringLiteral("steam:app:%1").arg(steamId);
    result.sourceKind = protonEvidence ? QStringLiteral("proton_game")
                                       : QStringLiteral("steam_game");
    result.evidenceSource = protonEvidence
                                ? QStringLiteral("steam_compat_app_id+proton")
                                : QStringLiteral("steam_app_id");
    if (result.displayName.isEmpty())
      result.displayName = QStringLiteral("Steam App %1").arg(steamId);
    return result;
  }

  static const QRegularExpression flatpakIdRe(
      QStringLiteral("^[A-Za-z0-9_]+(\\.[A-Za-z0-9_-]+){2,}$"));
  QString flatpakId = env.value(QStringLiteral("FLATPAK_ID")).trimmed();
  if (!flatpakIdRe.match(flatpakId).hasMatch()) {
    static const QRegularExpression cgroupFlatpakRe(
        QStringLiteral("app-flatpak-([A-Za-z0-9_]+(?:\\.[A-Za-z0-9_-]+){2,})-["
                       "0-9a-f]+\\.scope"));
    const auto match = cgroupFlatpakRe.match(cgroup);
    if (match.hasMatch())
      flatpakId = match.captured(1);
  }
  if (flatpakIdRe.match(flatpakId).hasMatch()) {
    result.identityVerified = true;
    result.appId = QStringLiteral("flatpak:%1").arg(flatpakId);
    result.sourceKind = QStringLiteral("flatpak_app");
    result.evidenceSource = QStringLiteral("flatpak_id");
    if (result.displayName.isEmpty())
      result.displayName = flatpakId.section(QLatin1Char('.'), -1);
    return result;
  }

  const QString gioDesktop =
      env.value(QStringLiteral("GIO_LAUNCHED_DESKTOP_FILE")).trimmed();
  const QString gioPid =
      env.value(QStringLiteral("GIO_LAUNCHED_DESKTOP_FILE_PID")).trimmed();
  if (!gioDesktop.isEmpty() && gioPid == QString::number(pid)) {
    QString base = QFileInfo(gioDesktop).fileName();
    if (base.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive))
      base.chop(8);
    const QString candidateId = QStringLiteral("desktop:%1").arg(base);
    if (isValidVerifiedAppId(candidateId)) {
      result.identityVerified = true;
      result.appId = candidateId;
      result.sourceKind = QStringLiteral("desktop_app");
      result.evidenceSource = QStringLiteral("gio_desktop_file_pid");
      if (result.displayName.isEmpty())
        result.displayName = base;
      return result;
    }
  }

  static const QRegularExpression systemdAppUnitRe(QStringLiteral(
      "/(?:app-(?:gnome|KDE)-|app-)([A-Za-z0-9_\\\\.-]+?)(?:@[A-Za-z0-9_.-]+\\."
      "service|-[0-9a-f]{4,}\\.scope)(?:$|\\s|/)"));
  const auto unitMatch = systemdAppUnitRe.match(cgroup);
  if (unitMatch.hasMatch()) {
    QString unitApp = unescapeSystemdUnitToken(unitMatch.captured(1));
    if (unitApp.endsWith(QStringLiteral(".desktop"), Qt::CaseInsensitive))
      unitApp.chop(8);
    if (!unitApp.startsWith(QStringLiteral("flatpak-"))) {
      const QString candidateId = QStringLiteral("desktop:%1").arg(unitApp);
      if (isValidVerifiedAppId(candidateId)) {
        result.identityVerified = true;
        result.appId = candidateId;
        result.sourceKind = QStringLiteral("desktop_app");
        result.evidenceSource = QStringLiteral("systemd_user_app_scope");
        if (result.displayName.isEmpty())
          result.displayName = unitApp;
        return result;
      }
    }
  }

  if (wineEvidence) {
    result.sourceKind = QStringLiteral("wine_unverified");
    result.evidenceSource = QStringLiteral("wine_runtime_without_app_id");
  } else {
    result.sourceKind = QStringLiteral("process_only");
    result.evidenceSource = QStringLiteral("process_name_only");
  }
  return result;
}

bool ApplicationProfileManager::verifyProcIdentity(
    int pid, qint64 expectedStartTimeTicks) const {
  if (pid <= 0 || expectedStartTimeTicks <= 0)
    return false;
  if (m_procRoot == QStringLiteral("/proc"))
    return ProcessMonitor::verifyIdentity(pid, expectedStartTimeTicks) &&
           isOwnedByEffectiveUser(m_procRoot, pid);
  qint64 currentTicks = 0;
  return readStatStartTime(m_procRoot, pid, currentTicks) &&
         currentTicks == expectedStartTimeTicks &&
         isOwnedByEffectiveUser(m_procRoot, pid);
}

QVariantMap
ApplicationProfileManager::describeProcess(int pid, qint64 startTimeTicks,
                                           const QString &processName) {
  ensurePreferencesLoaded();
  if (pid <= 0 || startTimeTicks <= 0)
    return ProcessApplicationIdentity{}.toVariantMap();
  const QPair<int, qint64> key{pid, startTimeTicks};
  ProcessApplicationIdentity identity;
  const auto cached = m_identityCache.constFind(key);
  if (cached != m_identityCache.cend() &&
      verifyProcIdentity(pid, startTimeTicks)) {
    identity = cached.value();
  } else {
    identity =
        inspectProcessIdentity(pid, startTimeTicks, processName, m_procRoot);
    if (identity.ownedByCurrentUser)
      m_identityCache.insert(key, identity);
  }
  auto map = identity.toVariantMap();
  if (identity.identityVerified) {
    if (!m_discoveredByAppId.contains(identity.appId)) {
      m_discoveredByAppId.insert(identity.appId, identity);
      emit inventoryChanged();
    }
    if (m_rules.contains(identity.appId)) {
      map.insert(QStringLiteral("hasRule"), true);
      map.insert(
          QStringLiteral("rule"),
          m_rules.value(identity.appId)
              .toVariantMap(m_supportedProviderProfiles, m_holdSupported));
    } else {
      map.insert(QStringLiteral("hasRule"), false);
    }
    bool activeHold = false;
    for (const auto &hold : m_ownedHolds) {
      if (hold.appId == identity.appId) {
        activeHold = true;
        break;
      }
    }
    map.insert(QStringLiteral("hasOwnedHold"), activeHold);
  }
  return map;
}

QVariantList ApplicationProfileManager::discoveredApplications() const {
  ensurePreferencesLoaded();
  QVariantList out;
  QStringList ids = m_discoveredByAppId.keys();
  for (auto it = m_rules.cbegin(); it != m_rules.cend(); ++it) {
    if (!ids.contains(it.key()))
      ids.append(it.key());
  }
  ids.sort();
  for (const QString &id : ids) {
    QVariantMap row;
    if (m_discoveredByAppId.contains(id)) {
      row = m_discoveredByAppId.value(id).toVariantMap();
    } else {
      const Rule &rule = m_rules.value(id);
      row = {{QStringLiteral("identityVerified"), true},
             {QStringLiteral("appId"), id},
             {QStringLiteral("displayName"),
              rule.displayName.isEmpty() ? id : rule.displayName},
             {QStringLiteral("sourceKind"),
              id.startsWith(QStringLiteral("steam:"))
                  ? QStringLiteral("steam_game")
              : id.startsWith(QStringLiteral("flatpak:"))
                  ? QStringLiteral("flatpak_app")
                  : QStringLiteral("desktop_app")},
             {QStringLiteral("evidenceSource"), QStringLiteral("saved_rule")}};
    }
    row.insert(QStringLiteral("hasRule"), m_rules.contains(id));
    if (m_rules.contains(id))
      row.insert(QStringLiteral("rule"),
                 m_rules.value(id).toVariantMap(m_supportedProviderProfiles,
                                                m_holdSupported));
    out.append(row);
  }
  return out;
}

QVariantList ApplicationProfileManager::profileRules() const {
  ensurePreferencesLoaded();
  QVariantList list;
  QStringList keys = m_rules.keys();
  keys.sort();
  for (const QString &key : keys) {
    list.append(m_rules.value(key).toVariantMap(m_supportedProviderProfiles,
                                                m_holdSupported));
  }
  return list;
}

QVariantList ApplicationProfileManager::activeHolds() const {
  QVariantList list;
  QSet<QString> ownedApps;
  QList<uint> cookies = m_ownedHolds.keys();
  std::sort(cookies.begin(), cookies.end());
  for (uint cookie : cookies) {
    const OwnedHold &hold = m_ownedHolds.value(cookie);
    ownedApps.insert(hold.appId);
    list.append(QVariantMap{
        {QStringLiteral("cookie"), cookie},
        {QStringLiteral("appId"), hold.appId},
        {QStringLiteral("displayName"),
         hold.displayName.isEmpty() ? hold.appId : hold.displayName},
        {QStringLiteral("intent"), hold.intent},
        {QStringLiteral("profile"), hold.requestedProfile},
        {QStringLiteral("pid"), hold.pid},
        {QStringLiteral("ownedByRoControl"), true}});
  }
  for (const QVariant &item : m_providerHoldsRaw) {
    const QVariantMap entry = item.toMap();
    const QString appId =
        entry.value(QStringLiteral("ApplicationId")).toString();
    if (ownedApps.contains(appId))
      continue;
    list.append(
        QVariantMap{{QStringLiteral("cookie"), 0U},
                    {QStringLiteral("appId"), appId},
                    {QStringLiteral("displayName"),
                     appId.isEmpty() ? QStringLiteral("external") : appId},
                    {QStringLiteral("intent"), QStringLiteral("external")},
                    {QStringLiteral("profile"),
                     entry.value(QStringLiteral("Profile")).toString()},
                    {QStringLiteral("reason"),
                     entry.value(QStringLiteral("Reason")).toString()},
                    {QStringLiteral("ownedByRoControl"), false}});
  }
  return list;
}

bool ApplicationProfileManager::setApplicationRule(
    const QString &appId, const QString &displayName, const QString &intent,
    const QString &customProviderProfile, bool userApproved, bool autoApply,
    bool allowOnBattery) {
  ensurePreferencesLoaded();
  const QString trimmedId = appId.trimmed();
  if (!isValidVerifiedAppId(trimmedId)) {
    setOperationOutcome(QStringLiteral("invalid_application_id"));
    return false;
  }
  if (intent != QStringLiteral("system_default") &&
      mapIntentToProviderProfile(intent, customProviderProfile).isEmpty()) {
    setOperationOutcome(QStringLiteral("invalid_profile_intent"));
    return false;
  }
  Rule rule;
  rule.appId = trimmedId;
  rule.displayName =
      displayName.trimmed().isEmpty() ? trimmedId : displayName.trimmed();
  rule.intent = intent;
  rule.customProviderProfile = customProviderProfile;
  rule.userApproved = userApproved;
  rule.autoApply = userApproved && autoApply;
  rule.allowOnBattery = allowOnBattery;
  m_rules.insert(trimmedId, rule);
  const bool saved = savePreferences();
  setOperationOutcome(saved ? QStringLiteral("rule_saved")
                            : QStringLiteral("persistence_failed"),
                      trimmedId);
  emit preferencesChanged();
  emit inventoryChanged();
  if (m_autoApplyEnabled && rule.autoApply)
    evaluateAutoHoldsForInventory();
  return saved;
}

bool ApplicationProfileManager::removeApplicationRule(const QString &appId) {
  ensurePreferencesLoaded();
  const QString trimmedId = appId.trimmed();
  if (!m_rules.contains(trimmedId))
    return false;
  releaseHoldForApplication(trimmedId);
  m_rules.remove(trimmedId);
  const bool saved = savePreferences();
  setOperationOutcome(saved ? QStringLiteral("rule_removed")
                            : QStringLiteral("persistence_failed"),
                      trimmedId);
  emit preferencesChanged();
  emit inventoryChanged();
  return saved;
}

QVariantMap
ApplicationProfileManager::ruleForApplication(const QString &appId) const {
  ensurePreferencesLoaded();
  const auto it = m_rules.constFind(appId.trimmed());
  if (it == m_rules.cend())
    return {};
  return it.value().toVariantMap(m_supportedProviderProfiles, m_holdSupported);
}

void ApplicationProfileManager::ensureBusSubscriptions() {
  if (m_busSubscribed || !m_bus.isConnected())
    return;
  m_busSubscribed = true;
  if (m_watcher.watchedServices().isEmpty())
    m_watcher.addWatchedService(kPpdService);
  m_bus.connect(kPpdService, kPpdPath, kPpdService,
                QStringLiteral("ProfileReleased"), this,
                SLOT(onProfileReleased(uint, QDBusMessage)));
  m_bus.connect(kPpdService, kPpdPath, kPropertiesIface,
                QStringLiteral("PropertiesChanged"), this,
                SLOT(onPropertiesChanged(QString, QVariantMap, QStringList,
                                         QDBusMessage)));
  m_bus.connect(kLogin1Service, kLogin1Path, kLogin1ManagerIface,
                QStringLiteral("PrepareForSleep"), this,
                SLOT(onPrepareForSleep(bool)));
}

void ApplicationProfileManager::refreshProvider() {
  ensurePreferencesLoaded();
  ensureBusSubscriptions();
  if (!m_bus.isConnected()) {
    m_providerAvailable = false;
    m_holdSupported = false;
    m_providerId.clear();
    m_providerOwner.clear();
    setOperationOutcome(QStringLiteral("bus_unavailable"));
    emit stateChanged();
    emit diagnosticsUpdated();
    return;
  }
  queryOwnerAndProperties(m_ownerGeneration);
}

void ApplicationProfileManager::queryOwnerAndProperties(quint64 generation) {
  ++m_pendingRequests;
  emit stateChanged();
  auto call = QDBusMessage::createMethodCall(
      kDBusService, kDBusPath, kDBusService, QStringLiteral("GetNameOwner"));
  call << kPpdService;
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, kDBusTimeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, generation] {
            --m_pendingRequests;
            const QDBusPendingReply<QString> reply = *watcher;
            watcher->deleteLater();
            if (generation != m_ownerGeneration) {
              emit stateChanged();
              return;
            }
            if (reply.isError() || reply.value().isEmpty()) {
              m_providerOwner.clear();
              m_providerId.clear();
              m_providerAvailable = false;
              m_holdSupported = false;
              m_activeSystemProfile.clear();
              m_supportedProviderProfiles.clear();
              m_providerHoldsRaw.clear();
              m_externalHoldCount = 0;
              m_sampledAtUtcMs = QDateTime::currentMSecsSinceEpoch();
              ++m_snapshotGeneration;
              emit stateChanged();
              emit diagnosticsUpdated();
              return;
            }
            if (!m_providerOwner.isEmpty() &&
                m_providerOwner != reply.value()) {
              ++m_ownerGeneration;
              m_ownedHolds.clear();
              m_introspectedHoldMethod = false;
            }
            m_providerOwner = reply.value();
            m_providerId = kPpdService;
            introspectHoldCapability(m_providerOwner, m_ownerGeneration);
            queryPropertiesFromOwner(m_providerOwner, m_ownerGeneration);
          });
}

void ApplicationProfileManager::introspectHoldCapability(const QString &owner,
                                                         quint64 generation) {
  ++m_pendingRequests;
  emit stateChanged();
  auto call = QDBusMessage::createMethodCall(owner, kPpdPath, kIntrospectIface,
                                             QStringLiteral("Introspect"));
  call.setAutoStartService(false);
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, kDBusTimeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, owner, generation] {
            --m_pendingRequests;
            const QDBusPendingReply<QString> reply = *watcher;
            watcher->deleteLater();
            if (generation != m_ownerGeneration || owner != m_providerOwner ||
                reply.isError()) {
              emit stateChanged();
              return;
            }
            QXmlStreamReader xml(reply.value());
            bool inPpd = false;
            bool hasHold = false;
            bool hasRelease = false;
            while (!xml.atEnd()) {
              xml.readNext();
              if (xml.isStartElement() && xml.name() == u"interface")
                inPpd = xml.attributes().value(u"name") == kPpdService;
              else if (xml.isEndElement() && xml.name() == u"interface")
                inPpd = false;
              else if (inPpd && xml.isStartElement() &&
                       xml.name() == u"method") {
                const auto name = xml.attributes().value(u"name");
                if (name == u"HoldProfile")
                  hasHold = true;
                else if (name == u"ReleaseProfile")
                  hasRelease = true;
              }
            }
            m_introspectedHoldMethod = !xml.hasError() && hasHold && hasRelease;
            m_holdSupported =
                m_providerAvailable &&
                (m_introspectedHoldMethod || !m_providerHoldsRaw.isEmpty());
            emit stateChanged();
            emit preferencesChanged();
          });
}

void ApplicationProfileManager::queryPropertiesFromOwner(
    const QString &owner, quint64 generation, const QString &expectedProfile) {
  ++m_pendingRequests;
  emit stateChanged();
  auto call = QDBusMessage::createMethodCall(owner, kPpdPath, kPropertiesIface,
                                             QStringLiteral("GetAll"));
  call.setAutoStartService(false);
  call << kPpdService;
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, kDBusTimeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, owner, generation, expectedProfile] {
            --m_pendingRequests;
            const QDBusPendingReply<QVariantMap> reply = *watcher;
            watcher->deleteLater();
            if (generation != m_ownerGeneration || owner != m_providerOwner) {
              emit stateChanged();
              return;
            }
            if (reply.isError()) {
              m_providerAvailable = false;
              m_holdSupported = false;
              setOperationOutcome(QStringLiteral("provider_error"),
                                  reply.error().message());
              emit stateChanged();
              emit diagnosticsUpdated();
              return;
            }
            applyPropertiesSnapshot(owner, generation, reply.value(),
                                    expectedProfile);
          });
}

void ApplicationProfileManager::applyPropertiesSnapshot(
    const QString &owner, quint64 generation, const QVariantMap &properties,
    const QString &expectedProfile) {
  if (generation != m_ownerGeneration || owner != m_providerOwner)
    return;
  QStringList profiles;
  for (const auto &entry :
       decodeVariantMapArray(properties.value(QStringLiteral("Profiles")))) {
    const QString name = entry.value(QStringLiteral("Profile")).toString();
    if (!name.isEmpty() && !profiles.contains(name))
      profiles.append(name);
  }
  const QString active =
      properties.value(QStringLiteral("ActiveProfile")).toString();
  m_supportedProviderProfiles = profiles;
  m_activeSystemProfile = active;
  m_providerAvailable = !active.isEmpty();

  QVariantList rawHolds;
  const bool hasHoldsProperty =
      properties.contains(QStringLiteral("ActiveProfileHolds"));
  if (hasHoldsProperty) {
    for (const auto &entry : decodeVariantMapArray(
             properties.value(QStringLiteral("ActiveProfileHolds")))) {
      rawHolds.append(entry);
    }
  }
  m_providerHoldsRaw = rawHolds;
  m_holdSupported =
      m_providerAvailable && (m_introspectedHoldMethod || hasHoldsProperty);
  m_sampledAtUtcMs = QDateTime::currentMSecsSinceEpoch();
  ++m_snapshotGeneration;

  recomputeConflictsAndDiagnostics();
  if (!expectedProfile.isEmpty() && !m_systemSleeping) {
    if (m_readbackMismatch) {
      setOperationOutcome(QStringLiteral("readback_mismatch"),
                          m_activeSystemProfile);
    } else if (m_lastOperationCode == QStringLiteral("hold_pending")) {
      setOperationOutcome(QStringLiteral("hold_active"), m_activeSystemProfile);
    }
  }
  emit stateChanged();
  emit preferencesChanged();
  emit diagnosticsUpdated();
  if (m_autoApplyEnabled && !m_systemSleeping)
    evaluateAutoHoldsForInventory();
}

void ApplicationProfileManager::recomputeConflictsAndDiagnostics() {
  QSet<QString> ownedApps;
  QSet<QString> distinctRequestedProfiles;
  QString highestExpectedProfile;
  int highestRank = 0;

  for (auto it = m_ownedHolds.cbegin(); it != m_ownedHolds.cend(); ++it) {
    ownedApps.insert(it.value().appId);
    distinctRequestedProfiles.insert(it.value().requestedProfile);
    const int rank = profilePriorityRank(it.value().requestedProfile);
    if (rank > highestRank) {
      highestRank = rank;
      highestExpectedProfile = it.value().requestedProfile;
    }
  }

  int externalCount = 0;
  for (const QVariant &item : m_providerHoldsRaw) {
    const QVariantMap hold = item.toMap();
    const QString appId =
        hold.value(QStringLiteral("ApplicationId")).toString();
    const QString prof = hold.value(QStringLiteral("Profile")).toString();
    if (!prof.isEmpty()) {
      distinctRequestedProfiles.insert(prof);
      const int rank = profilePriorityRank(prof);
      if (rank > highestRank) {
        highestRank = rank;
        highestExpectedProfile = prof;
      }
    }
    if (!ownedApps.contains(appId))
      ++externalCount;
  }
  m_externalHoldCount = externalCount;
  m_conflictActive = distinctRequestedProfiles.size() > 1;
  m_readbackMismatch = !m_ownedHolds.isEmpty() &&
                       !highestExpectedProfile.isEmpty() &&
                       !m_activeSystemProfile.isEmpty() &&
                       m_activeSystemProfile != highestExpectedProfile;
}

void ApplicationProfileManager::updateProcessInventory(
    const QVariantList &processes) {
  ensurePreferencesLoaded();
  QSet<QPair<int, qint64>> aliveKeys;
  QHash<QString, QVariantMap> runningByApp;

  for (const QVariant &item : processes) {
    const QVariantMap proc = item.toMap();
    const int pid = proc.value(QStringLiteral("pid")).toInt();
    const qint64 startTicks =
        proc.value(QStringLiteral("startTimeTicks")).toLongLong();
    if (pid <= 0 || startTicks <= 0)
      continue;
    if (proc.contains(QStringLiteral("ownedByCurrentUser")) &&
        !proc.value(QStringLiteral("ownedByCurrentUser")).toBool())
      continue;

    const QPair<int, qint64> key{pid, startTicks};
    aliveKeys.insert(key);

    ProcessApplicationIdentity identity;
    const auto cached = m_identityCache.constFind(key);
    if (cached != m_identityCache.cend()) {
      identity = cached.value();
    } else {
      identity = inspectProcessIdentity(
          pid, startTicks, proc.value(QStringLiteral("name")).toString(),
          m_procRoot);
      m_identityCache.insert(key, identity);
    }

    if (!identity.identityVerified)
      continue;
    if (!m_discoveredByAppId.contains(identity.appId))
      m_discoveredByAppId.insert(identity.appId, identity);

    if (!runningByApp.contains(identity.appId)) {
      bool hasHold = false;
      uint holdCookie = 0;
      for (auto it = m_ownedHolds.cbegin(); it != m_ownedHolds.cend(); ++it) {
        if (it.value().appId == identity.appId) {
          hasHold = true;
          holdCookie = it.key();
          break;
        }
      }
      QVariantMap row = identity.toVariantMap();
      row.insert(QStringLiteral("pid"), pid);
      row.insert(QStringLiteral("startTimeTicks"), startTicks);
      row.insert(QStringLiteral("processName"),
                 proc.value(QStringLiteral("name")).toString());
      row.insert(QStringLiteral("hasRule"), m_rules.contains(identity.appId));
      row.insert(QStringLiteral("hasOwnedHold"), hasHold);
      row.insert(QStringLiteral("holdCookie"), holdCookie);
      runningByApp.insert(identity.appId, row);
    }
  }

  for (auto it = m_identityCache.begin(); it != m_identityCache.end();) {
    if (!aliveKeys.contains(it.key()))
      it = m_identityCache.erase(it);
    else
      ++it;
  }
  for (auto it = m_suppressedInstances.begin();
       it != m_suppressedInstances.end();) {
    if (!aliveKeys.contains(*it))
      it = m_suppressedInstances.erase(it);
    else
      ++it;
  }

  // Release holds tied to process instances that have exited.
  const QList<OwnedHold> currentHolds = m_ownedHolds.values();
  for (const OwnedHold &hold : currentHolds) {
    if (hold.pid > 0) {
      const QPair<int, qint64> procKey{hold.pid, hold.startTimeTicks};
      if (!aliveKeys.contains(procKey) &&
          !verifyProcIdentity(hold.pid, hold.startTimeTicks)) {
        releaseCookie(hold, QStringLiteral("application_exited"));
      }
    }
  }

  QVariantList nextRunning;
  QStringList appKeys = runningByApp.keys();
  appKeys.sort();
  for (const QString &appKey : appKeys)
    nextRunning.append(runningByApp.value(appKey));

  m_runningApplications = nextRunning;
  emit inventoryChanged();

  if (m_autoApplyEnabled && !m_systemSleeping)
    evaluateAutoHoldsForInventory();
}

void ApplicationProfileManager::evaluateAutoHoldsForInventory() {
  if (!m_autoApplyEnabled || !m_providerAvailable || !m_holdSupported ||
      m_systemSleeping)
    return;
  for (const QVariant &item : m_runningApplications) {
    const QVariantMap app = item.toMap();
    const QString appId = app.value(QStringLiteral("appId")).toString();
    const int pid = app.value(QStringLiteral("pid")).toInt();
    const qint64 startTicks =
        app.value(QStringLiteral("startTimeTicks")).toLongLong();
    if (m_suppressedInstances.contains({pid, startTicks}))
      continue;
    const auto ruleIt = m_rules.constFind(appId);
    if (ruleIt == m_rules.cend() || !ruleIt->userApproved || !ruleIt->autoApply)
      continue;
    const QString target = mapIntentToProviderProfile(
        ruleIt->intent, ruleIt->customProviderProfile);
    if (target.isEmpty())
      continue;
    bool alreadyHeld = false;
    for (const auto &hold : m_ownedHolds) {
      if (hold.appId == appId) {
        alreadyHeld = true;
        break;
      }
    }
    if (alreadyHeld)
      continue;
    if (target == QStringLiteral("performance") && m_thermalSafetyActive)
      continue;
    if (target == QStringLiteral("performance") && m_onBattery &&
        m_acOnlyPerformance && !ruleIt->allowOnBattery)
      continue;
    if (!m_supportedProviderProfiles.contains(target))
      continue;
    sendHoldRequest(appId, ruleIt->displayName, ruleIt->intent, target, pid,
                    startTicks, ruleIt->allowOnBattery);
  }
}

void ApplicationProfileManager::requestHoldForApplication(
    const QString &appId, int pid, qint64 startTimeTicks) {
  if (!holdActionsEnabled()) {
    setOperationOutcome(QStringLiteral("hold_unsupported"));
    return;
  }
  ensurePreferencesLoaded();
  ensureBusSubscriptions();
  const QString trimmedId = appId.trimmed();
  if (!isValidVerifiedAppId(trimmedId)) {
    setOperationOutcome(QStringLiteral("invalid_application_id"));
    return;
  }
  if (pid > 0 && !verifyProcIdentity(pid, startTimeTicks)) {
    setOperationOutcome(QStringLiteral("process_identity_mismatch"), trimmedId);
    return;
  }

  Rule effectiveRule;
  if (m_rules.contains(trimmedId)) {
    effectiveRule = m_rules.value(trimmedId);
  } else {
    effectiveRule.appId = trimmedId;
    effectiveRule.displayName =
        m_discoveredByAppId.contains(trimmedId)
            ? m_discoveredByAppId.value(trimmedId).displayName
            : trimmedId;
    effectiveRule.intent = QStringLiteral("gaming");
    effectiveRule.userApproved = true;
  }
  if (!effectiveRule.userApproved) {
    setOperationOutcome(QStringLiteral("user_approval_required"), trimmedId);
    return;
  }

  const QString targetProfile = mapIntentToProviderProfile(
      effectiveRule.intent, effectiveRule.customProviderProfile);
  if (targetProfile.isEmpty()) {
    setOperationOutcome(QStringLiteral("no_hold_for_system_default"),
                        trimmedId);
    return;
  }
  if (m_systemSleeping) {
    setOperationOutcome(QStringLiteral("system_sleeping"), trimmedId);
    return;
  }
  if (!m_providerAvailable || m_providerOwner.isEmpty()) {
    setOperationOutcome(QStringLiteral("provider_unavailable"), trimmedId);
    return;
  }
  if (!m_holdSupported) {
    setOperationOutcome(QStringLiteral("hold_unsupported"), trimmedId);
    return;
  }
  if (!m_supportedProviderProfiles.contains(targetProfile)) {
    setOperationOutcome(QStringLiteral("unsupported_provider_profile"),
                        targetProfile);
    return;
  }
  if (targetProfile == QStringLiteral("performance") && m_thermalSafetyActive) {
    setOperationOutcome(QStringLiteral("thermal_safety_blocked"), trimmedId);
    emit diagnosticsUpdated();
    return;
  }
  if (targetProfile == QStringLiteral("performance") && m_onBattery &&
      m_acOnlyPerformance && !effectiveRule.allowOnBattery) {
    setOperationOutcome(QStringLiteral("battery_policy_blocked"), trimmedId);
    return;
  }

  for (const auto &existing : m_ownedHolds) {
    if (existing.appId == trimmedId &&
        existing.requestedProfile == targetProfile) {
      setOperationOutcome(QStringLiteral("hold_already_active"), trimmedId);
      return;
    }
  }
  // If this app already holds a different profile, release the prior hold
  // first.
  releaseHoldForApplication(trimmedId);
  if (pid > 0)
    m_suppressedInstances.remove({pid, startTimeTicks});

  sendHoldRequest(trimmedId, effectiveRule.displayName, effectiveRule.intent,
                  targetProfile, pid, startTimeTicks,
                  effectiveRule.allowOnBattery);
}

void ApplicationProfileManager::sendHoldRequest(const QString &appId,
                                                const QString &displayName,
                                                const QString &intent,
                                                const QString &targetProfile,
                                                int pid, qint64 startTimeTicks,
                                                bool allowOnBattery) {
  const QString owner = m_providerOwner;
  const quint64 generation = m_ownerGeneration;
  if (!holdActionsEnabled() || owner.isEmpty())
    return;

  ++m_pendingRequests;
  setOperationOutcome(QStringLiteral("hold_pending"), appId);
  const QString reason =
      QStringLiteral("ro-Control %1 profile intent").arg(intent);
  auto call = QDBusMessage::createMethodCall(owner, kPpdPath, kPpdService,
                                             QStringLiteral("HoldProfile"));
  call.setAutoStartService(false);
  call << targetProfile << reason << appId;

  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, kDBusTimeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, owner, generation, appId, displayName, intent,
           targetProfile, pid, startTimeTicks, allowOnBattery] {
            --m_pendingRequests;
            const QDBusPendingReply<uint> reply = *watcher;
            watcher->deleteLater();
            if (generation != m_ownerGeneration || owner != m_providerOwner) {
              setOperationOutcome(QStringLiteral("stale_owner_reply_discarded"),
                                  appId);
              emit stateChanged();
              return;
            }
            if (reply.isError()) {
              const auto errType = reply.error().type();
              setOperationOutcome(errType == QDBusError::AccessDenied
                                      ? QStringLiteral("access_denied")
                                      : QStringLiteral("provider_error"),
                                  reply.error().message());
              emit stateChanged();
              emit diagnosticsUpdated();
              return;
            }

            OwnedHold hold;
            hold.cookie = reply.value();
            hold.appId = appId;
            hold.displayName = displayName;
            hold.intent = intent;
            hold.requestedProfile = targetProfile;
            hold.providerOwner = owner;
            hold.ownerGeneration = generation;
            hold.pid = pid;
            hold.startTimeTicks = startTimeTicks;
            hold.allowOnBattery = allowOnBattery;

            // Verify target process did not exit or fail thermal check while
            // the D-Bus call was in flight.
            if ((pid > 0 && !verifyProcIdentity(pid, startTimeTicks)) ||
                (targetProfile == QStringLiteral("performance") &&
                 m_thermalSafetyActive)) {
              m_ownedHolds.insert(hold.cookie, hold);
              releaseCookie(hold,
                            m_thermalSafetyActive
                                ? QStringLiteral("released_thermal_safety")
                                : QStringLiteral("application_exited"));
              return;
            }

            m_ownedHolds.insert(hold.cookie, hold);
            recomputeConflictsAndDiagnostics();
            emit stateChanged();
            emit inventoryChanged();
            queryPropertiesFromOwner(owner, generation, targetProfile);
          });
}

void ApplicationProfileManager::releaseHoldForApplication(
    const QString &appId) {
  const QString trimmed = appId.trimmed();
  const QList<OwnedHold> holds = m_ownedHolds.values();
  for (const OwnedHold &hold : holds) {
    if (hold.appId == trimmed)
      releaseCookie(hold, QStringLiteral("user_released"));
  }
}

void ApplicationProfileManager::releaseAllOwnedHolds(const QString &reason) {
  const QList<OwnedHold> holds = m_ownedHolds.values();
  for (const OwnedHold &hold : holds)
    releaseCookie(hold, reason);
}

void ApplicationProfileManager::releaseCookie(const OwnedHold &hold,
                                              const QString &reason) {
  m_ownedHolds.remove(hold.cookie);
  recomputeConflictsAndDiagnostics();
  setOperationOutcome(reason, hold.appId);
  emit stateChanged();
  emit inventoryChanged();

  // Never send ReleaseProfile to a different service owner or generation.
  if (hold.providerOwner.isEmpty() || hold.providerOwner != m_providerOwner ||
      hold.ownerGeneration != m_ownerGeneration || !m_bus.isConnected()) {
    emit diagnosticsUpdated();
    return;
  }

  const QString owner = m_providerOwner;
  const quint64 generation = m_ownerGeneration;
  ++m_pendingRequests;
  emit stateChanged();
  auto call = QDBusMessage::createMethodCall(owner, kPpdPath, kPpdService,
                                             QStringLiteral("ReleaseProfile"));
  call.setAutoStartService(false);
  call << hold.cookie;
  auto *watcher =
      new QDBusPendingCallWatcher(m_bus.asyncCall(call, kDBusTimeoutMs), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, watcher, owner, generation] {
            --m_pendingRequests;
            watcher->deleteLater();
            if (generation != m_ownerGeneration || owner != m_providerOwner) {
              emit stateChanged();
              return;
            }
            queryPropertiesFromOwner(owner, generation);
          });
}

void ApplicationProfileManager::onProfileReleased(uint cookie,
                                                  const QDBusMessage &message) {
  if (!m_providerOwner.isEmpty() && !message.service().isEmpty() &&
      message.service() != m_providerOwner)
    return;
  const auto it = m_ownedHolds.constFind(cookie);
  if (it == m_ownedHolds.cend())
    return;
  const OwnedHold removed = it.value();
  m_ownedHolds.erase(it);
  if (removed.pid > 0 && removed.startTimeTicks > 0)
    m_suppressedInstances.insert({removed.pid, removed.startTimeTicks});
  setOperationOutcome(QStringLiteral("released_by_user_or_provider"),
                      removed.appId);
  recomputeConflictsAndDiagnostics();
  emit stateChanged();
  emit inventoryChanged();
  if (!m_providerOwner.isEmpty())
    queryPropertiesFromOwner(m_providerOwner, m_ownerGeneration);
}

void ApplicationProfileManager::onPropertiesChanged(
    const QString &interfaceName, const QVariantMap &, const QStringList &,
    const QDBusMessage &message) {
  if (interfaceName != kPpdService)
    return;
  if (!m_providerOwner.isEmpty() && !message.service().isEmpty() &&
      message.service() != m_providerOwner)
    return;
  if (!m_providerOwner.isEmpty() && !m_systemSleeping)
    queryPropertiesFromOwner(m_providerOwner, m_ownerGeneration);
}

void ApplicationProfileManager::onPrepareForSleep(bool sleeping) {
  handleSuspend(sleeping);
}

void ApplicationProfileManager::handleSuspend(bool sleeping) {
  if (m_systemSleeping == sleeping)
    return;
  m_systemSleeping = sleeping;
  if (sleeping) {
    if (!m_ownedHolds.isEmpty())
      releaseAllOwnedHolds(QStringLiteral("released_for_suspend"));
    m_providerAvailable = false;
    m_activeSystemProfile.clear();
    m_providerHoldsRaw.clear();
    emit stateChanged();
    emit diagnosticsUpdated();
    return;
  }
  refreshProvider();
}

void ApplicationProfileManager::setOnBattery(bool onBattery) {
  if (m_onBattery == onBattery)
    return;
  m_onBattery = onBattery;
  if (onBattery) {
    ensurePreferencesLoaded();
    if (m_acOnlyPerformance) {
      const QList<OwnedHold> holds = m_ownedHolds.values();
      for (const OwnedHold &hold : holds) {
        if (hold.requestedProfile == QStringLiteral("performance") &&
            !hold.allowOnBattery)
          releaseCookie(hold, QStringLiteral("released_on_battery"));
      }
    }
  }
  emit stateChanged();
  if (!onBattery && m_autoApplyEnabled && !m_systemSleeping)
    evaluateAutoHoldsForInventory();
}

void ApplicationProfileManager::setThermalSafetyActive(bool active) {
  if (m_thermalSafetyActive == active)
    return;
  m_thermalSafetyActive = active;
  if (active) {
    const QList<OwnedHold> holds = m_ownedHolds.values();
    for (const OwnedHold &hold : holds) {
      if (hold.requestedProfile == QStringLiteral("performance"))
        releaseCookie(hold, QStringLiteral("released_thermal_safety"));
    }
  }
  emit stateChanged();
  emit diagnosticsUpdated();
}

void ApplicationProfileManager::setProcRoot(const QString &procRoot) {
  m_procRoot = procRoot.isEmpty() ? QStringLiteral("/proc") : procRoot;
  m_identityCache.clear();
}

void ApplicationProfileManager::setOperationOutcome(const QString &code,
                                                    const QString &detail) {
  if (m_lastOperationCode == code && m_lastOperationDetail == detail)
    return;
  m_lastOperationCode = code;
  m_lastOperationDetail = detail;
  emit stateChanged();
}

QVariantMap ApplicationProfileManager::diagnosticSnapshot() const {
  return {{QStringLiteral("sampledAtUtcMs"),
           m_sampledAtUtcMs > 0 ? m_sampledAtUtcMs
                                : QDateTime::currentMSecsSinceEpoch()},
          {QStringLiteral("generation"), m_snapshotGeneration},
          {QStringLiteral("providerAvailable"), m_providerAvailable},
          {QStringLiteral("holdSupported"), m_holdSupported},
          {QStringLiteral("ownedHoldCount"), m_ownedHolds.size()},
          {QStringLiteral("externalHoldCount"), m_externalHoldCount},
          {QStringLiteral("conflictActive"), m_conflictActive},
          {QStringLiteral("readbackMismatch"), m_readbackMismatch},
          {QStringLiteral("thermalSafetyActive"), m_thermalSafetyActive},
          {QStringLiteral("unexpectedRelease"), m_unexpectedReleaseObserved},
          {QStringLiteral("lastOperationCode"), m_lastOperationCode}};
}

} // namespace RoControl
