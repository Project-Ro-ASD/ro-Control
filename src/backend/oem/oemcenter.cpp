#include "oemcenter.h"

#include "system/commandrunner.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QMutexLocker>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrent>

namespace RoControl {

namespace {

struct ToolCacheEntry {
  bool installed = false;
  QString version;
  QString serviceStatus;
  qint64 capturedAtUtcMs = 0;
  bool valid = false;
};

QMutex g_oemToolCacheMutex;
QHash<QString, ToolCacheEntry> g_oemToolCache;

struct VendorProfileSpec {
  QString vendorId;
  QString vendorName;
  QString providerId;
  QString displayName;
  QStringList deviceFamilies;
  QStringList kernelDrivers;
  QStringList vendorPlatformPaths; // relative to sysfsRoot
};

const QList<VendorProfileSpec> &vendorProfileSpecs() {
  static const QList<VendorProfileSpec> kSpecs = {
      {
          QStringLiteral("asus"),
          QStringLiteral("ASUS"),
          QStringLiteral("oem.asus"),
          QStringLiteral("ASUS Device Center"),
          {QStringLiteral("ROG"), QStringLiteral("TUF"),
           QStringLiteral("Zenbook"), QStringLiteral("Vivobook"),
           QStringLiteral("ProArt")},
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi"),
           QStringLiteral("asus_armoury")},
          {QStringLiteral("devices/platform/asus-nb-wmi")},
      },
      {
          QStringLiteral("lenovo"),
          QStringLiteral("Lenovo"),
          QStringLiteral("oem.lenovo"),
          QStringLiteral("Lenovo Device Center"),
          {QStringLiteral("ThinkPad"), QStringLiteral("IdeaPad"),
           QStringLiteral("Legion"), QStringLiteral("Yoga"),
           QStringLiteral("ThinkBook")},
          {QStringLiteral("thinkpad_acpi"), QStringLiteral("ideapad_laptop"),
           QStringLiteral("legion_laptop")},
          {QStringLiteral("devices/platform/thinkpad_acpi"),
           QStringLiteral("bus/platform/drivers/ideapad_acpi")},
      },
      {
          QStringLiteral("msi"),
          QStringLiteral("MSI"),
          QStringLiteral("oem.msi"),
          QStringLiteral("MSI Device Center"),
          {QStringLiteral("Stealth"), QStringLiteral("Raider"),
           QStringLiteral("Katana"), QStringLiteral("Prestige"),
           QStringLiteral("Modern"), QStringLiteral("Summit"),
           QStringLiteral("Claw")},
          {QStringLiteral("msi_ec"), QStringLiteral("msi_wmi"),
           QStringLiteral("msi_laptop")},
          {QStringLiteral("devices/platform/msi-ec"),
           QStringLiteral("devices/platform/msi-laptop-pf")},
      },
      {
          QStringLiteral("dell"),
          QStringLiteral("Dell"),
          QStringLiteral("oem.dell"),
          QStringLiteral("Dell Device Center"),
          {QStringLiteral("XPS"), QStringLiteral("Latitude"),
           QStringLiteral("Precision"), QStringLiteral("Inspiron"),
           QStringLiteral("Alienware"), QStringLiteral("G-Series")},
          {QStringLiteral("dell_laptop"), QStringLiteral("dell_wmi"),
           QStringLiteral("dell_smm_hwmon"), QStringLiteral("alienware_wmi")},
          {QStringLiteral("devices/platform/dell-laptop"),
           QStringLiteral("devices/platform/alienware-wmi")},
      },
      {
          QStringLiteral("hp"),
          QStringLiteral("HP"),
          QStringLiteral("oem.hp"),
          QStringLiteral("HP Device Center"),
          {QStringLiteral("EliteBook"), QStringLiteral("ProBook"),
           QStringLiteral("Spectre"), QStringLiteral("Envy"),
           QStringLiteral("OMEN"), QStringLiteral("Victus"),
           QStringLiteral("ZBook")},
          {QStringLiteral("hp_wmi"), QStringLiteral("hp_bioscfg")},
          {QStringLiteral("devices/platform/hp-wmi")},
      },
      {
          QStringLiteral("acer"),
          QStringLiteral("Acer"),
          QStringLiteral("oem.acer"),
          QStringLiteral("Acer Device Center"),
          {QStringLiteral("Predator"), QStringLiteral("Nitro"),
           QStringLiteral("Swift"), QStringLiteral("Aspire"),
           QStringLiteral("TravelMate")},
          {QStringLiteral("acer_wmi")},
          {QStringLiteral("devices/platform/acer-wmi")},
      },
      {
          QStringLiteral("framework"),
          QStringLiteral("Framework"),
          QStringLiteral("oem.framework"),
          QStringLiteral("Framework Device Center"),
          {QStringLiteral("Laptop 13"), QStringLiteral("Laptop 16"),
           QStringLiteral("Desktop")},
          {QStringLiteral("cros_ec"), QStringLiteral("cros_ec_lpcs"),
           QStringLiteral("framework_laptop")},
          {QStringLiteral("class/chromeos/cros_ec"),
           QStringLiteral("devices/platform/framework_laptop")},
      },
  };
  return kSpecs;
}

const VendorProfileSpec *findVendorSpec(const QString &vendorId) {
  for (const auto &spec : vendorProfileSpecs()) {
    if (spec.vendorId == vendorId) {
      return &spec;
    }
  }
  return nullptr;
}

struct CommunityToolSpec {
  QString id;
  QString displayName;
  QString binaryName; // strictly allowlisted fixed binary name
  QString vendorId;
  QStringList deviceFamilies;
  QString serviceName;
  QStringList requiredDrivers; // any of these loaded implies driver readiness
  QStringList capabilities;
  QString packageName; // "unknown" if not standardized in Fedora repos
  QString packageAvailability;
  QString requiredPrivileges;
  QStringList limitations;

