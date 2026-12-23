#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusContext>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>

#include "controltypes.h"
#include "polkitauthorizer.h"

class CpuMonitor;
class GpuMonitor;
class RamMonitor;
class DiskMonitor;
class NetworkMonitor;
class FanController;
class PowerController;
class HealthGuard;

namespace RoControl {
class ControlClient;
} // namespace RoControl

class RoControlDBusService;

// Versioned control interface: io.github.ProjectRoASD.rocontrol.Control1
class RoControlControl1Adaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.ProjectRoASD.rocontrol.Control1")

public:
  explicit RoControlControl1Adaptor(RoControlDBusService *service);

public slots:
  QString GetFanCapabilities(const QString &deviceId);
  QString GetFanStatus(const QString &deviceId);
  QString SetFanMode(const QString &deviceId, const QString &mode);
  QString SetFanSpeed(const QString &deviceId, int percent);
  QString SetFanCurve(const QString &deviceId, const QString &curveJson);
  QString ApplyFanCurvePreset(const QString &deviceId,
                              const QString &presetName);
  QString ResetFanCurve(const QString &deviceId);
  QString SetFanSmoothing(const QString &deviceId, bool enabled, int rampUp,
                          int rampDown, int hysteresis);
  QString SetThermalThreshold(const QString &deviceId, int tempC);
  QString ResetFanToAuto(const QString &deviceId);

  QString GetPowerStatus(const QString &deviceId);
  QString SetPowerLimit(const QString &deviceId, double watts);
  QString SetPowerPreset(const QString &deviceId, const QString &preset);
  QString SetPersistenceMode(const QString &deviceId, bool enabled);
  QString SetClockOffsets(const QString &deviceId, int coreMhz, int memMhz);

  QString GetAuditLog(int limit);

signals:
  void FanStateChanged(const QString &deviceId, const QString &stateJson);
  void PowerStateChanged(const QString &deviceId, const QString &stateJson);
  void ThermalAlert(const QString &source, int temperatureC, int thresholdC);
  void ThermalAlertDetailed(const QString &source, int temperatureC,
                            int thresholdC, const QString &severity);
  void AuditEvent(const QString &eventJson);

private:
  RoControlDBusService *m_service = nullptr;
};

// Backward-compatible legacy interface: io.github.ProjectRoASD.rocontrol
class RoControlDBusAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.ProjectRoASD.rocontrol")

public:
  explicit RoControlDBusAdaptor(QObject *parent, CpuMonitor *cpu,
                                GpuMonitor *gpu, RamMonitor *ram,
                                DiskMonitor *disk, NetworkMonitor *network,
                                FanController *fan, PowerController *power,
                                HealthGuard *guard,
                                RoControlDBusService *service = nullptr);

public slots:
  QString GetTelemetry();
  QString GetThermalStatus();
  QString GetGpuHealth();
  QString GetGpuProcesses();
  QString GetGpuDevices();
  bool SelectGpu(int index);
  bool SetFanMode(const QString &mode);
  QString CycleFanMode();
  bool ApplyFanCurvePreset(const QString &presetName);
  QStringList GetFanModes();
  bool SetFanSpeed(int percent);
  bool SetPowerLimit(double watts);
  bool SetPersistenceMode(bool enabled);
  bool SetClockOffsets(int coreMhz, int memMhz);
  bool SetFanSmoothing(bool enabled, int rampUp, int rampDown, int hysteresis);

signals:
  void ThermalAlert(const QString &source, int temperatureC, int thresholdC);
  void TelemetryUpdated();

private:
  CpuMonitor *m_cpu;
  QPointer<GpuMonitor> m_gpu;
  RamMonitor *m_ram;
  DiskMonitor *m_disk;
  NetworkMonitor *m_network;
  FanController *m_fan;
  PowerController *m_power;
  HealthGuard *m_guard;
  RoControlDBusService *m_service = nullptr;
  QElapsedTimer m_onDemandRefreshTimer;
};

class RoControlDBusService : public QObject, protected QDBusContext {
  Q_OBJECT

public:
  explicit RoControlDBusService(QObject *parent, CpuMonitor *cpu,
                                GpuMonitor *gpu, RamMonitor *ram,
                                DiskMonitor *disk, NetworkMonitor *network,
                                FanController *fan, PowerController *power,
                                HealthGuard *guard, bool forceSystemBus = false,
                                bool forceSessionBus = false);
  ~RoControlDBusService() override;

  bool isRegistered() const;
  QString lastError() const;
  QString serviceName() const;
  RoControlControl1Adaptor *control1Adaptor() const;

