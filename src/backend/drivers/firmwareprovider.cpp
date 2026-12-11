#include "firmwareprovider.h"

#include "system/hardwareprobe.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDateTime>
#include <QElapsedTimer>

namespace RoControl {

namespace {

constexpr int kFwupdBatteryLevelInvalid = 101;
constexpr int kFwupdDbusTimeoutMs = 2000;

QList<QVariantMap> demarshalMapList(const QVariant &value) {
  return qdbus_cast<QList<QVariantMap>>(value);
}

QString decodeUrgency(uint urgencyCode) {
  switch (urgencyCode) {
  case 1:
    return QStringLiteral("low");
  case 2:
    return QStringLiteral("medium");
  case 3:
    return QStringLiteral("high");
  case 4:
    return QStringLiteral("critical");
  default:
    return QStringLiteral("unknown");
  }
}

QString decodeRemoteKind(uint kindCode) {
  switch (kindCode) {
  case 1:
    return QStringLiteral("download");
  case 2:
    return QStringLiteral("local");
  case 3:
    return QStringLiteral("directory");
  default:
    return QStringLiteral("unknown");
  }
}

} // namespace

QJsonObject FirmwareDeviceInfo::toJson() const {
  return QJsonObject{
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("name"), name},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("summary"), summary},
      {QStringLiteral("plugin"), plugin},
      {QStringLiteral("currentVersion"), currentVersion},
      {QStringLiteral("bootloaderVersion"), bootloaderVersion},
      {QStringLiteral("supportedByMetadata"), supportedByMetadata},
      {QStringLiteral("updatable"), updatable},
      {QStringLiteral("locked"), locked},
      {QStringLiteral("internalDevice"), internalDevice},
      {QStringLiteral("onlyVersionUpgrade"), onlyVersionUpgrade},
      {QStringLiteral("signedPayload"), signedPayload},
      {QStringLiteral("updateAvailable"), updateAvailable},
      {QStringLiteral("availableVersion"), availableVersion},
      {QStringLiteral("updateSource"), updateSource},
      {QStringLiteral("updateUrgency"), updateUrgency},
      {QStringLiteral("updateSummary"), updateSummary},
      {QStringLiteral("requiresAcPower"), requiresAcPower},
      {QStringLiteral("acPowerState"), acPowerState},
      {QStringLiteral("batteryThresholdPercent"), batteryThresholdPercent},
      {QStringLiteral("currentBatteryPercent"), currentBatteryPercent},
      {QStringLiteral("batteryRequirementState"), batteryRequirementState},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("shutdownRequired"), shutdownRequired},
      {QStringLiteral("rollbackCapability"), rollbackCapability},
      {QStringLiteral("updateEligibility"), updateEligibility},
      {QStringLiteral("updateState"), updateState},
      {QStringLiteral("updateError"), updateError},
      {QStringLiteral("flags"), QJsonArray::fromStringList(flags)},
      {QStringLiteral("problems"), QJsonArray::fromStringList(problems)},
  };
}

QVariantMap FirmwareDeviceInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject FirmwareRemoteInfo::toJson() const {
  return QJsonObject{
      {QStringLiteral("remoteId"), remoteId},
      {QStringLiteral("title"), title},
      {QStringLiteral("kind"), kind},
      {QStringLiteral("enabled"), enabled},
  };
}