  // ROC-OEM-002 tool integration & RO-Repo metadata
  QString minimumVersion;
  bool isGuiApp = false;
  QString desktopId;
  QString upstreamReference;
  QString distroRepoAvailability;
  bool roRepoRequired = false;
  QStringList supportedArchitectures;
  QStringList supportedDistros;
  QStringList requiredDependencies;
  QString license;
  QString distributionNotes;
  QStringList missingMetadataOrVerification;
};

const QList<CommunityToolSpec> &communityToolSpecs() {
  static const QList<CommunityToolSpec> kTools = {
      {
          QStringLiteral("asusctl"),
          QStringLiteral("asusctl (asus-linux)"),
          QStringLiteral("asusctl"),
          QStringLiteral("asus"),
          {QStringLiteral("ROG"), QStringLiteral("TUF"),
           QStringLiteral("Zenbook"), QStringLiteral("Vivobook"),
           QStringLiteral("ProArt")},
          QStringLiteral("asusd.service"),
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi"),
           QStringLiteral("asus_armoury")},
          {QStringLiteral("platform_performance_profile"),
           QStringLiteral("battery_charge_limit"),
           QStringLiteral("keyboard_backlight"), QStringLiteral("rgb_lighting"),
           QStringLiteral("fan_profile")},
          QStringLiteral("asusctl"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
               "Requires asusd daemon and ASUS WMI/Armoury kernel support."),
           QStringLiteral(
               "CLI/daemon tool; battery charge limit uses documented asusd "
               "D-Bus interface when active.")},
          QStringLiteral("4.0.0"),
          false,
          QString(),
          QStringLiteral("https://gitlab.com/asus-linux/asusctl"),
          QStringLiteral("third_party_copr"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("asusd"), QStringLiteral("dbus"),
           QStringLiteral("kernel-modules (asus-nb-wmi)")},
          QStringLiteral("MPL-2.0"),
          QStringLiteral(
              "Upstream maintained via Fedora COPR (lukenukem/asus-linux); "
              "RO-Repo packaging recommended for signed Ro-ASD delivery."),
          {QStringLiteral("RO-Repo build/signing pipeline not yet verified"),
           QStringLiteral("Live Fedora 44/45 COPR/RO-Repo availability "
                          "unverified offline")},
      },
      {
          QStringLiteral("supergfxctl"),
          QStringLiteral("supergfxctl"),
          QStringLiteral("supergfxctl"),
          QStringLiteral("asus"),
          {QStringLiteral("ROG"), QStringLiteral("TUF"),
           QStringLiteral("Zenbook")},
          QStringLiteral("supergfxd.service"),
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi")},
          {QStringLiteral("graphics_mode"),
           QStringLiteral("mux_render_offload")},
          QStringLiteral("supergfxctl"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
               "Hybrid/MUX switching requires compatible dual-GPU hardware and "
               "supergfxd."),
           QStringLiteral(
               "Risky MUX/GPU mode changes are delegated to verified vendor "
               "tools and never auto-switched by ro-Control.")},
          QStringLiteral("5.0.0"),
          false,
          QString(),
          QStringLiteral("https://gitlab.com/asus-linux/supergfxctl"),
          QStringLiteral("third_party_copr"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("supergfxd"), QStringLiteral("dbus"),
           QStringLiteral("systemd")},
          QStringLiteral("MPL-2.0"),
          QStringLiteral(
              "Upstream maintained via Fedora COPR (lukenukem/asus-linux); "
              "RO-Repo packaging recommended for signed delivery."),
          {QStringLiteral("RO-Repo build/signing pipeline not yet verified"),
           QStringLiteral("Dual-GPU physical hardware verification required")},
      },
      {
          QStringLiteral("rog-control-center"),
          QStringLiteral("ROG Control Center"),
          QStringLiteral("rog-control-center"),
          QStringLiteral("asus"),
          {QStringLiteral("ROG"), QStringLiteral("TUF")},
          QStringLiteral("asusd.service"),
          {QStringLiteral("asus_nb_wmi"), QStringLiteral("asus_wmi"),
           QStringLiteral("asus_armoury")},
          {QStringLiteral("fan_profile"), QStringLiteral("rgb_lighting"),
           QStringLiteral("battery_charge_limit"),
           QStringLiteral("graphics_mode")},
          QStringLiteral("asusctl-rog-gui"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Upstream GUI companion for asusd; launches in user graphical "
              "session for fan curves, RGB Aura, and MUX controls.")},
          QStringLiteral("4.0.0"),
          true,
          QStringLiteral("rog-control-center.desktop"),
          QStringLiteral("https://gitlab.com/asus-linux/asusctl"),
          QStringLiteral("third_party_copr"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("asusctl"), QStringLiteral("asusd")},
          QStringLiteral("MPL-2.0"),
          QStringLiteral(
              "Subpackage of asusctl in COPR; RO-Repo packaging recommended "
              "with desktop AppStream metadata."),
          {QStringLiteral("AppStream metadata and RO-Repo RPM verification "
                          "pending")},
      },
      {
          QStringLiteral("framework-tool"),
          QStringLiteral("Framework System Tool (framework_tool)"),
          QStringLiteral("framework_tool"),
          QStringLiteral("framework"),
          {QStringLiteral("Laptop 13"), QStringLiteral("Laptop 16"),
           QStringLiteral("Desktop")},
          QString(),
          {QStringLiteral("cros_ec"), QStringLiteral("cros_ec_lpcs"),
           QStringLiteral("framework_laptop")},
          {QStringLiteral("battery_charge_limit"),
           QStringLiteral("vendor_power_management")},
          QStringLiteral("unknown"),
          QStringLiteral("unverified"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
              "Official Framework CLI utility; direct EC/charge control "
              "requires elevated privileges and is not packaged in official "
              "Fedora repos.")},
          QString(),
          false,
          QString(),
          QStringLiteral(
              "https://github.com/FrameworkComputer/framework-system"),
          QStringLiteral("upstream_only"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("kernel-modules (cros_ec / framework_laptop)")},
          QStringLiteral("BSD-3-Clause"),
          QStringLiteral(
              "Upstream Rust CLI; requires verified RPM spec and package ID "
              "before RO-Repo publication."),
          {QStringLiteral("Fedora/RO-Repo RPM package ID is unknown"),
           QStringLiteral("Requires signed RPM spec and hardware QA")},
      },
      {
          QStringLiteral("fw-ectool"),
          QStringLiteral("Framework EC Tool (ectool)"),
          QStringLiteral("ectool"),
          QStringLiteral("framework"),
          {QStringLiteral("Laptop 13"), QStringLiteral("Laptop 16")},
          QString(),
          {QStringLiteral("cros_ec"), QStringLiteral("cros_ec_lpcs"),
           QStringLiteral("framework_laptop")},
          {QStringLiteral("battery_charge_limit"),
           QStringLiteral("fan_profile"),
           QStringLiteral("vendor_power_management")},
          QStringLiteral("unknown"),
          QStringLiteral("unverified"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
              "Direct EC access requires root privileges and cros_ec driver; "
              "package ID is not standardized in Fedora repos.")},
          QString(),
          false,
          QString(),
          QStringLiteral("https://github.com/DHowett/framework-ec"),
          QStringLiteral("upstream_only"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("kernel-modules (cros_ec_lpcs)")},
          QStringLiteral("BSD-3-Clause"),
          QStringLiteral(
              "Community Framework EC tool; high-risk EC writes are never "
              "invoked directly by ro-Control."),
          {QStringLiteral("Fedora/RO-Repo RPM package ID is unknown"),
           QStringLiteral("Security & privilege boundary review required")},
      },
      {
          QStringLiteral("tlp"),
          QStringLiteral("TLP Power & Battery Management"),
          QStringLiteral("tlp"),
          QStringLiteral("lenovo"),
          {QStringLiteral("ThinkPad"), QStringLiteral("IdeaPad"),
           QStringLiteral("ThinkBook")},
          QStringLiteral("tlp.service"),
          {QStringLiteral("thinkpad_acpi"), QStringLiteral("ideapad_laptop")},
          {QStringLiteral("battery_charge_limit"),
           QStringLiteral("battery_protection"),
           QStringLiteral("vendor_power_management")},
          QStringLiteral("tlp"),
          QStringLiteral("available_known_repo"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
              "Conflicts with power-profiles-daemon if both services are "
              "enabled simultaneously; ro-Control never auto-enables TLP.")},
          QString(),
          false,
          QString(),
          QStringLiteral("https://github.com/linrunner/TLP"),
          QStringLiteral("official_fedora_repo"),
          false,
          {QStringLiteral("x86_64"), QStringLiteral("aarch64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("systemd"),
           QStringLiteral("kernel-modules (thinkpad_acpi)")},
          QStringLiteral("GPL-2.0-or-later"),
          QStringLiteral(
              "Available in standard Fedora repositories; RO-Repo packaging "
              "not required."),
          {QStringLiteral(
              "Service conflict check with power-profiles-daemon required")},
      },
      {
          QStringLiteral("lenovolegionlinux"),
          QStringLiteral("Lenovo Legion Linux GUI"),
          QStringLiteral("legion_gui"),
          QStringLiteral("lenovo"),
          {QStringLiteral("Legion")},
          QString(),
          {QStringLiteral("legion_laptop")},
          {QStringLiteral("fan_profile"), QStringLiteral("rgb_lighting"),
           QStringLiteral("battery_protection"),
           QStringLiteral("vendor_power_management")},
          QStringLiteral("unknown"),
          QStringLiteral("unverified"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Requires out-of-tree legion_laptop kernel module; not in "
              "official Fedora repositories.")},
          QString(),
          true,
          QStringLiteral("legion_gui.desktop"),
          QStringLiteral("https://github.com/johnfanv2/LenovoLegionLinux"),
          QStringLiteral("upstream_only"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("legion_laptop kmod"), QStringLiteral("python3-qt6")},
          QStringLiteral("GPL-2.0-only"),
          QStringLiteral(
              "Out-of-tree kernel module + GUI; requires Secure Boot / kmod "
              "review before RO-Repo packaging."),
          {QStringLiteral("Fedora/RO-Repo RPM package ID is unknown"),
           QStringLiteral("Kernel module signing & Secure Boot compatibility "
                          "unverified")},
      },
      {
          QStringLiteral("mcontrolcenter"),
          QStringLiteral("MControlCenter (MSI)"),
          QStringLiteral("mcontrolcenter"),
          QStringLiteral("msi"),
          {QStringLiteral("Stealth"), QStringLiteral("Raider"),
           QStringLiteral("Katana"), QStringLiteral("Prestige"),
           QStringLiteral("Modern"), QStringLiteral("Summit")},
          QString(),
          {QStringLiteral("msi_ec"), QStringLiteral("msi_wmi"),
           QStringLiteral("msi_laptop")},
          {QStringLiteral("battery_charge_limit"),
           QStringLiteral("fan_profile"), QStringLiteral("keyboard_backlight"),
           QStringLiteral("vendor_power_management")},
          QStringLiteral("unknown"),
          QStringLiteral("third_party_copr_or_upstream"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Requires msi_ec kernel driver for full EC feature support; "
              "fan/EC writes are delegated to MControlCenter GUI.")},
          QString(),
          true,
          QStringLiteral("mcontrolcenter.desktop"),
          QStringLiteral("https://github.com/dmitry-s93/MControlCenter"),
          QStringLiteral("third_party_copr"),
          true,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("msi-ec driver"), QStringLiteral("qt6-qtbase")},
          QStringLiteral("GPL-3.0-only"),
          QStringLiteral(
              "Community Qt GUI for MSI laptops; requires verified RPM package "
              "ID and RO-Repo build pipeline."),
          {QStringLiteral("Standardized Fedora/RO-Repo package ID is unknown"),
           QStringLiteral(
               "msi-ec kernel driver compatibility varies by model")},
      },
      {
          QStringLiteral("smbios-utils"),
          QStringLiteral("Dell libsmbios Thermal & Power Utilities"),
          QStringLiteral("smbios-thermal-ctl"),
          QStringLiteral("dell"),
          {QStringLiteral("XPS"), QStringLiteral("Latitude"),
           QStringLiteral("Precision"), QStringLiteral("Inspiron"),
           QStringLiteral("Alienware"), QStringLiteral("G-Series")},
          QString(),
          {QStringLiteral("dell_laptop"), QStringLiteral("dell_wmi"),
           QStringLiteral("dell_smm_hwmon")},
          {QStringLiteral("platform_performance_profile"),
           QStringLiteral("vendor_power_management")},
          QStringLiteral("smbios-utils-python"),
          QStringLiteral("available_known_repo"),
          QStringLiteral("root_daemon"),
          {QStringLiteral(
              "CLI utility requiring root privileges for SMBIOS thermal "
              "writes; ro-Control uses read-only detection or "
              "power-profiles-daemon instead.")},
          QString(),
          false,
          QString(),
          QStringLiteral("https://github.com/dell/libsmbios"),
          QStringLiteral("official_fedora_repo"),
          false,
          {QStringLiteral("x86_64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("libsmbios"), QStringLiteral("python3")},
          QStringLiteral("GPL-2.0-or-later OR OSL-2.1"),
          QStringLiteral(
              "Available in standard Fedora repositories; RO-Repo packaging "
              "not required."),
          {QStringLiteral(
              "Direct SMBIOS writes require root and vary by Dell BIOS")},
      },
      {
          QStringLiteral("fwupd-hp"),
          QStringLiteral("Linux Vendor Firmware Service (fwupd)"),
          QStringLiteral("fwupdmgr"),
          QStringLiteral("hp"),
          {QStringLiteral("EliteBook"), QStringLiteral("ProBook"),
           QStringLiteral("Spectre"), QStringLiteral("Envy"),
           QStringLiteral("OMEN"), QStringLiteral("Victus"),
           QStringLiteral("ZBook")},
          QStringLiteral("fwupd.service"),
          {QStringLiteral("hp_wmi"), QStringLiteral("hp_bioscfg")},
          {QStringLiteral("vendor_power_management")},
          QStringLiteral("fwupd"),
          QStringLiteral("available_known_repo"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "HP relies on standard hp_wmi/hp_bioscfg kernel drivers and "
              "power-profiles-daemon; no standardized official Linux HP GUI "
              "exists. Firmware flashing is out of scope for ro-Control.")},
          QString(),
          false,
          QString(),
          QStringLiteral("https://github.com/fwupd/fwupd"),
          QStringLiteral("official_fedora_repo"),
          false,
          {QStringLiteral("x86_64"), QStringLiteral("aarch64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("dbus"), QStringLiteral("polkit")},
          QStringLiteral("LGPL-2.1-or-later"),
          QStringLiteral(
              "Official Fedora package; read-only OEM ecosystem status only."),
          {QStringLiteral(
              "No standardized upstream Linux GUI for HP OMEN/EliteBook fan "
              "or RGB control")},
      },
      {
          QStringLiteral("fwupd-acer"),
          QStringLiteral("Linux Vendor Firmware Service (fwupd)"),
          QStringLiteral("fwupdmgr"),
          QStringLiteral("acer"),
          {QStringLiteral("Predator"), QStringLiteral("Nitro"),
           QStringLiteral("Swift"), QStringLiteral("Aspire"),
           QStringLiteral("TravelMate")},
          QStringLiteral("fwupd.service"),
          {QStringLiteral("acer_wmi")},
          {QStringLiteral("vendor_power_management")},
          QStringLiteral("fwupd"),
          QStringLiteral("available_known_repo"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Acer Linux support relies on mainline acer_wmi and "
              "power-profiles-daemon; third-party Acer Predator/Nitro EC "
              "tools are unstandardized and not auto-integrated.")},
          QString(),
          false,
          QString(),
          QStringLiteral("https://github.com/fwupd/fwupd"),
          QStringLiteral("official_fedora_repo"),
          false,
          {QStringLiteral("x86_64"), QStringLiteral("aarch64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("dbus"), QStringLiteral("polkit")},
          QStringLiteral("LGPL-2.1-or-later"),
          QStringLiteral(
              "Official Fedora package; read-only OEM ecosystem status only."),
          {QStringLiteral(
              "No standardized upstream Linux GUI for Acer Predator/Nitro fan "
              "or RGB control")},
      },
      {
          QStringLiteral("power-profiles-daemon"),
          QStringLiteral("power-profiles-daemon"),
          QStringLiteral("powerprofilesctl"),
          QStringLiteral("generic"),
          {QStringLiteral("Generic Linux")},
          QStringLiteral("power-profiles-daemon.service"),
          {},
          {QStringLiteral("platform_performance_profile")},
          QStringLiteral("power-profiles-daemon"),
          QStringLiteral("available_known_repo"),
          QStringLiteral("polkit_or_dbus"),
          {QStringLiteral(
              "Provides standard Linux platform performance profiles via "
              "documented D-Bus interface when supported by firmware.")},
          QString(),
          false,
          QString(),
          QStringLiteral(
              "https://gitlab.freedesktop.org/upower/power-profiles-daemon"),
          QStringLiteral("official_fedora_repo"),
          false,
          {QStringLiteral("x86_64"), QStringLiteral("aarch64")},
          {QStringLiteral("Fedora 44"), QStringLiteral("Fedora 45")},
          {QStringLiteral("dbus"), QStringLiteral("polkit"),
           QStringLiteral("upower")},
          QStringLiteral("GPL-3.0-or-later"),
          QStringLiteral(
              "Standard Fedora desktop package; RO-Repo packaging not "
              "required."),
          {},
      },
  };
  return kTools;
}

const CommunityToolSpec *findToolSpec(const QString &toolId) {
  for (const auto &spec : communityToolSpecs()) {
    if (spec.id == toolId) {
      return &spec;
    }
  }
  return nullptr;
}

QString readTrimmed(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  return QString::fromUtf8(f.readAll()).trimmed();
}

bool isAllowlistedToolBinary(const QString &binaryName) {
  static const QSet<QString> kAllowed = {
      QStringLiteral("asusctl"),
      QStringLiteral("supergfxctl"),
      QStringLiteral("rog-control-center"),
      QStringLiteral("framework_tool"),
      QStringLiteral("ectool"),
      QStringLiteral("tlp"),
      QStringLiteral("legion_gui"),
      QStringLiteral("mcontrolcenter"),
      QStringLiteral("smbios-thermal-ctl"),
      QStringLiteral("fwupdmgr"),
      QStringLiteral("powerprofilesctl"),
      QStringLiteral("ro-store"),
      QStringLiteral("systemctl"),
  };
  return kAllowed.contains(binaryName);
}

bool isAllowlistedGuiBinary(const QString &binaryName) {
  static const QSet<QString> kAllowedGui = {
      QStringLiteral("rog-control-center"),
      QStringLiteral("legion_gui"),
      QStringLiteral("mcontrolcenter"),
      QStringLiteral("ro-store"),
  };
  return kAllowedGui.contains(binaryName);
}

QString extractVersionToken(const QString &output) {
  static const QRegularExpression kVerRe(
      QStringLiteral(R"((\d+\.\d+(?:\.\d+)?(?:[-+][A-Za-z0-9._-]+)?))"));
  const auto match = kVerRe.match(output);
  if (match.hasMatch()) {
    return match.captured(1).trimmed();
  }
  return {};
}

QString probeToolVersionDefault(const QString &binaryName) {
  if (!isAllowlistedToolBinary(binaryName) ||
      !HardwareProbe::isToolAvailable(binaryName)) {
    return {};
  }
  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 1000;
  const auto res = runner.run(binaryName, {QStringLiteral("--version")}, opts);
  const QString combined =
      (res.stdout + QLatin1Char('\n') + res.stderr).trimmed();
  return extractVersionToken(combined);
}

QString probeServiceStatusDefault(const QString &serviceName) {
  if (serviceName.isEmpty()) {
    return QStringLiteral("not_applicable");
  }
  if (!HardwareProbe::isToolAvailable(QStringLiteral("systemctl"))) {
    return QStringLiteral("unknown");
  }
  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 1000;
  const auto res = runner.run(QStringLiteral("systemctl"),
                              {QStringLiteral("is-active"), serviceName}, opts);
  const QString out = res.stdout.trimmed().toLower();
  if (out == QStringLiteral("active")) {
    return QStringLiteral("active");
  }
  if (out == QStringLiteral("inactive") || out == QStringLiteral("failed") ||
      out == QStringLiteral("deactivating")) {
    return QStringLiteral("inactive");
  }
  if (res.stderr.contains(QStringLiteral("could not be found"),
                          Qt::CaseInsensitive) ||
      out == QStringLiteral("not-found")) {
    return QStringLiteral("not_found");
  }
  return QStringLiteral("unknown");
}

bool isGraphicalSessionDefault() {
  const QString wayland = qEnvironmentVariable("WAYLAND_DISPLAY").trimmed();
  const QString x11 = qEnvironmentVariable("DISPLAY").trimmed();
  const QString sessionType =
      qEnvironmentVariable("XDG_SESSION_TYPE").trimmed().toLower();
  return !wayland.isEmpty() || !x11.isEmpty() ||
         sessionType == QStringLiteral("wayland") ||
         sessionType == QStringLiteral("x11");
}

bool hasDesktopEntryDefault(const QString &desktopId) {
  if (desktopId.isEmpty() || desktopId.contains(QLatin1Char('/')) ||
      desktopId.contains(QStringLiteral(".."))) {
    return false;
  }
  const QStringList searchDirs =
      QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
  for (const QString &dir : searchDirs) {
    if (QFileInfo::exists(dir + QLatin1Char('/') + desktopId)) {
      return true;
    }
  }
  return QFileInfo::exists(QStringLiteral("/usr/share/applications/") +
                           desktopId);
}

QString resolveSysfsRoot(const OemProbeHooks &hooks) {
  if (!hooks.sysfsRoot.trimmed().isEmpty()) {
    return hooks.sysfsRoot.trimmed();
  }
  const QString envRoot =
      qEnvironmentVariable("RO_CONTROL_OEM_SYSFS_ROOT").trimmed();
  if (!envRoot.isEmpty()) {
    return envRoot;
  }
  return QStringLiteral("/sys");
}

bool checkKernelDriverLoaded(const QString &driverName,
                             const QString &sysfsRoot,
                             const OemProbeHooks &hooks) {
  if (hooks.isModuleLoaded) {
    return hooks.isModuleLoaded(driverName);
  }
  if (HardwareProbe::isKernelModuleLoaded(driverName)) {
    return true;
  }
  QString altName = driverName;
  altName.replace(QLatin1Char('-'), QLatin1Char('_'));
  return QDir(sysfsRoot + QStringLiteral("/module/") + driverName).exists() ||
         QDir(sysfsRoot + QStringLiteral("/module/") + altName).exists();
}

bool queryKbdBacklightUpowerDefault(int *currentLevel, int *maxLevel) {
  QDBusConnection bus = QDBusConnection::systemBus();
  if (!bus.isConnected()) {
    return false;
  }
  QDBusInterface kbd(QStringLiteral("org.freedesktop.UPower"),
                     QStringLiteral("/org/freedesktop/UPower/KbdBacklight"),
                     QStringLiteral("org.freedesktop.UPower.KbdBacklight"),
                     bus);
  if (!kbd.isValid()) {
    return false;
  }
  const QDBusReply<int> maxReply = kbd.call(QStringLiteral("GetMaxBrightness"));
  const QDBusReply<int> curReply = kbd.call(QStringLiteral("GetBrightness"));
  if (!maxReply.isValid() || !curReply.isValid() || maxReply.value() <= 0) {
    return false;
  }
  if (currentLevel) {
    *currentLevel = curReply.value();
  }
  if (maxLevel) {
    *maxLevel = maxReply.value();
  }
  return true;
}

OemActionResult setPowerProfileViaDbus(const QString &profile) {
  OemActionResult result;
  result.actionId = QStringLiteral("set_performance_profile");
  result.targetId = QStringLiteral("platform_profile");
  result.requestedValue = profile;
  result.userConfirmed = true;

  QDBusConnection bus = QDBusConnection::systemBus();
  if (!bus.isConnected()) {
    result.status = QStringLiteral("failed");
    result.message = QStringLiteral("System D-Bus is unavailable.");
    result.errorDetail = bus.lastError().message();
    return result;
  }

  struct PpdEndpoint {
    const char *service;
    const char *path;
    const char *iface;
  };
  static const PpdEndpoint kEndpoints[] = {
      {"org.freedesktop.UPower.PowerProfiles",
       "/org/freedesktop/UPower/PowerProfiles",
       "org.freedesktop.UPower.PowerProfiles"},
      {"net.hadess.PowerProfiles", "/net/hadess/PowerProfiles",
       "net.hadess.PowerProfiles"},
  };

  for (const auto &ep : kEndpoints) {
    QDBusInterface props(
        QString::fromLatin1(ep.service), QString::fromLatin1(ep.path),
        QStringLiteral("org.freedesktop.DBus.Properties"), bus);
    if (!props.isValid()) {
      continue;
    }
    const QDBusMessage setReply =
        props.call(QStringLiteral("Set"), QString::fromLatin1(ep.iface),
                   QStringLiteral("ActiveProfile"),
                   QVariant::fromValue(QDBusVariant(profile)));
    if (setReply.type() == QDBusMessage::ErrorMessage) {
      result.status = QStringLiteral("failed");
      result.message =
          QStringLiteral("Power profiles daemon rejected profile '%1'.")
              .arg(profile);
      result.errorDetail = setReply.errorMessage();
      return result;
    }

    // Re-read ActiveProfile to verify the state transition.
    const QDBusReply<QDBusVariant> getReply =
        props.call(QStringLiteral("Get"), QString::fromLatin1(ep.iface),
                   QStringLiteral("ActiveProfile"));
    if (!getReply.isValid()) {
      result.status = QStringLiteral("verification_failed");
      result.message = QStringLiteral(
          "Profile write succeeded, but re-read verification failed.");
      result.errorDetail = getReply.error().message();
      return result;
    }

    result.verifiedValue = getReply.value().variant().toString().trimmed();
    if (result.verifiedValue == profile) {
      result.success = true;
      result.status = QStringLiteral("applied");
      result.message =
          QStringLiteral("Performance profile set to '%1' and verified.")
              .arg(result.verifiedValue);
    } else {
      result.status = QStringLiteral("verification_failed");
      result.message =
          QStringLiteral("Requested '%1', but daemon reported '%2'.")
              .arg(profile, result.verifiedValue);
    }
    return result;
  }

  result.status = QStringLiteral("failed");
  result.message =
      QStringLiteral("power-profiles-daemon D-Bus service is not reachable.");
  return result;
}

OemActionResult setAsusBatteryChargeLimitViaDbus(const QString &batteryName,
                                                 int percent) {
  OemActionResult result;
  result.actionId = QStringLiteral("set_battery_charge_limit");
  result.targetId = batteryName;
  result.requestedValue = QString::number(percent);
  result.userConfirmed = true;

  QDBusConnection bus = QDBusConnection::systemBus();
  if (!bus.isConnected()) {
    result.status = QStringLiteral("failed");
    result.message = QStringLiteral("System D-Bus is unavailable.");
    result.errorDetail = bus.lastError().message();
    return result;
  }

  QDBusInterface props(QStringLiteral("org.asuslinux.Daemon"),
                       QStringLiteral("/org/asuslinux/Platform"),
                       QStringLiteral("org.freedesktop.DBus.Properties"), bus);
  if (!props.isValid()) {
    result.status = QStringLiteral("failed");
    result.message =
        QStringLiteral("asusd D-Bus platform interface is not reachable.");
    result.errorDetail = props.lastError().message();
    return result;
  }

  const QDBusMessage setReply = props.call(
      QStringLiteral("Set"), QStringLiteral("org.asuslinux.Platform"),
      QStringLiteral("ChargeControlEndThreshold"),
      QVariant::fromValue(QDBusVariant(static_cast<quint8>(percent))));
  if (setReply.type() == QDBusMessage::ErrorMessage) {
    result.status = QStringLiteral("failed");
    result.message =
        QStringLiteral("asusd rejected battery charge limit %1%.").arg(percent);
    result.errorDetail = setReply.errorMessage();
    return result;
  }

  const QDBusReply<QDBusVariant> getReply = props.call(
      QStringLiteral("Get"), QStringLiteral("org.asuslinux.Platform"),
      QStringLiteral("ChargeControlEndThreshold"));
  if (!getReply.isValid()) {
    result.status = QStringLiteral("verification_failed");
    result.message = QStringLiteral(
        "Charge limit write succeeded, but re-read verification failed.");
    result.errorDetail = getReply.error().message();
    return result;
  }

  const int verified = getReply.value().variant().toInt();
  result.verifiedValue = QString::number(verified);
  if (verified == percent) {
    result.success = true;
    result.status = QStringLiteral("applied");
    result.message =
        QStringLiteral("Battery charge limit set to %1% on %2 and verified.")
            .arg(verified)
            .arg(batteryName);
  } else {
    result.status = QStringLiteral("verification_failed");
    result.message = QStringLiteral("Requested %1%, but asusd reported %2%.")
                         .arg(percent)
                         .arg(verified);
  }
  return result;
}

OemActionResult setKeyboardBacklightViaUpowerDbus(const QString &deviceId,
                                                  int level) {
  OemActionResult result;
  result.actionId = QStringLiteral("set_keyboard_backlight");
  result.targetId = deviceId;
  result.requestedValue = QString::number(level);
  result.userConfirmed = true;

  QDBusConnection bus = QDBusConnection::systemBus();
  if (!bus.isConnected()) {
    result.status = QStringLiteral("failed");
    result.message = QStringLiteral("System D-Bus is unavailable.");
    result.errorDetail = bus.lastError().message();
    return result;
  }

  QDBusInterface kbd(QStringLiteral("org.freedesktop.UPower"),
                     QStringLiteral("/org/freedesktop/UPower/KbdBacklight"),
                     QStringLiteral("org.freedesktop.UPower.KbdBacklight"),
                     bus);
  if (!kbd.isValid()) {
    result.status = QStringLiteral("failed");
    result.message =
        QStringLiteral("UPower KbdBacklight D-Bus interface is not reachable.");
    result.errorDetail = kbd.lastError().message();
    return result;
  }

  const QDBusMessage setReply =
      kbd.call(QStringLiteral("SetBrightness"), level);
  if (setReply.type() == QDBusMessage::ErrorMessage) {
    result.status = QStringLiteral("failed");
    result.message =
        QStringLiteral("UPower rejected keyboard backlight level %1.")
            .arg(level);
    result.errorDetail = setReply.errorMessage();
    return result;
  }

  const QDBusReply<int> getReply = kbd.call(QStringLiteral("GetBrightness"));
  if (!getReply.isValid()) {
    result.status = QStringLiteral("verification_failed");
    result.message = QStringLiteral(
        "Keyboard backlight write succeeded, but re-read verification failed.");
    result.errorDetail = getReply.error().message();
    return result;
  }

  const int verified = getReply.value();
  result.verifiedValue = QString::number(verified);
  if (verified == level) {
    result.success = true;
    result.status = QStringLiteral("applied");
    result.message =
        QStringLiteral("Keyboard backlight set to level %1 and verified.")
            .arg(verified);
  } else {
    result.status = QStringLiteral("verification_failed");
    result.message =
        QStringLiteral("Requested level %1, but UPower reported %2.")
            .arg(level)
            .arg(verified);
  }
  return result;
}

bool launchAllowlistedAppDefault(const QString &launchMethod,
                                 const QString &target) {
  if (launchMethod == QStringLiteral("desktop_entry")) {
    if (target.isEmpty() || target.contains(QLatin1Char('/')) ||
        target.contains(QStringLiteral(".."))) {
      return false;
    }
    if (HardwareProbe::isToolAvailable(QStringLiteral("gtk-launch"))) {
      return QProcess::startDetached(QStringLiteral("gtk-launch"), {target});
    }
    if (HardwareProbe::isToolAvailable(QStringLiteral("kioclient"))) {
      const QString fullPath =
          QStringLiteral("/usr/share/applications/") + target;
      if (QFileInfo::exists(fullPath)) {
        return QProcess::startDetached(QStringLiteral("kioclient"),
                                       {QStringLiteral("exec"), fullPath});
      }
    }
    return false;
  }
  if (launchMethod == QStringLiteral("allowlisted_binary")) {
    if (!isAllowlistedGuiBinary(target) ||
        !HardwareProbe::isToolAvailable(target)) {
      return false;
    }
    return QProcess::startDetached(target, {});
  }
  return false;
}

} // namespace

OemCenter::OemCenter(QObject *parent) : QObject(parent) {}

void OemCenter::setProbeHooks(const OemProbeHooks &hooks) { m_hooks = hooks; }

void OemCenter::setToolCacheTtlMs(qint64 ttlMs) {
  m_toolCacheTtlMs = qMax<qint64>(0, ttlMs);
}

QVariantMap OemCenter::identity() const {
  return m_snapshot.identity.toVariantMap();
}

QVariantMap OemCenter::activeProvider() const {
  return m_snapshot.activeProvider.toVariantMap();
}

QVariantList OemCenter::capabilities() const {
  QVariantList out;
  out.reserve(m_snapshot.activeProvider.capabilities.size());
  for (const auto &cap : m_snapshot.activeProvider.capabilities) {
    out.append(cap.toVariantMap());
  }
  return out;
}

QVariantList OemCenter::tools() const {
  QVariantList out;
  out.reserve(m_snapshot.activeProvider.tools.size());
  for (const auto &tool : m_snapshot.activeProvider.tools) {
    out.append(tool.toVariantMap());
  }
  return out;
}

QVariantList OemCenter::packageRecommendations() const {
  QVariantList out;
  out.reserve(m_snapshot.packageRecommendations.size());
  for (const auto &rec : m_snapshot.packageRecommendations) {
    out.append(rec.toVariantMap());
  }
  return out;
}

QVariantMap OemCenter::roStoreBoundary() const {
  return m_snapshot.roStoreBoundary.toVariantMap();
}

QVariantMap OemCenter::performanceProfile() const {
  return m_snapshot.performanceProfile.toVariantMap();
}

QVariantMap OemCenter::batteryManagement() const {
  return m_snapshot.batteryManagement.toVariantMap();
}

QVariantMap OemCenter::keyboardBacklight() const {
  return m_snapshot.keyboardBacklight.toVariantMap();
}

QVariantMap OemCenter::cooling() const {
  return m_snapshot.cooling.toVariantMap();
}

QVariantMap OemCenter::graphics() const {
  return m_snapshot.graphics.toVariantMap();
}

QVariantMap OemCenter::lastActionResult() const {
  return m_lastActionResult.toVariantMap();
}

QStringList OemCenter::supportedVendorIds() {
  QStringList ids;
  for (const auto &spec : vendorProfileSpecs()) {
    ids.append(spec.vendorId);
  }
  return ids;
}

bool OemCenter::isValidPackageId(const QString &packageId) {
  const QString trimmed = packageId.trimmed();
  if (trimmed.isEmpty() ||
      trimmed.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) == 0) {
    return false;
  }
  static const QRegularExpression kPkgRe(
      QStringLiteral(R"(^[A-Za-z0-9][A-Za-z0-9._+-]{0,127}$)"));
  if (!kPkgRe.match(trimmed).hasMatch()) {
    return false;
  }
  if (trimmed.contains(QStringLiteral(".."))) {
    return false;
  }
  return true;
}

