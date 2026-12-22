#include "powercontroller.h"

#include <QDBusConnection>
#include <QDBusServiceWatcher>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSettings>
#include <QThreadPool>
#include <QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <memory>
#include <unistd.h>

#include "monitor/devicemanagement.h"
#include "nvidia/detector.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/controlclient.h"
#include "system/policystore.h"
#include "system/polkit.h"

namespace {

constexpr auto kSettingsGroup = "Power";
constexpr auto kKeyPreset = "Preset";
constexpr auto kKeyLastTargetWatts = "LastTargetWatts";
constexpr auto kKeyPersistenceMode = "PersistenceMode";

std::unique_ptr<QSettings> openPowerPolicySettings() {
  const QString policyFile = RoControl::PolicyStore::machinePolicyFilePath();
  if (!policyFile.isEmpty()) {
    RoControl::PolicyStore store(policyFile);
    return store.openSettings();
  }
  return std::make_unique<QSettings>();
}

bool parseDoubleValue(const QString &field, double *value) {
  if (!value) {
    return false;
  }
  static const QRegularExpression wattRegex(
      QStringLiteral(R"(\s*w\b)"), QRegularExpression::CaseInsensitiveOption);
  QString normalized = field.trimmed();
  normalized.remove(wattRegex);
  if (normalized.isEmpty() ||
      normalized.compare(QStringLiteral("n/a"), Qt::CaseInsensitive) == 0 ||
      normalized.compare(QStringLiteral("not supported"),
                         Qt::CaseInsensitive) == 0 ||
      normalized.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) == 0) {
    return false;
  }
  bool ok = false;
  const double v = normalized.toDouble(&ok);
  if (ok) {
    *value = v;
    return true;
  }
  return false;
}

QString presetForSystemProfile(const QString &profile) {
  if (profile == QStringLiteral("power-saver"))
    return QStringLiteral("eco");
  if (profile == QStringLiteral("balanced") ||
      profile == QStringLiteral("performance")) {
    return profile;
  }
  return {};
}

// Keep slow profile service calls out of the telemetry worker pool.
QThreadPool &profilePool() {
  static QThreadPool pool;
  return pool;
}

} // namespace

PowerController::PowerController(QObject *parent,
                                 RoControl::ControlClient *client)
    : QObject(parent), m_timer(this) {
  if (client) {
    attachControlClient(client);
    return;
  }
  auto *profiles = new QDBusServiceWatcher(this);
  profiles->setConnection(QDBusConnection::systemBus());
  profiles->setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
  profiles->setWatchedServices(
      {QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
       QStringLiteral("net.hadess.PowerProfiles")});
  connect(profiles, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this] { invalidateSystemProfile(m_systemSleeping); });
  loadSettings();
  detectCapabilities();

  connect(&m_timer, &QTimer::timeout, this, [this] {
    if (++m_refreshTickCount % 10 == 1) {
      querySystemPowerProfile();
    }
    if (m_metricsTimerEnabled)
      queryPowerMetricsAsync();
  });
  m_timer.setInterval(3000);
  m_timer.start();
}

PowerController::~PowerController() {
  m_timer.stop();
  if (!m_controlClient)
    saveSettings();
}

bool PowerController::supported() const { return m_supported; }
bool PowerController::controlSupported() const { return m_controlSupported; }
double PowerController::currentPowerDrawW() const {
  return m_currentPowerDrawW;
}
double PowerController::powerLimitW() const { return m_powerLimitW; }
double PowerController::minPowerLimitW() const { return m_minPowerLimitW; }
double PowerController::maxPowerLimitW() const { return m_maxPowerLimitW; }
double PowerController::defaultPowerLimitW() const {
  return m_defaultPowerLimitW;
}
bool PowerController::persistenceModeEnabled() const {
  return m_persistenceModeEnabled;
}
int PowerController::coreClockOffsetMHz() const { return m_coreClockOffsetMHz; }
int PowerController::memoryClockOffsetMHz() const {
  return m_memoryClockOffsetMHz;
}
bool PowerController::clockOffsetSupported() const {
  return m_controlSupported;
}

