#include "gpumonitor.h"
#include "linuxmetrics.h"
#include "nvidia/detector.h"
#include "processmonitor.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/policystore.h"
#include "system/providercontract.h"
#include "telemetrycontract.h"
#include <cmath>
#include <limits>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <QSettings>
#include <QTextStream>
#include <QThreadPool>
#include <QtConcurrent>
#include <algorithm>

#include <time.h>
#include <unistd.h>

namespace {

QString normalizedMetricField(const QString &field) {
  static const QRegularExpression bracketRegex(
      QStringLiteral(R"(\s*\[[^\]]+\]\s*)"));
  static const QRegularExpression percentRegex(QStringLiteral(R"(\s*%\s*)"));
  static const QRegularExpression wattRegex(
      QStringLiteral(R"(\s*w\b)"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression mhzRegex(
      QStringLiteral(R"(\s*mhz\b)"), QRegularExpression::CaseInsensitiveOption);

  QString normalized = field.trimmed();
  normalized.remove(bracketRegex);
  normalized.remove(percentRegex);
  normalized.remove(wattRegex);
  normalized.remove(mhzRegex);
  return normalized.trimmed();
}

bool parseMetricInt(const QString &field, int *value) {
  if (value == nullptr) {
    return false;
  }

  const QString normalized = normalizedMetricField(field);
  if (normalized.isEmpty() ||
      normalized.compare(QStringLiteral("n/a"), Qt::CaseInsensitive) == 0 ||
      normalized.compare(QStringLiteral("not supported"),
                         Qt::CaseInsensitive) == 0 ||
      normalized.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) == 0) {
    return false;
  }

  // Newer drivers print decimals for values that used to be whole numbers,
  // such as the temperature ("46.30").
  bool ok = false;
  const double parsedValue = normalized.toDouble(&ok);
  if (!ok || !std::isfinite(parsedValue) ||
      std::abs(parsedValue) > std::numeric_limits<int>::max()) {
    return false;
  }

  *value = qRound(parsedValue);
  return true;
}

bool parseMetricDouble(const QString &field, double *value) {
  if (value == nullptr) {
    return false;
  }

  static const QRegularExpression wattRegex(
      QStringLiteral(R"(\s*w\b)"), QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression mhzRegex(
      QStringLiteral(R"(\s*mhz\b)"), QRegularExpression::CaseInsensitiveOption);

  QString normalized = normalizedMetricField(field);
  normalized.remove(wattRegex);
  normalized.remove(mhzRegex);
  if (normalized.isEmpty() ||
      normalized.compare(QStringLiteral("n/a"), Qt::CaseInsensitive) == 0 ||
      normalized.compare(QStringLiteral("not supported"),
                         Qt::CaseInsensitive) == 0 ||
      normalized.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) == 0) {
    return false;
  }

  bool ok = false;
  const double parsedValue = normalized.toDouble(&ok);
  if (!ok) {
    return false;
  }

  *value = parsedValue;
  return true;
}

QString drmRootPath() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_DRM_ROOT").trimmed();
  return overridePath.isEmpty() ? QStringLiteral("/sys/class/drm")
                                : overridePath;
}

QString readFileText(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }

  return QString::fromUtf8(file.readAll()).trimmed();
}

bool readIntegerFile(const QString &path, qint64 *value) {
  if (value == nullptr) {
    return false;
  }

  bool ok = false;
  const qint64 parsedValue = readFileText(path).toLongLong(&ok);
  if (!ok) {
    return false;
  }

  *value = parsedValue;
  return true;
}

QFileInfoList deviceHwmons(const QString &devicePath) {
  const auto filter = QDir::Dirs | QDir::NoDotAndDotDot;
  auto entries = QDir(devicePath + QStringLiteral("/hwmon"))
                     .entryInfoList({QStringLiteral("hwmon*")}, filter);
  // Some device layouts expose hwmon directories directly.
  entries.append(
      QDir(devicePath).entryInfoList({QStringLiteral("hwmon[0-9]*")}, filter));
  return entries;
}

bool readFirstTemperatureFromHwmon(const QString &basePath, int *value) {
  for (const QFileInfo &entry : deviceHwmons(basePath)) {
    const QFileInfoList inputs =
        QDir(entry.absoluteFilePath())
            .entryInfoList({QStringLiteral("temp*_input")}, QDir::Files,
                           QDir::Name);
    for (const QFileInfo &input : inputs) {
      qint64 milliC = 0;
      if (readIntegerFile(input.absoluteFilePath(), &milliC) &&
          milliC >= 1000 && milliC <= 150000) {
        *value = static_cast<int>(milliC / 1000);
        return true;
      }
    }
  }

  return false;
}

QMap<QString, QString> drmCards() {
  QMap<QString, QString> devices;
  const auto cards = QDir(drmRootPath())
                         .entryInfoList({QStringLiteral("card*")},
                                        QDir::Dirs | QDir::NoDotAndDotDot);
  static const QRegularExpression cardName(QStringLiteral(R"(^card\d+$)"));
  for (const auto &card : cards) {
    if (cardName.match(card.fileName()).hasMatch()) {
      const auto device =
          QFileInfo(card.absoluteFilePath() + QStringLiteral("/device"))
              .canonicalFilePath();
      if (!device.isEmpty()) {
        devices.insert(device, card.absoluteFilePath());
      }
    }
  }
  return devices;
}

QString singleDrmDevice() {
  const auto devices = drmCards();
  return devices.size() == 1 ? devices.firstKey() : QString();
}

bool readGenericLinuxGpuMetrics(const QString &devicePath, int *temperatureC,
                                int *utilizationPercent, int *memoryUsedMiB,
                                int *memoryTotalMiB) {
  bool anyMetric = false;
  int tempValue = 0;
  if (temperatureC != nullptr &&
      readFirstTemperatureFromHwmon(devicePath, &tempValue)) {
    *temperatureC = tempValue;
    anyMetric = true;
  }

  qint64 busyPercent = 0;
  if (utilizationPercent != nullptr &&
      readIntegerFile(devicePath + QStringLiteral("/gpu_busy_percent"),
                      &busyPercent) &&
      busyPercent >= 0 && busyPercent <= 100) {
    *utilizationPercent = static_cast<int>(busyPercent);
    anyMetric = true;
  }

  qint64 usedBytes = 0;
  qint64 totalBytes = 0;
  const bool usedOk = readIntegerFile(
      devicePath + QStringLiteral("/mem_info_vram_used"), &usedBytes);
  const bool totalOk = readIntegerFile(
      devicePath + QStringLiteral("/mem_info_vram_total"), &totalBytes);
  constexpr auto bytesPerMiB = 1024 * 1024;
  if (usedOk && totalOk && totalBytes > 0 && usedBytes >= 0 &&
      usedBytes <= totalBytes &&
      totalBytes / bytesPerMiB <= std::numeric_limits<int>::max()) {
    if (memoryUsedMiB != nullptr) {
      *memoryUsedMiB = static_cast<int>(usedBytes / bytesPerMiB);
    }
    if (memoryTotalMiB != nullptr) {
      *memoryTotalMiB = static_cast<int>(totalBytes / bytesPerMiB);
    }
    anyMetric = true;
  }

  return anyMetric && singleDrmDevice() == devicePath;
}

QString pciAddress(const QString &busId) {
  static const QRegularExpression expression(QStringLiteral(
      R"(\A(?:0000)?([0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\.[0-7])\z)"));
  return expression.match(busId.toLower()).captured(1);
}

void insertDrmMetric(QVariantMap &metrics, const QString &path,
                     const QString &key, double scale = 1.0, qint64 minimum = 0,
                     qint64 maximum = std::numeric_limits<int>::max(),
                     QVariantMap *evidence = nullptr) {
  if (metrics.contains(key))
    return;
  QFile file(path);
  QString state;
  if (file.open(QIODevice::ReadOnly)) {
    bool ok = false;
    const auto value = file.readAll().trimmed().toLongLong(&ok);
    if (file.error() != QFileDevice::NoError)
      state = QStringLiteral("unavailable");
    else if (!ok || value < minimum || value > maximum)
      state = QStringLiteral("invalid");
    else {
      state = QStringLiteral("valid");
      metrics.insert(key, value * scale);
    }
  } else if (file.error() == QFileDevice::PermissionsError) {
    state = QStringLiteral("unauthorized");
  } else if (QFileInfo(path).exists()) {
    state = QStringLiteral("unavailable");
  }
  if (evidence && !state.isEmpty() &&
      (!evidence->contains(key) || state == "valid"))
    evidence->insert(
        key, QVariantMap{{"source", path}, {"measurementState", state}});
}

void readDrmSensors(const QString &devicePath, QVariantMap &metrics,
                    QVariantMap &evidence) {
  QVariantList temperatures;
  for (const auto &hwmon : deviceHwmons(devicePath)) {
    const auto base = hwmon.absoluteFilePath();
    const auto inputs = QDir(base).entryInfoList({"temp*_input"}, QDir::Files);
    for (const auto &input : inputs) {
      qint64 milliC = 0;
      if (!readIntegerFile(input.absoluteFilePath(), &milliC) ||
          milliC < -273150 || milliC > 150000)
        continue;
      const auto label =
          readFileText(input.absoluteFilePath().chopped(6) + "_label");
      const auto semantic = label.toLower();
      const auto temperature = milliC / 1000.0;
      QVariantMap sensor{{"source", hwmon.fileName() + "/" + input.fileName()},
                         {"label", label},
                         {"temperatureC", temperature}};
      const auto channel = input.absoluteFilePath().chopped(6);
      qint64 limit = 0;
      if (readIntegerFile(channel + "_crit", &limit) && limit > 0 &&
          limit <= 150000)
        sensor.insert("criticalC", limit / 1000.0);
      if (readIntegerFile(channel + "_max", &limit) && limit > 0 &&
          limit <= 150000 &&
          (!sensor.contains("criticalC") ||
           limit / 1000.0 < sensor.value("criticalC").toDouble()))
        sensor.insert("maximumC", limit / 1000.0);
      temperatures.append(sensor);
      const auto set = [&](const QString &key) {
        if (!metrics.contains(key)) {
          metrics.insert(key, temperature);
          evidence.insert(key,
                          QVariantMap{{"source", input.absoluteFilePath()}});
        }
      };
      if (semantic == "junction" || semantic == "hotspot")
        set("hotspotTemperatureC");
      else if (semantic == "mem" || semantic == "memory" || semantic == "vram")
        set("memoryTemperatureC");
      else if (semantic == "edge" || semantic == "gpu")
        set("temperatureC");
    }

    constexpr auto unlimited = std::numeric_limits<qint64>::max();
    insertDrmMetric(metrics, base + "/freq1_input", "graphicsClockMHz", 1e-6, 0,
                    unlimited, &evidence);
    insertDrmMetric(metrics, base + "/freq2_input", "memoryClockMHz", 1e-6, 0,
                    unlimited, &evidence);
    insertDrmMetric(metrics, base + "/power1_average", "powerDrawW", 1e-6, 0,
                    unlimited, &evidence);
    insertDrmMetric(metrics, base + "/power1_input", "powerDrawW", 1e-6, 0,
                    unlimited, &evidence);
    insertDrmMetric(metrics, base + "/fan1_input", "fanRpm", 1, 0,
                    std::numeric_limits<int>::max(), &evidence);
  }

  if (!temperatures.isEmpty()) {
    metrics.insert("temperatureSensors", temperatures);
    if (temperatures.size() == 1 &&
        temperatures.first().toMap().value("label").toString().isEmpty())
      metrics.insert("temperatureC",
                     temperatures.first().toMap().value("temperatureC"));
  }
}

