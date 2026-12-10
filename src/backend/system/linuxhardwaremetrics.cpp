#include "hardwareprobe.h"
#include "monitor/linuxmetrics.h"

#include <QDir>
#include <QRegularExpression>
#include <cmath>

namespace RoControl::HardwareProbe {
namespace {
using namespace LinuxMetrics;

void insertNumber(QVariantMap &out, const char *key, const QString &file,
                  double scale = 1.0) {
  if (const auto value = number(file))
    out.insert(QString::fromLatin1(key), *value * scale);
}

void insertPositive(QVariantMap &out, const char *key, const QString &file,
                    double scale) {
  if (const auto value = number(file); value && *value > 0)
    out.insert(QString::fromLatin1(key), *value * scale);
}

} // namespace

QVariantMap readCpuHardwareMetrics() {
  using namespace LinuxMetrics;
  const QDir cpuRoot(
      path("RO_CONTROL_CPU_SYSFS_ROOT", "/sys/devices/system/cpu"));
  static const QRegularExpression cpuName(QStringLiteral("^cpu([0-9]+)$"));
  QVariantList cpus;
  QSet<QString> cores;
  QSet<qint64> packages;
  QVariantMap throttleCounters;
  double frequencySum = 0;
  int frequencyCount = 0;
  bool completePackages = true;
  bool completeCores = true;
  for (const auto &name : cpuRoot.entryList({"cpu*"}, QDir::Dirs)) {
    const auto match = cpuName.match(name);
    if (!match.hasMatch())
      continue;
    const QString base = cpuRoot.filePath(name);
    if (read(base + "/online") == "0")
      continue;
    QVariantMap cpu{{"id", match.captured(1).toInt()}};
    const auto package = number(base + "/topology/physical_package_id");
    const auto core = number(base + "/topology/core_id");
    if (package) {
      cpu.insert("packageId", *package);
      packages.insert(*package);
    } else {
      completePackages = false;
    }
    const auto die = number(base + "/topology/die_id");
    if (die)
      cpu.insert("dieId", *die);
    if (core)
      cpu.insert("coreId", *core);
    if (package && core) {
      cores.insert(QStringLiteral("%1:%2:%3")
                       .arg(*package)
                       .arg(die.value_or(-1))
                       .arg(*core));
    } else {
      completeCores = false;
    }
    if (const auto capacity = number(base + "/cpu_capacity");
        capacity && *capacity > 0)
      cpu.insert("schedulerCapacity", *capacity);
    const QString freq = base + "/cpufreq/";
    insertPositive(cpu, "frequencyMHz", freq + "scaling_cur_freq", 0.001);
    if (!cpu.contains("frequencyMHz"))
      insertPositive(cpu, "frequencyMHz", freq + "cpuinfo_cur_freq", 0.001);
    insertPositive(cpu, "minimumFrequencyMHz", freq + "cpuinfo_min_freq",
                   0.001);
    insertPositive(cpu, "maximumFrequencyMHz", freq + "cpuinfo_max_freq",
                   0.001);
    if (cpu.contains("frequencyMHz")) {
      frequencySum += cpu.value("frequencyMHz").toDouble();
      ++frequencyCount;
    }
    if (const auto count =
            number(base + "/thermal_throttle/core_throttle_count"))
      throttleCounters.insert(name, *count);
    cpus.append(cpu);
  }
  QVariantMap result;
  if (!cpus.isEmpty()) {
    result.insert("processors", cpus);
    result.insert("threadCount", cpus.size());
    if (completeCores)
      result.insert("coreCount", cores.size());
    if (completePackages)
      result.insert("packageCount", packages.size());
    if (frequencyCount)
      result.insert("frequencyMHz", frequencySum / frequencyCount);
  }

  if (!throttleCounters.isEmpty())
    result.insert("thermalThrottleCounters", throttleCounters);

  const QDir powercap(path("RO_CONTROL_POWERCAP_ROOT", "/sys/class/powercap"));
  QVariantList energy;
  for (const auto &zone :
       powercap.entryList({"intel-rapl:*", "amd-rapl:*"}, QDir::Dirs)) {
    if (zone.count(':') != 1)
      continue;
    const auto base = powercap.filePath(zone);
    const auto name = read(base + "/name");
    if (!name.startsWith("package-"))
      continue;
    QVariantMap domain{{"id", zone}, {"name", QString::fromLatin1(name)}};
    insertNumber(domain, "energyJ", base + "/energy_uj", 0.000001);
    insertPositive(domain, "maximumEnergyRangeJ", base + "/max_energy_range_uj",
                   0.000001);
    if (domain.contains("energyJ"))
      energy.append(domain);
  }
  if (!energy.isEmpty())
    result.insert("energyDomains", energy);
  if (!cpus.isEmpty()) {
    bool haveMin = false;
    bool haveMax = false;
    double minimum = 0;
    double maximum = 0;
    for (const auto &processor : cpus) {
      const auto cpu = processor.toMap();
      if (cpu.contains("minimumFrequencyMHz")) {
        const double value = cpu.value("minimumFrequencyMHz").toDouble();
        minimum = haveMin ? qMin(minimum, value) : value;
        haveMin = true;
      }
      if (cpu.contains("maximumFrequencyMHz")) {
        maximum = qMax(maximum, cpu.value("maximumFrequencyMHz").toDouble());
        haveMax = true;
      }
    }
    if (haveMin)
      result.insert("minimumReportedFrequencyMHz", minimum);
    if (haveMax)
      result.insert("maximumReportedFrequencyMHz", maximum);
  }
  return result;
}

QVariantMap readBatteryMetrics() {
  using namespace LinuxMetrics;
  const QDir root(
      path("RO_CONTROL_POWER_SUPPLY_ROOT", "/sys/class/power_supply"));
  QVariantList batteries;
  QVariantList adapters;
  bool anyOnline = false;
  for (const auto &id : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QString base = root.filePath(id) + '/';
    const auto type = read(base + "type");
    if (read(base + "scope") == "Device")
      continue;
    if (type.isEmpty())
      continue;
    if (type != "Battery") {
      if (const auto online = number(base + "online"); online && *online <= 1) {
        adapters.append(QVariantMap{{"id", id}, {"online", *online == 1}});
        anyOnline |= *online == 1;
      }
      continue;
    }
    if (number(base + "present") == 0)
      continue;
    QVariantMap battery{{"id", id}};
    const auto status = read(base + "status");
    if (!status.isEmpty())
      battery.insert("chargeState", QString::fromLatin1(status));
    const auto capacity = number(base + "capacity");
    if (capacity && *capacity <= 100)
      battery.insert("chargePercent", *capacity);
    insertNumber(battery, "energyWh", base + "energy_now", 0.000001);
    insertPositive(battery, "fullEnergyWh", base + "energy_full", 0.000001);
    insertPositive(battery, "designEnergyWh", base + "energy_full_design",
                   0.000001);
    insertNumber(battery, "chargeAh", base + "charge_now", 0.000001);
    insertPositive(battery, "fullChargeAh", base + "charge_full", 0.000001);
    insertPositive(battery, "designChargeAh", base + "charge_full_design",
                   0.000001);
    insertNumber(battery, "powerW", base + "power_now", 0.000001);
    insertPositive(battery, "voltageV", base + "voltage_now", 0.000001);
    insertNumber(battery, "cycleCount", base + "cycle_count");
    const auto current = number(base + "current_now");
    if (!battery.contains("powerW") && current && battery.contains("voltageV"))
      battery.insert("powerW", *current * 0.000001 *
                                   battery.value("voltageV").toDouble());
    const auto fullEnergy = battery.value("fullEnergyWh");
    const auto designEnergy = battery.value("designEnergyWh");
    const auto fullCharge = battery.value("fullChargeAh");
    const auto designCharge = battery.value("designChargeAh");
    if (fullEnergy.isValid() && designEnergy.isValid())
      battery.insert("healthPercent",
                     100 * fullEnergy.toDouble() / designEnergy.toDouble());
    else if (fullCharge.isValid() && designCharge.isValid())
      battery.insert("healthPercent",
                     100 * fullCharge.toDouble() / designCharge.toDouble());

    const bool charging = status == "Charging";
    if (charging || status == "Discharging") {
      const auto seconds =
          number(base + (charging ? "time_to_full_now" : "time_to_empty_now"));
      if (seconds && *seconds > 0) {
        battery.insert("remainingSeconds", *seconds);
      } else {
        const auto remaining =
            [charging](const QVariant &now, const QVariant &full,
                       double rate) -> std::optional<double> {
          if (rate <= 0 || !now.isValid() || !full.isValid() ||
              full.toDouble() < now.toDouble())
            return std::nullopt;
          return 3600 *
                 (charging ? full.toDouble() - now.toDouble()
                           : now.toDouble()) /
                 rate;
        };
        auto estimate = remaining(battery.value("energyWh"), fullEnergy,
                                  battery.value("powerW").toDouble());
        if (!estimate && current)
          estimate = remaining(battery.value("chargeAh"), fullCharge,
                               *current * 0.000001);
        if (estimate && std::isfinite(*estimate))
          battery.insert("estimatedRemainingSeconds", *estimate);
      }
    }
    batteries.append(battery);
  }

  QVariantMap result{{"batteries", batteries},
                     {"adapters", adapters},
                     {"capturedAtUtcMs", QDateTime::currentMSecsSinceEpoch()},
                     {"sourceAvailable", root.exists() && root.isReadable()}};
  if (!adapters.isEmpty())
    result.insert("acOnline", anyOnline);
  return result;
}

} // namespace RoControl::HardwareProbe
