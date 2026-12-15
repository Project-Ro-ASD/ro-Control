# ro-Control v1.4.0 — Release Candidate 1

Draft for review. Proposed Git tag `v1.4.0-rc.1`.

ro-Control adds System Health diagnostics, expanded hardware and firmware
inventory, more detailed power and live telemetry views, and the AI Runtime
Center. The desktop tray offers page shortcuts, a Control1 status tooltip and
a shared window restore path. The tray uses your desktop's native menu and
theme. Close or Quit exits the GUI. Minimize leaves it running.

## Evaluation scope

The RPM build matrix targets Fedora 44 and 45 on x86_64 and AArch64. Review the
[current acceptance evidence](RELEASE-ACCEPTANCE-MATRIX.md) before selecting a
tag target. The separate `ro-control-preview` RPM exposes read-only inventory
and telemetry via its own GUI and JSON snapshot command.

Compatible live Ro-Store Navigation1 and Sentinel IPC 1.1 services are required
for live integration acceptance. Local protocol fixtures cover client behavior.
Real OEM and GPU combinations and installed production images still need
qualification.

## Open release gates

- Independent physical thermal protection is **BLOCKED**.
- The 30-minute daemon timing run is **FAIL**. It recorded a maximum interval
  of 1,088 ms against the 375 ms bound.
- Final user visual review and production deployment are **BLOCKED**.

The candidate package EVR is `1.4.0-0.1.rc1%{?dist}`. The release workflow
builds RC RPMs inside its CI jobs and skips binary artifact uploads and the
Ro-Repo publication path.
Ro-Infrastructure's automatic dev discovery excludes GitHub prereleases. Keep
any later GitHub prerelease separate from the signed distribution channels.