void readDrmMemory(const QString &base, QVariantMap &metrics,
                   QVariantMap &evidence) {
  constexpr auto unlimited = std::numeric_limits<qint64>::max();
  constexpr double miBPerByte = 1.0 / (1024.0 * 1024);
  insertDrmMetric(metrics, base + "_total", "memoryTotalMiB", miBPerByte, 1,
                  unlimited, &evidence);
  insertDrmMetric(metrics, base + "_used", "memoryUsedMiB", miBPerByte, 0,
                  unlimited, &evidence);
  if (metrics.contains("memoryTotalMiB") &&
      metrics.value("memoryUsedMiB").toDouble() >
          metrics.value("memoryTotalMiB").toDouble()) {
    metrics.remove("memoryUsedMiB");
    evidence.insert("memoryUsedMiB",
                    QVariantMap{{"source", base + "_used"},
                                {"measurementState", "invalid"}});
  }
}

QVariantMap drmMetrics(const QString &path, const QString &card) {
  using namespace RoControl;
  const auto identity = HardwareProbe::describeDrmGpu(
      path, pciAddress(QFileInfo(path).fileName()));
  const auto provider = ProviderRegistry::drmGpuProviderId(identity);
  QVariantMap metrics = identity.toJson().toVariantMap();
  metrics.remove("integrated"); // The PCI name heuristic is not a memory probe.
  metrics.insert("pciAddress", identity.pciSlot);
  metrics.insert("drmCard", QFileInfo(card).fileName());
  metrics.insert("alternativeId", identity.alternativeId);
  metrics.insert("name", identity.model);
  metrics.insert("gpuClass", identity.gpuClass);
  metrics.insert("providerId", provider);
  metrics.insert("availableProviders", QStringList{provider});
  metrics.insert("runtimePowerStatus", identity.runtimePowerStatus);
  metrics.insert("bootVgaKnown", identity.bootVgaKnown);
  if (identity.bootVgaKnown)
    metrics.insert("bootVga", identity.bootVga);

  // Do not probe live hwmon/DRM registers on a runtime-suspended GPU, as
  // sysfs reads can wake a D3cold discrete GPU purely for monitoring.
  if (identity.runtimePowerStatus == QStringLiteral("suspended")) {
    metrics.insert("providerStatus", QStringLiteral("suspended"));
    metrics.insert("availabilityState", QStringLiteral("suspended"));
    metrics.insert("providerError",
                   QStringLiteral("GPU is runtime-suspended; live telemetry "
                                  "skipped to avoid waking device."));
    return metrics;
  }

  QVariantMap evidence;
  readDrmSensors(path, metrics, evidence);
  if (provider == "amd.amdgpu" || provider == "linux.drm") {
    insertDrmMetric(metrics, path + "/gpu_busy_percent", "utilizationPercent",
                    1, 0, 100, &evidence);
    readDrmMemory(path + "/mem_info_vram", metrics, evidence);
    if (metrics.contains("memoryTotalMiB")) {
      metrics.insert("memoryKind", "driver-reported");
      metrics.insert("memoryScope", "driver-vram");
    }
  } else if (provider == "intel.i915") {
    insertDrmMetric(metrics, card + "/gt_act_freq_mhz", "graphicsClockMHz");
    insertDrmMetric(metrics, card + "/gt/gt0/rps_act_freq_mhz",
                    "graphicsClockMHz");
    if (!identity.integrated) {
      readDrmMemory(path + "/mem_info_vram", metrics, evidence);
      if (metrics.contains("memoryTotalMiB"))
        metrics.insert("memoryKind", "driver-reported");
    }
  } else if (provider == "intel.xe") {
    insertDrmMetric(metrics, path + "/tile0/gt0/freq0/act_freq",
                    "graphicsClockMHz");
    qint64 idleMs = 0;
    if (readIntegerFile(path + "/tile0/gt0/gtidle/idle_residency_ms",
                        &idleMs) &&
        idleMs >= 0)
      metrics.insert("gtIdleMs", idleMs);
    const auto tiles = QDir(path).entryList({"tile[0-9]*"}, QDir::Dirs);
    qint64 localBytes = 0;
    bool complete = !tiles.isEmpty();
    for (const auto &tile : tiles) {
      qint64 bytes = 0;
      if (!readIntegerFile(path + "/" + tile + "/vram0/total_bytes", &bytes) ||
          bytes <= 0 ||
          bytes > std::numeric_limits<qint64>::max() - localBytes) {
        complete = false;
        break;
      }
      localBytes += bytes;
    }
    if (complete) {
      metrics.insert("memoryKind", "dedicated");
      metrics.insert("memoryTotalMiB", localBytes / (1024.0 * 1024));
    }
  }

  if (provider.startsWith("intel.") && !metrics.contains("powerDrawW")) {
    for (const auto &hwmon : deviceHwmons(path)) {
      qint64 microjoules = 0;
      if (readIntegerFile(hwmon.absoluteFilePath() + "/energy1_input",
                          &microjoules) &&
          microjoules >= 0) {
        metrics.insert("energyMicroJ", microjoules);
        metrics.insert("energySensor", hwmon.absoluteFilePath());
        break;
      }
    }
  }
  if (provider.startsWith("intel.") && identity.integrated &&
      !metrics.contains("memoryTotalMiB"))
    metrics.insert("memoryKind", "shared");
  if (provider == "amd.amdgpu" && identity.integrated &&
      !identity.rawName.contains("Vega", Qt::CaseInsensitive))
    metrics.insert("memoryKind", "shared");
  if (identity.gpuClass == QStringLiteral("virtual") &&
      !metrics.contains("memoryKind"))
    metrics.insert("memoryKind", "shared");

  if (!evidence.isEmpty())
    metrics.insert("metricEvidence", evidence);
  return metrics;
}

bool allNvidiaDrmDevicesSuspended(const QMap<QString, QString> &cards) {
  bool foundNvidia = false;
  for (auto it = cards.cbegin(); it != cards.cend(); ++it) {
    if (readFileText(it.key() + QStringLiteral("/vendor"))
            .compare(QStringLiteral("0x10de"), Qt::CaseInsensitive) == 0) {
      foundNvidia = true;
      const QString status =
          readFileText(it.key() + QStringLiteral("/power/runtime_status"))
              .toLower();
      if (status != QStringLiteral("suspended")) {
        return false;
      }
    }
  }
  return foundNvidia;
}

void applyDrmCounterDeltas(QVariantMap &metrics, const QVariantMap &previous,
                           qint64 elapsedMs) {
  if (elapsedMs <= 0 ||
      metrics.value("deviceId") != previous.value("deviceId") ||
      metrics.value("providerId") != previous.value("providerId"))
    return;

  const auto delta = [&](const QString &key) -> qint64 {
    if (!metrics.contains(key) || !previous.contains(key))
      return -1;
    return metrics.value(key).toLongLong() - previous.value(key).toLongLong();
  };
  const auto idleMs = delta("gtIdleMs");
  if (idleMs >= 0 && idleMs <= elapsedMs) {
    // RC6 residency describes GT0 activity, not aggregate engine utilization.
    metrics.insert("graphicsActivePercent",
                   100.0 * (elapsedMs - idleMs) / elapsedMs);
  }
  const auto energy = delta("energyMicroJ");
  if (!metrics.contains("powerDrawW") && energy >= 0 &&
      metrics.value("energySensor") == previous.value("energySensor"))
    metrics.insert("powerDrawW", energy / (elapsedMs * 1000.0));
}

void readAuxiliaryTemperatures(const QString &devicePath, int &hotspot,
                               int &memory) {
  for (const auto &hwmon : deviceHwmons(devicePath)) {
    const auto inputs =
        QDir(hwmon.absoluteFilePath())
            .entryInfoList({QStringLiteral("temp*_input")}, QDir::Files);
    for (const auto &input : inputs) {
      const auto base = input.absoluteFilePath().chopped(6);
      const auto label =
          readFileText(base + QStringLiteral("_label")).toLower();
      qint64 milliC = 0;
      if (!readIntegerFile(input.absoluteFilePath(), &milliC) ||
          milliC < 1000 || milliC > 150000) {
        continue;
      }
      const auto celsius = static_cast<int>(milliC / 1000);
      if (label.contains(QStringLiteral("junction")) ||
          label.contains(QStringLiteral("hotspot"))) {
        hotspot = qMax(hotspot, celsius);
      } else if (label.contains(QStringLiteral("mem")) ||
                 label.contains(QStringLiteral("vram"))) {
        memory = qMax(memory, celsius);
      }
    }
  }
}

bool validUuid(const QString &uuid) {
  static const QRegularExpression pattern(
      QStringLiteral(R"(\AGPU-[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\z)"));
  return pattern.match(uuid).hasMatch();
}

QString selectionPath() {
  if (::geteuid() == 0 &&
      qEnvironmentVariable("RO_CONTROL_POLICY_FILE").trimmed().isEmpty()) {
    return RoControl::PolicyStore::machinePolicyFilePath() +
           QStringLiteral(".gpu-selection");
  }
  return QSettings().fileName() + QStringLiteral(".gpu-selection");
}

