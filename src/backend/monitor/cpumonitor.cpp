// CPU istatistikleri

#include "cpumonitor.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QTextStream>
#include <QtConcurrent>

#include <algorithm>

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

int parseMilliCelsius(const QString &value) {
  bool ok = false;
  const int milliC = value.trimmed().toInt(&ok);
  return ok && milliC > 0 ? milliC / 1000 : 0;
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

int readFirstValidTemperature(const QStringList &paths) {
  for (const QString &path : paths) {
    const int temperatureC = parseMilliCelsius(readFileText(path));
    if (temperatureC > 0) {
      s_cachedCpuTempPath = path;
      return temperatureC;
    }
  }

  return 0;
}

int readCpuTemperatureFromThermalZones() {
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
  const int preferredTemperature = readFirstValidTemperature(preferredPaths);
  if (preferredTemperature > 0) {
    return preferredTemperature;
  }

  // A generic thermal zone may represent a GPU, SSD, or chassis sensor.
  // Prefer an explicit "unavailable" result over presenting that value as CPU.
  return 0;
}

int readCpuTemperatureFromHwmon() {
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
  const int preferredTemperature = readFirstValidTemperature(preferredPaths);
  if (preferredTemperature > 0) {
    return preferredTemperature;
  }

  // Do not relabel an unclassified HWMON sensor as a CPU temperature.
  return 0;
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
  auto result = runner.run(QStringLiteral("sensors"), {QStringLiteral("-u")});
  if (result.success()) {
    static const QRegularExpression inputPattern(
        QStringLiteral(R"(\btemp\d+_input:\s*([+-]?\d+(?:\.\d+)?))"));
    const QStringList lines = result.stdout.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
      const auto match = inputPattern.match(line.trimmed());
      if (!match.hasMatch()) {
        continue;
      }

      bool ok = false;
      const double value = match.captured(1).toDouble(&ok);
      if (ok && value > 0.0) {
        return static_cast<int>(value);
      }
    }
  }

  result = runner.run(QStringLiteral("sensors"));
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
      if (ok && value > 0.0) {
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

int readCpuTemperatureFromSysfs() {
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
    const int cachedTemp = parseMilliCelsius(readFileText(s_cachedCpuTempPath));
    if (cachedTemp > 0) {
      return cachedTemp;
    }
    s_cachedCpuTempPath.clear();
  }

  if (s_negativeSysfsCached && s_negativeSysfsTimer.isValid() &&
      s_negativeSysfsTimer.elapsed() < 60000) {
    return 0;
  }

  const int thermalZoneTemperature = readCpuTemperatureFromThermalZones();
  if (thermalZoneTemperature > 0) {
    s_negativeSysfsCached = false;
    return thermalZoneTemperature;
  }

  const int hwmonTemperature = readCpuTemperatureFromHwmon();
  if (hwmonTemperature > 0) {
    s_negativeSysfsCached = false;
    return hwmonTemperature;
  }

  s_negativeSysfsCached = true;
  s_negativeSysfsTimer.start();
  return 0;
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

CpuMonitor::CpuMonitor(QObject *parent) : QObject(parent) {
  m_timer.setInterval(1000);
  m_timer.setTimerType(Qt::VeryCoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &CpuMonitor::refresh);

  m_sampleTimer.start();
  start();
  refresh();
}

double CpuMonitor::usagePercent() const { return m_usagePercent; }

int CpuMonitor::temperatureC() const { return m_temperatureC; }

QString CpuMonitor::statusMessage() const { return m_statusMessage; }

bool CpuMonitor::available() const { return m_available; }

bool CpuMonitor::running() const { return m_timer.isActive(); }

int CpuMonitor::updateInterval() const { return m_timer.interval(); }

void CpuMonitor::refresh() {
  QFile statFile("/proc/stat");
  if (!statFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
    setAvailable(false);
    setUsagePercent(0.0);
    setTemperatureC(0);
    return;
  }

  QTextStream stream(&statFile);
  const QString firstLine = stream.readLine();

  if (!firstLine.startsWith("cpu ")) {
    setAvailable(false);
    return;
  }

  const QStringList parts = firstLine.split(' ', Qt::SkipEmptyParts);
  if (parts.size() < 8) {
    setAvailable(false);
    return;
  }

  bool ok = true;
  const quint64 user = parts.value(1).toULongLong(&ok);
  if (!ok) {
    setAvailable(false);
    return;
  }

  const quint64 nice = parts.value(2).toULongLong(&ok);
  const quint64 system = parts.value(3).toULongLong(&ok);
  const quint64 idle = parts.value(4).toULongLong(&ok);
  const quint64 iowait = parts.value(5).toULongLong(&ok);
  const quint64 irq = parts.value(6).toULongLong(&ok);
  const quint64 softirq = parts.value(7).toULongLong(&ok);
  const quint64 steal = parts.size() > 8 ? parts.value(8).toULongLong(&ok) : 0;

  if (!ok) {
    setAvailable(false);
    return;
  }

  const quint64 idleAll = idle + iowait;
  const quint64 nonIdle = user + nice + system + irq + softirq + steal;
  const quint64 total = idleAll + nonIdle;
  const qint64 elapsedMs =
      m_sampleTimer.isValid() ? m_sampleTimer.elapsed() : kMinimumUsageSampleMs;

  if (m_prevTotal > 0 && total >= m_prevTotal && idleAll >= m_prevIdle &&
      elapsedMs >= kMinimumUsageSampleMs) {
    const quint64 totalDelta = total - m_prevTotal;
    const quint64 idleDelta = idleAll - m_prevIdle;

    if (totalDelta > 0) {
      const double value = (static_cast<double>(totalDelta - idleDelta) /
                            static_cast<double>(totalDelta)) *
                           100.0;
      setUsagePercent(std::clamp(value, 0.0, 100.0));
    }
  }

  if (m_prevTotal == 0 || elapsedMs >= kMinimumUsageSampleMs) {
    m_prevTotal = total;
    m_prevIdle = idleAll;
    m_sampleTimer.restart();
  }

  int temperatureC = readCpuTemperatureFromSysfs();
  if (temperatureC <= 0) {
    if (m_hasExternalTempSample) {
      temperatureC = m_lastExternalTempC;
    }
    scheduleExternalTemperatureProbe();
  }
  setTemperatureC(temperatureC);
  setStatusMessage(
      temperatureC > 0
          ? tr("CPU temperature is being read from system sensors.")
          : tr("CPU temperature sensor is not exposed by the kernel."));
  setAvailable(true);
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
      setTemperatureC(tempC);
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