bool OemCenter::isVersionAtLeast(const QString &actual,
                                 const QString &minimum) {
  if (minimum.trimmed().isEmpty()) {
    return true;
  }
  static const QRegularExpression kParts(
      QStringLiteral(R"(^(\d+)(?:\.(\d+))?(?:\.(\d+))?)"));
  const auto aMatch = kParts.match(actual.trimmed());
  const auto mMatch = kParts.match(minimum.trimmed());
  if (!aMatch.hasMatch() || !mMatch.hasMatch()) {
    return false;
  }
  for (int i = 1; i <= 3; ++i) {
    const int a = aMatch.captured(i).toInt();
    const int m = mMatch.captured(i).toInt();
    if (a != m) {
      return a > m;
    }
  }
  return true;
}

void OemCenter::invalidateToolCache() {
  QMutexLocker locker(&g_oemToolCacheMutex);
  g_oemToolCache.clear();
}

void OemCenter::recordActionResult(const OemActionResult &result) {
  m_lastActionResult = result;
  emit actionCompleted(result.toVariantMap());
}

OemCenterSnapshot OemCenter::evaluateSnapshot(bool forceRefresh) {
  OemCenterSnapshot snap;
  const qint64 nowMs = m_hooks.nowUtcMs ? m_hooks.nowUtcMs()
                                        : QDateTime::currentMSecsSinceEpoch();
  snap.capturedAtUtcMs = nowMs;

  const QString sysfsRoot = resolveSysfsRoot(m_hooks);
  const bool graphicalSession = m_hooks.isGraphicalSession
                                    ? m_hooks.isGraphicalSession()
                                    : isGraphicalSessionDefault();

  // 1. Hardware brand & model identity (static DMI cached in HardwareProbe).
  snap.identity =
      m_hooks.queryIdentity
          ? m_hooks.queryIdentity(forceRefresh)
          : HardwareProbe::queryVendorHardwareIdentity(forceRefresh);

  // 2. Select OEM provider (Generic Linux is always the safe fallback).
  const VendorProfileSpec *vendorSpec =
      (!snap.identity.isVirtualMachine && !snap.identity.isCustomBuild &&
       snap.identity.vendorRecognized)
          ? findVendorSpec(snap.identity.canonicalVendorId)
          : nullptr;

  OemProviderDescriptor provider;
  if (vendorSpec) {
    provider.providerId = vendorSpec->providerId;
    provider.vendorId = vendorSpec->vendorId;
    provider.vendorName = vendorSpec->vendorName;
    provider.displayName = vendorSpec->displayName;
    provider.supportedDeviceFamilies = vendorSpec->deviceFamilies;
    provider.isGenericFallback = false;
    provider.dynamicTabEligible = true;
    provider.expectedKernelDrivers = vendorSpec->kernelDrivers;

    for (const QString &drv : vendorSpec->kernelDrivers) {
      if (checkKernelDriverLoaded(drv, sysfsRoot, m_hooks)) {
        provider.loadedKernelDrivers.append(drv);
      }
    }
    if (!provider.loadedKernelDrivers.isEmpty()) {
      provider.activeKernelDriver = provider.loadedKernelDrivers.first();
    }
  } else {
    provider.providerId = QStringLiteral("oem.generic");
    provider.vendorId = QStringLiteral("generic");
    provider.vendorName = QStringLiteral("Generic Linux");
    provider.displayName = QStringLiteral("Generic Linux");
    provider.supportedDeviceFamilies = {QStringLiteral("Generic Linux")};
    provider.isGenericFallback = true;
    provider.dynamicTabEligible = false;
  }

  // 3. Probe community tools (with TTL cache; installed != compatible).
  const bool useGlobalToolCache = !m_hooks.isToolInstalled &&
                                  !m_hooks.queryToolVersion &&
                                  !m_hooks.queryServiceStatus;

  QHash<QString, OemCommunityToolInfo> probedToolsById;
  for (const auto &spec : communityToolSpecs()) {
    const bool matchesVendor = (spec.vendorId == provider.vendorId) ||
                               (spec.vendorId == QStringLiteral("generic"));

    bool installed = false;
    QString version;
    QString serviceStatus = QStringLiteral("unknown");

    if (useGlobalToolCache && !forceRefresh) {
      QMutexLocker locker(&g_oemToolCacheMutex);
      const auto it = g_oemToolCache.constFind(spec.id);
      if (it != g_oemToolCache.constEnd() && it->valid &&
          (nowMs - it->capturedAtUtcMs) < m_toolCacheTtlMs) {
        installed = it->installed;
        version = it->version;
        serviceStatus = it->serviceStatus;
      } else {
        locker.unlock();
        installed = HardwareProbe::isToolAvailable(spec.binaryName);
        if (installed) {
          version = probeToolVersionDefault(spec.binaryName);
        }
        serviceStatus = probeServiceStatusDefault(spec.serviceName);
        locker.relock();
        g_oemToolCache.insert(
            spec.id,
            ToolCacheEntry{installed, version, serviceStatus, nowMs, true});
      }
    } else {
      installed = m_hooks.isToolInstalled
                      ? m_hooks.isToolInstalled(spec.binaryName)
                      : HardwareProbe::isToolAvailable(spec.binaryName);
      if (installed) {
        version = m_hooks.queryToolVersion
                      ? m_hooks.queryToolVersion(spec.binaryName)
                      : probeToolVersionDefault(spec.binaryName);
      }
      serviceStatus = m_hooks.queryServiceStatus
                          ? m_hooks.queryServiceStatus(spec.serviceName)
                          : probeServiceStatusDefault(spec.serviceName);
    }

    // Surface tools belonging to active vendor, generic tools, OR any vendor
    // tool that happens to be installed on the host (so incompatible installed
    // tools are always reported honestly).
    if (!matchesVendor && !installed) {
      continue;
    }

    OemCommunityToolInfo info;
    info.id = spec.id;
    info.displayName = spec.displayName;
    info.vendorId = spec.vendorId;
    info.supportedDeviceFamilies = spec.deviceFamilies;
    info.installStatus = installed ? QStringLiteral("installed")
                                   : QStringLiteral("not_installed");
    info.version = version.isEmpty() ? QStringLiteral("unknown") : version;
    info.minimumVersion = spec.minimumVersion;
    info.serviceName = spec.serviceName;
    info.serviceStatus = serviceStatus;
    info.serviceAvailable =
        spec.serviceName.isEmpty() || serviceStatus == QStringLiteral("active");
    info.verifiedCapabilities = spec.capabilities;
    info.packageName = spec.packageName;
    info.packageAvailability =
        installed ? QStringLiteral("installed") : spec.packageAvailability;
    info.requiredPrivileges = spec.requiredPrivileges;
    info.supportLimitations = spec.limitations;
    info.desktopId = spec.desktopId;
    info.upstreamReference = spec.upstreamReference;

    // Evaluate version compatibility
    if (!installed) {
      info.versionStatus = QStringLiteral("unknown");
      info.versionMismatch = false;
    } else if (spec.minimumVersion.isEmpty()) {
      info.versionStatus = version.isEmpty() ? QStringLiteral("unknown")
                                             : QStringLiteral("compatible");
      info.versionMismatch = false;
    } else if (version.isEmpty()) {
      info.versionStatus = QStringLiteral("unknown");
      info.versionMismatch = false;
    } else if (isVersionAtLeast(version, spec.minimumVersion)) {
      info.versionStatus = QStringLiteral("compatible");
      info.versionMismatch = false;
    } else {
      info.versionStatus = QStringLiteral("mismatch");
      info.versionMismatch = true;
    }

    // Evaluate hardware compatibility honestly: installed != compatible.
    if (spec.vendorId == QStringLiteral("generic")) {
      info.hardwareCompatible = true;
      info.compatibilityStatus = QStringLiteral("compatible");
      info.compatibilityReason =
          QStringLiteral("Standard Linux desktop/ACPI interface.");
    } else if (snap.identity.isVirtualMachine) {
      info.hardwareCompatible = false;
      info.compatibilityStatus = QStringLiteral("incompatible_hardware");
      info.compatibilityReason = QStringLiteral(
          "Virtual machine detected; vendor hardware tools do not control "
          "virtualized firmware.");
    } else if (spec.vendorId != snap.identity.canonicalVendorId) {
      info.hardwareCompatible = false;
      info.compatibilityStatus = QStringLiteral("incompatible_hardware");
      info.compatibilityReason =
          QStringLiteral(
              "Tool targets %1 hardware, which does not match detected system "
              "vendor (%2).")
              .arg(spec.vendorId.toUpper(), snap.identity.canonicalVendorName);
    } else {
      bool driverPresent = spec.requiredDrivers.isEmpty();
      for (const QString &drv : spec.requiredDrivers) {
        if (checkKernelDriverLoaded(drv, sysfsRoot, m_hooks)) {
          driverPresent = true;
          break;
        }
      }
      if (driverPresent) {
        info.hardwareCompatible = true;
        info.compatibilityStatus = QStringLiteral("compatible");
        info.compatibilityReason = QStringLiteral(
            "Vendor identity and kernel driver match; physical hardware "
            "behavior remains unverified until tested on device.");
      } else {
        info.hardwareCompatible = false;
        info.compatibilityStatus = QStringLiteral("missing_driver");
        info.compatibilityReason =
            QStringLiteral("Vendor matches, but required kernel driver (%1) is "
                           "not loaded.")
                .arg(spec.requiredDrivers.join(QStringLiteral(", ")));
      }
    }

    // Evaluate current user session availability and verified launch path.
    if (spec.isGuiApp) {
      const bool desktopExists =
          !spec.desktopId.isEmpty() &&
          (m_hooks.hasDesktopEntry ? m_hooks.hasDesktopEntry(spec.desktopId)
                                   : hasDesktopEntryDefault(spec.desktopId));
      if (desktopExists) {
        info.launchMethod = QStringLiteral("desktop_entry");
      } else if (installed && isAllowlistedGuiBinary(spec.binaryName)) {
        info.launchMethod = QStringLiteral("allowlisted_binary");
      } else {
        info.launchMethod = QStringLiteral("none");
      }

      if (!graphicalSession) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason = QStringLiteral(
            "Graphical desktop session (Wayland/X11) is not active.");
      } else if (!installed) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason =
            QStringLiteral("Application is not installed.");
      } else if (!info.hardwareCompatible) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason = info.compatibilityReason;
      } else if (info.versionMismatch) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason =
            QStringLiteral("Installed version %1 is older than minimum %2.")
                .arg(info.version, info.minimumVersion);
      } else if (!info.serviceAvailable) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason =
            QStringLiteral("Required service %1 is %2.")
                .arg(info.serviceName, info.serviceStatus);
      } else {
        info.availableInCurrentSession = true;
        info.sessionAvailabilityReason =
            QStringLiteral("Ready to launch in current graphical session.");
      }

      info.canLaunch = info.availableInCurrentSession &&
                       info.launchMethod != QStringLiteral("none");
      info.launchReason =
          info.canLaunch
              ? QStringLiteral("Can open %1 via verified %2 on user request.")
                    .arg(info.displayName, info.launchMethod)
              : info.sessionAvailabilityReason;
    } else {
      info.launchMethod = QStringLiteral("none");
      info.canLaunch = false;
      if (!installed) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason =
            QStringLiteral("Tool is not installed.");
      } else if (!info.hardwareCompatible) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason = info.compatibilityReason;
      } else if (info.versionMismatch) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason =
            QStringLiteral("Installed version %1 is older than minimum %2.")
                .arg(info.version, info.minimumVersion);
      } else if (!info.serviceAvailable) {
        info.availableInCurrentSession = false;
        info.sessionAvailabilityReason =
            QStringLiteral("Required service %1 is %2.")
                .arg(info.serviceName, info.serviceStatus);
      } else {
        info.availableInCurrentSession = true;
        info.sessionAvailabilityReason = QStringLiteral(
            "Daemon/CLI interface available in current session.");
      }
      info.launchReason =
          QStringLiteral("CLI/daemon tool; managed via documented D-Bus "
                         "interface or companion "
                         "GUI rather than direct shell launch.");
    }

    // Supported control capabilities actually usable right now
    const bool controlReady = installed && info.hardwareCompatible &&
                              !info.versionMismatch && info.serviceAvailable;
    if (controlReady) {
      if (info.id == QStringLiteral("power-profiles-daemon")) {
        info.readOnlyAccess = false;
        info.supportedControlCapabilities = {
            QStringLiteral("platform_performance_profile")};
      } else if (info.id == QStringLiteral("asusctl")) {
        info.readOnlyAccess = false;
        info.supportedControlCapabilities = {
            QStringLiteral("battery_charge_limit")};
      } else if (info.canLaunch) {
        // GUI companion tools handle advanced vendor controls externally
        info.readOnlyAccess = true;
        info.supportedControlCapabilities = info.verifiedCapabilities;
      } else {
        info.readOnlyAccess = true;
      }
    } else {
      info.readOnlyAccess = true;
    }

    provider.tools.append(info);
    probedToolsById.insert(info.id, info);
  }

  // Helper to locate a vendor's preferred GUI tool (if any)
  auto recommendedGuiToolForCap = [&](const QString &capId) -> QString {
    for (const auto &tool : provider.tools) {
      if (tool.vendorId == provider.vendorId &&
          tool.verifiedCapabilities.contains(capId) &&
          (tool.canLaunch || !tool.desktopId.isEmpty())) {
        return tool.id;
      }
    }
    for (const auto &tool : provider.tools) {
      if (tool.vendorId == provider.vendorId &&
          tool.verifiedCapabilities.contains(capId)) {
        return tool.id;
      }
    }
    return {};
  };

  // 4. Probe OEM capabilities via sysfs, UPower D-Bus, and hybrid graphics.
  const HybridGraphicsInfo hybrid =
      m_hooks.analyzeHybridGraphics ? m_hooks.analyzeHybridGraphics()
                                    : ProviderRegistry::analyzeHybridGraphics();

  const bool ppdActive =
      probedToolsById.contains(QStringLiteral("power-profiles-daemon")) &&
      probedToolsById.value(QStringLiteral("power-profiles-daemon"))
              .serviceStatus == QStringLiteral("active");
  const bool asusctlReady =
      probedToolsById.contains(QStringLiteral("asusctl")) &&
      probedToolsById.value(QStringLiteral("asusctl")).installStatus ==
          QStringLiteral("installed") &&
      probedToolsById.value(QStringLiteral("asusctl")).hardwareCompatible &&
      probedToolsById.value(QStringLiteral("asusctl")).serviceAvailable &&
      !probedToolsById.value(QStringLiteral("asusctl")).versionMismatch;

  // 4a. Platform performance profile
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("platform_performance_profile");
    cap.label = QStringLiteral("Platform Performance Profile");
    cap.deviceId = QStringLiteral("platform_profile");

    const QString profilePath =
        sysfsRoot + QStringLiteral("/firmware/acpi/platform_profile");
    const QString choicesPath =
        sysfsRoot + QStringLiteral("/firmware/acpi/platform_profile_choices");
    const QString current = readTrimmed(profilePath);
    const QString choicesRaw = readTrimmed(choicesPath);
    const QStringList choices = choicesRaw.split(
        QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);

    OemPerformanceProfileSnapshot perf;
    perf.deviceId = cap.deviceId;
    perf.currentProfile = current;
    perf.availableProfiles = choices;
    if (!current.isEmpty()) {
      cap.currentValue = current;
      cap.availableValues = choices;
      cap.source = QStringLiteral("sysfs:/sys/firmware/acpi/platform_profile");
      if (ppdActive) {
        cap.access = CapabilityAccess::Mutating;
        cap.status = QStringLiteral("supported");
        cap.controlMode = QStringLiteral("native_control");
        cap.canReuseExistingControl = true;
        cap.controlTarget = QStringLiteral("power-profiles-daemon.dbus");
        cap.recommendedToolId = QStringLiteral("power-profiles-daemon");
        cap.reason = QStringLiteral(
            "Managed safely via power-profiles-daemon D-Bus with post-write "
            "verification.");
        perf.status = QStringLiteral("supported");
        perf.canControl = true;
        perf.controlTarget = cap.controlTarget;
        perf.reason = cap.reason;
      } else {
        cap.access = CapabilityAccess::ReadOnly;
        cap.status = QStringLiteral("read_only");
        cap.controlMode = QStringLiteral("read_only");
        cap.reason = QStringLiteral(
            "ACPI platform_profile detected (read-only; power-profiles-daemon "
            "is not active).");
        perf.status = QStringLiteral("read_only");
        perf.canControl = false;
        perf.reason = cap.reason;
      }
      perf.source = cap.source;
    } else if (ppdActive) {
      cap.access = CapabilityAccess::Mutating;
      cap.status = QStringLiteral("limited");
      cap.controlMode = QStringLiteral("native_control");
      cap.source = QStringLiteral("service:power-profiles-daemon");
      cap.canReuseExistingControl = true;
      cap.controlTarget = QStringLiteral("power-profiles-daemon.dbus");
      cap.recommendedToolId = QStringLiteral("power-profiles-daemon");
      cap.availableValues = {QStringLiteral("power-saver"),
                             QStringLiteral("balanced"),
                             QStringLiteral("performance")};
      cap.reason = QStringLiteral(
          "power-profiles-daemon is active, though ACPI platform_profile sysfs "
          "was not exposed.");
      perf.status = QStringLiteral("limited");
      perf.availableProfiles = cap.availableValues;
      perf.canControl = true;
      perf.controlTarget = cap.controlTarget;
      perf.source = cap.source;
      perf.reason = cap.reason;
    } else {
      cap.access = CapabilityAccess::ReadOnly;
      cap.status = QStringLiteral("unsupported");
      cap.controlMode = QStringLiteral("unsupported");
      cap.reason = QStringLiteral(
          "Neither /sys/firmware/acpi/platform_profile nor active "
          "power-profiles-daemon was detected.");
      perf.status = QStringLiteral("unsupported");
      perf.reason = cap.reason;
    }
    provider.capabilities.append(cap);
    snap.performanceProfile = perf;
  }

  // 4b & 4c. Battery charge limit & battery protection
  {
    OemBatteryManagementSnapshot batSnap;
    const QDir psDir(sysfsRoot + QStringLiteral("/class/power_supply"));
    const QStringList entries =
        psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QString batPath;
    for (const QString &entry : entries) {
      const QString candidate = psDir.filePath(entry);
      const QString type = readTrimmed(candidate + QStringLiteral("/type"));
      if (type.compare(QStringLiteral("Battery"), Qt::CaseInsensitive) == 0 ||
          entry.startsWith(QStringLiteral("BAT"))) {
        batSnap.batteryPresent = true;
        batSnap.batteryName = entry;
        batPath = candidate;
        break;
      }
    }

    OemCapabilityInfo limitCap;
    limitCap.id = QStringLiteral("battery_charge_limit");
    limitCap.label = QStringLiteral("Battery Charge Limit");
    limitCap.deviceId = batSnap.batteryName;
    limitCap.access = CapabilityAccess::ReadOnly;
    limitCap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("battery_charge_limit"));
    batSnap.recommendedToolId = limitCap.recommendedToolId;

    OemCapabilityInfo protCap;
    protCap.id = QStringLiteral("battery_protection");
    protCap.label = QStringLiteral("Battery Protection Mode");
    protCap.deviceId = batSnap.batteryName;
    protCap.access = CapabilityAccess::ReadOnly;
    protCap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("battery_protection"));

    if (!batSnap.batteryPresent) {
      limitCap.status = QStringLiteral("unsupported");
      limitCap.controlMode = QStringLiteral("unsupported");
      limitCap.reason = QStringLiteral("No battery power supply detected.");
      protCap.status = QStringLiteral("unsupported");
      protCap.controlMode = QStringLiteral("unsupported");
      protCap.reason = QStringLiteral("No battery power supply detected.");
      batSnap.chargeLimitStatus = QStringLiteral("unsupported");
      batSnap.protectionStatus = QStringLiteral("unsupported");
      batSnap.reason = QStringLiteral("No battery detected on this system.");
    } else {
      const QString endRaw = readTrimmed(
          batPath + QStringLiteral("/charge_control_end_threshold"));
      const QString stopRaw =
          readTrimmed(batPath + QStringLiteral("/charge_stop_threshold"));
      const QString startRaw = readTrimmed(
          batPath + QStringLiteral("/charge_control_start_threshold"));

      const QString effectiveEnd = !endRaw.isEmpty() ? endRaw : stopRaw;
      bool endOk = false;
      const int endVal = effectiveEnd.toInt(&endOk);
      if (endOk && endVal >= 0 && endVal <= 100) {
        batSnap.chargeEndThreshold = endVal;
        batSnap.source =
            QStringLiteral("sysfs:power_supply/%1").arg(batSnap.batteryName);
        limitCap.currentValue = QStringLiteral("%1%").arg(endVal);
        limitCap.source = batSnap.source;
        limitCap.availableValues = {QStringLiteral("60"), QStringLiteral("80"),
                                    QStringLiteral("100")};

        // Safe documented D-Bus control when compatible asusd is active (no
        // raw sysfs write!).
        if (provider.vendorId == QStringLiteral("asus") && asusctlReady) {
          batSnap.chargeLimitStatus = QStringLiteral("supported");
          batSnap.canControlChargeLimit = true;
          batSnap.chargeLimitControlTarget =
              QStringLiteral("asusd.platform.charge_limit");
          batSnap.minSupportedChargeLimit = 40;
          batSnap.maxSupportedChargeLimit = 100;
          batSnap.reason = QStringLiteral(
              "Controlled safely via documented asusd D-Bus interface "
              "(40-100%) with post-write verification.");
          limitCap.access = CapabilityAccess::Mutating;
          limitCap.status = QStringLiteral("supported");
          limitCap.controlMode = QStringLiteral("native_control");
          limitCap.canReuseExistingControl = true;
          limitCap.controlTarget = batSnap.chargeLimitControlTarget;
          limitCap.reason = batSnap.reason;
        } else {
          batSnap.chargeLimitStatus = QStringLiteral("read_only");
          batSnap.canControlChargeLimit = false;
          batSnap.reason =
              !limitCap.recommendedToolId.isEmpty()
                  ? QStringLiteral(
                        "Detected kernel charge threshold (read-only in "
                        "ro-Control; configure via %1).")
                        .arg(limitCap.recommendedToolId)
                  : QStringLiteral(
                        "Detected kernel charge threshold (read-only; no "
                        "documented D-Bus control daemon active).");
          limitCap.status = QStringLiteral("read_only");
          limitCap.controlMode = !limitCap.recommendedToolId.isEmpty()
                                     ? QStringLiteral("tool_handoff")
                                     : QStringLiteral("read_only");
          limitCap.reason = batSnap.reason;
        }
      } else {
        batSnap.chargeLimitStatus = QStringLiteral("unsupported");
        limitCap.status = QStringLiteral("unsupported");
        limitCap.controlMode = QStringLiteral("unsupported");
        limitCap.reason = QStringLiteral(
            "Battery does not expose charge_control_end_threshold or "
            "charge_stop_threshold.");
      }

      bool startOk = false;
      const int startVal = startRaw.toInt(&startOk);
      if (startOk && startVal >= 0 && startVal <= 100) {
        batSnap.chargeStartThreshold = startVal;
      }

      // Battery protection / conservation mode (read-only or vendor tool
      // handoff; no raw sysfs write)
      const QString chargeBehaviour =
          readTrimmed(batPath + QStringLiteral("/charge_behaviour"));
      const QString chargeTypes =
          readTrimmed(batPath + QStringLiteral("/charge_types"));
      const QString ideapadCons = readTrimmed(
          sysfsRoot + QStringLiteral("/bus/platform/drivers/ideapad_acpi/"
                                     "VPC2004:00/conservation_mode"));
      if (!ideapadCons.isEmpty()) {
        batSnap.protectionStatus = QStringLiteral("read_only");
        batSnap.protectionMode = ideapadCons == QStringLiteral("1")
                                     ? QStringLiteral("Conservation Mode On")
                                     : QStringLiteral("Conservation Mode Off");
        protCap.status = QStringLiteral("read_only");
        protCap.controlMode = !protCap.recommendedToolId.isEmpty()
                                  ? QStringLiteral("tool_handoff")
                                  : QStringLiteral("read_only");
        protCap.currentValue = batSnap.protectionMode;
        protCap.source = QStringLiteral("sysfs:ideapad_acpi/conservation_mode");
        protCap.reason = QStringLiteral(
            "Read-only conservation mode telemetry; ro-Control does not write "
            "raw EC/ACPI sysfs attributes directly.");
      } else if (!chargeBehaviour.isEmpty()) {
        batSnap.protectionStatus = QStringLiteral("read_only");
        batSnap.protectionMode = chargeBehaviour;
        protCap.status = QStringLiteral("read_only");
        protCap.controlMode = QStringLiteral("read_only");
        protCap.currentValue = chargeBehaviour;
        protCap.source =
            QStringLiteral("sysfs:power_supply/%1/charge_behaviour")
                .arg(batSnap.batteryName);
      } else if (!chargeTypes.isEmpty()) {
        batSnap.protectionStatus = QStringLiteral("read_only");
        batSnap.protectionMode = chargeTypes;
        protCap.status = QStringLiteral("read_only");
        protCap.controlMode = QStringLiteral("read_only");
        protCap.currentValue = chargeTypes;
        protCap.source = QStringLiteral("sysfs:power_supply/%1/charge_types")
                             .arg(batSnap.batteryName);
      } else {
        batSnap.protectionStatus = QStringLiteral("unsupported");
        protCap.status = QStringLiteral("unsupported");
        protCap.controlMode = QStringLiteral("unsupported");
        protCap.reason = QStringLiteral(
            "No kernel battery conservation/protection interface found.");
      }
    }
    provider.capabilities.append(limitCap);
    provider.capabilities.append(protCap);
    snap.batteryManagement = batSnap;
  }

  // 4d. Fan profiles (read-only / vendor tool handoff; strictly separate from
  // FanController)
  OemCoolingSnapshot coolingSnap;
  coolingSnap.fanControllerBoundaryNote = QStringLiteral(
      "OEM fan profile inspection never overrides FanController thermal safety "
      "targets or watchdog sampling. Custom fan curves and EC writes are "
      "delegated to verified vendor tools.");
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("fan_profile");
    cap.label = QStringLiteral("OEM Fan Profiles");
    cap.access = CapabilityAccess::ReadOnly;
    cap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("fan_profile"));
    coolingSnap.recommendedToolId = cap.recommendedToolId;

    const QString asusThrottle = readTrimmed(
        sysfsRoot +
        QStringLiteral(
            "/devices/platform/asus-nb-wmi/throttle_thermal_policy"));
    const QString thinkpadFan = readTrimmed(
        sysfsRoot +
        QStringLiteral("/devices/platform/thinkpad_acpi/fan_level"));
    const QString msiFanMode = readTrimmed(
        sysfsRoot + QStringLiteral("/devices/platform/msi-ec/fan_mode"));

    if (!asusThrottle.isEmpty()) {
      static const QHash<QString, QString> kAsusModes = {
          {QStringLiteral("0"), QStringLiteral("Balanced")},
          {QStringLiteral("1"), QStringLiteral("Performance / Turbo")},
          {QStringLiteral("2"), QStringLiteral("Silent")},
      };
      cap.status = QStringLiteral("read_only");
      cap.controlMode = !cap.recommendedToolId.isEmpty()
                            ? QStringLiteral("tool_handoff")
                            : QStringLiteral("read_only");
      cap.currentValue = kAsusModes.value(asusThrottle, asusThrottle);
      cap.source = QStringLiteral("sysfs:asus-nb-wmi/throttle_thermal_policy");
      cap.reason = QStringLiteral(
          "Read-only OEM thermal/fan policy (does not alter FanController; "
          "open verified vendor tool for custom fan profiles).");
    } else if (!thinkpadFan.isEmpty()) {
      cap.status = QStringLiteral("read_only");
      cap.controlMode = QStringLiteral("read_only");
      cap.currentValue = thinkpadFan;
      cap.source = QStringLiteral("sysfs:thinkpad_acpi/fan_level");
    } else if (!msiFanMode.isEmpty()) {
      cap.status = QStringLiteral("read_only");
      cap.controlMode = !cap.recommendedToolId.isEmpty()
                            ? QStringLiteral("tool_handoff")
                            : QStringLiteral("read_only");
      cap.currentValue = msiFanMode;
      cap.source = QStringLiteral("sysfs:msi-ec/fan_mode");
    } else if (!provider.loadedKernelDrivers.isEmpty()) {
      cap.status = QStringLiteral("unavailable");
      cap.controlMode = !cap.recommendedToolId.isEmpty()
                            ? QStringLiteral("tool_handoff")
                            : QStringLiteral("unsupported");
      cap.reason = QStringLiteral("Vendor driver (%1) is loaded, but no OEM "
                                  "fan profile sysfs node was exposed.")
                       .arg(provider.activeKernelDriver);
    } else {
      cap.status = QStringLiteral("unsupported");
      cap.controlMode = QStringLiteral("unsupported");
      cap.reason =
          QStringLiteral("No vendor-specific fan profile interface detected.");
    }
    coolingSnap.fanProfileStatus = cap.status;
    coolingSnap.currentFanProfile = cap.currentValue;
    coolingSnap.fanProfileSource = cap.source;
    provider.capabilities.append(cap);
  }

  // 4e. Hardware temperature sensors (hwmon / thermal_zone)
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("hardware_temperature_sensors");
    cap.label = QStringLiteral("Hardware Temperature Sensors");
    cap.access = CapabilityAccess::ReadOnly;
    cap.controlMode = QStringLiteral("read_only");

    int sensorCount = 0;
    const QDir hwmonDir(sysfsRoot + QStringLiteral("/class/hwmon"));
    for (const QString &entry :
         hwmonDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      const QDir devDir(hwmonDir.filePath(entry));
      const QStringList temps =
          devDir.entryList({QStringLiteral("temp*_input")}, QDir::Files);
      sensorCount += static_cast<int>(temps.size());
    }
    if (sensorCount == 0) {
      const QDir thermalDir(sysfsRoot + QStringLiteral("/class/thermal"));
      const QStringList zones =
          thermalDir.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs);
      sensorCount = static_cast<int>(zones.size());
    }

    coolingSnap.sensorCount = sensorCount;
    if (sensorCount > 0) {
      cap.status = QStringLiteral("read_only");
      cap.currentValue = QStringLiteral("%1 sensor(s)").arg(sensorCount);
      cap.source = QStringLiteral("sysfs:/sys/class/hwmon");
      coolingSnap.sensorSummary = cap.currentValue;
    } else {
      cap.status = QStringLiteral("unavailable");
      cap.controlMode = QStringLiteral("unsupported");
      cap.reason =
          QStringLiteral("No readable hwmon or thermal_zone sensors detected.");
      coolingSnap.sensorSummary = QStringLiteral("Unavailable");
    }
    provider.capabilities.append(cap);
  }
  snap.cooling = coolingSnap;

  // 4f & 4g. Keyboard backlight (safe UPower D-Bus control when available) &
  // RGB lighting (vendor tool handoff)
  {
    OemCapabilityInfo kbdCap;
    kbdCap.id = QStringLiteral("keyboard_backlight");
    kbdCap.label = QStringLiteral("Keyboard Backlight");
    kbdCap.access = CapabilityAccess::ReadOnly;
    kbdCap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("keyboard_backlight"));

    OemCapabilityInfo rgbCap;
    rgbCap.id = QStringLiteral("rgb_lighting");
    rgbCap.label = QStringLiteral("RGB / Aura Lighting");
    rgbCap.access = CapabilityAccess::ReadOnly;
    rgbCap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("rgb_lighting"));

    OemKeyboardBacklightSnapshot kbdSnap;
    kbdSnap.recommendedToolId = kbdCap.recommendedToolId;

    const QDir ledsDir(sysfsRoot + QStringLiteral("/class/leds"));
    const QStringList ledEntries =
        ledsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &led : ledEntries) {
      const QString lower = led.toLower();
      const QString ledPath = ledsDir.filePath(led);
      if (lower.contains(QStringLiteral("kbd_backlight"))) {
        const QString brightness =
            readTrimmed(ledPath + QStringLiteral("/brightness"));
        const QString maxBrightness =
            readTrimmed(ledPath + QStringLiteral("/max_brightness"));
        bool curOk = false;
        bool maxOk = false;
        const int curVal = brightness.toInt(&curOk);
        const int maxVal = maxBrightness.toInt(&maxOk);
        kbdSnap.deviceId = led;
        kbdSnap.currentLevel = curOk ? curVal : -1;
        kbdSnap.maxLevel = maxOk ? maxVal : -1;
        kbdSnap.source = QStringLiteral("sysfs:/sys/class/leds/%1").arg(led);
        kbdCap.deviceId = led;
        kbdCap.status = QStringLiteral("read_only");
        kbdCap.controlMode = QStringLiteral("read_only");
        kbdCap.currentValue =
            (curOk && maxOk) ? QStringLiteral("%1 / %2").arg(curVal).arg(maxVal)
                             : QStringLiteral("Detected");
        kbdCap.source = kbdSnap.source;
      }
      if (lower.contains(QStringLiteral("rgb")) ||
          lower.contains(QStringLiteral("aura")) ||
          QFileInfo::exists(ledPath + QStringLiteral("/multi_intensity"))) {
        rgbCap.deviceId = led;
        rgbCap.status = QStringLiteral("read_only");
        rgbCap.controlMode = !rgbCap.recommendedToolId.isEmpty()
                                 ? QStringLiteral("tool_handoff")
                                 : QStringLiteral("read_only");
        rgbCap.currentValue = led;
        rgbCap.source = QStringLiteral("sysfs:/sys/class/leds/%1").arg(led);
        rgbCap.reason =
            !rgbCap.recommendedToolId.isEmpty()
                ? QStringLiteral(
                      "RGB/Aura effects are delegated to verified vendor tool "
                      "(%1); ro-Control does not write raw LED registers.")
                      .arg(rgbCap.recommendedToolId)
                : QStringLiteral(
                      "Read-only RGB LED detection; no verified vendor tool "
                      "configured.");
      }
    }

    // Check documented UPower KbdBacklight D-Bus interface (unprivileged /
    // Polkit-governed; never writes sysfs directly).
    int upowerCur = -1;
    int upowerMax = -1;
    const bool upowerKbdAvailable =
        m_hooks.queryKbdBacklightUpower
            ? m_hooks.queryKbdBacklightUpower(&upowerCur, &upowerMax)
            : (m_hooks.sysfsRoot.isEmpty() &&
               queryKbdBacklightUpowerDefault(&upowerCur, &upowerMax));

    if (upowerKbdAvailable && upowerMax > 0) {
      if (kbdSnap.deviceId.isEmpty()) {
        kbdSnap.deviceId = QStringLiteral("upower:kbd_backlight");
      }
      kbdSnap.currentLevel = upowerCur;
      kbdSnap.maxLevel = upowerMax;
      kbdSnap.status = QStringLiteral("supported");
      kbdSnap.canControl = true;
      kbdSnap.controlTarget = QStringLiteral("upower.kbd_backlight");
      kbdSnap.source =
          QStringLiteral("dbus:org.freedesktop.UPower.KbdBacklight");
      kbdSnap.reason = QStringLiteral(
          "Controlled safely via UPower KbdBacklight D-Bus interface with "
          "post-write verification.");

      kbdCap.deviceId = kbdSnap.deviceId;
      kbdCap.access = CapabilityAccess::Mutating;
      kbdCap.status = QStringLiteral("supported");
      kbdCap.controlMode = QStringLiteral("native_control");
      kbdCap.canReuseExistingControl = true;
      kbdCap.controlTarget = kbdSnap.controlTarget;
      kbdCap.currentValue =
          QStringLiteral("%1 / %2").arg(upowerCur).arg(upowerMax);
      kbdCap.availableValues.clear();
      for (int i = 0; i <= qMin(upowerMax, 10); ++i) {
        kbdCap.availableValues.append(QString::number(i));
      }
      kbdCap.source = kbdSnap.source;
      kbdCap.reason = kbdSnap.reason;
    } else if (kbdCap.status == QStringLiteral("read_only")) {
      kbdSnap.status = QStringLiteral("read_only");
      kbdSnap.canControl = false;
      kbdSnap.reason = QStringLiteral(
          "Keyboard backlight LED detected (read-only; UPower KbdBacklight "
          "D-Bus interface not active).");
      kbdCap.reason = kbdSnap.reason;
    } else {
      kbdSnap.status = QStringLiteral("unsupported");
      kbdSnap.canControl = false;
      kbdSnap.reason =
          QStringLiteral("No keyboard backlight LED class device detected.");
      kbdCap.status = QStringLiteral("unsupported");
      kbdCap.controlMode = QStringLiteral("unsupported");
      kbdCap.reason = kbdSnap.reason;
    }

    if (rgbCap.status != QStringLiteral("read_only")) {
      rgbCap.status = QStringLiteral("unsupported");
      rgbCap.controlMode = QStringLiteral("unsupported");
      rgbCap.reason =
          QStringLiteral("No multicolor/RGB LED sysfs interface detected.");
    }
    provider.capabilities.append(kbdCap);
    provider.capabilities.append(rgbCap);
    snap.keyboardBacklight = kbdSnap;
  }

  // 4h & 4i. Graphics operating mode & MUX / Render offload (reusing hybrid
  // graphics probe + read-only vendor sysfs + verified vendor tool handoff)
  {
    OemCapabilityInfo gfxCap;
    gfxCap.id = QStringLiteral("graphics_mode");
    gfxCap.label = QStringLiteral("Graphics Operating Mode");
    gfxCap.access = CapabilityAccess::ReadOnly;
    gfxCap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("graphics_mode"));

    OemCapabilityInfo muxCap;
    muxCap.id = QStringLiteral("mux_render_offload");
    muxCap.label = QStringLiteral("MUX & Render Offload");
    muxCap.access = CapabilityAccess::ReadOnly;
    muxCap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("mux_render_offload"));
    if (muxCap.recommendedToolId.isEmpty()) {
      muxCap.recommendedToolId = gfxCap.recommendedToolId;
    }

    OemGraphicsSnapshot gfxSnap;
    gfxSnap.topology = hybrid.topology;
    gfxSnap.sessionType = hybrid.sessionType;
    gfxSnap.renderOffloadStatus = hybrid.renderOffloadStatus;
    gfxSnap.recommendedToolId = !muxCap.recommendedToolId.isEmpty()
                                    ? muxCap.recommendedToolId
                                    : gfxCap.recommendedToolId;
    gfxSnap.controlBoundaryNote = QStringLiteral(
        "GPU monitoring selection never alters hardware control targets. "
        "Hybrid GPU / MUX switching is delegated to verified vendor tools "
        "(e.g., supergfxctl / ROG Control Center) to prevent display "
        "lockouts.");

    if (hybrid.gpuCount > 0) {
      gfxCap.status = QStringLiteral("read_only");
      gfxCap.controlMode = !gfxCap.recommendedToolId.isEmpty()
                               ? QStringLiteral("tool_handoff")
                               : QStringLiteral("read_only");
      gfxCap.currentValue = hybrid.topology;
      gfxCap.source = QStringLiteral("hybrid_graphics_probe");
      gfxCap.reason =
          QStringLiteral(
              "Read-only topology detection (%1 session); no automatic GPU "
              "switching.")
              .arg(hybrid.sessionType);
    } else {
      gfxCap.status = QStringLiteral("unknown");
      gfxCap.controlMode = QStringLiteral("unsupported");
      gfxCap.reason = QStringLiteral("No GPU topology information available.");
    }
    gfxSnap.modeStatus = gfxCap.status;

    const QString asusMux = readTrimmed(
        sysfsRoot +
        QStringLiteral("/devices/platform/asus-nb-wmi/gpu_mux_mode"));
    const QString asusDgpuDisable = readTrimmed(
        sysfsRoot +
        QStringLiteral("/devices/platform/asus-nb-wmi/dgpu_disable"));
    if (!asusMux.isEmpty()) {
      muxCap.status = QStringLiteral("read_only");
      muxCap.controlMode = !muxCap.recommendedToolId.isEmpty()
                               ? QStringLiteral("tool_handoff")
                               : QStringLiteral("read_only");
      muxCap.currentValue = asusMux == QStringLiteral("0")
                                ? QStringLiteral("Discrete (MUX)")
                                : QStringLiteral("Hybrid / Optimus");
      muxCap.source = QStringLiteral("sysfs:asus-nb-wmi/gpu_mux_mode");
      muxCap.reason = QStringLiteral(
          "Read-only MUX state; MUX switching requires a reboot and is "
          "delegated to verified vendor tools.");
      gfxSnap.muxMode = muxCap.currentValue;
    } else if (!asusDgpuDisable.isEmpty()) {
      muxCap.status = QStringLiteral("read_only");
      muxCap.controlMode = !muxCap.recommendedToolId.isEmpty()
                               ? QStringLiteral("tool_handoff")
                               : QStringLiteral("read_only");
      muxCap.currentValue = asusDgpuDisable == QStringLiteral("1")
                                ? QStringLiteral("dGPU Disabled (Integrated)")
                                : QStringLiteral("dGPU Enabled");
      muxCap.source = QStringLiteral("sysfs:asus-nb-wmi/dgpu_disable");
      gfxSnap.muxMode = muxCap.currentValue;
    } else if (hybrid.isHybrid) {
      muxCap.status = hybrid.renderOffloadStatus == QStringLiteral("supported")
                          ? QStringLiteral("read_only")
                          : QStringLiteral("limited");
      muxCap.controlMode = !muxCap.recommendedToolId.isEmpty()
                               ? QStringLiteral("tool_handoff")
                               : QStringLiteral("read_only");
      muxCap.currentValue =
          QStringLiteral("Render offload: %1").arg(hybrid.renderOffloadStatus);
      muxCap.source = QStringLiteral("hybrid_graphics_probe");
      muxCap.reason = hybrid.renderOffloadReason;
      gfxSnap.muxMode = muxCap.currentValue;
    } else {
      muxCap.status = QStringLiteral("unsupported");
      muxCap.controlMode = QStringLiteral("unsupported");
      muxCap.reason = QStringLiteral(
          "No hybrid GPU topology or hardware MUX interface detected.");
    }
    gfxSnap.muxStatus = muxCap.status;

    provider.capabilities.append(gfxCap);
    provider.capabilities.append(muxCap);
    snap.graphics = gfxSnap;
  }

  // 4j. Vendor-specific power management
  {
    OemCapabilityInfo cap;
    cap.id = QStringLiteral("vendor_power_management");
    cap.label = QStringLiteral("Vendor Power Management");
    cap.access = CapabilityAccess::ReadOnly;
    cap.recommendedToolId =
        recommendedGuiToolForCap(QStringLiteral("vendor_power_management"));

    bool vendorPlatformExists = false;
    QString foundPath;
    if (vendorSpec) {
      for (const QString &rel : vendorSpec->vendorPlatformPaths) {
        const QString full = sysfsRoot + QLatin1Char('/') + rel;
        if (QFileInfo::exists(full)) {
          vendorPlatformExists = true;
          foundPath = full;
          break;
        }
      }
    }

    if (!provider.loadedKernelDrivers.isEmpty() || vendorPlatformExists) {
      cap.status = QStringLiteral("read_only");
      cap.controlMode = !cap.recommendedToolId.isEmpty()
                            ? QStringLiteral("tool_handoff")
                            : QStringLiteral("read_only");
      cap.currentValue = !provider.activeKernelDriver.isEmpty()
                             ? provider.activeKernelDriver
                             : QStringLiteral("Platform ACPI/WMI");
      cap.source =
          !foundPath.isEmpty()
              ? QStringLiteral("sysfs:%1").arg(foundPath)
              : QStringLiteral("kernel:%1").arg(provider.activeKernelDriver);
    } else if (!provider.isGenericFallback) {
      cap.status = QStringLiteral("unavailable");
      cap.controlMode = QStringLiteral("unsupported");
      cap.reason =
          QStringLiteral("Vendor %1 detected, but none of its Linux kernel "
                         "platform drivers (%2) are loaded.")
              .arg(provider.vendorName,
                   provider.expectedKernelDrivers.join(QStringLiteral(", ")));
    } else {
      cap.status = QStringLiteral("unsupported");
      cap.controlMode = QStringLiteral("unsupported");
      cap.reason = QStringLiteral(
          "Using Generic Linux fallback; no vendor-specific ACPI/EC power "
          "interface active.");
    }
    provider.capabilities.append(cap);
  }

  // 5. Compute provider health, missing dependencies, privileges & unsupported
  // reasons.
  int usableCapCount = 0;
  for (const auto &cap : provider.capabilities) {
    if (cap.status == QStringLiteral("supported") ||
        cap.status == QStringLiteral("read_only") ||
        cap.status == QStringLiteral("limited")) {
      ++usableCapCount;
    } else if (!cap.reason.isEmpty()) {
      provider.unsupportedReasons.append(
          QStringLiteral("%1: %2").arg(cap.label, cap.reason));
    }
  }

  if (!provider.isGenericFallback) {
    if (provider.loadedKernelDrivers.isEmpty()) {
      provider.missingDependencies.append(
          QStringLiteral("Kernel platform driver (%1)")
              .arg(provider.expectedKernelDrivers.join(QStringLiteral(" / "))));
    }
    for (const auto &tool : provider.tools) {
      if (tool.vendorId == provider.vendorId &&
          tool.installStatus != QStringLiteral("installed")) {
        provider.missingDependencies.append(
            QStringLiteral("Optional community tool: %1")
                .arg(tool.displayName));
      }
      if (tool.requiredPrivileges != QStringLiteral("none") &&
          tool.requiredPrivileges != QStringLiteral("unknown") &&
          !provider.requiredPrivileges.contains(tool.requiredPrivileges)) {
        provider.requiredPrivileges.append(tool.requiredPrivileges);
      }
    }

    if (!provider.loadedKernelDrivers.isEmpty() && usableCapCount > 0) {
      provider.status = ProviderStatus::Ready;
      provider.hardwareCompatibility = QStringLiteral("supported");
      provider.statusSummary =
          QStringLiteral(
              "%1 provider active via %2 (%3 usable/read-only capabilities).")
              .arg(provider.vendorName, provider.activeKernelDriver)
              .arg(usableCapCount);
    } else if (usableCapCount > 0) {
      provider.status = ProviderStatus::Degraded;
      provider.hardwareCompatibility = QStringLiteral("limited");
      provider.statusSummary =
          QStringLiteral(
              "%1 hardware identified, but vendor kernel driver is not loaded; "
              "showing standard Linux read-only capabilities.")
              .arg(provider.vendorName);
    } else {
      provider.status = ProviderStatus::Unavailable;
      provider.hardwareCompatibility = QStringLiteral("unverified");
      provider.statusSummary =
          QStringLiteral(
              "%1 hardware identified, but no vendor driver or readable OEM "
              "capabilities were detected.")
              .arg(provider.vendorName);
    }
  } else {
    provider.status =
        usableCapCount > 0 ? ProviderStatus::Ready : ProviderStatus::Degraded;
    provider.hardwareCompatibility = QStringLiteral("limited");
    provider.statusSummary =
        snap.identity.isVirtualMachine
            ? QStringLiteral(
                  "Virtual machine detected; using Generic Linux fallback.")
            : QStringLiteral(
                  "Using Generic Linux fallback (standard ACPI/hwmon/sysfs "
                  "detection).");
  }

  snap.activeProvider = provider;

  // 6. Verified Ro-Store boundary & RO-Repo package readiness (based on real
  // Ro-Store v1.2.2 / commit 12beb601 audit: binary `ro-store` & desktop ID
  // `org.projectro.RoStore.desktop` exist, but no package deep-link CLI/D-Bus
  // or URI contract exists yet).
  const bool roStoreInstalled =
      m_hooks.isRoStoreAvailable
          ? m_hooks.isRoStoreAvailable()
          : (m_hooks.isToolInstalled
                 ? m_hooks.isToolInstalled(QStringLiteral("ro-store"))
                 : (HardwareProbe::isToolAvailable(
                        QStringLiteral("ro-store")) ||
                    hasDesktopEntryDefault(
                        QStringLiteral("org.projectro.RoStore.desktop"))));

  RoStoreHandoffBoundary boundary;
  boundary.target = QStringLiteral("ro-store");
  if (roStoreInstalled) {
    boundary.available = true;
    boundary.contractVerified = false;
    boundary.status = QStringLiteral("launch_app_only");
    boundary.reason = QStringLiteral(
        "Ro-Store (org.projectro.RoStore.desktop) is installed and can be "
        "opened on explicit user request, but Ro-Store v1.2.2 does not yet "
        "expose a package deep-link CLI, D-Bus, or URI contract.");
  } else {
    boundary.available = false;
    boundary.contractVerified = false;
    boundary.status = QStringLiteral("not_integrated");
    boundary.reason = QStringLiteral(
        "Ro-Store (ro-store) is not installed on this system; package "
        "recommendations remain read-only and ro-Control works independently.");
  }
  snap.roStoreBoundary = boundary;

  if (!provider.isGenericFallback) {
    for (const auto &tool : provider.tools) {
      if (tool.vendorId != provider.vendorId) {
        continue;
      }
      const CommunityToolSpec *spec = findToolSpec(tool.id);
      OemToolPackageRecommendation rec;
      rec.toolId = tool.id;
      rec.packageId = tool.packageName.isEmpty() ? QStringLiteral("unknown")
                                                 : tool.packageName;
      rec.packageIdValid = isValidPackageId(rec.packageId);
      rec.vendorId = tool.vendorId;
      rec.deviceFamily =
          !snap.identity.productFamily.isEmpty()
              ? snap.identity.productFamily
              : tool.supportedDeviceFamilies.join(QStringLiteral(", "));
      rec.packageRequirement = tool.hardwareCompatible
                                   ? QStringLiteral("optional_community_tool")
                                   : QStringLiteral("not_applicable");
      rec.reason =
          tool.hardwareCompatible
              ? QStringLiteral("Provides %1 capabilities for %2 devices.")
                    .arg(tool.verifiedCapabilities.join(QStringLiteral(", ")),
                         provider.vendorName)
              : tool.compatibilityReason;
      rec.compatibilityStatus = tool.compatibilityStatus;
      rec.installStatus = tool.installStatus;
      rec.userConfirmationRequired = true;

      if (spec) {
        rec.upstreamReference = spec->upstreamReference.isEmpty()
                                    ? QStringLiteral("unknown")
                                    : spec->upstreamReference;
        rec.distroRepoAvailability = spec->distroRepoAvailability.isEmpty()
                                         ? QStringLiteral("unknown")
                                         : spec->distroRepoAvailability;
        rec.roRepoRequired = spec->roRepoRequired;
        rec.roRepoStatus = spec->roRepoRequired
                               ? QStringLiteral("packaging_required")
                               : QStringLiteral("not_needed_official_repo");
        rec.supportedArchitectures = spec->supportedArchitectures;
        rec.supportedDistros = spec->supportedDistros;
        rec.requiredDependencies = spec->requiredDependencies;
        rec.license =
            spec->license.isEmpty() ? QStringLiteral("unknown") : spec->license;
        rec.distributionNotes = spec->distributionNotes;
        rec.missingMetadataOrVerification = spec->missingMetadataOrVerification;
      }

      if (tool.installStatus == QStringLiteral("installed")) {
        rec.updateStatus = tool.versionMismatch
                               ? QStringLiteral("update_available")
                               : QStringLiteral("unknown");
      } else if (tool.installStatus == QStringLiteral("not_installed")) {
        rec.updateStatus = QStringLiteral("not_installed");
      } else {
        rec.updateStatus = QStringLiteral("unknown");
      }

      if (!rec.packageIdValid) {
        rec.handoffTarget = QStringLiteral("unavailable");
        rec.handoffMode = QStringLiteral("unavailable");
        rec.handoffReason =
            QStringLiteral("Package ID is unknown or unverified; cannot hand "
                           "off to Ro-Store.");
      } else if (boundary.available) {
        rec.handoffTarget = QStringLiteral("ro-store");
        rec.handoffMode = QStringLiteral("launch_app_only");
        rec.handoffReason =
            QStringLiteral(
                "Opens Ro-Store application window on explicit user request; "
                "search for '%1' inside Ro-Store to review and approve "
                "installation.")
                .arg(rec.packageId);
      } else {
        rec.handoffTarget = QStringLiteral("unavailable");
        rec.handoffMode = QStringLiteral("not_integrated");
        rec.handoffReason = boundary.reason;
      }

      snap.packageRecommendations.append(rec);
    }
  }

  m_snapshot = snap;
  emit snapshotChanged();
  return snap;
}

