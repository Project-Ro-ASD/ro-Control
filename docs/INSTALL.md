# Installation & Deployment Guide

This document details installation, package deployment, system requirements, and service integration for **ro-Control** on **Ro-ASD** and Fedora-based systems.

---

## 1. System Requirements

- **Operating System:** Ro-ASD / Fedora Linux 44 or 45 (automated package coverage; see [Fedora 45 host qualification](FEDORA-45.md)) (x86_64 or aarch64)
- **Desktop Environment:** KDE Plasma 6 (KF6); NVIDIA driver setup requires a detected Wayland session
- **Graphics Hardware:** GPU telemetry is available for supported NVIDIA, AMD, and Intel providers. NVIDIA driver management requires compatible NVIDIA hardware. See the [hardware compatibility matrix](HARDWARE-COMPATIBILITY.md) for provider capabilities and verification status.
- **Privilege Manager:** Polkit (PolicyKit 1.0+)
- **Package Manager:** DNF / RPM

---

## 2. Installing via Package Manager (RPM)

### Direct RPM Installation
Download the RPM for your Fedora release and architecture. For example, the
[v1.4.0-rc.1 evaluation bundle](roc-rc-001/EVALUATION-RPM-SOURCE.md) includes
the following Fedora 44 x86_64 package:

```bash
sudo dnf install ./ro-control-1.4.0-0.1.rc1.fc44.x86_64.rpm
```

Use the downloaded filename for your platform. The evaluation bundle contains
unsigned RPMs. See the [RC1 release notes](roc-rc-001/RELEASE-NOTES-v1.4.0-rc.1.md)
for the evaluation scope and open release gates.

### Installation via KDE Discover

1. Open the downloaded `.rpm` file in **Discover** or double-click it in Dolphin.
2. Review package details (License: `GPL-3.0-or-later`, Publisher: `Sopwit`).
3. Click **Install** and authenticate via the system Polkit dialog.

---

## 3. Package Contents & System Locations

| Component | Path | Description |
| :--- | :--- | :--- |
| **Binary** | `/usr/bin/ro-control` | Main GUI application and CLI dispatcher |
| **Privileged Helper** | `/usr/libexec/ro-control-helper` | Polkit-authenticated driver management backend |
| **Polkit Policy** | `/usr/share/polkit-1/actions/io.github.ProjectRoASD.rocontrol.policy` | Privilege rules for hardware and driver transactions |
| **System Service** | `/usr/lib/systemd/system/ro-control.service` | System-wide thermal guard and hardware monitoring daemon |
| **User Service** | `/usr/lib/systemd/user/ro-control.service` | User-session background D-Bus telemetry service |
| **Desktop Entry** | `/usr/share/applications/io.github.projectroasd.rocontrol.desktop` | Application menu and desktop launcher |
| **AppStream Metadata** | `/usr/share/metainfo/io.github.projectroasd.rocontrol.metainfo.xml` | Discover store catalog metadata and screenshots |
| **Man Page** | `/usr/share/man/man1/ro-control.1.gz` | Manual page (`man ro-control`) |
| **Shell Completions** | `/usr/share/bash-completion/`, `/usr/share/zsh/`, `/usr/share/fish/` | Tab completions for Bash, Zsh, and Fish |

---

## 4. Post-Installation & Service Management

The RPM package automatically runs icon cache and desktop database triggers upon installation.

### Enabling the services

The system service owns hardware monitoring and authorized hardware controls.
D-Bus starts it when ro-Control opens. It ends 30 seconds after ro-Control has
closed, unless it can control the GPU fan and has to protect it, so
`systemctl status` often shows it as inactive.

Enabling it is optional. It protects the GPU fan from startup on then, also
before ro-Control is opened. If it can control no such fan, it ends five minutes
after startup:

```bash
sudo systemctl enable --now ro-control.service
```

The optional user service provides a read-only D-Bus telemetry bridge and
desktop thermal notifications. It keeps the system service running and has it
measure the GPU temperature every 15 seconds. Enable it separately in your
graphical session:

```bash
systemctl --user enable --now ro-control.service
```

### Verifying service status

```bash
systemctl status ro-control.service
systemctl --user status ro-control.service
```

See the [service ownership decision](ADR-001-SERVICE-OWNERSHIP.md) for details.

---

## 5. Uninstallation

To remove ro-Control and clean up system configurations:

```bash
sudo dnf remove -y ro-control
```

Fedora 45 qualification and remaining hardware checks: [FEDORA-45.md](FEDORA-45.md).