QString PowerController::powerPreset() const { return m_powerPreset; }
QString PowerController::systemPowerProfile() const {
  return m_systemPowerProfile;
}
bool PowerController::systemPowerProfileSupported() const {
  return m_systemPowerProfileSupported;
}
QString PowerController::activePreset() const {
  return m_systemPowerProfileSupported
             ? presetForSystemProfile(m_systemPowerProfile)
             : QString();
}
QStringList PowerController::availablePresets() const {
  return {QStringLiteral("eco"), QStringLiteral("balanced"),
          QStringLiteral("performance"), QStringLiteral("custom")};
}
QString PowerController::statusMessage() const { return m_statusMessage; }
bool PowerController::serviceAvailable() const { return m_serviceAvailable; }
bool PowerController::requestInFlight() const { return m_requestInFlight; }
QString PowerController::lastOperationCode() const {
  return m_lastOperationCode;
}
QString PowerController::primaryDeviceId() const { return m_primaryDeviceId; }
bool PowerController::isClientProxy() const {
  return m_controlClient != nullptr;
}

bool PowerController::isValidDeviceTarget(const QString &deviceId) const {
  const QString trimmed = deviceId.trimmed();
  return trimmed.isEmpty() || trimmed == QStringLiteral("gpu_0") ||
         trimmed == m_primaryDeviceId;
}

void PowerController::setRequestInFlight(bool inFlight) {
  if (m_requestInFlight != inFlight) {
    m_requestInFlight = inFlight;
    emit requestInFlightChanged();
  }
}

void PowerController::setLastOperationCode(const QString &code) {
  if (m_lastOperationCode != code) {
    m_lastOperationCode = code;
    emit lastOperationCodeChanged();
  }
}

void PowerController::attachControlClient(RoControl::ControlClient *client) {
  if (m_controlClient == client) {
    return;
  }
  m_controlClient = client;
  if (!m_controlClient) {
    return;
  }

  m_timer.stop();

  connect(m_controlClient, &RoControl::ControlClient::serviceAvailableChanged,
          this, [this](bool available) {
            if (!available) {
              setVerifiedControlTarget({});
              updateSystemPowerProfile({});
            }
            if (m_serviceAvailable != available) {
              m_serviceAvailable = available;
              emit serviceAvailableChanged();
            }
            if (available) {
              refresh();
            } else {
              setLastOperationCode(QStringLiteral("service_unavailable"));
              setStatusMessage(
                  QStringLiteral("ro-Control system service is unavailable."));
            }
          });

  connect(m_controlClient, &RoControl::ControlClient::powerStateChanged, this,
          [this](const QString &, const QJsonObject &state) {
            applyRemoteState(state);
          });

  const bool available = m_controlClient->isServiceAvailable();
  if (m_serviceAvailable != available) {
    m_serviceAvailable = available;
    emit serviceAvailableChanged();
  }
  refresh();
}

QJsonObject PowerController::toStateJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("deviceId"), m_primaryDeviceId);
  obj.insert(QStringLiteral("supported"), m_supported);
  obj.insert(QStringLiteral("controlSupported"), m_controlSupported);
  obj.insert(QStringLiteral("powerDrawW"), m_currentPowerDrawW);
  obj.insert(QStringLiteral("powerLimitW"), m_powerLimitW);
  obj.insert(QStringLiteral("minPowerLimitW"), m_minPowerLimitW);
  obj.insert(QStringLiteral("maxPowerLimitW"), m_maxPowerLimitW);
  obj.insert(QStringLiteral("defaultPowerLimitW"), m_defaultPowerLimitW);
  obj.insert(QStringLiteral("persistenceMode"), m_persistenceModeEnabled);
  obj.insert(QStringLiteral("powerPreset"), m_powerPreset);
  obj.insert(QStringLiteral("activePreset"), activePreset());
  obj.insert(QStringLiteral("selectableSystemPresets"),
             QJsonArray::fromStringList(m_selectableSystemPresets));
  obj.insert(QStringLiteral("systemPowerProvider"), m_systemPowerBackend);
  obj.insert(QStringLiteral("systemPowerProfileSampledAtUtcMs"),
             m_profileSampledAtUtcMs);
  obj.insert(QStringLiteral("systemPowerProfileGeneration"),
             static_cast<qint64>(m_profileSampleGeneration));
  obj.insert(QStringLiteral("profileOperation"),
             QJsonObject::fromVariantMap(m_profileOperation));
  obj.insert(QStringLiteral("systemPowerProfile"), m_systemPowerProfile);
  obj.insert(QStringLiteral("systemPowerProfileSupported"),
             m_systemPowerProfileSupported);
  obj.insert(QStringLiteral("coreClockOffsetMHz"), m_coreClockOffsetMHz);
  obj.insert(QStringLiteral("memoryClockOffsetMHz"), m_memoryClockOffsetMHz);
  obj.insert(QStringLiteral("statusMessage"), m_statusMessage);
  return obj;
}

