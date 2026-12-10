#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class DiskMonitor : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY diskStatsChanged)
  Q_PROPERTY(
      QVariantList blockDevices READ blockDevices NOTIFY diskStatsChanged)

  Q_PROPERTY(bool available READ available NOTIFY availableChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(QVariantList diskStats READ diskStats NOTIFY diskStatsChanged)
  Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval
                 NOTIFY updateIntervalChanged)
  Q_PROPERTY(int diskCount READ diskCount NOTIFY diskStatsChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

public:
  struct DiskStats {
    QString device;
    QString mountPoint;
    QString fsType;
    QString blockDevice;
    QString parentDevice;
    QString encryption;
    bool capacityAvailable = false;
    bool ioAvailable = false;
    bool readOnlyMount = false;
    quint64 totalBytes = 0;
    quint64 freeBytes = 0;
    quint64 availableBytes = 0;
    quint64 usedBytes = 0;
    double usagePercent = 0.0;
    quint64 readBytes = 0;  // since boot, from /proc/diskstats
    quint64 writeBytes = 0; // since boot, from /proc/diskstats
    quint64 readBytesPerSec = 0;
    quint64 writeBytesPerSec = 0;
  };

  explicit DiskMonitor(QObject *parent = nullptr,
                       bool asyncInitialRead = false);
  ~DiskMonitor() override = default;

  QVariantMap metrics() const;
  QVariantList blockDevices() const { return m_blockDevices; }
  bool available() const;
  bool running() const;
  int diskCount() const;
  QVariantList diskStats() const;
  int updateInterval() const;
  QString statusMessage() const;

  Q_INVOKABLE void start();
  Q_INVOKABLE void stop();
  Q_INVOKABLE void refresh();
  void setUpdateInterval(int intervalMs);
  Q_INVOKABLE void requestRefresh();

signals:
  void availableChanged();
  void runningChanged();
  void diskStatsChanged();
  void updateIntervalChanged();
  void statusMessageChanged();

private:
  void setAvailable(bool value);
  void setStatusMessage(const QString &value);

  static QString mountsPath();
  static QString diskstatsPath();

  QTimer m_timer;
  bool m_available = false;
  QString m_statusMessage;
  QList<DiskStats> m_disks;
  QVariantList m_cachedDiskStats;

  // Previous I/O counters (per base device name) for rate computation.
  struct IoCounters {
    QString deviceNumber;
    QString generation;
    quint64 read = 0;
    quint64 written = 0;
    quint64 reads = 0;
    quint64 writes = 0;
    quint64 readMs = 0;
    quint64 writeMs = 0;
    quint64 busyMs = 0;

    bool follows(const IoCounters &old) const {
      return deviceNumber == old.deviceNumber && generation == old.generation &&
             read >= old.read && written >= old.written && reads >= old.reads &&
             writes >= old.writes && readMs >= old.readMs &&
             writeMs >= old.writeMs && busyMs >= old.busyMs;
    }
  };
  struct Snapshot;
  static Snapshot collect(const QHash<QString, IoCounters> &previousIo,
                          QElapsedTimer previousTime);
  void publish(Snapshot snapshot);
  QHash<QString, IoCounters> m_previousIo;
  bool m_refreshInFlight = false;
  quint64 m_generation = 0;
  QVariantList m_blockDevices;
  qint64 m_capturedAt = 0;
  QElapsedTimer m_sampleTimer;
};