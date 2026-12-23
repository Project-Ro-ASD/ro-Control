#include "dbusservice.h"

#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QDeadlineTimer>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QThreadPool>
#include <QTimer>
#include <QUuid>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

#include "controlclient.h"
#include "fan/fancontroller.h"
#include "healthguard.h"
#include "monitor/cpumonitor.h"
#include "monitor/diskmonitor.h"
#include "monitor/gpumonitor.h"
#include "monitor/networkmonitor.h"
#include "monitor/rammonitor.h"
#include "monitor/telemetrycontract.h"
#include "policystore.h"
#include "power/powercontroller.h"
#include "telemetryserializer.h"

namespace {

constexpr int kMaxAuditEntries = 200;
constexpr int kMaxAuditActionLength = 64;
constexpr int kMaxAuditTargetLength = 128;
constexpr int kMaxAuditDetailLength = 256;
constexpr int kMaxFanCurveJsonBytes = 16384;
constexpr int kMaxPendingOperations = 32;
constexpr int kMaxPendingPerCaller = 8;
constexpr int kGuardedSampleMs = 250;
constexpr int kSlowSampleMs = 15000;
constexpr int kFreshSampleMs = 1000;
constexpr int kFreshSampleTimeoutMs = 2000;
constexpr int kInteractiveAuthTimeoutMs = RoControl::kInteractiveAuthTimeoutMs;
constexpr int kNonInteractiveAuthTimeoutMs =
    RoControl::kNonInteractiveAuthTimeoutMs;

QString sanitizeAuditField(const QString &value, int maxLen) {
  QString cleaned;
  cleaned.reserve(std::min(static_cast<int>(value.size()), maxLen));
  bool lastSpace = false;
  for (const QChar ch : value) {
    if (cleaned.size() >= maxLen) {
      break;
    }
    const ushort code = ch.unicode();
    if (code < 0x20 || code == 0x7F || ch.isSpace()) {
      if (!cleaned.isEmpty() && !lastSpace) {
        cleaned.append(QLatin1Char(' '));
        lastSpace = true;
      }
      continue;
    }
    cleaned.append(ch);
    lastSpace = false;
  }
  return cleaned.trimmed();
}

QString
sanitizeAuditTarget(const QString &deviceId,
                    const QString &fallback = QStringLiteral("default")) {
  const QString cleaned = sanitizeAuditField(deviceId, kMaxAuditTargetLength);
  return cleaned.isEmpty() ? fallback : cleaned;
}

bool isValidFanModeName(const QString &mode) {
  const QString lower = mode.trimmed().toLower();
  return lower == QStringLiteral("auto") || lower == QStringLiteral("silent") ||
         lower == QStringLiteral("balanced") ||
         lower == QStringLiteral("performance") ||
         lower == QStringLiteral("manual") || lower == QStringLiteral("custom");
}

bool isValidPowerPresetName(const QString &preset) {
  const QString lower = preset.trimmed().toLower();
  return lower == QStringLiteral("eco") ||
         lower == QStringLiteral("balanced") ||
         lower == QStringLiteral("performance") ||
         lower == QStringLiteral("custom");
}

QThreadPool &policyPersistencePool() {
  static QThreadPool pool;
  static const bool configured = [] {
    pool.setMaxThreadCount(1);
    return true;
  }();
  Q_UNUSED(configured);
  return pool;
}

// These reads report nothing that changes by itself.
bool reportsMeasurement(const QString &read) {
  return read != u"audit.read" && read != u"fan.get_capabilities" &&
         read != u"fan.get_modes";
}

bool reportsPowerValues(const QString &read) {
  return read == u"power.get_status" || read == u"telemetry.get";
}

bool reportsProcesses(const QString &read) {
  return read == u"telemetry.get_gpu_processes" || read == u"telemetry.get" ||
         read == u"telemetry.get_gpu_health";
}

struct DeviceLockGuard {
  QSet<QString> &busySet;
  QString key;
  bool acquired = false;

  DeviceLockGuard(QSet<QString> &set, const QString &deviceKey)
      : busySet(set), key(deviceKey) {
    if (!busySet.contains(key)) {
      busySet.insert(key);
      acquired = true;
    }
  }
  ~DeviceLockGuard() {
    if (acquired) {
      busySet.remove(key);
    }
  }
};

} // namespace

// ─── RoControlControl1Adaptor ────────────────────────────────────────────────

RoControlControl1Adaptor::RoControlControl1Adaptor(
    RoControlDBusService *service)
    : QDBusAbstractAdaptor(service), m_service(service) {
  setAutoRelaySignals(false);
  if (m_service) {
    connect(m_service, &RoControlDBusService::fanStateBroadcast, this,
            &RoControlControl1Adaptor::FanStateChanged);
    connect(m_service, &RoControlDBusService::powerStateBroadcast, this,
            &RoControlControl1Adaptor::PowerStateChanged);
    // AuditEvent is intentionally not broadcast on the public system bus so
    // unauthorized clients cannot subscribe to privileged audit records.
    // Authorized clients retrieve audit history via GetAuditLog (read-audit).
  }
}

QString RoControlControl1Adaptor::GetFanCapabilities(const QString &deviceId) {
  return m_service->dispatchControl1DataRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("fan.get_capabilities"),
      sanitizeAuditTarget(deviceId, QStringLiteral("fan")),
      [this, deviceId](const RoControl::DBusCaller &caller) {
        return m_service->handleGetFanCapabilities(caller, deviceId);
      });
}

QString RoControlControl1Adaptor::GetFanStatus(const QString &deviceId) {
  return m_service->dispatchControl1DataRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("fan.get_status"),
      sanitizeAuditTarget(deviceId, QStringLiteral("fan")),
      [this, deviceId](const RoControl::DBusCaller &caller) {
        return m_service->handleGetFanStatus(caller, deviceId);
      });
}

QString RoControlControl1Adaptor::SetFanMode(const QString &deviceId,
                                             const QString &mode) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_mode"), target, true,
      [this, deviceId, mode](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanMode(caller, deviceId, mode);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::SetFanSpeed(const QString &deviceId,
                                              int percent) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_speed"), target, true,
      [this, deviceId, percent](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanSpeed(caller, deviceId, percent);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::SetFanCurve(const QString &deviceId,
                                              const QString &curveJson) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_curve"), target, true,
      [this, deviceId, curveJson](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanCurve(caller, deviceId, curveJson);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString
RoControlControl1Adaptor::ApplyFanCurvePreset(const QString &deviceId,
                                              const QString &presetName) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.apply_curve_preset"), target, true,
      [this, deviceId, presetName](const RoControl::DBusCaller &caller) {
        return m_service->handleApplyFanCurvePreset(caller, deviceId,
                                                    presetName);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::ResetFanCurve(const QString &deviceId) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.reset_curve"), target, true,
      [this, deviceId](const RoControl::DBusCaller &caller) {
        return m_service->handleResetFanCurve(caller, deviceId);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::SetFanSmoothing(const QString &deviceId,
                                                  bool enabled, int rampUp,
                                                  int rampDown,
                                                  int hysteresis) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_smoothing"), target, true,
      [this, deviceId, enabled, rampUp, rampDown,
       hysteresis](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanSmoothing(caller, deviceId, enabled,
                                                rampUp, rampDown, hysteresis);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::SetThermalThreshold(const QString &deviceId,
                                                      int tempC) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_thermal_threshold"), target, true,
      [this, deviceId, tempC](const RoControl::DBusCaller &caller) {
        return m_service->handleSetThermalThreshold(caller, deviceId, tempC);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::ResetFanToAuto(const QString &deviceId) {
  const QString target = m_service->m_fan
                             ? m_service->m_fan->resolveDeviceId(deviceId)
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_mode"), target, true,
      [this, deviceId](const RoControl::DBusCaller &caller) {
        return m_service->handleResetFanToAuto(caller, deviceId);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlControl1Adaptor::GetPowerStatus(const QString &deviceId) {
  return m_service->dispatchControl1DataRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("power.get_status"),
      sanitizeAuditTarget(deviceId, QStringLiteral("power")),
      [this, deviceId](const RoControl::DBusCaller &caller) {
        return m_service->handleGetPowerStatus(caller, deviceId);
      });
}

QString RoControlControl1Adaptor::SetPowerLimit(const QString &deviceId,
                                                double watts) {
  const QString target = m_service->m_power
                             ? m_service->m_power->primaryDeviceId()
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower),
      QStringLiteral("power.set_limit"), target, true,
      [this, deviceId, watts](const RoControl::DBusCaller &caller) {
        return m_service->handleSetPowerLimit(caller, deviceId, watts);
      },
      RoControlDBusService::PolicyDomain::Power);
}

QString RoControlControl1Adaptor::SetPowerPreset(const QString &deviceId,
                                                 const QString &preset) {
  const QString target = m_service->m_power
                             ? m_service->m_power->primaryDeviceId()
                             : deviceId.trimmed();
  RoControl::ControlResult immediateError;
  const auto action = QStringLiteral("power.set_preset");
  const bool dispatched = m_service->dispatchAsyncOperation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower), action, target,
      true,
      [service = m_service, deviceId, preset, target,
       action](const RoControl::DBusCaller &caller, const QDBusMessage &call) {
        service->handleSetPowerPreset(caller, call, deviceId, preset, target,
                                      action);
      },
      [service = m_service, target,
       preset](const RoControl::DBusCaller &, const QDBusMessage &call,
               RoControl::ControlResultCode code, const QString &reason) {
        RoControl::ControlResult result;
        result.code = code;
        result.message = reason;
        result.deviceId = target;
        result.requestedValue = preset;
        service->m_bus.send(call.createReply(result.toJsonString()));
      },
      &immediateError);
  return dispatched ? QString{} : immediateError.toJsonString();
}

QString RoControlControl1Adaptor::SetPersistenceMode(const QString &deviceId,
                                                     bool enabled) {
  const QString target = m_service->m_power
                             ? m_service->m_power->primaryDeviceId()
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower),
      QStringLiteral("power.set_persistence"), target, true,
      [this, deviceId, enabled](const RoControl::DBusCaller &caller) {
        return m_service->handleSetPersistenceMode(caller, deviceId, enabled);
      },
      RoControlDBusService::PolicyDomain::Power);
}

QString RoControlControl1Adaptor::SetClockOffsets(const QString &deviceId,
                                                  int coreMhz, int memMhz) {
  const QString target = m_service->m_power
                             ? m_service->m_power->primaryDeviceId()
                             : deviceId.trimmed();
  return m_service->dispatchControl1Operation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower),
      QStringLiteral("power.set_clocks"), target, true,
      [this, deviceId, coreMhz, memMhz](const RoControl::DBusCaller &caller) {
        return m_service->handleSetClockOffsets(caller, deviceId, coreMhz,
                                                memMhz);
      },
      RoControlDBusService::PolicyDomain::Power);
}

QString RoControlControl1Adaptor::GetAuditLog(int limit) {
  return m_service->dispatchControl1DataRead(
      RoControl::DataAccessTier::AuditRecords, QStringLiteral("audit.read"),
      QStringLiteral("service"),
      [this, limit](const RoControl::DBusCaller &caller) {
        return m_service->handleGetAuditLog(caller, limit);
      });
}

// ─── RoControlDBusAdaptor (Legacy Compatibility) ─────────────────────────────

