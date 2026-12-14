// CPU istatistikleri

#include "cpumonitor.h"
#include "linuxmetrics.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/hardwareprobe.h"
#include "telemetrycontract.h"
#include <unistd.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QTextStream>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>

namespace {

constexpr qint64 kMinimumUsageSampleMs = 650;
constexpr qint64 kSensorsCacheWindowMs = 15000;

QString readFileText(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }

  return QString::fromUtf8(file.readAll()).trimmed();
}

QString pathOverrideOrDefault(const char *envVarName, const QString &fallback) {
  const QString overridePath = qEnvironmentVariable(envVarName).trimmed();
  return overridePath.isEmpty() ? fallback : overridePath;
}

std::optional<int> parseMilliCelsius(const QString &value) {
  bool ok = false;
  const int milliC = value.trimmed().toInt(&ok);
  if (ok && milliC >= -40000 && milliC <= 150000)
    return milliC / 1000;
  return std::nullopt;
}

bool isPreferredCpuSensorType(const QString &sensorType) {
  const QString lowered = sensorType.trimmed().toLower();
  return lowered.contains(QStringLiteral("cpu")) ||
         lowered.contains(QStringLiteral("pkg")) ||
         lowered.contains(QStringLiteral("package")) ||
         lowered.contains(QStringLiteral("core")) ||
         lowered.contains(QStringLiteral("k10temp")) ||
         lowered.contains(QStringLiteral("tctl")) ||
         lowered.contains(QStringLiteral("tdie")) ||
         lowered.contains(QStringLiteral("x86_pkg_temp"));
}

static QString s_cachedCpuTempPath;

std::optional<int> readFirstValidTemperature(const QStringList &paths) {
  for (const QString &path : paths) {
    const auto temperatureC = parseMilliCelsius(readFileText(path));
    if (temperatureC) {
      s_cachedCpuTempPath = path;
      return temperatureC;
    }
  }

  return std::nullopt;
}

