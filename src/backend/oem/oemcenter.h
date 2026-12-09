#pragma once

#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

#include "oemtypes.h"

namespace RoControl {

// Injectable hooks for deterministic fixture-based unit tests (temp DMI/sysfs
// trees, mock kernel modules, mock community tools, and fake providers).
struct OemProbeHooks {
  std::function<HardwareProbe::VendorHardwareIdentity(bool)> queryIdentity;
  std::function<bool(const QString &)> isModuleLoaded;
  std::function<bool(const QString &)> isToolInstalled;
  std::function<QString(const QString &)> queryToolVersion;
  std::function<QString(const QString &)> queryServiceStatus;
  std::function<HybridGraphicsInfo()> analyzeHybridGraphics;
  std::function<qint64()> nowUtcMs;
  QString sysfsRoot; // Defaults to "/sys" (or RO_CONTROL_OEM_SYSFS_ROOT)
};

// Read-only OEM vendor detection, provider selection, capability discovery,
// Linux community tool inspection, and RO Store recommendation preparation.
// Never writes hardware registers, never installs packages, and never runs
// heavy probes on the GUI thread.
class OemCenter : public QObject {
  Q_OBJECT

  Q_PROPERTY(QVariantMap identity READ identity NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap activeProvider READ activeProvider NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList capabilities READ capabilities NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList tools READ tools NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantList packageRecommendations READ packageRecommendations
                 NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap roStoreBoundary READ roStoreBoundary NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantMap performanceProfile READ performanceProfile NOTIFY
                 snapshotChanged)
  Q_PROPERTY(QVariantMap batteryManagement READ batteryManagement NOTIFY
                 snapshotChanged)
  Q_PROPERTY(bool showVendorTab READ showVendorTab NOTIFY snapshotChanged)
  Q_PROPERTY(QString vendorTabTitle READ vendorTabTitle NOTIFY snapshotChanged)
  Q_PROPERTY(QString vendorId READ vendorId NOTIFY snapshotChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
  explicit OemCenter(QObject *parent = nullptr);

  void setProbeHooks(const OemProbeHooks &hooks);
  void setToolCacheTtlMs(qint64 ttlMs);
  qint64 toolCacheTtlMs() const { return m_toolCacheTtlMs; }

  QVariantMap identity() const;
  QVariantMap activeProvider() const;
  QVariantList capabilities() const;
  QVariantList tools() const;
  QVariantList packageRecommendations() const;
  QVariantMap roStoreBoundary() const;
  QVariantMap performanceProfile() const;
  QVariantMap batteryManagement() const;
  bool showVendorTab() const {
    return m_snapshot.activeProvider.dynamicTabEligible;
  }
  QString vendorTabTitle() const {
    return m_snapshot.activeProvider.displayName;
  }
  QString vendorId() const { return m_snapshot.activeProvider.vendorId; }
  bool busy() const { return m_busy; }

  OemCenterSnapshot snapshot() const { return m_snapshot; }
  QJsonObject snapshotJson() const { return m_snapshot.toJson(); }

  // Synchronous evaluation (for CLI, background worker, and unit tests).
  OemCenterSnapshot evaluateSnapshot(bool forceRefresh = false);

  // Asynchronous refresh safe for QML/GUI (never blocks GUI event loop).
  Q_INVOKABLE void refreshAsync(bool forceRefresh = false);

  // Static allowlist of supported OEM provider IDs (excluding generic).
  static QStringList supportedVendorIds();

  // Clear cached tool availability/version/service probes.
  static void invalidateToolCache();

signals:
  void snapshotChanged();
  void busyChanged();

private:
  OemProbeHooks m_hooks;
  OemCenterSnapshot m_snapshot;
  qint64 m_toolCacheTtlMs = 60000;
  bool m_busy = false;
};

} // namespace RoControl
