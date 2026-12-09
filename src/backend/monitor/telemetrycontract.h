#pragma once

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtGlobal>

namespace RoControl {

// Versioned telemetry data contracts prepared for future ecosystem consumers
// (e.g. Sentinel / RO-ASD) without introducing new D-Bus methods or runtime
// dependencies.
constexpr int kTelemetrySchemaVersion = 1;

enum class TelemetryScope {
  General,   // Machine-wide hardware & utilization telemetry (non-sensitive)
  Sensitive, // Process lists, command lines, user session details
};

inline QString telemetryScopeToString(TelemetryScope scope) {
  return scope == TelemetryScope::Sensitive ? QStringLiteral("sensitive")
                                            : QStringLiteral("general");
}

struct TelemetrySampleMeta {
  int schemaVersion = kTelemetrySchemaVersion;
  TelemetryScope scope = TelemetryScope::General;
  qint64 capturedAtUtcMs = 0;
  qint64 sampleAgeMs = -1;
  bool valid = false;
  QString source;
  QString hardwareId;
  QStringList capabilities;

  static TelemetrySampleMeta
  makeNow(bool isValid, const QString &sourceName,
          const QString &hwId = QString(),
          TelemetryScope dataScope = TelemetryScope::General) {
    TelemetrySampleMeta meta;
    meta.scope = dataScope;
    meta.capturedAtUtcMs = QDateTime::currentMSecsSinceEpoch();
    meta.sampleAgeMs = isValid ? 0 : -1;
    meta.valid = isValid;
    meta.source = sourceName;
    meta.hardwareId = hwId;
    return meta;
  }

  QJsonObject toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("schemaVersion"), schemaVersion);
    obj.insert(QStringLiteral("scope"), telemetryScopeToString(scope));
    obj.insert(QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs);
    obj.insert(QStringLiteral("valid"), valid);
    if (sampleAgeMs >= 0) {
      obj.insert(QStringLiteral("sampleAgeMs"), sampleAgeMs);
    }
    if (!source.isEmpty()) {
      obj.insert(QStringLiteral("source"), source);
    }
    if (!hardwareId.isEmpty()) {
      obj.insert(QStringLiteral("hardwareId"), hardwareId);
    }
    if (!capabilities.isEmpty()) {
      obj.insert(QStringLiteral("capabilities"),
                 QJsonArray::fromStringList(capabilities));
    }
    return obj;
  }
};

struct CpuTelemetryContract {
  TelemetrySampleMeta meta;
  double usagePercent = 0.0;
  int temperatureC = 0;
  bool temperatureValid = false;
};

struct GpuTelemetryContract {
  TelemetrySampleMeta meta;
  QString name;
  QString pciAddress;
  int temperatureC = 0;
  bool temperatureValid = false;
  int utilizationPercent = 0;
  int vramUsedMiB = 0;
  int vramTotalMiB = 0;
  double powerDrawW = 0.0;
  double powerLimitW = 0.0;
};

struct MemoryTelemetryContract {
  TelemetrySampleMeta meta;
  int totalMiB = 0;
  int usedMiB = 0;
  int usagePercent = 0;
  bool zramAvailable = false;
  int zramTotalMiB = 0;
  int zramUsedMiB = 0;
};

} // namespace RoControl

namespace RoControl {

// The timestamp belongs to collection, including when a snapshot is read later.
inline QVariantMap sampleMetadata(qint64 capturedAt, bool valid,
                                  const QString &source, qint64 ttlMs) {
  const qint64 age =
      capturedAt > 0
          ? qMax<qint64>(0, QDateTime::currentMSecsSinceEpoch() - capturedAt)
          : -1;
  const bool stale = age >= ttlMs;
  return {{QStringLiteral("schemaVersion"), kTelemetrySchemaVersion},
          {QStringLiteral("scope"), QStringLiteral("general")},
          {QStringLiteral("capturedAtUtcMs"), capturedAt},
          {QStringLiteral("sampleAgeMs"), age},
          {QStringLiteral("valid"), valid && !stale},
          {QStringLiteral("status"), age < 0 ? QStringLiteral("missing")
                                     : stale ? QStringLiteral("stale")
                                     : valid ? QStringLiteral("ready")
                                             : QStringLiteral("unavailable")},
          {QStringLiteral("source"), source}};
}

} // namespace RoControl
