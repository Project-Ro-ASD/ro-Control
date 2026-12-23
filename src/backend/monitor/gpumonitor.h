#pragma once

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

#include "system/commandrunner.h"

// Gercek zamanli GPU istatistikleri
class QTextStream;

class GpuMonitor : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList monitoringDevices READ monitoringDevices NOTIFY
                 metricsChanged)
  Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY metricsChanged)
  Q_PROPERTY(QVariantMap hybridGraphics READ hybridGraphicsForView NOTIFY
                 hardwareOverviewChanged)
  Q_PROPERTY(QVariantMap hardwareCompatibility READ hardwareCompatibilityForView
                 NOTIFY hardwareOverviewChanged)
  Q_PROPERTY(bool monitoringActive READ monitoringActive WRITE
                 setMonitoringActive NOTIFY monitoringActiveChanged)
  Q_PROPERTY(QString monitoredGpuId READ monitoredGpuId WRITE setMonitoredGpuId
                 NOTIFY monitoredGpuIdChanged)
  Q_PROPERTY(bool available READ available NOTIFY availableChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(QString gpuName READ gpuName NOTIFY gpuNameChanged)
  Q_PROPERTY(int temperatureC READ temperatureC NOTIFY temperatureCChanged)
  Q_PROPERTY(int hotspotTemperatureC READ hotspotTemperatureC NOTIFY
                 hotspotTemperatureCChanged)
  Q_PROPERTY(int memoryTemperatureC READ memoryTemperatureC NOTIFY
                 memoryTemperatureCChanged)
  Q_PROPERTY(int utilizationPercent READ utilizationPercent NOTIFY
                 utilizationPercentChanged)
  Q_PROPERTY(int memoryUsedMiB READ memoryUsedMiB NOTIFY memoryUsedMiBChanged)
  Q_PROPERTY(
      int memoryTotalMiB READ memoryTotalMiB NOTIFY memoryTotalMiBChanged)
  Q_PROPERTY(int memoryUsagePercent READ memoryUsagePercent NOTIFY
                 memoryUsagePercentChanged)
  Q_PROPERTY(
      int fanSpeedPercent READ fanSpeedPercent NOTIFY fanSpeedPercentChanged)
  Q_PROPERTY(int thermalLimitTemperatureC READ thermalLimitTemperatureC NOTIFY
                 thermalLimitTemperatureCChanged)
  Q_PROPERTY(double powerDrawW READ powerDrawW NOTIFY powerDrawWChanged)
  Q_PROPERTY(double powerLimitW READ powerLimitW NOTIFY powerLimitWChanged)
  Q_PROPERTY(
      int graphicsClockMHz READ graphicsClockMHz NOTIFY graphicsClockMHzChanged)
  Q_PROPERTY(
      int memoryClockMHz READ memoryClockMHz NOTIFY memoryClockMHzChanged)
  Q_PROPERTY(
      QString pcieLinkStatus READ pcieLinkStatus NOTIFY pcieLinkStatusChanged)
  Q_PROPERTY(
      QVariantList gpuProcesses READ gpuProcesses NOTIFY gpuProcessesChanged)
  Q_PROPERTY(
      int gpuProcessCount READ gpuProcessCount NOTIFY gpuProcessesChanged)
  Q_PROPERTY(int gpuCount READ gpuCount NOTIFY gpuDevicesChanged)
  Q_PROPERTY(int selectedGpuIndex READ selectedGpuIndex WRITE
                 setSelectedGpuIndex NOTIFY selectedGpuIndexChanged)
  Q_PROPERTY(QVariantList gpuDevices READ gpuDevices NOTIFY gpuDevicesChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval
                 NOTIFY updateIntervalChanged)

public:
  explicit GpuMonitor(QObject *parent = nullptr,
                      bool processSamplingEnabled = true,
                      bool captureSamplingReceipt = false);

  QVariantMap metrics() const;
  bool available() const;
  bool running() const;
  QString gpuName() const;
  struct ThermalSample {
    QString deviceId;
    QString devicePath;
    QString pciAddress;
    quint64 generation = 0;
    int temperatureC = 0;
    QDeadlineTimer deadline;

    bool isValid() const {
      return !deviceId.isEmpty() && temperatureC > 0 && !deadline.hasExpired();
    }
  };
  ThermalSample thermalSample() const;
  int temperatureC() const;
  int hotspotTemperatureC() const;
  int memoryTemperatureC() const;
  int utilizationPercent() const;
  int memoryUsedMiB() const;
  int memoryTotalMiB() const;
  int memoryUsagePercent() const;
  int fanSpeedPercent() const;
  int thermalLimitTemperatureC() const;
  double powerDrawW() const;
  double powerLimitW() const;
  int graphicsClockMHz() const;
  int memoryClockMHz() const;
  QString pcieLinkStatus() const;
  QVariantList gpuProcesses() const;
  int gpuProcessCount() const;
  int gpuCount() const;
  int selectedGpuIndex() const;
  QVariantList gpuDevices() const;
  QString gpuUuidForIndex(int index) const;
  enum class SelectionResult { Applied, InvalidTarget, SettingsError };
  static QVariantList
  probeGpuDevices(const std::shared_ptr<std::atomic_bool> &cancelRequested);
  SelectionResult selectPresentGpu(int index, const QString &expectedUuid,
                                   const QVariantList &inventory);
  QString statusMessage() const;
  int updateInterval() const;

  Q_INVOKABLE void refresh();
  // UI-triggered refreshes must not run nvidia-smi on the QML thread.
  Q_INVOKABLE void requestRefresh();
  // The process list follows every fourth sample while process sampling is
  // enabled, and this sample if it is asked for.
  void refreshAsync(bool withProcesses = false);
  // Whether the card was asked less than this long ago, successfully or not.
  bool sampledWithin(int ms, bool withProcesses = false) const;
  Q_INVOKABLE void start();
  Q_INVOKABLE void stop();
  QVariantList monitoringDevices() const { return m_monitoringDevices; }
  Q_INVOKABLE QVariantMap monitoringMetrics(const QString &gpuId) const;
  QVariantMap hybridGraphics() const;
  QVariantMap hardwareCompatibility() const;
  QVariantMap hybridGraphicsForView();
  QVariantMap hardwareCompatibilityForView();
  bool monitoringActive() const { return m_monitoringActive; }
  Q_INVOKABLE void setMonitoringActive(bool active);
  QString monitoredGpuId() const { return m_monitoredGpuId; }
  Q_INVOKABLE void setMonitoredGpuId(const QString &gpuId);
  Q_INVOKABLE void handleSystemResume();
  Q_INVOKABLE bool killProcess(int pid);
  Q_INVOKABLE bool verifyGpuProcess(int pid, qint64 startTicks,
                                    const QString &gpuId) const;
  Q_INVOKABLE bool killGpuProcessVerified(int pid, qint64 startTicks,
                                          const QString &gpuId);
  void setProcessSamplingEnabled(bool enabled);
  // Leaves a sleeping NVIDIA card alone. Asking nvidia-smi would wake it up.
  void setLetsGpuSleep(bool enabled) { m_letsGpuSleep = enabled; }
  bool gpuAsleep() const { return m_gpuAsleep; }
  void setDiagnosticsInventoryEnabled(bool enabled) {
    m_diagnosticsInventoryEnabled = enabled;
  }
  QVariantMap samplingDiagnostics() const;
  // Monotonic (CLOCK_MONOTONIC, ms) record of the last sampling events: timer
  // ticks, deferred ticks, worker start/end, publication and discarded samples.
  QVariantList samplingTimeline() const;
  void writeSamplingReceipt(QTextStream &out) const;
  void recordThermalHandling();
  bool inventoryObserved() const {
    return m_drmCapturedAt > 0 && !m_drmDeadline.hasExpired();
  }
  Q_INVOKABLE void setSelectedGpuIndex(int index);
  void setUpdateInterval(int intervalMs);

signals:
  void metricsChanged();
  void hardwareOverviewChanged();
  void availableChanged();
  void runningChanged();
  void gpuNameChanged();
  void temperatureCChanged();
  void thermalSampleChanged();
  void temperatureSampled(int temperatureC);
  void hotspotTemperatureCChanged();
  void memoryTemperatureCChanged();
  void utilizationPercentChanged();
  void memoryUsedMiBChanged();
  void memoryTotalMiBChanged();
  void memoryUsagePercentChanged();
  void fanSpeedPercentChanged();
  void thermalLimitTemperatureCChanged();
  void powerDrawWChanged();
  void powerLimitWChanged();
  void graphicsClockMHzChanged();
  void memoryClockMHzChanged();
  void pcieLinkStatusChanged();
  // The sample is in, and so is the process list if it was due.
  void refreshCompleted();
  void gpuProcessesChanged();
  void gpuDevicesChanged();
  void selectedGpuIndexChanged();
  void statusMessageChanged();
  void updateIntervalChanged();
  void monitoringActiveChanged();
  void monitoredGpuIdChanged();

private:
  struct Sample;
  enum class TimingEvent : quint8 {
    Tick,
    Deferred,
    Submit,
    WorkerStart,
    WorkerEnd,
    Publish,
    Discard,
  };
  struct TimingRecord {
    qint64 monotonicMs = 0;
    quint64 generation = 0;
    TimingEvent kind = TimingEvent::Tick;
    qint64 value = -1;
  };
  void recordTiming(TimingEvent kind, qint64 monotonicMs, quint64 generation,
                    qint64 value = -1);
  // Invalidates samples of the previous selection or resume epoch. Returns true
  // when a query of that epoch was still running.
  bool advanceGeneration();
  static Sample fetchSample(int index, const QString &uuid,
                            const QString &drmDevice, QDeadlineTimer deadline,
                            bool collectInventory, bool probeNvidia,
                            bool letsGpuSleep);
  void publishSample(const Sample &sample, qint64 submittedMs);
  void processRefreshResult(const Sample &sample);
  void clearMetrics();
  void setAvailable(bool value);
  void setStatusMessage(const QString &value);
  static QVariantList probeGpuProcesses(const QString &uuid);
  void queryGpuProcesses();
  bool saveSelection(int index, const QString &uuid);

  QVariantMap m_metrics;
  qint64 m_metricsCapturedAt = 0;
  QDeadlineTimer m_metricsDeadline;
  QTimer m_timer;
  QTimer m_thermalExpiry;
  ThermalSample m_thermalSample;
  bool m_available = false;
  QString m_gpuName;
  QString m_statusMessage;
  int m_temperatureC = 0;
  int m_hotspotTemperatureC = 0;
  int m_memoryTemperatureC = 0;
  int m_utilizationPercent = 0;
  int m_memoryUsedMiB = 0;
  int m_memoryTotalMiB = 0;
  int m_memoryUsagePercent = 0;
  int m_fanSpeedPercent = 0;
  int m_thermalLimitC = 0;
  double m_powerDrawW = 0.0;
  double m_powerLimitW = 0.0;
  int m_graphicsClockMHz = 0;
  int m_memoryClockMHz = 0;
  QString m_pcieLinkStatus;
  QVariantList m_gpuProcesses;
  QVariantList m_gpuDevices;
  int m_selectedGpuIndex = 0;
  QString m_selectedGpuUuid;
  QString m_drmDevice;
  bool m_invalidSelectionFile = false;
  quint64 m_generation = 0;
  QVariantList m_monitoringDevices;
  QHash<QString, QVariantMap> m_monitoringSamples;
  QVariantMap hardwareOverviewForView();
  QVariantMap m_hardwareOverview;
  QVariantList m_overviewDevices;
  QDeadlineTimer m_overviewDeadline;
  quint64 m_overviewDriverGeneration = 0;
  quint64 m_overviewHardwareGeneration = 0;
  quint64 m_overviewRevision = 0;
  bool m_overviewPending = false;
  mutable QVariantMap m_compatibilityReport;
  mutable QVariantList m_compatibilityDevices;
  mutable QDeadlineTimer m_compatibilityDeadline;
  mutable quint64 m_compatibilityDriverGeneration = 0;
  mutable quint64 m_compatibilityHardwareGeneration = 0;
  qint64 m_inventoryCapturedAt = 0;
  QDeadlineTimer m_inventoryDeadline;
  qint64 m_drmCapturedAt = 0;
  qint64 m_drmMonotonicMs = 0;
  qint64 m_lastWallClockMs = 0;
  QDeadlineTimer m_drmDeadline;
  QDeadlineTimer m_nvidiaRetry;
  int m_nvidiaFailureCount = 0;
  quint64 m_inventoryGeneration = 0;
  bool m_monitoringActive = true;
  QString m_monitoredGpuId;
  bool m_letsGpuSleep = false;
  bool m_gpuAsleep = false;
  bool m_processSamplingEnabled;
  quint64 m_processSamplingGeneration = 0;
  bool m_processQueryInFlight = false;
  bool m_processListRequested = false;
  qint64 m_lastProcessListMonotonicMs = -1;
  quint64 m_refreshTickCount = 0;
  // A query of the current generation is running. Queries of older
  // generations may still finish, but their results are discarded.
  bool m_asyncRefreshInFlight = false;
  // A tick arrived while the current query was running; start the next query as
  // soon as it finishes instead of waiting for the following tick.
  bool m_refreshQueued = false;
  quint64 m_deferredTicks = 0;
  quint64 m_discardedSamples = 0;
  QList<TimingRecord> m_timeline;
  struct SampleReceipt {
    quint64 generation;
    qint64 submittedMs;
    qint64 workerStartedMs;
    qint64 capturedMs;
    qint64 deliveryMs;
    qint64 publishedMs;
    qint64 thermalHandledMs;
    qint64 timerDelayMs;
    qint64 queryMs;
    quint64 deferredTicks;
    quint64 discardedSamples;
    bool valid;
    bool stale;
  };
  QList<SampleReceipt> m_samplingReceipt;
  qsizetype m_receiptLimit = 0;
  qint64 m_thermalHandledMs = -1;
  quint64 m_receiptOverflow = 0;
  bool m_diagnosticsInventoryEnabled = false;
  QElapsedTimer m_samplingClock;
  qint64 m_queryDurationMs = -1;
  qint64 m_lastSampleMonotonicMs = -1;
  qint64 m_sampleIntervalMs = -1;
  qint64 m_eventLoopDelayMs = -1;
  qint64 m_nextTimerTickMs = 0;
  qint64 m_lastValidSampleUtcMs = 0;
  qint64 m_samplingCapturedAt = 0;
  quint64 m_staleSamples = 0;
  quint64 m_providerErrors = 0;
  quint64 m_samplingGeneration = 0;
};
