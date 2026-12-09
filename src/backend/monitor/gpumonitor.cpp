#include "gpumonitor.h"
#include "linuxmetrics.h"
#include "nvidia/detector.h"
#include "processmonitor.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "telemetrycontract.h"
#include <cmath>
#include <limits>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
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

  bool ok = false;
  const int parsedValue = normalized.toInt(&ok);
  if (!ok) {
    return false;
  }

  *value = parsedValue;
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

QSet<QString> drmDevices() {
  QSet<QString> devices;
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
        devices.insert(device);
      }
    }
  }
  return devices;
}

QString singleDrmDevice() {
  const auto devices = drmDevices();
  return devices.size() == 1 ? *devices.cbegin() : QString();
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
                      &busyPercent)) {
    *utilizationPercent = std::clamp(static_cast<int>(busyPercent), 0, 100);
    anyMetric = true;
  }

  qint64 usedBytes = 0;
  qint64 totalBytes = 0;
  const bool usedOk = readIntegerFile(
      devicePath + QStringLiteral("/mem_info_vram_used"), &usedBytes);
  const bool totalOk = readIntegerFile(
      devicePath + QStringLiteral("/mem_info_vram_total"), &totalBytes);
  if (usedOk && totalOk && totalBytes > 0) {
    if (memoryUsedMiB != nullptr) {
      *memoryUsedMiB = std::max(
          0, static_cast<int>(static_cast<qint64>(usedBytes) / (1024 * 1024)));
    }
    if (memoryTotalMiB != nullptr) {
      *memoryTotalMiB = std::max(
          0, static_cast<int>(static_cast<qint64>(totalBytes) / (1024 * 1024)));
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
  return QSettings().fileName() + QStringLiteral(".gpu-selection");
}

QVariantMap nvidiaMetrics(const QStringList &fields) {
  QVariantMap metrics{{"providerId", "nvidia.smi"},
                      {"memoryKind", "framebuffer"}};
  const auto setInt = [&](int column, const char *key, int maximum) {
    int value = 0;
    if (parseMetricInt(fields.value(column), &value) && value >= 0 &&
        value <= maximum)
      metrics.insert(key, value);
  };
  const auto setPower = [&](int column, const char *key) {
    double value = 0;
    if (parseMetricDouble(fields.value(column), &value) &&
        std::isfinite(value) && value >= 0)
      metrics.insert(key, value);
  };
  setInt(1, "temperatureC", 150);
  setInt(2, "utilizationPercent", 100);
  setInt(3, "vramUsedMiB", std::numeric_limits<int>::max());
  setInt(4, "vramTotalMiB", std::numeric_limits<int>::max());
  setInt(5, "fanSpeedPercent", 100);
  setPower(6, "powerDrawW");
  setPower(7, "powerLimitW");
  setInt(8, "graphicsClockMHz", std::numeric_limits<int>::max());
  setInt(9, "memoryClockMHz", std::numeric_limits<int>::max());
  if (metrics.value("vramTotalMiB").toInt() <= 0 ||
      metrics.value("vramUsedMiB").toInt() >
          metrics.value("vramTotalMiB").toInt()) {
    metrics.remove("vramUsedMiB");
    metrics.remove("vramTotalMiB");
  }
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

struct GpuMonitor::Sample {
  QDeadlineTimer deadline;
  qint64 capturedAt = 0;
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

GpuMonitor::GpuMonitor(QObject *parent, bool processSamplingEnabled)
    : QObject(parent), m_processSamplingEnabled(processSamplingEnabled) {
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

  m_timer.setInterval(1000);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &GpuMonitor::refreshAsync);

  m_thermalExpiry.setSingleShot(true);
  m_thermalExpiry.setTimerType(Qt::PreciseTimer);
  connect(&m_thermalExpiry, &QTimer::timeout, this, [this] {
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
    ++m_generation;
    m_selectedGpuIndex = index;
    m_selectedGpuUuid = expectedUuid;
    m_drmDevice.clear();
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
                                           bool collectInventory) {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 1500;
  const auto program = QStringLiteral("nvidia-smi");
  const auto format = QStringLiteral("--format=csv,noheader,nounits");
  const auto thermalQuery =
      QStringLiteral("--query-gpu=index,name,uuid,pci.bus_id,temperature.gpu");
  CommandRunner::Result telemetry;
  int columns = 18;
  if (CapabilityProbe::isToolAvailable(program)) {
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
  sample.deadline = deadline;
  sample.capturedAt = QDateTime::currentMSecsSinceEpoch();
  if (telemetry.success()) {
    sample.devices = parseInventory(telemetry.stdout, columns);

    const auto rows =
        telemetry.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (qsizetype row = 0; row < sample.devices.size(); ++row) {
      const auto device = sample.devices.at(row).toMap();
      const auto candidate = device.value(QStringLiteral("uuid")).toString();
      const int candidateIndex = device.value(QStringLiteral("index")).toInt();
      const auto fields =
          measurementFields(rows.at(row).split(QLatin1Char(',')));
      if (collectInventory) {
        auto metrics = nvidiaMetrics(fields);
        metrics.insert("hardwareId", candidate);
        metrics.insert("name", device.value("name"));
        metrics.insert("pciAddress",
                       pciAddress(device.value("pciBusId").toString()));
        sample.monitoringSamples.insert(candidate, metrics);
      }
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
  if (collectInventory) {
    sample.monitoringDevices = sample.devices;
    QSet<QString> known;
    for (const auto &device : std::as_const(sample.devices))
      known.insert(pciAddress(device.toMap().value("pciBusId").toString()));

    auto paths = drmDevices().values();
    std::sort(paths.begin(), paths.end());
    for (const auto &path : paths) {
      const auto slot = pciAddress(QFileInfo(path).fileName());
      if (slot.isEmpty() || known.contains(slot) || path == sample.drmDevice)
        continue;
      const auto id = QStringLiteral("pci:") + slot;
      const auto vendor = readFileText(path + QStringLiteral("/vendor"));
      const auto device = readFileText(path + QStringLiteral("/device"));
      const auto name = vendor == "0x1002"   ? QStringLiteral("AMD")
                        : vendor == "0x8086" ? QStringLiteral("Intel")
                        : vendor == "0x10de" ? QStringLiteral("NVIDIA")
                                             : slot;
      sample.monitoringDevices.append(QVariantMap{
          {"uuid", id}, {"pciBusId", slot}, {"name", name + " · " + slot}});
      sample.monitoringSamples.insert(id, {{"hardwareId", id},
                                           {"pciAddress", slot},
                                           {"name", name},
                                           {"providerId", "linux.drm"},
                                           {"deviceId", device},
                                           {"inventoryOnly", true}});
    }
  }
  return sample;
}

void GpuMonitor::refresh() {
  ++m_generation;
  publishSample(
      fetchSample(m_selectedGpuIndex, m_selectedGpuUuid, m_drmDevice,
                  QDeadlineTimer(updateInterval() * 3LL / 2, Qt::PreciseTimer),
                  m_processSamplingEnabled));
  if (m_processSamplingEnabled && !m_selectedGpuUuid.isEmpty()) {
    m_gpuProcesses = probeGpuProcesses(m_selectedGpuUuid);
    emit gpuProcessesChanged();
  }
}

void GpuMonitor::requestRefresh() { refreshAsync(); }

void GpuMonitor::refreshAsync() {
  if (m_asyncRefreshInFlight) {
    return;
  }
  m_asyncRefreshInFlight = true;
  const auto generation = m_generation;
  auto *watcher = new QFutureWatcher<Sample>(this);
  connect(watcher, &QFutureWatcher<Sample>::finished, this,
          [this, watcher, generation] {
            const auto sample = watcher->result();
            watcher->deleteLater();
            m_asyncRefreshInFlight = false;
            if (generation != m_generation) {
              refreshAsync();
              return;
            }
            publishSample(sample);
            queryGpuProcesses();
          });
  watcher->setFuture(QtConcurrent::run(
      &GpuMonitor::fetchSample, m_selectedGpuIndex, m_selectedGpuUuid,
      m_drmDevice, QDeadlineTimer(updateInterval() * 3LL / 2, Qt::PreciseTimer),
      m_processSamplingEnabled));
}

void GpuMonitor::publishSample(const Sample &sample) {
  m_monitoringSamples = sample.monitoringSamples;
  m_monitoringDevices = sample.monitoringDevices;
  m_inventoryCapturedAt = sample.capturedAt;
  m_inventoryDeadline = sample.deadline;
  auto devices = sample.devices;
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
    setStatusMessage(
        tr("GPU telemetry is unavailable for the selected device."));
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

  if (fields.size() >= 15) {
    parseMetricInt(fields.at(14), &nextTlimit);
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

  m_timer.setInterval(intervalMs);
  emit updateIntervalChanged();
}

QVariantMap GpuMonitor::monitoringMetrics(const QString &gpuId) const {
  auto result = m_monitoringSamples.value(gpuId);
  auto meta =
      RoControl::sampleMetadata(m_inventoryCapturedAt, !result.isEmpty(),
                                "nvidia.smi", updateInterval() * 3LL);
  if (m_inventoryCapturedAt > 0 && m_inventoryDeadline.hasExpired()) {
    meta.insert("valid", false);
    meta.insert("status", "stale");
  }
  result.insert("meta", meta);
  return result;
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
  if (!m_processSamplingEnabled || m_processQueryInFlight || !m_available ||
      m_selectedGpuUuid.isEmpty() || (++m_refreshTickCount % 4 != 1)) {
    return;
  }
  m_processQueryInFlight = true;
  auto *watcher = new QFutureWatcher<QVariantList>(this);
  connect(watcher, &QFutureWatcher<QVariantList>::finished, this,
          [this, watcher, generation = m_generation,
           samplingGeneration = m_processSamplingGeneration] {
            m_processQueryInFlight = false;
            if (generation == m_generation && m_processSamplingEnabled &&
                samplingGeneration == m_processSamplingGeneration &&
                m_available && m_gpuProcesses != watcher->result()) {
              m_gpuProcesses = watcher->result();
              emit gpuProcessesChanged();
            }
            watcher->deleteLater();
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
