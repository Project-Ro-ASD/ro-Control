#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include "nvidia/nvml.h"

namespace RoControl {
class ControlClient;
struct ControlResult;
} // namespace RoControl

class PowerController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString verifiedControlTarget READ verifiedControlTarget NOTIFY
                 verifiedControlTargetChanged)
  Q_PROPERTY(bool supported READ supported NOTIFY supportedChanged)
  Q_PROPERTY(bool controlSupported READ controlSupported NOTIFY
                 controlSupportedChanged)
  Q_PROPERTY(double currentPowerDrawW READ currentPowerDrawW NOTIFY
                 currentPowerDrawWChanged)
  Q_PROPERTY(double powerLimitW READ powerLimitW NOTIFY powerLimitWChanged)
  Q_PROPERTY(double minPowerLimitW READ minPowerLimitW NOTIFY
                 powerLimitConstraintsChanged)
  Q_PROPERTY(double maxPowerLimitW READ maxPowerLimitW NOTIFY
                 powerLimitConstraintsChanged)
  Q_PROPERTY(double defaultPowerLimitW READ defaultPowerLimitW NOTIFY
                 powerLimitConstraintsChanged)
  Q_PROPERTY(bool persistenceModeEnabled READ persistenceModeEnabled NOTIFY
                 persistenceModeChanged)
  Q_PROPERTY(QString powerPreset READ powerPreset WRITE applyPowerPreset NOTIFY
                 powerPresetChanged)
  Q_PROPERTY(QString systemPowerProfile READ systemPowerProfile NOTIFY
                 systemPowerProfileChanged)
  Q_PROPERTY(bool systemPowerProfileSupported READ systemPowerProfileSupported
                 NOTIFY systemPowerProfileSupportedChanged)
  Q_PROPERTY(QString activePreset READ activePreset NOTIFY activePresetChanged)
  Q_PROPERTY(QStringList selectableSystemPresets READ selectableSystemPresets
                 NOTIFY selectableSystemPresetsChanged)
  Q_PROPERTY(QStringList availablePresets READ availablePresets CONSTANT)
  Q_PROPERTY(
      int coreClockOffsetMHz READ coreClockOffsetMHz NOTIFY clockOffsetsChanged)
  Q_PROPERTY(int memoryClockOffsetMHz READ memoryClockOffsetMHz NOTIFY
                 clockOffsetsChanged)
  Q_PROPERTY(bool clockOffsetSupported READ clockOffsetSupported NOTIFY
                 clockOffsetSupportedChanged)
  Q_PROPERTY(
      int minCoreOffsetMHz READ minCoreOffsetMHz NOTIFY clockOffsetsChanged)
  Q_PROPERTY(
      int maxCoreOffsetMHz READ maxCoreOffsetMHz NOTIFY clockOffsetsChanged)
  Q_PROPERTY(
      int minMemoryOffsetMHz READ minMemoryOffsetMHz NOTIFY clockOffsetsChanged)
  Q_PROPERTY(
      int maxMemoryOffsetMHz READ maxMemoryOffsetMHz NOTIFY clockOffsetsChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(bool serviceAvailable READ serviceAvailable NOTIFY
                 serviceAvailableChanged)
  Q_PROPERTY(
      bool requestInFlight READ requestInFlight NOTIFY requestInFlightChanged)
  Q_PROPERTY(QString lastOperationCode READ lastOperationCode NOTIFY
                 lastOperationCodeChanged)

public:
  explicit PowerController(QObject *parent = nullptr,
                           RoControl::ControlClient *client = nullptr);
  ~PowerController() override;

  QString verifiedControlTarget() const { return m_verifiedControlTarget; }
  bool supported() const;
  bool controlSupported() const;
  double currentPowerDrawW() const;
  double powerLimitW() const;
  double minPowerLimitW() const;
  double maxPowerLimitW() const;
  double defaultPowerLimitW() const;
  bool persistenceModeEnabled() const;
  QString powerPreset() const;
  QString systemPowerProfile() const;
  bool systemPowerProfileSupported() const;
  QString activePreset() const;
  QStringList selectableSystemPresets() const {
    return m_selectableSystemPresets;
  }
  QStringList availablePresets() const;
  int coreClockOffsetMHz() const;
  int memoryClockOffsetMHz() const;
  bool clockOffsetSupported() const;
  int minCoreOffsetMHz() const { return m_coreOffsetRange.min; }
  int maxCoreOffsetMHz() const { return m_coreOffsetRange.max; }
  int minMemoryOffsetMHz() const { return m_memoryOffsetRange.min; }
  int maxMemoryOffsetMHz() const { return m_memoryOffsetRange.max; }
  // Why the card refuses these offsets; empty when it accepts them.
  QString clockOffsetRefusal(int coreOffsetMHz, int memoryOffsetMHz) const;
  // Only a change that someone asked for may wake a sleeping card.
  void readClockOffsets(bool wakeCard = false);
  QString statusMessage() const;
  bool serviceAvailable() const;
  bool requestInFlight() const;
  QString lastOperationCode() const;
  QString primaryDeviceId() const;
  bool isClientProxy() const;
  bool isValidDeviceTarget(const QString &deviceId) const;
  void attachControlClient(RoControl::ControlClient *client);
  QJsonObject toStateJson() const;
  void applyPowerPresetAsync(const QString &preset,
                             std::function<void(bool)> finished);
  void invalidateSystemProfile(bool sleeping);
  void setDeferredSettingsPersistence(bool defer);
  bool lastPersistenceSucceeded() const { return m_lastPersistenceOk; }
  QMap<QString, QVariantMap> capturePolicySnapshot() const;

  // Without the timer, the power values are only read by refreshMetrics(). It
  // returns false when they are recent enough or there are none. Otherwise
  // metricsRefreshed() follows.
  void setMetricsTimerEnabled(bool enabled) { m_metricsTimerEnabled = enabled; }
  bool refreshMetrics(int maxAgeMs);

  Q_INVOKABLE void refresh();
  Q_INVOKABLE bool setPowerLimit(double watts);
  Q_INVOKABLE bool setPersistenceMode(bool enabled);
  Q_INVOKABLE bool applyPowerPreset(const QString &preset);
  Q_INVOKABLE bool resetToDefault();
  Q_INVOKABLE void updatePowerDraw(double watts);
  Q_INVOKABLE bool setClockOffsets(int coreOffsetMHz, int memoryOffsetMHz);
  Q_INVOKABLE bool resetClockOffsets();

signals:
  void supportedChanged();
  void controlSupportedChanged();
  void verifiedControlTargetChanged();
  void currentPowerDrawWChanged();
  void powerLimitWChanged();
  void powerLimitConstraintsChanged();
  void persistenceModeChanged();
  void powerPresetChanged();
  void systemPowerProfileChanged();
  void selectableSystemPresetsChanged();
  void systemPowerProfileSupportedChanged();
  void activePresetChanged();
  void clockOffsetsChanged();
  void clockOffsetSupportedChanged();
  void metricsRefreshed();
  void statusMessageChanged();
  void powerLimitApplied(double targetWatts, bool success);
  void clockOffsetsApplied(int coreOffsetMHz, int memoryOffsetMHz,
                           bool success);
  void serviceAvailableChanged();
  void requestInFlightChanged();
  void lastOperationCodeChanged();

private:
  void detectCapabilities();
  void queryPowerMetrics();
  void queryPowerMetricsAsync();
  void setClockOffsetSupported(bool supported);
  void updatePowerMetrics(const QString &output);
  void querySystemPowerProfile();
  void updateSystemPowerProfile(const QVariantMap &snapshot);
  bool finishSystemPowerProfile(const QString &preset,
                                const QVariantMap &result);
  void loadSettings();
  bool saveSettings();
  void setStatusMessage(const QString &msg);
  void applyRemoteState(const QJsonObject &state);
  void applyRemoteResult(const RoControl::ControlResult &result);
  void setRequestInFlight(bool inFlight);
  void setLastOperationCode(const QString &code);

  QTimer m_timer;
  RoControl::ControlClient *m_controlClient = nullptr;
  bool m_serviceAvailable = true;
  bool m_deferSettingsPersistence = false;
  bool m_lastPersistenceOk = true;
  bool m_requestInFlight = false;
  QString m_lastOperationCode = QStringLiteral("ok");
  void setVerifiedControlTarget(const QString &target);
  QString m_verifiedControlTarget;
  QString m_primaryDeviceId = QStringLiteral("gpu_0");
  bool m_supported = false;
  bool m_controlSupported = false;
  double m_currentPowerDrawW = 0.0;
  double m_powerLimitW = 0.0;
  double m_minPowerLimitW = 0.0;
  double m_maxPowerLimitW = 0.0;
  double m_defaultPowerLimitW = 0.0;
  bool m_persistenceModeEnabled = false;
  QString m_powerPreset = QStringLiteral("balanced");
  QString m_systemPowerProfile;
  bool m_systemPowerProfileSupported = false;
  QString m_systemPowerBackend;
  QStringList m_selectableSystemPresets;
  int m_coreClockOffsetMHz = 0;
  int m_memoryClockOffsetMHz = 0;
  // Cautious limits until the card has reported its own.
  NvmlGpu::Range m_coreOffsetRange{-500, 500};
  NvmlGpu::Range m_memoryOffsetRange{-1000, 2000};
  bool m_clockOffsetSupported = false;
  QString m_statusMessage;
  quint64 m_refreshTickCount = 0;
  quint64 m_profileRevision = 0;
  quint64 m_profileSampleGeneration = 0;
  qint64 m_profileSampledAtUtcMs = 0;
  bool m_metricsTimerEnabled = true;
  QElapsedTimer m_metricsAge;
  bool m_gpuPowerQueryPending = false;
  quint64 m_gpuPowerRevision = 0;
  bool m_profileQueryPending = false;
  bool m_systemSleeping = false;
  bool m_profileMutationPending = false;
  QVariantMap m_profileOperation;
};