RoControlDBusAdaptor::RoControlDBusAdaptor(
    QObject *parent, CpuMonitor *cpu, GpuMonitor *gpu, RamMonitor *ram,
    DiskMonitor *disk, NetworkMonitor *network, FanController *fan,
    PowerController *power, HealthGuard *guard, RoControlDBusService *service)
    : QDBusAbstractAdaptor(parent), m_cpu(cpu), m_gpu(gpu), m_ram(ram),
      m_disk(disk), m_network(network), m_fan(fan), m_power(power),
      m_guard(guard), m_service(service) {
  setAutoRelaySignals(true);

  if (m_guard) {
    connect(m_guard, &HealthGuard::thermalAlertTriggered, this,
            [this](const QString &title, const QString &message,
                   const QString &severity) {
              Q_UNUSED(message);
              const bool isGpu = m_guard->lastAlertIsGpu();
              const int temp = isGpu ? (m_gpu ? m_gpu->temperatureC() : 0)
                                     : (m_cpu ? m_cpu->temperatureC() : 0);
              int threshold = 85;
              if (m_guard) {
                threshold = severity == QStringLiteral("critical")
                                ? (isGpu ? m_guard->gpuCriticalThresholdC()
                                         : m_guard->cpuCriticalThresholdC())
                                : (isGpu ? m_guard->gpuWarningThresholdC()
                                         : m_guard->cpuWarningThresholdC());
              }
              emit ThermalAlert(title, temp, threshold);
              if (m_service && m_service->control1Adaptor()) {
                emit m_service->control1Adaptor()->ThermalAlertDetailed(
                    title, temp, threshold, severity);
                emit m_service->control1Adaptor()->ThermalAlert(title, temp,
                                                                threshold);
              }
            });
  }

  if (m_gpu) {
    connect(m_gpu, &GpuMonitor::temperatureCChanged, this,
            &RoControlDBusAdaptor::TelemetryUpdated);
  }
  if (m_disk) {
    connect(m_disk, &DiskMonitor::diskStatsChanged, this,
            &RoControlDBusAdaptor::TelemetryUpdated);
  }
  if (m_network) {
    connect(m_network, &NetworkMonitor::networkStatsChanged, this,
            &RoControlDBusAdaptor::TelemetryUpdated);
  }
}

QString RoControlDBusAdaptor::GetTelemetry() {
  auto build = [this]() -> QString {
    // Refresh on-demand monitors (e.g. daemon idle mode where RAM/disk/network
    // timers are paused) with a 1s freshness window so burst callers reuse
    // the latest snapshot without redundant /proc scans. Disk queries can
    // block in statvfs, so replies use the last published disk sample.
    const bool needsOnDemandRefresh = !m_onDemandRefreshTimer.isValid() ||
                                      m_onDemandRefreshTimer.elapsed() >= 1000;
    if (needsOnDemandRefresh) {
      if (m_ram && !m_ram->running()) {
        m_ram->refresh();
      }
      if (m_disk && !m_disk->running()) {
        m_disk->requestRefresh();
      }
      if (m_network && !m_network->running()) {
        m_network->refresh();
      }
      m_onDemandRefreshTimer.start();
    }

    return RoControl::TelemetrySerializer::serializeFullTelemetry(
        {m_cpu, m_gpu, m_ram, m_disk, m_network, m_fan, m_power, m_guard});
  };
  if (!m_service) {
    return build();
  }
  m_service->dispatchLegacyRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("telemetry.get"), QStringLiteral("system"),
      [build]() { return QVariant::fromValue(build()); });
  return {};
}

QString RoControlDBusAdaptor::GetThermalStatus() {
  auto build = [this]() -> QString {
    return RoControl::TelemetrySerializer::serializeThermalStatus(
        {m_cpu, m_gpu, m_ram, m_disk, m_network, m_fan, m_power, m_guard});
  };
  if (!m_service) {
    return build();
  }
  m_service->dispatchLegacyRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("telemetry.get_thermal"), QStringLiteral("thermal"),
      [build]() { return QVariant::fromValue(build()); });
  return {};
}

QString RoControlDBusAdaptor::GetGpuHealth() {
  auto build = [this]() -> QString {
    return RoControl::TelemetrySerializer::serializeGpuHealth(m_gpu);
  };
  if (!m_service) {
    return build();
  }
  m_service->dispatchLegacyRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("telemetry.get_gpu_health"), QStringLiteral("gpu"),
      [build]() { return QVariant::fromValue(build()); });
  return {};
}

QString RoControlDBusAdaptor::GetGpuProcesses() {
  auto build = [this]() -> QString {
    return RoControl::TelemetrySerializer::serializeGpuProcesses(m_gpu);
  };
  if (!m_service) {
    return build();
  }
  m_service->dispatchLegacyRead(
      RoControl::DataAccessTier::SensitiveProcesses,
      QStringLiteral("telemetry.get_gpu_processes"), QStringLiteral("gpu"),
      [build]() { return QVariant::fromValue(build()); });
  return {};
}

QString RoControlDBusAdaptor::GetGpuDevices() {
  auto build = [this]() -> QString {
    return RoControl::TelemetrySerializer::serializeGpuDevices(m_gpu);
  };
  if (!m_service) {
    return build();
  }
  m_service->dispatchLegacyRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("telemetry.get_gpu_devices"), QStringLiteral("gpu"),
      [build]() { return QVariant::fromValue(build()); });
  return {};
}

bool RoControlDBusAdaptor::SelectGpu(int index) {
  return m_service && m_service->handleSelectGpu(index);
}

bool RoControlDBusAdaptor::SetFanMode(const QString &mode) {
  if (!m_service) {
    return false;
  }
  const QString target = m_fan ? m_fan->resolveDeviceId(QString()) : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_mode"), target,
      [this, mode](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanMode(caller, QString(), mode);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QString RoControlDBusAdaptor::CycleFanMode() {
  if (!m_service) {
    return m_fan ? m_fan->fanMode() : QStringLiteral("auto");
  }
  return m_service->dispatchLegacyCycleFanMode();
}

bool RoControlDBusAdaptor::ApplyFanCurvePreset(const QString &presetName) {
  if (!m_service) {
    return false;
  }
  const QString target = m_fan ? m_fan->resolveDeviceId(QString()) : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.apply_curve_preset"), target,
      [this, presetName](const RoControl::DBusCaller &caller) {
        return m_service->handleApplyFanCurvePreset(caller, QString(),
                                                    presetName);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

QStringList RoControlDBusAdaptor::GetFanModes() {
  auto build = [this]() -> QStringList {
    return m_fan ? m_fan->availableModes() : QStringList{};
  };
  if (!m_service) {
    return build();
  }
  m_service->dispatchLegacyRead(
      RoControl::DataAccessTier::GeneralTelemetry,
      QStringLiteral("fan.get_modes"), QStringLiteral("fan"),
      [build]() { return QVariant::fromValue(build()); });
  return {};
}

bool RoControlDBusAdaptor::SetFanSpeed(int percent) {
  if (!m_service) {
    return false;
  }
  const QString target = m_fan ? m_fan->resolveDeviceId(QString()) : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_speed"), target,
      [this, percent](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanSpeed(caller, QString(), percent);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

bool RoControlDBusAdaptor::SetPowerLimit(double watts) {
  if (!m_service) {
    return false;
  }
  const QString target = m_power ? m_power->primaryDeviceId() : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower),
      QStringLiteral("power.set_limit"), target,
      [this, watts](const RoControl::DBusCaller &caller) {
        return m_service->handleSetPowerLimit(caller, QString(), watts);
      },
      RoControlDBusService::PolicyDomain::Power);
}

bool RoControlDBusAdaptor::SetPersistenceMode(bool enabled) {
  if (!m_service) {
    return false;
  }
  const QString target = m_power ? m_power->primaryDeviceId() : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower),
      QStringLiteral("power.set_persistence"), target,
      [this, enabled](const RoControl::DBusCaller &caller) {
        return m_service->handleSetPersistenceMode(caller, QString(), enabled);
      },
      RoControlDBusService::PolicyDomain::Power);
}

bool RoControlDBusAdaptor::SetClockOffsets(int coreMhz, int memMhz) {
  if (!m_service) {
    return false;
  }
  const QString target = m_power ? m_power->primaryDeviceId() : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManagePower),
      QStringLiteral("power.set_clocks"), target,
      [this, coreMhz, memMhz](const RoControl::DBusCaller &caller) {
        return m_service->handleSetClockOffsets(caller, QString(), coreMhz,
                                                memMhz);
      },
      RoControlDBusService::PolicyDomain::Power);
}

bool RoControlDBusAdaptor::SetFanSmoothing(bool enabled, int rampUp,
                                           int rampDown, int hysteresis) {
  if (!m_service) {
    return false;
  }
  const QString target = m_fan ? m_fan->resolveDeviceId(QString()) : QString();
  return m_service->dispatchLegacyBoolMutation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_smoothing"), target,
      [this, enabled, rampUp, rampDown,
       hysteresis](const RoControl::DBusCaller &caller) {
        return m_service->handleSetFanSmoothing(caller, QString(), enabled,
                                                rampUp, rampDown, hysteresis);
      },
      RoControlDBusService::PolicyDomain::Fan);
}

// ─── RoControlDBusService ────────────────────────────────────────────────────

RoControlDBusService::RoControlDBusService(
    QObject *parent, CpuMonitor *cpu, GpuMonitor *gpu, RamMonitor *ram,
    DiskMonitor *disk, NetworkMonitor *network, FanController *fan,
    PowerController *power, HealthGuard *guard, bool forceSystemBus,
    bool forceSessionBus)
    : QObject(parent),
      m_bus(RoControl::resolvedDBusConnection(forceSystemBus, forceSessionBus)),
      m_serviceName(RoControl::resolvedDBusServiceName()), m_cpu(cpu),
      m_gpu(gpu), m_ram(ram), m_disk(disk), m_network(network), m_fan(fan),
      m_power(power), m_guard(guard) {
  m_control1Adaptor = new RoControlControl1Adaptor(this);
  m_adaptor = new RoControlDBusAdaptor(this, cpu, gpu, ram, disk, network, fan,
                                       power, guard, this);

  if (m_fan) {
    connect(m_fan, &FanController::primaryDeviceIdChanged, this,
            [this] { ++m_controlTargetRevision; });
    connect(m_fan, &FanController::safetyOverrideActiveChanged, this,
            [this]() { emitFanState(); });
    connect(m_fan, &FanController::fanModeChanged, this,
            [this]() { emitFanState(); });
  }
  if (m_gpu) {
    connect(m_gpu, &GpuMonitor::gpuDevicesChanged, this,
            [this] { ++m_controlTargetRevision; });
    connect(m_gpu, &GpuMonitor::selectedGpuIndexChanged, this,
            [this] { ++m_controlTargetRevision; });
    connect(m_gpu, &GpuMonitor::thermalSampleChanged, this,
            &RoControlDBusService::updateThermalState);
    updateThermalState();
  }
  if (m_power) {
    connect(m_power, &PowerController::systemPowerProfileSupportedChanged, this,
            [this] { emitPowerState(); });
    connect(m_power, &PowerController::selectableSystemPresetsChanged, this,
            [this] { emitPowerState(); });
    connect(m_power, &PowerController::systemPowerProfileChanged, this,
            [this] { emitPowerState(); });
    connect(m_power, &PowerController::powerPresetChanged, this,
            [this]() { emitPowerState(); });
    connect(m_power, &PowerController::powerLimitWChanged, this,
            [this]() { emitPowerState(); });
  }

  if (!m_bus.isConnected()) {
    m_lastError = QStringLiteral("D-Bus connection failed: %1")
                      .arg(m_bus.lastError().message());
    return;
  }

  // Register `this` (the parent of both QDBusAbstractAdaptors) so Qt D-Bus
  // exports both Control1 and the legacy compatibility interface properly.
  m_objectRegistered = m_bus.registerObject(
      QString::fromLatin1(RoControl::kDBusObjectPath), this);
  if (!m_objectRegistered) {
    m_lastError = QStringLiteral("Failed to register D-Bus object '%1': %2")
                      .arg(QString::fromLatin1(RoControl::kDBusObjectPath),
                           m_bus.lastError().message());
    return;
  }

  m_registered = m_bus.registerService(m_serviceName);
  if (!m_registered) {
    m_lastError =
        QStringLiteral("Failed to acquire D-Bus service name '%1': %2")
            .arg(m_serviceName, m_bus.lastError().message());
    m_bus.unregisterObject(QString::fromLatin1(RoControl::kDBusObjectPath));
    m_objectRegistered = false;
    return;
  }

  // Passive subscription to systemd-logind PrepareForSleep(bool) so waking from
  // system suspend/hibernate immediately invalidates stale pre-sleep thermal
  // samples and refreshes GPU telemetry without blocking service startup when
  // logind is absent.
  m_bus.connect(QStringLiteral("org.freedesktop.login1"),
                QStringLiteral("/org/freedesktop/login1"),
                QStringLiteral("org.freedesktop.login1.Manager"),
                QStringLiteral("PrepareForSleep"), this,
                SLOT(onSystemPrepareForSleep(bool)));
}