void OemCenter::refreshAsync(bool forceRefresh) {
  if (m_busy) {
    return;
  }
  m_busy = true;
  emit busyChanged();

  const OemProbeHooks hooks = m_hooks;
  const qint64 ttlMs = m_toolCacheTtlMs;

  auto *watcher = new QFutureWatcher<OemCenterSnapshot>(this);
  connect(watcher, &QFutureWatcher<OemCenterSnapshot>::finished, this,
          [this, watcher]() {
            m_snapshot = watcher->result();
            m_busy = false;
            emit busyChanged();
            emit snapshotChanged();
            watcher->deleteLater();
          });

  watcher->setFuture(QtConcurrent::run([hooks, ttlMs, forceRefresh]() {
    OemCenter worker;
    worker.setProbeHooks(hooks);
    worker.setToolCacheTtlMs(ttlMs);
    return worker.evaluateSnapshot(forceRefresh);
  }));
}

OemActionResult OemCenter::applyPerformanceProfileImpl(const QString &profile,
                                                       bool userConfirmed) {
  OemActionResult res;
  res.actionId = QStringLiteral("set_performance_profile");
  res.targetId = m_snapshot.performanceProfile.deviceId;
  res.requestedValue = profile.trimmed();
  res.userConfirmed = userConfirmed;

  if (!userConfirmed) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral("Explicit user confirmation is required to "
                                 "change performance profile.");
    return res;
  }
  if (!m_snapshot.performanceProfile.canControl) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Performance profile control is unavailable on this provider.");
    res.errorDetail = m_snapshot.performanceProfile.reason;
    return res;
  }
  if (res.requestedValue.isEmpty() ||
      !m_snapshot.performanceProfile.availableProfiles.contains(
          res.requestedValue)) {
    res.status = QStringLiteral("rejected");
    res.message =
        QStringLiteral("Profile '%1' is not supported by this device.")
            .arg(res.requestedValue);
    return res;
  }

  if (m_hooks.setPerformanceProfile) {
    res = m_hooks.setPerformanceProfile(res.requestedValue);
    res.actionId = QStringLiteral("set_performance_profile");
    res.targetId = m_snapshot.performanceProfile.deviceId;
    res.requestedValue = profile.trimmed();
    res.userConfirmed = true;
    return res;
  }
  return setPowerProfileViaDbus(res.requestedValue);
}

