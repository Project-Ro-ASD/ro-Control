#include "rammonitor.h"
#include "linuxmetrics.h"
#include "telemetrycontract.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>

#include <algorithm>
#include <limits>

namespace {

struct RamSnapshot {
  bool valid = false;
  int totalMiB = 0;
  int usedMiB = 0;
  int usagePercent = 0;
};

QString meminfoPath() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_MEMINFO_PATH").trimmed();
  return overridePath.isEmpty() ? QStringLiteral("/proc/meminfo")
                                : overridePath;
}

QString swapsPath() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_SWAPS_PATH").trimmed();
  return overridePath.isEmpty() ? QStringLiteral("/proc/swaps") : overridePath;
}

QString zramSysfsRoot() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_ZRAM_SYSFS_ROOT").trimmed();
  return overridePath.isEmpty() ? QStringLiteral("/sys/block") : overridePath;
}

QString zswapEnabledPath() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_ZSWAP_ENABLED_PATH").trimmed();
  return overridePath.isEmpty()
             ? QStringLiteral("/sys/module/zswap/parameters/enabled")
             : overridePath;
}

qint64 readIntegerFile(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return -1;

  bool ok = false;
  const qint64 value =
      QString::fromUtf8(file.readAll()).trimmed().toLongLong(&ok);
  return ok && value >= 0 ? value : -1;
}

RamSnapshot buildSnapshot(qint64 memTotalKiB, qint64 memAvailableKiB) {
  if (memTotalKiB <= 0 || memAvailableKiB < 0 ||
      memAvailableKiB > memTotalKiB) {
    return {};
  }

  const qint64 usedKiB = memTotalKiB - memAvailableKiB;
  RamSnapshot snapshot;
  snapshot.valid = true;
  snapshot.totalMiB = static_cast<int>(memTotalKiB / 1024);
  snapshot.usedMiB = static_cast<int>(usedKiB / 1024);
  snapshot.usagePercent =
      std::clamp(static_cast<int>((static_cast<double>(usedKiB) /
                                   static_cast<double>(memTotalKiB)) *
                                  100.0),
                 0, 100);
  return snapshot;
}

} // namespace

RamMonitor::RamMonitor(QObject *parent) : QObject(parent) {
  m_timer.setInterval(1000);
  m_timer.setTimerType(Qt::VeryCoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &RamMonitor::refresh);

  start();
  refresh();
}

bool RamMonitor::available() const { return m_available; }

bool RamMonitor::running() const { return m_timer.isActive(); }

int RamMonitor::totalMiB() const { return m_totalMiB; }

int RamMonitor::usedMiB() const { return m_usedMiB; }

int RamMonitor::usagePercent() const { return m_usagePercent; }

bool RamMonitor::zramAvailable() const { return m_zramAvailable; }

int RamMonitor::zramTotalMiB() const { return m_zramTotalMiB; }

int RamMonitor::zramUsedMiB() const { return m_zramUsedMiB; }

int RamMonitor::zramPhysicalMiB() const { return m_zramPhysicalMiB; }

double RamMonitor::zramCompressionRatio() const {
  return m_zramCompressionRatio;
}

bool RamMonitor::zswapEnabled() const { return m_zswapEnabled; }

int RamMonitor::updateInterval() const { return m_timer.interval(); }