void RoControlDBusService::onSystemPrepareForSleep(bool goingToSleep) {
  m_systemSleeping = goingToSleep;
  ++m_controlTargetRevision;
  if (m_power)
    m_power->invalidateSystemProfile(goingToSleep);
  if (goingToSleep || !m_gpu) {
    return;
  }
  const bool wasRunning = m_gpu->running();
  m_gpu->handleSystemResume();
  if (wasRunning) {
    m_gpu->refreshAsync();
  }
}

struct RoControlDBusService::PendingOperation : QObject {
  using QObject::QObject;
  RoControl::DBusCaller caller;
  QDBusServiceWatcher *callerWatcher = nullptr;
  QDBusMessage call;
  QString actionId;
  QString auditAction;
  QString target;
  std::optional<quint64> controlTargetRevision;
  QString cancellationId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  bool allowUserInteraction = true;
  bool authorizing = true;
  Awaited awaited = Awaited::Nothing;
  bool completed = false;
  QDeadlineTimer deadline{kInteractiveAuthTimeoutMs, Qt::PreciseTimer};
  std::function<void(const RoControl::DBusCaller &, const QDBusMessage &)>
      onAuthorized;
  std::function<void(const RoControl::DBusCaller &, const QDBusMessage &,
                     RoControl::ControlResultCode, const QString &)>
      onRejected;
};

void RoControlDBusService::updateThermalState() {
  auto sample = m_gpu->thermalSample();
  if (m_fan) {
    const bool selected = m_fan->matchesGpuTemperatureSource(
        sample.deviceId, sample.devicePath, sample.pciAddress);
    const bool matches = selected && sample.isValid();
    m_cardLimitAsked |= matches;
    // The sample can be missing or about another card. The NVIDIA driver always
    // answers for the card of the fans.
    const auto driverTemperature = m_fan->driverTemperatureC();
    const int fanTemperature =
        driverTemperature.value_or(matches ? sample.temperatureC : 0);
    std::optional<bool> critical;
    if (fanTemperature > 0 && m_guard) {
      if (fanTemperature >= m_guard->gpuCriticalThresholdC()) {
        critical = true;
      } else if (fanTemperature < m_guard->gpuWarningThresholdC() - 4) {
        critical = false;
      }
    }
    m_fan->updateTemperature(matches ? fanTemperature : 0, sample.deadline,
                             m_gpu->thermalLimitTemperatureC(), critical);
    if (selected && driverTemperature) {
      sample.temperatureC = *driverTemperature;
      sample.deadline = QDeadlineTimer(4 * kGuardedSampleMs);
    }
  }
  if (m_guard) {
    m_guard->updateGpuTemperature(sample.isValid() ? sample.temperatureC : 0,
                                  sample.deadline);
  }
  m_gpu->recordThermalHandling();
}

void RoControlDBusService::enableAdaptiveSampling(int unusedAfterMs) {
  if (m_adaptiveSampling || !m_gpu) {
    return;
  }
  m_adaptiveSampling = true;
  m_unusedAfterMs = unusedAfterMs;
  m_unusedTimer.setSingleShot(true);
  connect(&m_unusedTimer, &QTimer::timeout, this,
          &RoControlDBusService::leaveIfUnused);
  // A service that starts with the computer may be there before the driver of
  // the fan.
  m_unusedTimer.start(10 * unusedAfterMs);
  m_driverTemperatureTimer.setTimerType(Qt::PreciseTimer);
  m_driverTemperatureTimer.setInterval(kGuardedSampleMs);
  connect(&m_driverTemperatureTimer, &QTimer::timeout, this, [this] {
    updateThermalState();
    // To fast samples at once if the driver has stopped answering.
    updateSamplingPace();
  });
  m_gpu->setProcessSamplingEnabled(false);
  connect(m_gpu, &GpuMonitor::refreshCompleted, this, [this] {
    updateSamplingPace();
    answerWaitingReads(Awaited::Sample);
  });
  if (m_power) {
    m_power->setMetricsTimerEnabled(false);
    connect(m_power, &PowerController::metricsRefreshed, this,
            [this] { answerWaitingReads(Awaited::PowerValues); });
  }
  if (m_fan) {
    connect(m_fan, &FanController::controlSupportedChanged, this,
            &RoControlDBusService::updateSamplingPace);
  }
  updateSamplingPace();
}

void RoControlDBusService::updateSamplingPace() {
  if (!m_adaptiveSampling || !m_gpu) {
    return;
  }
  const bool fanNeedsIt = m_fan && m_fan->needsFrequentTemperatures();
  const bool driverAnswers = fanNeedsIt && m_fan->driverTemperatureC();
  const bool guarded = fanNeedsIt && !driverAnswers;
  m_gpu->setLetsGpuSleep(!guarded);
  if (!guarded) {
    m_gpu->stop();
  }
  // Without the timer, this only says how long a sample stays valid.
  m_gpu->setUpdateInterval(guarded ? kGuardedSampleMs : kSlowSampleMs);
  if (guarded && !m_gpu->running()) {
    m_gpu->start();
    m_gpu->refreshAsync();
  }

  if (!driverAnswers) {
    m_driverTemperatureTimer.stop();
    return;
  }
  const bool takesOver = !m_driverTemperatureTimer.isActive();
  if (takesOver) {
    m_driverTemperatureTimer.start();
    m_cardLimitAsked = false;
  }
  // The driver does not tell the temperature limit of the card. One sample
  // does.
  if (takesOver ||
      (!m_cardLimitAsked && !m_gpu->sampledWithin(kSlowSampleMs))) {
    m_gpu->refreshAsync();
  }
}

void RoControlDBusService::trackClient(const PendingOperation &op) {
  const QString name = op.caller.sender();
  if (!m_adaptiveSampling || m_clients.contains(name)) {
    return;
  }
  m_clients.insert(name);
  // The watcher has followed the caller since before the authorization, so
  // its exit cannot have been missed.
  auto *watcher = op.callerWatcher;
  watcher->setParent(this);
  connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this,
          [this, watcher, name] {
            m_clients.remove(name);
            watcher->deleteLater();
            startUnusedTimer();
          });
}

// Reads report how the card is now. Changes do not depend on that.
void RoControlDBusService::answerWithFreshValues(PendingOperation *op) {
  if (m_adaptiveSampling && m_gpu && !op->controlTargetRevision &&
      reportsMeasurement(op->auditAction)) {
    const bool processes = reportsProcesses(op->auditAction);
    if (!m_gpu->sampledWithin(kFreshSampleMs, processes)) {
      op->awaited = Awaited::Sample;
      m_gpu->refreshAsync(processes);
    }
    if (op->awaited == Awaited::Sample || awaitPowerValues(op)) {
      // A driver that hangs must not hold the answer back.
      QTimer::singleShot(kFreshSampleTimeoutMs, op, [this, op] {
        finishPendingOperation(op, true, RoControl::ControlResultCode::Ok, {});
      });
      return;
    }
  }
  finishPendingOperation(op, true, RoControl::ControlResultCode::Ok, {});
}

bool RoControlDBusService::awaitPowerValues(PendingOperation *op) {
  // The question would wake a sleeping card.
  if (!reportsPowerValues(op->auditAction) || !m_power || m_gpu->gpuAsleep() ||
      !m_power->refreshMetrics(kFreshSampleMs)) {
    return false;
  }
  op->awaited = Awaited::PowerValues;
  return true;
}

void RoControlDBusService::answerWaitingReads(Awaited arrived) {
  const auto pending = m_pendingOperations;
  for (PendingOperation *op : pending) {
    if (op->awaited == arrived && isPendingOperationActive(op) &&
        (arrived != Awaited::Sample || !awaitPowerValues(op))) {
      finishPendingOperation(op, true, RoControl::ControlResultCode::Ok, {});
    }
  }
}

void RoControlDBusService::startUnusedTimer() {
  if (m_adaptiveSampling && m_clients.isEmpty()) {
    m_unusedTimer.start(m_unusedAfterMs);
  }
}

void RoControlDBusService::leaveIfUnused() {
  if (!m_clients.isEmpty()) {
    return;
  }
  // A profile that is not applied yet can still wait for its fan.
  if ((m_fan && (m_fan->needsFrequentTemperatures() ||
                 m_fan->fanMode() != QStringLiteral("auto"))) ||
      !m_pendingOperations.isEmpty() || m_gpuSelection ||
      m_gpuInventoryPending || m_powerPresetInFlight) {
    startUnusedTimer();
    return;
  }
  m_registered = !m_bus.unregisterService(m_serviceName);
  emit unused();
}

struct RoControlDBusService::GpuSelection : QObject {
  using QObject::QObject;
  RoControl::DBusCaller caller;
  QDBusMessage call;
  QString cancellationId = QUuid::createUuid().toString(QUuid::WithoutBraces);
  int index = -1;
  QString uuid;
  QString target;
  QDeadlineTimer deadline{30000, Qt::PreciseTimer};
  bool authorizing = true;
  std::shared_ptr<std::atomic_bool> cancelProbe =
      std::make_shared<std::atomic_bool>(false);
};

RoControlDBusService::~RoControlDBusService() {
  cancelAllPendingOperations(
      RoControl::ControlResultCode::ServiceUnavailable,
      QStringLiteral("Operation canceled because the service is stopping."));
  finishGpuSelection(RoControl::ControlResultCode::ServiceUnavailable,
                     QStringLiteral("GPU selection stopped with the service."));
  if (m_objectRegistered) {
    m_bus.unregisterObject(QString::fromLatin1(RoControl::kDBusObjectPath));
    m_objectRegistered = false;
  }
  if (m_registered) {
    m_bus.unregisterService(m_serviceName);
    m_registered = false;
  }
}

