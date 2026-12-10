#pragma once

#include <QMap>
#include <QSettings>
#include <QString>
#include <QVariantMap>
#include <memory>

namespace RoControl {

// Manages machine-wide persistent hardware policy storage and idempotent
// one-time migration from legacy per-user QSettings files.
class PolicyStore {
public:
  static constexpr int kCurrentSchemaVersion = 1;

  // Resolves the machine policy INI path.
  // Uses RO_CONTROL_POLICY_FILE when set, otherwise
  // /var/lib/ro-control/policy.conf when running as root (or writable),
  // otherwise falls back to app config.
  static QString defaultPolicyFilePath();

  // Synchronizes QSettings and verifies no AccessError/FormatError occurred.
  static bool syncAndVerify(QSettings &settings, QString *errorOut = nullptr);

  // Atomically writes one or more INI groups to the resolved policy store
  // (or default QSettings when policyFilePath is empty) and verifies sync.
  static bool writeGroupsAtomically(const QString &policyFilePath,
                                    const QMap<QString, QVariantMap> &groups,
                                    QString *errorOut = nullptr);

  explicit PolicyStore(const QString &policyFilePath = QString());

  QString filePath() const;
  bool exists() const;
  int schemaVersion() const;

  std::unique_ptr<QSettings> openSettings() const;

  // Idempotently migrates legacy FanControl, Power, and HealthGuard sections
  // from a legacy user QSettings INI file into the machine policy file.
  // If the machine policy already has schemaVersion >= 1, migration is a no-op
  // and returns false without modifying existing settings.
  bool migrateFromLegacyFile(const QString &legacyIniPath);

private:
  QString m_filePath;
};

} // namespace RoControl