void PowerController::setVerifiedControlTarget(const QString &target) {
  if (m_verifiedControlTarget != target) {
    m_verifiedControlTarget = target;
    emit verifiedControlTargetChanged();
  }
}

void PowerController::applyRemoteState(const QJsonObject &state) {
  if (state.isEmpty()) {
    return;
  }

  if (state.contains(QStringLiteral("controlSupported"))) {
    const auto target = state.value(QStringLiteral("deviceId")).toString();
    setVerifiedControlTarget(
        m_serviceAvailable && target == m_primaryDeviceId &&
                state.value(QStringLiteral("controlSupported")).toBool()
            ? target
            : QString{});
  }

  const bool nextSupported =
      state.value(QStringLiteral("supported")).toBool(m_supported);
  if (m_supported != nextSupported) {
    m_supported = nextSupported;
    emit supportedChanged();
  }

  const bool nextControl = state.value(QStringLiteral("controlSupported"))
                               .toBool(m_controlSupported);
  if (m_controlSupported != nextControl) {
    m_controlSupported = nextControl;
    emit controlSupportedChanged();
    emit clockOffsetSupportedChanged();
  }

  updatePowerDraw(
      state.value(QStringLiteral("powerDrawW")).toDouble(m_currentPowerDrawW));

  const double nextLimit =
      state.value(QStringLiteral("powerLimitW")).toDouble(m_powerLimitW);
  if (!qFuzzyCompare(m_powerLimitW, nextLimit)) {
    m_powerLimitW = nextLimit;
    emit powerLimitWChanged();
  }

  const double nextMin =
      state.value(QStringLiteral("minPowerLimitW")).toDouble(m_minPowerLimitW);
  const double nextMax =
      state.value(QStringLiteral("maxPowerLimitW")).toDouble(m_maxPowerLimitW);
  const double nextDef = state.value(QStringLiteral("defaultPowerLimitW"))
                             .toDouble(m_defaultPowerLimitW);
  if (!qFuzzyCompare(m_minPowerLimitW, nextMin) ||
      !qFuzzyCompare(m_maxPowerLimitW, nextMax) ||
      !qFuzzyCompare(m_defaultPowerLimitW, nextDef)) {
    m_minPowerLimitW = nextMin;
    m_maxPowerLimitW = nextMax;
    m_defaultPowerLimitW = nextDef;
    emit powerLimitConstraintsChanged();
  }

  const bool nextPm = state.value(QStringLiteral("persistenceMode"))
                          .toBool(m_persistenceModeEnabled);
  if (m_persistenceModeEnabled != nextPm) {
    m_persistenceModeEnabled = nextPm;
    emit persistenceModeChanged();
  }

  const QString oldActive = activePreset();
  const QString nextPreset =
      state.value(QStringLiteral("powerPreset")).toString(m_powerPreset);
  if (m_powerPreset != nextPreset) {
    m_powerPreset = nextPreset;
    emit powerPresetChanged();
  }

  const bool nextSysSup =
      state.value(QStringLiteral("systemPowerProfileSupported"))
          .toBool(m_systemPowerProfileSupported);
  if (m_systemPowerProfileSupported != nextSysSup) {
    m_systemPowerProfileSupported = nextSysSup;
    emit systemPowerProfileSupportedChanged();
  }

  const QString nextSysProf = state.value(QStringLiteral("systemPowerProfile"))
                                  .toString(m_systemPowerProfile);
  if (m_systemPowerProfile != nextSysProf) {
    m_systemPowerProfile = nextSysProf;
    emit systemPowerProfileChanged();
  }

  QStringList presets;
  for (const auto &preset : state.value("selectableSystemPresets").toArray())
    presets.append(preset.toString());
  if (m_selectableSystemPresets != presets) {
    m_selectableSystemPresets = presets;
    emit selectableSystemPresetsChanged();
  }
  if (oldActive != activePreset()) {
    emit activePresetChanged();
  }

  const int nextCore = state.value(QStringLiteral("coreClockOffsetMHz"))
                           .toInt(m_coreClockOffsetMHz);
  const int nextMem = state.value(QStringLiteral("memoryClockOffsetMHz"))
                          .toInt(m_memoryClockOffsetMHz);
  if (m_coreClockOffsetMHz != nextCore || m_memoryClockOffsetMHz != nextMem) {
    m_coreClockOffsetMHz = nextCore;
    m_memoryClockOffsetMHz = nextMem;
    emit clockOffsetsChanged();
  }

  if (state.contains(QStringLiteral("statusMessage"))) {
    setStatusMessage(state.value(QStringLiteral("statusMessage")).toString());
  }
}