QVariantMap FirmwareRemoteInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject FirmwareProviderSnapshot::toJson() const {
  QJsonArray remoteArr;
  for (const auto &r : remotes) {
    remoteArr.append(r.toJson());
  }
  QJsonArray devArr;
  for (const auto &d : devices) {
    devArr.append(d.toJson());
  }
  return QJsonObject{
      {QStringLiteral("schemaVersion"), schemaVersion},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
      {QStringLiteral("queryDurationMs"), queryDurationMs},
      {QStringLiteral("providerStatus"), providerStatus},
      {QStringLiteral("providerSource"), providerSource},
      {QStringLiteral("daemonVersion"), daemonVersion},
      {QStringLiteral("daemonRunning"), daemonRunning},
      {QStringLiteral("serviceActivatable"), serviceActivatable},
      {QStringLiteral("onlyTrusted"), onlyTrusted},
      {QStringLiteral("tainted"), tainted},
      {QStringLiteral("hostBatteryLevel"), hostBatteryLevel},
      {QStringLiteral("hostBatteryThreshold"), hostBatteryThreshold},
      {QStringLiteral("acOnlineState"), acOnlineState},
      {QStringLiteral("remotes"), remoteArr},
      {QStringLiteral("devices"), devArr},
      {QStringLiteral("supportedDeviceCount"), supportedDeviceCount},
      {QStringLiteral("updatableDeviceCount"), updatableDeviceCount},
      {QStringLiteral("updatesAvailableCount"), updatesAvailableCount},
      {QStringLiteral("eligibleUpdatesCount"), eligibleUpdatesCount},
      {QStringLiteral("blockedUpdatesCount"), blockedUpdatesCount},
      {QStringLiteral("anyRebootRequired"), anyRebootRequired},
      {QStringLiteral("errorMessage"), errorMessage},
      {QStringLiteral("mutationSupported"), false},
  };
}

QVariantMap FirmwareProviderSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

FirmwareProvider::FirmwareProvider(qint64 cacheTtlMs)
    : m_cacheTtlMs(cacheTtlMs < 0 ? 0 : cacheTtlMs) {}

void FirmwareProvider::setProbeHooks(const FirmwareProbeHooks &hooks) {
  QMutexLocker locker(&m_mutex);
  m_hooks = hooks;
  m_hasCache = false;
}

void FirmwareProvider::setCacheTtlMs(qint64 ttlMs) {
  QMutexLocker locker(&m_mutex);
  m_cacheTtlMs = ttlMs < 0 ? 0 : ttlMs;
}

void FirmwareProvider::invalidateCache() {
  QMutexLocker locker(&m_mutex);
  m_hasCache = false;
}

QStringList FirmwareProvider::decodeDeviceFlags(quint64 flags) {
  QStringList out;
  struct BitName {
    quint64 mask;
    const char *name;
  };
  static constexpr BitName kKnownFlags[] = {
      {kFlagInternal, "internal"},
      {kFlagUpdatable, "updatable"},
      {kFlagRequireAc, "require-ac"},
      {kFlagLocked, "locked"},
      {kFlagSupported, "supported"},
      {kFlagNeedsBootloader, "needs-bootloader"},
      {kFlagNeedsReboot, "needs-reboot"},
      {kFlagNeedsShutdown, "needs-shutdown"},
      {kFlagNeedsActivation, "needs-activation"},
      {kFlagCanVerify, "can-verify"},
      {kFlagUpdatableHidden, "updatable-hidden"},
      {kFlagOnlyVersionUpgrade, "only-version-upgrade"},
      {kFlagUnreachable, "unreachable"},
      {kFlagEndOfLife, "end-of-life"},
      {kFlagSignedPayload, "signed-payload"},
      {kFlagUnsignedPayload, "unsigned-payload"},
  };
  for (const auto &entry : kKnownFlags) {
    if ((flags & entry.mask) != 0ULL) {
      out.append(QString::fromLatin1(entry.name));
    }
  }
  return out;
}

QStringList FirmwareProvider::decodeDeviceProblems(quint64 problems) {
  QStringList out;
  struct BitName {
    quint64 mask;
    const char *name;
  };
  static constexpr BitName kKnownProblems[] = {
      {kProblemSystemPowerTooLow, "system-power-too-low"},
      {kProblemUnreachable, "unreachable"},
      {kProblemPowerTooLow, "power-too-low"},
      {kProblemUpdatePending, "update-pending"},
      {kProblemRequireAcPower, "require-ac-power"},
      {kProblemLidIsClosed, "lid-is-closed"},
      {kProblemIsEmulated, "is-emulated"},
      {kProblemMissingLicense, "missing-license"},
      {kProblemSystemInhibit, "system-inhibit"},
      {kProblemUpdateInProgress, "update-in-progress"},
      {kProblemInUse, "in-use"},
      {kProblemDisplayRequired, "display-required"},
      {kProblemLowerPriority, "lower-priority"},
      {kProblemInsecurePlatform, "insecure-platform"},
      {kProblemFirmwareLocked, "firmware-locked"},
  };
  for (const auto &entry : kKnownProblems) {
    if ((problems & entry.mask) != 0ULL) {
      out.append(QString::fromLatin1(entry.name));
    }
  }
  return out;
}

