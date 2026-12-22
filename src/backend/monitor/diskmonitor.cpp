#include "diskmonitor.h"
#include "linuxmetrics.h"
#include "telemetrycontract.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QtConcurrent>
#include <limits>

#include <sys/stat.h>
#include <sys/statvfs.h>
#ifdef __linux__
#include <sys/sysmacros.h>
#else
#include <sys/types.h>
#endif

namespace {

constexpr int kDefaultUpdateIntervalMs = 2000;
constexpr int kMinUpdateIntervalMs = 1000;

QString qEnvOrDefault(const char *name, const QString &fallback) {
  const QString v = qEnvironmentVariable(name).trimmed();
  return v.isEmpty() ? fallback : v;
}

QString decodeMountField(const QString &field) {
  static const QRegularExpression escape(QStringLiteral(R"(\\([0-7]{3}))"));
  QString result;
  qsizetype offset = 0;
  auto matches = escape.globalMatch(field);
  while (matches.hasNext()) {
    const auto match = matches.next();
    result += field.mid(offset, match.capturedStart() - offset);
    result += QChar(match.captured(1).toUShort(nullptr, 8));
    offset = match.capturedEnd();
  }
  return result + field.mid(offset);
}

bool isBelow(const QString &path, const QString &directory) {
  return path == directory || path.startsWith(directory + QLatin1Char('/'));
}

void resolveBlockDevice(DiskMonitor::DiskStats &disk) {
  const QFileInfo source(disk.device);
  const QString canonical = source.canonicalFilePath();
  disk.blockDevice =
      canonical.isEmpty() ? source.fileName() : QFileInfo(canonical).fileName();

  struct stat info{};
  if (stat(QFile::encodeName(disk.device).constData(), &info) != 0 ||
      !S_ISBLK(info.st_mode))
    return;

  const QString sysPath = QFileInfo(QStringLiteral("/sys/dev/block/%1:%2")
                                        .arg(major(info.st_rdev))
                                        .arg(minor(info.st_rdev)))
                              .canonicalFilePath();
  if (sysPath.isEmpty())
    return;
  const QFileInfo node(sysPath);
  disk.blockDevice = node.fileName();
  if (QFileInfo::exists(sysPath + QStringLiteral("/partition")))
    disk.parentDevice = QFileInfo(node.path()).fileName();

  QFile uuid(sysPath + QStringLiteral("/dm/uuid"));
  if (uuid.open(QIODevice::ReadOnly)) {
    const QByteArray type = uuid.read(64);
    if (type.startsWith("CRYPT-LUKS"))
      disk.encryption = QStringLiteral("luks");
    else if (type.startsWith("CRYPT-"))
      disk.encryption = QStringLiteral("dm-crypt");
  }
}

} // namespace

struct DiskMonitor::Snapshot {
  QList<DiskStats> disks;
  QVariantList diskStats;
  QVariantList blockDevices;
  QHash<QString, IoCounters> counters;
  QElapsedTimer sampleTime;
  qint64 capturedAt = 0;
  QString error;
};

DiskMonitor::DiskMonitor(QObject *parent, bool asyncInitialRead)
    : QObject(parent) {
  m_timer.setInterval(kDefaultUpdateIntervalMs);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &DiskMonitor::requestRefresh);

  if (asyncInitialRead)
    requestRefresh();
  else
    refresh();
  start();
}

QString DiskMonitor::mountsPath() {
  return qEnvOrDefault("RO_CONTROL_MOUNTS_PATH",
                       QStringLiteral("/proc/mounts"));
}

QString DiskMonitor::diskstatsPath() {
  return qEnvOrDefault("RO_CONTROL_DISKSTATS_PATH",
                       QStringLiteral("/proc/diskstats"));
}

bool DiskMonitor::available() const { return m_available; }

bool DiskMonitor::running() const { return m_timer.isActive(); }

int DiskMonitor::diskCount() const { return static_cast<int>(m_disks.size()); }

QVariantList DiskMonitor::diskStats() const { return m_cachedDiskStats; }

int DiskMonitor::updateInterval() const { return m_timer.interval(); }

void DiskMonitor::setUpdateInterval(int intervalMs) {
  if (intervalMs < kMinUpdateIntervalMs || m_timer.interval() == intervalMs) {
    return;
  }
  m_timer.setInterval(intervalMs);
  emit updateIntervalChanged();
}

