#include "monitor/devicemanagement.h"

#include "system/commandrunner.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QtConcurrentRun>
#include <algorithm>
#include <limits>

namespace {

CommandRunner::Result command(const QString &program, const QStringList &args,
                              int timeout = 15000) {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = timeout;
  return runner.run(program, args, options);
}

QString providerError(const CommandRunner::Result &reply) {
  return reply.stderr.trimmed().isEmpty() ? reply.stdout.trimmed()
                                          : reply.stderr.trimmed();
}

bool systemMount(const QString &path) {
  return path == QStringLiteral("/") || path == QStringLiteral("/home") ||
         path == QStringLiteral("/var") || path == QStringLiteral("/boot") ||
         path.startsWith(QStringLiteral("/boot/")) ||
         path == QStringLiteral("/usr") || path == QStringLiteral("[SWAP]");
}

bool containsSystemMount(const QJsonObject &device) {
  for (const auto &mount :
       device.value(QStringLiteral("mountpoints")).toArray()) {
    if (systemMount(mount.toString()))
      return true;
  }
  for (const auto &child : device.value(QStringLiteral("children")).toArray()) {
    if (containsSystemMount(child.toObject()))
      return true;
  }
  return false;
}

bool hasActiveStorageStack(const QJsonObject &device, bool topLevel = true) {
  for (const auto &mount :
       device.value(QStringLiteral("mountpoints")).toArray()) {
    if (!mount.toString().isEmpty())
      return true;
  }
  if (!topLevel &&
      device.value(QStringLiteral("type")).toString() != QStringLiteral("part"))
    return true;
  for (const auto &child : device.value(QStringLiteral("children")).toArray()) {
    if (hasActiveStorageStack(child.toObject(), false))
      return true;
  }
  return false;
}

QString usbDevicePath(const QJsonObject &disk) {
  const QString name =
      QFileInfo(disk.value(QStringLiteral("path")).toString()).fileName();
  const QString canonical =
      QFileInfo(QStringLiteral("/sys/class/block/%1/device").arg(name))
          .canonicalFilePath();
  if (canonical.isEmpty())
    return {};
  QDir parent(canonical);
  do {
    if (parent.exists(QStringLiteral("idVendor")) &&
        parent.exists(QStringLiteral("idProduct")))
      return parent.path();
  } while (!parent.isRoot() && parent.cdUp());
  return {};
}

void appendDisk(QVariantList &rows, const QJsonObject &node, bool removable,
                const QString &physicalPath, bool sharedUsb,
                QString encryption = {}, int depth = 0) {
  const QString path = node.value(QStringLiteral("path")).toString();
  const QString type = node.value(QStringLiteral("type")).toString();
  QStringList mounts;
  for (const auto &mount :
       node.value(QStringLiteral("mountpoints")).toArray()) {
    if (!mount.toString().isEmpty())
      mounts.append(mount.toString());
  }
  const QString fs = node.value(QStringLiteral("fstype")).toString();
  if (fs == QStringLiteral("crypto_LUKS"))
    encryption = QStringLiteral("LUKS");
  else if (encryption.isEmpty() && type == QStringLiteral("crypt"))
    encryption = QStringLiteral("dm-crypt");
  const bool userMountsOnly =
      std::all_of(mounts.cbegin(), mounts.cend(), [](const QString &mount) {
        return mount.startsWith(QStringLiteral("/run/media/")) ||
               mount.startsWith(QStringLiteral("/media/"));
      });
  const bool mountable =
      removable && userMountsOnly &&
      (type == QStringLiteral("part") || type == QStringLiteral("disk")) &&
      !fs.isEmpty() && fs != QStringLiteral("swap") &&
      !fs.endsWith(QStringLiteral("_member")) &&
      fs != QStringLiteral("crypto_LUKS") &&
      node.value(QStringLiteral("children")).toArray().isEmpty();
  if (path.startsWith(QStringLiteral("/dev/"))) {
    QVariantMap row = node.toVariantMap();
    row.remove(QStringLiteral("children"));
    row.insert(QStringLiteral("mounts"), mounts);
    row.insert(QStringLiteral("mounted"), !mounts.isEmpty());
    row.insert(QStringLiteral("encryption"), encryption);
    row.insert(QStringLiteral("depth"), depth);
    row.insert(QStringLiteral("canPowerOff"),
               removable && depth == 0 && !sharedUsb &&
                   node.value(QStringLiteral("tran")).toString() ==
                       QStringLiteral("usb") &&
                   !hasActiveStorageStack(node));
    row.insert(QStringLiteral("mountable"), mountable);
    row.insert(QStringLiteral("smartDevice"), physicalPath);
    const QString identity =
        path + QLatin1Char('|') +
        node.value(QStringLiteral("maj:min")).toString() + QLatin1Char('|') +
        node.value(QStringLiteral("uuid")).toString() + QLatin1Char('|') +
        node.value(QStringLiteral("serial")).toString();
    row.insert(QStringLiteral("id"), identity);
    rows.append(row);
  }
  for (const auto &child : node.value(QStringLiteral("children")).toArray())
    appendDisk(rows, child.toObject(), removable, physicalPath, sharedUsb,
               encryption, depth + 1);
}

QVariantMap storageSnapshot() {
  const auto reply = command(
      QStringLiteral("lsblk"),
      {QStringLiteral("--json"), QStringLiteral("--tree"),
       QStringLiteral("--output"),
       QStringLiteral("NAME,PATH,TYPE,FSTYPE,MOUNTPOINTS,RM,HOTPLUG,TRAN,SIZE,"
                      "UUID,SERIAL,MAJ:MIN,MODEL,VENDOR,RO,ROTA")});
  const auto document = QJsonDocument::fromJson(reply.stdout.toUtf8());
  const auto devices = document.object().value(QStringLiteral("blockdevices"));
  if (!reply.success() || !devices.isArray())
    return {{QStringLiteral("error"),
             reply.success()
                 ? DeviceManagement::tr("Invalid block device inventory.")
                 : providerError(reply)}};

  const auto deviceList = devices.toArray();
  QHash<QString, int> usbDrives;
  for (const auto &item : deviceList) {
    const auto disk = item.toObject();
    if (disk.value(QStringLiteral("tran")).toString() != QStringLiteral("usb"))
      continue;
    const auto physicalPath = usbDevicePath(disk);
    if (!physicalPath.isEmpty())
      ++usbDrives[physicalPath];
  }

  QVariantList rows;
  for (const auto &item : deviceList) {
    const auto disk = item.toObject();
    const bool physical =
        disk.value(QStringLiteral("type")).toString() == QStringLiteral("disk");
    const bool external = physical && !containsSystemMount(disk) &&
                          (disk.value(QStringLiteral("rm")).toBool() ||
                           disk.value(QStringLiteral("hotplug")).toBool() ||
                           disk.value(QStringLiteral("tran")).toString() ==
                               QStringLiteral("usb"));
    const QString name = disk.value(QStringLiteral("name")).toString();
    const bool virtualDisk = name.startsWith(QStringLiteral("zram")) ||
                             name.startsWith(QStringLiteral("loop")) ||
                             name.startsWith(QStringLiteral("ram"));
    const bool sharedUsb = usbDrives.value(usbDevicePath(disk)) > 1;
    appendDisk(rows, disk, external,
               physical && !virtualDisk
                   ? disk.value(QStringLiteral("path")).toString()
                   : QString(),
               sharedUsb);
  }
  return {{QStringLiteral("rows"), rows}};
}

QStringList nmFields(const QString &line) {
  QStringList fields;
  QString field;
  bool escaped = false;
  for (const auto ch : line) {
    if (!escaped && ch == QLatin1Char(':')) {
      fields.append(field);
      field.clear();
    } else if (!escaped && ch == QLatin1Char('\\')) {
      escaped = true;
      continue;
    } else {
      field += ch;
    }
    escaped = false;
  }
  fields.append(field);
  return fields;
}

QVariantMap networkSnapshot(bool scanWifi, bool rescan = true) {
  const QString nmcli = QStringLiteral("nmcli");
  const auto profiles =
      command(nmcli, {QStringLiteral("--terse"), QStringLiteral("--escape"),
                      QStringLiteral("yes"), QStringLiteral("--fields"),
                      QStringLiteral("NAME,UUID,TYPE,DEVICE"),
                      QStringLiteral("connection"), QStringLiteral("show")});
  if (!profiles.success())
    return {{QStringLiteral("error"), providerError(profiles)}};

  QVariantList rows;
  for (const auto &line :
       profiles.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
    const auto fields = nmFields(line);
    if (fields.size() != 4)
      continue;
    rows.append(QVariantMap{{QStringLiteral("name"), fields[0]},
                            {QStringLiteral("uuid"), fields[1]},
                            {QStringLiteral("type"), fields[2]},
                            {QStringLiteral("device"), fields[3]}});
  }
  QVariantMap snapshot{{QStringLiteral("rows"), rows}};
  if (!scanWifi)
    return snapshot;

  const auto wifi =
      command(nmcli,
              {QStringLiteral("--terse"), QStringLiteral("--escape"),
               QStringLiteral("yes"), QStringLiteral("--fields"),
               QStringLiteral("SSID,SECURITY,SIGNAL,BSSID,IN-USE"),
               QStringLiteral("device"), QStringLiteral("wifi"),
               QStringLiteral("list"), QStringLiteral("--rescan"),
               rescan ? QStringLiteral("yes") : QStringLiteral("no")},
              25000);
  QVariantList networks;
  for (const auto &line :
       wifi.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
    const auto fields = nmFields(line);
    if (fields.size() == 5 && !fields[0].isEmpty())
      networks.append(QVariantMap{
          {QStringLiteral("ssid"), fields[0]},
          {QStringLiteral("security"), fields[1]},
          {QStringLiteral("signal"), fields[2]},
          {QStringLiteral("bssid"), fields[3]},
          {QStringLiteral("active"), fields[4] == QStringLiteral("*")},
          {QStringLiteral("open"),
           fields[1].isEmpty() || fields[1] == QStringLiteral("--")}});
  }
  snapshot.insert(QStringLiteral("wifi"), networks);
  if (!wifi.success())
    snapshot.insert(QStringLiteral("error"), providerError(wifi));
  return snapshot;
}

struct PowerEndpoint {
  QString service;
  QString path;
  QString owner;
};

const auto propertiesInterface =
    QStringLiteral("org.freedesktop.DBus.Properties");

QString powerProfileOwner(const PowerEndpoint &endpoint) {
  auto *bus = QDBusConnection::systemBus().interface();
  return bus ? bus->serviceOwner(endpoint.service).value() : QString{};
}

QVariantMap readPowerProfiles(const PowerEndpoint &endpoint) {
  if (endpoint.owner.isEmpty())
    return {};
  auto request = QDBusMessage::createMethodCall(endpoint.owner, endpoint.path,
                                                propertiesInterface,
                                                QStringLiteral("GetAll"));
  request << endpoint.service;
  const QDBusReply<QVariantMap> reply =
      QDBusConnection::systemBus().call(request, QDBus::Block, 4000);
  if (!reply.isValid() || powerProfileOwner(endpoint) != endpoint.owner)
    return {};
  return reply.value();
}

PowerEndpoint powerEndpoint(QVariantMap &properties) {
  // Prefer the modern API when owned. A failing owner must not cause a
  // mutation to be redirected to a different policy service.
  PowerEndpoint endpoint{
      QStringLiteral("org.freedesktop.UPower.PowerProfiles"),
      QStringLiteral("/org/freedesktop/UPower/PowerProfiles"),
      {}};
  endpoint.owner = powerProfileOwner(endpoint);
  if (endpoint.owner.isEmpty()) {
    endpoint = {QStringLiteral("net.hadess.PowerProfiles"),
                QStringLiteral("/net/hadess/PowerProfiles"),
                {}};
    endpoint.owner = powerProfileOwner(endpoint);
  }
  properties = readPowerProfiles(endpoint);
  return endpoint;
}

QVariantMap batterySnapshot() {
  const QDir root(
      qEnvironmentVariable("RO_CONTROL_POWER_SUPPLY_ROOT",
                           QStringLiteral("/sys/class/power_supply")));
  bool available = root.exists() && root.isReadable();
  QVariantList result;
  QVariantList externalSources;
  for (const auto &device :
       root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QDir directory(device.absoluteFilePath());
    const auto read = [&directory](const QString &attribute) {
      QFile file(directory.filePath(attribute));
      return file.open(QIODevice::ReadOnly) ? file.read(256).trimmed()
                                            : QByteArray{};
    };
    const auto type = read(QStringLiteral("type"));
    if (type.isEmpty())
      available = false;
    if (read(QStringLiteral("scope")) == "Device" ||
        read(QStringLiteral("present")) == "0")
      continue;
    if (type != "Battery") {
      const auto online = read(QStringLiteral("online"));
      if (online == "0" || online == "1")
        externalSources.append(QVariantMap{{"type", QString::fromUtf8(type)},
                                           {"online", online == "1"}});
      continue;
    }

    QVariantMap battery{
        {QStringLiteral("name"), device.fileName()},
        {QStringLiteral("status"),
         QString::fromUtf8(read(QStringLiteral("status")))},
        {QStringLiteral("model"),
         QString::fromUtf8(read(QStringLiteral("model_name")))}};
    const auto number = [&read,
                         &battery](const QString &attribute, const QString &key,
                                   qlonglong maximum =
                                       std::numeric_limits<qlonglong>::max()) {
      bool ok = false;
      const auto value = read(attribute).toLongLong(&ok);
      if (ok && value >= 0 && value <= maximum)
        battery.insert(key, value);
    };
    number(QStringLiteral("capacity"), QStringLiteral("percent"), 100);
    number(QStringLiteral("cycle_count"), QStringLiteral("cycles"));
    number(QStringLiteral("power_now"), QStringLiteral("microwatts"));
    // Many packs report charge (µAh) and current (µA) instead of energy (µWh)
    // and power (µW). Like UPower, use the design voltage for the energy so
    // that the values match the desktop's.
    double designVolts = 0;
    if (read(QStringLiteral("energy_full")).isEmpty()) {
      for (const auto &attribute : {QStringLiteral("voltage_max_design"),
                                    QStringLiteral("voltage_min_design"),
                                    QStringLiteral("voltage_now")}) {
        designVolts = read(attribute).toLongLong() / 1e6;
        if (designVolts > 1)
          break;
      }
      bool currentOk = false;
      const auto current =
          read(QStringLiteral("current_now")).toLongLong(&currentOk);
      const auto volts = read(QStringLiteral("voltage_now")).toLongLong() / 1e6;
      if (currentOk && volts > 1 &&
          !battery.contains(QStringLiteral("microwatts")))
        battery.insert(QStringLiteral("microwatts"),
                       qRound64(qAbs(current) * volts));
    }
    const auto energy = [&](const QString &suffix) -> qlonglong {
      bool ok = false;
      auto value = read(QStringLiteral("energy_") + suffix).toLongLong(&ok);
      if (!ok && designVolts > 1)
        value =
            qRound64(read(QStringLiteral("charge_") + suffix).toLongLong(&ok) *
                     designVolts);
      return ok ? value : -1;
    };
    const auto energyNow = energy(QStringLiteral("now"));
    const auto fullEnergy = energy(QStringLiteral("full"));
    const auto designEnergy = energy(QStringLiteral("full_design"));
    if (fullEnergy > 0)
      battery.insert(QStringLiteral("energyFullWh"), fullEnergy / 1e6);
    if (energyNow >= 0)
      battery.insert(QStringLiteral("energyNowWh"), energyNow / 1e6);
    if (designEnergy > 0)
      battery.insert(QStringLiteral("designMicrowattHours"), designEnergy);
    const auto state = battery.value(QStringLiteral("status")).toString();
    const auto draw = battery.value(QStringLiteral("microwatts")).toLongLong();
    // Both values are measured in micro-units. A positive instantaneous rate
    // gives an estimate only for an explicitly charging or discharging pack.
    if (fullEnergy > 0 && draw > 0 && energyNow >= 0 &&
        energyNow <= fullEnergy) {
      if (state == QStringLiteral("Charging"))
        battery.insert(QStringLiteral("remainingSeconds"),
                       3600.0 * (fullEnergy - energyNow) / draw);
      else if (state == QStringLiteral("Discharging"))
        battery.insert(QStringLiteral("remainingSeconds"),
                       3600.0 * energyNow / draw);
    }
    for (const auto &prefix :
         {QStringLiteral("energy"), QStringLiteral("charge")}) {
      bool fullOk = false;
      bool designOk = false;
      const auto full =
          read(prefix + QStringLiteral("_full")).toLongLong(&fullOk);
      const auto design =
          read(prefix + QStringLiteral("_full_design")).toLongLong(&designOk);
      if (fullOk && designOk && full > 0 && design > 0) {
        battery.insert(QStringLiteral("healthPercent"), 100.0 * full / design);
        break;
      }
    }
    result.append(battery);
  }
  return {{"batteries", result},
          {"batteryInventoryAvailable", available},
          {"externalPowerSources", externalSources}};
}

QString sysfsValue(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly)
             ? QString::fromUtf8(file.read(256).trimmed())
             : QString();
}