void PowerController::applyRemoteResult(
    const RoControl::ControlResult &result) {
  setLastOperationCode(RoControl::resultCodeToString(result.code));
  if (!result.data.isEmpty()) {
    applyRemoteState(result.data);
  }
  if (!result.message.isEmpty()) {
    setStatusMessage(result.message);
  }
}

void PowerController::setStatusMessage(const QString &msg) {
  if (m_statusMessage != msg) {
    m_statusMessage = msg;
    emit statusMessageChanged();
  }
}

void PowerController::loadSettings() {
  auto settingsPtr = openPowerPolicySettings();
  if (!settingsPtr) {
    return;
  }
  QSettings &settings = *settingsPtr;
  settings.beginGroup(QString::fromLatin1(kSettingsGroup));
  m_powerPreset =
      settings
          .value(QString::fromLatin1(kKeyPreset), QStringLiteral("balanced"))
          .toString();
  m_persistenceModeEnabled =
      settings.value(QString::fromLatin1(kKeyPersistenceMode), false).toBool();
  m_coreClockOffsetMHz =
      settings.value(QStringLiteral("CoreClockOffset"), 0).toInt();
  m_memoryClockOffsetMHz =
      settings.value(QStringLiteral("MemoryClockOffset"), 0).toInt();
  settings.endGroup();
}

void PowerController::setDeferredSettingsPersistence(bool defer) {
  m_deferSettingsPersistence = defer;
}

QMap<QString, QVariantMap> PowerController::capturePolicySnapshot() const {
  QMap<QString, QVariantMap> groups;
  QVariantMap power;
  power.insert(QString::fromLatin1(kKeyPreset), m_powerPreset);
  power.insert(QString::fromLatin1(kKeyPersistenceMode),
               m_persistenceModeEnabled);
  power.insert(QString::fromLatin1(kKeyLastTargetWatts), m_powerLimitW);
  power.insert(QStringLiteral("CoreClockOffset"), m_coreClockOffsetMHz);
  power.insert(QStringLiteral("MemoryClockOffset"), m_memoryClockOffsetMHz);
  groups.insert(QString::fromLatin1(kSettingsGroup), power);
  return groups;
}

bool PowerController::saveSettings() {
  if (m_controlClient || m_deferSettingsPersistence) {
    return true;
  }
  const QString policyFile = RoControl::PolicyStore::machinePolicyFilePath();
  QString err;
  m_lastPersistenceOk = RoControl::PolicyStore::writeGroupsAtomically(
      policyFile, capturePolicySnapshot(), &err);
  if (!m_lastPersistenceOk && !err.isEmpty()) {
    setStatusMessage(err);
  }
  return m_lastPersistenceOk;
}

void PowerController::detectCapabilities() {
  querySystemPowerProfile();

  const bool hasNvidiaSmi =
      CapabilityProbe::isToolAvailable(QStringLiteral("nvidia-smi"));
  bool hasNvidiaGpu = false;
  if (hasNvidiaSmi) {
    NvidiaDetector detector;
    hasNvidiaGpu = detector.hasNvidiaGpu();
  }

  const bool nextSupported = hasNvidiaGpu && hasNvidiaSmi;
  if (m_supported != nextSupported) {
    m_supported = nextSupported;
    emit supportedChanged();
  }

  // Probe whether nvidia-smi power limit queries succeed
  queryPowerMetrics();

  const bool nextControl =
      m_supported && (m_minPowerLimitW > 0.0 || m_powerLimitW > 0.0);
  if (m_controlSupported != nextControl) {
    m_controlSupported = nextControl;
    emit controlSupportedChanged();
  }
}

