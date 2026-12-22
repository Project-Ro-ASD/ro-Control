#pragma once

#include <QDeadlineTimer>
#include <memory>
#include <optional>

#include <QJsonObject>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class NvmlGpu;

namespace RoControl {
class ControlClient;
struct ControlResult;
} // namespace RoControl

struct FanCurvePoint {
  int temperatureC = 0;
  int fanSpeedPercent = 0;

  bool operator==(const FanCurvePoint &other) const {
    return temperatureC == other.temperatureC &&
           fanSpeedPercent == other.fanSpeedPercent;
  }
};

class FanController : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool supported READ supported NOTIFY supportedChanged)
  Q_PROPERTY(bool controlSupported READ controlSupported NOTIFY
                 controlSupportedChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(int fanCount READ fanCount NOTIFY fanCountChanged)
  Q_PROPERTY(int currentFanSpeedPercent READ currentFanSpeedPercent NOTIFY
                 currentFanSpeedPercentChanged)
  Q_PROPERTY(int currentRpm READ currentRpm NOTIFY currentRpmChanged)
  Q_PROPERTY(int targetFanSpeedPercent READ targetFanSpeedPercent NOTIFY
                 targetFanSpeedPercentChanged)
  Q_PROPERTY(int manualFanSpeedPercent READ manualFanSpeedPercent WRITE
                 setManualFanSpeedPercent NOTIFY manualFanSpeedPercentChanged)
  Q_PROPERTY(
      QString fanMode READ fanMode WRITE setFanMode NOTIFY fanModeChanged)
  Q_PROPERTY(QStringList availableModes READ availableModes CONSTANT)
  Q_PROPERTY(bool safetyOverrideActive READ safetyOverrideActive NOTIFY
                 safetyOverrideActiveChanged)
  Q_PROPERTY(int thermalThresholdC READ thermalThresholdC NOTIFY
                 thermalThresholdCChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
  Q_PROPERTY(QString hardwareType READ hardwareType NOTIFY hardwareTypeChanged)
  Q_PROPERTY(
      QString capabilityString READ capabilityString NOTIFY capabilityChanged)
  Q_PROPERTY(QVariantList customCurvePoints READ customCurvePointsVariant NOTIFY
                 customCurvePointsChanged)
  Q_PROPERTY(
      int gpuTemperatureC READ gpuTemperatureC NOTIFY gpuTemperatureCChanged)
  Q_PROPERTY(
      int cpuTemperatureC READ cpuTemperatureC NOTIFY cpuTemperatureCChanged)
  Q_PROPERTY(QVariantList systemFans READ systemFans NOTIFY systemFansChanged)
  Q_PROPERTY(int systemFanCount READ systemFanCount NOTIFY systemFansChanged)
  Q_PROPERTY(int minFanSpeedPercent READ minFanSpeedPercent NOTIFY
                 minFanSpeedPercentChanged)
  Q_PROPERTY(
      bool batteryProfileSyncEnabled READ batteryProfileSyncEnabled WRITE
          setBatteryProfileSyncEnabled NOTIFY batteryProfileSyncEnabledChanged)
  Q_PROPERTY(bool smoothingEnabled READ smoothingEnabled WRITE
                 setSmoothingEnabled NOTIFY smoothingEnabledChanged)
  Q_PROPERTY(bool hardwareSetupComplete READ hardwareSetupComplete NOTIFY
                 hardwareSetupCompleteChanged)
  Q_PROPERTY(int rampUpRatePercent READ rampUpRatePercent WRITE
                 setRampUpRatePercent NOTIFY rampRateChanged)
  Q_PROPERTY(int rampDownRatePercent READ rampDownRatePercent WRITE
                 setRampDownRatePercent NOTIFY rampRateChanged)
  Q_PROPERTY(int hysteresisTempC READ hysteresisTempC WRITE setHysteresisTempC
                 NOTIFY hysteresisTempCChanged)
  Q_PROPERTY(bool serviceAvailable READ serviceAvailable NOTIFY
                 serviceAvailableChanged)
  Q_PROPERTY(
      bool requestInFlight READ requestInFlight NOTIFY requestInFlightChanged)
  Q_PROPERTY(QString lastOperationCode READ lastOperationCode NOTIFY
                 lastOperationCodeChanged)
  Q_PROPERTY(QString appliedMode READ appliedMode NOTIFY appliedModeChanged)
  Q_PROPERTY(
      bool sampleAvailable READ sampleAvailable NOTIFY sampleAvailableChanged)
  Q_PROPERTY(QString primaryDeviceId READ primaryDeviceId NOTIFY
                 primaryDeviceIdChanged)

public:
  enum class FanMode {
    Auto,        // VBIOS / Driver default
    Silent,      // Acoustic priority curve
    Balanced,    // Optimized balanced curve
    Performance, // Aggressive cooling curve
    Manual,      // User-defined fixed percentage
    Custom       // User-defined custom curve points
  };
  Q_ENUM(FanMode)

  enum class ControlCapability {
    Unsupported,
    TelemetryOnly,
    Controllable,
    PermissionDenied,
    Unavailable,
    InitializationFailed
  };
  Q_ENUM(ControlCapability)

  explicit FanController(QObject *parent = nullptr,
                         RoControl::ControlClient *client = nullptr);
  // For a report: applies no profile and never writes to the hardware.
  struct ReadOnly {};
  explicit FanController(ReadOnly);
  ~FanController() override;

  bool supported() const;
  bool controlSupported() const;
  // The protection of this fan needs a new temperature several times a second:
  // ro-Control can command it, or may have left it in manual mode.
  bool needsFrequentTemperatures() const {
    return m_controlSupported || m_manualWriteAttempted;
  }
  // What the NVIDIA driver answers right now, for a card whose fans it lets
  // ro-Control set. This takes far less than running nvidia-smi.
  std::optional<int> driverTemperatureC() const;
  ControlCapability capability() const;
  QString capabilityString() const;
  QString hardwareType() const;
  bool running() const;
  int fanCount() const;
  int currentFanSpeedPercent() const;
  int currentRpm() const;
  int targetFanSpeedPercent() const;
  int manualFanSpeedPercent() const;
  QString fanMode() const;
  FanMode modeEnum() const;
  QStringList availableModes() const;
  bool safetyOverrideActive() const;
  int thermalThresholdC() const;
  QString statusMessage() const;
  QVariantList customCurvePointsVariant() const;
  QVector<FanCurvePoint> customCurvePoints() const;
  int gpuTemperatureC() const;
  bool gpuTemperatureValid() const;
  bool matchesGpuTemperatureSource(const QString &deviceId,
                                   const QString &devicePath,
                                   const QString &pciAddress) const;
  int cpuTemperatureC() const;
  QVariantList systemFans() const;
  int systemFanCount() const;
  // The lowest speed that the card lets anyone set; often 30% on NVIDIA.
  int minFanSpeedPercent() const { return m_minFanSpeedPercent; }
  bool batteryProfileSyncEnabled() const;
  void setBatteryProfileSyncEnabled(bool enabled);
  bool smoothingEnabled() const;
  bool hardwareSetupComplete() const;
  int rampUpRatePercent() const;
  int rampDownRatePercent() const;
  int hysteresisTempC() const;
  bool serviceAvailable() const;
  bool requestInFlight() const;
  QString lastOperationCode() const;
  QString appliedMode() const;
  int appliedSpeedPercent() const;
  bool sampleAvailable() const;
  QString primaryDeviceId() const;
  bool isClientProxy() const;
  bool lastWriteSucceeded() const;

  void attachControlClient(RoControl::ControlClient *client);
  bool isValidDeviceTarget(const QString &deviceId) const;
  bool isPrimaryControlTarget(const QString &deviceId) const;
  QString resolveDeviceId(const QString &deviceId) const;
  QJsonObject toStateJson() const;
  QJsonObject toCapabilitiesJson() const;
  void setExternalThermalOverride(bool active,
                                  const QString &reason = QString());
  bool setCustomCurvePoints(const QVector<FanCurvePoint> &points);
  void setThermalThresholdC(int tempC);
  bool applyRequestedPolicy(const QString &mode,
                            std::optional<int> manualSpeed = std::nullopt);

  static QString modeToString(FanMode mode);
  static FanMode stringToMode(const QString &modeStr);
  static QString capabilityToString(ControlCapability cap);
  static bool isValidCurvePresetName(const QString &presetName);

  static int calculateCurveFanSpeed(const QVector<FanCurvePoint> &curve,
                                    int temperatureC);
  static QVector<FanCurvePoint> defaultSilentCurve();
  static QVector<FanCurvePoint> defaultBalancedCurve();
  static QVector<FanCurvePoint> defaultPerformanceCurve();
  static QVector<FanCurvePoint> defaultCustomCurve();

  Q_INVOKABLE void refresh();
  // Re-probes the real hardware topology without changing fan control state.
  // The result lets callers distinguish a completed scan from detected
  // channels.
  Q_INVOKABLE QVariantMap runHardwareSetup();
  Q_INVOKABLE void start();
  Q_INVOKABLE void stop();
  Q_INVOKABLE void setFanMode(const QString &mode);
  Q_INVOKABLE void setManualFanSpeedPercent(int percent);
  Q_INVOKABLE bool setCustomCurvePoint(int index, int tempC, int speedPercent);
  Q_INVOKABLE void resetCustomCurve();
  Q_INVOKABLE bool applyCurvePreset(const QString &presetName);
  Q_INVOKABLE QString cycleFanMode();
  Q_INVOKABLE void resetToAuto();
  void updateTemperature(int tempC,
                         QDeadlineTimer deadline = QDeadlineTimer::Forever,
                         int deviceLimitC = 0,
                         std::optional<bool> criticalOverride = std::nullopt);
  Q_INVOKABLE void updateCpuTemperature(int tempC);
  Q_INVOKABLE void syncPowerSource(bool onBattery);
  Q_INVOKABLE void setSmoothingEnabled(bool enabled);
  Q_INVOKABLE void setRampUpRatePercent(int percent);
  Q_INVOKABLE void setRampDownRatePercent(int percent);
  Q_INVOKABLE void setHysteresisTempC(int degrees);
  void setSmoothingSettings(bool enabled, int rampUp, int rampDown,
                            int hysteresis);
  void setDeferredSettingsPersistence(bool defer);
  bool lastPersistenceSucceeded() const { return m_lastPersistenceOk; }
  QMap<QString, QVariantMap> capturePolicySnapshot() const;
  // Hands fans that an ended service left at a fixed speed back to the
  // hardware. Without such fans nothing is asked of it.
  static void restoreFansOfEndedService();

  // Profile JSON export / import API
  Q_INVOKABLE bool exportProfile(const QString &profileName,
                                 const QString &filePath = QString());
  Q_INVOKABLE bool importProfile(const QString &filePath);
  Q_INVOKABLE QStringList listSavedProfiles() const;

  // Per-fan management API for dedicated popup settings
  Q_INVOKABLE QVariantMap getFanConfig(const QString &fanId);
  Q_INVOKABLE bool setFanModeForFan(const QString &fanId, const QString &mode);
  Q_INVOKABLE bool setManualSpeedForFan(const QString &fanId, int percent);
  // Every point is a map with "temp" and "speed".
  Q_INVOKABLE bool setCustomCurveForFan(const QString &fanId,
                                        const QVariantList &points);
  Q_INVOKABLE bool applyCurvePresetForFan(const QString &fanId,
                                          const QString &presetName);
  Q_INVOKABLE bool resetCustomCurveForFan(const QString &fanId);
  Q_INVOKABLE bool setThermalThresholdForFan(const QString &fanId, int tempC);
  Q_INVOKABLE bool resetFanToAuto(const QString &fanId);
  Q_INVOKABLE bool setFanDisplayName(const QString &fanId,
                                     const QString &displayName);
  // Runs the fan at this speed until restoreFanControlForFan() is called, which
  // brings back the profile that was active before.
  Q_INVOKABLE bool testFanSpeedForFan(const QString &fanId, int percent = 100);
  Q_INVOKABLE bool restoreFanControlForFan(const QString &fanId);

signals:
  void supportedChanged();
  void controlSupportedChanged();
  void capabilityChanged();
  void hardwareTypeChanged();
  void runningChanged();
  void fanCountChanged();
  void currentFanSpeedPercentChanged();
  void currentRpmChanged();
  void targetFanSpeedPercentChanged();
  void manualFanSpeedPercentChanged();
  void fanModeChanged();
  void safetyOverrideActiveChanged();
  void thermalThresholdCChanged();
  void statusMessageChanged();
  void customCurvePointsChanged();
  void gpuTemperatureCChanged();
  void cpuTemperatureCChanged();
  void fanSpeedApplied(int targetPercent, bool success);
  void systemFansChanged();
  void minFanSpeedPercentChanged();
  void batteryProfileSyncEnabledChanged();
  void smoothingEnabledChanged();
  void hardwareSetupCompleteChanged();
  void rampRateChanged();
  void hysteresisTempCChanged();
  void profileExported(const QString &profileName, bool success);
  void profileImported(const QString &profileName, bool success);
  void serviceAvailableChanged();
  void requestInFlightChanged();
  void lastOperationCodeChanged();
  void appliedModeChanged();
  void sampleAvailableChanged();
  void primaryDeviceIdChanged();

private:
  // Takes over the fans of an ended service without loading its profile.
  struct FansOfEndedService {};
  explicit FanController(FansOfEndedService);

  void loadSettings();
  bool saveSettings();
  void detectHardwareCapabilities(bool force = false);
  void evaluateAndApplyFanSpeed(bool force = false);
  bool executeSetFanSpeed(int percent, bool isAutoMode);
  void readCurrentFanTelemetry();
  void readNvidiaFanTelemetry();
  void setCurrentFanSpeedPercent(int percent);
  void setCurrentRpm(int rpm);
  void setMinFanSpeedPercent(int percent);
  void setManualWriteAttempted(bool attempted);
  void updateSystemFansTelemetry();
  void setSupported(bool value);
  void setControlSupported(bool value);
  void setCapability(ControlCapability cap);
  void setHardwareType(const QString &hwType);
  void setStatusMessage(const QString &msg);
  void applyRemoteState(const QJsonObject &state);
  void applyRemoteResult(const RoControl::ControlResult &result);
  void setSystemFansOfService(QVariantList fans);
  void setRequestInFlight(bool inFlight);
  void setLastOperationCode(const QString &code);
  void setAppliedMode(const QString &mode);
  void setSampleAvailable(bool available);
  void setPrimaryDeviceId(const QString &deviceId);
  QString automaticModeName() const;
  bool readBackHardwareState(QString *appliedModeOut,
                             int *appliedSpeedOut) const;

  QTimer m_timer;
  RoControl::ControlClient *m_controlClient = nullptr;
  bool m_serviceAvailable = true;
  bool m_deferSettingsPersistence = false;
  bool m_lastPersistenceOk = true;
  bool m_requestInFlight = false;
  QString m_lastOperationCode = QStringLiteral("ok");
  QString m_appliedMode = QStringLiteral("auto");
  int m_appliedSpeedPercent = 0;
  bool m_sampleAvailable = false;
  bool m_externalThermalOverride = false;
  bool m_lastWriteSucceeded = true;
  QString m_primaryDeviceId = QStringLiteral("gpu_0");
  bool m_capabilitiesDetected = false;
  bool m_supported = false;
  bool m_controlSupported = false;
  ControlCapability m_capability = ControlCapability::Unsupported;
  QString m_hardwareType = QStringLiteral("None");
  int m_fanCount = 1;
  int m_currentFanSpeedPercent = 0;
  int m_currentRpm = 0;
  int m_targetFanSpeedPercent = 0;
  int m_manualFanSpeedPercent = 50;
  FanMode m_mode = FanMode::Auto;
  bool m_safetyOverrideActive = false;
  int m_thermalThresholdC = 85;
  int m_thermalRecoveryMarginC = 5;
  int m_hysteresisTempC = 2;
  int m_lastEvaluatedTempC = -1;
  bool m_smoothingEnabled = false;
  int m_rampUpRatePercent = 20;
  int m_rampDownRatePercent = 5;
  QString m_statusMessage;
  QVector<FanCurvePoint> m_customCurve;
  int m_gpuTemperatureC = 0;
  QDeadlineTimer m_gpuTemperatureDeadline;
  int m_deviceThermalLimitC = 0;
  QString m_controlGpuUuid;
  bool m_manualWriteAttempted = false;
  bool m_readOnly = false;
  int m_cpuTemperatureC = 0;
  int m_lastAppliedPercent = -1;
  bool m_lastAppliedModeWasAuto = true;
  std::unique_ptr<NvmlGpu> m_nvidiaGpu;
  bool m_nvidiaAnswered = true;
  QDeadlineTimer m_nvidiaRetry;
  int m_minFanSpeedPercent = 0;
  // Where the kernel reports the fan of a card that is not run by NVML.
  QString m_gpuHwmonPath;
  QString m_verifiedHwmonPwmPath;
  QString m_verifiedHwmonPwmEnablePath;
  struct PolicyBeforeTest {
    QString mode;
    int manualSpeedPercent = 0;
  };
  std::optional<PolicyBeforeTest> m_policyBeforeTest;
  // The names that this user gave to the fans of the service.
  QVariantMap m_ownFanNames;

  struct SystemFanProfile {
    QString id;
    QString name;
    QString type;
    FanMode mode = FanMode::Auto;
    int manualSpeedPercent = 50;
    int thermalThresholdC = 85;
    QVector<FanCurvePoint> customCurve;
  };

  SystemFanProfile m_cpuProfile;
  SystemFanProfile m_sysProfile;
  QString m_gpuDisplayName;
  QVariantList m_systemFans;
  bool m_batteryProfileSyncEnabled = false;
  bool m_hardwareSetupComplete = false;
  QString m_preBatteryFanMode;
};
