#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>
#include <array>

// Gercek zamanli CPU istatistikleri
class CpuMonitor : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantMap metrics READ metrics NOTIFY metricsChanged)
  Q_PROPERTY(
      QVariantMap batteryMetrics READ batteryMetrics NOTIFY metricsChanged)
  Q_PROPERTY(double usagePercent READ usagePercent NOTIFY usagePercentChanged)
  Q_PROPERTY(int temperatureC READ temperatureC NOTIFY temperatureCChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(bool available READ available NOTIFY availableChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval
                 NOTIFY updateIntervalChanged)

public:
  explicit CpuMonitor(QObject *parent = nullptr,
                      bool deferAuxiliaryProbes = false);

  QVariantMap metrics() const;
  QVariantMap batteryMetrics() const;
  void setAdvancedSamplingEnabled(bool enabled);
  int remainingInitialSampleMs() const;
  double usagePercent() const;
  int temperatureC() const;
  QString statusMessage() const;
  bool available() const;
  bool running() const;
  int updateInterval() const;

  Q_INVOKABLE void refresh();
  Q_INVOKABLE void start();
  Q_INVOKABLE void stop();
  void setUpdateInterval(int intervalMs);

signals:
  void metricsChanged();
  void usagePercentChanged();
  void temperatureCChanged();
  void statusMessageChanged();
  void availableChanged();
  void runningChanged();
  void updateIntervalChanged();

private:
  void setUsagePercent(double value);
  void setTemperatureC(int value);
  void setStatusMessage(const QString &value);
  void setAvailable(bool value);
  void scheduleExternalTemperatureProbe();

  QTimer m_timer;
  QElapsedTimer m_sampleTimer;
  QElapsedTimer m_externalProbeCooldown;
  int m_externalProbeBackoffMs = 15000;
  bool m_externalTempProbeInFlight = false;
  int m_lastExternalTempC = 0;
  bool m_hasExternalTempSample = false;
  double m_usagePercent = 0.0;
  bool m_temperatureValid = false;
  QString m_limitedSensorPath;
  QVariantMap m_temperatureLimits;
  QElapsedTimer m_limitTimer;
  int m_temperatureC = 0;
  QString m_statusMessage;
  bool m_available = false;
  void scheduleHardwareProbe();
  using CpuTicks = std::array<quint64, 8>;
  QHash<QString, CpuTicks> m_previousTicks;
  QVariantMap m_cpuMetrics;
  QVariantMap m_hardwareMetrics;
  QVariantMap m_batteryMetrics;
  QElapsedTimer m_hardwareTimer;
  QElapsedTimer m_energyTimer;
  qint64 m_cpuCapturedAt = 0;
  qint64 m_hardwareCapturedAt = 0;
  qint64 m_temperatureCapturedAt = 0;
  bool m_hardwareInFlight = false;
  bool m_advancedSamplingEnabled = true;
  bool m_suppressAuxiliaryProbes = false;
};