std::optional<int> readCpuTemperatureFromThermalZones() {
  QDir thermalDir(pathOverrideOrDefault("RO_CONTROL_THERMAL_ROOT",
                                        QStringLiteral("/sys/class/thermal")));
  const QFileInfoList entries =
      thermalDir.entryInfoList({QStringLiteral("thermal_zone*")},
                               QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

  QStringList preferredPaths;

  for (const QFileInfo &entry : entries) {
    const QString basePath = entry.absoluteFilePath();
    const QString type = readFileText(basePath + QStringLiteral("/type"));
    const QString tempPath = basePath + QStringLiteral("/temp");

    if (isPreferredCpuSensorType(type)) {
      preferredPaths << tempPath;
    }
  }
  const auto preferredTemperature = readFirstValidTemperature(preferredPaths);
  if (preferredTemperature) {
    return preferredTemperature;
  }

  // A generic thermal zone may represent a GPU, SSD, or chassis sensor.
  // Prefer an explicit "unavailable" result over presenting that value as CPU.
  return std::nullopt;
}

std::optional<int> readCpuTemperatureFromHwmon() {
  QDir hwmonDir(pathOverrideOrDefault("RO_CONTROL_HWMON_ROOT",
                                      QStringLiteral("/sys/class/hwmon")));
  const QFileInfoList entries =
      hwmonDir.entryInfoList({QStringLiteral("hwmon*")},
                             QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

  QStringList preferredPaths;

  for (const QFileInfo &entry : entries) {
    const QString basePath = entry.absoluteFilePath();
    const QString sensorName =
        readFileText(basePath + QStringLiteral("/name")).toLower();
    const bool preferredSensor = isPreferredCpuSensorType(sensorName);

    const QFileInfoList inputs = QDir(basePath).entryInfoList(
        {QStringLiteral("temp*_input")}, QDir::Files, QDir::Name);
    for (const QFileInfo &input : inputs) {
      const QString inputPath = input.absoluteFilePath();
      const QString labelPath =
          inputPath.left(inputPath.size() - QStringLiteral("_input").size()) +
          QStringLiteral("_label");
      const QString label = readFileText(labelPath);
      if (preferredSensor || isPreferredCpuSensorType(label)) {
        preferredPaths << inputPath;
      }
    }
  }
  const auto preferredTemperature = readFirstValidTemperature(preferredPaths);
  if (preferredTemperature) {
    return preferredTemperature;
  }

  // Do not relabel an unclassified HWMON sensor as a CPU temperature.
  return std::nullopt;
}

int parseTemperatureFromPlainText(const QString &text) {
  static const QRegularExpression numberPattern(
      QStringLiteral(R"(([+-]?\d+(?:\.\d+)?))"));
  const auto match = numberPattern.match(text);
  if (!match.hasMatch()) {
    return 0;
  }

  bool ok = false;
  const double value = match.captured(1).toDouble(&ok);
  return ok && value > 0.0 ? static_cast<int>(value) : 0;
}

int readCpuTemperatureFromSensors() {
  if (!CapabilityProbe::isToolAvailable(QStringLiteral("sensors"))) {
    return 0;
  }
  CommandRunner runner;
  const auto result = runner.run(QStringLiteral("sensors"));
  if (!result.success()) {
    return 0;
  }

  static const QRegularExpression preferredLinePattern(
      QStringLiteral(
          R"((package|tctl|tdie|cpu|core)[^:\n]*:\s*[+-]?([0-9]+(?:\.[0-9]+)?))"),
      QRegularExpression::CaseInsensitiveOption);

  const QStringList lines = result.stdout.split(QLatin1Char('\n'));
  for (const QString &line : lines) {
    const auto preferredMatch = preferredLinePattern.match(line);
    if (preferredMatch.hasMatch()) {
      bool ok = false;
      const double value = preferredMatch.captured(2).toDouble(&ok);
      if (ok && value >= 1.0 && value <= 150.0) {
        return static_cast<int>(value);
      }
    }
  }

  return 0;
}

int readCpuTemperatureFromAcpi() {
  if (!CapabilityProbe::isToolAvailable(QStringLiteral("acpi"))) {
    return 0;
  }
  CommandRunner runner;
  const auto result =
      runner.run(QStringLiteral("acpi"), {QStringLiteral("-t")});
  return result.success() ? parseTemperatureFromPlainText(result.stdout) : 0;
}

int readCpuTemperatureFromVcgencmd() {
  if (!CapabilityProbe::isToolAvailable(QStringLiteral("vcgencmd"))) {
    return 0;
  }
  CommandRunner runner;
  const auto result =
      runner.run(QStringLiteral("vcgencmd"), {QStringLiteral("measure_temp")});
  return result.success() ? parseTemperatureFromPlainText(result.stdout) : 0;
}

std::optional<int> readCpuTemperatureFromSysfs() {
  const QString rootsKey =
      pathOverrideOrDefault("RO_CONTROL_THERMAL_ROOT",
                            QStringLiteral("/sys/class/thermal")) +
      QLatin1Char('|') +
      pathOverrideOrDefault("RO_CONTROL_HWMON_ROOT",
                            QStringLiteral("/sys/class/hwmon"));

  static QString s_lastRootsKey;
  static QElapsedTimer s_negativeSysfsTimer;
  static bool s_negativeSysfsCached = false;

  if (s_lastRootsKey != rootsKey) {
    s_cachedCpuTempPath.clear();
    s_negativeSysfsCached = false;
    s_lastRootsKey = rootsKey;
  }

  if (!s_cachedCpuTempPath.isEmpty()) {
    const auto cachedTemp =
        parseMilliCelsius(readFileText(s_cachedCpuTempPath));
    if (cachedTemp) {
      return cachedTemp;
    }
    s_cachedCpuTempPath.clear();
  }

  if (s_negativeSysfsCached && s_negativeSysfsTimer.isValid() &&
      s_negativeSysfsTimer.elapsed() < 60000) {
    return std::nullopt;
  }

  const auto thermalZoneTemperature = readCpuTemperatureFromThermalZones();
  if (thermalZoneTemperature) {
    s_negativeSysfsCached = false;
    return thermalZoneTemperature;
  }

  const auto hwmonTemperature = readCpuTemperatureFromHwmon();
  if (hwmonTemperature) {
    s_negativeSysfsCached = false;
    return hwmonTemperature;
  }

  s_negativeSysfsCached = true;
  s_negativeSysfsTimer.start();
  return std::nullopt;
}

int probeExternalCpuTemperature() {
  const int sensorsTemperature = readCpuTemperatureFromSensors();
  if (sensorsTemperature > 0) {
    return sensorsTemperature;
  }
  const int acpiTemperature = readCpuTemperatureFromAcpi();
  if (acpiTemperature > 0) {
    return acpiTemperature;
  }
  return readCpuTemperatureFromVcgencmd();
}

} // namespace

CpuMonitor::CpuMonitor(QObject *parent, bool deferAuxiliaryProbes)
    : QObject(parent) {
  m_timer.setInterval(1000);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &CpuMonitor::refresh);

  m_sampleTimer.start();
  start();
  m_suppressAuxiliaryProbes = deferAuxiliaryProbes;
  refresh();
  m_suppressAuxiliaryProbes = false;
}