QString FirmwareProvider::decodeUpdateState(uint stateCode) {
  switch (stateCode) {
  case 1:
    return QStringLiteral("pending");
  case 2:
    return QStringLiteral("success");
  case 3:
    return QStringLiteral("failed");
  case 4:
    return QStringLiteral("needs-reboot");
  case 5:
    return QStringLiteral("failed-transient");
  default:
    return QStringLiteral("unknown");
  }
}

FirmwareRawDaemonData FirmwareProvider::querySystemFwupdDbus() {
  FirmwareRawDaemonData raw;
  if (!qEnvironmentVariableIsEmpty("RO_CONTROL_DISABLE_SYSTEM_FWUPD")) {
    raw.status = QStringLiteral("unavailable");
    raw.errorMessage =
        QStringLiteral("System fwupd probing is disabled in this environment.");
    return raw;
  }

  QDBusConnection bus = QDBusConnection::systemBus();
  if (!bus.isConnected()) {
    raw.status = QStringLiteral("bus_unavailable");
    raw.errorMessage =
        QStringLiteral("System D-Bus connection is unavailable.");
    return raw;
  }

  const QString service = QStringLiteral("org.freedesktop.fwupd");
  const QString path = QStringLiteral("/");
  const QString iface = QStringLiteral("org.freedesktop.fwupd");

  if (auto *busIface = bus.interface()) {
    raw.daemonRunning = busIface->isServiceRegistered(service);
    const auto activatable = busIface->activatableServiceNames();
    if (activatable.isValid()) {
      raw.serviceActivatable = activatable.value().contains(service);
    }
  }

  if (!raw.daemonRunning && !raw.serviceActivatable) {
    raw.status = QStringLiteral("not_installed");
    raw.errorMessage = QStringLiteral(
        "org.freedesktop.fwupd is neither running nor registered on D-Bus.");
    return raw;
  }

  // Read daemon properties via org.freedesktop.DBus.Properties.GetAll.
  QDBusMessage propCall = QDBusMessage::createMethodCall(
      service, path, QStringLiteral("org.freedesktop.DBus.Properties"),
      QStringLiteral("GetAll"));
  propCall << iface;
  const QDBusMessage propReply =
      bus.call(propCall, QDBus::Block, kFwupdDbusTimeoutMs);
  if (propReply.type() == QDBusMessage::ErrorMessage) {
    const QDBusError err(propReply);
    if (err.type() == QDBusError::AccessDenied ||
        err.name().contains(QStringLiteral("AccessDenied"),
                            Qt::CaseInsensitive) ||
        err.message().contains(QStringLiteral("Authorization"),
                               Qt::CaseInsensitive)) {
      raw.status = QStringLiteral("access_denied");
    } else if (err.type() == QDBusError::ServiceUnknown) {
      raw.status = QStringLiteral("not_installed");
    } else {
      raw.status = QStringLiteral("unavailable");
    }
    raw.errorMessage = err.message().trimmed();
    return raw;
  }

  raw.daemonRunning = true;
  if (!propReply.arguments().isEmpty()) {
    const QVariantMap props =
        qdbus_cast<QVariantMap>(propReply.arguments().first());
    raw.pendingReboot = props.value(QStringLiteral("PendingReboot")).toBool();
    raw.daemonVersion = props.value(QStringLiteral("DaemonVersion")).toString();
    raw.onlyTrusted = props.value(QStringLiteral("OnlyTrusted")).toBool();
    raw.tainted = props.value(QStringLiteral("Tainted")).toBool();
    if (props.contains(QStringLiteral("BatteryLevel"))) {
      raw.batteryLevel = props.value(QStringLiteral("BatteryLevel")).toInt();
    }
    if (props.contains(QStringLiteral("BatteryThreshold"))) {
      raw.batteryThreshold =
          props.value(QStringLiteral("BatteryThreshold")).toInt();
    }
  }

  // Query configured remotes (LVFS, vendor, local).
  QDBusMessage remotesCall = QDBusMessage::createMethodCall(
      service, path, iface, QStringLiteral("GetRemotes"));
  const QDBusMessage remotesReply =
      bus.call(remotesCall, QDBus::Block, kFwupdDbusTimeoutMs);
  if (remotesReply.type() == QDBusMessage::ReplyMessage &&
      !remotesReply.arguments().isEmpty()) {
    raw.remotes = demarshalMapList(remotesReply.arguments().first());
  }

  // Query firmware-capable devices.
  QDBusMessage devCall = QDBusMessage::createMethodCall(
      service, path, iface, QStringLiteral("GetDevices"));
  const QDBusMessage devReply =
      bus.call(devCall, QDBus::Block, kFwupdDbusTimeoutMs);
  if (devReply.type() == QDBusMessage::ErrorMessage) {
    const QDBusError err(devReply);
    raw.status = (err.type() == QDBusError::AccessDenied)
                     ? QStringLiteral("access_denied")
                     : QStringLiteral("error");
    raw.errorMessage = err.message().trimmed();
    return raw;
  }

  if (!devReply.arguments().isEmpty()) {
    raw.devices = demarshalMapList(devReply.arguments().first());
  }

  QElapsedTimer releaseBudget;
  releaseBudget.start();
  // Bound per-device discovery even when many devices fail to respond.
  for (const auto &dev : raw.devices) {
    const QString devId = dev.value(QStringLiteral("DeviceId")).toString();
    const quint64 flags = dev.value(QStringLiteral("Flags")).toULongLong();
    if (devId.isEmpty() ||
        (flags & (kFlagUpdatable | kFlagUpdatableHidden)) == 0ULL) {
      continue;
    }

    if (releaseBudget.elapsed() >= kFwupdDbusTimeoutMs) {
      break;
    }
    QDBusMessage upCall = QDBusMessage::createMethodCall(
        service, path, iface, QStringLiteral("GetUpgrades"));
    upCall << devId;
    const QDBusMessage upReply =
        bus.call(upCall, QDBus::Block,
                 qMax(1, kFwupdDbusTimeoutMs - int(releaseBudget.elapsed())));
    if (upReply.type() == QDBusMessage::ReplyMessage &&
        !upReply.arguments().isEmpty()) {
      raw.upgradesByDeviceId.insert(
          devId, demarshalMapList(upReply.arguments().first()));
    }

    if (upReply.errorName() ==
        QStringLiteral("org.freedesktop.fwupd.NothingToDo")) {
      raw.upgradesByDeviceId.insert(devId, {});
    }
  }

  raw.status = QStringLiteral("ready");
  return raw;
}