QVariantList temperatureSensors() {
  QVariantList result;
  const QDir root(qEnvironmentVariable("RO_CONTROL_HARDWARE_SENSORS_ROOT",
                                       QStringLiteral("/sys/class/hwmon")));
  for (const auto &entry :
       root.entryInfoList(QStringList{QStringLiteral("hwmon*")},
                          QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QDir chip(entry.absoluteFilePath());
    const QString name = sysfsValue(chip.filePath(QStringLiteral("name")));
    for (const auto &input : chip.entryList(
             QStringList{QStringLiteral("temp*_input")}, QDir::Files)) {
      bool ok = false;
      const auto millidegrees =
          sysfsValue(chip.filePath(input)).toLongLong(&ok);
      if (!ok)
        continue;
      const QString channel = input.chopped(6);
      const QString label =
          sysfsValue(chip.filePath(channel + QStringLiteral("_label")));
      result.append(QVariantMap{
          {QStringLiteral("chip"), name.isEmpty() ? entry.fileName() : name},
          {QStringLiteral("label"), label.isEmpty() ? channel : label},
          {QStringLiteral("celsius"), millidegrees / 1000.0}});
    }
  }
  return result;
}

QVariantMap powerSnapshot(const PowerEndpoint &endpoint,
                          const QVariantMap &properties,
                          bool includeTelemetry = true) {
  QVariantList profiles;
  const QVariant raw = properties.value(QStringLiteral("Profiles"));
  if (raw.metaType() == QMetaType::fromType<QDBusArgument>()) {
    const auto entries =
        qdbus_cast<QList<QVariantMap>>(raw.value<QDBusArgument>());
    for (const auto &entry : entries) {
      const auto name = entry.value(QStringLiteral("Profile")).toString();
      if (!name.isEmpty())
        profiles.append(name);
    }
  }
  auto snapshot = includeTelemetry ? batterySnapshot() : QVariantMap{};
  snapshot.insert(QStringLiteral("providerId"),
                  endpoint.owner.isEmpty() ? QString{} : endpoint.service);
  snapshot.insert(
      QStringLiteral("providerAvailable"),
      !properties.value(QStringLiteral("ActiveProfile")).toString().isEmpty());
  snapshot.insert(QStringLiteral("sampledAtUtcMs"),
                  QDateTime::currentMSecsSinceEpoch());
  snapshot.insert(QStringLiteral("profiles"), profiles);
  snapshot.insert(QStringLiteral("activeProfile"),
                  properties.value(QStringLiteral("ActiveProfile")));
  snapshot.insert(QStringLiteral("degraded"),
                  properties.value(QStringLiteral("PerformanceDegraded")));
  if (includeTelemetry)
    snapshot.insert(QStringLiteral("sensors"), temperatureSensors());
  return snapshot;
}

QVariantMap findRow(const QVariantMap &snapshot, const QString &key,
                    const QString &value) {
  for (const auto &item : snapshot.value(QStringLiteral("rows")).toList()) {
    const auto row = item.toMap();
    if (row.value(key).toString() == value)
      return row;
  }
  return {};
}

} // namespace

