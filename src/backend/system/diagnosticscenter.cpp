#include "diagnosticscenter.h"

#include "controltypes.h"
#include "providercontract.h"
#include "services/servicetypes.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSysInfo>

#include <algorithm>
#include <cmath>
#include <limits>

namespace RoControl {
namespace {

using Check = DiagnosticsCenter::Check;
using Severity = DiagnosticsCenter::Severity;
constexpr int MaxRowsPerGroup = 128;

qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

QString severityName(Severity value) {
  switch (value) {
  case Severity::Normal:
    return QStringLiteral("normal");
  case Severity::Informational:
    return QStringLiteral("informational");
  case Severity::Warning:
    return QStringLiteral("warning");
  case Severity::Critical:
    return QStringLiteral("critical");
  case Severity::Unknown:
    return QStringLiteral("unknown");
  }
  return {};
}

bool isIncident(Severity value) {
  return value == Severity::Warning || value == Severity::Critical;
}

Check evidence(const QString &rule, const QString &source, const QString &route,
               const QVariantMap &meta = {}, qint64 freshForMs = 0,
               const QString &subject = {}) {
  Check row;
  row.rule = rule;
  row.source = source;
  row.route = route;
  row.subject = subject;
  const auto status = meta.value("status", "missing").toString();
  const QStringList knownStates{
      "ready",     "missing",      "invalid",       "stale", "unsupported",
      "suspended", "disconnected", "access_denied", "error", "unavailable"};
  row.validity = status == "ready"              ? QStringLiteral("valid")
                 : knownStates.contains(status) ? status
                                                : QStringLiteral("unavailable");
  row.capturedAt = meta.value("capturedAtUtcMs").toLongLong();
  row.generation = meta.value("generation").toULongLong();
  row.freshForMs = freshForMs;
  if (row.capturedAt > 0 && row.freshForMs > 0 &&
      (row.capturedAt > nowMs() ||
       nowMs() - row.capturedAt >= row.freshForMs)) {
    row.validity = "stale";
  }
  return row;
}

QVariantMap observed(const QString &status = QStringLiteral("ready")) {
  return {{"status", status}, {"capturedAtUtcMs", nowMs()}};
}

void readNumbers(Check &row, const QVariantMap &origin,
                 std::initializer_list<const char *> keys) {
  if (row.validity != "valid")
    return;
  for (const auto key : keys) {
    const auto value = origin.value(QLatin1StringView(key));
    if (value.metaType().id() == QMetaType::Bool) {
      row.measurements.insert(QLatin1StringView(key), value);
      continue;
    }
    bool ok = false;
    const double number = value.toDouble(&ok);
    if (ok && std::isfinite(number))
      row.measurements.insert(QLatin1StringView(key), number);
  }
}

void hasMeasurement(Check &row, Severity severity = Severity::Informational) {
  if (row.validity != "valid")
    return;
  if (row.measurements.isEmpty()) {
    row.validity = "unsupported";
    return;
  }
  row.severity = severity;
}

QString enumValue(const QVariant &value,
                  std::initializer_list<const char *> known) {
  const QString str = value.toString();
  for (const auto candidate : known)
    if (str == QLatin1StringView(candidate))
      return str;
  return QStringLiteral("unknown");
}

QString versionPrefix(const QString &value) {
  static const QRegularExpression version(
      QStringLiteral("^[0-9]+(?:\\.[0-9]+){0,3}"));
  return version.match(value).captured(0);
}

} // namespace

QString DiagnosticsCenter::Check::key() const {
  return rule + QLatin1Char(':') + subject;
}

QVariantMap DiagnosticsCenter::Check::fields() const {
  return {{"rule", rule},
          {"source", source},
          {"severity", severityName(severity)},
          {"validity", validity},
          {"verification",
           validity == "valid" ? verification : QStringLiteral("unverified")},
          {"control", control},
          {"measurements", measurements},
          {"capturedAtUtcMs", capturedAt},
          {"generation", generation},
          {"firstSeenUtcMs", firstSeen},
          {"lastSeenUtcMs", lastSeen}};
}

DiagnosticsCenter::DiagnosticsCenter(QObject *parent) : QObject(parent) {
  m_expiry.setSingleShot(true);
  connect(&m_expiry, &QTimer::timeout, this, [this] {
    const auto current = nowMs();
    for (auto &group : m_groups) {
      for (auto &row : group) {
        if (row.freshForMs <= 0 || row.capturedAt <= 0 ||
            row.validity == "stale" ||
            current - row.capturedAt < row.freshForMs)
          continue;
        row.validity = "stale";
        row.severity = Severity::Unknown;
        row.measurements.clear();
        updateEvent(row);
      }
    }
    publish();
    scheduleExpiry();
  });
}

void DiagnosticsCenter::publish() {
  if (m_publishPending)
    return;
  m_publishPending = true;
  QTimer::singleShot(0, this, [this] {
    m_publishPending = false;
    const auto newCounts = counts();
    const auto newThermalState = thermalState();
    if (newCounts != m_lastCounts || newThermalState != m_lastThermalState) {
      m_lastCounts = newCounts;
      m_lastThermalState = newThermalState;
      emit summaryChanged();
    }
    emit changed();
  });
}

void DiagnosticsCenter::scheduleExpiry() {
  qint64 next = std::numeric_limits<int>::max();
  const auto current = nowMs();
  for (const auto &group : std::as_const(m_groups))
    for (const auto &row : group)
      if (row.freshForMs > 0 && row.capturedAt > 0 && row.validity != "stale")
        next = std::min(next, row.capturedAt + row.freshForMs - current);
  if (next == std::numeric_limits<int>::max()) {
    m_expiry.stop();
  } else {
    m_expiry.start(int(std::max<qint64>(1, next)));
  }
}

void DiagnosticsCenter::replace(const QString &group, QList<Check> rows,
                                bool completeInventory) {
  if (rows.size() > MaxRowsPerGroup) {
    rows.resize(MaxRowsPerGroup);
    completeInventory = false;
  }
  const auto &previous = m_groups[group];
  const auto current = nowMs();
  QHash<QString, const Check *> priorChecks;
  QSet<QString> present;
  for (const auto &row : previous)
    priorChecks.insert(row.key(), &row);
  for (auto &row : rows) {
    const auto key = row.key();
    present.insert(key);
    const auto observedAt =
        row.capturedAt > 0 ? std::min(current, row.capturedAt) : current;
    const Check *prior = priorChecks.value(key);
    row.firstSeen = prior ? prior->firstSeen : observedAt;
    row.lastSeen = prior ? std::max(prior->lastSeen, observedAt) : observedAt;
    updateEvent(row);
  }
  for (const auto &row : previous) {
    if (!present.contains(row.key())) {
      if (completeInventory)
        updateEvent(row, true);
      else {
        auto unverified = row;
        unverified.validity = "unavailable";
        unverified.severity = Severity::Unknown;
        updateEvent(unverified);
      }
    }
  }
  m_groups[group] = std::move(rows);
  scheduleExpiry();
  publish();
}

void DiagnosticsCenter::updateEvent(const Check &row, bool removed) {
  auto active = std::find_if(
      m_events.begin(), m_events.end(), [&row](const Event &event) {
        return (event.state == "active" || event.state == "unverified") &&
               event.check.key() == row.key();
      });
  if (!removed && isIncident(row.severity) && row.validity == "valid") {
    if (active == m_events.end()) {
      if (m_events.size() >= MaxEvents) {
        const auto closed = std::find_if(
            m_events.begin(), m_events.end(),
            [](const Event &event) { return event.state != "active"; });
        if (closed != m_events.end())
          m_events.erase(closed);
        else
          m_events.removeFirst();
      }
      auto first = row;
      first.firstSeen = row.lastSeen;
      m_events.append(
          {first, QString::number(++m_nextEventId), QStringLiteral("active")});
    } else {
      auto fresh = row;
      fresh.firstSeen = active->check.firstSeen;
      if (row.severity == Severity::Critical &&
          active->check.severity != Severity::Critical) {
        active->seen = false;
        active->hidden = false;
      }
      active->check = std::move(fresh);
      active->state = "active";
      active->endedAt = 0;
    }
  } else if (active != m_events.end()) {
    const QString state = removed ? QStringLiteral("subject_removed")
                          : row.validity == "valid"
                              ? QStringLiteral("resolved")
                              : QStringLiteral("unverified");
    if (active->state != state)
      active->endedAt = nowMs();
    active->state = state;
  }
}

QVariantList DiagnosticsCenter::checks() const {
  QVariantList values;
  for (auto it = m_groups.cbegin(); it != m_groups.cend(); ++it) {
    for (const auto &row : it.value()) {
      auto fields = row.fields();
      fields.insert("id", row.key());
      fields.insert("category", it.key().section('.', 0, 0));
      fields.insert("subject", row.subject);
      fields.insert("route", row.route);
      fields.insert("localDetails", row.localDetails);
      values.append(fields);
    }
  }
  return values;
}

QVariantList DiagnosticsCenter::events() const {
  QVariantList values;
  for (auto it = m_events.crbegin(); it != m_events.crend(); ++it) {
    auto fields = it->check.fields();
    fields.insert("eventId", it->id);
    fields.insert("subject", it->check.subject);
    fields.insert("route", it->check.route);
    fields.insert("state", it->state);
    fields.insert("endedAtUtcMs", it->endedAt);
    fields.insert("seen", it->seen);
    fields.insert("hidden", it->hidden);
    values.append(fields);
  }
  return values;
}

QVariantMap DiagnosticsCenter::counts() const {
  QVariantMap result{{"normal", 0},
                     {"informational", 0},
                     {"warning", 0},
                     {"critical", 0},
                     {"unknown", 0}};
  for (const auto &group : m_groups)
    for (const auto &row : group) {
      const auto name = severityName(row.severity);
      result[name] = result.value(name).toInt() + 1;
    }
  return result;
}

QString DiagnosticsCenter::thermalState() const {
  const auto overrideCheck = m_groups.value("cooling").value(0);
  const auto cpu = m_groups.value("cpu").value(0);
  const auto gpu = m_groups.value("cooling.policy").value(0);
  if (overrideCheck.severity == Severity::Critical)
    return QStringLiteral("override");
  if (cpu.severity == Severity::Critical || gpu.severity == Severity::Critical)
    return QStringLiteral("critical");
  if (cpu.severity == Severity::Warning || gpu.severity == Severity::Warning)
    return QStringLiteral("warning");
  if (cpu.validity == "valid" || gpu.validity == "valid")
    return QStringLiteral("clear");
  return QStringLiteral("unknown");
}

void DiagnosticsCenter::markSeen(const QString &eventId) {
  for (auto &event : m_events)
    if (event.id == eventId) {
      event.seen = true;
      publish();
      return;
    }
}

void DiagnosticsCenter::setHidden(const QString &eventId, bool hidden) {
  for (auto &event : m_events)
    if (event.id == eventId) {
      event.hidden = hidden;
      publish();
      return;
    }
}

bool DiagnosticsCenter::sustained(const QString &id, const Check &check,
                                  double value, double enter, double exit,
                                  qint64 durationMs) {
  auto &dwell = m_dwell[id];
  if (check.validity != "valid" || !std::isfinite(value) ||
      check.capturedAt <= 0) {
    dwell = {};
    return false;
  }
  if (dwell.sample == check.capturedAt)
    return dwell.active;
  if (check.capturedAt < dwell.sample ||
      check.capturedAt - dwell.sample >= check.freshForMs)
    dwell = {};
  dwell.sample = check.capturedAt;
  if (value < (dwell.active ? exit : enter)) {
    dwell.since = 0;
    dwell.active = false;
  } else {
    if (dwell.since == 0)
      dwell.since = check.capturedAt;
    dwell.active = dwell.sample - dwell.since >= durationMs;
  }
  return dwell.active;
}

void DiagnosticsCenter::cpu(const QVariantMap &metrics, int warning,
                            int critical, int interval) {
  auto temp = evidence("cpu.temperature", "cpu_sensors", "telemetry",
                       metrics.value("temperatureMeta").toMap(), 15000);
  readNumbers(temp, metrics, {"temperatureC"});
  if (temp.validity == "valid" && metrics.contains("temperatureC") &&
      temp.measurements.isEmpty())
    temp.validity = "invalid";
  hasMeasurement(temp, Severity::Normal);
  if (temp.validity == "valid") {
    const auto value = temp.measurements.value("temperatureC").toDouble();
    readNumbers(temp, metrics, {"deviceCriticalC", "deviceMaximumC"});
    const auto deviceCritical =
        temp.measurements.value("deviceCriticalC", critical).toDouble();
    const auto deviceMaximum =
        temp.measurements.value("deviceMaximumC", warning).toDouble();
    const double criticalBoundary = std::min(double(critical), deviceCritical);
    const double warningBoundary =
        deviceMaximum < criticalBoundary
            ? std::min(double(warning), deviceMaximum)
            : double(warning);
    temp.measurements.insert("configuredWarningC", warning);
    temp.measurements.insert("configuredCriticalC", critical);
    const auto previous = m_groups.value("cpu").value(0);
    if (value >= criticalBoundary)
      temp.severity = Severity::Critical;
    else if (value >= warningBoundary ||
             (isIncident(previous.severity) && value >= warningBoundary - 4))
      temp.severity = Severity::Warning;
    temp.verification = temp.measurements.contains("deviceCriticalC") ||
                                temp.measurements.contains("deviceMaximumC")
                            ? "device_sensor_limits_and_policy"
                            : "healthguard_policy";
  }

  auto usage = evidence("cpu.usage", "proc_stat", "telemetry",
                        metrics.value("meta").toMap(), interval * 3LL);
  readNumbers(usage, metrics, {"usagePercent"});
  hasMeasurement(usage);
  if (sustained("cpu.usage", usage,
                usage.measurements.value("usagePercent").toDouble(), 95, 85,
                30000))
    usage.measurements.insert("sustainedHighUsage", true);

  const auto hardware = metrics.value("hardware").toMap();
  auto topology = evidence("cpu.topology", "cpu_sysfs", "hardware",
                           hardware.value("meta").toMap(), 15000);
  readNumbers(topology, hardware,
              {"threadCount", "coreCount", "packageCount", "frequencyMHz",
               "minimumReportedFrequencyMHz", "maximumReportedFrequencyMHz"});
  hasMeasurement(topology);

  auto pressure = evidence("cpu.pressure", "cpu_psi", "telemetry",
                           metrics.value("meta").toMap(), interval * 3LL);
  readNumbers(pressure, metrics.value("pressure").toMap().value("some").toMap(),
              {"avg10Percent", "avg60Percent", "avg300Percent"});
  hasMeasurement(pressure);

  auto throttle = evidence("cpu.throttle", "cpu_thermal_throttle", "telemetry",
                           hardware.value("meta").toMap(), 15000);
  const QVariantMap counters =
      hardware.value("thermalThrottleCounters").toMap();
  if (throttle.validity == "valid" && !counters.isEmpty()) {
    throttle.severity = Severity::Informational;
    throttle.measurements.insert("logicalProcessorsReporting", counters.size());
    const auto previous = m_groups.value("cpu").value(4);
    const auto prior = previous.localDetails.value("counters").toMap();
    const auto snapshotAge = throttle.capturedAt - previous.capturedAt;
    throttle.localDetails.insert("counters", counters);
    if (snapshotAge == 0) {
      const auto recent = previous.measurements.value("counterIncreased");
      if (recent.isValid())
        throttle.measurements.insert("counterIncreased", recent);
    } else if (snapshotAge > 0 && snapshotAge < 15000 &&
               prior.keys() == counters.keys()) {
      bool increased = false;
      bool reset = false;
      for (auto it = counters.cbegin(); it != counters.cend(); ++it) {
        const auto before = prior.value(it.key()).toULongLong();
        increased |= it.value().toULongLong() > before;
        reset |= it.value().toULongLong() < before;
      }
      if (!reset)
        throttle.measurements.insert("counterIncreased", increased);
    }
  } else {
    hasMeasurement(throttle);
  }
  replace("cpu", {temp, usage, topology, pressure, throttle});
}

void DiagnosticsCenter::memory(const QVariantMap &metrics, int interval) {
  const auto meta = metrics.value("meta").toMap();
  auto memory = evidence("memory.usage", "proc_meminfo", "telemetry", meta,
                         interval * 3LL);
  readNumbers(memory, metrics,
              {"totalBytes", "usedBytes", "availableBytes", "usagePercent",
               "swapTotalBytes", "swapUsedBytes", "zswapEnabled"});
  const auto zram = metrics.value("zram").toMap();
  readNumbers(memory,
              {{"zramCapacityBytes", zram.value("swapCapacityBytes")},
               {"zramUsedBytes", zram.value("swapUsedBytes")}},
              {"zramCapacityBytes", "zramUsedBytes"});
  hasMeasurement(memory);
  if (sustained("memory.usage", memory,
                memory.measurements.value("usagePercent").toDouble(), 95, 85,
                30000))
    memory.measurements.insert("sustainedHighUsage", true);
  auto psi = evidence("memory.pressure", "memory_psi", "telemetry", meta,
                      interval * 3LL);
  const auto pressure = metrics.value("pressure").toMap();
  readNumbers(psi, pressure.value("full").toMap(),
              {"avg10Percent", "avg60Percent", "avg300Percent"});
  hasMeasurement(psi);
  if (sustained("memory.pressure", psi,
                psi.measurements.value("avg60Percent").toDouble(), 10, 5,
                30000))
    psi.severity = Severity::Warning;
  replace("memory", {memory, psi});
}

void DiagnosticsCenter::battery(const QVariantMap &metrics) {
  const auto meta = metrics.value("meta").toMap();
  auto inventory =
      evidence("battery.inventory", "power_supply", "power", meta, 15000);
  const auto batteries = metrics.value("batteries").toList();
  if (inventory.validity == "valid") {
    inventory.measurements.insert("batteryCount", batteries.size());
    readNumbers(inventory, metrics, {"acOnline"});
    inventory.severity = Severity::Informational;
  }
  QList<Check> rows{inventory};
  for (const auto &item : batteries) {
    const auto data = item.toMap();
    auto row = evidence("battery.capacity", "power_supply", "power", meta,
                        15000, data.value("id").toString());
    readNumbers(row, data,
                {"chargePercent", "fullEnergyWh", "designEnergyWh",
                 "fullChargeAh", "designChargeAh", "healthPercent",
                 "cycleCount", "powerW"});
    if (row.validity == "valid")
      row.measurements.insert("chargeState",
                              enumValue(data.value("chargeState"),
                                        {"Charging", "Discharging",
                                         "Not charging", "Full", "Unknown"}));
    hasMeasurement(row);
    rows.append(row);
  }
  replace("battery", rows, inventory.validity == "valid");
}

void DiagnosticsCenter::gpu(const QList<ProviderDescriptor> &providers,
                            bool inventoryObserved, int interval) {
  auto inventory = evidence("gpu.inventory", "provider_registry", "telemetry",
                            observed(inventoryObserved ? "ready" : "missing"));
  if (inventoryObserved) {
    inventory.measurements.insert("gpuCount", providers.size());
    inventory.severity = Severity::Informational;
  }
  QList<Check> rows{inventory};
  for (const auto &provider : providers) {
    const auto state = provider.measurementValid ? QStringLiteral("ready")
                                                 : provider.availabilityState;
    auto row = evidence("gpu.telemetry", "provider_registry", "telemetry",
                        {{"status", state},
                         {"capturedAtUtcMs", provider.measuredAtUtcMs},
                         {"generation", provider.measurementGeneration}},
                        interval * 3LL / 2, provider.hardwareId);
    row.localDetails = {{"provider", provider.providerId},
                        {"model", provider.model},
                        {"driver", provider.driver},
                        {"module", provider.kernelModule},
                        {"memoryScope", provider.memoryScope}};
    row.measurements.insert("provider",
                            enumValue(provider.providerId,
                                      {"linux.drm", "nvidia.smi", "amd.amdgpu",
                                       "intel.i915", "intel.xe", "linux.pci"}));
    row.measurements.insert("providerStatus",
                            providerStatusToString(provider.status));
    if (row.validity == "valid") {
      row.severity = Severity::Normal;
      for (const auto &capability : provider.readOnlyCapabilities()) {
        if (capability.evidence.value("measurementState") != QVariant("valid"))
          continue;
        const auto unit = capability.unit;
        const QVariantMap &data = provider.metrics;
        if (capability.id == "gpu.temperature")
          readNumbers(row, data, {"temperatureC"});
        else if (capability.id == "gpu.hotspot_temperature")
          readNumbers(row, data, {"hotspotTemperatureC"});
        else if (capability.id == "gpu.memory_temperature")
          readNumbers(row, data, {"memoryTemperatureC"});
        else if (capability.id == "gpu.memory_capacity")
          readNumbers(row, data, {"memoryTotalMiB", "driverVramTotalMiB"});
        else if (capability.id == "gpu.memory_used")
          readNumbers(row, data, {"memoryUsedMiB", "driverVramUsedMiB"});
        else if (capability.id == "gpu.temperature_sensors") {
          int sensorsWithLimits = 0;
          int channelsAboveMax = 0;
          int channelsAboveCritical = 0;
          for (const auto &sample : data.value("temperatureSensors").toList()) {
            const auto sensor = sample.toMap();
            const double temperature = sensor.value("temperatureC").toDouble();
            const bool hasMax = sensor.contains("maximumC");
            const bool hasCritical = sensor.contains("criticalC");
            sensorsWithLimits += hasMax || hasCritical;
            channelsAboveMax +=
                hasMax && temperature >= sensor.value("maximumC").toDouble();
            channelsAboveCritical +=
                hasCritical &&
                temperature >= sensor.value("criticalC").toDouble();
          }
          if (sensorsWithLimits > 0) {
            row.measurements.insert("sensorsWithLimits", sensorsWithLimits);
            row.measurements.insert("channelsAboveMax", channelsAboveMax);
            row.measurements.insert("channelsAboveCritical",
                                    channelsAboveCritical);
            row.verification = "device_sensor_limits";
            if (channelsAboveCritical > 0)
              row.severity = Severity::Critical;
            else if (channelsAboveMax > 0)
              row.severity = Severity::Warning;
          }
        } else if (capability.id == "gpu.power_draw" && unit == "W")
          readNumbers(row, data, {"powerDrawW"});
        else if (capability.id == "gpu.fan_rpm")
          readNumbers(row, data, {"fanRpm"});
        else if (capability.id == "gpu.fan_percent")
          readNumbers(row, data, {"fanSpeedPercent"});
      }
      const auto used = row.measurements.value(
          "memoryUsedMiB", row.measurements.value("driverVramUsedMiB"));
      const auto total = row.measurements.value(
          "memoryTotalMiB", row.measurements.value("driverVramTotalMiB"));
      if (used.isValid() && used.toDouble() >= 0 && total.toDouble() > 0 &&
          used.toDouble() <= total.toDouble())
        row.measurements.insert("memoryUsagePercent",
                                100 * used.toDouble() / total.toDouble());
    } else if (row.validity == "suspended") {
      row.severity = Severity::Informational;
    }
    rows.append(row);
  }
  replace("gpu", rows, inventoryObserved);
}

void DiagnosticsCenter::gpuPolicy(const QVariantMap &metrics, int warning,
                                  int critical, int interval) {
  auto row = evidence("gpu.policy", "healthguard", "cooling",
                      metrics.value("meta").toMap(), interval * 3LL / 2,
                      metrics.value("hardwareId").toString());
  readNumbers(row, metrics, {"temperatureC"});
  hasMeasurement(row, Severity::Normal);
  if (row.validity == "valid") {
    const auto value = row.measurements.value("temperatureC").toDouble();
    const auto previous = m_groups.value("cooling.policy").value(0);
    row.measurements.insert("configuredWarningC", warning);
    row.measurements.insert("configuredCriticalC", critical);
    row.verification = "healthguard_policy";
    if (value >= critical)
      row.severity = Severity::Critical;
    else if (value >= warning ||
             (previous.subject == row.subject &&
              isIncident(previous.severity) && value >= warning - 4))
      row.severity = Severity::Warning;
  }
  replace("cooling.policy", {row});
}

void DiagnosticsCenter::cooling(bool connected, bool statusObserved,
                                bool overrideActive, bool fanControl,
                                bool powerControl, const QString &target) {
  auto row =
      evidence("gpu.safety", "fan_controller", "cooling",
               observed(statusObserved && connected ? "ready" : "unavailable"),
               0, target);
  row.control =
      (fanControl || powerControl) ? "reported_unverified" : "unavailable";
  if (row.validity == "valid") {
    row.measurements = {{"safetyOverrideActive", overrideActive},
                        {"fanControlReported", fanControl},
                        {"powerControlReported", powerControl}};
    row.severity = overrideActive ? Severity::Critical : Severity::Normal;
    row.verification = "daemon_observation";
  }
  replace("cooling", {row});
}

void DiagnosticsCenter::powerProfile(const QVariantMap &snapshot) {
  if (snapshot.value("busy").toBool())
    return;
  const auto operation = snapshot.value("operation").toMap();
  const auto result = operation.value("result").toString();
  const bool unconfirmed = result == "unconfirmed";
  const bool available = snapshot.value("providerAvailable").toBool();
  auto row =
      evidence("power.profile", "power_profiles", "power",
               {{"status", available || unconfirmed ? "ready" : "unavailable"},
                {"capturedAtUtcMs", snapshot.value("sampledAtUtcMs")},
                {"generation", snapshot.value("generation")}},
               60000);
  if (row.validity == "valid") {
    row.measurements = {
        {"providerAvailable", available},
        {"selectableProfiles", snapshot.value("profiles").toList().size()},
        {"readbackUnconfirmed", unconfirmed}};
    row.severity = unconfirmed ? Severity::Warning : Severity::Normal;
  }
  replace("power.profile", {row});
}

void DiagnosticsCenter::performanceManagement(
    const QVariantMap &profileSnapshot, const QString &gameModeState) {
  QList<Check> rows;
  const bool available = profileSnapshot.value("providerAvailable").toBool();
  const bool mismatch = profileSnapshot.value("readbackMismatch").toBool();
  const bool conflict = profileSnapshot.value("conflictActive").toBool();
  const bool thermalSafety =
      profileSnapshot.value("thermalSafetyActive").toBool();
  const bool unexpectedRelease =
      profileSnapshot.value("unexpectedRelease").toBool();
  const QString opCode = profileSnapshot.value("lastOperationCode").toString();
  const bool thermalBlocked =
      thermalSafety && (opCode == QLatin1String("thermal_safety_blocked") ||
                        opCode == QLatin1String("released_thermal_safety"));
  const bool hasIncident = mismatch || unexpectedRelease || thermalBlocked;

  auto holdRow = evidence(
      "power.application_profiles", "power_profiles_daemon", "power",
      {{"status", available || hasIncident ? "ready" : "unavailable"},
       {"capturedAtUtcMs", profileSnapshot.value("sampledAtUtcMs", nowMs())},
       {"generation", profileSnapshot.value("generation")}},
      60000);
  if (holdRow.validity == "valid") {
    holdRow.measurements = {
        {"providerAvailable", available},
        {"holdSupported", profileSnapshot.value("holdSupported").toBool()},
        {"ownedHoldCount", profileSnapshot.value("ownedHoldCount").toInt()},
        {"externalHoldCount",
         profileSnapshot.value("externalHoldCount").toInt()},
        {"conflictActive", conflict},
        {"readbackMismatch", mismatch},
        {"thermalSafetyOverride", thermalBlocked},
        {"unexpectedRelease", unexpectedRelease}};
    holdRow.severity =
        hasIncident ? Severity::Warning
        : (conflict || profileSnapshot.value("ownedHoldCount").toInt() > 0 ||
           profileSnapshot.value("externalHoldCount").toInt() > 0)
            ? Severity::Informational
            : Severity::Normal;
  }
  rows.append(holdRow);

  if (!gameModeState.isEmpty() && gameModeState != QLatin1String("unknown") &&
      gameModeState != QLatin1String("checking")) {
    const bool accessOrProviderIssue =
        gameModeState == QLatin1String("denied") ||
        gameModeState == QLatin1String("incompatible") ||
        gameModeState == QLatin1String("error");
    const bool activeSession = gameModeState == QLatin1String("external") ||
                               gameModeState == QLatin1String("registered");
    auto gmRow =
        evidence("power.gamemode", "gamemode_dbus", "power", observed(), 60000);
    gmRow.measurements = {
        {"accessIssue", accessOrProviderIssue},
        {"activeSession", activeSession},
        {"serviceReachable",
         gameModeState == QLatin1String("available") || activeSession}};
    gmRow.severity = accessOrProviderIssue ? Severity::Warning
                     : activeSession       ? Severity::Informational
                                           : Severity::Normal;
    rows.append(gmRow);
  }
  replace("power.performance", rows);
}

void DiagnosticsCenter::storage(const QVariantMap &metrics,
                                const QVariantList &mounts, int interval) {
  const auto meta = metrics.value("meta").toMap();
  auto inventory = evidence("storage.inventory", "proc_diskstats", "monitor",
                            meta, interval * 3LL);
  if (inventory.validity == "valid") {
    inventory.severity = Severity::Informational;
    inventory.measurements.insert(
        "blockDeviceCount", metrics.value("blockDevices").toList().size());
  }
  QList<Check> rows{inventory};
  for (const auto &item : mounts) {
    const auto data = item.toMap();
    const auto mount = data.value("mountPoint").toString();
    auto row = evidence(
        "storage.filesystem", "mounts_statvfs", "monitor", meta, interval * 3LL,
        data.value("device").toString() + QStringLiteral(" @ ") + mount);
    if (row.validity == "valid") {
      const bool capacityAvailable = data.value("capacityAvailable").toBool();
      if (capacityAvailable)
        readNumbers(row, data,
                    {"usagePercent", "totalBytes", "availableBytes"});
      readNumbers(row, data, {"readOnlyMount"});
      row.severity = Severity::Informational;
      const auto previousRows = m_groups.value("storage");
      const auto previous =
          std::find_if(previousRows.cbegin(), previousRows.cend(),
                       [&row](const Check &candidate) {
                         return candidate.subject == row.subject;
                       });
      if (previous != previousRows.cend() && previous->validity == "valid") {
        if (data.value("readOnlyMount").toBool() &&
            (!previous->measurements.value("readOnlyMount").toBool() ||
             previous->measurements.value("becameReadOnly").toBool()))
          row.measurements.insert("becameReadOnly", true);
      }
      const auto usage = row.measurements.value("usagePercent").toDouble();
      const bool wasFull = previous != previousRows.cend() &&
                           previous->validity == "valid" &&
                           previous->measurements.value("highUsage").toBool();
      if (capacityAvailable && usage >= (wasFull ? 90 : 95))
        row.measurements.insert("highUsage", true);
      if (row.measurements.value("becameReadOnly").toBool() ||
          row.measurements.value("highUsage").toBool())
        row.severity = Severity::Warning;
    }
    rows.append(row);
  }
  replace("storage", rows, inventory.validity == "valid");
}

void DiagnosticsCenter::smart(const QVariantMap &snapshot) {
  const auto data = snapshot.value("smart").toMap();
  if (data.isEmpty() && snapshot.value("smartTarget").toString().isEmpty())
    return;
  const auto id =
      data.value("deviceId", snapshot.value("smartTarget")).toString();
  auto row =
      evidence("storage.smart", "smartctl", "monitor",
               {{"status", data.isEmpty() ? "unavailable" : "ready"},
                {"capturedAtUtcMs", data.value("capturedAtUtcMs", nowMs())}},
               300000, id);
  if (row.validity == "valid") {
    readNumbers(row, data,
                {"passed", "temperatureC", "mediaErrors",
                 "enduranceUsedPercent", "powerOnHours", "criticalWarning",
                 "historicalWarnings"});
    row.severity = !data.value("passed").toBool() ? Severity::Critical
                   : row.measurements.value("criticalWarning").toInt() != 0
                       ? Severity::Warning
                       : Severity::Informational;
  }
  auto rows = m_groups.value("storage.smart");
  rows.removeIf([&row](const Check &candidate) {
    return candidate.subject == row.subject;
  });
  rows.prepend(row);
  replace("storage.smart", rows);
}

void DiagnosticsCenter::network(const QVariantMap &metrics,
                                const QVariantList &interfaces, int interval) {
  const auto meta = metrics.value("meta").toMap();
  auto inventory = evidence("network.inventory", "proc_net_dev", "monitor",
                            meta, interval * 3LL);
  if (inventory.validity == "valid") {
    inventory.severity = Severity::Informational;
    inventory.measurements.insert("interfaceCount", interfaces.size());
  }
  QList<Check> rows{inventory};
  for (const auto &item : interfaces) {
    const auto data = item.toMap();
    auto row = evidence("network.link", "proc_net_dev", "monitor", meta,
                        interval * 3LL,
                        data.value("name").toString() + QLatin1Char('/') +
                            data.value("ifIndex").toString());
    if (row.validity == "valid") {
      row.severity = Severity::Informational;
      readNumbers(row, data,
                  {"rxErrors", "txErrors", "rxDropped", "txDropped",
                   "rateValid", "linkSpeedMbps"});
      if (data.value("rateValid").toBool())
        readNumbers(row, data, {"rxBytesPerSec", "txBytesPerSec"});
      row.measurements.insert(
          "linkState", enumValue(data.value("linkState"),
                                 {"up", "down", "no_carrier", "lowerlayerdown",
                                  "dormant", "unknown"}));
    }
    rows.append(row);
  }
  replace("network", rows, inventory.validity == "valid");
}

void DiagnosticsCenter::services(const ServiceListResult &result) {
  const auto scope = serviceScopeToString(result.scope);
  auto inventory =
      evidence("service.inventory", "systemd", "services",
               observed(result.ok ? "ready" : "unavailable"), 60000, scope);
  if (!result.ok) {
    inventory.measurements.insert(
        "accessDenied", result.errorKind == ProviderErrorKind::AccessDenied);
    replace("services." + scope, {inventory});
    return;
  }
  int failed = 0;
  int restarting = 0;
  QList<Check> rows;
  for (const auto &unit : result.services) {
    const bool isFailed = unit.activeState == "failed";
    const bool isRestarting = unit.subState == "auto-restart" ||
                              unit.subState == "auto-restart-queued";
    failed += isFailed;
    restarting += isRestarting;
    if (!isFailed && !isRestarting)
      continue;
    auto row = evidence("service.unit", "systemd", "services", observed(),
                        60000, unit.id);
    row.severity = isFailed ? Severity::Warning : Severity::Informational;
    row.measurements = {{"failed", isFailed},
                        {"restarting", isRestarting},
                        {"userScope", result.scope == ServiceScope::User}};
    row.localDetails = {{"loadState", unit.loadState},
                        {"activeState", unit.activeState},
                        {"subState", unit.subState},
                        {"unitFileState", unit.unitFileState}};
    rows.append(row);
  }
  inventory.severity = failed ? Severity::Warning : Severity::Normal;
  inventory.measurements = {{"listedUnits", result.services.size()},
                            {"failedUnits", failed},
                            {"restartingUnits", restarting},
                            {"userScope", result.scope == ServiceScope::User}};
  for (const auto &event : std::as_const(m_events)) {
    const auto &prior = event.check;
    if (prior.rule != "service.unit" ||
        (event.state != "active" && event.state != "unverified") ||
        ServiceId::fromKey(prior.subject).scope != result.scope)
      continue;
    const auto unit =
        std::find_if(result.services.cbegin(), result.services.cend(),
                     [&prior](const ServiceSummary &unit) {
                       return unit.id == prior.subject;
                     });
    if (unit == result.services.cend()) {
      updateEvent(prior, true);
      continue;
    }
    if (unit->activeState == "failed")
      continue;
    auto resolved = prior;
    resolved.capturedAt = nowMs();
    resolved.lastSeen = resolved.capturedAt;
    resolved.validity = "valid";
    resolved.severity = Severity::Normal;
    updateEvent(resolved);
  }
  rows.prepend(inventory);
  replace("services." + scope, rows, true);
}

void DiagnosticsCenter::serviceDisconnected(const QString &scope) {
  auto inventory = evidence("service.inventory", "systemd", "services",
                            observed("disconnected"), 0, scope);
  replace("services." + scope, {inventory});
}

void DiagnosticsCenter::serviceAction(const QString &id, const QString &action,
                                      const QString &result) {
  if (action != "restart")
    return;
  auto row =
      evidence("service.restart", "systemd_job", "services", observed(), 0, id);
  row.severity = Severity::Informational;
  row.measurements.insert(
      "result",
      enumValue(result, {"ok", "job_failed", "access_denied", "not_found",
                         "disconnected", "provider_error", "outcome_unknown",
                         "unsupported_state", "timeout"}));
  replace("services.restart", {row});
}

void DiagnosticsCenter::platform(const QVariantMap &environment) {
  auto row =
      evidence("system.environment", "hardware_probe", "hardware", observed());
  const auto kind =
      enumValue(environment.value("kind"),
                {"bare_metal", "virtual_machine", "container", "unknown"});
  row.severity =
      kind == "unknown" ? Severity::Unknown : Severity::Informational;
  row.measurements.insert("environment", kind);
  row.measurements.insert("resourceBasis", "visible_proc_sysfs");
  if (kind == "unknown")
    row.validity = "unavailable";
  replace("system", {row});
}

void DiagnosticsCenter::driverEvidence(const QVariantMap &firmware,
                                       const QVariantMap &driver) {
  QList<Check> rows;
  if (firmware.value("capturedAtUtcMs").toLongLong() > 0) {
    auto row =
        evidence("firmware.provider", "fwupd", "drivers",
                 {{"status", firmware.value("providerStatus")},
                  {"capturedAtUtcMs", firmware.value("capturedAtUtcMs")}});
    readNumbers(
        row, firmware,
        {"updatesAvailableCount", "blockedUpdatesCount", "anyRebootRequired"});
    hasMeasurement(row);
    rows.append(row);
  }
  auto inventory =
      evidence("driver.inventory", "driver_center", "drivers",
               observed(driver.value("deviceInventoryCount").toInt() > 0
                            ? "ready"
                            : "unavailable"));
  readNumbers(inventory, driver,
              {"deviceInventoryCount", "unboundDevices", "unverifiedVersions",
               "updateDataStale", "postRebootVerificationPending",
               "recentTransactionFailed"});
  hasMeasurement(inventory);
  rows.append(inventory);
  replace("driver_evidence", rows);
}

void DiagnosticsCenter::compatibility(const QVariantMap &snapshot,
                                      const QVariantList &drivers) {
  auto kernel = evidence("kernel.compatibility", "driver_center", "drivers",
                         observed(snapshot.isEmpty() ? "missing" : "ready"));
  const auto running = snapshot.value("runningKernelCompatibility").toMap();
  const auto pending = snapshot.value("pendingKernelCompatibility").toMap();
  const auto signing = snapshot.value("moduleSigning").toMap();
  const auto secureBoot =
      enumValue(snapshot.value("secureBootState"),
                {"enabled", "disabled", "unsupported", "unavailable"});
  kernel.measurements = {
      {"secureBoot", secureBoot},
      {"runningCompatibility",
       enumValue(running.value("status"), {"supported", "limited"})},
      {"pendingCompatibility",
       enumValue(pending.value("status"),
                 {"limited", "supported", "not_applicable"})},
      {"moduleSigning", "unknown"}};
  readNumbers(kernel, signing,
              {"signedCount", "unsignedCount", "unverifiedCount"});
  const int signedCount = signing.value("signedCount").toInt();
  const int unsignedCount = signing.value("unsignedCount").toInt();
  if (unsignedCount > 0)
    kernel.measurements.insert("moduleSigning",
                               signedCount > 0 ? "mixed" : "unsigned");
  else if (signedCount > 0 && signing.value("unverifiedCount").toInt() == 0)
    kernel.measurements.insert("moduleSigning", "signed");
  if (!running.isEmpty() || !pending.isEmpty() || secureBoot != "unknown")
    kernel.severity = Severity::Informational;
  kernel.verification = "local_preflight";
  kernel.localDetails = {{"runningKernel", running.value("kernelRelease")},
                         {"pendingKernel", pending.value("kernelRelease")}};
  QList<Check> rows{kernel};
  for (const auto &item : drivers) {
    const auto data = item.toMap();
    auto row = evidence(
        "driver.module", "driver_center", "drivers",
        observed(data.value("kernelModuleVerified").toBool() ? "ready"
                                                             : "unavailable"),
        0, data.value("hardwareId", data.value("pciAddress")).toString());
    row.localDetails = {{"module", data.value("kernelModule")},
                        {"driver", data.value("kernelDriver")}};
    if (row.validity == "valid") {
      row.severity = Severity::Informational;
      readNumbers(row, data, {"kernelModuleLoaded"});
    }
    rows.append(row);
  }
  replace("drivers", rows);
}

void DiagnosticsCenter::ecosystem(const QVariantList &components,
                                  const QVariantMap &sentinel,
                                  const QString &oemState) {
  QList<Check> rows;
  for (const auto &component : components) {
    const auto data = component.toMap();
    const auto id = enumValue(data.value("id"),
                              {"sentinel", "ro-store", "ro-kernel", "ro-repo"});
    if (id == "unknown")
      continue;
    auto row = evidence("ecosystem." + id, "ecosystem_center", "ecosystem",
                        {{"status", "ready"},
                         {"capturedAtUtcMs", data.value("lastVerifiedUtcMs")}},
                        0);
    row.severity = Severity::Informational;
    row.verification = "local_integration_evidence";
    if (id == "ro-repo") {
      row.verification = "local_repo_configuration";
      row.measurements.insert(
          "channelConfiguration",
          enumValue(data.value("availabilityState"),
                    {"enabled", "disabled", "missing", "ambiguous"}));
      row.measurements.insert("distributionVerification", "unverified");
    } else {
      readNumbers(row, data, {"installed", "running", "reachable"});
    }
    if (id == "ro-store")
      row.measurements.insert(
          "navigationConnection",
          enumValue(data.value("connectionState"),
                    {"connected", "fallback_only", "disconnected"}));
    row.measurements.insert(
        "providerStatus", enumValue(data.value("providerStatus"),
                                    {"ready", "degraded", "unavailable",
                                     "unsupported", "error", "not_detected"}));
    if (id == "sentinel" && !sentinel.isEmpty())
      row.measurements.insert(
          "ipcStatus",
          enumValue(sentinel.value("connectionState", sentinel.value("state")),
                    {"connected", "disconnected", "offline", "unavailable",
                     "unsupported", "ready", "error", "reachable",
                     "capabilities_available", "not_installed",
                     "daemon_missing", "permission_denied"}));
    rows.append(row);
  }
  auto oem = evidence("ecosystem.oem", "oem_center", "hardware",
                      observed(oemState.isEmpty() ? "missing" : "ready"));
  if (!oemState.isEmpty()) {
    oem.severity = Severity::Informational;
    oem.measurements.insert(
        "providerStatus",
        enumValue(oemState, {"ready", "degraded", "unavailable", "unsupported",
                             "error"}));
  }
  rows.append(oem);
  replace("ecosystem", rows);
}

void DiagnosticsCenter::kernelJournal(const QString &state, int kernelErrors,
                                      int oomKills, qint64 observedAt) {
  auto row =
      evidence("kernel.journal", "journal_kernel", "logs",
               {{"status", state}, {"capturedAtUtcMs", observedAt}}, 300000);
  if (row.validity == "valid") {
    row.measurements = {{"kernelErrorsInSample", kernelErrors},
                        {"oomKillsInSample", oomKills}};
    row.severity = oomKills > 0 ? Severity::Warning : Severity::Informational;
    row.verification = "bounded_journal_sample";
  }
  replace("logs", {row});
}

void DiagnosticsCenter::connection(bool connected, const QString &state) {
  if (connected && !m_connected && m_wasConnected)
    ++m_reconnections;
  if (!connected && m_connected)
    ++m_connectionsLost;
  m_connected = connected;
  m_wasConnected |= connected;
  auto row = evidence("control.connection", "control_client", "services",
                      observed(m_wasConnected ? "ready" : "unavailable"));
  row.severity = connected        ? Severity::Normal
                 : m_wasConnected ? Severity::Warning
                                  : Severity::Unknown;
  row.measurements = {
      {"connected", connected},
      {"connectionState", state.isEmpty()
                              ? (connected ? QStringLiteral("connected")
                                           : QStringLiteral("unavailable"))
                              : state},
      {"connectionsLost", m_connectionsLost},
      {"reconnections", m_reconnections}};
  replace("observability.connection", {row});
}

void DiagnosticsCenter::gpuTiming(const QVariantMap &timing) {
  auto row = evidence("control.sampling", "gpu_monitor", "telemetry",
                      {{"status", timing.isEmpty() ? "missing" : "ready"},
                       {"capturedAtUtcMs", timing.value("capturedAtUtcMs")},
                       {"generation", timing.value("generation")}},
                      15000);
  readNumbers(row, timing,
              {"queryDurationMs", "sampleIntervalMs", "eventLoopDelayMs",
               "lastValidSampleUtcMs", "staleSamples", "providerErrors",
               "deferredTicks", "discardedSamples", "daemon"});
  hasMeasurement(row);
  replace(timing.value("daemon").toBool() ? "observability.daemon"
                                          : "observability.gui",
          {row});
}

void DiagnosticsCenter::controlResult(const ControlResult &result, bool audit) {
  auto row = evidence(audit ? "control.audit" : "control.results",
                      audit ? "authorized_audit" : "control_client", "services",
                      observed());
  row.severity = Severity::Informational;
  row.measurements.insert("lastResult", resultCodeToString(result.code));
  if (audit && result.isOk()) {
    const auto entries = result.data.value("entries").toArray();
    row.measurements.insert("auditEntries", entries.size());
    int denied = 0;
    int providerErrors = 0;
    int persistenceErrors = 0;
    for (const auto &entry : entries) {
      const auto record = entry.toObject();
      const auto code = resultCodeFromString(record.value("code").toString());
      denied += code == ControlResultCode::Unauthorized;
      providerErrors += code == ControlResultCode::ProviderError;
      persistenceErrors +=
          record.value("detail").toString() == "Policy storage error.";
    }
    row.measurements.insert("authorizationDenied", denied);
    row.measurements.insert("providerErrors", providerErrors);
    row.measurements.insert("policyPersistenceErrors", persistenceErrors);
  } else if (!audit) {
    const auto code = resultCodeToString(result.code);
    ++m_results[code];
    for (auto it = m_results.cbegin(); it != m_results.cend(); ++it)
      row.measurements.insert(it.key(), it.value());
  }
  replace(audit ? "observability.audit" : "observability.results", {row});
}

QVariantMap DiagnosticsCenter::sanitizedReport() const {
  QVariantList rows;
  QVariantList events;
  QHash<QString, QString> aliases;
  const auto alias = [&aliases](const Check &row) -> QString {
    if (row.subject.isEmpty())
      return {};
    const auto identity = row.source + u':' + row.subject;
    if (!aliases.contains(identity))
      aliases.insert(identity,
                     QStringLiteral("subject-%1").arg(aliases.size() + 1));
    return aliases.value(identity);
  };
  for (auto it = m_groups.cbegin(); it != m_groups.cend(); ++it)
    for (const auto &row : it.value()) {
      auto fields = row.fields();
      fields.insert("category", it.key().section('.', 0, 0));
      if (!row.subject.isEmpty())
        fields.insert("subject", alias(row));
      rows.append(fields);
    }
  for (const auto &entry : m_events) {
    auto fields = entry.check.fields();
    fields.insert("state", entry.state);
    fields.insert("endedAtUtcMs", entry.endedAt);
    if (!entry.check.subject.isEmpty())
      fields.insert("subject", alias(entry.check));
    events.append(fields);
  }
  return {{"schemaVersion", 1},
          {"application", "ro-Control"},
          {"version", QCoreApplication::applicationVersion()},
          {"os",
           enumValue(QSysInfo::productType(),
                     {"fedora", "ubuntu", "debian", "arch", "opensuse", "rhel",
                      "centos", "almalinux", "rocky", "nixos", "linuxmint"})},
          {"osVersion", versionPrefix(QSysInfo::productVersion())},
          {"kernelVersion", versionPrefix(QSysInfo::kernelVersion())},
          {"generatedAtUtc",
           QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
          {"counts", counts()},
          {"checks", rows},
          {"events", events}};
}

QString DiagnosticsCenter::reportPreview() {
  m_preparedReport = sanitizedReport();
  return QString::fromUtf8(
      QJsonDocument::fromVariant(m_preparedReport).toJson());
}

QString DiagnosticsCenter::aiAnalysisPreview() const {
  const auto report = sanitizedReport();
  QVariantList checks;
  for (const auto &entry : report.value("checks").toList()) {
    const auto row = entry.toMap();
    const auto category = row.value("category").toString();
    if (category == "observability" || category == "logs")
      continue;
    QVariantMap check;
    for (const auto *key :
         {"rule", "category", "source", "severity", "validity", "verification",
          "capturedAtUtcMs", "subject"}) {
      if (row.contains(key))
        check.insert(key, row.value(key));
    }
    QVariantMap measurements;
    const auto available = row.value("measurements").toMap();
    for (const auto *key :
         {"temperatureC", "usagePercent", "avg60Percent", "memoryUsagePercent",
          "memoryTotalMiB", "memoryUsedMiB", "gpuCount", "batteryCount",
          "failed", "listedUnits"}) {
      const auto value = available.value(key);
      const auto type = value.typeId();
      if (type == QMetaType::Bool || type == QMetaType::Int ||
          type == QMetaType::LongLong || type == QMetaType::Double)
        measurements.insert(key, value);
    }
    if (!measurements.isEmpty())
      check.insert("measurements", measurements);
    checks.append(check);
  }
  const QVariantMap preview{{"schemaVersion", report.value("schemaVersion")},
                            {"generatedAtUtc", report.value("generatedAtUtc")},
                            {"checks", checks}};
  return QString::fromUtf8(QJsonDocument::fromVariant(preview).toJson());
}

bool DiagnosticsCenter::saveReport(const QUrl &destination,
                                   const QString &format) {
  if (!destination.isLocalFile() || !destination.authority().isEmpty() ||
      m_preparedReport.isEmpty() || (format != "json" && format != "markdown"))
    return false;
  const QString path = destination.toLocalFile();
  const QFileInfo target(path);
  if (!target.isAbsolute() || target.isSymLink() ||
      (target.exists() && !target.isFile()))
    return false;
  const auto json = QJsonDocument::fromVariant(m_preparedReport).toJson();
  QByteArray content = json;
  if (format == "markdown") {
    content = ("# " + tr("System diagnostic report") + "\n\n").toUtf8();
    content += (tr("Generated (UTC)") + ": " +
                m_preparedReport.value("generatedAtUtc").toString() + "\n\n")
                   .toUtf8();
    content += "ro-Control " + m_preparedReport.value("version").toByteArray() +
               "\n\n";
    for (const auto &item : m_preparedReport.value("checks").toList()) {
      const auto row = item.toMap();
      content += "- **" + row.value("rule").toByteArray() + "** · " +
                 row.value("severity").toByteArray() + " · " +
                 row.value("validity").toByteArray() + "\n";
    }
    content += "\n<details>\n<summary>" + tr("Technical details").toUtf8() +
               "</summary>\n\n```json\n" + json + "```\n\n</details>\n";
  }
  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  return file.open(QIODevice::WriteOnly) &&
         file.setPermissions(QFileDevice::ReadOwner |
                             QFileDevice::WriteOwner) &&
         file.write(content) == content.size() && file.commit();
}

} // namespace RoControl
