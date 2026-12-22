#include "versionparser.h"

#include <QRegularExpression>

namespace NvidiaVersionParser {

namespace {

QRegularExpression packageLineExpression(const QString &packageName) {
  return QRegularExpression(QStringLiteral(R"(^\s*%1(?:\.[^\s]+)?\s+(\S+))")
                                .arg(QRegularExpression::escape(packageName)),
                            QRegularExpression::MultilineOption);
}

} // namespace

QStringList parseAvailablePackageVersions(const QString &dnfOutput,
                                          const QString &packageName) {
  QStringList versions;
  const QRegularExpression re = packageLineExpression(packageName);
  auto it = re.globalMatch(dnfOutput);

  while (it.hasNext()) {
    const QString version = it.next().captured(1).trimmed();
    if (!version.isEmpty() && !versions.contains(version)) {
      versions.append(version);
    }
  }

  return versions;
}

QString normalizedDriverVersion(const QString &version) {
  QString normalized = version.trimmed();
  const int epochSeparator = normalized.indexOf(QLatin1Char(':'));
  if (epochSeparator >= 0) {
    normalized = normalized.mid(epochSeparator + 1);
  }

  static const QRegularExpression versionPattern(
      QStringLiteral(R"(([0-9]+(?:\.[0-9]+)+))"));
  const auto match = versionPattern.match(normalized);
  return match.hasMatch() ? match.captured(1) : QString();
}

QString packageSpecForVersion(const QString &packageName,
                              const QString &version) {
  const QString trimmedVersion = version.trimmed();
  if (trimmedVersion.isEmpty()) {
    return packageName;
  }

  return QStringLiteral("%1-%2").arg(packageName, trimmedVersion);
}

QStringList buildVersionedPackageSpecs(const QStringList &packageNames,
                                       const QString &version) {
  QStringList specs;
  specs.reserve(packageNames.size());

  for (const QString &packageName : packageNames) {
    specs << packageSpecForVersion(packageName, version);
  }

  return specs;
}

} // namespace NvidiaVersionParser