QVariantMap OemCenter::setPerformanceProfile(const QString &profile,
                                             bool userConfirmed) {
  const OemActionResult res =
      applyPerformanceProfileImpl(profile, userConfirmed);
  if (res.success && !res.verifiedValue.isEmpty()) {
    m_snapshot.performanceProfile.currentProfile = res.verifiedValue;
    for (auto &cap : m_snapshot.activeProvider.capabilities) {
      if (cap.id == QStringLiteral("platform_performance_profile")) {
        cap.currentValue = res.verifiedValue;
      }
    }
    emit snapshotChanged();
  }
  recordActionResult(res);
  return res.toVariantMap();
}

void OemCenter::setPerformanceProfileAsync(const QString &profile,
                                           bool userConfirmed) {
  if (m_actionBusy) {
    return;
  }
  m_actionBusy = true;
  emit actionBusyChanged();

  const OemCenterSnapshot snapCopy = m_snapshot;
  const OemProbeHooks hooks = m_hooks;
  auto *watcher = new QFutureWatcher<OemActionResult>(this);
  connect(watcher, &QFutureWatcher<OemActionResult>::finished, this,
          [this, watcher]() {
            const OemActionResult res = watcher->result();
            m_actionBusy = false;
            emit actionBusyChanged();
            if (res.success && !res.verifiedValue.isEmpty()) {
              m_snapshot.performanceProfile.currentProfile = res.verifiedValue;
              for (auto &cap : m_snapshot.activeProvider.capabilities) {
                if (cap.id == QStringLiteral("platform_performance_profile")) {
                  cap.currentValue = res.verifiedValue;
                }
              }
              emit snapshotChanged();
            }
            recordActionResult(res);
            watcher->deleteLater();
          });

  watcher->setFuture(
      QtConcurrent::run([snapCopy, hooks, profile, userConfirmed]() {
        OemCenter worker;
        worker.m_snapshot = snapCopy;
        worker.setProbeHooks(hooks);
        return worker.applyPerformanceProfileImpl(profile, userConfirmed);
      }));
}