void DeviceManagement::run(QVariantMap &snapshot,
                           void (DeviceManagement::*changed)(),
                           std::function<QVariantMap()> operation) {
  if (snapshot.value(QStringLiteral("busy")).toBool())
    return;
  snapshot.insert(QStringLiteral("busy"), true);
  snapshot.remove(QStringLiteral("error"));
  snapshot.remove(QStringLiteral("message"));
  emit(this->*changed)();

  auto *watcher = new QFutureWatcher<QVariantMap>(this);
  connect(watcher, &QFutureWatcher<QVariantMap>::finished, this,
          [this, watcher, &snapshot, changed] {
            auto result = watcher->result();
            if (changed == &DeviceManagement::powerChanged)
              result.insert("generation", ++m_powerGeneration);
            snapshot = std::move(result);
            emit(this->*changed)();
            watcher->deleteLater();
          });
  watcher->setFuture(QtConcurrent::run(std::move(operation)));
}

QVariantMap DeviceManagement::readSystemPowerProfile() {
  QVariantMap properties;
  const auto endpoint = powerEndpoint(properties);
  return powerSnapshot(endpoint, properties, false);
}

void DeviceManagement::refreshPower() {
  run(m_power, &DeviceManagement::powerChanged, [] {
    QVariantMap properties;
    const auto endpoint = powerEndpoint(properties);
    return powerSnapshot(endpoint, properties);
  });
}