double CpuMonitor::usagePercent() const { return m_usagePercent; }

int CpuMonitor::temperatureC() const { return m_temperatureC; }

QString CpuMonitor::statusMessage() const { return m_statusMessage; }

bool CpuMonitor::available() const { return m_available; }

bool CpuMonitor::running() const { return m_timer.isActive(); }

int CpuMonitor::updateInterval() const { return m_timer.interval(); }

void CpuMonitor::refresh() {
  using namespace RoControl::LinuxMetrics;
  QHash<QString, CpuTicks> current;
  QVariantList processors;
  QVariantMap aggregate;
  const auto lines =
      read(path("RO_CONTROL_PROC_STAT_PATH", "/proc/stat")).split('\n');
  const double ticksPerSecond = sysconf(_SC_CLK_TCK);
  const bool sampleDue = m_previousTicks.isEmpty() ||
                         m_sampleTimer.elapsed() >= kMinimumUsageSampleMs;
  for (const auto &line : lines) {
    if (!line.startsWith("cpu"))
      break;
    const auto fields = line.simplified().split(' ');
    if (fields.size() < 8)
      continue;
    const QString id = QString::fromLatin1(fields.first());
    bool logicalOk = false;
    const int logicalId = id.mid(3).toInt(&logicalOk);
    if (id != "cpu" && (!logicalOk || logicalId < 0))
      continue;
    CpuTicks ticks{};
    bool countersValid = true;
    for (size_t i = 0; i < ticks.size() && i + 1 < size_t(fields.size()); ++i) {
      bool ok = false;
      ticks[i] = fields.at(i + 1).toULongLong(&ok);
      countersValid &= ok;
    }
    if (!countersValid)
      continue;
    current.insert(id, ticks);
    if (!sampleDue)
      continue;
    QVariantMap row;
    if (ticksPerSecond > 0) {
      row.insert("userSeconds", (double(ticks[0]) + ticks[1]) / ticksPerSecond);
      row.insert("systemSeconds", double(ticks[2]) / ticksPerSecond);
      row.insert("idleSeconds", double(ticks[3]) / ticksPerSecond);
      row.insert("ioWaitSeconds", double(ticks[4]) / ticksPerSecond);
    }
    if (m_previousTicks.contains(id)) {
      const auto previous = m_previousTicks.value(id);
      double total = 0, idle = 0;
      bool valid = true;
      for (size_t i = 0; i < ticks.size(); ++i) {
        if (ticks[i] < previous[i]) {
          valid = false;
          break;
        }
        const auto delta = ticks[i] - previous[i];
        total += double(delta);
        if (i == 3 || i == 4)
          idle += double(delta);
      }
      if (valid && total > 0)
        row.insert("usagePercent", (total - idle) * 100.0 / total);
    }
    if (id == "cpu") {
      aggregate = row;
    } else {
      row.insert("id", logicalId);
      processors.append(row);
    }
  }
  if (sampleDue || !current.contains("cpu")) {
    if (!current.contains("cpu") || current.size() != m_previousTicks.size() ||
        std::any_of(current.keyBegin(), current.keyEnd(),
                    [this](const QString &id) {
                      return !m_previousTicks.contains(id);
                    }))
      aggregate.remove("usagePercent");
    const auto load = read(path("RO_CONTROL_LOADAVG_PATH", "/proc/loadavg"))
                          .simplified()
                          .split(' ');
    constexpr const char *loadKeys[] = {"load1", "load5", "load15"};
    for (int i = 0; i < 3 && i < load.size(); ++i) {
      bool ok = false;
      const double value = load.at(i).toDouble(&ok);
      if (ok && std::isfinite(value) && value >= 0)
        aggregate.insert(loadKeys[i], value);
    }
    aggregate.insert("logicalProcessors", processors);
    const auto pressure =
        readPressure(path("RO_CONTROL_CPU_PSI_PATH", "/proc/pressure/cpu"));
    if (!pressure.isEmpty())
      aggregate.insert("pressure", pressure);
    aggregate.insert("statAvailable", current.contains("cpu"));
    m_cpuCapturedAt = QDateTime::currentMSecsSinceEpoch();
    m_cpuMetrics = aggregate;
    m_previousTicks = current.contains("cpu") ? std::move(current)
                                              : QHash<QString, CpuTicks>{};
    m_sampleTimer.restart();
    setUsagePercent(aggregate.value("usagePercent").toDouble());
  }
  setAvailable(m_cpuMetrics.value("statAvailable").toBool());
  if (m_advancedSamplingEnabled && !m_suppressAuxiliaryProbes)
    scheduleHardwareProbe();

  auto temperatureC = readCpuTemperatureFromSysfs();
  if (temperatureC) {
    m_temperatureCapturedAt = QDateTime::currentMSecsSinceEpoch();
    if (m_limitedSensorPath != s_cachedCpuTempPath || !m_limitTimer.isValid() ||
        m_limitTimer.elapsed() >= kSensorsCacheWindowMs) {
      m_limitedSensorPath = s_cachedCpuTempPath;
      m_limitTimer.start();
      m_temperatureLimits.clear();
      if (m_limitedSensorPath.endsWith(QLatin1String("_input"))) {
        const auto channel = m_limitedSensorPath.chopped(6);
        for (const auto &key : {QStringLiteral("deviceCriticalC"),
                                QStringLiteral("deviceMaximumC")}) {
          const auto limit =
              read(channel + (key == "deviceCriticalC" ? "_crit" : "_max"))
                  .toLongLong();
          if (limit > 0 && limit <= 150000)
            m_temperatureLimits.insert(key, limit / 1000.0);
        }
      }
    }
  } else {
    m_limitedSensorPath.clear();
    m_temperatureLimits.clear();
    if (m_hasExternalTempSample && m_lastExternalTempC > 0 &&
        m_externalProbeCooldown.elapsed() < kSensorsCacheWindowMs) {
      temperatureC = m_lastExternalTempC;
    }
    if (!m_suppressAuxiliaryProbes)
      scheduleExternalTemperatureProbe();
  }
  m_temperatureValid = temperatureC.has_value();
  setTemperatureC(temperatureC.value_or(0));
  setStatusMessage(
      temperatureC
          ? tr("CPU temperature is being read from system sensors.")
          : tr("CPU temperature sensor is not exposed by the kernel."));
  emit metricsChanged();
}

