#pragma once

#include <QJsonObject>
#include <QString>

class CpuMonitor;
class GpuMonitor;
class RamMonitor;
class DiskMonitor;
class NetworkMonitor;
class FanController;
class PowerController;
class HealthGuard;

namespace RoControl {

// Stateless, read-only telemetry JSON serialization layer.
// Separates contract-compliant JSON assembly from D-Bus request lifecycle and
// Polkit authorization in RoControlDBusService.
namespace TelemetrySerializer {

struct TelemetrySources {
  const CpuMonitor *cpu = nullptr;
  const GpuMonitor *gpu = nullptr;
  const RamMonitor *ram = nullptr;
  const DiskMonitor *disk = nullptr;
  const NetworkMonitor *network = nullptr;
  const FanController *fan = nullptr;
  const PowerController *power = nullptr;
  const HealthGuard *guard = nullptr;
};

QJsonObject buildFullTelemetryObject(const TelemetrySources &sources);
QString serializeFullTelemetry(const TelemetrySources &sources);

QJsonObject buildThermalStatusObject(const TelemetrySources &sources);
QString serializeThermalStatus(const TelemetrySources &sources);

QJsonObject buildGpuHealthObject(const GpuMonitor *gpu);
QString serializeGpuHealth(const GpuMonitor *gpu);

QJsonObject buildGpuProcessesObject(const GpuMonitor *gpu);
QString serializeGpuProcesses(const GpuMonitor *gpu);

QJsonObject buildGpuDevicesObject(const GpuMonitor *gpu);
QString serializeGpuDevices(const GpuMonitor *gpu);

} // namespace TelemetrySerializer

} // namespace RoControl