void RamMonitor::refresh() {
  using namespace RoControl::LinuxMetrics;
  refreshCompressionTelemetry();
  QHash<QByteArray, qint64> values;
  for (const auto &line : read(meminfoPath()).split('\n')) {
    const auto fields = line.simplified().split(' ');
    if (fields.size() != 3 || fields.at(2) != "kB")
      continue;
    bool ok = false;
    const qint64 value = fields.at(1).toLongLong(&ok);
    if (ok && value >= 0 && value <= std::numeric_limits<qint64>::max() / 4096)
      values.insert(fields.at(0), value);
  }
  const qint64 total = values.value("MemTotal:", -1);
  qint64 availableKiB = values.value("MemAvailable:", -1);
  const auto buffers = values.value("Buffers:", -1);
  const auto cached = values.value("Cached:", -1);
  const auto free = values.value("MemFree:", -1);
  const bool estimated =
      availableKiB < 0 && free >= 0 && buffers >= 0 && cached >= 0;
  if (estimated) {
    availableKiB = free + buffers + cached + values.value("SReclaimable:") -
                   values.value("Shmem:");
  }
  const auto snapshot = buildSnapshot(total, availableKiB);
  m_capturedAt = QDateTime::currentMSecsSinceEpoch();
  m_metrics.clear();
  const auto addBytes = [this](const char *key, qint64 kib) {
    if (kib >= 0)
      m_metrics.insert(QString::fromLatin1(key), kib * 1024);
  };
  if (total > 0)
    addBytes("totalBytes", total);
  addBytes("bufferBytes", buffers);
  addBytes("cacheBytes", cached);
  addBytes("reclaimableSlabBytes", values.value("SReclaimable:", -1));
  addBytes("sharedBytes", values.value("Shmem:", -1));
  const auto swap = values.value("SwapTotal:", -1);
  const auto swapFree = values.value("SwapFree:", -1);
  addBytes("swapTotalBytes", swap);
  if (swapFree >= 0 && swapFree <= swap)
    addBytes("swapUsedBytes", swap - swapFree);

  QVariantMap pressure;
  for (const auto &line :
       read(path("RO_CONTROL_MEMORY_PSI_PATH", "/proc/pressure/memory"))
           .split('\n')) {
    const auto fields = line.simplified().split(' ');
    const auto scope = fields.value(0);
    if (scope != "some" && scope != "full")
      continue;
    QVariantMap row;
    for (const auto &field : fields.mid(1)) {
      const auto pair = field.split('=');
      if (pair.size() != 2)
        continue;
      bool ok = false;
      if (pair.at(0) == "total") {
        const auto micros = pair.at(1).toULongLong(&ok);
        if (ok)
          row.insert("totalMicroseconds", micros);
      } else if (pair.at(0) == "avg10" || pair.at(0) == "avg60" ||
                 pair.at(0) == "avg300") {
        const double percent = pair.at(1).toDouble(&ok);
        if (ok && percent >= 0 && percent <= 100)
          row.insert(QString::fromLatin1(pair.at(0)) + "Percent", percent);
      }
    }
    if (!row.isEmpty())
      pressure.insert(QString::fromLatin1(scope), row);
  }
  if (!pressure.isEmpty())
    m_metrics.insert("pressure", pressure);
  m_metrics.insert("zram", m_zramMetrics);
  if (m_zswapKnown)
    m_metrics.insert("zswapEnabled", m_zswapEnabled);
  if (!snapshot.valid) {
    setAvailable(false);
    clearMetrics();
    emit metricsChanged();
    return;
  }
  addBytes("availableBytes", availableKiB);
  addBytes("usedBytes", total - availableKiB);
  m_metrics.insert("availableEstimated", estimated);
  const double usage = 100.0 * (total - availableKiB) / total;
  m_metrics.insert("usagePercent", usage);
  if (m_usageHistory.size() == 120)
    m_usageHistory.removeFirst();
  m_usageHistory.append(
      QVariantMap{{"capturedAtUtcMs", m_capturedAt}, {"usagePercent", usage}});

  if (m_totalMiB != snapshot.totalMiB) {
    m_totalMiB = snapshot.totalMiB;
    emit totalMiBChanged();
  }

  if (m_usedMiB != snapshot.usedMiB) {
    m_usedMiB = snapshot.usedMiB;
    emit usedMiBChanged();
  }

  if (m_usagePercent != snapshot.usagePercent) {
    m_usagePercent = snapshot.usagePercent;
    emit usagePercentChanged();
  }

  setAvailable(true);
  emit metricsChanged();
}