QVariantMap nvidiaMetrics(const QStringList &fields) {
  QVariantMap metrics{{"providerId", "nvidia.smi"},
                      {"memoryKind", "framebuffer"},
                      {"vendor", "NVIDIA"},
                      {"driver", "nvidia"}};
  QVariantMap evidence;
  const auto missing = [&](int column, const char *key) {
    if (column >= fields.size())
      return;
    const auto value =
        fields.at(column).trimmed().toLower().remove('[').remove(']');
    const bool unsupported = value == "not supported";
    const bool unavailable =
        value.isEmpty() || value == "n/a" || value == "not available";
    evidence.insert(
        key,
        QVariantMap{{"source", "nvidia.smi"},
                    {"supportState", unsupported ? "unsupported" : "unknown"},
                    {"measurementState", unsupported   ? "unsupported"
                                         : unavailable ? "unavailable"
                                                       : "invalid"}});
  };
  const auto setInt = [&](int column, const char *key, int maximum,
                          int minimum = 0) {
    int value = 0;
    if (parseMetricInt(fields.value(column), &value) && value >= minimum &&
        value <= maximum)
      metrics.insert(key, value);
    else
      missing(column, key);
  };
  const auto setPower = [&](int column, const char *key) {
    double value = 0;
    if (parseMetricDouble(fields.value(column), &value) &&
        std::isfinite(value) && value >= 0)
      metrics.insert(key, value);
    else
      missing(column, key);
  };
  setInt(1, "temperatureC", 150, 1);
  setInt(2, "utilizationPercent", 100);
  setInt(3, "vramUsedMiB", std::numeric_limits<int>::max());
  setInt(4, "vramTotalMiB", std::numeric_limits<int>::max(), 1);
  setInt(5, "fanSpeedPercent", 100);
  setPower(6, "powerDrawW");
  setPower(7, "powerLimitW");
  setInt(8, "graphicsClockMHz", std::numeric_limits<int>::max());
  setInt(9, "memoryClockMHz", std::numeric_limits<int>::max());
  if (metrics.contains("vramTotalMiB") &&
      metrics.value("vramUsedMiB").toInt() >
          metrics.value("vramTotalMiB").toInt()) {
    metrics.remove("vramUsedMiB");
    missing(3, "vramUsedMiB");
  }
  if (metrics.contains("vramTotalMiB"))
    metrics.insert("memoryTotalMiB", metrics.value("vramTotalMiB"));
  if (metrics.contains("vramUsedMiB"))
    metrics.insert("memoryUsedMiB", metrics.value("vramUsedMiB"));
  if (evidence.contains("vramTotalMiB"))
    evidence.insert("memoryTotalMiB", evidence.value("vramTotalMiB"));
  if (evidence.contains("vramUsedMiB"))
    evidence.insert("memoryUsedMiB", evidence.value("vramUsedMiB"));
  if (!evidence.isEmpty())
    metrics.insert("metricEvidence", evidence);
  return metrics;
}

QStringList measurementFields(QStringList row) {
  row.removeAt(3);
  row.removeAt(2);
  row.removeAt(0);
  return row;
}

QVariantList parseInventory(const QString &csv, int columns) {
  QVariantList devices;
  QSet<int> indexes;
  QSet<QString> uuids;
  QSet<QString> pciAddresses;
  const auto lines = csv.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (const auto &line : lines) {
    const auto fields = line.split(QLatin1Char(','));
    bool ok = false;
    const int index = fields.value(0).trimmed().toInt(&ok);
    const auto rawUuid = fields.value(2).trimmed();
    const auto uuid = QStringLiteral("GPU-") + rawUuid.mid(4).toLower();
    const auto address = pciAddress(fields.value(3).trimmed());
    if (fields.size() != columns || !ok || index < 0 ||
        !rawUuid.startsWith(QStringLiteral("GPU-")) || !validUuid(uuid) ||
        indexes.contains(index) || uuids.contains(uuid) || address.isEmpty() ||
        pciAddresses.contains(address)) {
      return {};
    }
    indexes.insert(index);
    uuids.insert(uuid);
    pciAddresses.insert(address);
    devices.append(
        QVariantMap{{QStringLiteral("index"), index},
                    {QStringLiteral("name"),
                     NvidiaDetector::cleanGpuName(fields.at(1).trimmed(),
                                                  QStringLiteral("NVIDIA"))},
                    {QStringLiteral("uuid"), uuid},
                    {QStringLiteral("pciBusId"), fields.at(3).trimmed()}});
  }
  return devices;
}

} // namespace

namespace {
// QDeadlineTimer uses the same monotonic clock in every thread.
qint64 monotonicNowMs() {
  return QDeadlineTimer::current(Qt::PreciseTimer).deadline();
}

constexpr qsizetype kSamplingTimelineCapacity = 128;

// Thermal queries must not queue behind CPU, disk, process or OEM work in Qt's
// global pool, which can have a single worker in small VMs and containers. Two
// workers let a new selection's query run while a superseded one finishes.
QThreadPool &thermalSamplingPool() {
  static QThreadPool pool;
  static const bool configured = [] {
    pool.setMaxThreadCount(2);
    return true;
  }();
  Q_UNUSED(configured);
  return pool;
}
} // namespace

struct GpuMonitor::Sample {
  QDeadlineTimer deadline;
  qint64 capturedAt = 0;
  bool nvidiaQueryFailed = false;
  bool nvidiaAsleep = false;
  qint64 queryDurationMs = 0;
  qint64 workerStartedMonotonicMs = 0;
  qint64 capturedMonotonicMs = 0;
  qint64 drmCapturedAt = 0;
  qint64 drmMonotonicMs = 0;
  QVariantMap extra;
  QString devicePath;
  QString pciAddress;
  QVariantList devices;
  QHash<QString, QVariantMap> monitoringSamples;
  QVariantList monitoringDevices;
  QStringList fields;
  QString uuid;
  QString drmDevice;
  int index = -1;
  int hotspot = 0;
  int memory = 0;
};

GpuMonitor::GpuMonitor(QObject *parent, bool processSamplingEnabled,
                       bool captureSamplingReceipt)
    : QObject(parent), m_processSamplingEnabled(processSamplingEnabled) {
  if (captureSamplingReceipt) {
    // Two hours at 250 ms with headroom. Preserve the first records and
    // account for any overflow without I/O on the sampling path.
    m_receiptLimit = 32768;
    m_samplingReceipt.reserve(m_receiptLimit);
  }

  QSettings settings;
  m_selectedGpuIndex =
      settings.value(QStringLiteral("gpu/selectedIndex"), 0).toInt();
  if (m_selectedGpuIndex < 0) {
    m_selectedGpuIndex = 0;
  }

  QFile selection(selectionPath());
  if (selection.exists()) {
    if (selection.open(QIODevice::ReadOnly)) {
      const auto fields = QString::fromLatin1(selection.read(128))
                              .trimmed()
                              .split(QLatin1Char(' '));
      bool ok = false;
      const int index = fields.value(0).toInt(&ok);
      if (fields.size() == 2 && ok && index >= 0 && validUuid(fields.at(1)) &&
          selection.atEnd()) {
        m_selectedGpuIndex = index;
        m_selectedGpuUuid = fields.at(1);
      }
    }
    m_invalidSelectionFile = m_selectedGpuUuid.isEmpty();
    if (m_invalidSelectionFile) {
      qWarning("Could not read the saved GPU selection");
    }
  }

  connect(this, &GpuMonitor::metricsChanged, this,
          &GpuMonitor::hardwareOverviewChanged);
  m_timer.setInterval(1000);
  m_timer.setTimerType(Qt::CoarseTimer);
  m_samplingClock.start();
  connect(&m_timer, &QTimer::timeout, this, [this] {
    const auto now = m_samplingClock.elapsed();
    m_eventLoopDelayMs = qMax<qint64>(0, now - m_nextTimerTickMs);
    m_nextTimerTickMs = now + m_timer.interval();
    recordTiming(TimingEvent::Tick, monotonicNowMs(), m_generation,
                 m_eventLoopDelayMs);
    refreshAsync();
  });

  m_thermalExpiry.setSingleShot(true);
  m_thermalExpiry.setTimerType(Qt::PreciseTimer);
  connect(&m_thermalExpiry, &QTimer::timeout, this, [this] {
    // Without the timer, no other sample was due.
    if (m_timer.isActive())
      ++m_staleSamples;
    clearMetrics();
    setAvailable(false);
    setStatusMessage(tr("GPU temperature measurement expired."));
  });

  start();
  refresh();
  if (!selection.exists() &&
      settings.contains(QStringLiteral("gpu/selectedIndex")) &&
      !m_selectedGpuUuid.isEmpty() &&
      !saveSelection(m_selectedGpuIndex, m_selectedGpuUuid)) {
    qWarning("Could not migrate GPU selection to a stable identity");
  }
}

bool GpuMonitor::available() const { return m_available; }

bool GpuMonitor::running() const { return m_timer.isActive(); }

QString GpuMonitor::gpuName() const {
  return NvidiaDetector::localizeGpuName(m_gpuName);
}

GpuMonitor::ThermalSample GpuMonitor::thermalSample() const {
  return m_thermalSample;
}

int GpuMonitor::temperatureC() const {
  return m_thermalSample.isValid() ? m_temperatureC : 0;
}

int GpuMonitor::hotspotTemperatureC() const { return m_hotspotTemperatureC; }

int GpuMonitor::memoryTemperatureC() const { return m_memoryTemperatureC; }

int GpuMonitor::utilizationPercent() const { return m_utilizationPercent; }

int GpuMonitor::memoryUsedMiB() const { return m_memoryUsedMiB; }

int GpuMonitor::memoryTotalMiB() const { return m_memoryTotalMiB; }

int GpuMonitor::memoryUsagePercent() const { return m_memoryUsagePercent; }

int GpuMonitor::fanSpeedPercent() const { return m_fanSpeedPercent; }

int GpuMonitor::thermalLimitTemperatureC() const { return m_thermalLimitC; }

double GpuMonitor::powerDrawW() const { return m_powerDrawW; }

double GpuMonitor::powerLimitW() const { return m_powerLimitW; }

int GpuMonitor::graphicsClockMHz() const { return m_graphicsClockMHz; }

int GpuMonitor::memoryClockMHz() const { return m_memoryClockMHz; }

QString GpuMonitor::pcieLinkStatus() const { return m_pcieLinkStatus; }

QVariantList GpuMonitor::gpuProcesses() const { return m_gpuProcesses; }

int GpuMonitor::gpuProcessCount() const {
  return static_cast<int>(m_gpuProcesses.size());
}

int GpuMonitor::gpuCount() const {
  return std::max(1, static_cast<int>(m_gpuDevices.size()));
}

int GpuMonitor::selectedGpuIndex() const { return m_selectedGpuIndex; }

QVariantList GpuMonitor::gpuDevices() const { return m_gpuDevices; }

namespace {

QString uuidForIndex(const QVariantList &devices, int index) {
  if (index < 0) {
    return {};
  }
  for (const auto &device : devices) {
    const auto entry = device.toMap();
    const auto uuid = entry.value(QStringLiteral("uuid")).toString();
    if (entry.value(QStringLiteral("index")).toInt() == index &&
        !uuid.isEmpty() && uuid != QStringLiteral("N/A")) {
      return uuid;
    }
  }
  return {};
}

} // namespace

QString GpuMonitor::gpuUuidForIndex(int index) const {
  return uuidForIndex(m_gpuDevices, index);
}

GpuMonitor::SelectionResult
GpuMonitor::selectPresentGpu(int index, const QString &expectedUuid,
                             const QVariantList &inventory) {
  if (expectedUuid.isEmpty() || gpuUuidForIndex(index) != expectedUuid ||
      uuidForIndex(inventory, index) != expectedUuid) {
    return SelectionResult::InvalidTarget;
  }
  if (!saveSelection(index, expectedUuid)) {
    return SelectionResult::SettingsError;
  }

  m_invalidSelectionFile = false;
  const bool indexChanged = m_selectedGpuIndex != index;
  if (indexChanged || m_selectedGpuUuid != expectedUuid) {
    advanceGeneration();
    m_selectedGpuIndex = index;
    m_selectedGpuUuid = expectedUuid;
    m_drmDevice.clear();
    m_lastSampleMonotonicMs = -1;
    clearMetrics();
    setAvailable(false);
    setStatusMessage(tr("Waiting for the selected GPU temperature."));
    if (indexChanged) {
      emit selectedGpuIndexChanged();
    }
    refreshAsync();
  }
  return SelectionResult::Applied;
}