FirmwareProviderSnapshot FirmwareProvider::buildSnapshot(
    const FirmwareRawDaemonData &raw, const QVariantMap &powerSupply,
    qint64 capturedAtUtcMs, qint64 queryDurationMs) {
  FirmwareProviderSnapshot snap;
  snap.capturedAtUtcMs = capturedAtUtcMs;
  snap.queryDurationMs = queryDurationMs;
  snap.providerStatus = raw.status;
  snap.daemonVersion = raw.daemonVersion;
  snap.daemonRunning = raw.daemonRunning;
  snap.serviceActivatable = raw.serviceActivatable;
  snap.onlyTrusted = raw.onlyTrusted;
  snap.tainted = raw.tainted;
  snap.errorMessage = raw.errorMessage;
  snap.anyRebootRequired = raw.pendingReboot;

  const int fwupdBattery =
      (raw.batteryLevel >= 0 && raw.batteryLevel < kFwupdBatteryLevelInvalid)
          ? raw.batteryLevel
          : -1;
  const int fwupdThreshold = (raw.batteryThreshold > 0 &&
                              raw.batteryThreshold < kFwupdBatteryLevelInvalid)
                                 ? raw.batteryThreshold
                                 : 0;

  int powerSupplyBattery = -1;
  for (const auto &value :
       powerSupply.value(QStringLiteral("batteries")).toList()) {
    const auto battery = value.toMap();
    if (battery.contains(QStringLiteral("chargePercent"))) {
      const int percent =
          qRound(battery.value(QStringLiteral("chargePercent")).toDouble());
      powerSupplyBattery =
          powerSupplyBattery < 0 ? percent : qMin(powerSupplyBattery, percent);
    }
  }
  if (powerSupply.contains(QStringLiteral("acOnline"))) {
    snap.acOnlineState = powerSupply.value(QStringLiteral("acOnline")).toBool()
                             ? QStringLiteral("online")
                             : QStringLiteral("offline");
  }

  snap.hostBatteryLevel = fwupdBattery >= 0 ? fwupdBattery : powerSupplyBattery;
  snap.hostBatteryThreshold = fwupdThreshold;

  for (const auto &rem : raw.remotes) {
    FirmwareRemoteInfo info;
    info.remoteId = rem.value(QStringLiteral("RemoteId")).toString();
    if (info.remoteId.isEmpty()) {
      info.remoteId = rem.value(QStringLiteral("Id")).toString();
    }
    info.title = rem.value(QStringLiteral("Title")).toString();
    const QVariant kindVal = rem.value(QStringLiteral("Kind"));
    info.kind = (kindVal.typeId() == QMetaType::QString)
                    ? kindVal.toString()
                    : decodeRemoteKind(kindVal.toUInt());
    info.enabled = rem.value(QStringLiteral("Enabled")).toBool();
    if (!info.remoteId.isEmpty()) {
      snap.remotes.append(info);
    }
  }

  if (raw.status != QStringLiteral("ready")) {
    return snap;
  }

  for (const auto &dev : raw.devices) {
    FirmwareDeviceInfo item;
    item.deviceId = dev.value(QStringLiteral("DeviceId")).toString();
    item.name = dev.value(QStringLiteral("Name")).toString();
    item.vendor = dev.value(QStringLiteral("Vendor")).toString();
    item.summary = dev.value(QStringLiteral("Summary")).toString();
    item.plugin = dev.value(QStringLiteral("Plugin")).toString();
    item.currentVersion = dev.value(QStringLiteral("Version")).toString();
    item.bootloaderVersion =
        dev.value(QStringLiteral("VersionBootloader")).toString();
    item.updateError = dev.value(QStringLiteral("UpdateError")).toString();

    const QVariant stateVal = dev.value(QStringLiteral("UpdateState"));
    item.updateState = (stateVal.typeId() == QMetaType::QString)
                           ? stateVal.toString()
                           : decodeUpdateState(stateVal.toUInt());

    quint64 flagBits = 0ULL;
    const QVariant rawFlags = dev.value(QStringLiteral("Flags"));
    if (rawFlags.typeId() == QMetaType::QStringList ||
        rawFlags.typeId() == QMetaType::QVariantList) {
      for (const QVariant &f : rawFlags.toList()) {
        item.flags.append(f.toString());
      }
    } else {
      flagBits = rawFlags.toULongLong();
      item.flags = decodeDeviceFlags(flagBits);
    }

    quint64 problemBits = 0ULL;
    const QVariant rawProblems = dev.value(QStringLiteral("Problems"));
    if (rawProblems.typeId() == QMetaType::QStringList ||
        rawProblems.typeId() == QMetaType::QVariantList) {
      for (const QVariant &p : rawProblems.toList()) {
        item.problems.append(p.toString());
      }
    } else {
      problemBits = rawProblems.toULongLong();
      item.problems = decodeDeviceProblems(problemBits);
    }

    auto hasFlag = [&](quint64 mask, const QString &name) {
      return (flagBits & mask) != 0ULL || item.flags.contains(name);
    };
    auto hasProblem = [&](quint64 mask, const QString &name) {
      return (problemBits & mask) != 0ULL || item.problems.contains(name);
    };

    item.internalDevice = hasFlag(kFlagInternal, QStringLiteral("internal"));
    item.updatable =
        hasFlag(kFlagUpdatable, QStringLiteral("updatable")) ||
        hasFlag(kFlagUpdatableHidden, QStringLiteral("updatable-hidden"));
    item.locked =
        hasFlag(kFlagLocked, QStringLiteral("locked")) ||
        hasProblem(kProblemFirmwareLocked, QStringLiteral("firmware-locked"));
    item.supportedByMetadata =
        hasFlag(kFlagSupported, QStringLiteral("supported"));
    item.requiresAcPower =
        hasFlag(kFlagRequireAc, QStringLiteral("require-ac")) ||
        hasProblem(kProblemRequireAcPower, QStringLiteral("require-ac-power"));
    item.rebootRequired =
        hasFlag(kFlagNeedsReboot, QStringLiteral("needs-reboot")) ||
        item.updateState == QStringLiteral("needs-reboot");
    item.shutdownRequired =
        hasFlag(kFlagNeedsShutdown, QStringLiteral("needs-shutdown"));
    item.onlyVersionUpgrade = hasFlag(kFlagOnlyVersionUpgrade,
                                      QStringLiteral("only-version-upgrade"));
    item.signedPayload =
        hasFlag(kFlagSignedPayload, QStringLiteral("signed-payload"));

    if (item.supportedByMetadata) {
      ++snap.supportedDeviceCount;
    }
    if (item.updatable) {
      ++snap.updatableDeviceCount;
    }
    if (item.updateState == QStringLiteral("needs-reboot")) {
      snap.anyRebootRequired = true;
    }

    // Evaluate AC power requirement state.
    if (!item.requiresAcPower) {
      item.acPowerState = QStringLiteral("not_required");
    } else if (hasProblem(kProblemRequireAcPower,
                          QStringLiteral("require-ac-power")) ||
               snap.acOnlineState == QStringLiteral("offline")) {
      item.acPowerState = QStringLiteral("unsatisfied");
    } else if (snap.acOnlineState == QStringLiteral("online")) {
      item.acPowerState = QStringLiteral("satisfied");
    } else {
      item.acPowerState = QStringLiteral("unknown");
    }

    // Evaluate battery threshold requirement state.
    item.batteryThresholdPercent = snap.hostBatteryThreshold;
    item.currentBatteryPercent = snap.hostBatteryLevel;
    if (hasProblem(kProblemSystemPowerTooLow,
                   QStringLiteral("system-power-too-low")) ||
        hasProblem(kProblemPowerTooLow, QStringLiteral("power-too-low"))) {
      item.batteryRequirementState = QStringLiteral("unsatisfied");
    } else if (raw.batteryThreshold == 0) {
      item.batteryRequirementState = QStringLiteral("not_required");
    } else if (snap.hostBatteryThreshold <= 0) {
      item.batteryRequirementState = QStringLiteral("unknown");
    } else if (snap.hostBatteryLevel >= 0) {
      item.batteryRequirementState =
          (snap.hostBatteryLevel >= snap.hostBatteryThreshold)
              ? QStringLiteral("satisfied")
              : QStringLiteral("unsatisfied");
    } else {
      item.batteryRequirementState = QStringLiteral("unknown");
    }

    // Evaluate upgrade candidates.
    const auto upgrades = raw.upgradesByDeviceId.value(item.deviceId);
    if (!upgrades.isEmpty()) {
      const auto &top = upgrades.first();
      item.updateAvailable = true;
      item.availableVersion = top.value(QStringLiteral("Version")).toString();
      item.updateSource = top.value(QStringLiteral("RemoteId")).toString();
      item.updateSummary = top.value(QStringLiteral("Summary")).toString();
      const QVariant urgVal = top.value(QStringLiteral("Urgency"));
      item.updateUrgency = (urgVal.typeId() == QMetaType::QString)
                               ? urgVal.toString()
                               : decodeUrgency(urgVal.toUInt());
      ++snap.updatesAvailableCount;
    }

    // Evaluate rollback capability honestly (never assume rollback is always
    // possible).
    if (item.onlyVersionUpgrade) {
      item.rollbackCapability = QStringLiteral("prohibited_upgrade_only");
    } else if (!raw.downgradesByDeviceId.value(item.deviceId).isEmpty() &&
               item.updatable && !item.locked) {
      item.rollbackCapability = QStringLiteral("downgrade_releases_listed");
    } else {
      item.rollbackCapability = QStringLiteral("unverified");
    }

    // Evaluate update eligibility.
    if (!item.updatable) {
      item.updateEligibility = item.locked
                                   ? QStringLiteral("blocked_device_locked")
                                   : QStringLiteral("read_only_device");
    } else if (item.locked) {
      item.updateEligibility = QStringLiteral("blocked_device_locked");
      if (item.updateAvailable) {
        ++snap.blockedUpdatesCount;
      }
    } else if (item.acPowerState == QStringLiteral("unsatisfied")) {
      item.updateEligibility = QStringLiteral("blocked_ac_power");
      if (item.updateAvailable) {
        ++snap.blockedUpdatesCount;
      }
    } else if (item.batteryRequirementState == QStringLiteral("unsatisfied")) {
      item.updateEligibility = QStringLiteral("blocked_battery_threshold");
      if (item.updateAvailable) {
        ++snap.blockedUpdatesCount;
      }
    } else if (problemBits != 0 || !item.problems.isEmpty() ||
               hasFlag(kFlagUpdatableHidden,
                       QStringLiteral("updatable-hidden")) ||
               hasFlag(kFlagUnreachable, QStringLiteral("unreachable"))) {
      item.updateEligibility = QStringLiteral("blocked_device_problem");
      if (item.updateAvailable) {
        ++snap.blockedUpdatesCount;
      }
    } else if (!item.updateAvailable) {
      item.updateEligibility = raw.upgradesByDeviceId.contains(item.deviceId)
                                   ? QStringLiteral("no_update_available")
                                   : QStringLiteral("unverified");
    } else if (item.acPowerState == QStringLiteral("unknown") ||
               item.batteryRequirementState == QStringLiteral("unknown")) {
      item.updateEligibility = QStringLiteral("unverified");
    } else {
      item.updateEligibility = QStringLiteral("eligible");
      ++snap.eligibleUpdatesCount;
    }

    snap.devices.append(item);
  }

  return snap;
}