  // Asks the graphics card for its temperature only as often as needed: every
  // 250 ms for a fan that ro-Control can command, and otherwise only when a
  // client reads it. An NVIDIA card that answers through its driver is asked
  // there for its fans. unused() follows this long after the last client left,
  // or ten times as long after the start if there was none.
  void enableAdaptiveSampling(int unusedAfterMs = 30000);

signals:
  // Neither a client nor a fan needs the service. It has given up its name, so
  // D-Bus starts a new one for the next call.
  void unused();
  void fanStateBroadcast(const QString &deviceId, const QString &stateJson);
  void powerStateBroadcast(const QString &deviceId, const QString &stateJson);
  void auditEventBroadcast(const QString &eventJson);

private slots:
  void onSystemPrepareForSleep(bool goingToSleep);

private:
  friend class RoControlControl1Adaptor;
  friend class RoControlDBusAdaptor;

  // Service-side validated & authorized operations
  RoControl::ControlResult
  handleGetFanCapabilities(const RoControl::DBusCaller &caller,
                           const QString &deviceId);
  RoControl::ControlResult
  handleGetFanStatus(const RoControl::DBusCaller &caller,
                     const QString &deviceId);
  RoControl::ControlResult handleSetFanMode(const RoControl::DBusCaller &caller,
                                            const QString &deviceId,
                                            const QString &mode);
  RoControl::ControlResult
  handleSetFanSpeed(const RoControl::DBusCaller &caller,
                    const QString &deviceId, int percent);
  RoControl::ControlResult
  handleSetFanCurve(const RoControl::DBusCaller &caller,
                    const QString &deviceId, const QString &curveJson);
  RoControl::ControlResult
  handleApplyFanCurvePreset(const RoControl::DBusCaller &caller,
                            const QString &deviceId, const QString &presetName);
  RoControl::ControlResult
  handleResetFanCurve(const RoControl::DBusCaller &caller,
                      const QString &deviceId);
  RoControl::ControlResult
  handleSetFanSmoothing(const RoControl::DBusCaller &caller,
                        const QString &deviceId, bool enabled, int rampUp,
                        int rampDown, int hysteresis);
  RoControl::ControlResult
  handleSetThermalThreshold(const RoControl::DBusCaller &caller,
                            const QString &deviceId, int tempC);
  RoControl::ControlResult
  handleResetFanToAuto(const RoControl::DBusCaller &caller,
                       const QString &deviceId);

  RoControl::ControlResult
  handleGetPowerStatus(const RoControl::DBusCaller &caller,
                       const QString &deviceId);
  RoControl::ControlResult
  handleSetPowerLimit(const RoControl::DBusCaller &caller,
                      const QString &deviceId, double watts);
  void handleSetPowerPreset(const RoControl::DBusCaller &caller,
                            const QDBusMessage &call, const QString &deviceId,
                            const QString &preset, const QString &target,
                            const QString &action);
  RoControl::ControlResult
  handleSetPersistenceMode(const RoControl::DBusCaller &caller,
                           const QString &deviceId, bool enabled);
  RoControl::ControlResult
  handleSetClockOffsets(const RoControl::DBusCaller &caller,
                        const QString &deviceId, int coreMhz, int memMhz);

  RoControl::ControlResult
  handleGetAuditLog(const RoControl::DBusCaller &caller, int limit);

  RoControl::DBusCaller externalCaller() const;
  struct PendingOperation;
  bool isPendingOperationActive(const PendingOperation *op) const;
  void finishPendingOperation(PendingOperation *op, bool authorized,
                              RoControl::ControlResultCode failCode,
                              QString failReason);
  void cancelAllPendingOperations(RoControl::ControlResultCode code,
                                  const QString &reason);
  void updateThermalState();
  void trackClient(const PendingOperation &op);
  void updateSamplingPace();
  // What a read waits for, so that it reports how the card is now.
  enum class Awaited { Nothing, Sample, PowerValues };
  void answerWithFreshValues(PendingOperation *op);
  bool awaitPowerValues(PendingOperation *op);
  void answerWaitingReads(Awaited arrived);
  void startUnusedTimer();
  void leaveIfUnused();
  bool dispatchAsyncOperation(
      const QString &actionId, const QString &auditAction,
      const QString &target, bool allowUserInteraction,
      std::function<void(const RoControl::DBusCaller &, const QDBusMessage &)>
          onAuthorized,
      std::function<void(const RoControl::DBusCaller &, const QDBusMessage &,
                         RoControl::ControlResultCode, const QString &)>
          onRejected,
      RoControl::ControlResult *immediateErrorOut = nullptr);
  enum class PolicyDomain { None, Fan, Power };