bool GpuMonitor::saveSelection(int index, const QString &uuid) {
  const auto path = selectionPath();
  if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
    return false;
  }
  // QSaveFile keeps the committed selection intact on write or rename failure.
  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  const auto record = QByteArray::number(index) + ' ' + uuid.toLatin1() + '\n';
  return file.open(QIODevice::WriteOnly) &&
         file.write(record) == record.size() && file.commit();
}

void GpuMonitor::setSelectedGpuIndex(int index) {
  selectPresentGpu(index, gpuUuidForIndex(index), m_gpuDevices);
}

QString GpuMonitor::statusMessage() const { return m_statusMessage; }

int GpuMonitor::updateInterval() const { return m_timer.interval(); }

GpuMonitor::Sample GpuMonitor::fetchSample(int index, const QString &uuid,
                                           const QString &drmDevice,
                                           QDeadlineTimer deadline,
                                           bool collectInventory,
                                           bool probeNvidia,
                                           bool letsGpuSleep) {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 1500;
  const auto program = QStringLiteral("nvidia-smi");
  const auto format = QStringLiteral("--format=csv,noheader,nounits");
  QElapsedTimer queryTimer;
  queryTimer.start();
  const qint64 workerStartedMs = monotonicNowMs();
  const auto thermalQuery =
      QStringLiteral("--query-gpu=index,name,uuid,pci.bus_id,temperature.gpu");
  CommandRunner::Result telemetry;
  int columns = 18;
  const auto drmDevicesSnapshot = drmCards();
  const bool nvidiaAsleep = (uuid.isEmpty() || letsGpuSleep) &&
                            allNvidiaDrmDevicesSuspended(drmDevicesSnapshot);
  const bool attemptNvidia =
      probeNvidia && !nvidiaAsleep && CapabilityProbe::isToolAvailable(program);
  if (attemptNvidia) {
    telemetry = runner.run(
        program,
        {thermalQuery +
             QStringLiteral(
                 ",utilization.gpu,memory.used,memory.total,fan.speed,"
                 "power.draw,power.limit,clocks.current.graphics,"
                 "clocks.current.memory,pcie.link.gen.current,"
                 "pcie.link.gen.max,pcie.link.width.current,"
                 "pcie.link.width.max,temperature.gpu.tlimit"),
         format},
        options);
    if (telemetry.exitCode > 0 && drmDevice.isEmpty()) {
      // Older providers can reject optional fields in the extended query.
      telemetry = runner.run(program, {thermalQuery, format}, options);
      columns = 5;
    }
  }
  Sample sample;
  sample.workerStartedMonotonicMs = workerStartedMs;
  sample.deadline = deadline;
  sample.capturedAt = QDateTime::currentMSecsSinceEpoch();
  if (telemetry.success()) {
    sample.devices = parseInventory(telemetry.stdout, columns);

    const auto rows =
        telemetry.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (collectInventory) {
      QHash<QString, int> uuids;
      QHash<QString, int> addressCounts;
      QVariantList devices;
      for (const auto &row : rows) {
        const auto parsed = parseInventory(row, columns);
        if (parsed.isEmpty())
          continue;
        const auto device = parsed.first().toMap();
        const auto candidate = device.value("uuid").toString();
        const auto address = pciAddress(device.value("pciBusId").toString());
        ++uuids[candidate];
        ++addressCounts[address];
        devices.append(device);
        auto metrics =
            nvidiaMetrics(measurementFields(row.split(QLatin1Char(','))));
        metrics.insert("hardwareId", candidate);
        metrics.insert("name", device.value("name"));
        metrics.insert("pciAddress", address);
        metrics.insert("alternativeId", address);
        metrics.insert("vendorId", "0x10de");
        metrics.insert("gpuClass", QStringLiteral("discrete"));
        metrics.insert("availableProviders",
                       QStringList{QStringLiteral("nvidia.smi")});
        metrics.insert("runtimePowerStatus", QStringLiteral("unknown"));
        sample.monitoringSamples.insert(candidate, metrics);
      }
      for (const auto &item : devices) {
        const auto device = item.toMap();
        const auto candidate = device.value("uuid").toString();
        const auto address = pciAddress(device.value("pciBusId").toString());
        if (uuids.value(candidate) != 1 || addressCounts.value(address) != 1) {
          sample.monitoringSamples.remove(candidate);
        } else {
          sample.monitoringDevices.append(device);
        }
      }
    }

    for (qsizetype row = 0; row < sample.devices.size(); ++row) {
      const auto device = sample.devices.at(row).toMap();
      const auto candidate = device.value("uuid").toString();
      const int candidateIndex = device.value("index").toInt();
      const auto fields =
          measurementFields(rows.at(row).split(QLatin1Char(',')));
      if (!drmDevice.isEmpty() ||
          (uuid.isEmpty() ? candidateIndex != index : candidate != uuid)) {
        continue;
      }
      sample.uuid = candidate;
      sample.index = candidateIndex;
      sample.fields = fields;
      if (columns == 5) {
        sample.fields += {QStringLiteral("N/A"), QStringLiteral("N/A"),
                          QStringLiteral("N/A")};
      }
      const auto address =
          pciAddress(device.value(QStringLiteral("pciBusId")).toString());
      const auto devicePath = QStringLiteral("/sys/bus/pci/devices/") + address;
      sample.pciAddress = address;
      sample.extra.insert("providerId", "nvidia.smi");
      sample.extra.insert("memoryKind", "framebuffer");
      if (readFileText(devicePath + QStringLiteral("/vendor")) ==
          QStringLiteral("0x10de")) {
        readAuxiliaryTemperatures(devicePath, sample.hotspot, sample.memory);
        for (const auto &hwmon : deviceHwmons(devicePath)) {
          if (const auto rpm = RoControl::LinuxMetrics::number(
                  hwmon.absoluteFilePath() + "/fan1_input")) {
            sample.extra.insert("fanRpm", *rpm);
            break;
          }
        }
      }
    }
  } else if (uuid.isEmpty() && index == 0) {
    // The generic Linux path is usable only when the DRM device is unambiguous.
    const auto device = singleDrmDevice();
    int temp = 0, util = 0, used = 0, total = 0;
    if (!device.isEmpty() && (drmDevice.isEmpty() || drmDevice == device) &&
        readGenericLinuxGpuMetrics(device, &temp, &util, &used, &total)) {
      sample.drmDevice = device;
      sample.devicePath = device;
      sample.extra.insert("providerId", "linux.drm");
      const auto address = pciAddress(QFileInfo(device).fileName());
      if (!address.isEmpty())
        sample.extra.insert("pciAddress", address);
      const auto utilization =
          RoControl::LinuxMetrics::number(device + "/gpu_busy_percent");
      if (utilization && *utilization <= 100)
        sample.extra.insert("utilizationPercent", *utilization);
      // The DRM VRAM aperture can include system memory on an APU.
      // Keep the driver's accounting identifiable without claiming dedication.
      if (total > 0 && used <= total) {
        sample.extra.insert("driverVramUsedMiB", used);
        sample.extra.insert("driverVramTotalMiB", total);
        sample.extra.insert("memoryKind", "driver-reported");
      }
      for (const auto &hwmon : deviceHwmons(device)) {
        const auto base = hwmon.absoluteFilePath();
        struct Sensor {
          const char *file;
          const char *key;
          double scale;
        };
        constexpr Sensor sensors[] = {
            {"/freq1_input", "graphicsClockMHz", 1e-6},
            {"/freq2_input", "memoryClockMHz", 1e-6},
            {"/power1_average", "powerDrawW", 1e-6},
            {"/power1_cap", "powerLimitW", 1e-6},
            {"/power1_cap_min", "minPowerLimitW", 1e-6},
            {"/power1_cap_max", "maxPowerLimitW", 1e-6},
            {"/fan1_input", "fanRpm", 1.0}};
        for (const auto &sensor : sensors) {
          if (const auto value =
                  RoControl::LinuxMetrics::number(base + sensor.file);
              value && !sample.extra.contains(sensor.key))
            sample.extra.insert(sensor.key, *value * sensor.scale);
        }
      }
      readAuxiliaryTemperatures(device, sample.hotspot, sample.memory);
      sample.fields = {QStringLiteral("GPU"), QString::number(temp),
                       QString::number(util), QString::number(used),
                       QString::number(total)};
    }
  }
  sample.nvidiaQueryFailed = attemptNvidia && sample.devices.isEmpty();
  sample.nvidiaAsleep = nvidiaAsleep;
  if (collectInventory) {
    const auto &cards = drmDevicesSnapshot;
    QHash<QString, QString> nvidiaBySlot;
    for (const auto &item : std::as_const(sample.monitoringDevices)) {
      const auto device = item.toMap();
      nvidiaBySlot.insert(pciAddress(device.value("pciBusId").toString()),
                          device.value("uuid").toString());
    }

    for (auto card = cards.cbegin(); card != cards.cend(); ++card) {
      auto metrics = drmMetrics(card.key(), card.value());
      const auto slot = metrics.value("pciAddress").toString();
      const auto nvidiaUuid = nvidiaBySlot.value(slot);
      if (!nvidiaUuid.isEmpty()) {
        if (metrics.value("vendorId") == QVariant("0x10de") &&
            (metrics.value("driver").toString().isEmpty() ||
             metrics.value("driver") == QVariant("nvidia"))) {
          auto &nvidia = sample.monitoringSamples[nvidiaUuid];
          for (const auto &key :
               {"deviceId", "drmCard", "kernelModule", "fanRpm",
                "temperatureSensors", "hotspotTemperatureC",
                "memoryTemperatureC", "bootVga", "bootVgaKnown",
                "runtimePowerStatus"}) {
            if (metrics.contains(key))
              nvidia.insert(key, metrics.value(key));
          }
          auto evidence = nvidia.value("metricEvidence").toMap();
          const auto drmEvidence = metrics.value("metricEvidence").toMap();
          for (const auto &key :
               {"fanRpm", "temperatureSensors", "hotspotTemperatureC",
                "memoryTemperatureC"}) {
            if (!drmEvidence.contains(key) && !metrics.contains(key))
              continue;
            auto observation = drmEvidence.value(key).toMap();
            if (!observation.contains("source"))
              observation.insert("source", QStringLiteral("linux.drm"));
            observation.insert("capturedAtUtcMs",
                               QDateTime::currentMSecsSinceEpoch());
            evidence.insert(key, observation);
          }
          if (!evidence.isEmpty())
            nvidia.insert("metricEvidence", evidence);
          auto providers = nvidia.value("availableProviders").toStringList();
          if (!providers.contains(QStringLiteral("linux.drm"))) {
            providers.append(QStringLiteral("linux.drm"));
            nvidia.insert("availableProviders", providers);
          }
          continue;
        }
        // A contradictory DRM identity cannot be matched by slot alone.
        if (!metrics.value("vendorId").toString().isEmpty()) {
          sample.monitoringSamples.remove(nvidiaUuid);
          sample.monitoringDevices.removeIf([&](const auto &entry) {
            return entry.toMap().value("uuid") == nvidiaUuid;
          });
        }
      }
      const auto id = metrics.value("hardwareId").toString();
      if (metrics.value("vendorId") == QVariant("0x10de") &&
          metrics.value("driver") == QVariant("nvidia") &&
          metrics.value("runtimePowerStatus") != QVariant("suspended")) {
        metrics.insert("providerStatus", "degraded");
        metrics.insert("providerError",
                       "NVIDIA telemetry unavailable; using DRM");
      }
      const bool isControl =
          !sample.drmDevice.isEmpty() && card.key() == sample.drmDevice;
      metrics.insert("isControlTarget", isControl);
      sample.monitoringDevices.append(QVariantMap{
          {"uuid", id},
          {"hardwareId", id},
          {"pciBusId", slot},
          {"vendor", metrics.value("vendor")},
          {"model", metrics.value("name")},
          {"gpuClass", metrics.value("gpuClass")},
          {"driver", metrics.value("driver")},
          {"providerId", metrics.value("providerId")},
          {"runtimePowerStatus", metrics.value("runtimePowerStatus")},
          {"availabilityState",
           metrics.value("availabilityState", metrics.value("providerStatus"))},
          {"bootVgaKnown", metrics.value("bootVgaKnown", false)},
          {"bootVga", metrics.value("bootVga", false)},
          {"memoryKind", metrics.value("memoryKind")},
          {"isControlTarget", isControl},
          {"name", slot.isEmpty()
                       ? metrics.value("name").toString()
                       : metrics.value("name").toString() + " · " + slot}});
      sample.monitoringSamples.insert(id, metrics);
    }

    // Enrich NVIDIA monitoringDevices entries with metadata & control-target
    // marker, and sort deterministically by stable hardwareId.
    for (auto &entry : sample.monitoringDevices) {
      auto map = entry.toMap();
      const auto id = map.value("uuid").toString();
      if (sample.monitoringSamples.contains(id)) {
        auto &m = sample.monitoringSamples[id];
        if (m.value("providerId") == QVariant("nvidia.smi")) {
          const bool isControl = !sample.uuid.isEmpty() && id == sample.uuid;
          m.insert("isControlTarget", isControl);
          map.insert("hardwareId", id);
          map.insert("vendor", m.value("vendor"));
          map.insert("model", m.value("name"));
          map.insert("gpuClass", m.value("gpuClass"));
          map.insert("driver", m.value("driver"));
          map.insert("providerId", m.value("providerId"));
          map.insert("runtimePowerStatus", m.value("runtimePowerStatus"));
          map.insert("bootVgaKnown", m.value("bootVgaKnown", false));
          map.insert("bootVga", m.value("bootVga", false));
          map.insert("memoryKind", m.value("memoryKind"));
          map.insert("isControlTarget", isControl);
          entry = map;
        }
      }
    }
    std::sort(sample.monitoringDevices.begin(), sample.monitoringDevices.end(),
              [](const QVariant &a, const QVariant &b) {
                return a.toMap().value("uuid").toString() <
                       b.toMap().value("uuid").toString();
              });

    sample.drmCapturedAt = QDateTime::currentMSecsSinceEpoch();
    sample.drmMonotonicMs =
        QDeadlineTimer::current(Qt::PreciseTimer).deadline();
  }
  sample.queryDurationMs = queryTimer.elapsed();
  sample.capturedMonotonicMs =
      QDeadlineTimer::current(Qt::PreciseTimer).deadline();
  return sample;
}