void DeviceManagement::setPowerProfile(const QString &profile) {
  run(m_power, &DeviceManagement::powerChanged,
      [profile] { return changeSystemPowerProfile(profile, true); });
}

QVariantMap DeviceManagement::changeSystemPowerProfile(const QString &profile,
                                                       bool desktopRequest) {
  QVariantMap properties;
  const auto endpoint = powerEndpoint(properties);
  auto snapshot = powerSnapshot(endpoint, properties, desktopRequest);
  QVariantMap operation{
      {"requestedProfile", profile},       {"authorization", "not_requested"},
      {"providerAccepted", false},         {"readback", "not_attempted"},
      {"persistence", "provider_managed"}, {"result", "unsupported"}};
  if (!snapshot.value("providerAvailable").toBool() ||
      !snapshot.value("profiles").toList().contains(profile) ||
      powerProfileOwner(endpoint) != endpoint.owner) {
    snapshot.insert("operation", operation);
    snapshot.insert("error", tr("The selected power profile is unavailable."));
    return snapshot;
  }
  auto request = QDBusMessage::createMethodCall(endpoint.owner, endpoint.path,
                                                propertiesInterface,
                                                QStringLiteral("Set"));
  request.setInteractiveAuthorizationAllowed(desktopRequest);
  request << endpoint.service << QStringLiteral("ActiveProfile")
          << QVariant::fromValue(QDBusVariant(profile));
  const auto reply = QDBusConnection::systemBus().call(
      request, QDBus::Block, desktopRequest ? 45000 : 4000);
  const bool accepted = reply.type() == QDBusMessage::ReplyMessage;
  const auto error = QDBusError(reply);
  const bool denied =
      error.type() == QDBusError::AccessDenied ||
      error.name() == "org.freedesktop.DBus.Error.AuthFailed" ||
      error.name() ==
          "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired";
  operation.insert("authorization", accepted ? "provider_allowed"
                                    : denied ? "denied"
                                             : "unknown");
  operation.insert("providerAccepted", accepted);
  snapshot =
      powerSnapshot(endpoint, readPowerProfiles(endpoint), desktopRequest);
  const auto observed = snapshot.value("activeProfile").toString();
  operation.insert("readback", observed.isEmpty()    ? "unavailable"
                               : observed == profile ? "matched"
                                                     : "mismatch");
  if (!accepted) {
    operation.insert("result", denied ? "denied" : "provider_error");
    if (!denied && error.type() == QDBusError::NoReply)
      operation.insert("rollback", "unverified");
    snapshot.insert("error", reply.errorMessage());
  } else if (observed != profile) {
    operation.insert("result", "unconfirmed");
    operation.insert("rollback", "unverified");
    snapshot.insert("error",
                    tr("The new power profile could not be confirmed."));
  } else {
    operation.insert("appliedProfile", observed);
    operation.insert("result", "confirmed");
    snapshot.insert("message", tr("Power profile applied."));
  }
  snapshot.insert("operation", operation);
  return snapshot;
}