  QString dispatchControl1Operation(
      const QString &actionId, const QString &auditAction,
      const QString &target, bool allowUserInteraction,
      std::function<RoControl::ControlResult(const RoControl::DBusCaller &)>
          operation,
      PolicyDomain persistDomain = PolicyDomain::None);
  QString dispatchControl1DataRead(
      RoControl::DataAccessTier tier, const QString &auditAction,
      const QString &target,
      std::function<RoControl::ControlResult(const RoControl::DBusCaller &)>
          operation);
  bool dispatchLegacyRead(RoControl::DataAccessTier tier,
                          const QString &auditAction, const QString &target,
                          std::function<QVariant()> buildReply);
  bool dispatchLegacyBoolMutation(
      const QString &actionId, const QString &auditAction,
      const QString &target,
      std::function<RoControl::ControlResult(const RoControl::DBusCaller &)>
          operation,
      PolicyDomain persistDomain = PolicyDomain::None);
  QString dispatchLegacyCycleFanMode();
  void persistAndFinishMutation(
      const RoControl::DBusCaller &caller, const QDBusMessage &call,
      const QString &auditAction, const QString &target, PolicyDomain domain,
      RoControl::ControlResult res,
      std::function<void(const RoControl::ControlResult &)> sendReply);

  struct GpuSelection;
  bool handleSelectGpu(int index);
  bool isGpuSelectionActive(const GpuSelection *request) const;
  void probeGpuSelection(GpuSelection *request);
  void verifyGpuSelectionCaller(GpuSelection *request,
                                const QVariantList &inventory);
  void applyGpuSelection(const GpuSelection &request,
                         const QVariantList &inventory);
  void finishGpuSelection(RoControl::ControlResultCode code,
                          const QString &detail);
  void recordAudit(const RoControl::DBusCaller &caller, const QString &action,
                   const QString &target, RoControl::ControlResultCode code,
                   const QString &detail);
  void emitFanState();
  void emitPowerState();

  QDBusConnection m_bus;
  QString m_serviceName;
  QString m_lastError;
  bool m_registered = false;
  bool m_objectRegistered = false;

  CpuMonitor *m_cpu = nullptr;
  QPointer<GpuMonitor> m_gpu;
  RamMonitor *m_ram = nullptr;
  DiskMonitor *m_disk = nullptr;
  NetworkMonitor *m_network = nullptr;
  FanController *m_fan = nullptr;
  PowerController *m_power = nullptr;
  HealthGuard *m_guard = nullptr;

  RoControlDBusAdaptor *m_adaptor = nullptr;
  RoControlControl1Adaptor *m_control1Adaptor = nullptr;
  RoControl::PolkitAuthorizer m_authorizer;
  QList<PendingOperation *> m_pendingOperations;
  GpuSelection *m_gpuSelection = nullptr;
  bool m_gpuInventoryPending = false;
  bool m_systemSleeping = false;
  bool m_adaptiveSampling = false;
  QSet<QString> m_clients;
  // Runs while the NVIDIA driver itself is asked for the temperature of a fan
  // that needs it often. No regular samples of nvidia-smi are taken then.
  QTimer m_driverTemperatureTimer;
  // A sample of that card has come in since the timer was started.
  bool m_cardLimitAsked = false;
  // Runs while there is no client.
  QTimer m_unusedTimer;
  int m_unusedAfterMs = 0;
  quint64 m_controlTargetRevision = 0;
  QSet<QString> m_busyDevices;
  bool m_powerPresetInFlight = false;
  QList<RoControl::AuditRecord> m_auditLog;
};

// Session D-Bus compatibility bridge: provides read-only telemetry and thermal
// alert relay on the user session bus without touching hardware directly.
// Privileged state-mutating calls are intentionally rejected on the session
// bridge to prevent cross-client authority transfer; clients must call
// Control1 on the system bus directly.
class RoControlSessionBridge : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "io.github.ProjectRoASD.rocontrol")

public:
  explicit RoControlSessionBridge(RoControl::ControlClient *client,
                                  QObject *parent = nullptr);
  ~RoControlSessionBridge() override;

  bool isRegistered() const;
  QString lastError() const;

public slots:
  QString GetTelemetry();
  QString GetThermalStatus();
  bool SetFanMode(const QString &mode);
  QString CycleFanMode();
  bool ApplyFanCurvePreset(const QString &presetName);
  QStringList GetFanModes();
  bool SetFanSpeed(int percent);
  bool SetPowerLimit(double watts);
  bool SetPersistenceMode(bool enabled);
  bool SetClockOffsets(int coreMhz, int memMhz);
  bool SetFanSmoothing(bool enabled, int rampUp, int rampDown, int hysteresis);

signals:
  void ThermalAlert(const QString &source, int temperatureC, int thresholdC);
  void TelemetryUpdated();

private:
  bool verifySessionCaller(QString *reason = nullptr) const;
  void rejectPrivilegedBridgeCall(const QString &operation) const;

  RoControl::ControlClient *m_client = nullptr;
  QDBusConnection m_sessionBus;
  QString m_serviceName;
  QString m_lastError;
  bool m_registered = false;
};
