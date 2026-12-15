#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

#include "store/rostoreclient.h"
#include "system/hardwareprobe.h"
#include "system/providercontract.h"

namespace RoControl {

class DriverCenter;
class OemCenter;

struct EcosystemComponentStatus {
  QString id;   // "ro-control", "ro-store", "ro-repo", "ro-kernel", "sentinel"
  QString name; // Human-readable display name
  bool installed = false;
  bool running = false;
  bool reachable = false;
  bool fullyIntegrated = false;
  QString availabilityState =
      QStringLiteral("unknown"); // "fully_integrated", "running", "reachable",
                                 // "installed", "not_installed", "degraded",
                                 // "unknown"
  QString version = QStringLiteral("unknown");
  QString contractVersion = QStringLiteral("unknown");
  QString providerStatus =
      QStringLiteral("unknown"); // "ready", "degraded", "unavailable",
                                 // "unsupported", "unknown"
  QStringList capabilities;
  QStringList missingDependencies;
  QString connectionState =
      QStringLiteral("unknown"); // "connected", "local_only", "fallback_only",
                                 // "disconnected", "not_applicable", "unknown"
  qint64 lastVerifiedUtcMs = 0;
  QString verificationSource = QStringLiteral("unknown");
  QString userSummary;
  QString helpUrl;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SystemRequirementItem {
  QString id;
  QString category; // "driver", "firmware", "kernel_devel", "oem_tool",
                    // "repository", "store", "platform", "reboot"
  QString severity = QStringLiteral("info"); // "ok", "info", "warning",
                                             // "action_required", "unknown"
  QString status = QStringLiteral(
      "unknown"); // "satisfied", "missing", "degraded", "unknown"
  QString title;
  QString summary;
  QStringList reasons;
  QStringList evidence;
  QStringList uncertainties;
  QString guidance;
  QString packageId;
  bool handoffAvailable = false;
  QString helpUrl;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelDetectionResult {
  bool installed = false;
  bool running = false;
  bool reachable = false;
  QString version = QStringLiteral("unknown");
  QString verificationSource = QStringLiteral("local_probe");
  QStringList capabilities;
  QStringList missingDependencies;
};

struct EcosystemSnapshot {
  int schemaVersion = 1;
  qint64 capturedAtUtcMs = 0;
  HardwareProbe::KernelInfo kernelInfo;
  HardwareCompatibilityReport compatibility;
  QList<EcosystemComponentStatus> components;
  QList<SystemRequirementItem> requirements;
  QList<RoStorePackageRecommendation> recommendations;
  RoStoreHandoffBoundary roStoreBoundary;
  QVariantList repositories;

  bool rebootRequired = false;
  QString rebootReason;
  int attentionCount = 0;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

// Injectable probe hooks for deterministic fixture-based unit testing.
struct EcosystemProbeHooks {
  std::function<HardwareProbe::SystemPlatformInfo(bool)> queryPlatform;
  std::function<HardwareProbe::KernelInfo(bool)> queryKernelInfo;
  std::function<HardwareCompatibilityReport()> evaluateCompatibility;
  std::function<QVariantList()> queryRepositories;
  std::function<HardwareProbe::RpmPackageSnapshot(const QStringList &, bool)>
      queryRpm;
  std::function<SentinelDetectionResult()> detectSentinel;
  std::function<QList<RoStorePackageRecommendation>()>
      extraRecommendations; // e.g. driver/OEM recommendations
  std::function<bool()> hasUnavailableOemTools;
  std::function<QString()> unavailableOemToolsSummary;
  std::function<qint64()> nowUtcMs;
};

class EcosystemCenter : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantMap kernelInfo READ kernelInfo NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap compatibility READ compatibility NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList components READ components NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList requirements READ requirements NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantList recommendations READ recommendations NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap roStoreBoundary READ roStoreBoundary NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList repositories READ repositories NOTIFY snapshotChanged)
  Q_PROPERTY(bool rebootRequired READ rebootRequired NOTIFY snapshotChanged)
  Q_PROPERTY(QString rebootReason READ rebootReason NOTIFY snapshotChanged)
  Q_PROPERTY(int attentionCount READ attentionCount NOTIFY snapshotChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(QString lastVerifiedDisplay READ lastVerifiedDisplay NOTIFY
                 snapshotChanged)

public:
  explicit EcosystemCenter(QObject *parent = nullptr,
                           RoStoreClient store = RoStoreClient::system());

  void attachCenters(DriverCenter *driverCenter, OemCenter *oemCenter);
  void setProbeHooks(const EcosystemProbeHooks &hooks);

  QVariantMap kernelInfo() const;
  QVariantMap compatibility() const;
  QVariantList components() const;
  QVariantList requirements() const;
  QVariantList recommendations() const;
  QVariantMap roStoreBoundary() const;
  QVariantList repositories() const;
  bool rebootRequired() const { return m_snapshot.rebootRequired; }
  QString rebootReason() const { return m_snapshot.rebootReason; }
  int attentionCount() const { return m_snapshot.attentionCount; }
  bool busy() const { return m_busy; }
  QString lastVerifiedDisplay() const;

  EcosystemSnapshot snapshot() const { return m_snapshot; }
  QJsonObject snapshotJson() const { return m_snapshot.toJson(); }

  // Synchronous evaluation helper (used by CLI, background worker, and tests).
  EcosystemSnapshot evaluateSnapshot(bool forceRefresh = false) const;

  // Asynchronous refresh safe to invoke from QML/GUI.
  Q_INVOKABLE void refreshAsync(bool forceRefresh = false);

  // Safe, user-confirmed Ro-Store handoff for verified recommendations.
  Q_INVOKABLE QVariantMap requestPackageHandoff(const QString &packageId,
                                                bool confirmed,
                                                bool background = false);

  // Local Sentinel detection boundary (no AI runtime or model management).
  static SentinelDetectionResult detectLocalSentinel();

signals:
  void roStoreHandoffFinished(const QVariantMap &result);
  void snapshotChanged();
  void busyChanged();

private:
  struct AttachedSnapshot;
  AttachedSnapshot captureAttachedSnapshot() const;
  EcosystemSnapshot evaluateSnapshot(bool forceRefresh,
                                     const AttachedSnapshot &attached) const;

  DriverCenter *m_driverCenter = nullptr;
  OemCenter *m_oemCenter = nullptr;
  RoStoreClient m_store;
  EcosystemProbeHooks m_hooks;
  EcosystemSnapshot m_snapshot;
  bool m_busy = false;
};

} // namespace RoControl
