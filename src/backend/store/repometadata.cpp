#include "repometadata.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMap>
#include <QMutex>
#include <QRegularExpression>
#include <QUrl>
#include <QVariantMap>

namespace RoControl {
namespace {
const QStringList baseIds{
    QStringLiteral("ro-asd-dev"), QStringLiteral("ro-asd-beta"),
    QStringLiteral("ro-asd-beta-legacy"), QStringLiteral("ro-asd-stable")};
const QStringList optionalIds{QStringLiteral("ro-asd-test"),
                              QStringLiteral("ro-asd-kernel-experimental")};
const QStringList ids{QStringLiteral("ro-asd-dev"),
                      QStringLiteral("ro-asd-beta"),
                      QStringLiteral("ro-asd-beta-legacy"),
                      QStringLiteral("ro-asd-stable"),
                      QStringLiteral("ro-asd-test"),
                      QStringLiteral("ro-asd-kernel-experimental")};

QString classifyOrigin(const QVariantMap &values) {
  static const QRegularExpression whitespace(QStringLiteral("\\s+"));
  QString origin;
  for (const auto &key :
       {QStringLiteral("metalink"), QStringLiteral("mirrorlist"),
        QStringLiteral("baseurl")}) {
    const auto entries =
        values.value(key).toString().split(whitespace, Qt::SkipEmptyParts);
    for (const QString &entry : entries) {
      const QUrl endpoint(entry, QUrl::StrictMode);
      const QString host = endpoint.host();
      QString candidate;
      if (endpoint.isValid() && endpoint.userInfo().isEmpty()) {
        if (host == QStringLiteral("repo.ro-asd.org")) {
          candidate = QStringLiteral("legacy_repo_ro_asd_org");
        } else if (endpoint.scheme() == QStringLiteral("https") &&
                   endpoint.port(443) == 443 &&
                   (host == QStringLiteral("packages.ro-asd.org") ||
                    host == QStringLiteral("test-packages.ro-asd.org"))) {
          candidate = host;
        }
      }
      if (candidate.isEmpty() || (!origin.isEmpty() && origin != candidate))
        return QStringLiteral("custom_or_unknown");
      origin = candidate;
    }
  }
  return origin.isEmpty() ? QStringLiteral("unknown") : origin;
}

QString setting(const QString &value) {
  if (value == QStringLiteral("1") || value == QStringLiteral("yes") ||
      value == QStringLiteral("true"))
    return QStringLiteral("enabled");
  if (value == QStringLiteral("0") || value == QStringLiteral("no") ||
      value == QStringLiteral("false"))
    return QStringLiteral("disabled");
  return QStringLiteral("unknown");
}
} // namespace

QVariantList readRoRepoConfiguration(const QString &directory) {
  const QDir dir(directory);
  QMap<QString, int> sections;
  QMap<QString, QVariantMap> options;
  for (const auto &name :
       dir.entryList({QStringLiteral("*.repo")}, QDir::Files)) {
    QFile file(dir.filePath(name));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
      continue;
    QString id;
    while (!file.atEnd()) {
      const QString line = QString::fromUtf8(file.readLine()).trimmed();
      if (line.startsWith(QLatin1Char('[')) &&
          line.endsWith(QLatin1Char(']'))) {
        id = line.mid(1, line.size() - 2);
        if (ids.contains(id))
          ++sections[id];
        continue;
      }
      if (!ids.contains(id) || line.startsWith(QLatin1Char('#')) ||
          line.startsWith(QLatin1Char(';')))
        continue;
      const auto separator = line.indexOf(QLatin1Char('='));
      if (separator > 0) {
        const auto key = line.left(separator).trimmed();
        auto &values = options[id];
        values.insert(key, values.contains(key)
                               ? QString()
                               : line.mid(separator + 1).trimmed());
      }
    }
  }
  QVariantList repositories;
  QStringList outputIds = baseIds;
  for (const auto &optId : optionalIds) {
    if (sections.value(optId) > 0) {
      outputIds.append(optId);
    }
  }
  for (const auto &id : outputIds) {
    const auto values =
        sections.value(id) == 1 ? options.value(id) : QVariantMap{};
    repositories.append(QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("configurationStatus"),
         sections.value(id) == 0   ? QStringLiteral("not_found")
         : sections.value(id) == 1 ? QStringLiteral("configured")
                                   : QStringLiteral("ambiguous")},
        {QStringLiteral("enabled"),
         setting(values.value(QStringLiteral("enabled")).toString())},
        {QStringLiteral("packageGpgCheck"),
         setting(values.value(QStringLiteral("gpgcheck")).toString())},
        {QStringLiteral("repositoryGpgCheck"),
         setting(values.value(QStringLiteral("repo_gpgcheck")).toString())},
        {QStringLiteral("tlsVerification"),
         setting(values.value(QStringLiteral("sslverify")).toString())},
        {QStringLiteral("metadataExpire"),
         values.value(QStringLiteral("metadata_expire")).toString()},
        {QStringLiteral("canonicalOrigin"), classifyOrigin(values)},
        {QStringLiteral("metadataFreshness"), QStringLiteral("unknown")},
        {QStringLiteral("verificationSource"),
         QStringLiteral("local_repo_configuration")},
    });
  }
  return repositories;
}

QVariantList cachedRoRepoConfiguration() {
  static QMutex mutex;
  static QElapsedTimer age;
  static QVariantList snapshot;
  const QMutexLocker lock(&mutex);
  if (!age.isValid() || age.hasExpired(60'000)) {
    snapshot = readRoRepoConfiguration(QStringLiteral("/etc/yum.repos.d"));
    age.start();
  }
  return snapshot;
}

} // namespace RoControl
