#include "policystore.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <unistd.h>

namespace RoControl {

namespace {

const QStringList kMigratedGroups = {
    QStringLiteral("FanControl"),
    QStringLiteral("FanControl_cpu"),
    QStringLiteral("FanControl_sys"),
    QStringLiteral("Power"),
    QStringLiteral("HealthGuard"),
};

} // namespace

QString PolicyStore::defaultPolicyFilePath() {
  const QString envPath =
      qEnvironmentVariable("RO_CONTROL_POLICY_FILE").trimmed();
  if (!envPath.isEmpty()) {
    return envPath;
  }

  if (::geteuid() == 0) {
    return QStringLiteral("/var/lib/ro-control/policy.conf");
  }

  const QString configDir =
      QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
  return QDir(configDir).filePath(QStringLiteral("machine-policy.conf"));
}

PolicyStore::PolicyStore(const QString &policyFilePath)
    : m_filePath(policyFilePath.isEmpty() ? defaultPolicyFilePath()
                                          : policyFilePath) {}

QString PolicyStore::filePath() const { return m_filePath; }

bool PolicyStore::exists() const { return QFileInfo::exists(m_filePath); }

int PolicyStore::schemaVersion() const {
  if (!exists()) {
    return 0;
  }
  QSettings settings(m_filePath, QSettings::IniFormat);
  return settings.value(QStringLiteral("Meta/schemaVersion"), 0).toInt();
}

std::unique_ptr<QSettings> PolicyStore::openSettings() const {
  const QFileInfo info(m_filePath);
  QDir().mkpath(info.absolutePath());
  return std::make_unique<QSettings>(m_filePath, QSettings::IniFormat);
}

bool PolicyStore::migrateFromLegacyFile(const QString &legacyIniPath) {
  if (legacyIniPath.isEmpty() || !QFileInfo::exists(legacyIniPath)) {
    return false;
  }

  // Idempotent guard: never overwrite an already initialized machine policy.
  if (schemaVersion() >= kCurrentSchemaVersion) {
    return false;
  }

  QSettings legacy(legacyIniPath, QSettings::IniFormat);
  auto target = openSettings();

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
  target->sync();

  return copiedAny;
}

} // namespace RoControl