void CpuMonitor::scheduleExternalTemperatureProbe() {
  if (m_externalTempProbeInFlight) {
    return;
  }
  if (m_externalProbeCooldown.isValid() &&
      m_externalProbeCooldown.elapsed() < m_externalProbeBackoffMs) {
    return;
  }
  m_externalTempProbeInFlight = true;
  m_externalProbeCooldown.start();
  auto *watcher = new QFutureWatcher<int>(this);
  connect(watcher, &QFutureWatcher<int>::finished, this, [this, watcher]() {
    const int tempC = watcher->result();
    watcher->deleteLater();
    m_externalTempProbeInFlight = false;
    m_hasExternalTempSample = true;
    m_lastExternalTempC = tempC;
    if (tempC > 0) {
      m_externalProbeBackoffMs = kSensorsCacheWindowMs;
      m_temperatureCapturedAt = QDateTime::currentMSecsSinceEpoch();
      m_temperatureValid = true;
      setTemperatureC(tempC);
      emit metricsChanged();
      setStatusMessage(
          tr("CPU temperature is being read from system sensors."));
    } else {
      m_externalProbeBackoffMs = std::min(m_externalProbeBackoffMs * 2, 60000);
    }
  });
  watcher->setFuture(QtConcurrent::run(&probeExternalCpuTemperature));
}

void CpuMonitor::start() {
  if (m_timer.isActive()) {
    return;
  }

  m_timer.start();
  emit runningChanged();
}

void CpuMonitor::stop() {
  if (!m_timer.isActive()) {
    return;
  }

  m_timer.stop();
  emit runningChanged();
}

void CpuMonitor::setUpdateInterval(int intervalMs) {
  if (intervalMs < 250 || m_timer.interval() == intervalMs) {
    return;
  }

  m_timer.setInterval(intervalMs);
  emit updateIntervalChanged();
}

void CpuMonitor::setUsagePercent(double value) {
  if (qFuzzyCompare(m_usagePercent, value)) {
    return;
  }

  m_usagePercent = value;
  emit usagePercentChanged();
}

void CpuMonitor::setTemperatureC(int value) {
  if (m_temperatureC == value) {
    return;
  }

  m_temperatureC = value;
  emit temperatureCChanged();
}

