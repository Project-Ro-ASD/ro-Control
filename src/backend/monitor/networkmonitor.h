#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <QHash>

class NetworkMonitor : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY networkStatsChanged)
  Q_PROPERTY(
      QVariantList rateHistory READ rateHistory NOTIFY networkStatsChanged)

  Q_PROPERTY(bool available READ available NOTIFY availableChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(int interfaceCount READ interfaceCount NOTIFY networkStatsChanged)
  Q_PROPERTY(quint64 totalRxBytesPerSec READ totalRxBytesPerSec NOTIFY
                 networkStatsChanged)
  Q_PROPERTY(quint64 totalTxBytesPerSec READ totalTxBytesPerSec NOTIFY
                 networkStatsChanged)
  Q_PROPERTY(QVariantList interfaces READ interfaces NOTIFY networkStatsChanged)
  Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval
                 NOTIFY updateIntervalChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
  struct NetworkInterfaceStats {
    QString name;
    QString kind;
    qint64 ifIndex = -1;
    qint64 linkSpeedMbps = -1;
    bool rateValid = false;
    QString linkState = QStringLiteral("unknown");
    QStringList addresses;
    int mtu = 0;
    quint64 rxBytes = 0; // since boot
    quint64 txBytes = 0; // since boot
    quint64 rxBytesPerSec = 0;
    quint64 txBytesPerSec = 0;
    quint64 rxPackets = 0;
    quint64 txPackets = 0;
    quint64 rxErrors = 0;
    quint64 txErrors = 0;
    quint64 rxDropped = 0;
    quint64 txDropped = 0;
  };

  explicit NetworkMonitor(QObject *parent = nullptr);

  QVariantMap metrics() const;
  QVariantList rateHistory() const { return m_rateHistory; }
  bool available() const;
  bool running() const;
  int interfaceCount() const;
  quint64 totalRxBytesPerSec() const;
  quint64 totalTxBytesPerSec() const;
  QVariantList interfaces() const;
  int updateInterval() const;
  QString statusMessage() const;

  Q_INVOKABLE void start();
  Q_INVOKABLE void stop();
  Q_INVOKABLE void refresh();
  void setUpdateInterval(int intervalMs);

signals:
  void availableChanged();
  void runningChanged();
  void networkStatsChanged();
  void updateIntervalChanged();
  void statusMessageChanged();

private:
  void parseNetDev();
  void computeDeltas();
  void readLinkInfo();
  void setAvailable(bool value);
  void setStatusMessage(const QString &value);

  static QString netDevPath();

  QTimer m_timer;
  bool m_available = false;
  QString m_statusMessage;
  QList<NetworkInterfaceStats> m_interfaces;
  QVariantList m_cachedInterfaces;
  QVariantList m_rateHistory;
  qint64 m_capturedAt = 0;
  QHash<QString, qint64> m_previousIndices;
  quint64 m_totalRxBytesPerSec = 0;
  quint64 m_totalTxBytesPerSec = 0;

  struct CachedLinkMeta {
    QString linkState = QStringLiteral("unknown");
    QStringList addresses;
    int mtu = 0;
    QString kind;
    qint64 speedMbps = -1;
  };
  QHash<QString, CachedLinkMeta> m_cachedLinkMeta;
  QStringList m_lastInterfaceNames;
  QElapsedTimer m_linkInfoTimer;

  // Previous samples for rate computation
  QHash<QString, quint64> m_prevRxBytes;
  QHash<QString, quint64> m_prevTxBytes;
  QElapsedTimer m_sampleTimer;
};