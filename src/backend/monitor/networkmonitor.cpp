#include "networkmonitor.h"
#include "linuxmetrics.h"
#include "telemetrycontract.h"
#include <QDir>
#include <QFileInfo>
#include <limits>

#include <QFile>
#include <QNetworkInterface>
#include <QTextStream>

namespace {

constexpr int kDefaultUpdateIntervalMs = 2000;
constexpr int kMinUpdateIntervalMs = 1000;

QString qEnvOrDefault(const char *name, const QString &fallback) {
  const QString v = qEnvironmentVariable(name).trimmed();
  return v.isEmpty() ? fallback : v;
}

} // namespace

NetworkMonitor::NetworkMonitor(QObject *parent) : QObject(parent) {
  m_timer.setInterval(kDefaultUpdateIntervalMs);
  m_timer.setTimerType(Qt::CoarseTimer);
  connect(&m_timer, &QTimer::timeout, this, &NetworkMonitor::refresh);

  m_sampleTimer.start();
  refresh();
  start();
}

QString NetworkMonitor::netDevPath() {
  return qEnvOrDefault("RO_CONTROL_NET_DEV_PATH",
                       QStringLiteral("/proc/net/dev"));
}

bool NetworkMonitor::available() const { return m_available; }

bool NetworkMonitor::running() const { return m_timer.isActive(); }

int NetworkMonitor::interfaceCount() const {
  return static_cast<int>(m_interfaces.size());
}

quint64 NetworkMonitor::totalRxBytesPerSec() const {
  return m_totalRxBytesPerSec;
}

quint64 NetworkMonitor::totalTxBytesPerSec() const {
  return m_totalTxBytesPerSec;
}

QVariantList NetworkMonitor::interfaces() const { return m_cachedInterfaces; }

int NetworkMonitor::updateInterval() const { return m_timer.interval(); }

QString NetworkMonitor::statusMessage() const { return m_statusMessage; }

void NetworkMonitor::start() {
  if (m_timer.isActive()) {
    return;
  }
  m_timer.start();
  emit runningChanged();
}

void NetworkMonitor::stop() {
  if (!m_timer.isActive()) {
    return;
  }
  m_timer.stop();
  emit runningChanged();
}

void NetworkMonitor::refresh() {
  parseNetDev();
  readLinkInfo();
  computeDeltas();
  m_capturedAt = QDateTime::currentMSecsSinceEpoch();

  QVariantList projected;
  projected.reserve(m_interfaces.size());
  for (const auto &iface : m_interfaces) {
    QVariantMap map;
    map.insert(QStringLiteral("name"), iface.name);
    map.insert("rateValid", iface.rateValid);
    if (!iface.kind.isEmpty())
      map.insert("kind", iface.kind);
    if (iface.ifIndex >= 0)
      map.insert("ifIndex", iface.ifIndex);
    if (iface.linkSpeedMbps > 0 && iface.linkState == "up")
      map.insert("linkSpeedMbps", iface.linkSpeedMbps);
    map.insert(QStringLiteral("linkState"), iface.linkState);
    map.insert(QStringLiteral("addresses"), iface.addresses);
    map.insert(QStringLiteral("mtu"), iface.mtu);
    map.insert(QStringLiteral("rxBytes"),
               QVariant::fromValue<quint64>(iface.rxBytes));
    map.insert(QStringLiteral("txBytes"),
               QVariant::fromValue<quint64>(iface.txBytes));
    map.insert(QStringLiteral("rxBytesPerSec"),
               QVariant::fromValue<quint64>(iface.rxBytesPerSec));
    map.insert(QStringLiteral("txBytesPerSec"),
               QVariant::fromValue<quint64>(iface.txBytesPerSec));
    map.insert(QStringLiteral("rxPackets"),
               QVariant::fromValue<quint64>(iface.rxPackets));
    map.insert(QStringLiteral("txPackets"),
               QVariant::fromValue<quint64>(iface.txPackets));
    map.insert(QStringLiteral("rxErrors"),
               QVariant::fromValue<quint64>(iface.rxErrors));
    map.insert(QStringLiteral("txErrors"),
               QVariant::fromValue<quint64>(iface.txErrors));
    map.insert(QStringLiteral("rxDropped"),
               QVariant::fromValue<quint64>(iface.rxDropped));
    map.insert(QStringLiteral("txDropped"),
               QVariant::fromValue<quint64>(iface.txDropped));
    projected.append(map);
  }
  m_cachedInterfaces = std::move(projected);
  if (m_rateHistory.size() == 120)
    m_rateHistory.removeFirst();
  QVariantMap history{{"capturedAtUtcMs", m_capturedAt},
                      {"interfaces", QVariantList{}}};
  QVariantList rates;
  for (const auto &iface : m_interfaces) {
    if (iface.rateValid)
      rates.append(QVariantMap{{"name", iface.name},
                               {"ifIndex", iface.ifIndex},
                               {"rxBytesPerSec", iface.rxBytesPerSec},
                               {"txBytesPerSec", iface.txBytesPerSec}});
  }
  history.insert("interfaces", rates);
  m_rateHistory.append(history);

  setAvailable(!m_interfaces.isEmpty());
  emit networkStatsChanged();
}