static QString readGpuPowerMetrics() {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 2000;
  const auto result = runner.run(
      QStringLiteral("nvidia-smi"),
      {QStringLiteral("-i"), QStringLiteral("0"),
       QStringLiteral(
           "--query-gpu=power.draw,power.limit,power.min_limit,power."
           "max_limit,power.default_limit,persistence_mode"),
       QStringLiteral("--format=csv,noheader,nounits")},
      options);

  return result.success() ? result.stdout.trimmed() : QString{};
}

void PowerController::queryPowerMetrics() {
  if (!m_supported)
    return;
  m_metricsAge.start();
  updatePowerMetrics(readGpuPowerMetrics());
}

void PowerController::refreshMetrics() {
  if (!m_metricsAge.isValid() || m_metricsAge.hasExpired(m_timer.interval()))
    queryPowerMetricsAsync();
}

void PowerController::queryPowerMetricsAsync() {
  if (!m_supported || m_gpuPowerQueryPending)
    return;
  m_gpuPowerQueryPending = true;
  m_metricsAge.start();
  const auto revision = m_gpuPowerRevision;
  auto *watcher = new QFutureWatcher<QString>(this);
  connect(watcher, &QFutureWatcherBase::finished, this,
          [this, watcher, revision] {
            watcher->deleteLater();
            m_gpuPowerQueryPending = false;
            if (revision == m_gpuPowerRevision)
              updatePowerMetrics(watcher->result());
          });
  watcher->setFuture(QtConcurrent::run(readGpuPowerMetrics));
}

void PowerController::updatePowerMetrics(const QString &output) {
  const QStringList parts = output.split(QLatin1Char(','));
  if (parts.size() >= 5) {
    double draw = 0.0;
    double limit = 0.0;
    double minLim = 0.0;
    double maxLim = 0.0;
    double defLim = 0.0;

    if (parseDoubleValue(parts.value(0), &draw)) {
      updatePowerDraw(draw);
    }
    if (parseDoubleValue(parts.value(1), &limit)) {
      if (!qFuzzyCompare(m_powerLimitW, limit)) {
        m_powerLimitW = limit;
        emit powerLimitWChanged();
      }
    }
    bool constraintsChanged = false;
    if (parseDoubleValue(parts.value(2), &minLim)) {
      if (!qFuzzyCompare(m_minPowerLimitW, minLim)) {
        m_minPowerLimitW = minLim;
        constraintsChanged = true;
      }
    }
    if (parseDoubleValue(parts.value(3), &maxLim)) {
      if (!qFuzzyCompare(m_maxPowerLimitW, maxLim)) {
        m_maxPowerLimitW = maxLim;
        constraintsChanged = true;
      }
    }
    if (parseDoubleValue(parts.value(4), &defLim)) {
      if (!qFuzzyCompare(m_defaultPowerLimitW, defLim)) {
        m_defaultPowerLimitW = defLim;
        constraintsChanged = true;
      }
    }
    if (constraintsChanged) {
      emit powerLimitConstraintsChanged();
    }

    if (parts.size() >= 6) {
      const QString pmStr = parts.value(5).trimmed().toLower();
      const bool pmEnabled =
          (pmStr == QStringLiteral("enabled") || pmStr == QStringLiteral("1"));
      if (m_persistenceModeEnabled != pmEnabled) {
        m_persistenceModeEnabled = pmEnabled;
        emit persistenceModeChanged();
      }
    }

    if (!m_controlSupported &&
        (m_minPowerLimitW > 0.0 || m_powerLimitW > 0.0)) {
      m_controlSupported = true;
      emit controlSupportedChanged();
    }
  }
}

void PowerController::updatePowerDraw(double watts) {
  if (!std::isfinite(watts) || watts < 0.0) {
    return;
  }
  if (!qFuzzyCompare(m_currentPowerDrawW, watts)) {
    m_currentPowerDrawW = watts;
    emit currentPowerDrawWChanged();
  }
}