bool RoControlDBusService::isRegistered() const { return m_registered; }

QString RoControlDBusService::lastError() const { return m_lastError; }

QString RoControlDBusService::serviceName() const { return m_serviceName; }

RoControlControl1Adaptor *RoControlDBusService::control1Adaptor() const {
  return m_control1Adaptor;
}

RoControl::DBusCaller RoControlDBusService::externalCaller() const {
  // Qt attaches dispatch context to the exported object shared by the adaptors.
  // Capture it before entering a handler so audit and authorization use one
  // identity.
  if (calledFromDBus() && connection().isConnected() &&
      connection().name() == m_bus.name() &&
      message().type() == QDBusMessage::MethodCallMessage) {
    return RoControl::DBusCaller(message().service(), connection());
  }
  return {};
}

bool RoControlDBusService::isPendingOperationActive(
    const PendingOperation *op) const {
  return op && !op->completed && m_pendingOperations.contains(op) &&
         !op->deadline.hasExpired();
}

void RoControlDBusService::finishPendingOperation(
    PendingOperation *op, bool authorized,
    RoControl::ControlResultCode failCode, QString failReason) {
  if (!op || op->completed) {
    return;
  }
  if (authorized && op->controlTargetRevision &&
      (m_systemSleeping ||
       *op->controlTargetRevision != m_controlTargetRevision)) {
    authorized = false;
    failCode = RoControl::ControlResultCode::InvalidTarget;
    failReason =
        QStringLiteral("The hardware target changed during "
                       "authorization. Retry with current device information.");
  }
  op->completed = true;
  m_pendingOperations.removeOne(op);

  if (op->authorizing) {
    op->authorizing = false;
    if (!authorized) {
      m_authorizer.cancel(op->caller, op->cancellationId);
    }
  }

  if (authorized) {
    if (op->onAuthorized) {
      op->onAuthorized(op->caller, op->call);
    }
  } else {
    const QString msg = failReason.isEmpty()
                            ? QStringLiteral("Authorization denied.")
                            : failReason;
    recordAudit(op->caller, op->auditAction, op->target, failCode, msg);
    if (op->onRejected) {
      op->onRejected(op->caller, op->call, failCode, msg);
    }
  }
  op->deleteLater();
  startUnusedTimer();
}

void RoControlDBusService::cancelAllPendingOperations(
    RoControl::ControlResultCode code, const QString &reason) {
  const auto pending = m_pendingOperations;
  for (PendingOperation *op : pending) {
    finishPendingOperation(op, false, code, reason);
  }
}

bool RoControlDBusService::dispatchAsyncOperation(
    const QString &actionId, const QString &auditAction, const QString &target,
    bool allowUserInteraction,
    std::function<void(const RoControl::DBusCaller &, const QDBusMessage &)>
        onAuthorized,
    std::function<void(const RoControl::DBusCaller &, const QDBusMessage &,
                       RoControl::ControlResultCode, const QString &)>
        onRejected,
    RoControl::ControlResult *immediateErrorOut) {
  const auto caller = externalCaller();
  if (!calledFromDBus() || !caller.isValid()) {
    const QString msg = QStringLiteral("Unverified D-Bus caller.");
    recordAudit(caller, auditAction, target,
                RoControl::ControlResultCode::Unauthorized, msg);
    if (immediateErrorOut) {
      immediateErrorOut->code = RoControl::ControlResultCode::Unauthorized;
      immediateErrorOut->message = msg;
      immediateErrorOut->deviceId = target;
    }
    return false;
  }

  int callerPending = 0;
  for (const PendingOperation *existing : m_pendingOperations) {
    if (existing && existing->caller.sender() == caller.sender()) {
      ++callerPending;
    }
  }
  if (m_pendingOperations.size() >= kMaxPendingOperations ||
      callerPending >= kMaxPendingPerCaller) {
    const QString msg =
        QStringLiteral("Too many concurrent authorization requests in flight.");
    recordAudit(caller, auditAction, target, RoControl::ControlResultCode::Busy,
                msg);
    if (immediateErrorOut) {
      immediateErrorOut->code = RoControl::ControlResultCode::Busy;
      immediateErrorOut->message = msg;
      immediateErrorOut->deviceId = target;
    }
    return false;
  }

  auto *op = new PendingOperation(this);
  op->caller = caller;
  op->call = message();
  setDelayedReply(true);
  op->call.setDelayedReply(true);
  op->actionId = actionId;
  op->auditAction = auditAction;
  op->target = target;
  if (actionId == QLatin1String(RoControl::kPolkitActionManageFan) ||
      actionId == QLatin1String(RoControl::kPolkitActionManagePower)) {
    op->controlTargetRevision = m_controlTargetRevision;
  }
  op->allowUserInteraction = allowUserInteraction;
  op->deadline =
      QDeadlineTimer(allowUserInteraction ? kInteractiveAuthTimeoutMs
                                          : kNonInteractiveAuthTimeoutMs,
                     Qt::PreciseTimer);
  op->onAuthorized = std::move(onAuthorized);
  op->onRejected = std::move(onRejected);
  m_pendingOperations.append(op);

  op->callerWatcher = new QDBusServiceWatcher(
      caller.sender(), m_bus, QDBusServiceWatcher::WatchForUnregistration, op);
  connect(op->callerWatcher, &QDBusServiceWatcher::serviceUnregistered, op,
          [this, op] {
            if (isPendingOperationActive(op)) {
              finishPendingOperation(
                  op, false, RoControl::ControlResultCode::Unauthorized,
                  QStringLiteral("D-Bus caller disconnected."));
            }
          });

  QTimer::singleShot(
      op->deadline.remainingTime(), Qt::PreciseTimer, op, [this, op] {
        if (m_pendingOperations.contains(op) && !op->completed) {
          finishPendingOperation(
              op, false, RoControl::ControlResultCode::ServiceUnavailable,
              QStringLiteral("Authorization timed out."));
        }
      });

  m_authorizer.authorizeAsync(
      caller, actionId, op->cancellationId, op,
      [this, op] { return isPendingOperationActive(op); },
      [this, op](const RoControl::AuthorizationDecision &decision) {
        if (!isPendingOperationActive(op)) {
          return;
        }
        op->authorizing = false;
        if (!decision.authorized) {
          finishPendingOperation(op, false,
                                 RoControl::ControlResultCode::Unauthorized,
                                 decision.reason);
          return;
        }
        trackClient(*op);
        answerWithFreshValues(op);
      },
      allowUserInteraction);

  return true;
}

void RoControlDBusService::persistAndFinishMutation(
    const RoControl::DBusCaller &caller, const QDBusMessage &call,
    const QString &auditAction, const QString &target, PolicyDomain domain,
    RoControl::ControlResult res,
    std::function<void(const RoControl::ControlResult &)> sendReply) {
  Q_UNUSED(call);
  if (!res.isOk() || domain == PolicyDomain::None) {
    sendReply(res);
    return;
  }

  QMap<QString, QVariantMap> snapshot;
  if (domain == PolicyDomain::Fan && m_fan) {
    snapshot = m_fan->capturePolicySnapshot();
  } else if (domain == PolicyDomain::Power && m_power) {
    snapshot = m_power->capturePolicySnapshot();
  } else {
    recordAudit(caller, auditAction, target, res.code, res.message);
    sendReply(res);
    return;
  }

  const QString policyFile = RoControl::PolicyStore::machinePolicyFilePath();
  using PersistResult = std::pair<bool, QString>;
  auto *watcher = new QFutureWatcher<PersistResult>(this);
  connect(watcher, &QFutureWatcher<PersistResult>::finished, this,
          [this, watcher, caller, auditAction, target, domain,
           res = std::move(res), sendReply = std::move(sendReply)]() mutable {
            const auto [ok, err] = watcher->result();
            watcher->deleteLater();
            res.data.insert(QStringLiteral("policyPersistence"),
                            ok ? QStringLiteral("persisted")
                               : QStringLiteral("failed"));
            if (!ok) {
              res.data.insert(QStringLiteral("rollback"),
                              QStringLiteral("unverified"));
              res.code = RoControl::ControlResultCode::ProviderError;
              res.message =
                  QStringLiteral(
                      "Policy change could not be persisted atomically: %1")
                      .arg(err.isEmpty() ? QStringLiteral("storage error")
                                         : err);
              recordAudit(caller, auditAction, target, res.code,
                          QStringLiteral("Policy storage error."));
              sendReply(res);
              return;
            }
            recordAudit(caller, auditAction, target, res.code, res.message);
            if (domain == PolicyDomain::Fan) {
              emitFanState();
            } else if (domain == PolicyDomain::Power) {
              emitPowerState();
            }
            sendReply(res);
          });
  watcher->setFuture(QtConcurrent::run(
      &policyPersistencePool(),
      [policyFile, snapshot = std::move(snapshot)]() -> PersistResult {
        QString err;
        const bool ok = RoControl::PolicyStore::writeGroupsAtomically(
            policyFile, snapshot, &err);
        return {ok, err};
      }));
}

QString RoControlDBusService::dispatchControl1Operation(
    const QString &actionId, const QString &auditAction, const QString &target,
    bool allowUserInteraction,
    std::function<RoControl::ControlResult(const RoControl::DBusCaller &)>
        operation,
    PolicyDomain persistDomain) {
  RoControl::ControlResult immediateError;
  const bool dispatched = dispatchAsyncOperation(
      actionId, auditAction, target, allowUserInteraction,
      [this, auditAction, target, persistDomain,
       operation = std::move(operation)](const RoControl::DBusCaller &caller,
                                         const QDBusMessage &call) {
        const auto restoreDefer = qScopeGuard([this, persistDomain] {
          if (persistDomain == PolicyDomain::Fan && m_fan) {
            m_fan->setDeferredSettingsPersistence(false);
          } else if (persistDomain == PolicyDomain::Power && m_power) {
            m_power->setDeferredSettingsPersistence(false);
          }
        });
        if (persistDomain == PolicyDomain::Fan && m_fan) {
          m_fan->setDeferredSettingsPersistence(true);
        } else if (persistDomain == PolicyDomain::Power && m_power) {
          m_power->setDeferredSettingsPersistence(true);
        }
        const auto res = operation(caller);
        persistAndFinishMutation(
            caller, call, auditAction, target, persistDomain, res,
            [this, call](const RoControl::ControlResult &finalRes) {
              m_bus.send(call.createReply(finalRes.toJsonString()));
            });
      },
      [this, target](const RoControl::DBusCaller &, const QDBusMessage &call,
                     RoControl::ControlResultCode code, const QString &reason) {
        RoControl::ControlResult err;
        err.code = code;
        err.message = reason;
        err.deviceId = target;
        m_bus.send(call.createReply(err.toJsonString()));
      },
      &immediateError);
  if (!dispatched) {
    return immediateError.toJsonString();
  }
  return {};
}

QString RoControlDBusService::dispatchControl1DataRead(
    RoControl::DataAccessTier tier, const QString &auditAction,
    const QString &target,
    std::function<RoControl::ControlResult(const RoControl::DBusCaller &)>
        operation) {
  return dispatchControl1Operation(
      RoControl::polkitActionForDataTier(tier), auditAction, target,
      RoControl::allowsInteractiveAuthForDataTier(tier), std::move(operation));
}