void NetworkMonitor::setUpdateInterval(int intervalMs) {
  if (intervalMs < kMinUpdateIntervalMs || m_timer.interval() == intervalMs) {
    return;
  }
  m_timer.setInterval(intervalMs);
  emit updateIntervalChanged();
}

void NetworkMonitor::setAvailable(bool value) {
  if (m_available == value) {
    return;
  }
  m_available = value;
  emit availableChanged();
}

void NetworkMonitor::setStatusMessage(const QString &value) {
  if (m_statusMessage == value) {
    return;
  }
  m_statusMessage = value;
  emit statusMessageChanged();
}

void NetworkMonitor::parseNetDev() {
  QFile file(netDevPath());
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    setStatusMessage(QStringLiteral("Cannot read /proc/net/dev"));
    m_interfaces.clear();
    return;
  }

  setStatusMessage(QString());
  QTextStream stream(&file);
  QList<NetworkInterfaceStats> fresh;

  // /proc/net/dev format:
  // Inter-|   Receive                                                | Transmit
  // face |bytespackets errs drop fifo frame compressed multicast|bytespackets
  // errs drop fifo colls carrier compressed
  //   eth0:  123456  1000    0    0    0    0    0    0  789012  2000    0    0
  //   0    0    0    0

  // skip the two header lines
  stream.readLine();
  stream.readLine();

  while (!stream.atEnd()) {
    QString line = stream.readLine();
    if (line.isEmpty()) {
      continue;
    }

    const int colonPos = line.indexOf(':');
    if (colonPos < 0) {
      continue;
    }

    QString interfaceName = line.left(colonPos).trimmed();
    // Remove any trailing whitespace and common interface prefixes
    if (interfaceName.isEmpty() || interfaceName.contains('/') ||
        interfaceName == "." || interfaceName == "..") {
      continue;
    }

    QStringList fields = line.mid(colonPos + 1).split(' ', Qt::SkipEmptyParts);

    if (fields.size() < 16) {
      continue;
    }

    bool ok = false;
    NetworkInterfaceStats iface;
    iface.name = interfaceName;

    iface.rxBytes = fields.at(0).toULongLong(&ok);
    if (!ok)
      continue;
    iface.rxPackets = fields.at(1).toULongLong(&ok);
    if (!ok)
      continue;
    iface.rxErrors = fields.at(2).toULongLong(&ok);
    if (!ok)
      continue;
    iface.rxDropped = fields.at(3).toULongLong(&ok);
    if (!ok)
      continue;

    iface.txBytes = fields.at(8).toULongLong(&ok);
    if (!ok)
      continue;
    iface.txPackets = fields.at(9).toULongLong(&ok);
    if (!ok)
      continue;
    iface.txErrors = fields.at(10).toULongLong(&ok);
    if (!ok)
      continue;
    iface.txDropped = fields.at(11).toULongLong(&ok);
    if (!ok)
      continue;

    fresh.append(iface);
  }

  file.close();

  m_interfaces = fresh;
}

