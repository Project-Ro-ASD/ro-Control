# ro-Control v1.4.0 — Release Candidate 1

Final source-code evaluation pre-release for `v1.4.0-rc.1`. This is a release
candidate, not a stable production release.

ro-Control adds System Health diagnostics, expanded hardware and firmware
inventory, more detailed power and live telemetry views, and the AI Runtime
Center. The desktop tray offers page shortcuts, a Control1 status tooltip and
a shared window restore path. The tray uses your desktop's native menu and
theme. Close or Quit exits the GUI. Minimize leaves it running.

## Evaluation scope

The [v1.4.0-rc.1 source tag](https://github.com/Project-Ro-ASD/ro-Control/tree/v1.4.0-rc.1)
identifies the source revision. The separate
[evaluation RPM prerelease](https://github.com/Project-Ro-ASD/ro-Control/releases/tag/rpm-v1.4.0-rc.1-eval)
contains four unsigned, control-enabled RPMs for Fedora 44/45 on x86_64 and
AArch64 and their checksums. See the [source correspondence record](EVALUATION-RPM-SOURCE.md)
for both matching SRPMs and the publication status. The separate `ro-control-preview` RPM exposes read-only
inventory and telemetry via its own GUI and JSON snapshot command.

Supported build targets are Fedora 44 and Fedora 45 on x86_64 and AArch64. The
RPM metadata identifies the candidate as `1.4.0-0.1.rc1%{?dist}`, while the
application, CLI and AppStream version is `1.4.0-rc.1` (CMake project version
`1.4.0`). Fedora 44 is the Ro-Repo V2 producer target; Fedora 45 has a
separate compatibility set.

Review the [current acceptance evidence](RELEASE-ACCEPTANCE-MATRIX.md) and the
[System Tray and release closure record](TRAY-AND-RELEASE-CLOSURE.md) before
using or distributing candidate builds.

## Highlights

### Added

- System Health diagnostics with exportable reports.
- Expanded hardware, OEM GPU, driver and firmware inventory views.
- More detailed power management and live telemetry views.
- Local AI Runtime Center and runtime capability assessment.
- Separately built read-only preview package and JSON snapshot command.

### Improved

- Adaptive sidebar navigation and page-specific status surfaces.
- Control1 connection status shown in the native System Tray tooltip with
  localized tray labels.
- Shared restore path for tray activation, window restore and secondary GUI
  launches.
- Independent static inventory refresh and view-gated optional telemetry.

### System Tray

- Native desktop menu and theme integration with localized labels.
- Menu entries for Open ro-Control, System Health, System Monitor, Live
  Telemetry, Cooling, Power, Settings and Quit.
- Minimize keeps the GUI running; Close or Quit exits the GUI cleanly. The
  tray does not control system services or expose direct fan/power mutations.
- Single-instance window activation and status updates from Control1 owner
  changes.

### Fixed and security hardening

- Guard Control1 reads and signal handling across owner changes and correlate
  GPU thermal samples with the selected GPU identity.
- Improve driver transaction, unavailable service and pending report states.
- Preserve caller identity and delayed Polkit authorization for GPU selection,
  and keep the preview isolated from the full service, helper and D-Bus policy.

## Open release gates

These gates remain open and are not resolved by this source-code pre-release:

- Independent physical thermal protection: **P0 BLOCKED**.
- Long-running daemon stability: **FAIL**. The historical 30-minute run
  recorded a maximum interval of 1,088 ms against the 375 ms bound.
- Physical OEM and GPU acceptance: **BLOCKED**.
- Installed production image acceptance: **BLOCKED**.
- Live Sentinel and Ro-Store integration: **BLOCKED**. Compatible live
  Navigation1 and Sentinel IPC 1.1 services are required; local protocol
  fixtures cover client behavior only.
- Final user visual acceptance: **OPEN/BLOCKED**.

This release candidate must not be presented as a stable production release.
The `rpm-v1.4.0-rc.1-eval` packages are unsigned evaluation artifacts built by
GitHub Actions from exact commit
`de6fc96e2854f99b5fdca028cc0b7bda1ca81eab` (run `49560639624`). Clean Fedora
container dependency, install, reinstall, CLI and upgrade smoke checks passed
for the published Fedora 44/45 x86_64/AArch64 binary RPMs, but installation on
the production image, Ro-Repo V2 bundle publication and signed production
distribution remain reserved for stable release metadata. Ro-Infrastructure's
automatic dev discovery excludes GitHub prereleases, and no tag or prerelease
may trigger automatic publication to stable, beta, dev, Ro-Repo V2 or the
signed production repository.