void PowerController::refresh() {
  if (m_controlClient) {
    setRequestInFlight(true);
    m_controlClient->getPowerStatusAsync(
        m_primaryDeviceId, this, [this](const RoControl::ControlResult &res) {
          setRequestInFlight(false);
          applyRemoteResult(res);
          if (!res.isOk())
            setVerifiedControlTarget({});
        });
    return;
  }
  detectCapabilities();
}

void PowerController::invalidateSystemProfile(bool sleeping) {
  m_systemSleeping = sleeping;
  ++m_profileRevision;
  updateSystemPowerProfile({});
  querySystemPowerProfile();
}

void PowerController::querySystemPowerProfile() {
  if (m_systemSleeping || m_profileQueryPending || m_profileMutationPending)
    return;
  m_profileQueryPending = true;
  const auto revision = m_profileRevision;
  auto *watcher = new QFutureWatcher<QVariantMap>(this);
  connect(watcher, &QFutureWatcherBase::finished, this,
          [this, watcher, revision] {
            const auto result = watcher->result();
            watcher->deleteLater();
            m_profileQueryPending = false;
            if (revision == m_profileRevision)
              updateSystemPowerProfile(result);
            else
              querySystemPowerProfile();
          });
  watcher->setFuture(QtConcurrent::run(
      &profilePool(), DeviceManagement::readSystemPowerProfile));
}

void PowerController::updateSystemPowerProfile(const QVariantMap &snapshot) {
  const auto profile = snapshot.value("activeProfile").toString();
  const bool available = !profile.isEmpty();
  if (available || m_systemPowerProfileSupported)
    ++m_profileSampleGeneration;
  m_profileSampledAtUtcMs =
      available ? snapshot.value("sampledAtUtcMs").toLongLong() : 0;
  const QString oldActivePreset = activePreset();
  if (m_systemPowerProfileSupported != available) {
    m_systemPowerProfileSupported = available;
    emit systemPowerProfileSupportedChanged();
  }
  m_systemPowerBackend = snapshot.value("providerId").toString();
  if (m_systemPowerProfile != profile) {
    m_systemPowerProfile = profile;
    emit systemPowerProfileChanged();
  }
  QStringList presets;
  for (const auto &profileName : snapshot.value("profiles").toList()) {
    const auto preset = presetForSystemProfile(profileName.toString());
    if (!preset.isEmpty())
      presets.append(preset);
  }
  if (m_selectableSystemPresets != presets) {
    m_selectableSystemPresets = presets;
    emit selectableSystemPresetsChanged();
  }
  if (oldActivePreset != activePreset()) {
    emit activePresetChanged();
  }
}

static QString providerProfileForPreset(const QString &preset) {
  return preset == QStringLiteral("eco") ? QStringLiteral("power-saver")
                                         : preset;
}

bool PowerController::finishSystemPowerProfile(const QString &preset,
                                               const QVariantMap &result) {
  ++m_profileRevision;
  m_profileOperation = result.value("operation").toMap();
  updateSystemPowerProfile(result);
  if (m_profileOperation.value("result").toString() !=
      QStringLiteral("confirmed")) {
    setStatusMessage(result.value("error").toString());
    return false;
  }
  m_powerPreset = preset;
  emit powerPresetChanged();
  setStatusMessage(result.value("message").toString());
  return saveSettings();
}

void PowerController::applyPowerPresetAsync(
    const QString &preset, std::function<void(bool)> finished) {
  if (preset == QStringLiteral("custom") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY")) {
    setDeferredSettingsPersistence(true);
    const bool ok = applyPowerPreset(preset);
    setDeferredSettingsPersistence(false);
    finished(ok);
    return;
  }
  m_profileMutationPending = true;
  const auto revision = ++m_profileRevision;
  auto *watcher = new QFutureWatcher<QVariantMap>(this);
  connect(watcher, &QFutureWatcherBase::finished, this,
          [this, watcher, preset, revision, finished = std::move(finished)] {
            watcher->deleteLater();
            m_profileMutationPending = false;
            if (revision != m_profileRevision) {
              m_profileOperation = watcher->result().value("operation").toMap();
              m_profileOperation.remove("appliedProfile");
              m_profileOperation.insert("result", "unconfirmed");
              m_profileOperation.insert("readback", "invalidated");
              m_profileOperation.insert("rollback", "unverified");
              setStatusMessage(QStringLiteral(
                  "Profile operation could not be confirmed after a provider "
                  "or system lifecycle change."));
              querySystemPowerProfile();
              finished(false);
              return;
            }
            const auto restoreDefer =
                qScopeGuard([this] { setDeferredSettingsPersistence(false); });
            setDeferredSettingsPersistence(true);
            const bool ok = finishSystemPowerProfile(preset, watcher->result());
            finished(ok);
          });
  watcher->setFuture(QtConcurrent::run(
      &profilePool(), DeviceManagement::changeSystemPowerProfile,
      providerProfileForPreset(preset), false));
}