void NetworkMonitor::readLinkInfo() {
  QStringList currentNames;
  currentNames.reserve(m_interfaces.size());
  for (const auto &iface : m_interfaces) {
    currentNames.append(iface.name);
  }

  const bool namesChanged = (currentNames != m_lastInterfaceNames);
  const bool cacheFresh = !namesChanged && m_linkInfoTimer.isValid() &&
                          m_linkInfoTimer.elapsed() < 5000;

  if (!cacheFresh) {
    m_cachedLinkMeta.clear();
    for (const auto &device : QNetworkInterface::allInterfaces()) {
      if (!device.isValid()) {
        continue;
      }
      CachedLinkMeta meta;
      const auto flags = device.flags();
      meta.linkState = !flags.testFlag(QNetworkInterface::IsUp)
                           ? QStringLiteral("down")
                       : flags.testFlag(QNetworkInterface::IsRunning)
                           ? QStringLiteral("up")
                           : QStringLiteral("no_carrier");
      meta.mtu = qMax(0, device.maximumTransmissionUnit());
      for (const auto &entry : device.addressEntries()) {
        const auto address = entry.ip();
        if (address.isNull())
          continue;
        QString cidr = address.toString();
        if (entry.prefixLength() >= 0)
          cidr += QStringLiteral("/%1").arg(entry.prefixLength());
        meta.addresses.append(cidr);
      }
      meta.addresses.removeDuplicates();
      meta.addresses.sort();
      m_cachedLinkMeta.insert(device.name(), std::move(meta));
    }
    m_lastInterfaceNames = currentNames;
    m_linkInfoTimer.start();
  }

  using namespace RoControl::LinuxMetrics;
  const QDir root(path("RO_CONTROL_NET_SYSFS_ROOT", "/sys/class/net"));
  for (auto &iface : m_interfaces) {
    auto meta = m_cachedLinkMeta.value(iface.name);
    const auto base = root.filePath(iface.name);
    const auto state = read(base + "/operstate");
    if (!state.isEmpty() && state != "unknown")
      meta.linkState = QString::fromLatin1(state);
    iface.ifIndex = number(base + "/ifindex").value_or(-1);
    const bool replaced =
        m_previousIndices.value(iface.name, -1) != iface.ifIndex;
    if (!cacheFresh || replaced ||
        meta.linkState != m_cachedLinkMeta.value(iface.name).linkState) {
      const auto type = number(base + "/type");
      if (type == 772 || iface.name == "lo")
        meta.kind = "loopback";
      else if (QFileInfo::exists(base + "/tun_flags") || type == 65534 ||
               type == 512 || type == 768 || type == 769)
        meta.kind = "tunnel";
      else if (QFileInfo::exists(base + "/wireless"))
        meta.kind = "wifi";
      else if (QFileInfo::exists(base + "/device"))
        meta.kind = "physical";
      else if (QFileInfo(base).canonicalFilePath().contains("/virtual/net/"))
        meta.kind = "virtual";
      meta.speedMbps = number(base + "/speed").value_or(-1);
    }
    m_cachedLinkMeta.insert(iface.name, meta);
    iface.linkState = meta.linkState;
    iface.mtu = meta.mtu;
    iface.addresses = meta.addresses;
    iface.kind = meta.kind;
    iface.linkSpeedMbps = meta.speedMbps;
  }
}

void NetworkMonitor::computeDeltas() {
  const qint64 elapsedMs = m_sampleTimer.restart();
  m_totalRxBytesPerSec = 0;
  m_totalTxBytesPerSec = 0;
  QHash<QString, quint64> nextRx;
  QHash<QString, quint64> nextTx;
  QHash<QString, qint64> indices;
  for (auto &iface : m_interfaces) {
    indices.insert(iface.name, iface.ifIndex);
    if (iface.linkState == "down" || iface.linkState == "no_carrier" ||
        iface.linkState == "lowerlayerdown" || iface.linkState == "dormant")
      continue;
    const quint64 prevRx = m_prevRxBytes.value(iface.name);
    const quint64 prevTx = m_prevTxBytes.value(iface.name);
    iface.rateValid =
        elapsedMs > 0 && elapsedMs < updateInterval() * 3LL &&
        m_prevRxBytes.contains(iface.name) &&
        m_previousIndices.value(iface.name, -1) == iface.ifIndex &&
        iface.rxBytes >= prevRx && iface.txBytes >= prevTx;
    if (iface.rateValid) {
      const auto rate = [elapsedMs](quint64 delta) {
        return quint64(qMin<long double>(static_cast<long double>(delta) *
                                             1000 / elapsedMs,
                                         std::numeric_limits<quint64>::max()));
      };
      iface.rxBytesPerSec = rate(iface.rxBytes - prevRx);
      iface.txBytesPerSec = rate(iface.txBytes - prevTx);
      m_totalRxBytesPerSec += iface.rxBytesPerSec;
      m_totalTxBytesPerSec += iface.txBytesPerSec;
    }
    nextRx.insert(iface.name, iface.rxBytes);
    nextTx.insert(iface.name, iface.txBytes);
  }
  m_prevRxBytes.swap(nextRx);
  m_prevTxBytes.swap(nextTx);
  m_previousIndices.swap(indices);
}

QVariantMap NetworkMonitor::metrics() const {
  return {{"meta",
           RoControl::sampleMetadata(m_capturedAt, available(), "/proc/net/dev",
                                     updateInterval() * 3LL)}};
}
