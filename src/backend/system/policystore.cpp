#include "policystore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace RoControl {

namespace {

const QStringList kMigratedGroups = {
    QStringLiteral("FanControl"),     QStringLiteral("FanControl_cpu"),
    QStringLiteral("FanControl_sys"), QStringLiteral("Power"),
    QStringLiteral("HealthGuard"),
};
constexpr auto kMaxPolicySize = 1024 * 1024;

} // namespace

QString PolicyStore::defaultPolicyFilePath() {
  const QString machinePath = machinePolicyFilePath();
  if (!machinePath.isEmpty()) {
    return machinePath;
  }

  const QString configDir =
      QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  return QDir(configDir).filePath(QStringLiteral("machine-policy.conf"));
}

QString PolicyStore::machinePolicyFilePath() {
  const QString envPath =
      qEnvironmentVariable("RO_CONTROL_POLICY_FILE").trimmed();
  if (!envPath.isEmpty()) {
    return envPath;
  }

  if (::geteuid() == 0) {
    return QStringLiteral("/var/lib/ro-control/policy.conf");
  }

  return {};
}

bool PolicyStore::isUnsafePolicyTarget(const QString &policyFilePath,
                                       QString *errorOut) {
  if (policyFilePath.isEmpty()) {
    return false;
  }

  struct stat st{};
  const QByteArray encoded = QFile::encodeName(policyFilePath);
  if (::lstat(encoded.constData(), &st) == 0) {
    if (S_ISLNK(st.st_mode)) {
      if (errorOut) {
        *errorOut =
            QStringLiteral("Policy storage refused symlink target ('%1').")
                .arg(policyFilePath);
      }
      return true;
    }
    if (!S_ISREG(st.st_mode) || st.st_size > kMaxPolicySize) {
      if (errorOut) {
        *errorOut =
            QStringLiteral("Policy storage access error (cannot write '%1').")
                .arg(policyFilePath);
      }
      return true;
    }
  } else if (errno != ENOENT) {
    if (errorOut) {
      *errorOut = QStringLiteral("Cannot inspect policy file ('%1').")
                      .arg(policyFilePath);
    }
    return true;
  }

  const QFileInfo parentInfo(QFileInfo(policyFilePath).absolutePath());
  if (parentInfo.isSymLink()) {
    if (errorOut) {
      *errorOut = QStringLiteral(
                      "Policy storage refused symlink parent directory ('%1').")
                      .arg(parentInfo.filePath());
    }
    return true;
  }

  return false;
}

bool PolicyStore::syncAndVerify(QSettings &settings, QString *errorOut) {
  settings.sync();
  const auto st = settings.status();
  if (st == QSettings::NoError) {
    return true;
  }
  if (errorOut) {
    *errorOut =
        st == QSettings::AccessError
            ? QStringLiteral("Policy storage access error (cannot write '%1').")
                  .arg(settings.fileName())
            : QStringLiteral("Policy storage format error ('%1').")
                  .arg(settings.fileName());
  }
  return false;
}

bool PolicyStore::writeGroupsAtomically(
    const QString &policyFilePath, const QMap<QString, QVariantMap> &groups,
    QString *errorOut) {
  const QString resolvedPath =
      policyFilePath.isEmpty() ? machinePolicyFilePath() : policyFilePath;
  std::unique_ptr<QSettings> settingsPtr;
  if (!resolvedPath.isEmpty()) {
    if (isUnsafePolicyTarget(resolvedPath, errorOut)) {
      return false;
    }
    const QFileInfo info(resolvedPath);
    if (!QDir().mkpath(info.absolutePath())) {
      if (errorOut) {
        *errorOut = QStringLiteral("Cannot create policy directory '%1'.")
                        .arg(info.absolutePath());
      }
      return false;
    }
    if (isUnsafePolicyTarget(resolvedPath, errorOut)) {
      return false;
    }
    settingsPtr =
        std::make_unique<QSettings>(resolvedPath, QSettings::IniFormat);
  } else {
    settingsPtr = std::make_unique<QSettings>();
  }

  QSettings &settings = *settingsPtr;
  for (auto groupIt = groups.cbegin(); groupIt != groups.cend(); ++groupIt) {
    settings.beginGroup(groupIt.key());
    const QVariantMap &entries = groupIt.value();
    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
      settings.setValue(it.key(), it.value());
    }
    settings.endGroup();
  }
  if (!syncAndVerify(settings, errorOut)) {
    return false;
  }
  if (::geteuid() == 0 && !resolvedPath.isEmpty()) {
    QFile::setPermissions(resolvedPath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  }
  return true;
}

PolicyStore::PolicyStore(const QString &policyFilePath)
    : m_filePath(policyFilePath.isEmpty() ? defaultPolicyFilePath()
                                          : policyFilePath) {}

QString PolicyStore::filePath() const { return m_filePath; }

bool PolicyStore::exists() const { return QFileInfo::exists(m_filePath); }

int PolicyStore::schemaVersion() const {
  if (!exists() || isUnsafePolicyTarget(m_filePath)) {
    return 0;
  }
  QSettings settings(m_filePath, QSettings::IniFormat);
  return settings.value(QStringLiteral("Meta/schemaVersion"), 0).toInt();
}

std::unique_ptr<QSettings> PolicyStore::openSettings() const {
  if (isUnsafePolicyTarget(m_filePath)) {
    return nullptr;
  }
  const QFileInfo info(m_filePath);
  if (!QDir().mkpath(info.absolutePath()) || isUnsafePolicyTarget(m_filePath)) {
    return nullptr;
  }
  return std::make_unique<QSettings>(m_filePath, QSettings::IniFormat);
}

bool PolicyStore::migrateFromLegacyFile(const QString &legacyIniPath) {
  if (legacyIniPath.isEmpty() || !QFileInfo::exists(legacyIniPath) ||
      isUnsafePolicyTarget(legacyIniPath) || isUnsafePolicyTarget(m_filePath)) {
    return false;
  }

  // Idempotent guard: never overwrite an already initialized machine policy.
  if (schemaVersion() >= kCurrentSchemaVersion) {
    return false;
  }

  QSettings legacy(legacyIniPath, QSettings::IniFormat);
  auto target = openSettings();
  if (!target) {
    return false;
  }

  bool copiedAny = false;
  for (const QString &group : kMigratedGroups) {
    legacy.beginGroup(group);
    const QStringList keys = legacy.childKeys();
    if (!keys.isEmpty()) {
      target->beginGroup(group);
      for (const QString &key : keys) {
        target->setValue(key, legacy.value(key));
        copiedAny = true;
      }
      target->endGroup();
    }
    legacy.endGroup();
  }

  target->beginGroup(QStringLiteral("Meta"));
  target->setValue(QStringLiteral("schemaVersion"), kCurrentSchemaVersion);
  target->setValue(QStringLiteral("migratedFrom"), legacyIniPath);
  target->setValue(QStringLiteral("migratedAt"),
                   QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
  target->endGroup();
  if (!syncAndVerify(*target)) {
    return false;
  }
  if (::geteuid() == 0 && !m_filePath.isEmpty()) {
    QFile::setPermissions(m_filePath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
  }

  return copiedAny;
}

} // namespace RoControl