void DeviceManagement::refreshStorage() {
  run(m_storage, &DeviceManagement::storageChanged, storageSnapshot);
}

void DeviceManagement::refreshNetwork(bool scanWifi) {
  run(m_network, &DeviceManagement::networkChanged,
      [scanWifi] { return networkSnapshot(scanWifi); });
}

void DeviceManagement::storageAction(const QString &id, const QString &action) {
  run(m_storage, &DeviceManagement::storageChanged, [id, action] {
    auto inventory = storageSnapshot();
    const auto target = findRow(inventory, QStringLiteral("id"), id);
    if (target.isEmpty()) {
      inventory.insert(QStringLiteral("error"),
                       tr("The selected device is no longer available."));
      return inventory;
    }
    if (action == QStringLiteral("smart")) {
      inventory.insert("smartTarget", id);
      const QString path =
          target.value(QStringLiteral("smartDevice")).toString();
      if (path.isEmpty()) {
        inventory.insert(QStringLiteral("error"),
                         tr("SMART is unavailable for this device."));
        return inventory;
      }
      auto reply =
          command(QStringLiteral("smartctl"),
                  {QStringLiteral("--json"), QStringLiteral("--all"), path});
      const auto result =
          QJsonDocument::fromJson(reply.stdout.toUtf8()).object();
      const auto health = result.value(QStringLiteral("smart_status"))
                              .toObject()
                              .value(QStringLiteral("passed"));
      if (!health.isBool() || reply.exitCode < 0 || (reply.exitCode & 7) != 0) {
        inventory.insert(
            QStringLiteral("error"),
            tr("SMART data could not be read. %1").arg(providerError(reply)));
        return inventory;
      }
      QString message = health.toBool() ? tr("SMART health check passed.")
                                        : tr("SMART reports a failing drive.");
      const auto temperature = result.value(QStringLiteral("temperature"))
                                   .toObject()
                                   .value(QStringLiteral("current"));
      if (temperature.isDouble())
        message += QLatin1Char(' ') +
                   tr("Temperature %1 °C.").arg(temperature.toInt());
      const auto nvme =
          result.value(QStringLiteral("nvme_smart_health_information_log"))
              .toObject();
      const auto criticalWarning =
          nvme.value(QStringLiteral("critical_warning"));
      const auto wear = nvme.value(QStringLiteral("percentage_used"));
      if (wear.isDouble())
        message += QLatin1Char(' ') +
                   tr("NVMe endurance used: %1%.").arg(wear.toInt());
      const auto mediaErrors = nvme.value(QStringLiteral("media_errors"));
      if (mediaErrors.isDouble())
        message += QLatin1Char(' ') +
                   tr("NVMe media errors: %1.").arg(mediaErrors.toInteger());
      const auto hours = result.value(QStringLiteral("power_on_time"))
                             .toObject()
                             .value(QStringLiteral("hours"));
      if (hours.isDouble())
        message +=
            QLatin1Char(' ') + tr("Power-on hours: %1.").arg(hours.toInteger());
      if ((reply.exitCode & 0xf0) != 0)
        message +=
            QLatin1Char(' ') +
            tr("SMART also reported historical errors or warning thresholds.");
      QVariantMap smart{
          {"deviceId", id},
          {"passed", health.toBool()},
          {"historicalWarnings", (reply.exitCode & 0xf0) != 0},
          {"capturedAtUtcMs", QDateTime::currentMSecsSinceEpoch()}};
      if (temperature.isDouble())
        smart.insert("temperatureC", temperature.toInt());
      if (criticalWarning.isDouble())
        smart.insert("criticalWarning", criticalWarning.toInt());
      if (wear.isDouble())
        smart.insert("enduranceUsedPercent", wear.toInt());
      if (mediaErrors.isDouble())
        smart.insert("mediaErrors", mediaErrors.toInteger());
      if (hours.isDouble())
        smart.insert("powerOnHours", hours.toInteger());
      inventory.insert("smart", smart);
      inventory.insert(health.toBool() ? QStringLiteral("message")
                                       : QStringLiteral("error"),
                       message);
      return inventory;
    }

    if (action == QStringLiteral("power-off")) {
      if (!target.value(QStringLiteral("canPowerOff")).toBool()) {
        inventory.insert(QStringLiteral("error"),
                         tr("Unmount all filesystems and close active mappings "
                            "before removing the drive."));
        return inventory;
      }
      const QString path = target.value(QStringLiteral("path")).toString();
      const auto reply =
          command(QStringLiteral("udisksctl"),
                  {action, QStringLiteral("--block-device"), path}, 45000);
      inventory = storageSnapshot();
      if (!reply.success())
        inventory.insert(QStringLiteral("error"), providerError(reply));
      else if (inventory.contains(QStringLiteral("error")) ||
               !findRow(inventory, QStringLiteral("path"), path).isEmpty())
        inventory.insert(QStringLiteral("error"),
                         tr("Drive removal could not be confirmed."));
      else
        inventory.insert(QStringLiteral("message"),
                         tr("Drive powered off. It is safe to remove."));
      return inventory;
    }

    const bool mount = action == QStringLiteral("mount");
    if ((!mount && action != QStringLiteral("unmount")) ||
        !target.value(QStringLiteral("mountable")).toBool() ||
        target.value(QStringLiteral("mounted")).toBool() == mount) {
      inventory.insert(
          QStringLiteral("error"),
          tr("This action is unavailable for the selected filesystem."));
      return inventory;
    }
    const auto reply =
        command(QStringLiteral("udisksctl"),
                {action, QStringLiteral("--block-device"),
                 target.value(QStringLiteral("path")).toString()},
                45000);
    inventory = storageSnapshot();
    const auto updated = findRow(inventory, QStringLiteral("id"), id);
    if (!reply.success())
      inventory.insert(QStringLiteral("error"), providerError(reply));
    else if (updated.isEmpty() ||
             updated.value(QStringLiteral("mounted")).toBool() != mount)
      inventory.insert(QStringLiteral("error"),
                       tr("The resulting mount state could not be confirmed."));
    else
      inventory.insert(QStringLiteral("message"),
                       mount ? tr("Filesystem mounted.")
                             : tr("Filesystem unmounted."));
    return inventory;
  });
}