void RamMonitor::refreshCompressionTelemetry() {
  qint64 zramTotalKiB = 0;
  qint64 zramUsedKiB = 0;
  bool zramSwapFound = false;
  static const QRegularExpression zramSwapName(
      QStringLiteral("^/dev/zram[0-9]+$"));
  QFile swaps(swapsPath());
  if (swaps.open(QIODevice::ReadOnly | QIODevice::Text)) {
    QTextStream stream(&swaps);
    while (!stream.atEnd()) {
      const QStringList fields = stream.readLine().simplified().split(
          QLatin1Char(' '), Qt::SkipEmptyParts);
      if (fields.size() < 5 || !zramSwapName.match(fields.at(0)).hasMatch()) {
        continue;
      }
      bool sizeOk = false;
      bool usedOk = false;
      const qint64 sizeKiB = fields.at(2).toLongLong(&sizeOk);
      const qint64 usedKiB = fields.at(3).toLongLong(&usedOk);
      if (sizeOk && usedOk && sizeKiB >= 0 && usedKiB >= 0 &&
          usedKiB <= sizeKiB &&
          sizeKiB <= std::numeric_limits<qint64>::max() / 1024 - zramTotalKiB) {
        zramSwapFound = true;
        zramTotalKiB += sizeKiB;
        zramUsedKiB += usedKiB;
      }
    }
  }

  qint64 originalBytes = 0;
  qint64 compressedBytes = 0;
  int validMemoryStats = 0;
  int validDiskSizes = 0;
  qint64 physicalBytes = 0;
  const QDir blockRoot(zramSysfsRoot());
  const QStringList devices = blockRoot.entryList(
      {QStringLiteral("zram*")}, QDir::Dirs | QDir::NoDotAndDotDot);
  qint64 diskBytes = 0;
  for (const QString &device : devices) {
    const QString base = blockRoot.filePath(device);
    const qint64 deviceDiskBytes =
        readIntegerFile(base + QStringLiteral("/disksize"));
    if (deviceDiskBytes >= 0 &&
        deviceDiskBytes <= std::numeric_limits<qint64>::max() - diskBytes) {
      diskBytes += deviceDiskBytes;
      ++validDiskSizes;
    }

    QFile stat(base + QStringLiteral("/mm_stat"));
    if (!stat.open(QIODevice::ReadOnly | QIODevice::Text))
      continue;
    const QStringList values = QString::fromUtf8(stat.readAll())
                                   .simplified()
                                   .split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (values.size() < 3)
      continue;
    bool originalOk = false;
    bool physicalOk = false;
    const qint64 deviceOriginal = values.at(0).toLongLong(&originalOk);
    const qint64 devicePhysical = values.at(2).toLongLong(&physicalOk);
    bool compressedOk = false;
    const qint64 deviceCompressed = values.at(1).toLongLong(&compressedOk);
    if (originalOk && physicalOk && compressedOk && deviceOriginal >= 0 &&
        devicePhysical >= 0 && deviceCompressed >= 0 &&
        deviceOriginal <= std::numeric_limits<qint64>::max() - originalBytes &&
        devicePhysical <= std::numeric_limits<qint64>::max() - physicalBytes &&
        deviceCompressed <=
            std::numeric_limits<qint64>::max() - compressedBytes) {
      originalBytes += deviceOriginal;
      compressedBytes += deviceCompressed;
      physicalBytes += devicePhysical;
      ++validMemoryStats;
    }
  }

  m_zramMetrics = {{"deviceCount", devices.size()}};
  if (zramSwapFound) {
    m_zramMetrics.insert("swapCapacityBytes", zramTotalKiB * 1024);
    m_zramMetrics.insert("swapUsedBytes", zramUsedKiB * 1024);
  }
  if (validDiskSizes > 0 && validDiskSizes == devices.size())
    m_zramMetrics.insert("capacityBytes", diskBytes);
  if (validMemoryStats > 0 && validMemoryStats == devices.size()) {
    m_zramMetrics.insert("originalBytes", originalBytes);
    m_zramMetrics.insert("compressedBytes", compressedBytes);
    m_zramMetrics.insert("allocatedBytes", physicalBytes);
    if (compressedBytes > 0)
      m_zramMetrics.insert("compressionRatio",
                           double(originalBytes) / compressedBytes);
  }
  if (zramTotalKiB == 0 && diskBytes > 0)
    zramTotalKiB = diskBytes / 1024;
  if (!zramSwapFound && originalBytes > 0)
    zramUsedKiB = originalBytes / 1024;

  const bool available = zramTotalKiB > 0 || !devices.isEmpty();
  const int totalMiB = static_cast<int>(zramTotalKiB / 1024);
  const int usedMiB = static_cast<int>(zramUsedKiB / 1024);
  const int physicalMiB = static_cast<int>(physicalBytes / (1024 * 1024));
  const double ratio = physicalBytes > 0 && originalBytes > 0
                           ? static_cast<double>(originalBytes) /
                                 static_cast<double>(physicalBytes)
                           : 0.0;
  if (m_zramAvailable != available || m_zramTotalMiB != totalMiB ||
      m_zramUsedMiB != usedMiB || m_zramPhysicalMiB != physicalMiB ||
      !qFuzzyCompare(m_zramCompressionRatio + 1.0, ratio + 1.0)) {
    m_zramAvailable = available;
    m_zramTotalMiB = totalMiB;
    m_zramUsedMiB = usedMiB;
    m_zramPhysicalMiB = physicalMiB;
    m_zramCompressionRatio = ratio;
    emit zramChanged();
  }

  QFile zswap(zswapEnabledPath());
  bool zswapEnabled = false;
  m_zswapKnown = false;
  if (zswap.open(QIODevice::ReadOnly | QIODevice::Text)) {
    const QString value =
        QString::fromUtf8(zswap.readAll()).trimmed().toLower();
    zswapEnabled = value == QStringLiteral("y") ||
                   value == QStringLiteral("1") ||
                   value == QStringLiteral("enabled");
    m_zswapKnown = zswapEnabled || value == QStringLiteral("n") ||
                   value == QStringLiteral("0") ||
                   value == QStringLiteral("disabled");
  }
  if (m_zswapEnabled != zswapEnabled) {
    m_zswapEnabled = zswapEnabled;
    emit zswapChanged();
  }
}