QString DiskMonitor::statusMessage() const { return m_statusMessage; }

void DiskMonitor::start() {
  if (m_timer.isActive()) {
    return;
  }
  m_timer.start();
  emit runningChanged();
}

void DiskMonitor::stop() {
  if (!m_timer.isActive()) {
    return;
  }
  m_timer.stop();
  ++m_generation;
  m_previousIo.clear();
  emit runningChanged();
}

void DiskMonitor::refresh() {
  ++m_generation;
  publish(collect(m_previousIo, m_sampleTimer));
}

void DiskMonitor::requestRefresh() {
  if (m_refreshInFlight)
    return;
  m_refreshInFlight = true;
  const auto generation = m_generation;
  auto *watcher = new QFutureWatcher<Snapshot>(this);
  connect(watcher, &QFutureWatcher<Snapshot>::finished, this,
          [this, watcher, generation] {
            m_refreshInFlight = false;
            watcher->deleteLater();
            if (generation == m_generation)
              publish(watcher->result());
          });
  watcher->setFuture(
      QtConcurrent::run(&DiskMonitor::collect, m_previousIo, m_sampleTimer));
}

DiskMonitor::Snapshot
DiskMonitor::collect(const QHash<QString, IoCounters> &previousIo,
                     QElapsedTimer previousTime) {
  Snapshot snapshot;
  snapshot.capturedAt = QDateTime::currentMSecsSinceEpoch();
  snapshot.sampleTime.start();
  QFile mountsFile(mountsPath());
  if (!mountsFile.open(QIODevice::ReadOnly | QIODevice::Text))
    snapshot.error = QStringLiteral("Cannot read /proc/mounts");

  QList<DiskStats> fresh;
  fresh.reserve(16);

  const QStringList mountLines =
      mountsFile.isOpen() ? RoControl::LinuxMetrics::lines(mountsFile)
                          : QStringList{};
  for (const QString &line : mountLines) {
    if (line.startsWith('#')) {
      continue;
    }

    const QStringList parts = line.split(' ');
    if (parts.size() < 3) {
      continue;
    }

    const QString device = decodeMountField(parts.at(0));
    const QString mountPoint = decodeMountField(parts.at(1));
    const QString fsType = parts.at(2);

    // Keep only real block devices (paths like /dev/sda1, /dev/nvme0n1p1)
    if (!device.startsWith(QLatin1String("/dev/"))) {
      continue;
    }
    if (isBelow(mountPoint, QStringLiteral("/proc")) ||
        isBelow(mountPoint, QStringLiteral("/sys")) ||
        isBelow(mountPoint, QStringLiteral("/dev")) ||
        isBelow(mountPoint, QStringLiteral("/run")) ||
        fsType.startsWith(QLatin1String("fuse")) ||
        fsType == QLatin1String("autofs")) {
      continue;
    }

    DiskStats disk;
    disk.device = device;
    disk.mountPoint = mountPoint;
    disk.fsType = fsType;
    disk.readOnlyMount =
        parts.value(3).split(QLatin1Char(',')).contains(QStringLiteral("ro"));
    resolveBlockDevice(disk);
    fresh.append(disk);
  }
  mountsFile.close();

  // statvfs for each mount point to get totals
  for (auto &disk : fresh) {
    struct statvfs st;
    if (statvfs(qPrintable(disk.mountPoint), &st) != 0) {
      disk.usagePercent = 0.0;
      continue;
    }
    disk.capacityAvailable = true;
    const quint64 blockSize = static_cast<quint64>(st.f_frsize);
    disk.totalBytes = static_cast<quint64>(st.f_blocks) * blockSize;
    disk.freeBytes = static_cast<quint64>(st.f_bfree) * blockSize;
    disk.availableBytes = static_cast<quint64>(st.f_bavail) * blockSize;
    disk.usedBytes =
        disk.totalBytes > disk.freeBytes ? disk.totalBytes - disk.freeBytes : 0;
    disk.usagePercent = (disk.totalBytes > 0)
                            ? (100.0 * static_cast<double>(disk.usedBytes) /
                               static_cast<double>(disk.totalBytes))
                            : 0.0;
  }

  using namespace RoControl::LinuxMetrics;
  const QDir blockRoot(path("RO_CONTROL_BLOCK_SYSFS_ROOT", "/sys/class/block"));
  const auto sampleMs =
      previousTime.isValid() ? previousTime.msecsTo(snapshot.sampleTime) : 0;
  QHash<QString, IoCounters> counters;
  QHash<QString, QVariantMap> ioMetrics;
  QVariantList devices;
  for (const auto &line : read(diskstatsPath()).split('\n')) {
    const auto fields = line.simplified().split(' ');
    if (fields.size() < 14)
      continue;
    const auto name = QString::fromLatin1(fields.at(2));
    if (name.contains('/') || name == "." || name == "..")
      continue;
    IoCounters io;
    io.deviceNumber = QString::fromLatin1(fields.at(0) + ':' + fields.at(1));
    quint64 *values[] = {&io.reads,   &io.read,    &io.readMs, &io.writes,
                         &io.written, &io.writeMs, &io.busyMs};
    constexpr int columns[] = {3, 5, 6, 7, 9, 10, 12};
    bool valid = true;
    for (size_t i = 0; i < std::size(columns); ++i) {
      bool ok = false;
      *values[i] = fields.at(columns[i]).toULongLong(&ok);
      valid &= ok;
    }
    if (!valid || io.read > std::numeric_limits<quint64>::max() / 512 ||
        io.written > std::numeric_limits<quint64>::max() / 512)
      continue;
    const QString base = blockRoot.filePath(name);
    if (const auto sequence = number(base + "/diskseq");
        sequence && *sequence > 0)
      io.generation = QString::number(*sequence);
    counters.insert(name, io);
    QVariantMap stats{{"readBytes", io.read * 512},
                      {"writeBytes", io.written * 512},
                      {"readOperations", io.reads},
                      {"writeOperations", io.writes},
                      {"rateValid", false}};
    const auto previous = previousIo.constFind(name);
    if (sampleMs > 0 && previous != previousIo.cend() &&
        io.follows(*previous)) {
      const double seconds = sampleMs / 1000.0;
      const auto reads = io.reads - previous->reads;
      const auto writes = io.writes - previous->writes;
      stats.insert("rateValid", true);
      stats.insert("readBytesPerSec",
                   (io.read - previous->read) * 512.0 / seconds);
      stats.insert("writeBytesPerSec",
                   (io.written - previous->written) * 512.0 / seconds);
      stats.insert("readIops", reads / seconds);
      stats.insert("writeIops", writes / seconds);
      stats.insert(
          "ioBusyPercent",
          qMin(100.0, 100.0 * (io.busyMs - previous->busyMs) / sampleMs));
      if (reads)
        stats.insert("readLatencyMs",
                     double(io.readMs - previous->readMs) / reads);
      if (writes)
        stats.insert("writeLatencyMs",
                     double(io.writeMs - previous->writeMs) / writes);
    }
    ioMetrics.insert(name, stats);
    if (!QFileInfo::exists(base))
      continue;
    const auto canonical = QFileInfo(base).canonicalFilePath();
    const bool partition = QFileInfo::exists(base + "/partition");
    const auto backing =
        QDir(base + "/slaves").entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    const bool virtualDevice = canonical.contains("/virtual/block/");
    QVariantMap device{{"name", name},
                       {"deviceNumber", io.deviceNumber},
                       {"kind", partition            ? "partition"
                                : !backing.isEmpty() ? "logical"
                                : virtualDevice      ? "virtual"
                                                     : "physical"},
                       {"backingDevices", backing},
                       {"io", stats}};
    if (!io.generation.isEmpty())
      device.insert("generation", io.generation);
    if (partition) {
      const QString parent = QFileInfo(QFileInfo(canonical).path()).fileName();
      device.insert("parentDevice", parent);
    }
    if (const auto sectors = number(base + "/size");
        sectors &&
        quint64(*sectors) <= std::numeric_limits<quint64>::max() / 512)
      device.insert("capacityBytes", quint64(*sectors) * 512);
    if (!partition && name.startsWith("nvme")) {
      const auto hwmons =
          QDir(base + "/device/hwmon").entryList({"hwmon*"}, QDir::Dirs);
      for (const auto &hwmon : hwmons) {
        const auto value =
            number(base + "/device/hwmon/" + hwmon + "/temp1_input");
        if (value && *value <= 150000) {
          device.insert("temperatureC", *value / 1000.0);
          break;
        }
      }
    }
    QStringList mounts;
    for (const auto &disk : fresh) {
      if (disk.blockDevice == name)
        mounts.append(disk.mountPoint);
    }
    device.insert("mountPoints", mounts);
    devices.append(device);
  }
  snapshot.blockDevices = std::move(devices);
  snapshot.counters = std::move(counters);
  for (auto &disk : fresh) {
    const auto stats = ioMetrics.value(disk.blockDevice);
    disk.ioAvailable = !stats.isEmpty();
    disk.readBytes = stats.value("readBytes").toULongLong();
    disk.writeBytes = stats.value("writeBytes").toULongLong();
    disk.readBytesPerSec = stats.value("readBytesPerSec").toULongLong();
    disk.writeBytesPerSec = stats.value("writeBytesPerSec").toULongLong();
  }

  QVariantList projected;
  projected.reserve(fresh.size());
  for (const auto &d : fresh) {
    QVariantMap map;
    map.insert(QStringLiteral("device"), d.device);
    map.insert(QStringLiteral("mountPoint"), d.mountPoint);
    map.insert(QStringLiteral("fsType"), d.fsType);
    map.insert(QStringLiteral("blockDevice"), d.blockDevice);
    map.insert(QStringLiteral("parentDevice"), d.parentDevice);
    map.insert(QStringLiteral("encryption"), d.encryption);
    map.insert(QStringLiteral("capacityAvailable"), d.capacityAvailable);
    map.insert(QStringLiteral("ioAvailable"), d.ioAvailable);
    map.insert("io", ioMetrics.value(d.blockDevice));
    map.insert(QStringLiteral("readOnlyMount"), d.readOnlyMount);
    map.insert(QStringLiteral("totalBytes"),
               QVariant::fromValue<quint64>(d.totalBytes));
    map.insert(QStringLiteral("freeBytes"),
               QVariant::fromValue<quint64>(d.freeBytes));
    map.insert(QStringLiteral("availableBytes"),
               QVariant::fromValue(d.availableBytes));
    map.insert(QStringLiteral("usedBytes"),
               QVariant::fromValue<quint64>(d.usedBytes));
    map.insert(QStringLiteral("usagePercent"), d.usagePercent);
    map.insert(QStringLiteral("readBytes"),
               QVariant::fromValue<quint64>(d.readBytes));
    map.insert(QStringLiteral("writeBytes"),
               QVariant::fromValue<quint64>(d.writeBytes));
    map.insert(QStringLiteral("readBytesPerSec"),
               QVariant::fromValue<quint64>(d.readBytesPerSec));
    map.insert(QStringLiteral("writeBytesPerSec"),
               QVariant::fromValue<quint64>(d.writeBytesPerSec));
    projected.append(map);
  }
  snapshot.disks = std::move(fresh);
  snapshot.diskStats = std::move(projected);
  return snapshot;
}

void DiskMonitor::publish(Snapshot snapshot) {
  m_disks = std::move(snapshot.disks);
  m_cachedDiskStats = std::move(snapshot.diskStats);
  m_blockDevices = std::move(snapshot.blockDevices);
  m_previousIo = std::move(snapshot.counters);
  m_sampleTimer = snapshot.sampleTime;
  m_capturedAt = snapshot.capturedAt;
  setStatusMessage(snapshot.error);

  setAvailable(!m_disks.isEmpty());
  emit diskStatsChanged();
}

void DiskMonitor::setAvailable(bool value) {
  if (m_available == value) {
    return;
  }
  m_available = value;
  emit availableChanged();
}

void DiskMonitor::setStatusMessage(const QString &value) {
  if (m_statusMessage == value) {
    return;
  }
  m_statusMessage = value;
  emit statusMessageChanged();
}
QVariantMap DiskMonitor::metrics() const {
  return {{"meta", RoControl::sampleMetadata(
                       m_capturedAt, available() || !m_blockDevices.isEmpty(),
                       "/proc/diskstats", updateInterval() * 3LL)},
          {"blockDevices", m_blockDevices}};
}