void DeviceManagement::connectOpenWifi(const QString &bssid) {
  static const QRegularExpression address(
      QStringLiteral(R"(\A(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}\z)"));
  if (!address.match(bssid).hasMatch())
    return;
  run(m_network, &DeviceManagement::networkChanged, [bssid] {
    auto snapshot = networkSnapshot(true, false);
    const auto accessPoints = snapshot.value(QStringLiteral("wifi")).toList();
    const auto isTarget = [&bssid](const QVariant &item) {
      return item.toMap()
                 .value(QStringLiteral("bssid"))
                 .toString()
                 .compare(bssid, Qt::CaseInsensitive) == 0;
    };
    const auto target =
        std::find_if(accessPoints.cbegin(), accessPoints.cend(), isTarget);
    if (target == accessPoints.cend() ||
        !target->toMap().value(QStringLiteral("open")).toBool()) {
      snapshot.insert(QStringLiteral("error"),
                      tr("The selected open network is no longer available."));
      return snapshot;
    }
    const auto reply =
        command(QStringLiteral("nmcli"),
                {QStringLiteral("--wait"), QStringLiteral("30"),
                 QStringLiteral("device"), QStringLiteral("wifi"),
                 QStringLiteral("connect"), bssid},
                35000);
    snapshot = networkSnapshot(true, false);
    const auto updated = snapshot.value(QStringLiteral("wifi")).toList();
    const bool connected = std::any_of(
        updated.cbegin(), updated.cend(), [&](const QVariant &item) {
          return isTarget(item) &&
                 item.toMap().value(QStringLiteral("active")).toBool();
        });
    if (!reply.success())
      snapshot.insert(QStringLiteral("error"), providerError(reply));
    else if (!connected)
      snapshot.insert(
          QStringLiteral("error"),
          tr("The resulting Wi-Fi connection could not be confirmed."));
    else
      snapshot.insert(QStringLiteral("message"),
                      tr("Wi-Fi network connected."));
    return snapshot;
  });
}