bool RoControlDBusService::dispatchLegacyRead(
    RoControl::DataAccessTier tier, const QString &auditAction,
    const QString &target, std::function<QVariant()> buildReply) {
  RoControl::ControlResult immediateError;
  const bool dispatched = dispatchAsyncOperation(
      RoControl::polkitActionForDataTier(tier), auditAction, target,
      RoControl::allowsInteractiveAuthForDataTier(tier),
      [this, buildReply = std::move(buildReply)](const RoControl::DBusCaller &,
                                                 const QDBusMessage &call) {
        m_bus.send(call.createReply(buildReply()));
      },
      [this](const RoControl::DBusCaller &, const QDBusMessage &call,
             RoControl::ControlResultCode, const QString &reason) {
        m_bus.send(call.createErrorReply(
            QDBusError::AccessDenied,
            reason.isEmpty() ? QStringLiteral("Not authorized.") : reason));
      },
      &immediateError);
  if (!dispatched && calledFromDBus()) {
    sendErrorReply(QDBusError::AccessDenied,
                   immediateError.message.isEmpty()
                       ? QStringLiteral("Not authorized.")
                       : immediateError.message);
  }
  return dispatched;
}

bool RoControlDBusService::dispatchLegacyBoolMutation(
    const QString &actionId, const QString &auditAction, const QString &target,
    std::function<RoControl::ControlResult(const RoControl::DBusCaller &)>
        operation,
    PolicyDomain persistDomain) {
  const bool dispatched = dispatchAsyncOperation(
      actionId, auditAction, target, true,
      [this, auditAction, target, persistDomain,
       operation = std::move(operation)](const RoControl::DBusCaller &caller,
                                         const QDBusMessage &call) {
        const auto restoreDefer = qScopeGuard([this, persistDomain] {
          if (persistDomain == PolicyDomain::Fan && m_fan) {
            m_fan->setDeferredSettingsPersistence(false);
          } else if (persistDomain == PolicyDomain::Power && m_power) {
            m_power->setDeferredSettingsPersistence(false);
          }
        });
        if (persistDomain == PolicyDomain::Fan && m_fan) {
          m_fan->setDeferredSettingsPersistence(true);
        } else if (persistDomain == PolicyDomain::Power && m_power) {
          m_power->setDeferredSettingsPersistence(true);
        }
        const auto res = operation(caller);
        persistAndFinishMutation(
            caller, call, auditAction, target, persistDomain, res,
            [this, call](const RoControl::ControlResult &finalRes) {
              m_bus.send(call.createReply(finalRes.isOk()));
            });
      },
      [this](const RoControl::DBusCaller &, const QDBusMessage &call,
             RoControl::ControlResultCode,
             const QString &) { m_bus.send(call.createReply(false)); });
  Q_UNUSED(dispatched);
  return false;
}

QString RoControlDBusService::dispatchLegacyCycleFanMode() {
  const QString target = m_fan ? m_fan->resolveDeviceId(QString()) : QString();
  const QString fallback = m_fan ? m_fan->fanMode() : QStringLiteral("auto");
  const bool dispatched = dispatchAsyncOperation(
      QString::fromLatin1(RoControl::kPolkitActionManageFan),
      QStringLiteral("fan.set_mode"), target, true,
      [this, target](const RoControl::DBusCaller &caller,
                     const QDBusMessage &call) {
        const QString current =
            m_fan ? m_fan->fanMode() : QStringLiteral("auto");
        QString next = QStringLiteral("auto");
        if (current == QStringLiteral("auto")) {
          next = QStringLiteral("silent");
        } else if (current == QStringLiteral("silent")) {
          next = QStringLiteral("balanced");
        } else if (current == QStringLiteral("balanced")) {
          next = QStringLiteral("performance");
        } else if (current == QStringLiteral("performance")) {
          next = QStringLiteral("manual");
        } else if (current == QStringLiteral("manual")) {
          next = QStringLiteral("custom");
        }
        const auto restoreDefer = qScopeGuard([this] {
          if (m_fan) {
            m_fan->setDeferredSettingsPersistence(false);
          }
        });
        if (m_fan) {
          m_fan->setDeferredSettingsPersistence(true);
        }
        const auto res = handleSetFanMode(caller, QString(), next);
        persistAndFinishMutation(
            caller, call, QStringLiteral("fan.set_mode"), target,
            PolicyDomain::Fan, res,
            [this, call, next,
             current](const RoControl::ControlResult &finalRes) {
              const QString applied =
                  finalRes.isOk() ? next : (m_fan ? m_fan->fanMode() : current);
              m_bus.send(call.createReply(applied));
            });
      },
      [this](const RoControl::DBusCaller &, const QDBusMessage &call,
             RoControl::ControlResultCode, const QString &) {
        const QString current =
            m_fan ? m_fan->fanMode() : QStringLiteral("auto");
        m_bus.send(call.createReply(current));
      });
  return dispatched ? QString{} : fallback;
}

void RoControlDBusService::recordAudit(const RoControl::DBusCaller &caller,
                                       const QString &action,
                                       const QString &target,
                                       RoControl::ControlResultCode code,
                                       const QString &detail) {
  RoControl::AuditRecord rec;
  rec.timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  rec.action = sanitizeAuditField(action, kMaxAuditActionLength);
  const bool unknownFan = action.startsWith(QLatin1String("fan.")) &&
                          (!m_fan || !m_fan->isValidDeviceTarget(target));
  const bool unknownPower = action.startsWith(QLatin1String("power.")) &&
                            (!m_power || !m_power->isValidDeviceTarget(target));
  rec.target = unknownFan || unknownPower ? QStringLiteral("invalid_target")
                                          : sanitizeAuditTarget(target);
  rec.caller =
      caller.isValid() ? caller.sender() : QStringLiteral("unverified");
  rec.code = code;
  rec.detail = sanitizeAuditField(detail, kMaxAuditDetailLength);

  m_auditLog.append(rec);
  while (m_auditLog.size() > kMaxAuditEntries) {
    m_auditLog.removeFirst();
  }

  emit auditEventBroadcast(QString::fromUtf8(
      QJsonDocument(rec.toJsonObject()).toJson(QJsonDocument::Compact)));
}

void RoControlDBusService::emitFanState() {
  if (!m_fan) {
    return;
  }
  const QString stateJson = QString::fromUtf8(
      QJsonDocument(m_fan->toStateJson()).toJson(QJsonDocument::Compact));
  emit fanStateBroadcast(m_fan->primaryDeviceId(), stateJson);
}

void RoControlDBusService::emitPowerState() {
  if (!m_power) {
    return;
  }
  const QString stateJson = QString::fromUtf8(
      QJsonDocument(m_power->toStateJson()).toJson(QJsonDocument::Compact));
  emit powerStateBroadcast(m_power->primaryDeviceId(), stateJson);
}

bool RoControlDBusService::handleSelectGpu(int index) {
  using Code = RoControl::ControlResultCode;
  const auto caller = externalCaller();
  const auto uuid = m_gpu ? m_gpu->gpuUuidForIndex(index) : QString();
  const auto target = uuid.isEmpty() ? QString::number(index) : uuid;
  if (!caller.isValid() || m_gpuSelection || m_gpuInventoryPending) {
    recordAudit(caller, QStringLiteral("gpu.select"), target,
                caller.isValid() ? Code::Busy : Code::Unauthorized,
                caller.isValid() ? QStringLiteral("GPU selection is busy.")
                                 : QStringLiteral("Unverified D-Bus caller."));
    return false;
  }

  auto *request = new GpuSelection(this);
  m_gpuSelection = request;
  request->caller = caller;
  request->call = message();
  request->call.setDelayedReply(true);
  request->index = index;
  request->uuid = uuid;
  request->target = target;
  auto *disconnect = new QDBusServiceWatcher(
      caller.sender(), m_bus, QDBusServiceWatcher::WatchForUnregistration,
      request);
  connect(disconnect, &QDBusServiceWatcher::serviceUnregistered, request,
          [this, request] {
            if (m_gpuSelection == request) {
              finishGpuSelection(Code::Unauthorized,
                                 QStringLiteral("D-Bus caller disconnected."));
            }
          });
  QTimer::singleShot(request->deadline.remainingTime(), Qt::PreciseTimer,
                     request, [this, request] {
                       if (m_gpuSelection == request) {
                         finishGpuSelection(
                             Code::ServiceUnavailable,
                             QStringLiteral("GPU selection timed out."));
                       }
                     });
  m_authorizer.authorizeAsync(
      caller, QString::fromLatin1(RoControl::kPolkitActionManageFan),
      request->cancellationId, request,
      [this, request] { return isGpuSelectionActive(request); },
      [this, request](const RoControl::AuthorizationDecision &decision) {
        if (!isGpuSelectionActive(request)) {
          return;
        }
        request->authorizing = false;
        if (!decision.authorized) {
          finishGpuSelection(Code::Unauthorized, decision.reason);
          return;
        }
        if (request->uuid.isEmpty()) {
          finishGpuSelection(
              Code::InvalidTarget,
              QStringLiteral("GPU selection target is unavailable."));
          return;
        }
        probeGpuSelection(request);
      });
  return false; // Qt sends the delayed bool reply explicitly.
}

bool RoControlDBusService::isGpuSelectionActive(
    const GpuSelection *request) const {
  return request && m_gpuSelection == request &&
         !request->deadline.hasExpired();
}

void RoControlDBusService::probeGpuSelection(GpuSelection *request) {
  m_gpuInventoryPending = true;
  auto *probe = new QFutureWatcher<QVariantList>(this);
  connect(probe, &QFutureWatcher<QVariantList>::finished, this,
          [this, probe, request = QPointer(request)] {
            const auto inventory = probe->result();
            probe->deleteLater();
            m_gpuInventoryPending = false;
            if (isGpuSelectionActive(request)) {
              verifyGpuSelectionCaller(request, inventory);
            }
          });
  // A slow inventory process must leave a worker available for thermal samples,
  // even when Qt's global pool has only one worker.
  static QThreadPool inventoryPool;
  probe->setFuture(QtConcurrent::run(
      &inventoryPool, &GpuMonitor::probeGpuDevices, request->cancelProbe));
}

void RoControlDBusService::verifyGpuSelectionCaller(
    GpuSelection *request, const QVariantList &inventory) {
  auto owner = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.DBus"),
      QStringLiteral("/org/freedesktop/DBus"),
      QStringLiteral("org.freedesktop.DBus"), QStringLiteral("NameHasOwner"));
  owner << request->caller.sender();
  auto *check =
      new QDBusPendingCallWatcher(m_bus.asyncCall(owner, 2000), request);
  connect(check, &QDBusPendingCallWatcher::finished, request,
          [this, check, request, inventory] {
            const QDBusPendingReply<bool> reply = *check;
            check->deleteLater();
            if (!isGpuSelectionActive(request)) {
              return;
            }
            if (reply.isError() || !reply.value()) {
              finishGpuSelection(
                  RoControl::ControlResultCode::Unauthorized,
                  QStringLiteral("D-Bus caller is no longer available."));
              return;
            }
            applyGpuSelection(*request, inventory);
          });
}

