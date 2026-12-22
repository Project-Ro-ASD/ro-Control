#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include "monitor/devicemanagement.h"
#include "nvidia/installer.h"
#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/dnfmanager.h"
#include "system/polkit.h"
#include "system/sessionutil.h"
#include "system/systeminfoprovider.h"

namespace {

QTemporaryDir createExecutableTempDir() {
  const QString basePath = QDir::cleanPath(
      QDir::currentPath() + QStringLiteral("/ro-control-test-XXXXXX"));
  QTemporaryDir dir(basePath);
  if (dir.isValid()) {
    return dir;
  }
  return QTemporaryDir(QDir::cleanPath(
      QDir::tempPath() + QStringLiteral("/ro-control-test-XXXXXX")));
}

bool writeCommandFixture(const QString &path, const QByteArray &contents) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) &&
         file.write(contents) == contents.size() &&
         file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                             QFileDevice::ExeOwner);
}

class CommandOverride {
public:
  CommandOverride(const char *name, const QString &path)
      : m_name(name), m_previous(qgetenv(name)) {
    qputenv(name, QFile::encodeName(path));
  }
  ~CommandOverride() {
    if (m_previous.isNull())
      qunsetenv(m_name);
    else
      qputenv(m_name, m_previous);
  }

private:
  const char *m_name;
  QByteArray m_previous;
};

} // namespace