void CpuMonitor::setStatusMessage(const QString &value) {
  if (m_statusMessage == value) {
    return;
  }

  m_statusMessage = value;
  emit statusMessageChanged();
}

void CpuMonitor::setAvailable(bool value) {
  if (m_available == value) {
    return;
  }

  m_available = value;
  emit availableChanged();
}

QVariantMap CpuMonitor::metrics() const {
  auto result = m_cpuMetrics;
  auto meta = RoControl::sampleMetadata(m_cpuCapturedAt, available(),
                                        "/proc/stat", updateInterval() * 3LL);
  result.insert("meta", meta);
  if (!meta.value("valid").toBool())
    result.remove("usagePercent");
  auto hardware = m_hardwareMetrics;
  hardware.insert("meta", RoControl::sampleMetadata(
                              m_hardwareCapturedAt,
                              !m_hardwareMetrics.isEmpty(), "sysfs", 15000));
  result.insert("hardware", hardware);
  const auto tempMeta = RoControl::sampleMetadata(
      m_temperatureCapturedAt, m_temperatureValid, "cpu sensors", 15000);
  result.insert("temperatureMeta", tempMeta);
  if (tempMeta.value("valid").toBool()) {
    result.insert("temperatureC", temperatureC());
    result.insert(m_temperatureLimits);
  }
  return result;
}

QVariantMap CpuMonitor::batteryMetrics() const {
  auto result = m_batteryMetrics;
  result.insert("meta", RoControl::sampleMetadata(
                            result.value("capturedAtUtcMs").toLongLong(),
                            result.value("sourceAvailable").toBool(),
                            "power_supply", 15000));
  return result;
}

void CpuMonitor::setAdvancedSamplingEnabled(bool enabled) {
  const bool changed = (m_advancedSamplingEnabled != enabled);
  m_advancedSamplingEnabled = enabled;
  if (changed && enabled && !m_suppressAuxiliaryProbes)
    scheduleHardwareProbe();
}

int CpuMonitor::remainingInitialSampleMs() const {
  if (m_cpuMetrics.contains(QStringLiteral("usagePercent")) ||
      !m_sampleTimer.isValid()) {
    return 0;
  }
  // Match the minimum applied by refresh(), including at faster UI cadences.
  return static_cast<int>(
      std::max<qint64>(0, kMinimumUsageSampleMs - m_sampleTimer.elapsed()));
}

void CpuMonitor::scheduleHardwareProbe() {
  if (m_hardwareInFlight ||
      (m_hardwareTimer.isValid() && m_hardwareTimer.elapsed() < 4000))
    return;
  m_hardwareTimer.start();
  m_hardwareInFlight = true;
  using Snapshots = std::pair<QVariantMap, QVariantMap>;
  auto *watcher = new QFutureWatcher<Snapshots>(this);
  connect(watcher, &QFutureWatcher<Snapshots>::finished, this, [this, watcher] {
    auto [hardware, battery] = watcher->result();
    watcher->deleteLater();
    m_hardwareInFlight = false;
    QHash<QString, double> previousEnergy;
    for (const auto &entry :
         m_hardwareMetrics.value("energyDomains").toList()) {
      const auto domain = entry.toMap();
      previousEnergy.insert(domain.value("id").toString(),
                            domain.value("energyJ").toDouble());
    }
    auto domains = hardware.value("energyDomains").toList();
    const auto elapsed = m_energyTimer.isValid() ? m_energyTimer.elapsed() : 0;
    if (elapsed > 0 && elapsed < 15000) {
      for (auto &entry : domains) {
        auto domain = entry.toMap();
        const auto id = domain.value("id").toString();
        const double energy = domain.value("energyJ").toDouble();
        if (previousEnergy.contains(id) && energy >= previousEnergy.value(id))
          domain.insert("powerW",
                        (energy - previousEnergy.value(id)) * 1000 / elapsed);
        entry = domain;
      }
    }
    if (!domains.isEmpty())
      hardware.insert("energyDomains", domains);
    m_energyTimer.start();
    m_hardwareCapturedAt = battery.value("capturedAtUtcMs").toLongLong();
    m_hardwareMetrics = std::move(hardware);
    m_batteryMetrics = std::move(battery);
    emit metricsChanged();
  });
  watcher->setFuture(QtConcurrent::run([] {
    return Snapshots{RoControl::HardwareProbe::readCpuHardwareMetrics(),
                     RoControl::HardwareProbe::readBatteryMetrics()};
  }));
}
