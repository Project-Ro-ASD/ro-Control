# ro-Control documentation

## User documentation

- [Installation and deployment](INSTALL.md)
- [Configuration reference](CONFIGURATION.md)
- [Command-line manual](man/ro-control.1)

## Developer documentation

- [Build and test on Fedora](BUILD.md)
- [Contributing](../CONTRIBUTING.md)
- [Theme maintenance](RO-THEME.md) and [UI component reference](roc-ui-006/COMPONENT-REFERENCE.md)

## Architecture and IPC

- [Architecture and D-Bus IPC](ARCHITECTURE.md)
- [Service ownership and trust boundaries](ADR-001-SERVICE-OWNERSHIP.md)
- [Power architecture](ROC-PWR-001-ARCHITECTURE.md)

## Hardware and security

- [Hardware](ROC-HW-001-COMPATIBILITY.md), [drivers](ROC-DRV-001-COMPATIBILITY.md), and [power](ROC-PWR-001-COMPATIBILITY.md) compatibility
- [Security policy](../SECURITY.md), [authorization architecture](ROC-SEC-001-SECURITY-ARCHITECTURE.md), and [AI access policy](ROC-AI-001-ACCESS-POLICY.md)
- [Security and thermal risk register](roc-rc-001/SECURITY-THERMAL-RISK-REGISTER.md)

## Testing and acceptance

- [RC acceptance matrix](roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md) and [open release blockers](roc-rc-001/KNOWN-ISSUES-AND-RELEASE-BLOCKERS.md)
- [Physical hardware plan](roc-rc-001/PHYSICAL-HARDWARE-TEST-PLAN.md), [read-only preview checklist](roc-rc-001/READ-ONLY-PREVIEW-CHECKLIST.md), and [long-running stability report](roc-rc-001/LONG-RUNNING-STABILITY-REPORT.md)
- [Final QA acceptance record](ROC-QA-001-FINAL-ACCEPTANCE.md) and [RC performance comparison](roc-rc-001/FINAL-PERFORMANCE-COMPARISON.md)

## Packaging and release

- [RC1 release notes](roc-rc-001/RELEASE-NOTES-v1.4.0-rc.1.md) and [changelog](../CHANGELOG.md)
- [Fedora 45 readiness](FEDORA-45.md), [Ro-Repo V2 publishing contract](RELEASE-V2.md), and [production packaging acceptance](roc-rc-001/PRODUCTION-PACKAGING-REPORT.md)
- [Release handoff checklist](roc-rc-001/FINAL-RELEASE-HANDOFF-CHECKLIST.md) and [evaluation RPM source correspondence](roc-rc-001/EVALUATION-RPM-SOURCE.md)
- [Third-party provenance](../THIRD_PARTY_NOTICES.md) and [repository settings procedure](REPOSITORY-GOVERNANCE.md)

## RO-ASD ecosystem integration

- [Ecosystem compatibility matrix](roc-rc-001/ECOSYSTEM-COMPATIBILITY-MATRIX.md)
- [Ro-Store Navigation1](ROC-INT-001-RO-STORE.md), [Ro-Repo metadata](ROC-INT-001-RO-REPO.md), and [Sentinel IPC](ROC-AI-001-SENTINEL-CONTRACT.md)

## Historical development reports

| Report | Classification | Current reference |
| --- | --- | --- |
| [Phase 1 baseline](PHASE-1-BASELINE.md) | Historical starting snapshot | [Service ownership and trust boundaries](ADR-001-SERVICE-OWNERSHIP.md) |
| [System Control Center roadmap](SYSTEM-CONTROL-CENTER-ROADMAP.md) | Historical v1.3.5-era plan | [RC acceptance matrix](roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md) |
| [System Control development report](SYSTEM-CONTROL-DEVELOPMENT-REPORT.md) | Historical implementation chronology | [Architecture](ARCHITECTURE.md) and [RC results](ROC-RC-001-RESULTS.md) |
| [ROC-UI-001 UI/UX audit](ROC-UI-001-UI-UX-AUDIT.md) | Historical design audit | [Design system](ROC-UI-002-DESIGN-SYSTEM.md) and [component reference](roc-ui-006/COMPONENT-REFERENCE.md) |
| [ROC-UI-006 R2 results](ROC-UI-006-R2-RESULTS.md) | Historical adaptive UI testing and visuals | [R4 results](ROC-UI-006-R4-RESULTS.md) and [RC UI acceptance](roc-rc-001/UI-UX-ACCESSIBILITY-REPORT.md) |
| [ROC-PERF-001 results](ROC-PERF-001-RESULTS.md) | Historical method and first measurements | [R3 results](ROC-PERF-001-R3-RESULTS.md) and [RC comparison](roc-rc-001/FINAL-PERFORMANCE-COMPARISON.md) |
| [ROC-PERF-001 R2 results](ROC-PERF-001-R2-RESULTS.md) | Historical measurements and deviations | [R3 results](ROC-PERF-001-R3-RESULTS.md) and [RC stability record](roc-rc-001/LONG-RUNNING-STABILITY-REPORT.md) |

The original UI/UX audit references screenshots absent from the tracked tree
and sibling Ro-Store and Sentinel worktrees. The original report retains those
references as historical evidence pointers. Current acceptance documents
record fixture results and open physical hardware gates.
