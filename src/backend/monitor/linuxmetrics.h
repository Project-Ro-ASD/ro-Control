#pragma once

#include <QFile>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <optional>

namespace RoControl::LinuxMetrics {

inline QString path(const char *variable, const char *fallback) {
  return qEnvironmentVariable(variable, QString::fromLatin1(fallback));
}

inline QByteArray read(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll().trimmed()
                                        : QByteArray{};
}

// Lines of an open procfs or sysfs file. Those files do not report their real
// size (0 for procfs, a whole page for sysfs), so a loop on atEnd() either
// never starts or never ends. Always read them to the end instead.
inline QStringList lines(QIODevice &device) {
  return QString::fromUtf8(device.readAll())
      .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

inline std::optional<qint64> number(const QString &path) {
  bool ok = false;
  const auto value = read(path).toLongLong(&ok);
  if (ok && value >= 0)
    return value;
  return std::nullopt;
}

inline QVariantMap readPressure(const QString &pathname) {
  QVariantMap pressure;
  for (const auto &line : read(pathname).split('\n')) {
    const auto fields = line.simplified().split(' ');
    const auto scope = fields.value(0);
    if (scope != "some" && scope != "full")
      continue;
    QVariantMap row;
    for (const auto &field : fields.mid(1)) {
      const auto pair = field.split('=');
      if (pair.size() != 2)
        continue;
      bool ok = false;
      if (pair.at(0) == "total") {
        const auto micros = pair.at(1).toULongLong(&ok);
        if (ok)
          row.insert("totalMicroseconds", micros);
      } else if (pair.at(0) == "avg10" || pair.at(0) == "avg60" ||
                 pair.at(0) == "avg300") {
        const double percent = pair.at(1).toDouble(&ok);
        if (ok && percent >= 0 && percent <= 100)
          row.insert(QString::fromLatin1(pair.at(0)) + "Percent", percent);
      }
    }
    if (!row.isEmpty())
      pressure.insert(QString::fromLatin1(scope), row);
  }
  return pressure;
}

} // namespace RoControl::LinuxMetrics