void RamMonitor::start() {
  if (m_timer.isActive()) {
    return;
  }

  m_timer.start();
  emit runningChanged();
}

void RamMonitor::stop() {
  if (!m_timer.isActive()) {
    return;
  }

  m_timer.stop();
  emit runningChanged();
}

void RamMonitor::setUpdateInterval(int intervalMs) {
  if (intervalMs < 250 || m_timer.interval() == intervalMs) {
    return;
  }

  m_timer.setInterval(intervalMs);
  emit updateIntervalChanged();
}

void RamMonitor::clearMetrics() {
  if (m_totalMiB != 0) {
    m_totalMiB = 0;
    emit totalMiBChanged();
  }

  if (m_usedMiB != 0) {
    m_usedMiB = 0;
    emit usedMiBChanged();
  }

  if (m_usagePercent != 0) {
    m_usagePercent = 0;
    emit usagePercentChanged();
  }
}

void RamMonitor::setAvailable(bool value) {
  if (m_available == value) {
    return;
  }

  m_available = value;
  emit availableChanged();
}

QVariantMap RamMonitor::metrics() const {
  auto result = m_metrics;
  result.insert("meta", RoControl::sampleMetadata(m_capturedAt, available(),
                                                  "/proc/meminfo",
                                                  updateInterval() * 3LL));
  return result;
}