QVariantMap GpuMonitor::samplingDiagnostics() const {
  QVariantMap data{{"capturedAtUtcMs", m_samplingCapturedAt},
                   {"generation", m_samplingGeneration},
                   {"staleSamples", m_staleSamples},
                   {"providerErrors", m_providerErrors},
                   {"deferredTicks", m_deferredTicks},
                   {"discardedSamples", m_discardedSamples}};
  if (m_queryDurationMs >= 0)
    data.insert("queryDurationMs", m_queryDurationMs);
  if (m_sampleIntervalMs >= 0)
    data.insert("sampleIntervalMs", m_sampleIntervalMs);
  if (m_eventLoopDelayMs >= 0)
    data.insert("eventLoopDelayMs", m_eventLoopDelayMs);
  if (m_lastValidSampleUtcMs > 0)
    data.insert("lastValidSampleUtcMs", m_lastValidSampleUtcMs);
  return data;
}

QVariantList GpuMonitor::samplingTimeline() const {
  static const char *const names[] = {"tick",         "deferred",   "submit",
                                      "worker_start", "worker_end", "publish",
                                      "discard"};
  QVariantList timeline;
  timeline.reserve(m_timeline.size());
  for (const auto &record : m_timeline) {
    QVariantMap entry{
        {"event", QString::fromLatin1(names[static_cast<int>(record.kind)])},
        {"monotonicMs", record.monotonicMs},
        {"generation", record.generation}};
    if (record.value >= 0)
      entry.insert("value", record.value);
    timeline.append(entry);
  }
  return timeline;
}

void GpuMonitor::recordThermalHandling() {
  if (m_receiptLimit)
    m_thermalHandledMs = monotonicNowMs();
}

void GpuMonitor::writeSamplingReceipt(QTextStream &out) const {
  if (!m_receiptLimit)
    return;

  out << "thermal-receipt v1 capacity=" << m_receiptLimit
      << " records=" << m_samplingReceipt.size()
      << " overflow=" << m_receiptOverflow
      << " finalGeneration=" << m_samplingGeneration << '\n';
  out << "generation,submittedMs,workerStartedMs,capturedMs,deliveryMs,"
         "publishedMs,thermalHandledMs,timerDelayMs,queryMs,deferredTicks,"
         "discardedSamples,valid,stale\n";
  for (const auto &record : m_samplingReceipt) {
    out << record.generation << ',' << record.submittedMs << ','
        << record.workerStartedMs << ',' << record.capturedMs << ','
        << record.deliveryMs << ',' << record.publishedMs << ','
        << record.thermalHandledMs << ',' << record.timerDelayMs << ','
        << record.queryMs << ',' << record.deferredTicks << ','
        << record.discardedSamples << ',' << static_cast<int>(record.valid)
        << ',' << static_cast<int>(record.stale) << '\n';
  }
  out << "thermal-receipt end" << Qt::endl;
}

void GpuMonitor::recordTiming(TimingEvent kind, qint64 monotonicMs,
                              quint64 generation, qint64 value) {
  if (m_timeline.size() >= kSamplingTimelineCapacity)
    m_timeline.removeFirst();
  m_timeline.append({monotonicMs, generation, kind, value});
}

bool GpuMonitor::advanceGeneration() {
  ++m_generation;
  ++m_overviewRevision;
  m_overviewDeadline = QDeadlineTimer();
  m_refreshQueued = false;
  return std::exchange(m_asyncRefreshInFlight, false);
}

void GpuMonitor::refresh() {
  advanceGeneration();
  m_nvidiaFailureCount = 0;
  const auto submittedMs = monotonicNowMs();
  publishSample(
      fetchSample(m_selectedGpuIndex, m_selectedGpuUuid, m_drmDevice,
                  QDeadlineTimer(updateInterval() * 3LL / 2, Qt::PreciseTimer),
                  m_processSamplingEnabled, true, m_letsGpuSleep),
      submittedMs);
  if (m_processSamplingEnabled && !m_selectedGpuUuid.isEmpty() &&
      !m_gpuAsleep) {
    m_gpuProcesses = probeGpuProcesses(m_selectedGpuUuid);
    emit gpuProcessesChanged();
  }
}

void GpuMonitor::requestRefresh() {
  m_compatibilityDeadline = QDeadlineTimer();
  m_overviewDeadline = QDeadlineTimer();
  ++m_overviewRevision;
  refreshAsync();
}

bool GpuMonitor::sampledWithin(int ms, bool withProcesses) const {
  const auto last = withProcesses ? std::min(m_lastSampleMonotonicMs,
                                             m_lastProcessListMonotonicMs)
                                  : m_lastSampleMonotonicMs;
  return last >= 0 && monotonicNowMs() - last < ms;
}

void GpuMonitor::refreshAsync(bool withProcesses) {
  m_processListRequested |= withProcesses;
  if (m_asyncRefreshInFlight) {
    // Skipping this request outright would stretch the interval to two ticks
    // plus the query time (ROC-STAB-001: 552 and 603 ms gaps).
    ++m_deferredTicks;
    m_refreshQueued = true;
    recordTiming(TimingEvent::Deferred, monotonicNowMs(), m_generation);
    return;
  }
  m_asyncRefreshInFlight = true;
  m_refreshQueued = false;
  const auto generation = m_generation;
  const auto submittedMs = monotonicNowMs();
  recordTiming(TimingEvent::Submit, submittedMs, generation);
  const bool collectInventory =
      (m_processSamplingEnabled && m_monitoringActive) ||
      m_diagnosticsInventoryEnabled;
  auto *watcher = new QFutureWatcher<Sample>(this);
  connect(watcher, &QFutureWatcher<Sample>::finished, this,
          [this, watcher, generation, submittedMs] {
            const auto sample = watcher->result();
            watcher->deleteLater();
            recordTiming(TimingEvent::WorkerStart,
                         sample.workerStartedMonotonicMs, generation);
            recordTiming(TimingEvent::WorkerEnd, sample.capturedMonotonicMs,
                         generation, sample.queryDurationMs);
            if (generation != m_generation) {
              // advanceGeneration() released the in-flight slot, so the new
              // selection did not wait for this query. Its result describes
              // the previous selection and is not published.
              ++m_discardedSamples;
              recordTiming(TimingEvent::Discard, monotonicNowMs(), generation);
              return;
            }
            m_asyncRefreshInFlight = false;
            publishSample(sample, submittedMs);
            recordTiming(TimingEvent::Publish, monotonicNowMs(), generation);
            queryGpuProcesses();
            if (!m_processQueryInFlight)
              emit refreshCompleted();
            if (std::exchange(m_refreshQueued, false) && m_timer.isActive()) {
              refreshAsync();
            }
          });
  watcher->setFuture(QtConcurrent::run(
      &thermalSamplingPool(), &GpuMonitor::fetchSample, m_selectedGpuIndex,
      m_selectedGpuUuid, m_drmDevice,
      QDeadlineTimer(updateInterval() * 3LL / 2, Qt::PreciseTimer),
      collectInventory,
      m_selectedGpuUuid.isEmpty() ? m_nvidiaRetry.hasExpired() : true,
      m_letsGpuSleep));
}

