# ro-Control

**Hardware diagnostics, live telemetry, and device management for Ro-ASD and Fedora Linux.**

ro-Control provides a Qt 6 and QML desktop application, a scriptable CLI, and a
system D-Bus service. The system service owns machine-wide hardware policy.
The desktop and CLI report device capabilities and use Polkit authorization
for supported privileged operations.

[Installation](docs/INSTALL.md) · [Documentation](docs/README.md) · [Release notes](docs/roc-rc-001/RELEASE-NOTES-v1.4.0-rc.1.md) · [Contributing](CONTRIBUTING.md)

## Release status

**v1.4.0-rc.1 is an evaluation release.** The evaluation bundle contains unsigned
full-product RPMs for Fedora 44 and 45 on x86_64 and AArch64. Independent physical
thermal protection, long-running daemon timing, and installed production
validation remain open. [Evaluation downloads and matching source](docs/roc-rc-001/EVALUATION-RPM-SOURCE.md) · [Known release blockers](docs/roc-rc-001/KNOWN-ISSUES-AND-RELEASE-BLOCKERS.md)

| Package | What it provides |
| --- | --- |
| `ro-control` | Desktop application, CLI, system service, session bridge, and authorized hardware controls. |
| `ro-control-preview` | A separate read-only desktop and JSON inventory snapshot. It is built independently and conflicts with the full RPM. |

The [installation guide](docs/INSTALL.md) explains how to select the RPM for your
platform and enable the system service. The [preview acceptance checklist](docs/roc-rc-001/READ-ONLY-PREVIEW-CHECKLIST.md)
covers the read-only build and its verification scope.

## Features

- **System Health and live telemetry.** Inspect CPU, memory, storage, network,
  GPU, and per-process data. Export diagnostic reports for troubleshooting.
- **Hardware, drivers, and firmware.** Inspect device and provider capabilities,
  compatible driver paths, firmware updates, and Secure Boot evidence. NVIDIA
  driver lifecycle operations are available on supported systems.
- **Cooling and power.** View temperatures, fan speed, battery status, and power
  profiles. Supported hardware exposes fan curves and power controls through
  the system service.
- **Local AI and package integration.** Inspect local AI runtime capabilities
  and Sentinel IPC status. Open package details or search through Ro-Store
  Navigation1 when a compatible service is available.
- **Plasma tray.** Open key pages, check the Control1 connection, and restore the
  application after minimizing it.

See [hardware compatibility](docs/HARDWARE-COMPATIBILITY.md), [driver and firmware compatibility](docs/DRIVER-COMPATIBILITY.md),
and [power compatibility](docs/POWER-COMPATIBILITY.md) for provider coverage and
verification status.

![ro-Control context menu in the KDE Plasma system tray](docs/roc-rc-001/tray-evidence/plasma-menu-dark.png)

RC1 Plasma Wayland tray capture. [Capture and test details](docs/roc-rc-001/TRAY-AND-RELEASE-CLOSURE.md)

## Command line

Run `ro-control` without arguments to open the desktop application. These
commands query status without changing hardware settings.

```sh
ro-control --help
ro-control status
ro-control diagnostics --json
ro-control gpus --json
ro-control resources --json
ro-control services list --scope user --json
ro-control updates status --json
ro-control ai --json
```

For the separately installed preview, run `ro-control-preview --snapshot` to
print its read-only JSON inventory. See `man ro-control` or the
[command-line manual](docs/man/ro-control.1) for the full package.

## Build and test

Install the Fedora prerequisites in the [build guide](docs/BUILD.md), then run
the following commands from the repository root.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON
cmake --build build --parallel
QT_QPA_PLATFORM=offscreen QT_QUICK_CONTROLS_STYLE=Basic \
  python3 packaging/scripts/run-ctest.py build --output-on-failure
python3 packaging/scripts/run-packaging-tests.py
```

To build only the read-only preview, configure a separate build directory with
`-DBUILD_READ_ONLY_PREVIEW=ON`.

## Repository layout

| Path | Contents |
| --- | --- |
| [`src/`](src/) | Desktop UI, CLI, D-Bus service, hardware providers, and read-only preview. |
| [`data/`](data/) and [`i18n/`](i18n/) | Desktop assets, service and policy files, and translation catalogs. |
| [`tests/`](tests/) and [`packaging/`](packaging/) | Qt tests, RPM specifications, and package verification. |
| [`scripts/`](scripts/) and [`tools/`](tools/) | Fedora setup, local review, maintenance, and performance tools. |
| [`docs/`](docs/) | Configuration, IPC contracts, compatibility matrices, and release acceptance evidence. |

## Contributing and security

Read the [contributing guide](CONTRIBUTING.md) and [code of conduct](CODE_OF_CONDUCT.md)
before opening a pull request. Report vulnerabilities privately using the
[security policy](SECURITY.md). See the [changelog](CHANGELOG.md) for release history.

## License

ro-Control is licensed under [GPL-3.0-or-later](LICENSE). See
[Third-party notices](THIRD_PARTY_NOTICES.md) for bundled asset provenance and
file-specific terms.
