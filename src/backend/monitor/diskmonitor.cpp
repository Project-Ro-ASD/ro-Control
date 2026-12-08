#include "diskmonitor.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>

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

DiskMonitor::DiskMonitor(QObject *parent) : QObject(parent) {
  m_timer.setInterval(kDefaultUpdateIntervalMs);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &DiskMonitor::refresh);

  m_sampleTimer.start();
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
  emit runningChanged();
}

void DiskMonitor::refresh() {
  // Read /proc/mounts to discover real block-device mount points
  QFile mountsFile(mountsPath());
  if (!mountsFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
    setStatusMessage(QStringLiteral("Cannot read /proc/mounts"));
    m_disks.clear();
    m_cachedDiskStats.clear();
    m_blockMetaCache.clear();
    m_prevReadSectors.clear();
    m_prevWriteSectors.clear();
    m_sampleTimer.restart();
    setAvailable(false);
    emit diskStatsChanged();
    return;
  }

  setStatusMessage(QString());
  QTextStream mstream(&mountsFile);
  QList<DiskStats> fresh;
  fresh.reserve(16);

  while (!mstream.atEnd()) {
    const QString line = mstream.readLine();
    if (line.isEmpty() || line.startsWith('#')) {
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
    const auto cachedIt = m_blockMetaCache.constFind(device);
    if (cachedIt != m_blockMetaCache.cend()) {
      disk.blockDevice = cachedIt->blockDevice;
      disk.parentDevice = cachedIt->parentDevice;
      disk.encryption = cachedIt->encryption;
    } else {
      resolveBlockDevice(disk);
      m_blockMetaCache.insert(
          device, {disk.blockDevice, disk.parentDevice, disk.encryption});
    }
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

  // Parse /proc/diskstats for I/O counters
  // Format: major minor dev sectorsRead ... sectorsWritten ...
  QFile diskstatsFile(diskstatsPath());
  if (diskstatsFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
    QTextStream ds(&diskstatsFile);

    QHash<QString, quint64> deviceSectorsRead;
    QHash<QString, quint64> deviceSectorsWritten;

    while (!ds.atEnd()) {
      const QString line = ds.readLine();
      if (line.isEmpty()) {
        continue;
      }

      const QStringList parts = line.split(' ', Qt::SkipEmptyParts);
      if (parts.size() < 14) {
        continue;
      }

      const QString deviceName = parts.at(2); // e.g. "sda", "nvme0n1"
      bool ok = false;
      const quint64 sectorsRead = parts.at(5).toULongLong(&ok);
      if (!ok) {
        continue;
      }
      const quint64 sectorsWritten = parts.at(9).toULongLong(&ok);
      if (!ok) {
        continue;
      }

      deviceSectorsRead.insert(deviceName, sectorsRead);
      deviceSectorsWritten.insert(deviceName, sectorsWritten);
    }
    diskstatsFile.close();

    const quint64 sampleMs = static_cast<quint64>(m_sampleTimer.elapsed());
    for (auto &disk : fresh) {
      const QString &name = disk.blockDevice;
      if (!deviceSectorsRead.contains(name))
        continue;

      disk.ioAvailable = true;
      const quint64 read = deviceSectorsRead.value(name);
      const quint64 written = deviceSectorsWritten.value(name);
      disk.readBytes = read * 512;
      disk.writeBytes = written * 512;
      if (sampleMs > 0 && m_prevReadSectors.contains(name)) {
        const quint64 previous = m_prevReadSectors.value(name);
        if (read >= previous)
          disk.readBytesPerSec = (read - previous) * 512 * 1000 / sampleMs;
      }
      if (sampleMs > 0 && m_prevWriteSectors.contains(name)) {
        const quint64 previous = m_prevWriteSectors.value(name);
        if (written >= previous)
          disk.writeBytesPerSec = (written - previous) * 512 * 1000 / sampleMs;
      }
    }
    m_prevReadSectors = deviceSectorsRead;
    m_prevWriteSectors = deviceSectorsWritten;
  } else {
    m_prevReadSectors.clear();
    m_prevWriteSectors.clear();
  }

  m_disks = fresh;
  QVariantList projected;
  projected.reserve(m_disks.size());
  for (const auto &d : m_disks) {
    QVariantMap map;
    map.insert(QStringLiteral("device"), d.device);
    map.insert(QStringLiteral("mountPoint"), d.mountPoint);
    map.insert(QStringLiteral("fsType"), d.fsType);
    map.insert(QStringLiteral("blockDevice"), d.blockDevice);
    map.insert(QStringLiteral("parentDevice"), d.parentDevice);
    map.insert(QStringLiteral("encryption"), d.encryption);
    map.insert(QStringLiteral("capacityAvailable"), d.capacityAvailable);
    map.insert(QStringLiteral("ioAvailable"), d.ioAvailable);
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
  m_cachedDiskStats = std::move(projected);
  m_sampleTimer.restart();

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