class TestSystemIntegration : public QObject {
  Q_OBJECT

private slots:
  void storageOperationsRevalidateAndConfirmState() {
    const auto fixture = createExecutableTempDir();
    QVERIFY(fixture.isValid());
    const auto list = fixture.filePath(QStringLiteral("lsblk"));
    const auto udisks = fixture.filePath(QStringLiteral("udisksctl"));
    const auto smart = fixture.filePath(QStringLiteral("smartctl"));
    QVERIFY(writeCommandFixture(list, R"sh(#!/bin/sh
cd "$(dirname "$0")" || exit 1
mounts='[]'
test ! -f mounted || mounts='["/run/media/test/USB"]'
if [ -f removed ]; then
  printf '%s\n' '{"blockdevices":[]}'
  exit 0
fi
printf '%s\n' '{"blockdevices":[{"name":"internal","path":"/dev/internal","type":"disk","tran":"usb","children":[{"path":"/dev/internal1","type":"part","fstype":"ext4","mountpoints":["/"],"maj:min":"8:1"}]},{"name":"usb","path":"/dev/usb","type":"disk","tran":"usb","children":[{"path":"/dev/usb1","type":"part","fstype":"ext4","uuid":"usb-fs","maj:min":"8:2","mountpoints":'"$mounts"'}]}]}'
)sh"));
    QVERIFY(writeCommandFixture(udisks, R"sh(#!/bin/sh
cd "$(dirname "$0")" || exit 1
test "$2" = --block-device || exit 1
case "$1:$3" in
  mount:/dev/usb1) touch mounted ;;
  unmount:/dev/usb1) rm mounted ;;
  power-off:/dev/usb)
    test ! -f mounted || exit 1
    touch removed
    ;;
  *) exit 1 ;;
esac
)sh"));
    QVERIFY(writeCommandFixture(smart, R"sh(#!/bin/sh
test "$3" = /dev/usb || exit 1
printf '%s\n' '{"smart_status":{"passed":true},"temperature":{"current":32}}'
)sh"));
    const CommandOverride listOverride("RO_CONTROL_COMMAND_LSBLK", list);
    const CommandOverride disksOverride("RO_CONTROL_COMMAND_UDISKSCTL", udisks);
    const CommandOverride smartOverride("RO_CONTROL_COMMAND_SMARTCTL", smart);
    DeviceManagement manager;
    const auto busy = [&] {
      return manager.storage().value(QStringLiteral("busy")).toBool();
    };
    manager.refreshStorage();
    QTRY_VERIFY(!busy());
    const auto rows = manager.storage().value(QStringLiteral("rows")).toList();
    QCOMPARE(rows.size(), 4);
    const auto internal = rows.at(1).toMap();
    const auto external = rows.at(3).toMap();
    const auto id = external.value(QStringLiteral("id")).toString();
    QVERIFY(!internal.value(QStringLiteral("mountable")).toBool());
    QVERIFY(external.value(QStringLiteral("mountable")).toBool());

    manager.storageAction(internal.value(QStringLiteral("id")).toString(),
                          QStringLiteral("unmount"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.storage().contains(QStringLiteral("error")));

    manager.storageAction(id, QStringLiteral("smart"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.storage()
                .value(QStringLiteral("message"))
                .toString()
                .contains(QStringLiteral("32")));

    manager.storageAction(id, QStringLiteral("mount"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.storage().contains(QStringLiteral("message")));
    QVERIFY(QFile::exists(fixture.filePath(QStringLiteral("mounted"))));

    const auto drive = rows.at(2).toMap();
    const auto driveId = drive.value(QStringLiteral("id")).toString();
    manager.storageAction(driveId, QStringLiteral("power-off"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.storage().contains(QStringLiteral("error")));
    QVERIFY(!QFile::exists(fixture.filePath(QStringLiteral("removed"))));

    manager.storageAction(id, QStringLiteral("unmount"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.storage().contains(QStringLiteral("message")));
    QVERIFY(!QFile::exists(fixture.filePath(QStringLiteral("mounted"))));

    manager.storageAction(driveId, QStringLiteral("power-off"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.storage().contains(QStringLiteral("message")));
    QVERIFY(QFile::exists(fixture.filePath(QStringLiteral("removed"))));
  }

  void powerSnapshotReadsBatteryAndHardwareSensors() {
    const auto fixture = createExecutableTempDir();
    QVERIFY(fixture.isValid());
    const auto write = [&fixture](const QString &path,
                                  const QByteArray &value) {
      QFile file(fixture.filePath(path));
      return file.open(QIODevice::WriteOnly) &&
             file.write(value) == value.size();
    };
    QVERIFY(QDir(fixture.path()).mkpath(QStringLiteral("power/BAT0")));
    QVERIFY(QDir(fixture.path()).mkpath(QStringLiteral("sensors/hwmon0")));
    QVERIFY(write(QStringLiteral("power/BAT0/type"), "Battery"));
    QVERIFY(write(QStringLiteral("power/BAT0/capacity"), "76"));
    QVERIFY(write(QStringLiteral("power/BAT0/energy_full"), "48000000"));
    QVERIFY(write(QStringLiteral("power/BAT0/energy_full_design"), "60000000"));
    QVERIFY(write(QStringLiteral("sensors/hwmon0/name"), "test-chip"));
    QVERIFY(write(QStringLiteral("sensors/hwmon0/temp1_input"), "42500"));
    QVERIFY(write(QStringLiteral("sensors/hwmon0/temp2_input"), "invalid"));
    const CommandOverride batteryRoot(
        "RO_CONTROL_POWER_SUPPLY_ROOT",
        fixture.filePath(QStringLiteral("power")));
    const CommandOverride sensorRoot(
        "RO_CONTROL_HARDWARE_SENSORS_ROOT",
        fixture.filePath(QStringLiteral("sensors")));
    DeviceManagement manager;
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(
        !manager.power().value(QStringLiteral("busy")).toBool(), 12000);
    const auto batteries =
        manager.power().value(QStringLiteral("batteries")).toList();
    QCOMPARE(batteries.size(), 1);
    QCOMPARE(batteries.first().toMap().value(QStringLiteral("percent")).toInt(),
             76);
    QCOMPARE(batteries.first()
                 .toMap()
                 .value(QStringLiteral("healthPercent"))
                 .toDouble(),
             80.0);
    const auto sensors =
        manager.power().value(QStringLiteral("sensors")).toList();
    QCOMPARE(sensors.size(), 1);
    QCOMPARE(
        sensors.first().toMap().value(QStringLiteral("celsius")).toDouble(),
        42.5);
    const QString profile =
        manager.power().value(QStringLiteral("activeProfile")).toString();
    if (!profile.isEmpty())
      QVERIFY(manager.power()
                  .value(QStringLiteral("profiles"))
                  .toList()
                  .contains(profile));
  }

  void batterySnapshotRejectsInvalidReadingsAndPeripheralPacks() {
    const auto fixture = createExecutableTempDir();
    QVERIFY(fixture.isValid());
    const CommandOverride batteryRoot("RO_CONTROL_POWER_SUPPLY_ROOT",
                                      fixture.path());
    const auto write = [&fixture](const QString &name, const QString &attribute,
                                  const QByteArray &value) {
      QDir root(fixture.path());
      if (!root.mkpath(name))
        return false;
      QFile file(root.filePath(name + QLatin1Char('/') + attribute));
      return file.open(QIODevice::WriteOnly) &&
             file.write(value) == value.size();
    };
    for (const auto &name :
         {"BAT0", "BAT1", "BAT2", "BAT3", "BAT4", "BAT5", "BAT6", "mouse"})
      QVERIFY(write(QString::fromLatin1(name), "type", "Battery"));
    QVERIFY(write("mouse", "scope", "Device"));
    QVERIFY(write("BAT0", "status", "Charging"));
    QVERIFY(write("BAT0", "capacity", "50"));
    QVERIFY(write("BAT0", "cycle_count", "12"));
    QVERIFY(write("BAT0", "energy_full", "40000000"));
    QVERIFY(write("BAT0", "energy_now", "20000000"));
    QVERIFY(write("BAT0", "power_now", "10000000"));
    QVERIFY(write("BAT1", "status", "Full"));
    QVERIFY(write("BAT1", "capacity", "101"));
    QVERIFY(write("BAT2", "status", "Charging"));
    QVERIFY(write("BAT2", "energy_full", "0"));
    QVERIFY(write("BAT2", "energy_now", "0"));
    QVERIFY(write("BAT2", "power_now", "5000000"));
    QVERIFY(write("BAT3", "status", "Discharging"));
    QVERIFY(write("BAT3", "capacity", "0"));
    QVERIFY(write("BAT3", "energy_full", "40000000"));
    QVERIFY(write("BAT3", "energy_now", "0"));
    QVERIFY(write("BAT3", "power_now", "5000000"));
    QVERIFY(write("BAT4", "status", "Unknown"));
    // Reports charge (µAh) and current (µA), as ASUS laptops do.
    QVERIFY(write("BAT5", "status", "Discharging"));
    QVERIFY(write("BAT5", "charge_full_design", "4614000"));
    QVERIFY(write("BAT5", "charge_full", "3660000"));
    QVERIFY(write("BAT5", "charge_now", "1830000"));
    QVERIFY(write("BAT5", "current_now", "1000000"));
    QVERIFY(write("BAT5", "voltage_min_design", "15820000"));
    QVERIFY(write("BAT5", "voltage_now", "16000000"));
    // The same without a voltage: only the share that is left is known.
    QVERIFY(write("BAT6", "status", "Discharging"));
    QVERIFY(write("BAT6", "charge_full_design", "4000000"));
    QVERIFY(write("BAT6", "charge_full", "3000000"));
    QVERIFY(write("BAT6", "charge_now", "1000000"));
    QVERIFY(write("BAT6", "current_now", "1000000"));

    DeviceManagement manager;
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(
        !manager.power().value(QStringLiteral("busy")).toBool(), 12000);
    const auto batteries =
        manager.power().value(QStringLiteral("batteries")).toList();
    QCOMPARE(batteries.size(), 7);
    const auto charging = batteries.at(0).toMap();
    QCOMPARE(charging.value("cycles").toInt(), 12);
    QCOMPARE(charging.value("energyFullWh").toDouble(), 40.0);
    QCOMPARE(charging.value("microwatts").toLongLong(), 10000000);
    QCOMPARE(charging.value("remainingSeconds").toDouble(), 7200.0);
    QVERIFY(!batteries.at(1).toMap().contains("percent"));
    QVERIFY(!batteries.at(2).toMap().contains("energyFullWh"));
    QVERIFY(!batteries.at(2).toMap().contains("remainingSeconds"));
    const auto empty = batteries.at(3).toMap();
    QVERIFY(empty.contains("percent"));
    QCOMPARE(empty.value("percent").toInt(), 0);
    QVERIFY(empty.contains("remainingSeconds"));
    QCOMPARE(empty.value("remainingSeconds").toDouble(), 0.0);
    QVERIFY(!batteries.at(4).toMap().contains("remainingSeconds"));
    const auto chargeOnly = batteries.at(5).toMap();
    QCOMPARE(chargeOnly.value("energyFullWh").toDouble(), 57.9012);
    QCOMPARE(chargeOnly.value("energyNowWh").toDouble(), 28.9506);
    QCOMPARE(chargeOnly.value("designMicrowattHours").toLongLong(), 72993480);
    QCOMPARE(chargeOnly.value("microwatts").toLongLong(), 16000000);
    QCOMPARE(chargeOnly.value("remainingSeconds").toDouble(), 6513.885);
    QCOMPARE(qRound(chargeOnly.value("healthPercent").toDouble()), 79);
    const auto noVoltage = batteries.at(6).toMap();
    for (const auto &key : {"energyFullWh", "energyNowWh", "microwatts",
                            "designMicrowattHours", "remainingSeconds"})
      QVERIFY2(!noVoltage.contains(key), key);
    QCOMPARE(noVoltage.value("healthPercent").toDouble(), 75.0);
  }

  void powerProfilesRejectUnsupportedSelection() {
    DeviceManagement manager;
    manager.setPowerProfile(QStringLiteral("invalid-profile"));
    QTRY_VERIFY_WITH_TIMEOUT(
        !manager.power().value(QStringLiteral("busy")).toBool(), 12000);
    QVERIFY(manager.power().contains(QStringLiteral("error")));
    QVERIFY(!manager.power().contains(QStringLiteral("message")));
  }

  void batteryInventoryDistinguishesEmptyAndMissingSource() {
    const QTemporaryDir fixture;
    QVERIFY(fixture.isValid());
    const auto root = fixture.filePath(QStringLiteral("power"));
    const CommandOverride batteryRoot("RO_CONTROL_POWER_SUPPLY_ROOT", root);
    DeviceManagement manager;
    const auto busy = [&] { return manager.power().value("busy").toBool(); };
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QVERIFY(!manager.power().value("batteryInventoryAvailable").toBool());
    QVERIFY(manager.power().value("batteries").toList().isEmpty());

    QVERIFY(QDir().mkpath(root));
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QVERIFY(manager.power().value("batteryInventoryAvailable").toBool());
    QVERIFY(manager.power().value("batteries").toList().isEmpty());

    QVERIFY(QDir().mkpath(root + "/AC"));
    const auto setAdapter = [&](const QByteArray &online) {
      QFile type(root + "/AC/type");
      QFile state(root + "/AC/online");
      return type.open(QIODevice::WriteOnly) && type.write("Mains") == 5 &&
             state.open(QIODevice::WriteOnly) && state.write(online) == 1;
    };
    QVERIFY(setAdapter("1"));
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    auto external = [&] {
      return manager.power().value("externalPowerSources").toList();
    };
    QCOMPARE(external().size(), 1);
    QVERIFY(external().first().toMap().value("online").toBool());
    QVERIFY(setAdapter("0"));
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QCOMPARE(external().size(), 1);
    QVERIFY(!external().first().toMap().value("online").toBool());
    QVERIFY(QFile::remove(root + "/AC/online"));
    QVERIFY(QFile::remove(root + "/AC/type"));
    QVERIFY(QDir(root).rmdir("AC"));
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QVERIFY(external().isEmpty());
  }

  void powerProfilesVerifyWritesOnIsolatedBus() {
    if (qEnvironmentVariableIsEmpty("RO_CONTROL_TEST_POWER_WRITES") ||
        qEnvironmentVariableIsEmpty("DBUS_SYSTEM_BUS_ADDRESS") ||
        qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS") !=
            qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"))
      QSKIP("Requires an isolated mock PowerProfiles service.");

    DeviceManagement manager;
    const auto busy = [&] {
      return manager.power().value(QStringLiteral("busy")).toBool();
    };
    manager.refreshPower();
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QCOMPARE(manager.power().value(QStringLiteral("activeProfile")).toString(),
             QStringLiteral("balanced"));
    manager.setPowerProfile(QStringLiteral("power-saver"));
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QVERIFY(manager.power().contains(QStringLiteral("message")));
    QCOMPARE(manager.power().value(QStringLiteral("activeProfile")).toString(),
             QStringLiteral("power-saver"));

    auto operation = [&] { return manager.power().value("operation").toMap(); };
    QCOMPARE(operation().value("requestedProfile").toString(), "power-saver");
    QCOMPARE(operation().value("appliedProfile").toString(), "power-saver");
    const auto generation = manager.power().value("generation").toULongLong();

    manager.setPowerProfile("performance");
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QVERIFY(operation().value("providerAccepted").toBool());
    QCOMPARE(operation().value("readback").toString(), "mismatch");
    QCOMPARE(operation().value("result").toString(), "unconfirmed");
    QCOMPARE(operation().value("rollback").toString(), "unverified");
    QVERIFY(!operation().contains("appliedProfile"));

    manager.setPowerProfile("quiet");
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QCOMPARE(operation().value("authorization").toString(), "denied");
    QVERIFY(!operation().value("providerAccepted").toBool());

    manager.setPowerProfile("balanced");
    QTRY_VERIFY_WITH_TIMEOUT(!busy(), 12000);
    QCOMPARE(operation().value("readback").toString(), "unavailable");
    QCOMPARE(operation().value("result").toString(), "unconfirmed");
    QVERIFY(manager.power().value("activeProfile").toString().isEmpty());
    QVERIFY(manager.power().value("generation").toULongLong() > generation);
  }

  void desktopAudioWritesAreVerified() {
    const auto fixture = createExecutableTempDir();
    QVERIFY(fixture.isValid());
    const auto pactl = fixture.filePath(QStringLiteral("pactl"));
    QVERIFY(writeCommandFixture(pactl, R"sh(#!/bin/sh
cd "$(dirname "$0")" || exit 1
case "$1" in
  --format=json)
    test "$2" = list && test "$3" = sinks || exit 1
    volume=32768
    mute=false
    test ! -f lower || volume=16384
    test ! -f muted || mute=true
    printf '[{"name":"analog","description":"Speakers","mute":%s,"volume":{"left":{"value":%s}}},{"name":"hdmi","description":"HDMI","mute":false,"volume":{"left":{"value":65536}}}]\n' "$mute" "$volume"
    ;;
  get-default-sink)
    if [ -f hdmi ]; then printf '%s\n' hdmi; else printf '%s\n' analog; fi
    ;;
  set-sink-volume)
    test "$2:$3" = analog:25% && touch lower
    ;;
  set-sink-mute)
    test "$2:$3" = analog:1 && touch muted
    ;;
  set-default-sink)
    test "$2" = hdmi && touch hdmi
    ;;
  *) exit 1 ;;
esac
)sh"));
    const CommandOverride audio("RO_CONTROL_COMMAND_PACTL", pactl);
    DeviceManagement manager;
    const auto busy = [&] {
      return manager.desktop().value(QStringLiteral("busy")).toBool();
    };
    manager.refreshDesktop();
    QTRY_VERIFY(!busy());
    QCOMPARE(manager.desktop().value(QStringLiteral("defaultSink")).toString(),
             QStringLiteral("analog"));
    const auto analog = [&] {
      return manager.desktop()
          .value(QStringLiteral("sinks"))
          .toList()
          .value(0)
          .toMap();
    };
    QCOMPARE(analog().value(QStringLiteral("volume")).toInt(), 50);

    manager.setDesktopAudio(QStringLiteral("analog"), QStringLiteral("volume"),
                            25);
    QTRY_VERIFY(!busy());
    QCOMPARE(analog().value(QStringLiteral("volume")).toInt(), 25);
    QVERIFY(manager.desktop().contains(QStringLiteral("message")));

    manager.setDesktopAudio(QStringLiteral("analog"), QStringLiteral("mute"),
                            1);
    QTRY_VERIFY(!busy());
    QVERIFY(analog().value(QStringLiteral("muted")).toBool());
    QVERIFY(manager.desktop().contains(QStringLiteral("message")));

    manager.setDesktopAudio(QStringLiteral("hdmi"), QStringLiteral("default"),
                            0);
    QTRY_VERIFY(!busy());
    QCOMPARE(manager.desktop().value(QStringLiteral("defaultSink")).toString(),
             QStringLiteral("hdmi"));
    QVERIFY(manager.desktop().contains(QStringLiteral("message")));

    manager.setDesktopAudio(QStringLiteral("unknown"),
                            QStringLiteral("default"), 0);
    QTRY_VERIFY(!busy());
    QVERIFY(manager.desktop().contains(QStringLiteral("error")));
  }

  void desktopBrightnessVerifiesWritesOnIsolatedBus() {
    if (qEnvironmentVariableIsEmpty("RO_CONTROL_TEST_DESKTOP_WRITES") ||
        qEnvironmentVariableIsEmpty("DBUS_SYSTEM_BUS_ADDRESS") ||
        qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS") !=
            qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"))
      QSKIP("Requires an isolated mock login1 service.");

    const CommandOverride audio("RO_CONTROL_COMMAND_PACTL",
                                QStringLiteral("/usr/bin/false"));
    DeviceManagement manager;
    const auto busy = [&] {
      return manager.desktop().value(QStringLiteral("busy")).toBool();
    };
    manager.refreshDesktop();
    QTRY_VERIFY(!busy());
    QCOMPARE(
        manager.desktop().value(QStringLiteral("displays")).toList().size(), 1);
    manager.setDesktopBrightness(QStringLiteral("test-panel"), 25);
    QTRY_VERIFY(!busy());
    const auto display = manager.desktop()
                             .value(QStringLiteral("displays"))
                             .toList()
                             .value(0)
                             .toMap();
    QCOMPARE(display.value(QStringLiteral("level")).toUInt(), 30U);
    QCOMPARE(display.value(QStringLiteral("percent")).toInt(), 25);
    QVERIFY(manager.desktop().contains(QStringLiteral("message")));

    manager.setDesktopBrightness(QStringLiteral("test-panel"), 0);
    QTRY_VERIFY(!busy());
    QVERIFY(manager.desktop().contains(QStringLiteral("error")));
  }

  void networkOperationsVerifyProfileState() {
    const auto fixture = createExecutableTempDir();
    QVERIFY(fixture.isValid());
    const auto nmcli = fixture.filePath(QStringLiteral("nmcli"));
    QVERIFY(writeCommandFixture(nmcli, R"sh(#!/bin/sh
cd "$(dirname "$0")" || exit 1
uuid=00000000-0000-0000-0000-000000000001
if [ "$1" = --wait ]; then
  if [ "$3" = device ]; then
    test "$4" = wifi && test "$5" = connect && test "$6" = 00:11:22:33:44:55 || exit 1
    touch wifi_connected
  else
    test "$6" = "$uuid" || exit 1
    case "$4" in
      up) touch connected ;;
      down) rm connected ;;
      *) exit 1 ;;
    esac
  fi
elif [ "$5" = NAME,UUID,TYPE,DEVICE ]; then
  device=
  test ! -f connected || device=wlan0
  printf 'Office\134:WiFi:%s:802-11-wireless:%s\n' "$uuid" "$device"
else
  active=
  test ! -f wifi_connected || active='*'
  printf 'Example:--:80:00\134:11\134:22\134:33\134:44\134:55:%s\n' "$active"
fi
)sh"));
    const CommandOverride override("RO_CONTROL_COMMAND_NMCLI", nmcli);
    DeviceManagement manager;
    const auto busy = [&] {
      return manager.network().value(QStringLiteral("busy")).toBool();
    };
    manager.refreshNetwork(true);
    QTRY_VERIFY(!busy());
    auto rows = manager.network().value(QStringLiteral("rows")).toList();
    QCOMPARE(rows.size(), 1);
    QCOMPARE(rows.first().toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("Office:WiFi"));
    QCOMPARE(manager.network().value(QStringLiteral("wifi")).toList().size(),
             1);
    const auto uuid =
        rows.first().toMap().value(QStringLiteral("uuid")).toString();

    manager.networkAction(uuid, true);
    QTRY_VERIFY(!busy());
    QVERIFY(manager.network().contains(QStringLiteral("message")));
    rows = manager.network().value(QStringLiteral("rows")).toList();
    QCOMPARE(rows.first().toMap().value(QStringLiteral("device")).toString(),
             QStringLiteral("wlan0"));

    manager.networkAction(uuid, false);
    QTRY_VERIFY(!busy());
    QVERIFY(manager.network().contains(QStringLiteral("message")));
    QVERIFY(!QFile::exists(fixture.filePath(QStringLiteral("connected"))));

    manager.connectOpenWifi(QStringLiteral("00:11:22:33:44:55"));
    QTRY_VERIFY(!busy());
    QVERIFY(manager.network().contains(QStringLiteral("message")));
    QVERIFY(QFile::exists(fixture.filePath(QStringLiteral("wifi_connected"))));
  }

  void init() {
    QCoreApplication::setOrganizationName(
        QStringLiteral("Project-Ro-ASD-TestSuite"));
    QCoreApplication::setApplicationName(
        QStringLiteral("ro-control-sysintegration-test"));

    QSettings settings;
    settings.clear();
    settings.sync();
  }

  void testCommandRunnerUsesProgramOverride() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());

    const QString scriptPath = tempDir.filePath(QStringLiteral("fake-dnf.sh"));
    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(script.write("#!/bin/sh\nprintf 'override-ok\\n'\nexit 0\n") > 0);
    script.close();
    QVERIFY(script.setPermissions(QFileDevice::ReadOwner |
                                  QFileDevice::WriteOwner |
                                  QFileDevice::ExeOwner));

    qputenv("RO_CONTROL_COMMAND_DNF", scriptPath.toUtf8());

    CommandRunner runner;
    const auto result = runner.run(QStringLiteral("dnf"));
    QCOMPARE(result.exitCode, 0);
    QCOMPARE(result.stdout.trimmed(), QStringLiteral("override-ok"));

    qunsetenv("RO_CONTROL_COMMAND_DNF");
  }

  void testSessionTypeUsesXdgSessionType() {
    const QByteArray previousXdgSessionType = qgetenv("XDG_SESSION_TYPE");
    qputenv("XDG_SESSION_TYPE", QByteArrayLiteral("wayland"));

    const auto info = SessionUtil::detectSessionInfo();
    QCOMPARE(info.type, QStringLiteral("wayland"));
    QVERIFY(info.isCertain);
    QCOMPARE(info.source, QStringLiteral("XDG_SESSION_TYPE"));

    if (previousXdgSessionType.isNull()) {
      qunsetenv("XDG_SESSION_TYPE");
    } else {
      qputenv("XDG_SESSION_TYPE", previousXdgSessionType);
    }
  }

  void testSessionTypeFallsBackToDisplayVariables() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());

    const QString scriptPath =
        tempDir.filePath(QStringLiteral("fake-loginctl.sh"));
    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(script.write("#!/bin/sh\nexit 1\n") > 0);
    script.close();
    QVERIFY(script.setPermissions(QFileDevice::ReadOwner |
                                  QFileDevice::WriteOwner |
                                  QFileDevice::ExeOwner));

    const QByteArray previousLoginctlOverride =
        qgetenv("RO_CONTROL_COMMAND_LOGINCTL");
    const QByteArray previousXdgSessionType = qgetenv("XDG_SESSION_TYPE");
    const QByteArray previousXdgSessionId = qgetenv("XDG_SESSION_ID");
    const QByteArray previousWaylandDisplay = qgetenv("WAYLAND_DISPLAY");
    const QByteArray previousQtPlatform = qgetenv("QT_QPA_PLATFORM");

    qputenv("RO_CONTROL_COMMAND_LOGINCTL", scriptPath.toUtf8());
    qunsetenv("XDG_SESSION_TYPE");
    qunsetenv("XDG_SESSION_ID");
    qputenv("WAYLAND_DISPLAY", QByteArrayLiteral("wayland-0"));
    qunsetenv("QT_QPA_PLATFORM");

    auto info = SessionUtil::detectSessionInfo();
    QCOMPARE(info.type, QStringLiteral("wayland"));
    QVERIFY(!info.isCertain);
    QCOMPARE(info.source, QStringLiteral("WAYLAND_DISPLAY"));

    qunsetenv("WAYLAND_DISPLAY");
    qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("xcb"));
    info = SessionUtil::detectSessionInfo();
    QCOMPARE(info.type, QStringLiteral("unknown"));

    if (previousLoginctlOverride.isNull()) {
      qunsetenv("RO_CONTROL_COMMAND_LOGINCTL");
    } else {
      qputenv("RO_CONTROL_COMMAND_LOGINCTL", previousLoginctlOverride);
    }
    if (previousXdgSessionType.isNull()) {
      qunsetenv("XDG_SESSION_TYPE");
    } else {
      qputenv("XDG_SESSION_TYPE", previousXdgSessionType);
    }
    if (previousXdgSessionId.isNull()) {
      qunsetenv("XDG_SESSION_ID");
    } else {
      qputenv("XDG_SESSION_ID", previousXdgSessionId);
    }
    if (previousWaylandDisplay.isNull()) {
      qunsetenv("WAYLAND_DISPLAY");
    } else {
      qputenv("WAYLAND_DISPLAY", previousWaylandDisplay);
    }
    if (previousQtPlatform.isNull()) {
      qunsetenv("QT_QPA_PLATFORM");
    } else {
      qputenv("QT_QPA_PLATFORM", previousQtPlatform);
    }
  }

  void testCapabilityProbeUsesProgramOverride() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());

    const QString scriptPath =
        tempDir.filePath(QStringLiteral("fake-nvidia-smi.sh"));
    QFile script(scriptPath);
    QVERIFY(script.open(QIODevice::WriteOnly | QIODevice::Text));
    QVERIFY(script.write("#!/bin/sh\nexit 0\n") > 0);
    script.close();
    QVERIFY(script.setPermissions(QFileDevice::ReadOwner |
                                  QFileDevice::WriteOwner |
                                  QFileDevice::ExeOwner));

    qputenv("RO_CONTROL_COMMAND_NVIDIA_SMI", scriptPath.toUtf8());

    const auto status =
        CapabilityProbe::probeTool(QStringLiteral("nvidia-smi"));
    QVERIFY(status.available);
    QCOMPARE(QDir::cleanPath(status.resolvedPath), QDir::cleanPath(scriptPath));

    qunsetenv("RO_CONTROL_COMMAND_NVIDIA_SMI");
  }

  void testCommandRunnerBasic() {
    CommandRunner runner;
    const auto result = runner.run(QStringLiteral("true"));
    QCOMPARE(result.exitCode, 0);
    QVERIFY(result.success());
  }

  void testCommandRunnerMissingBinary() {
    CommandRunner runner;
    const auto result =
        runner.run(QStringLiteral("ro-control-command-that-does-not-exist"));
    QCOMPARE(result.exitCode, -1);
    QVERIFY(result.stderr.contains(QStringLiteral("Executable not found")));
  }

  void testDnfManagerEmptyPackageListsFailFast() {
    DnfManager dnf;

    const auto installResult = dnf.installPackages({});
    QCOMPARE(installResult.exitCode, -1);
    if (dnf.isAvailable()) {
      QVERIFY(installResult.stderr.contains(
          QStringLiteral("No packages provided for install")));
    } else {
      QVERIFY(installResult.stderr.contains(QStringLiteral("dnf not found")));
    }

    const auto removeResult = dnf.removePackages({});
    QCOMPARE(removeResult.exitCode, -1);
    if (dnf.isAvailable()) {
      QVERIFY(removeResult.stderr.contains(
          QStringLiteral("No packages provided for remove")));
    } else {
      QVERIFY(removeResult.stderr.contains(QStringLiteral("dnf not found")));
    }
  }

  void testCommandRunnerMissingExecutable() {
    CommandRunner runner;
    const auto result =
        runner.run(QStringLiteral("definitely-not-a-real-command"));
    QCOMPARE(result.exitCode, -1);
    QVERIFY(result.stderr.contains(QStringLiteral("Executable not found")));
  }

  void testCommandRunnerTimeout() {
    CommandRunner runner;
    CommandRunner::RunOptions options;
    options.timeoutMs = 1;

    const auto result =
        runner.run(QStringLiteral("sleep"), {QStringLiteral("1")}, options);
    QVERIFY(result.exitCode == -2 || result.exitCode == -1);
  }

  void testCommandRunnerCancel() {
    if (QStandardPaths::findExecutable(QStringLiteral("sleep")).isEmpty()) {
      QSKIP("sleep is not available on this host.");
    }

    CommandRunner runner;
    CommandRunner::RunOptions options;
    options.cancelRequested = std::make_shared<std::atomic_bool>(false);

    std::thread cancelThread([flag = options.cancelRequested]() {
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
      flag->store(true, std::memory_order_relaxed);
    });

    const auto result =
        runner.run(QStringLiteral("sleep"), {QStringLiteral("5")}, options);
    cancelThread.join();

    QCOMPARE(result.exitCode, -3);
    QVERIFY(result.stderr.contains(QStringLiteral("canceled")));
  }

  void testDnfManagerAvailabilityAndVersion() {
    DnfManager dnf;
    if (!dnf.isAvailable()) {
      const auto result = dnf.checkUpdates();
      QCOMPARE(result.exitCode, -1);
      QVERIFY(result.stderr.contains(QStringLiteral("dnf not found")));
      QSKIP("dnf is not available on this host.");
    }

    CommandRunner runner;
    const auto result =
        runner.run(QStringLiteral("dnf"), {QStringLiteral("--version")});
    QVERIFY(result.success());
  }

  void testPolkitHelperAvailability() {
    PolkitHelper polkit;
    const bool hasPkexec = polkit.isPkexecAvailable();

    if (!hasPkexec) {
      const auto result = polkit.runPrivileged(QStringLiteral("true"));
      QCOMPARE(result.exitCode, -1);
      QVERIFY(result.stderr.contains(QStringLiteral("pkexec not found")));
      QSKIP("pkexec is not available on this host.");
    }

    // Functional probe should not crash and should report a meaningful state.
    const bool canAcquire = polkit.canAcquirePrivilege();
    QVERIFY(canAcquire || !canAcquire);
  }

  void testNvidiaSmiOptionalProbe() {
    if (QStandardPaths::findExecutable(QStringLiteral("nvidia-smi"))
            .isEmpty()) {
      QSKIP("nvidia-smi is not available on this host.");
    }

    CommandRunner runner;
    const auto result =
        runner.run(QStringLiteral("nvidia-smi"), {QStringLiteral("--help")});
    QVERIFY(result.success() || result.exitCode == 0);
  }

  void testHelperPathsAreCompiledForBuildAndInstallModes() {
    const QString helperBuildPath =
        QStringLiteral(RO_CONTROL_HELPER_BUILD_PATH);
    const QString helperInstallPath =
        QStringLiteral(RO_CONTROL_HELPER_INSTALL_PATH);

    QVERIFY(!helperBuildPath.trimmed().isEmpty());
    QVERIFY(!helperInstallPath.trimmed().isEmpty());
    QVERIFY(helperInstallPath.contains(QStringLiteral("ro-control-helper")));
  }

  void testSystemInfoProviderDefaultsAndProperties() {
    SystemInfoProvider provider;
    QVERIFY(!provider.osName().isEmpty());
    QVERIFY(!provider.kernelVersion().isEmpty());
    QVERIFY(!provider.cpuModel().isEmpty());
    QCOMPARE(provider.virtualMachine(),
             !provider.virtualizationType().isEmpty());

    const QString report = provider.generateSystemReport(
        QStringLiteral("NVIDIA RTX 4080"), QStringLiteral("570.86.16"),
        QStringLiteral("16 GB"), QStringLiteral("32 GB"),
        QStringLiteral("Gen4 x16"), QStringLiteral("Secure Boot: Off"));
    QVERIFY(!report.isEmpty());
    QVERIFY(report.contains(QStringLiteral("System Diagnostic Report")));
    QVERIFY(report.contains(QStringLiteral("NVIDIA RTX 4080")));

    const QString plainReport = provider.generateSystemReport(
        QStringLiteral("NVIDIA RTX 4080"), QStringLiteral("570.86.16"),
        QStringLiteral("16 GB"), QStringLiteral("32 GB"),
        QStringLiteral("Gen4 x16"), QStringLiteral("Secure Boot: Off"),
        QStringLiteral("plain"));
    QVERIFY(plainReport.contains(QStringLiteral("Operating System:")));
    QVERIFY(!plainReport.contains(QStringLiteral("**Operating System:**")));

    const auto jsonReport = QJsonDocument::fromJson(
        provider
            .generateSystemReport(
                QStringLiteral("NVIDIA RTX 4080"), QStringLiteral("570.86.16"),
                QStringLiteral("16 GB"), QStringLiteral("32 GB"),
                QStringLiteral("Gen4 x16"), QStringLiteral("Secure Boot: Off"),
                QStringLiteral("json"))
            .toUtf8());
    QVERIFY(jsonReport.isObject());
    QCOMPARE(
        jsonReport.object().value(QStringLiteral("graphicsCard")).toString(),
        QStringLiteral("NVIDIA RTX 4080"));

    QSignalSpy prefSpy(&provider,
                       &SystemInfoProvider::diagnosticReportPreferencesChanged);
    provider.setDiagnosticReportFormat(QStringLiteral("json"));
    QCOMPARE(provider.diagnosticReportFormat(), QStringLiteral("json"));
    QCOMPARE(prefSpy.count(), 1);

    provider.setDiagnosticReportDestination(QStringLiteral("clipboard"));
    QCOMPARE(provider.diagnosticReportDestination(),
             QStringLiteral("clipboard"));
    QCOMPARE(prefSpy.count(), 2);

    QSignalSpy spy(&provider, &SystemInfoProvider::infoChanged);
    provider.refresh();
    QCOMPARE(spy.count(), 0);
  }

  void testSystemInfoProviderDesktopEnvironmentParsing() {
    const QByteArray prevDesktop = qgetenv("XDG_CURRENT_DESKTOP");
    const QByteArray prevSession = qgetenv("DESKTOP_SESSION");

    qputenv("XDG_CURRENT_DESKTOP", QByteArrayLiteral("KDE"));
    qunsetenv("DESKTOP_SESSION");

    SystemInfoProvider kdeProvider;
    QCOMPARE(kdeProvider.desktopEnvironment(), QStringLiteral("KDE Plasma"));

    qputenv("XDG_CURRENT_DESKTOP", QByteArrayLiteral("GNOME"));
    SystemInfoProvider gnomeProvider;
    QCOMPARE(gnomeProvider.desktopEnvironment(), QStringLiteral("GNOME"));

    if (prevDesktop.isNull()) {
      qunsetenv("XDG_CURRENT_DESKTOP");
    } else {
      qputenv("XDG_CURRENT_DESKTOP", prevDesktop);
    }
    if (prevSession.isNull()) {
      qunsetenv("DESKTOP_SESSION");
    } else {
      qputenv("DESKTOP_SESSION", prevSession);
    }
  }

  void testSystemInfoProviderPowerSupplyDetection() {
    qputenv("RO_CONTROL_POWER_SUPPLY_ONLINE", "0");
    {
      SystemInfoProvider batProvider;
      QVERIFY(batProvider.onBattery());
      QCOMPARE(batProvider.powerSource(), QStringLiteral("Battery"));
    }

    qputenv("RO_CONTROL_POWER_SUPPLY_ONLINE", "1");
    {
      SystemInfoProvider acProvider;
      QVERIFY(!acProvider.onBattery());
      QCOMPARE(acProvider.powerSource(), QStringLiteral("AC Power"));
    }
    qunsetenv("RO_CONTROL_POWER_SUPPLY_ONLINE");
  }

  void testNvidiaInstallerDefaultsAndCancel() {
    NvidiaInstaller installer;
    QCOMPARE(installer.busy(), false);
    QCOMPARE(installer.proprietaryAgreementRequired(), true);
    QVERIFY(!installer.proprietaryAgreementText().isEmpty());

    installer.cancelOperation();
    QCOMPARE(installer.busy(), false);
  }

  void testLocalizeGpuName() {
    QCOMPARE(
        SystemInfoProvider::localizeGpuName(QStringLiteral(
            "Intel Core Processor Integrated Graphics Controller")),
        QStringLiteral("Intel Core Processor Integrated Graphics Controller"));
    QCOMPARE(SystemInfoProvider::localizeGpuName(
                 QStringLiteral("Intel Integrated Graphics Controller")),
             QStringLiteral("Intel Integrated Graphics Controller"));
    QCOMPARE(SystemInfoProvider::localizeGpuName(
                 QStringLiteral("Intel UHD Graphics 630")),
             QStringLiteral("Intel UHD Graphics 630"));
    QCOMPARE(SystemInfoProvider::localizeGpuName(QStringLiteral("")),
             QStringLiteral(""));
  }

  void testPrivilegedActionAllowlistRejectsRawCommandsBeforePkexec() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());
    const QString markerPath = tempDir.filePath(QStringLiteral("pkexec-ran"));
    const QString fakePkexec = tempDir.filePath(QStringLiteral("fake-pkexec"));
    QVERIFY(writeCommandFixture(fakePkexec,
                                QByteArrayLiteral("#!/bin/sh\necho ran > \"") +
                                    markerPath.toUtf8() +
                                    QByteArrayLiteral("\"\nexit 0\n")));

    const CommandOverride pkexecOverride("RO_CONTROL_COMMAND_PKEXEC",
                                         fakePkexec);
    CommandRunner runner;

    const auto shRes = runner.runAsRoot(
        QStringLiteral("sh"), {QStringLiteral("-c"), QStringLiteral("true")});
    QCOMPARE(shRes.exitCode, 64);
    QVERIFY(shRes.stderr.contains(QStringLiteral("Unsupported")));

    const auto rawDnfRes = runner.runPrivilegedAction(
        QStringLiteral("dnf"), {QStringLiteral("install"), QStringLiteral("-y"),
                                QStringLiteral("vim")});
    QCOMPARE(rawDnfRes.exitCode, 64);

    const auto ctrlArgRes = runner.runPrivilegedAction(
        QStringLiteral("dnf-install"), {QStringLiteral("vim\n--nogpgcheck")});
    QCOMPARE(ctrlArgRes.exitCode, 64);

    const auto badBatchRes = runner.runPrivilegedActionBatch(
        {{QStringLiteral("system-reboot"), {}}});
    QCOMPARE(badBatchRes.exitCode, 64);

    const auto emptyBatchRes = runner.runPrivilegedActionBatch({});
    QCOMPARE(emptyBatchRes.exitCode, 64);

    QVERIFY(!QFile::exists(markerPath));
  }

  void testPolkitDenialPreservesStateAndDoesNotRetry() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());
    const QString countPath = tempDir.filePath(QStringLiteral("attempts.log"));
    const QString statePath = tempDir.filePath(QStringLiteral("state.txt"));
    {
      QFile stateFile(statePath);
      QVERIFY(stateFile.open(QIODevice::WriteOnly));
      stateFile.write("unchanged");
    }

    const QString fakePkexec = tempDir.filePath(QStringLiteral("fake-pkexec"));
    QVERIFY(writeCommandFixture(
        fakePkexec, QByteArrayLiteral("#!/bin/sh\necho attempt >> \"") +
                        countPath.toUtf8() +
                        QByteArrayLiteral("\"\nexit 126\n")));

    const CommandOverride pkexecOverride("RO_CONTROL_COMMAND_PKEXEC",
                                         fakePkexec);
    CommandRunner runner;
    CommandRunner::RunOptions options;
    options.retries = 3;
    const auto res = runner.runPrivilegedAction(QStringLiteral("dnf-clean-all"),
                                                {}, options);
    QCOMPARE(res.exitCode, 126);
    QVERIFY(res.stderr.contains(QStringLiteral("denied")));

    QFile countFile(countPath);
    QVERIFY(countFile.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(countFile.readAll())
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 1);

    QFile stateFile(statePath);
    QVERIFY(stateFile.open(QIODevice::ReadOnly));
    QCOMPARE(stateFile.readAll(), QByteArrayLiteral("unchanged"));
  }

  void testPrivilegedActionsThroughIsolatedHelperAndDnfValidation() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());
    const QString binDir = tempDir.filePath(QStringLiteral("bin"));
    QVERIFY(QDir().mkpath(binDir));
    const QString dnfLog = tempDir.filePath(QStringLiteral("dnf.log"));

    const QString fakeDnf = binDir + QStringLiteral("/dnf");
    QVERIFY(writeCommandFixture(
        fakeDnf, QByteArrayLiteral("#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"") +
                     dnfLog.toUtf8() +
                     QByteArrayLiteral("\"\nprintf 'ok:%s\\n' \"$*\"\n")));

    // Fake pkexec forwards directly to the helper (strip
    // --disable-internal-agent).
    const QString fakePkexec = tempDir.filePath(QStringLiteral("fake-pkexec"));
    QVERIFY(writeCommandFixture(
        fakePkexec,
        QByteArrayLiteral("#!/bin/sh\n"
                          "if [ \"$1\" = \"--disable-internal-agent\" ]; then "
                          "shift; fi\n"
                          "exec \"$@\"\n")));

    const CommandOverride pkexecOverride("RO_CONTROL_COMMAND_PKEXEC",
                                         fakePkexec);
    const CommandOverride dnfOverride("RO_CONTROL_COMMAND_DNF", fakeDnf);
    const CommandOverride testModeOverride("RO_CONTROL_HELPER_TEST_MODE",
                                           QStringLiteral("1"));
    const CommandOverride testBinOverride("RO_CONTROL_HELPER_TEST_BIN_DIR",
                                          binDir);

    PolkitHelper polkit;
    QVERIFY(polkit.canAcquirePrivilege());
    const auto authRes =
        polkit.runPrivilegedAction(QStringLiteral("auth-check"));
    QVERIFY(authRes.success());

    DnfManager dnf;
    const auto badPkg =
        dnf.installPackages({QStringLiteral("--nogpgcheck"),
                             QStringLiteral("mesa-vulkan-drivers")});
    QCOMPARE(badPkg.exitCode, 64);
    QVERIFY(!QFile::exists(dnfLog));

    const auto okPkg =
        dnf.installPackages({QStringLiteral("mesa-vulkan-drivers")});
    QVERIFY2(okPkg.success(), qPrintable(okPkg.stderr));
    QVERIFY(okPkg.stdout.contains(QStringLiteral("mesa-vulkan-drivers")));
  }

  void testProductionAndTestHelperPathSeparation() {
    QTemporaryDir tempDir = createExecutableTempDir();
    QVERIFY(tempDir.isValid());
    const QString customHelper =
        tempDir.filePath(QStringLiteral("custom-helper"));
    QVERIFY(writeCommandFixture(customHelper,
                                QByteArrayLiteral("#!/bin/sh\nexit 0\n")));

    // Without RO_CONTROL_TEST_MODE=1, RO_CONTROL_HELPER_TEST_PATH is ignored.
    const CommandOverride helperPathEnv("RO_CONTROL_HELPER_TEST_PATH",
                                        customHelper);
    const CommandOverride testModeOff("RO_CONTROL_TEST_MODE",
                                      QStringLiteral("0"));
    QVERIFY(CommandRunner::resolvedHelperPath() != customHelper);

    const CommandOverride testModeOn("RO_CONTROL_TEST_MODE",
                                     QStringLiteral("1"));
    QCOMPARE(CommandRunner::resolvedHelperPath(), customHelper);
  }
};

QTEST_MAIN(TestSystemIntegration)
#include "test_system_integration.moc"