void RoControlDBusService::applyGpuSelection(const GpuSelection &request,
                                             const QVariantList &inventory) {
  using Code = RoControl::ControlResultCode;
  using Selection = GpuMonitor::SelectionResult;
  const auto result =
      m_gpu ? m_gpu->selectPresentGpu(request.index, request.uuid, inventory)
            : Selection::InvalidTarget;
  switch (result) {
  case Selection::Applied:
    finishGpuSelection(Code::Ok, {});
    break;
  case Selection::InvalidTarget:
    finishGpuSelection(Code::InvalidTarget,
                       QStringLiteral("GPU selection target is unavailable."));
    break;
  case Selection::SettingsError:
    finishGpuSelection(
        Code::ProviderError,
        QStringLiteral("GPU selection could not be saved atomically."));
    break;
  }
}

void RoControlDBusService::finishGpuSelection(RoControl::ControlResultCode code,
                                              const QString &detail) {
  auto *request = std::exchange(m_gpuSelection, nullptr);
  if (!request) {
    return;
  }
  request->cancelProbe->store(true, std::memory_order_relaxed);
  if (request->authorizing) {
    m_authorizer.cancel(request->caller, request->cancellationId);
  }
  recordAudit(request->caller, QStringLiteral("gpu.select"), request->target,
              code, detail);
  m_bus.send(
      request->call.createReply(code == RoControl::ControlResultCode::Ok));
  request->deleteLater();
  startUnusedTimer();
}

RoControl::ControlResult RoControlDBusService::handleGetFanCapabilities(
    const RoControl::DBusCaller &caller, const QString &deviceId) {
  Q_UNUSED(caller);
  RoControl::ControlResult result;
  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.deviceId = deviceId;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    return result;
  }
  result.code = RoControl::ControlResultCode::Ok;
  result.deviceId = m_fan->resolveDeviceId(deviceId);
  result.data = m_fan->toCapabilitiesJson();
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleGetFanStatus(const RoControl::DBusCaller &caller,
                                         const QString &deviceId) {
  Q_UNUSED(caller);
  RoControl::ControlResult result;
  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.deviceId = deviceId;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    return result;
  }
  result.code = RoControl::ControlResultCode::Ok;
  result.deviceId = m_fan->resolveDeviceId(deviceId);
  result.appliedValue = m_fan->appliedMode();
  result.data = m_fan->toStateJson();
  if (m_gpu) {
    auto timing = m_gpu->samplingDiagnostics();
    timing.insert("daemon", true);
    result.data.insert("samplingDiagnostics",
                       QJsonObject::fromVariantMap(timing));
  }
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleSetFanMode(const RoControl::DBusCaller &caller,
                                       const QString &deviceId,
                                       const QString &mode) {
  RoControl::ControlResult result;
  const QString normalizedMode = mode.trimmed().toLower();
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;
  result.requestedValue = normalizedMode;

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    return result;
  }
  if (!isValidFanModeName(normalizedMode)) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message = QStringLiteral("Invalid fan mode '%1'.").arg(mode);
    recordAudit(caller, QStringLiteral("fan.set_mode"), target, result.code,
                QStringLiteral("Invalid fan mode."));
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.set_mode"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) ||
      (normalizedMode != QStringLiteral("auto") &&
       !m_fan->controlSupported())) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.appliedValue = m_fan->appliedMode();
    result.data = m_fan->toStateJson();
    result.message =
        QStringLiteral(
            "Fan control is unsupported or read-only on target '%1'.")
            .arg(target);
    recordAudit(caller, QStringLiteral("fan.set_mode"), target, result.code,
                result.message);
    return result;
  }
  if (m_fan->safetyOverrideActive()) {
    result.code = RoControl::ControlResultCode::ThermalOverrideActive;
    result.appliedValue = QStringLiteral("safety_override");
    result.data = m_fan->toStateJson();
    result.message =
        m_fan->gpuTemperatureValid()
            ? QStringLiteral("Thermal safety override is active. "
                             "Fan mode changes are blocked.")
            : QStringLiteral("Thermal safety override retained "
                             "while GPU temperature is unavailable.");
    recordAudit(caller, QStringLiteral("fan.set_mode"), target, result.code,
                result.message);
    return result;
  }

  if (!m_fan->gpuTemperatureValid() &&
      normalizedMode != QStringLiteral("auto")) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral(
        "GPU temperature unavailable for the fan control target.");
    recordAudit(caller, QStringLiteral("fan.set_mode"), target, result.code,
                result.message);
    return result;
  }

  DeviceLockGuard lock(m_busyDevices, target);
  if (!lock.acquired) {
    result.code = RoControl::ControlResultCode::Busy;
    result.message =
        QStringLiteral("Another fan operation is in progress for '%1'.")
            .arg(target);
    recordAudit(caller, QStringLiteral("fan.set_mode"), target, result.code,
                result.message);
    return result;
  }

  const bool appliedOk = m_fan->applyRequestedPolicy(normalizedMode);

  result.appliedValue = m_fan->appliedMode();
  result.data = m_fan->toStateJson();

  if (!appliedOk) {
    result.code = RoControl::ControlResultCode::ProviderError;
    result.message =
        m_fan->statusMessage().isEmpty()
            ? QStringLiteral("Hardware provider failed to apply fan mode.")
            : m_fan->statusMessage();
    recordAudit(caller, QStringLiteral("fan.set_mode"), target, result.code,
                result.message);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  if (result.appliedValue != normalizedMode) {
    result.message =
        QStringLiteral(
            "Requested fan mode '%1', hardware readback reported '%2'.")
            .arg(normalizedMode, result.appliedValue);
  } else {
    result.message =
        QStringLiteral("Fan mode set to '%1'.").arg(normalizedMode);
  }
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleSetFanSpeed(const RoControl::DBusCaller &caller,
                                        const QString &deviceId, int percent) {
  RoControl::ControlResult result;
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;
  result.requestedValue = QString::number(percent);

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    return result;
  }
  if (percent < 0 || percent > 100) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message =
        QStringLiteral("Fan speed %1% is out of range (0..100).").arg(percent);
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.set_speed"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) || !m_fan->controlSupported()) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_fan->toStateJson();
    result.message =
        QStringLiteral(
            "Fan speed control is unsupported or read-only on target '%1'.")
            .arg(target);
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }
  if (percent < m_fan->minFanSpeedPercent()) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.data = m_fan->toStateJson();
    result.message =
        QStringLiteral("The lowest fan speed that this card accepts is %1%.")
            .arg(m_fan->minFanSpeedPercent());
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }
  if (m_fan->safetyOverrideActive()) {
    result.code = RoControl::ControlResultCode::ThermalOverrideActive;
    result.appliedValue = QStringLiteral("100");
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral(
        "Thermal safety override is active; manual speed changes are blocked.");
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }

  if (!m_fan->gpuTemperatureValid()) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral(
        "GPU temperature unavailable for the fan control target.");
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }

  DeviceLockGuard lock(m_busyDevices, target);
  if (!lock.acquired) {
    result.code = RoControl::ControlResultCode::Busy;
    result.message =
        QStringLiteral("Another fan operation is in progress for '%1'.")
            .arg(target);
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }

  const bool appliedOk =
      m_fan->applyRequestedPolicy(QStringLiteral("manual"), percent);

  result.appliedValue = QString::number(m_fan->appliedSpeedPercent());
  result.data = m_fan->toStateJson();

  if (!appliedOk) {
    result.code = RoControl::ControlResultCode::ProviderError;
    result.message =
        m_fan->statusMessage().isEmpty()
            ? QStringLiteral("Hardware provider failed to apply manual fan "
                             "speed.")
            : m_fan->statusMessage();
    recordAudit(caller, QStringLiteral("fan.set_speed"), target, result.code,
                result.message);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  result.message = QStringLiteral("Fan speed set to %1% (manual mode).")
                       .arg(m_fan->appliedSpeedPercent());
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleSetFanCurve(const RoControl::DBusCaller &caller,
                                        const QString &deviceId,
                                        const QString &curveJson) {
  RoControl::ControlResult result;
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    recordAudit(caller, QStringLiteral("fan.set_curve"),
                QStringLiteral("fan_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.set_curve"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) || !m_fan->controlSupported()) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral("Fan curve control is unsupported.");
    recordAudit(caller, QStringLiteral("fan.set_curve"), target, result.code,
                result.message);
    return result;
  }

  const QByteArray utf8Curve = curveJson.toUtf8();
  if (utf8Curve.size() > kMaxFanCurveJsonBytes) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message =
        QStringLiteral("Fan curve JSON payload exceeds maximum allowed size.");
    recordAudit(caller, QStringLiteral("fan.set_curve"), target, result.code,
                result.message);
    return result;
  }

  QJsonParseError err;
  const QJsonDocument doc = QJsonDocument::fromJson(utf8Curve, &err);
  if (err.error != QJsonParseError::NoError || !doc.isArray()) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message = QStringLiteral("Invalid fan curve JSON array.");
    recordAudit(caller, QStringLiteral("fan.set_curve"), target, result.code,
                result.message);
    return result;
  }

  QVector<FanCurvePoint> pts;
  for (const QJsonValue &val : doc.array()) {
    if (!val.isObject()) {
      result.code = RoControl::ControlResultCode::InvalidArgument;
      result.message = QStringLiteral("Curve point must be an object.");
      recordAudit(caller, QStringLiteral("fan.set_curve"), target, result.code,
                  result.message);
      return result;
    }
    const QJsonObject obj = val.toObject();
    pts.append({obj.value(QStringLiteral("temp")).toInt(-1),
                obj.value(QStringLiteral("speed")).toInt(-1)});
  }

  if (!m_fan->setCustomCurvePoints(pts)) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message = QStringLiteral("Fan curve requires 2..8 points with temp "
                                    "20..100 C and speed 0..100%.");
    recordAudit(caller, QStringLiteral("fan.set_curve"), target, result.code,
                result.message);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  result.data = m_fan->toStateJson();
  result.message = QStringLiteral("Fan curve updated.");
  return result;
}

RoControl::ControlResult RoControlDBusService::handleApplyFanCurvePreset(
    const RoControl::DBusCaller &caller, const QString &deviceId,
    const QString &presetName) {
  RoControl::ControlResult result;
  const QString normalizedPreset = presetName.trimmed().toLower();
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;
  result.requestedValue = normalizedPreset;

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    recordAudit(caller, QStringLiteral("fan.apply_curve_preset"),
                QStringLiteral("fan_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.apply_curve_preset"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (!FanController::isValidCurvePresetName(normalizedPreset)) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message =
        QStringLiteral("Invalid fan curve preset '%1'.").arg(presetName);
    recordAudit(caller, QStringLiteral("fan.apply_curve_preset"), target,
                result.code, QStringLiteral("Invalid fan curve preset."));
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) || !m_fan->controlSupported()) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral("Fan curve preset control is unsupported.");
    recordAudit(caller, QStringLiteral("fan.apply_curve_preset"), target,
                result.code, result.message);
    return result;
  }

  if (!m_fan->applyCurvePreset(normalizedPreset)) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message =
        QStringLiteral("Invalid fan curve preset '%1'.").arg(presetName);
    recordAudit(caller, QStringLiteral("fan.apply_curve_preset"), target,
                result.code, QStringLiteral("Invalid fan curve preset."));
    return result;
  }
  result.code = RoControl::ControlResultCode::Ok;
  result.appliedValue = normalizedPreset;
  result.data = m_fan->toStateJson();
  result.message =
      QStringLiteral("Fan curve preset '%1' applied.").arg(normalizedPreset);
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleResetFanCurve(const RoControl::DBusCaller &caller,
                                          const QString &deviceId) {
  RoControl::ControlResult result;
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    recordAudit(caller, QStringLiteral("fan.reset_curve"),
                QStringLiteral("fan_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.reset_curve"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) || !m_fan->controlSupported()) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral("Fan curve reset is unsupported.");
    recordAudit(caller, QStringLiteral("fan.reset_curve"), target, result.code,
                result.message);
    return result;
  }

  m_fan->resetCustomCurve();
  result.code = RoControl::ControlResultCode::Ok;
  result.data = m_fan->toStateJson();
  result.message = QStringLiteral("Fan curve reset to default.");
  return result;
}

