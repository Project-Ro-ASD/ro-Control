#pragma once

#include <QFile>
#include <QString>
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

inline std::optional<qint64> number(const QString &path) {
  bool ok = false;
  const auto value = read(path).toLongLong(&ok);
  if (ok && value >= 0)
    return value;
  return std::nullopt;
}

} // namespace RoControl::LinuxMetrics