bool PowerController::setPowerLimit(double watts) {
  if (m_controlClient) {
    setRequestInFlight(true);
    const auto res = m_controlClient->setPowerLimit(m_primaryDeviceId, watts);
    setRequestInFlight(false);
    applyRemoteResult(res);
    emit powerLimitApplied(watts, res.isOk());
    return res.isOk();
  }
  if (!std::isfinite(watts) || watts <= 0.0 || watts > 2000.0) {
    setStatusMessage(QStringLiteral("Invalid power limit value."));
    emit powerLimitApplied(watts, false);
    return false;
  }

  // Constrain to known boundaries if available
  if (m_minPowerLimitW > 0.0 && watts < m_minPowerLimitW) {
    watts = m_minPowerLimitW;
  }
  if (m_maxPowerLimitW > 0.0 && watts > m_maxPowerLimitW) {
    watts = m_maxPowerLimitW;
  }

  ++m_gpuPowerRevision;
  const QString wattsStr = QString::number(static_cast<int>(watts));
  bool success = false;
  QString errorMessage;

  if (qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY")) {
    success = true;
  } else {
    CommandRunner::Result result;
    if (::geteuid() == 0) {
      CommandRunner runner;
      result = runner.run(QStringLiteral("nvidia-smi"),
                          {QStringLiteral("-i"), QStringLiteral("0"),
                           QStringLiteral("-pl"), wattsStr});
    } else {
      PolkitHelper polkit;
      result = polkit.runPrivilegedAction(QStringLiteral("gpu-set-power-limit"),
                                          {QStringLiteral("0"), wattsStr});
    }
    success = result.success();
    errorMessage = result.stderr.trimmed();
  }

  if (success) {
    m_powerLimitW = watts;
    emit powerLimitWChanged();
    setStatusMessage(QStringLiteral("Power limit set to %1 W.").arg(wattsStr));
    emit powerLimitApplied(watts, true);
    saveSettings();
    return true;
  }

  setStatusMessage(
      QStringLiteral("Failed to set power limit: %1").arg(errorMessage));
  emit powerLimitApplied(watts, false);
  return false;
}

bool PowerController::setPersistenceMode(bool enabled) {
  if (m_controlClient) {
    setRequestInFlight(true);
    const auto res =
        m_controlClient->setPersistenceMode(m_primaryDeviceId, enabled);
    setRequestInFlight(false);
    applyRemoteResult(res);
    return res.isOk();
  }
  ++m_gpuPowerRevision;
  const QString flag = enabled ? QStringLiteral("1") : QStringLiteral("0");
  bool success = false;
  QString errorMessage;

  if (qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY")) {
    success = true;
  } else {
    CommandRunner::Result result;
    if (::geteuid() == 0) {
      CommandRunner runner;
      result = runner.run(QStringLiteral("nvidia-smi"),
                          {QStringLiteral("-i"), QStringLiteral("0"),
                           QStringLiteral("-pm"), flag});
    } else {
      PolkitHelper polkit;
      result =
          polkit.runPrivilegedAction(QStringLiteral("gpu-set-persistence-mode"),
                                     {QStringLiteral("0"), flag});
    }
    success = result.success();
    errorMessage = result.stderr.trimmed();
  }

  if (success) {
    m_persistenceModeEnabled = enabled;
    emit persistenceModeChanged();
    setStatusMessage(QStringLiteral("Persistence mode %1.")
                         .arg(enabled ? QStringLiteral("enabled")
                                      : QStringLiteral("disabled")));
    saveSettings();
    return true;
  }

  setStatusMessage(QStringLiteral("Failed to change persistence mode: %1")
                       .arg(errorMessage));
  return false;
}