RoControl::ControlResult RoControlDBusService::handleSetFanSmoothing(
    const RoControl::DBusCaller &caller, const QString &deviceId, bool enabled,
    int rampUp, int rampDown, int hysteresis) {
  RoControl::ControlResult result;
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    recordAudit(caller, QStringLiteral("fan.set_smoothing"),
                QStringLiteral("fan_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.set_smoothing"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (rampUp < 0 || rampUp > 100 || rampDown < 0 || rampDown > 100 ||
      hysteresis < -1 || hysteresis > 15) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message = QStringLiteral("Fan smoothing parameters out of range.");
    recordAudit(caller, QStringLiteral("fan.set_smoothing"), target,
                result.code, result.message);
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) || !m_fan->controlSupported()) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_fan->toStateJson();
    result.message = QStringLiteral("Fan smoothing control is unsupported.");
    recordAudit(caller, QStringLiteral("fan.set_smoothing"), target,
                result.code, result.message);
    return result;
  }

  m_fan->setSmoothingSettings(enabled, rampUp, rampDown, hysteresis);

  result.code = RoControl::ControlResultCode::Ok;
  result.data = m_fan->toStateJson();
  result.message =
      QStringLiteral("Fan smoothing %1 (RampUp: %2%/s, RampDown: %3%/s, "
                     "Hysteresis: %4 C).")
          .arg(enabled ? QStringLiteral("enabled") : QStringLiteral("disabled"))
          .arg(m_fan->rampUpRatePercent())
          .arg(m_fan->rampDownRatePercent())
          .arg(m_fan->hysteresisTempC());
  return result;
}