OemActionResult OemCenter::applyBatteryChargeLimitImpl(int percent,
                                                       bool userConfirmed) {
  OemActionResult res;
  res.actionId = QStringLiteral("set_battery_charge_limit");
  res.targetId = m_snapshot.batteryManagement.batteryName;
  res.requestedValue = QString::number(percent);
  res.userConfirmed = userConfirmed;

  if (!userConfirmed) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Explicit user confirmation is required to change battery charge "
        "limit.");
    return res;
  }
  if (!m_snapshot.batteryManagement.batteryPresent ||
      m_snapshot.batteryManagement.batteryName.isEmpty()) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral("No validated battery device detected.");
    return res;
  }
  if (!m_snapshot.batteryManagement.canControlChargeLimit) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Battery charge limit control is read-only or unavailable on this "
        "system.");
    res.errorDetail = m_snapshot.batteryManagement.reason;
    return res;
  }
  if (percent < m_snapshot.batteryManagement.minSupportedChargeLimit ||
      percent > m_snapshot.batteryManagement.maxSupportedChargeLimit) {
    res.status = QStringLiteral("rejected");
    res.message =
        QStringLiteral("Charge limit %1% is outside supported range (%2-%3%).")
            .arg(percent)
            .arg(m_snapshot.batteryManagement.minSupportedChargeLimit)
            .arg(m_snapshot.batteryManagement.maxSupportedChargeLimit);
    return res;
  }

  if (m_hooks.setBatteryChargeLimit) {
    res = m_hooks.setBatteryChargeLimit(
        m_snapshot.batteryManagement.batteryName, percent);
    res.actionId = QStringLiteral("set_battery_charge_limit");
    res.targetId = m_snapshot.batteryManagement.batteryName;
    res.requestedValue = QString::number(percent);
    res.userConfirmed = true;
    return res;
  }
  return setAsusBatteryChargeLimitViaDbus(
      m_snapshot.batteryManagement.batteryName, percent);
}