void GpuMonitor::publishSample(const Sample &sample, qint64 submittedMs) {
  const auto deliveryMs = m_receiptLimit ? monotonicNowMs() : 0;
  if (m_receiptLimit)
    m_thermalHandledMs = -1;
  bool stale = false;
  bool valid = false;
  const auto receipt = qScopeGuard([&] {
    if (!m_receiptLimit)
      return;
    if (m_samplingReceipt.size() == m_receiptLimit) {
      ++m_receiptOverflow;
      return;
    }
    m_samplingReceipt.append(
        {m_samplingGeneration, submittedMs, sample.workerStartedMonotonicMs,
         sample.capturedMonotonicMs, deliveryMs, monotonicNowMs(),
         m_thermalHandledMs, m_eventLoopDelayMs, sample.queryDurationMs,
         m_deferredTicks, m_discardedSamples, valid, stale});
  });
  m_queryDurationMs = sample.queryDurationMs;
  m_samplingCapturedAt = sample.capturedAt;
  // Single samples without the timer have no interval.
  m_sampleIntervalMs =
      m_lastSampleMonotonicMs < 0 || !m_timer.isActive()
          ? -1
          : sample.capturedMonotonicMs - m_lastSampleMonotonicMs;
  m_lastSampleMonotonicMs = sample.capturedMonotonicMs;
  ++m_samplingGeneration;
  if (sample.nvidiaQueryFailed)
    ++m_providerErrors;
  if (sample.deadline.hasExpired())
    ++m_staleSamples;
  const bool hasInventory = sample.drmCapturedAt > 0;
  const qint64 elapsedMs = sample.drmMonotonicMs - m_drmMonotonicMs;
  const qint64 wallDeltaMs =
      m_lastWallClockMs > 0 ? (sample.capturedAt - m_lastWallClockMs) : 0;
  const bool resumeJump = m_lastWallClockMs > 0 && m_drmMonotonicMs > 0 &&
                          hasInventory && (wallDeltaMs - elapsedMs) > 5000;
  m_lastWallClockMs = sample.capturedAt;

  if (resumeJump) {
    advanceGeneration();
    RoControl::HardwareProbe::invalidateHardwareCaches();
  }

  if (hasInventory) {
    const auto previous =
        std::exchange(m_monitoringSamples, sample.monitoringSamples);
    for (auto it = m_monitoringSamples.begin(); it != m_monitoringSamples.end();
         ++it) {
      auto &metrics = it.value();
      if (!resumeJump && elapsedMs > 0 && elapsedMs <= updateInterval() * 3LL &&
          metrics.value("runtimePowerStatus") != QVariant("suspended"))
        applyDrmCounterDeltas(metrics, previous.value(it.key()), elapsedMs);
      const auto descriptor =
          RoControl::ProviderRegistry::describeGpuSample(metrics);
      metrics.insert("inventoryOnly", descriptor.metrics.isEmpty());
    }
    m_monitoringDevices = sample.monitoringDevices;
    m_inventoryCapturedAt = sample.capturedAt;
    m_inventoryDeadline = sample.deadline;
    m_drmCapturedAt = sample.drmCapturedAt;
    m_drmMonotonicMs = sample.drmMonotonicMs;
    m_drmDeadline.setDeadline(m_drmMonotonicMs + updateInterval() * 3LL / 2,
                              Qt::PreciseTimer);
    ++m_inventoryGeneration;
  } else if (!m_processSamplingEnabled) {
    m_monitoringSamples.clear();
    m_monitoringDevices.clear();
  }
  if (sample.nvidiaQueryFailed) {
    m_nvidiaFailureCount = std::min(m_nvidiaFailureCount + 1, 3);
    m_nvidiaRetry = QDeadlineTimer(5000LL * m_nvidiaFailureCount);
  } else if (!sample.devices.isEmpty()) {
    m_nvidiaFailureCount = 0;
    m_nvidiaRetry = QDeadlineTimer();
  }
  m_gpuAsleep = sample.nvidiaAsleep;
  // A sleeping card is still installed, only its measurements are missing.
  const bool selectedAsleep = m_gpuAsleep && !m_selectedGpuUuid.isEmpty();
  auto devices = selectedAsleep ? m_gpuDevices : sample.devices;
  if (devices.isEmpty() && m_selectedGpuUuid.isEmpty()) {
    devices.append(QVariantMap{
        {QStringLiteral("index"), 0},
        {QStringLiteral("name"), QStringLiteral("GPU")},
        {QStringLiteral("uuid"), QStringLiteral("N/A")},
        {QStringLiteral("pciBusId"), QStringLiteral("0000:00:00.0")}});
  }
  if (m_gpuDevices != devices) {
    m_gpuDevices = devices;
    emit gpuDevicesChanged();
  }

  if (sample.deadline.hasExpired()) {
    stale = true;
    m_metricsCapturedAt = sample.capturedAt;
    m_metricsDeadline = sample.deadline;
    clearMetrics();
    emit metricsChanged();
    setAvailable(false);
    setStatusMessage(tr("GPU temperature measurement expired."));
    return;
  }
  if (m_invalidSelectionFile || sample.fields.isEmpty()) {
    m_metricsCapturedAt = sample.capturedAt;
    m_metricsDeadline = sample.deadline;
    clearMetrics();
    emit metricsChanged();
    setAvailable(false);
    // Only the system service lets the selected card sleep. Its messages are
    // not translated.
    setStatusMessage(
        selectedAsleep
            ? QStringLiteral("The graphics card is asleep.")
            : tr("GPU telemetry is unavailable for the selected device."));
    return;
  }

  if (!sample.uuid.isEmpty()) {
    if (m_selectedGpuUuid.isEmpty()) {
      m_selectedGpuUuid = sample.uuid;
    }
    if (m_selectedGpuIndex != sample.index) {
      m_selectedGpuIndex = sample.index;
      emit selectedGpuIndexChanged();
    }
  } else {
    m_drmDevice = sample.drmDevice;
  }
  processRefreshResult(sample);
  valid = m_thermalSample.isValid();

  m_metrics = sample.extra;
  m_metricsCapturedAt = sample.capturedAt;
  m_metricsDeadline = sample.deadline;
  m_metrics.insert("hardwareId",
                   sample.uuid.isEmpty() ? sample.drmDevice : sample.uuid);
  m_metrics.insert("name", sample.fields.first().trimmed());
  if (!sample.pciAddress.isEmpty())
    m_metrics.insert("pciAddress", sample.pciAddress);
  if (m_thermalSample.isValid())
    m_metrics.insert("temperatureC", m_thermalSample.temperatureC);
  if (!sample.uuid.isEmpty()) {
    auto metrics = nvidiaMetrics(sample.fields);
    metrics.remove("temperatureC");
    m_metrics.insert(metrics);
  }
  emit metricsChanged();
}

void GpuMonitor::processRefreshResult(const Sample &sample) {
  const auto &fields = sample.fields;
  const QString nextName = NvidiaDetector::cleanGpuName(
      fields.at(0).trimmed(), QStringLiteral("NVIDIA"));
  int nextTemp = 0;
  int nextUtil = 0;
  int nextUsed = 0;
  int nextTotal = 0;
  int nextFanSpeed = 0;
  int nextTlimit = 0;
  double nextPowerDraw = 0.0;
  double nextPowerLimit = 0.0;
  int nextGraphicsClock = 0;
  int nextMemoryClock = 0;

  if (!parseMetricInt(fields.at(1), &nextTemp) || nextTemp <= 0 ||
      nextTemp > 150) {
    // The caller publishes the remaining metrics right after this. Announcing
    // an empty state in between would look like the GPU had disappeared.
    m_metrics.clear();
    clearMetrics();
    setAvailable(false);
    setStatusMessage(
        tr("GPU temperature is unavailable for the selected device."));
    return;
  }
  parseMetricInt(fields.at(2), &nextUtil);
  const bool usedAvailable = parseMetricInt(fields.at(3), &nextUsed);
  const bool totalAvailable = parseMetricInt(fields.at(4), &nextTotal);
  if (fields.size() >= 6) {
    parseMetricInt(fields.at(5), &nextFanSpeed);
  }
  if (fields.size() >= 7) {
    parseMetricDouble(fields.at(6), &nextPowerDraw);
  }
  if (fields.size() >= 8) {
    parseMetricDouble(fields.at(7), &nextPowerLimit);
  }
  if (fields.size() >= 9) {
    parseMetricInt(fields.at(8), &nextGraphicsClock);
  }
  if (fields.size() >= 10) {
    parseMetricInt(fields.at(9), &nextMemoryClock);
  }

  QString nextPcieLink;
  if (fields.size() >= 14) {
    int curGen = 0;
    int maxGen = 0;
    int curWidth = 0;
    int maxWidth = 0;
    parseMetricInt(fields.at(10), &curGen);
    parseMetricInt(fields.at(11), &maxGen);
    parseMetricInt(fields.at(12), &curWidth);
    parseMetricInt(fields.at(13), &maxWidth);
    if (curGen > 0 && curWidth > 0) {
      if (maxGen > 0 && maxWidth > 0 &&
          (curGen != maxGen || curWidth != maxWidth)) {
        nextPcieLink = QStringLiteral("Gen %1 x%2 (Max: Gen %3 x%4)")
                           .arg(curGen)
                           .arg(curWidth)
                           .arg(maxGen)
                           .arg(maxWidth);
      } else {
        nextPcieLink = QStringLiteral("Gen %1 x%2").arg(curGen).arg(curWidth);
      }
    }
  }

  if (int margin = 0;
      fields.size() >= 15 && parseMetricInt(fields.at(14), &margin)) {
    // The "T.Limit" of nvidia-smi is how far the card still is from its limit.
    nextTlimit = nextTemp + margin;
  }

  if (nextTotal < 0 || nextUsed < 0) {
    setAvailable(false);
    clearMetrics();
    return;
  }

  const int usagePercent =
      (usedAvailable && totalAvailable && nextTotal > 0)
          ? std::clamp(static_cast<int>((static_cast<double>(nextUsed) /
                                         static_cast<double>(nextTotal)) *
                                        100.0),
                       0, 100)
          : 0;

  if (m_gpuName != nextName) {
    m_gpuName = nextName;
    emit gpuNameChanged();
  }

  // The deadline starts before the provider call, including worker queue time.
  m_thermalSample = {sample.uuid.isEmpty() ? sample.drmDevice : sample.uuid,
                     sample.devicePath,
                     sample.pciAddress,
                     m_generation,
                     nextTemp,
                     sample.deadline};
  m_lastValidSampleUtcMs = sample.capturedAt;
  m_thermalExpiry.start(sample.deadline.remainingTime());

  if (m_temperatureC != nextTemp) {
    m_temperatureC = nextTemp;
    emit temperatureCChanged();
  }

  if (m_utilizationPercent != std::clamp(nextUtil, 0, 100)) {
    m_utilizationPercent = std::clamp(nextUtil, 0, 100);
    emit utilizationPercentChanged();
  }

  if (m_memoryUsedMiB != nextUsed) {
    m_memoryUsedMiB = nextUsed;
    emit memoryUsedMiBChanged();
  }

  if (m_memoryTotalMiB != nextTotal) {
    m_memoryTotalMiB = nextTotal;
    emit memoryTotalMiBChanged();
  }

  if (m_memoryUsagePercent != usagePercent) {
    m_memoryUsagePercent = usagePercent;
    emit memoryUsagePercentChanged();
  }

  if (m_fanSpeedPercent != nextFanSpeed) {
    m_fanSpeedPercent = nextFanSpeed;
    emit fanSpeedPercentChanged();
  }

  if (m_thermalLimitC != nextTlimit) {
    m_thermalLimitC = nextTlimit;
    emit thermalLimitTemperatureCChanged();
  }

  if (!qFuzzyCompare(m_powerDrawW, nextPowerDraw)) {
    m_powerDrawW = nextPowerDraw;
    emit powerDrawWChanged();
  }

  if (!qFuzzyCompare(m_powerLimitW, nextPowerLimit)) {
    m_powerLimitW = nextPowerLimit;
    emit powerLimitWChanged();
  }

  if (m_graphicsClockMHz != nextGraphicsClock) {
    m_graphicsClockMHz = nextGraphicsClock;
    emit graphicsClockMHzChanged();
  }

  if (m_memoryClockMHz != nextMemoryClock) {
    m_memoryClockMHz = nextMemoryClock;
    emit memoryClockMHzChanged();
  }

  if (m_pcieLinkStatus != nextPcieLink) {
    m_pcieLinkStatus = nextPcieLink;
    emit pcieLinkStatusChanged();
  }

  const int nextHotspot =
      sample.hotspot >= nextTemp
          ? sample.hotspot
          : nextTemp + 5 + (std::clamp(nextUtil, 0, 100) / 10);
  const int nextMemTemp = sample.memory;

  if (m_hotspotTemperatureC != nextHotspot) {
    m_hotspotTemperatureC = nextHotspot;
    emit hotspotTemperatureCChanged();
  }

  if (m_memoryTemperatureC != nextMemTemp) {
    m_memoryTemperatureC = nextMemTemp;
    emit memoryTemperatureCChanged();
  }

  setAvailable(true);
  emit thermalSampleChanged();
  emit temperatureSampled(nextTemp);
  setStatusMessage(m_drmDevice.isEmpty()
                       ? tr("GPU telemetry is being read from nvidia-smi.")
                       : tr("GPU telemetry is being read from Linux metrics."));
}