bool PowerController::applyPowerPreset(const QString &preset) {
  if (m_controlClient) {
    setRequestInFlight(true);
    const auto res = m_controlClient->setPowerPreset(m_primaryDeviceId, preset);
    setRequestInFlight(false);
    applyRemoteResult(res);
    return res.isOk();
  }
  const QString lower = preset.trimmed().toLower();
  if (lower != QStringLiteral("eco") && lower != QStringLiteral("balanced") &&
      lower != QStringLiteral("performance") &&
      lower != QStringLiteral("custom")) {
    setStatusMessage(QStringLiteral("Unknown power preset: %1").arg(preset));
    return false;
  }

  m_profileOperation = {};
  if (lower == QStringLiteral("custom")) {
    const QString oldActivePreset = activePreset();
    m_powerPreset = lower;
    emit powerPresetChanged();
    if (oldActivePreset != activePreset())
      emit activePresetChanged();
    return saveSettings();
  }

  const bool isMock =
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY");

  if (!isMock)
    return finishSystemPowerProfile(
        lower, DeviceManagement::changeSystemPowerProfile(
                   providerProfileForPreset(lower), false));

  m_powerPreset = lower;
  emit powerPresetChanged();
  setStatusMessage(QStringLiteral("Selected fixture power preset."));
  return saveSettings();
}

bool PowerController::resetToDefault() {
  if (m_defaultPowerLimitW > 0.0) {
    return setPowerLimit(m_defaultPowerLimitW);
  }
  if (qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY")) {
    setPowerLimit(150.0);
  }
  return applyPowerPreset(QStringLiteral("balanced"));
}

bool PowerController::setClockOffsets(int coreOffsetMHz, int memoryOffsetMHz) {
  if (m_controlClient) {
    setRequestInFlight(true);
    const auto res = m_controlClient->setClockOffsets(
        m_primaryDeviceId, coreOffsetMHz, memoryOffsetMHz);
    setRequestInFlight(false);
    applyRemoteResult(res);
    emit clockOffsetsApplied(coreOffsetMHz, memoryOffsetMHz, res.isOk());
    return res.isOk();
  }
  const int clampedCore =
      std::clamp(coreOffsetMHz, minCoreOffsetMHz(), maxCoreOffsetMHz());
  const int clampedMem =
      std::clamp(memoryOffsetMHz, minMemoryOffsetMHz(), maxMemoryOffsetMHz());

  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 2000;

  const QString nvidiaSettingsProg =
      CommandRunner::resolveProgramPath(QStringLiteral("nvidia-settings"));

  bool success = false;
  if (!nvidiaSettingsProg.isEmpty()) {
    const auto result =
        runner.run(QStringLiteral("nvidia-settings"),
                   {QStringLiteral("-a"),
                    QStringLiteral("[gpu:0]/GPUGraphicsClockOffset[3]=%1")
                        .arg(clampedCore),
                    QStringLiteral("-a"),
                    QStringLiteral("[gpu:0]/GPUMemoryTransferRateOffset[3]=%1")
                        .arg(clampedMem)},
                   options);
    success = result.success();
  }

  if (qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY")) {
    success = true;
  }

  if (success) {
    m_coreClockOffsetMHz = clampedCore;
    m_memoryClockOffsetMHz = clampedMem;
    emit clockOffsetsChanged();
    const QString coreSign = clampedCore >= 0 ? QStringLiteral("+") : QString();
    const QString memSign = clampedMem >= 0 ? QStringLiteral("+") : QString();
    setStatusMessage(
        QStringLiteral("Clock offsets set to Core: %1%2 MHz, Memory: %3%4 MHz.")
            .arg(coreSign)
            .arg(clampedCore)
            .arg(memSign)
            .arg(clampedMem));
    saveSettings();
    emit clockOffsetsApplied(clampedCore, clampedMem, true);
    return true;
  }

  setStatusMessage(QStringLiteral(
      "Failed to set clock offsets. Ensure Coolbits 8/28 is active."));
  emit clockOffsetsApplied(clampedCore, clampedMem, false);
  return false;
}

bool PowerController::resetClockOffsets() { return setClockOffsets(0, 0); }