void DeviceManagement::networkAction(const QString &uuid, bool connectProfile) {
  static const QRegularExpression profileId(QStringLiteral(
      R"(\A[0-9a-fA-F]{8}-(?:[0-9a-fA-F]{4}-){3}[0-9a-fA-F]{12}\z)"));
  if (!profileId.match(uuid).hasMatch())
    return;
  run(m_network, &DeviceManagement::networkChanged, [uuid, connectProfile] {
    auto snapshot = networkSnapshot(false);
    const auto profile = findRow(snapshot, QStringLiteral("uuid"), uuid);
    if (profile.isEmpty()) {
      snapshot.insert(
          QStringLiteral("error"),
          tr("The selected connection profile is no longer available."));
      return snapshot;
    }
    const auto reply =
        command(QStringLiteral("nmcli"),
                {QStringLiteral("--wait"), QStringLiteral("30"),
                 QStringLiteral("connection"),
                 connectProfile ? QStringLiteral("up") : QStringLiteral("down"),
                 QStringLiteral("uuid"), uuid},
                35000);
    snapshot = networkSnapshot(false);
    const auto updated = findRow(snapshot, QStringLiteral("uuid"), uuid);
    const QString device = updated.value(QStringLiteral("device")).toString();
    const bool active = !device.isEmpty() && device != QStringLiteral("--");
    if (!reply.success())
      snapshot.insert(QStringLiteral("error"), providerError(reply));
    else if (updated.isEmpty() || active != connectProfile)
      snapshot.insert(
          QStringLiteral("error"),
          tr("The resulting connection state could not be confirmed."));
    else
      snapshot.insert(QStringLiteral("message"),
                      connectProfile ? tr("Profile connected.")
                                     : tr("Profile disconnected."));
    return snapshot;
  });
}