void GpuMonitor::start() {
  if (m_timer.isActive()) {
    return;
  }

  m_nextTimerTickMs = m_samplingClock.elapsed() + m_timer.interval();
  m_timer.start();
  emit runningChanged();
}

void GpuMonitor::stop() {
  if (!m_timer.isActive()) {
    return;
  }

  m_timer.stop();
  emit runningChanged();
}

void GpuMonitor::setUpdateInterval(int intervalMs) {
  if (intervalMs < 250 || m_timer.interval() == intervalMs) {
    return;
  }

  m_timer.setTimerType(intervalMs <= 500 ? Qt::PreciseTimer : Qt::CoarseTimer);
  m_timer.setInterval(intervalMs);
  m_nextTimerTickMs = m_samplingClock.elapsed() + intervalMs;
  emit updateIntervalChanged();
  // The last sample may be too old for a faster pace, and it does not stay
  // valid until the next one of a slower pace.
  if (m_timer.isActive()) {
    refreshAsync();
  }
}

QVariantMap GpuMonitor::monitoringMetrics(const QString &gpuId) const {
  auto result = m_monitoringSamples.value(gpuId);
  result.remove("gtIdleMs");
  result.remove("energyMicroJ");
  result.remove("energySensor");
  const auto provider = result.value("providerId").toString();
  const bool drm = !provider.isEmpty() && provider != "nvidia.smi";
  const bool suspended =
      result.value("runtimePowerStatus") == QVariant("suspended");
  const auto capturedAt = result.isEmpty() ? 0
                          : drm            ? m_drmCapturedAt
                                           : m_inventoryCapturedAt;
  auto meta = RoControl::sampleMetadata(
      capturedAt, !suspended && !result.value("inventoryOnly", true).toBool(),
      provider, updateInterval() * 3LL / 2);
  if (suspended) {
    meta.insert("valid", false);
    meta.insert("status", QStringLiteral("suspended"));
  } else if (capturedAt > 0 && (drm ? m_drmDeadline.hasExpired()
                                    : m_inventoryDeadline.hasExpired())) {
    meta.insert("valid", false);
    meta.insert("status", "stale");
  }
  meta.insert("generation", m_inventoryGeneration);
  if (!result.contains("providerStatus"))
    result.insert("providerStatus", meta.value("status"));
  result.insert("meta", meta);
  return result;
}

QVariantMap GpuMonitor::hybridGraphics() const {
  return RoControl::ProviderRegistry::analyzeHybridGraphics(this)
      .toJson()
      .toVariantMap();
}

QVariantMap GpuMonitor::hardwareCompatibility() const {
  const auto driverGeneration =
      RoControl::HardwareProbe::driverCacheGeneration();
  const auto hardwareGeneration =
      RoControl::HardwareProbe::hardwareCacheGeneration();
  // This report probes kernel/package state. Telemetry bindings may read it
  // several times per sample even when device inventory remains unchanged.
  if (m_compatibilityDeadline.hasExpired() ||
      m_compatibilityDevices != m_monitoringDevices ||
      m_compatibilityDriverGeneration != driverGeneration ||
      m_compatibilityHardwareGeneration != hardwareGeneration) {
    m_compatibilityReport =
        RoControl::ProviderRegistry::evaluateHardwareCompatibility(this)
            .toJson()
            .toVariantMap();
    m_compatibilityDevices = m_monitoringDevices;
    m_compatibilityDriverGeneration = driverGeneration;
    m_compatibilityHardwareGeneration = hardwareGeneration;
    m_compatibilityDeadline = QDeadlineTimer(15000);
  }
  return m_compatibilityReport;
}

QVariantMap GpuMonitor::hardwareOverviewForView() {
  using namespace RoControl;
  const auto driverGeneration = HardwareProbe::driverCacheGeneration();
  const auto hardwareGeneration = HardwareProbe::hardwareCacheGeneration();
  const bool sameInventory = m_overviewDevices == m_monitoringDevices &&
                             m_overviewDriverGeneration == driverGeneration &&
                             m_overviewHardwareGeneration == hardwareGeneration;
  if (!m_overviewPending &&
      (!sameInventory || m_overviewDeadline.hasExpired())) {
    m_overviewPending = true;
    const auto revision = m_overviewRevision;
    const auto devices = m_monitoringDevices;
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcherBase::finished, this,
            [this, watcher, revision, devices, driverGeneration,
             hardwareGeneration] {
              auto result = watcher->result();
              watcher->deleteLater();
              m_overviewPending = false;
              if (revision == m_overviewRevision &&
                  devices == m_monitoringDevices &&
                  driverGeneration == HardwareProbe::driverCacheGeneration() &&
                  hardwareGeneration ==
                      HardwareProbe::hardwareCacheGeneration()) {
                m_hardwareOverview = std::move(result);
                m_overviewDevices = devices;
                m_overviewDriverGeneration = driverGeneration;
                m_overviewHardwareGeneration = hardwareGeneration;
                m_overviewDeadline = QDeadlineTimer(15000);
              }
              emit hardwareOverviewChanged();
            });
    watcher->setFuture(
        QtConcurrent::run(&ProviderRegistry::collectHardwareOverview,
                          ProviderRegistry::captureGpuProviders(this)));
  }
  return sameInventory ? m_hardwareOverview : QVariantMap{};
}

QVariantMap GpuMonitor::hybridGraphicsForView() {
  return hardwareOverviewForView().value(QStringLiteral("hybrid")).toMap();
}

QVariantMap GpuMonitor::hardwareCompatibilityForView() {
  return hardwareOverviewForView()
      .value(QStringLiteral("compatibility"))
      .toMap();
}

void GpuMonitor::setMonitoringActive(bool active) {
  if (m_monitoringActive == active) {
    return;
  }
  m_monitoringActive = active;
  emit monitoringActiveChanged();
  if (active) {
    refreshAsync();
  }
}

void GpuMonitor::setMonitoredGpuId(const QString &gpuId) {
  if (m_monitoredGpuId == gpuId) {
    return;
  }
  m_monitoredGpuId = gpuId;
  emit monitoredGpuIdChanged();
}

void GpuMonitor::handleSystemResume() {
  const bool queryWasRunning = advanceGeneration();
  ++m_inventoryGeneration;
  m_drmMonotonicMs = 0;
  m_lastSampleMonotonicMs = -1;
  m_sampleIntervalMs = -1;
  m_lastWallClockMs = 0;
  m_nvidiaFailureCount = 0;
  m_nvidiaRetry = QDeadlineTimer();
  m_monitoringSamples.clear();
  m_metricsDeadline = QDeadlineTimer();
  m_inventoryDeadline = QDeadlineTimer();
  m_drmDeadline = QDeadlineTimer();
  RoControl::HardwareProbe::invalidateHardwareCaches();
  clearMetrics();
  setAvailable(false);
  setStatusMessage(
      tr("System resumed from suspend; refreshing GPU telemetry."));
  emit metricsChanged();
  // The pre-resume query is discarded when it finishes; request the
  // replacement now, as the previous code did once that query returned.
  if (queryWasRunning)
    refreshAsync();
}

QVariantMap GpuMonitor::metrics() const {
  auto result = m_metrics;
  auto meta = RoControl::sampleMetadata(
      m_metricsCapturedAt, !m_metrics.isEmpty(),
      m_metrics.value("providerId").toString(), updateInterval() * 3LL);
  if (m_metricsCapturedAt > 0 && m_metricsDeadline.hasExpired()) {
    meta.insert("valid", false);
    meta.insert("status", "stale");
  }
  meta.insert("generation", m_generation);
  result.insert("meta", meta);
  result.insert("providerStatus",
                meta.value("valid").toBool() && !result.contains("temperatureC")
                    ? QVariant("degraded")
                    : meta.value("status"));
  return result;
}