QVariantMap OemCenter::setBatteryChargeLimit(int percent, bool userConfirmed) {
  const OemActionResult res =
      applyBatteryChargeLimitImpl(percent, userConfirmed);
  if (res.success) {
    bool ok = false;
    const int verified = res.verifiedValue.toInt(&ok);
    if (ok) {
      m_snapshot.batteryManagement.chargeEndThreshold = verified;
      for (auto &cap : m_snapshot.activeProvider.capabilities) {
        if (cap.id == QStringLiteral("battery_charge_limit")) {
          cap.currentValue = QStringLiteral("%1%").arg(verified);
        }
      }
      emit snapshotChanged();
    }
  }
  recordActionResult(res);
  return res.toVariantMap();
}

void OemCenter::setBatteryChargeLimitAsync(int percent, bool userConfirmed) {
  if (m_actionBusy) {
    return;
  }
  m_actionBusy = true;
  emit actionBusyChanged();

  const OemCenterSnapshot snapCopy = m_snapshot;
  const OemProbeHooks hooks = m_hooks;
  auto *watcher = new QFutureWatcher<OemActionResult>(this);
  connect(watcher, &QFutureWatcher<OemActionResult>::finished, this,
          [this, watcher]() {
            const OemActionResult res = watcher->result();
            m_actionBusy = false;
            emit actionBusyChanged();
            if (res.success) {
              bool ok = false;
              const int verified = res.verifiedValue.toInt(&ok);
              if (ok) {
                m_snapshot.batteryManagement.chargeEndThreshold = verified;
                for (auto &cap : m_snapshot.activeProvider.capabilities) {
                  if (cap.id == QStringLiteral("battery_charge_limit")) {
                    cap.currentValue = QStringLiteral("%1%").arg(verified);
                  }
                }
                emit snapshotChanged();
              }
            }
            recordActionResult(res);
            watcher->deleteLater();
          });

  watcher->setFuture(
      QtConcurrent::run([snapCopy, hooks, percent, userConfirmed]() {
        OemCenter worker;
        worker.m_snapshot = snapCopy;
        worker.setProbeHooks(hooks);
        return worker.applyBatteryChargeLimitImpl(percent, userConfirmed);
      }));
}

