# System diagnostic report

Generated (UTC): 2026-12-10T18:00:29.956Z

ro-Control 1.3.5

- **battery.inventory** · informational · valid
- **gpu.safety** · unknown · unavailable
- **gpu.policy** · unknown · unavailable
- **cpu.temperature** · unknown · missing
- **cpu.usage** · informational · valid
- **cpu.topology** · informational · valid
- **cpu.pressure** · informational · valid
- **cpu.throttle** · unknown · unsupported
- **kernel.compatibility** · informational · valid
- **driver.module** · informational · valid
- **ecosystem.ro-store** · informational · valid
- **ecosystem.ro-repo** · informational · valid
- **ecosystem.ro-kernel** · informational · valid
- **ecosystem.sentinel** · informational · valid
- **ecosystem.oem** · informational · valid
- **gpu.inventory** · informational · valid
- **gpu.telemetry** · unknown · unavailable
- **kernel.journal** · informational · valid
- **memory.usage** · informational · valid
- **memory.pressure** · informational · valid
- **network.inventory** · informational · valid
- **network.link** · informational · valid
- **network.link** · informational · valid
- **control.connection** · unknown · unavailable
- **control.sampling** · informational · valid
- **service.inventory** · unknown · unavailable
- **service.inventory** · unknown · unavailable
- **storage.inventory** · informational · valid
- **system.environment** · informational · valid

<details>
<summary>Technical details</summary>