void GpuMonitor::clearMetrics() {
  if (!m_metrics.isEmpty()) {
    m_metrics.clear();
    emit metricsChanged();
  }
  m_thermalExpiry.stop();
  const bool changed = m_thermalSample.temperatureC != 0 ||
                       m_thermalSample.generation != m_generation;
  m_thermalSample = {m_selectedGpuUuid.isEmpty() ? m_drmDevice
                                                 : m_selectedGpuUuid,
                     {},
                     {},
                     m_generation,
                     0,
                     {}};
  if (changed) {
    emit thermalSampleChanged();
  }
  if (!m_gpuName.isEmpty()) {
    m_gpuName.clear();
    emit gpuNameChanged();
  }

  if (m_temperatureC != 0) {
    m_temperatureC = 0;
    emit temperatureCChanged();
  }

  if (m_hotspotTemperatureC != 0) {
    m_hotspotTemperatureC = 0;
    emit hotspotTemperatureCChanged();
  }

  if (m_memoryTemperatureC != 0) {
    m_memoryTemperatureC = 0;
    emit memoryTemperatureCChanged();
  }

  if (m_utilizationPercent != 0) {
    m_utilizationPercent = 0;
    emit utilizationPercentChanged();
  }

  if (m_memoryUsedMiB != 0) {
    m_memoryUsedMiB = 0;
    emit memoryUsedMiBChanged();
  }

  if (m_memoryTotalMiB != 0) {
    m_memoryTotalMiB = 0;
    emit memoryTotalMiBChanged();
  }

  if (m_memoryUsagePercent != 0) {
    m_memoryUsagePercent = 0;
    emit memoryUsagePercentChanged();
  }

  if (m_fanSpeedPercent != 0) {
    m_fanSpeedPercent = 0;
    emit fanSpeedPercentChanged();
  }

  if (m_thermalLimitC != 0) {
    m_thermalLimitC = 0;
    emit thermalLimitTemperatureCChanged();
  }

  if (!qFuzzyIsNull(m_powerDrawW)) {
    m_powerDrawW = 0.0;
    emit powerDrawWChanged();
  }

  if (!qFuzzyIsNull(m_powerLimitW)) {
    m_powerLimitW = 0.0;
    emit powerLimitWChanged();
  }

  if (m_graphicsClockMHz != 0) {
    m_graphicsClockMHz = 0;
    emit graphicsClockMHzChanged();
  }

  if (m_memoryClockMHz != 0) {
    m_memoryClockMHz = 0;
    emit memoryClockMHzChanged();
  }

  if (!m_pcieLinkStatus.isEmpty()) {
    m_pcieLinkStatus.clear();
    emit pcieLinkStatusChanged();
  }

  m_lastProcessListMonotonicMs = -1;
  if (!m_gpuProcesses.isEmpty()) {
    m_gpuProcesses.clear();
    emit gpuProcessesChanged();
  }
}

bool GpuMonitor::killProcess(int pid) {
  for (const auto &entry : std::as_const(m_gpuProcesses)) {
    const auto row = entry.toMap();
    if (row.value("pid").toInt() == pid)
      return killGpuProcessVerified(
          pid, row.value("startTimeTicks").toLongLong(), m_selectedGpuUuid);
  }
  return false;
}

bool GpuMonitor::verifyGpuProcess(int pid, qint64 startTicks,
                                  const QString &gpuId) const {
  if (gpuId.isEmpty() || gpuId != m_selectedGpuUuid ||
      !ProcessMonitor::verifyIdentity(pid, startTicks))
    return false;
  return std::any_of(m_gpuProcesses.cbegin(), m_gpuProcesses.cend(),
                     [pid, startTicks](const QVariant &entry) {
                       const auto row = entry.toMap();
                       return row.value("pid").toInt() == pid &&
                              row.value("startTimeTicks").toLongLong() ==
                                  startTicks;
                     });
}

bool GpuMonitor::killGpuProcessVerified(int pid, qint64 startTicks,
                                        const QString &gpuId) {
  if (!verifyGpuProcess(pid, startTicks, gpuId)) {
    setStatusMessage(
        tr("The selected GPU process identity could not be verified."));
    return false;
  }
  ProcessMonitor actions(nullptr, false);
  const auto result = actions.deliverSignalToVerifiedPid(
      pid, startTicks, 15, ProcessMonitor::procPath());
  if (result.outcome != ProcessMonitor::SignalDispatchOutcome::Delivered) {
    setStatusMessage(tr("The process could not be terminated. Check ownership "
                        "and permissions."));
    return false;
  }
  queryGpuProcesses();
  setStatusMessage(tr("Termination signal sent to the selected GPU process."));
  return true;
}

void GpuMonitor::setProcessSamplingEnabled(bool enabled) {
  if (m_processSamplingEnabled == enabled)
    return;
  m_processSamplingEnabled = enabled;
  ++m_processSamplingGeneration;
  if (!enabled && !m_gpuProcesses.isEmpty()) {
    m_gpuProcesses.clear();
    emit gpuProcessesChanged();
  }
}

void GpuMonitor::queryGpuProcesses() {
  const bool requested = std::exchange(m_processListRequested, false);
  if (m_processQueryInFlight) {
    return;
  }
  if (!m_available || m_selectedGpuUuid.isEmpty()) {
    m_lastProcessListMonotonicMs = monotonicNowMs();
    return;
  }
  if (!requested &&
      (!m_processSamplingEnabled || ++m_refreshTickCount % 4 != 1)) {
    return;
  }
  m_processQueryInFlight = true;
  auto *watcher = new QFutureWatcher<QVariantList>(this);
  connect(watcher, &QFutureWatcher<QVariantList>::finished, this,
          [this, watcher, generation = m_generation,
           samplingGeneration = m_processSamplingGeneration] {
            m_processQueryInFlight = false;
            m_lastProcessListMonotonicMs = monotonicNowMs();
            if (generation == m_generation &&
                samplingGeneration == m_processSamplingGeneration &&
                m_available && m_gpuProcesses != watcher->result()) {
              m_gpuProcesses = watcher->result();
              emit gpuProcessesChanged();
            }
            watcher->deleteLater();
            emit refreshCompleted();
          });
  watcher->setFuture(
      QtConcurrent::run(&GpuMonitor::probeGpuProcesses, m_selectedGpuUuid));
}

QVariantList GpuMonitor::probeGpuProcesses(const QString &uuid) {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 1500;

  // Reject identities born during or after the provider query. The provider
  // identifies a process by PID alone and the kernel may recycle that number.
  timespec bootTime{};
  const qint64 ticksPerSecond = sysconf(_SC_CLK_TCK);
  const qint64 queryStartTicks =
      clock_gettime(CLOCK_BOOTTIME, &bootTime) == 0 && ticksPerSecond > 0
          ? bootTime.tv_sec * ticksPerSecond +
                bootTime.tv_nsec * ticksPerSecond / 1000000000LL
          : 0;
  const auto captureIdentity = [queryStartTicks](int pid) {
    const auto ticks = ProcessMonitor::currentIdentity(pid);
    return ticks < queryStartTicks ? ticks : 0;
  };

  QVariantList processes;
  QSet<int> seenPids;

  // 1. Query full nvidia-smi table which lists both Compute and Graphics
  // processes
  const auto smiResult =
      runner.run(QStringLiteral("nvidia-smi"),
                 {QStringLiteral("--id=%1").arg(uuid)}, options);
  if (smiResult.success()) {
    // Matches: |   0   N/A  N/A   204705   G   /usr/lib64/firefox/firefox
    // 168MiB |
    static const QRegularExpression procPattern(QStringLiteral(
        R"(\|\s*\d+\s+(?:N/A|\d+)\s+(?:N/A|\d+)\s+(\d+)\s+([CG\+]+)\s+(.+?)\s+(\d+)\s*MiB\s*\|)"));

    auto it = procPattern.globalMatch(smiResult.stdout);
    while (it.hasNext()) {
      auto match = it.next();
      int pid = match.captured(1).toInt();
      QString ptypeStr = match.captured(2).trimmed();
      QString rawName = match.captured(3).trimmed();
      int vram = match.captured(4).toInt();

      if (pid > 0 && !seenPids.contains(pid)) {
        seenPids.insert(pid);

        // Resolve clean process name from /proc/<pid>/comm if available
        QString cleanName =
            readFileText(QStringLiteral("/proc/%1/comm").arg(pid)).trimmed();
        if (cleanName.isEmpty()) {
          cleanName = rawName.contains(QLatin1Char('/'))
                          ? QFileInfo(rawName).fileName()
                          : rawName;
        }

        QString typeLabel;
        if (ptypeStr.contains(QLatin1Char('C')) &&
            ptypeStr.contains(QLatin1Char('G'))) {
          typeLabel = QStringLiteral("Compute / Graphics");
        } else if (ptypeStr.contains(QLatin1Char('C'))) {
          typeLabel = QStringLiteral("Compute / CUDA");
        } else {
          typeLabel = QStringLiteral("Graphics / Display");
        }

        QVariantMap item;
        item[QStringLiteral("pid")] = pid;
        item.insert("startTimeTicks", captureIdentity(pid));
        item[QStringLiteral("name")] = cleanName;
        item[QStringLiteral("type")] = typeLabel;
        item[QStringLiteral("vramMiB")] = vram;
        processes.append(item);
      }
    }
  }

  // 2. Query compute applications only if first pass didn't find any processes
  // or failed
  if (processes.isEmpty()) {
    const auto computeResult = runner.run(
        QStringLiteral("nvidia-smi"),
        {QStringLiteral("--id=%1").arg(uuid),
         QStringLiteral("--query-compute-apps=pid,process_name,used_memory"),
         QStringLiteral("--format=csv,noheader,nounits")},
        options);

    if (computeResult.success()) {
      const QStringList lines =
          computeResult.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
      for (const QString &line : lines) {
        const QStringList cols =
            line.split(QLatin1Char(','), Qt::KeepEmptyParts);
        if (cols.size() >= 3) {
          int pid = 0;
          int vram = 0;
          parseMetricInt(cols.at(0), &pid);
          QString rawName = cols.at(1).trimmed();
          parseMetricInt(cols.at(2), &vram);
          if (pid > 0 && !seenPids.contains(pid)) {
            seenPids.insert(pid);
            QString cleanName =
                readFileText(QStringLiteral("/proc/%1/comm").arg(pid))
                    .trimmed();
            if (cleanName.isEmpty()) {
              cleanName = rawName.contains(QLatin1Char('/'))
                              ? QFileInfo(rawName).fileName()
                              : rawName;
            }
            QVariantMap item;
            item[QStringLiteral("pid")] = pid;
            item.insert("startTimeTicks", captureIdentity(pid));
            item[QStringLiteral("name")] = cleanName;
            item[QStringLiteral("type")] = QStringLiteral("Compute / CUDA");
            item[QStringLiteral("vramMiB")] = vram;
            processes.append(item);
          }
        }
      }
    }
  }

  // Sort processes from highest VRAM usage to lowest
  std::sort(processes.begin(), processes.end(),
            [](const QVariant &a, const QVariant &b) {
              const int vramA =
                  a.toMap().value(QStringLiteral("vramMiB")).toInt();
              const int vramB =
                  b.toMap().value(QStringLiteral("vramMiB")).toInt();
              if (vramA != vramB) {
                return vramA > vramB;
              }
              return a.toMap().value(QStringLiteral("pid")).toInt() <
                     b.toMap().value(QStringLiteral("pid")).toInt();
            });

  return processes;
}

QVariantList GpuMonitor::probeGpuDevices(
    const std::shared_ptr<std::atomic_bool> &cancelRequested) {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 1200;
  options.cancelRequested = cancelRequested;

  const auto result =
      runner.run(QStringLiteral("nvidia-smi"),
                 {QStringLiteral("--query-gpu=index,name,uuid,pci.bus_id"),
                  QStringLiteral("--format=csv,noheader,nounits")},
                 options);

  return result.success() ? parseInventory(result.stdout, 4) : QVariantList{};
}

void GpuMonitor::setAvailable(bool value) {
  if (m_available == value) {
    return;
  }

  m_available = value;
  emit availableChanged();
}

void GpuMonitor::setStatusMessage(const QString &value) {
  if (m_statusMessage == value) {
    return;
  }

  m_statusMessage = value;
  emit statusMessageChanged();
}