FirmwareProviderSnapshot
FirmwareProvider::querySnapshot(bool forceRefresh) const {
  FirmwareProbeHooks hooks;
  {
    QMutexLocker locker(&m_mutex);
    const qint64 nowMs = m_hooks.nowUtcMs ? m_hooks.nowUtcMs()
                                          : QDateTime::currentMSecsSinceEpoch();
    if (!forceRefresh && m_hasCache && m_cacheTtlMs > 0 &&
        nowMs >= m_cached.capturedAtUtcMs &&
        (nowMs - m_cached.capturedAtUtcMs) < m_cacheTtlMs) {
      return m_cached;
    }
    hooks = m_hooks;
  }

  QElapsedTimer timer;
  timer.start();
  const FirmwareRawDaemonData raw =
      hooks.queryDaemon ? hooks.queryDaemon() : querySystemFwupdDbus();
  const QVariantMap powerSupply = hooks.queryPowerSupply
                                      ? hooks.queryPowerSupply()
                                      : HardwareProbe::readBatteryMetrics();
  const qint64 elapsedMs = timer.elapsed();
  const qint64 capturedMs =
      hooks.nowUtcMs ? hooks.nowUtcMs() : QDateTime::currentMSecsSinceEpoch();

  const FirmwareProviderSnapshot snap =
      buildSnapshot(raw, powerSupply, capturedMs, elapsedMs);

  {
    QMutexLocker locker(&m_mutex);
    m_cached = snap;
    m_hasCache = true;
  }
  return snap;
}

} // namespace RoControl