```json
{
    "application": "ro-Control",
    "checks": [
        {
            "capturedAtUtcMs": 1796925625884,
            "category": "battery",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925626094,
            "measurements": {
                "batteryCount": 0
            },
            "rule": "battery.inventory",
            "severity": "informational",
            "source": "power_supply",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925626095,
            "category": "cooling",
            "control": "unavailable",
            "firstSeenUtcMs": 1796925626095,
            "generation": 0,
            "lastSeenUtcMs": 1796925626095,
            "measurements": {
            },
            "rule": "gpu.safety",
            "severity": "unknown",
            "source": "fan_controller",
            "subject": "subject-1",
            "validity": "unavailable",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925629255,
            "category": "cooling",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625884,
            "generation": 1,
            "lastSeenUtcMs": 1796925629255,
            "measurements": {
            },
            "rule": "gpu.policy",
            "severity": "unknown",
            "source": "healthguard",
            "validity": "unavailable",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 0,
            "category": "cpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925629755,
            "measurements": {
            },
            "rule": "cpu.temperature",
            "severity": "unknown",
            "source": "cpu_sensors",
            "validity": "missing",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925629754,
            "category": "cpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625883,
            "generation": 0,
            "lastSeenUtcMs": 1796925629754,
            "measurements": {
                "usagePercent": 23.737373737373737
            },
            "rule": "cpu.usage",
            "severity": "informational",
            "source": "proc_stat",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925625884,
            "category": "cpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925626094,
            "measurements": {
                "coreCount": 4,
                "packageCount": 1,
                "threadCount": 4
            },
            "rule": "cpu.topology",
            "severity": "informational",
            "source": "cpu_sysfs",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629754,
            "category": "cpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625883,
            "generation": 0,
            "lastSeenUtcMs": 1796925629754,
            "measurements": {
                "avg10Percent": 6.55,
                "avg300Percent": 11.43,
                "avg60Percent": 4.93
            },
            "rule": "cpu.pressure",
            "severity": "informational",
            "source": "cpu_psi",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925625884,
            "category": "cpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925626094,
            "measurements": {
            },
            "rule": "cpu.throttle",
            "severity": "unknown",
            "source": "cpu_thermal_throttle",
            "validity": "unsupported",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925626467,
            "category": "drivers",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925626467,
            "measurements": {
                "moduleSigning": "unsigned",
                "pendingCompatibility": "not_applicable",
                "runningCompatibility": "supported",
                "secureBoot": "unknown",
                "signedCount": 0,
                "unsignedCount": 1,
                "unverifiedCount": 0
            },
            "rule": "kernel.compatibility",
            "severity": "informational",
            "source": "driver_center",
            "validity": "valid",
            "verification": "local_preflight"
        },
        {
            "capturedAtUtcMs": 1796925626467,
            "category": "drivers",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626467,
            "generation": 0,
            "lastSeenUtcMs": 1796925626467,
            "measurements": {
                "kernelModuleLoaded": false
            },
            "rule": "driver.module",
            "severity": "informational",
            "source": "driver_center",
            "subject": "subject-2",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925625883,
            "category": "ecosystem",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625883,
            "generation": 0,
            "lastSeenUtcMs": 1796925625883,
            "measurements": {
                "installed": false,
                "providerStatus": "unavailable",
                "reachable": false,
                "running": false
            },
            "rule": "ecosystem.ro-store",
            "severity": "informational",
            "source": "ecosystem_center",
            "validity": "valid",
            "verification": "local_integration_evidence"
        },
        {
            "capturedAtUtcMs": 1796925625883,
            "category": "ecosystem",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625883,
            "generation": 0,
            "lastSeenUtcMs": 1796925625883,
            "measurements": {
                "installed": false,
                "providerStatus": "unavailable",
                "reachable": false,
                "running": false
            },
            "rule": "ecosystem.ro-repo",
            "severity": "informational",
            "source": "ecosystem_center",
            "validity": "valid",
            "verification": "local_integration_evidence"
        },
        {
            "capturedAtUtcMs": 1796925625883,
            "category": "ecosystem",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625883,
            "generation": 0,
            "lastSeenUtcMs": 1796925625883,
            "measurements": {
                "installed": false,
                "providerStatus": "unknown",
                "reachable": false,
                "running": false
            },
            "rule": "ecosystem.ro-kernel",
            "severity": "informational",
            "source": "ecosystem_center",
            "validity": "valid",
            "verification": "local_integration_evidence"
        },
        {
            "capturedAtUtcMs": 1796925625883,
            "category": "ecosystem",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625883,
            "generation": 0,
            "lastSeenUtcMs": 1796925625883,
            "measurements": {
                "installed": false,
                "ipcStatus": "not_installed",
                "providerStatus": "unavailable",
                "reachable": false,
                "running": false
            },
            "rule": "ecosystem.sentinel",
            "severity": "informational",
            "source": "ecosystem_center",
            "validity": "valid",
            "verification": "local_integration_evidence"
        },
        {
            "capturedAtUtcMs": 1796925626264,
            "category": "ecosystem",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626095,
            "generation": 0,
            "lastSeenUtcMs": 1796925626264,
            "measurements": {
                "providerStatus": "ready"
            },
            "rule": "ecosystem.oem",
            "severity": "informational",
            "source": "oem_center",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629256,
            "category": "gpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925629256,
            "measurements": {
                "gpuCount": 1
            },
            "rule": "gpu.inventory",
            "severity": "informational",
            "source": "provider_registry",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629255,
            "category": "gpu",
            "control": "read_only",
            "firstSeenUtcMs": 1796925628256,
            "generation": 2,
            "lastSeenUtcMs": 1796925629255,
            "measurements": {
                "provider": "linux.drm",
                "providerStatus": "unavailable"
            },
            "rule": "gpu.telemetry",
            "severity": "unknown",
            "source": "provider_registry",
            "subject": "subject-3",
            "validity": "unavailable",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925627384,
            "category": "logs",
            "control": "read_only",
            "firstSeenUtcMs": 1796925627384,
            "generation": 0,
            "lastSeenUtcMs": 1796925627384,
            "measurements": {
                "kernelErrorsInSample": 0,
                "oomKillsInSample": 0
            },
            "rule": "kernel.journal",
            "severity": "informational",
            "source": "journal_kernel",
            "validity": "valid",
            "verification": "bounded_journal_sample"
        },
        {
            "capturedAtUtcMs": 1796925629755,
            "category": "memory",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625884,
            "generation": 0,
            "lastSeenUtcMs": 1796925629755,
            "measurements": {
                "availableBytes": 4726349824,
                "swapTotalBytes": 8284794880,
                "swapUsedBytes": 4664401920,
                "totalBytes": 8285057024,
                "usagePercent": 42.95332174167544,
                "usedBytes": 3558707200,
                "zswapEnabled": false
            },
            "rule": "memory.usage",
            "severity": "informational",
            "source": "proc_meminfo",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629755,
            "category": "memory",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625884,
            "generation": 0,
            "lastSeenUtcMs": 1796925629755,
            "measurements": {
                "avg10Percent": 0.03,
                "avg300Percent": 0.05,
                "avg60Percent": 0.02
            },
            "rule": "memory.pressure",
            "severity": "informational",
            "source": "memory_psi",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629254,
            "category": "network",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625885,
            "generation": 0,
            "lastSeenUtcMs": 1796925629254,
            "measurements": {
                "interfaceCount": 2
            },
            "rule": "network.inventory",
            "severity": "informational",
            "source": "proc_net_dev",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629254,
            "category": "network",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625885,
            "generation": 0,
            "lastSeenUtcMs": 1796925629254,
            "measurements": {
                "linkState": "up",
                "rateValid": true,
                "rxBytesPerSec": 0,
                "rxDropped": 0,
                "rxErrors": 0,
                "txBytesPerSec": 0,
                "txDropped": 0,
                "txErrors": 0
            },
            "rule": "network.link",
            "severity": "informational",
            "source": "proc_net_dev",
            "subject": "subject-4",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925629254,
            "category": "network",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625885,
            "generation": 0,
            "lastSeenUtcMs": 1796925629254,
            "measurements": {
                "linkState": "up",
                "rateValid": true,
                "rxBytesPerSec": 0,
                "rxDropped": 0,
                "rxErrors": 0,
                "txBytesPerSec": 0,
                "txDropped": 0,
                "txErrors": 0
            },
            "rule": "network.link",
            "severity": "informational",
            "source": "proc_net_dev",
            "subject": "subject-5",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925626095,
            "category": "observability",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626095,
            "generation": 0,
            "lastSeenUtcMs": 1796925626095,
            "measurements": {
                "connected": false,
                "connectionsLost": 0,
                "reconnections": 0
            },
            "rule": "control.connection",
            "severity": "unknown",
            "source": "control_client",
            "validity": "unavailable",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925629255,
            "category": "observability",
            "control": "read_only",
            "firstSeenUtcMs": 1796925625884,
            "generation": 4,
            "lastSeenUtcMs": 1796925629255,
            "measurements": {
                "eventLoopDelayMs": 0,
                "providerErrors": 1,
                "queryDurationMs": 0,
                "sampleIntervalMs": 999,
                "staleSamples": 0
            },
            "rule": "control.sampling",
            "severity": "informational",
            "source": "gpu_monitor",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925627386,
            "category": "services",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626240,
            "generation": 0,
            "lastSeenUtcMs": 1796925627386,
            "measurements": {
                "accessDenied": false
            },
            "rule": "service.inventory",
            "severity": "unknown",
            "source": "systemd",
            "subject": "subject-6",
            "validity": "unavailable",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925627387,
            "category": "services",
            "control": "read_only",
            "firstSeenUtcMs": 1796925627387,
            "generation": 0,
            "lastSeenUtcMs": 1796925627387,
            "measurements": {
                "accessDenied": false
            },
            "rule": "service.inventory",
            "severity": "unknown",
            "source": "systemd",
            "subject": "subject-7",
            "validity": "unavailable",
            "verification": "unverified"
        },
        {
            "capturedAtUtcMs": 1796925628754,
            "category": "storage",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925628754,
            "measurements": {
                "blockDeviceCount": 6
            },
            "rule": "storage.inventory",
            "severity": "informational",
            "source": "proc_diskstats",
            "validity": "valid",
            "verification": "local_observation"
        },
        {
            "capturedAtUtcMs": 1796925626094,
            "category": "system",
            "control": "read_only",
            "firstSeenUtcMs": 1796925626094,
            "generation": 0,
            "lastSeenUtcMs": 1796925626094,
            "measurements": {
                "environment": "virtual_machine",
                "resourceBasis": "visible_proc_sysfs"
            },
            "rule": "system.environment",
            "severity": "informational",
            "source": "hardware_probe",
            "validity": "valid",
            "verification": "local_observation"
        }
    ],
    "counts": {
        "critical": 0,
        "informational": 21,
        "normal": 0,
        "unknown": 8,
        "warning": 0
    },
    "events": [
    ],
    "generatedAtUtc": "2026-12-10T18:00:29.956Z",
    "kernelVersion": "7.3.8",
    "os": "fedora",
    "osVersion": "45",
    "schemaVersion": 1,
    "version": "1.3.5"
}
```

</details>