RoControl::ControlResult RoControlDBusService::handleSetThermalThreshold(
    const RoControl::DBusCaller &caller, const QString &deviceId, int tempC) {
  RoControl::ControlResult result;
  const QString target =
      m_fan ? m_fan->resolveDeviceId(deviceId) : deviceId.trimmed();
  result.deviceId = target;

  if (!m_fan) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Fan controller is not initialized.");
    recordAudit(caller, QStringLiteral("fan.set_thermal_threshold"),
                QStringLiteral("fan_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (tempC < 50 || tempC > 105) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message =
        QStringLiteral("Thermal threshold %1 C is out of range (50..105).")
            .arg(tempC);
    recordAudit(caller, QStringLiteral("fan.set_thermal_threshold"), target,
                result.code,
                QStringLiteral("Thermal threshold out of range (50..105)."));
    return result;
  }
  if (!m_fan->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown fan device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("fan.set_thermal_threshold"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown fan device target."));
    return result;
  }
  if (!m_fan->isPrimaryControlTarget(deviceId) || !m_fan->controlSupported()) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_fan->toStateJson();
    result.message =
        QStringLiteral("Thermal threshold control is unsupported.");
    recordAudit(caller, QStringLiteral("fan.set_thermal_threshold"), target,
                result.code, result.message);
    return result;
  }

  m_fan->setThermalThresholdC(tempC);
  result.code = RoControl::ControlResultCode::Ok;
  result.appliedValue = QString::number(m_fan->thermalThresholdC());
  result.data = m_fan->toStateJson();
  result.message = QStringLiteral("Thermal threshold set to %1 C.").arg(tempC);
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleResetFanToAuto(const RoControl::DBusCaller &caller,
                                           const QString &deviceId) {
  return handleSetFanMode(caller, deviceId, QStringLiteral("auto"));
}

RoControl::ControlResult
RoControlDBusService::handleGetPowerStatus(const RoControl::DBusCaller &caller,
                                           const QString &deviceId) {
  Q_UNUSED(caller);
  RoControl::ControlResult result;
  if (!m_power) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Power controller is not initialized.");
    return result;
  }
  if (!m_power->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.deviceId = deviceId;
    result.message =
        QStringLiteral("Unknown power device target '%1'.").arg(deviceId);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  result.deviceId = m_power->primaryDeviceId();
  result.data = m_power->toStateJson();
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleSetPowerLimit(const RoControl::DBusCaller &caller,
                                          const QString &deviceId,
                                          double watts) {
  RoControl::ControlResult result;
  const QString target =
      m_power ? m_power->primaryDeviceId() : deviceId.trimmed();
  result.deviceId = target;
  result.requestedValue = std::isfinite(watts) ? QString::number(watts, 'f', 1)
                                               : QStringLiteral("non-finite");

  if (!m_power) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Power controller is not initialized.");
    recordAudit(caller, QStringLiteral("power.set_limit"),
                QStringLiteral("power_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_power->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown power device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("power.set_limit"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown power device target."));
    return result;
  }
  if (!std::isfinite(watts) || watts <= 0.0 || watts > 2000.0) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message =
        std::isfinite(watts)
            ? QStringLiteral("Invalid power limit %1 W.").arg(watts, 0, 'f', 1)
            : QStringLiteral("Invalid non-finite power limit.");
    recordAudit(caller, QStringLiteral("power.set_limit"), target, result.code,
                QStringLiteral("Power limit out of allowed bounds."));
    return result;
  }

  const bool isMock =
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY");
  if (!m_power->controlSupported() && !isMock) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_power->toStateJson();
    result.message = QStringLiteral(
        "GPU power control is unsupported or read-only on this hardware.");
    recordAudit(caller, QStringLiteral("power.set_limit"), target, result.code,
                result.message);
    return result;
  }

  DeviceLockGuard lock(m_busyDevices, QStringLiteral("power:") + target);
  if (!lock.acquired) {
    result.code = RoControl::ControlResultCode::Busy;
    result.message = QStringLiteral("Another power operation is in progress.");
    recordAudit(caller, QStringLiteral("power.set_limit"), target, result.code,
                result.message);
    return result;
  }

  if (!m_power->setPowerLimit(watts)) {
    result.code = RoControl::ControlResultCode::ProviderError;
    result.message = m_power->statusMessage();
    result.data = m_power->toStateJson();
    recordAudit(caller, QStringLiteral("power.set_limit"), target, result.code,
                result.message);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  result.appliedValue = QString::number(m_power->powerLimitW(), 'f', 1);
  result.data = m_power->toStateJson();
  result.message = m_power->statusMessage();
  return result;
}

void RoControlDBusService::handleSetPowerPreset(
    const RoControl::DBusCaller &caller, const QDBusMessage &call,
    const QString &deviceId, const QString &preset, const QString &target,
    const QString &action) {
  RoControl::ControlResult result;
  const QString normalized = preset.trimmed().toLower();
  result.deviceId = target;
  result.requestedValue = normalized;
  const auto reject = [&](RoControl::ControlResultCode code,
                          const QString &message) {
    result.code = code;
    result.message = message;
    recordAudit(caller, action, target, code, message);
    m_bus.send(call.createReply(result.toJsonString()));
  };
  if (!m_power) {
    reject(RoControl::ControlResultCode::ServiceUnavailable,
           QStringLiteral("Power controller is not initialized."));
    return;
  }
  if (!m_power->isValidDeviceTarget(deviceId)) {
    reject(RoControl::ControlResultCode::InvalidTarget,
           QStringLiteral("Unknown power device target."));
    return;
  }
  if (!isValidPowerPresetName(normalized)) {
    reject(RoControl::ControlResultCode::InvalidArgument,
           QStringLiteral("Invalid power preset."));
    return;
  }
  if (m_powerPresetInFlight) {
    reject(RoControl::ControlResultCode::Busy,
           QStringLiteral("Another profile operation is in progress."));
    return;
  }

  m_powerPresetInFlight = true;
  m_power->applyPowerPresetAsync(
      normalized, [this, caller, call, action, target,
                   result = std::move(result)](bool ok) mutable {
        result.data = m_power->toStateJson();
        result.message = m_power->statusMessage();
        const auto operation = result.data.value("profileOperation").toObject();
        result.code = ok ? RoControl::ControlResultCode::Ok
                      : operation.value("result").toString() == "unsupported"
                          ? RoControl::ControlResultCode::Unsupported
                          : RoControl::ControlResultCode::ProviderError;
        result.appliedValue = operation.value("appliedProfile").toString();
        if (!ok)
          recordAudit(caller, action, target, result.code, result.message);
        persistAndFinishMutation(
            caller, call, action, target, PolicyDomain::Power, result,
            [this, call](const RoControl::ControlResult &finalResult) {
              m_powerPresetInFlight = false;
              m_bus.send(call.createReply(finalResult.toJsonString()));
            });
      });
}

RoControl::ControlResult RoControlDBusService::handleSetPersistenceMode(
    const RoControl::DBusCaller &caller, const QString &deviceId,
    bool enabled) {
  RoControl::ControlResult result;
  const QString target =
      m_power ? m_power->primaryDeviceId() : deviceId.trimmed();
  result.deviceId = target;
  result.requestedValue = enabled ? QStringLiteral("1") : QStringLiteral("0");

  if (!m_power) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Power controller is not initialized.");
    recordAudit(caller, QStringLiteral("power.set_persistence"),
                QStringLiteral("power_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_power->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown power device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("power.set_persistence"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown power device target."));
    return result;
  }

  if (!m_power->setPersistenceMode(enabled)) {
    result.code = RoControl::ControlResultCode::ProviderError;
    result.message = m_power->statusMessage();
    result.data = m_power->toStateJson();
    recordAudit(caller, QStringLiteral("power.set_persistence"), target,
                result.code, result.message);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  result.appliedValue = m_power->persistenceModeEnabled() ? QStringLiteral("1")
                                                          : QStringLiteral("0");
  result.data = m_power->toStateJson();
  result.message = m_power->statusMessage();
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleSetClockOffsets(const RoControl::DBusCaller &caller,
                                            const QString &deviceId,
                                            int coreMhz, int memMhz) {
  RoControl::ControlResult result;
  const QString target =
      m_power ? m_power->primaryDeviceId() : deviceId.trimmed();
  result.deviceId = target;
  result.requestedValue = QStringLiteral("%1:%2").arg(coreMhz).arg(memMhz);

  if (!m_power) {
    result.code = RoControl::ControlResultCode::ServiceUnavailable;
    result.message = QStringLiteral("Power controller is not initialized.");
    recordAudit(caller, QStringLiteral("power.set_clocks"),
                QStringLiteral("power_uninitialized"), result.code,
                result.message);
    return result;
  }
  if (!m_power->isValidDeviceTarget(deviceId)) {
    result.code = RoControl::ControlResultCode::InvalidTarget;
    result.message =
        QStringLiteral("Unknown power device target '%1'.").arg(deviceId);
    recordAudit(caller, QStringLiteral("power.set_clocks"),
                QStringLiteral("invalid_target"), result.code,
                QStringLiteral("Unknown power device target."));
    return result;
  }
  if (!m_power->clockOffsetSupported()) {
    // The card may have slept until now.
    m_power->readClockOffsets(true);
  }
  if (const QString refusal = m_power->clockOffsetRefusal(coreMhz, memMhz);
      !refusal.isEmpty()) {
    result.code = RoControl::ControlResultCode::InvalidArgument;
    result.message = refusal;
    recordAudit(caller, QStringLiteral("power.set_clocks"), target, result.code,
                result.message);
    return result;
  }

  const bool isMock =
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_POWER_CONTROL") ||
      qEnvironmentVariableIsSet("RO_CONTROL_MOCK_FAN_CAPABILITY");
  if (!m_power->clockOffsetSupported() && !isMock) {
    result.code = RoControl::ControlResultCode::Unsupported;
    result.data = m_power->toStateJson();
    result.message =
        QStringLiteral("GPU clock control is unsupported or read-only.");
    recordAudit(caller, QStringLiteral("power.set_clocks"), target, result.code,
                result.message);
    return result;
  }

  if (!m_power->setClockOffsets(coreMhz, memMhz)) {
    result.code = RoControl::ControlResultCode::ProviderError;
    result.message = m_power->statusMessage();
    result.data = m_power->toStateJson();
    recordAudit(caller, QStringLiteral("power.set_clocks"), target, result.code,
                result.message);
    return result;
  }

  result.code = RoControl::ControlResultCode::Ok;
  result.appliedValue = QStringLiteral("%1:%2")
                            .arg(m_power->coreClockOffsetMHz())
                            .arg(m_power->memoryClockOffsetMHz());
  result.data = m_power->toStateJson();
  result.message = m_power->statusMessage();
  return result;
}

RoControl::ControlResult
RoControlDBusService::handleGetAuditLog(const RoControl::DBusCaller &caller,
                                        int limit) {
  Q_UNUSED(caller);
  RoControl::ControlResult result;

  const int clampedLimit =
      std::clamp(limit <= 0 ? 50 : limit, 1, kMaxAuditEntries);
  QJsonArray entries;
  const int start =
      std::max(0, static_cast<int>(m_auditLog.size()) - clampedLimit);
  for (int i = start; i < m_auditLog.size(); ++i) {
    entries.append(m_auditLog.at(i).toJsonObject());
  }

  QJsonObject data;
  data.insert(QStringLiteral("entries"), entries);
  data.insert(QStringLiteral("count"), entries.size());

  result.code = RoControl::ControlResultCode::Ok;
  result.data = data;
  return result;
}

// ─── RoControlSessionBridge ──────────────────────────────────────────────────

RoControlSessionBridge::RoControlSessionBridge(RoControl::ControlClient *client,
                                               QObject *parent)
    : QObject(parent), m_client(client),
      m_sessionBus(QDBusConnection::sessionBus()),
      m_serviceName(RoControl::resolvedDBusServiceName()) {
  if (m_client) {
    connect(m_client, &RoControl::ControlClient::thermalAlertReceived, this,
            &RoControlSessionBridge::ThermalAlert);
    connect(m_client, &RoControl::ControlClient::fanStateChanged, this,
            [this](const QString &, const QJsonObject &) {
              emit TelemetryUpdated();
            });
    // The service only runs, and only measures the graphics card, for clients
    // that read from it. Without these reads there would be no heat alerts.
    const auto read = [this] {
      m_client->getFanStatusAsync({}, this,
                                  [](const RoControl::ControlResult &) {});
    };
    auto *reads = new QTimer(this);
    connect(reads, &QTimer::timeout, this, [this, read] {
      if (m_client->isServiceAvailable()) {
        read();
      }
    });
    reads->start(kSlowSampleMs);
    // Only this one starts the service. If someone stops it, it stays stopped.
    read();
  }

  if (!m_sessionBus.isConnected()) {
    m_lastError = QStringLiteral("Session D-Bus connection failed: %1")
                      .arg(m_sessionBus.lastError().message());
    return;
  }

  const bool objOk = m_sessionBus.registerObject(
      QString::fromLatin1(RoControl::kDBusObjectPath), this,
      QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
  if (!objOk) {
    m_lastError = QStringLiteral("Failed to register session bridge object: %1")
                      .arg(m_sessionBus.lastError().message());
    return;
  }

  m_registered = m_sessionBus.registerService(m_serviceName);
  if (!m_registered) {
    m_lastError =
        QStringLiteral("Failed to acquire session service name '%1': %2")
            .arg(m_serviceName, m_sessionBus.lastError().message());
    m_sessionBus.unregisterObject(
        QString::fromLatin1(RoControl::kDBusObjectPath));
  }
}

RoControlSessionBridge::~RoControlSessionBridge() {
  if (m_registered) {
    m_sessionBus.unregisterObject(
        QString::fromLatin1(RoControl::kDBusObjectPath));
    m_sessionBus.unregisterService(m_serviceName);
    m_registered = false;
  }
}

bool RoControlSessionBridge::isRegistered() const { return m_registered; }

QString RoControlSessionBridge::lastError() const { return m_lastError; }

bool RoControlSessionBridge::verifySessionCaller(QString *reason) const {
  if (!calledFromDBus() || !connection().isConnected() ||
      connection().name() != m_sessionBus.name() ||
      message().type() != QDBusMessage::MethodCallMessage) {
    if (reason) {
      *reason = QStringLiteral("Unverified session D-Bus caller.");
    }
    return false;
  }
  const QString sender = message().service();
  if (!RoControl::DBusCaller::isUniqueBusName(sender)) {
    if (reason) {
      *reason = QStringLiteral("Invalid session D-Bus caller identity.");
    }
    return false;
  }
  if (!connection().interface()) {
    if (reason) {
      *reason = QStringLiteral("Session D-Bus credentials unavailable.");
    }
    return false;
  }
  const auto uidReply = connection().interface()->serviceUid(sender);
  if (!uidReply.isValid()) {
    if (reason) {
      *reason = QStringLiteral("Session D-Bus caller UID unavailable.");
    }
    return false;
  }
#ifdef Q_OS_LINUX
  if (uidReply.value() != static_cast<uint>(::getuid())) {
    if (reason) {
      *reason = QStringLiteral("Session D-Bus caller UID mismatch.");
    }
    return false;
  }
#endif
  return true;
}

void RoControlSessionBridge::rejectPrivilegedBridgeCall(
    const QString &operation) const {
  if (calledFromDBus()) {
    sendErrorReply(
        QDBusError::AccessDenied,
        QStringLiteral(
            "Privileged write operation '%1' is disabled on the legacy session "
            "bridge. Call io.github.ProjectRoASD.rocontrol.Control1 on the "
            "system bus directly.")
            .arg(operation));
  }
}

QString RoControlSessionBridge::GetTelemetry() {
  QString reason;
  if (!verifySessionCaller(&reason)) {
    if (calledFromDBus()) {
      sendErrorReply(QDBusError::AccessDenied, reason);
    }
    return {};
  }
  QJsonObject root;
  root.insert(QStringLiteral("timestamp"),
              QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
  if (m_client) {
    const auto fanRes = m_client->getFanStatus();
    if (fanRes.isOk()) {
      root.insert(QStringLiteral("fan"), fanRes.data);
    }
    const auto powerRes = m_client->getPowerStatus();
    if (powerRes.isOk()) {
      root.insert(QStringLiteral("power"), powerRes.data);
    }
  }
  return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QString RoControlSessionBridge::GetThermalStatus() {
  QString reason;
  if (!verifySessionCaller(&reason)) {
    if (calledFromDBus()) {
      sendErrorReply(QDBusError::AccessDenied, reason);
    }
    return {};
  }
  QJsonObject root;
  if (m_client) {
    const auto fanRes = m_client->getFanStatus();
    if (fanRes.isOk()) {
      root.insert(QStringLiteral("gpuTemperatureC"),
                  fanRes.data.value(QStringLiteral("gpuTemperatureC")).toInt());
      root.insert(
          QStringLiteral("gpuTemperatureValid"),
          fanRes.data.value(QStringLiteral("gpuTemperatureValid")).toBool());
      root.insert(
          QStringLiteral("gpuTemperatureStatus"),
          fanRes.data.value(QStringLiteral("statusMessage")).toString());
      root.insert(QStringLiteral("fanRpm"),
                  fanRes.data.value(QStringLiteral("fanRpm")).toInt());
      root.insert(
          QStringLiteral("fanSpeedPercent"),
          fanRes.data.value(QStringLiteral("currentFanSpeedPercent")).toInt());
      root.insert(
          QStringLiteral("safetyOverrideActive"),
          fanRes.data.value(QStringLiteral("safetyOverrideActive")).toBool());
    }
  }
  return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool RoControlSessionBridge::SetFanMode(const QString &mode) {
  Q_UNUSED(mode);
  rejectPrivilegedBridgeCall(QStringLiteral("SetFanMode"));
  return false;
}

QString RoControlSessionBridge::CycleFanMode() {
  rejectPrivilegedBridgeCall(QStringLiteral("CycleFanMode"));
  return {};
}

bool RoControlSessionBridge::ApplyFanCurvePreset(const QString &presetName) {
  Q_UNUSED(presetName);
  rejectPrivilegedBridgeCall(QStringLiteral("ApplyFanCurvePreset"));
  return false;
}

QStringList RoControlSessionBridge::GetFanModes() {
  QString reason;
  if (!verifySessionCaller(&reason)) {
    if (calledFromDBus()) {
      sendErrorReply(QDBusError::AccessDenied, reason);
    }
    return {};
  }
  return {QStringLiteral("auto"),     QStringLiteral("silent"),
          QStringLiteral("balanced"), QStringLiteral("performance"),
          QStringLiteral("manual"),   QStringLiteral("custom")};
}

bool RoControlSessionBridge::SetFanSpeed(int percent) {
  Q_UNUSED(percent);
  rejectPrivilegedBridgeCall(QStringLiteral("SetFanSpeed"));
  return false;
}

bool RoControlSessionBridge::SetPowerLimit(double watts) {
  Q_UNUSED(watts);
  rejectPrivilegedBridgeCall(QStringLiteral("SetPowerLimit"));
  return false;
}

bool RoControlSessionBridge::SetPersistenceMode(bool enabled) {
  Q_UNUSED(enabled);
  rejectPrivilegedBridgeCall(QStringLiteral("SetPersistenceMode"));
  return false;
}

bool RoControlSessionBridge::SetClockOffsets(int coreMhz, int memMhz) {
  Q_UNUSED(coreMhz);
  Q_UNUSED(memMhz);
  rejectPrivilegedBridgeCall(QStringLiteral("SetClockOffsets"));
  return false;
}

bool RoControlSessionBridge::SetFanSmoothing(bool enabled, int rampUp,
                                             int rampDown, int hysteresis) {
  Q_UNUSED(enabled);
  Q_UNUSED(rampUp);
  Q_UNUSED(rampDown);
  Q_UNUSED(hysteresis);
  rejectPrivilegedBridgeCall(QStringLiteral("SetFanSmoothing"));
  return false;
}