OemActionResult OemCenter::applyKeyboardBacklightImpl(int level,
                                                      bool userConfirmed) {
  OemActionResult res;
  res.actionId = QStringLiteral("set_keyboard_backlight");
  res.targetId = m_snapshot.keyboardBacklight.deviceId;
  res.requestedValue = QString::number(level);
  res.userConfirmed = userConfirmed;

  if (!userConfirmed) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Explicit user confirmation is required to change keyboard backlight.");
    return res;
  }
  if (!m_snapshot.keyboardBacklight.canControl ||
      m_snapshot.keyboardBacklight.deviceId.isEmpty() ||
      m_snapshot.keyboardBacklight.maxLevel <= 0) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Keyboard backlight control is unavailable on this device.");
    res.errorDetail = m_snapshot.keyboardBacklight.reason;
    return res;
  }
  if (level < 0 || level > m_snapshot.keyboardBacklight.maxLevel) {
    res.status = QStringLiteral("rejected");
    res.message =
        QStringLiteral("Keyboard backlight level %1 is outside range 0-%2.")
            .arg(level)
            .arg(m_snapshot.keyboardBacklight.maxLevel);
    return res;
  }

  if (m_hooks.setKeyboardBacklight) {
    res = m_hooks.setKeyboardBacklight(m_snapshot.keyboardBacklight.deviceId,
                                       level);
    res.actionId = QStringLiteral("set_keyboard_backlight");
    res.targetId = m_snapshot.keyboardBacklight.deviceId;
    res.requestedValue = QString::number(level);
    res.userConfirmed = true;
    return res;
  }
  return setKeyboardBacklightViaUpowerDbus(
      m_snapshot.keyboardBacklight.deviceId, level);
}

QVariantMap OemCenter::setKeyboardBacklightLevel(int level,
                                                 bool userConfirmed) {
  const OemActionResult res = applyKeyboardBacklightImpl(level, userConfirmed);
  if (res.success) {
    bool ok = false;
    const int verified = res.verifiedValue.toInt(&ok);
    if (ok) {
      m_snapshot.keyboardBacklight.currentLevel = verified;
      for (auto &cap : m_snapshot.activeProvider.capabilities) {
        if (cap.id == QStringLiteral("keyboard_backlight")) {
          cap.currentValue = QStringLiteral("%1 / %2").arg(verified).arg(
              m_snapshot.keyboardBacklight.maxLevel);
        }
      }
      emit snapshotChanged();
    }
  }
  recordActionResult(res);
  return res.toVariantMap();
}

void OemCenter::setKeyboardBacklightLevelAsync(int level, bool userConfirmed) {
  if (m_actionBusy) {
    return;
  }
  m_actionBusy = true;
  emit actionBusyChanged();

  const OemCenterSnapshot snapCopy = m_snapshot;
  const OemProbeHooks hooks = m_hooks;
  auto *watcher = new QFutureWatcher<OemActionResult>(this);
  connect(watcher, &QFutureWatcher<OemActionResult>::finished, this,
          [this, watcher]() {
            const OemActionResult res = watcher->result();
            m_actionBusy = false;
            emit actionBusyChanged();
            if (res.success) {
              bool ok = false;
              const int verified = res.verifiedValue.toInt(&ok);
              if (ok) {
                m_snapshot.keyboardBacklight.currentLevel = verified;
                for (auto &cap : m_snapshot.activeProvider.capabilities) {
                  if (cap.id == QStringLiteral("keyboard_backlight")) {
                    cap.currentValue =
                        QStringLiteral("%1 / %2").arg(verified).arg(
                            m_snapshot.keyboardBacklight.maxLevel);
                  }
                }
                emit snapshotChanged();
              }
            }
            recordActionResult(res);
            watcher->deleteLater();
          });

  watcher->setFuture(
      QtConcurrent::run([snapCopy, hooks, level, userConfirmed]() {
        OemCenter worker;
        worker.m_snapshot = snapCopy;
        worker.setProbeHooks(hooks);
        return worker.applyKeyboardBacklightImpl(level, userConfirmed);
      }));
}

QVariantMap OemCenter::launchVendorTool(const QString &toolId,
                                        bool userConfirmed) {
  OemActionResult res;
  res.actionId = QStringLiteral("launch_vendor_tool");
  res.targetId = toolId.trimmed();
  res.userConfirmed = userConfirmed;

  if (!userConfirmed) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Explicit user confirmation is required to launch a vendor "
        "application.");
    recordActionResult(res);
    return res.toVariantMap();
  }

  const CommunityToolSpec *spec = findToolSpec(res.targetId);
  if (!spec || !spec->isGuiApp) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral("Tool '%1' is not an allowlisted launchable "
                                 "vendor GUI application.")
                      .arg(res.targetId);
    recordActionResult(res);
    return res.toVariantMap();
  }

  const OemCommunityToolInfo *activeTool = nullptr;
  for (const auto &t : m_snapshot.activeProvider.tools) {
    if (t.id == res.targetId) {
      activeTool = &t;
      break;
    }
  }
  if (!activeTool) {
    res.status = QStringLiteral("rejected");
    res.message =
        QStringLiteral("Tool '%1' is not part of the active vendor provider.")
            .arg(res.targetId);
    recordActionResult(res);
    return res.toVariantMap();
  }
  if (!activeTool->canLaunch) {
    res.status = QStringLiteral("rejected");
    res.message =
        activeTool->launchReason.isEmpty()
            ? QStringLiteral("Tool '%1' cannot be launched right now.")
                  .arg(activeTool->displayName)
            : activeTool->launchReason;
    recordActionResult(res);
    return res.toVariantMap();
  }

  const QString launchTarget =
      activeTool->launchMethod == QStringLiteral("desktop_entry")
          ? activeTool->desktopId
          : spec->binaryName;

  const bool launched =
      m_hooks.launchVendorTool
          ? m_hooks.launchVendorTool(activeTool->id, activeTool->launchMethod,
                                     launchTarget)
          : launchAllowlistedAppDefault(activeTool->launchMethod, launchTarget);

  if (launched) {
    res.success = true;
    res.status = QStringLiteral("launched");
    res.verifiedValue = launchTarget;
    res.message = QStringLiteral("Launched %1 via verified %2.")
                      .arg(activeTool->displayName, activeTool->launchMethod);
  } else {
    res.status = QStringLiteral("failed");
    res.message =
        QStringLiteral("Failed to launch %1.").arg(activeTool->displayName);
    res.errorDetail =
        QStringLiteral("Launch target '%1' did not start.").arg(launchTarget);
  }

  recordActionResult(res);
  return res.toVariantMap();
}

QVariantMap OemCenter::requestRoStorePackageHandoff(const QString &packageId,
                                                    bool userConfirmed) {
  OemActionResult res;
  res.actionId = QStringLiteral("open_ro_store");
  res.targetId = packageId.trimmed();
  res.requestedValue = res.targetId;
  res.userConfirmed = userConfirmed;

  if (!userConfirmed) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral(
        "Explicit user confirmation is required before opening Ro-Store.");
    recordActionResult(res);
    return res.toVariantMap();
  }

  if (!isValidPackageId(res.targetId)) {
    res.status = QStringLiteral("rejected");
    res.message =
        QStringLiteral(
            "Package identifier '%1' is invalid or unknown and was rejected.")
            .arg(res.targetId);
    recordActionResult(res);
    return res.toVariantMap();
  }

  bool inRecommendations = false;
  for (const auto &rec : m_snapshot.packageRecommendations) {
    if (rec.packageId == res.targetId && rec.packageIdValid) {
      inRecommendations = true;
      break;
    }
  }
  if (!inRecommendations) {
    res.status = QStringLiteral("rejected");
    res.message = QStringLiteral("Package '%1' is not in the active vendor "
                                 "recommendation allowlist.")
                      .arg(res.targetId);
    recordActionResult(res);
    return res.toVariantMap();
  }

  if (!m_snapshot.roStoreBoundary.available) {
    res.status = QStringLiteral("not_integrated");
    res.message =
        m_snapshot.roStoreBoundary.reason.isEmpty()
            ? QStringLiteral("Ro-Store is not installed or available.")
            : m_snapshot.roStoreBoundary.reason;
    recordActionResult(res);
    return res.toVariantMap();
  }

  // Ro-Store v1.2.2 verified launch path only (zero fabricated CLI/URI flags).
  const bool launched =
      m_hooks.launchRoStoreApp
          ? m_hooks.launchRoStoreApp()
          : (hasDesktopEntryDefault(
                 QStringLiteral("org.projectro.RoStore.desktop"))
                 ? launchAllowlistedAppDefault(
                       QStringLiteral("desktop_entry"),
                       QStringLiteral("org.projectro.RoStore.desktop"))
                 : launchAllowlistedAppDefault(
                       QStringLiteral("allowlisted_binary"),
                       QStringLiteral("ro-store")));

  if (launched) {
    res.success = true;
    res.status = QStringLiteral("launched");
    res.verifiedValue = QStringLiteral("org.projectro.RoStore.desktop");
    res.message =
        QStringLiteral("Opened Ro-Store. Search for '%1' inside Ro-Store to "
                       "review details and confirm installation.")
            .arg(res.targetId);
  } else {
    res.status = QStringLiteral("failed");
    res.message = QStringLiteral("Failed to launch Ro-Store application.");
  }

  recordActionResult(res);
  return res.toVariantMap();
}

} // namespace RoControl
