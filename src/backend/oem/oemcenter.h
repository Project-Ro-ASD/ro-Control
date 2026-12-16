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
// trees, mock kernel modules, mock community tools, isolated D-Bus/control
// providers, and fake launchers).
struct OemProbeHooks {
  std::function<HardwareProbe::VendorHardwareIdentity(bool)> queryIdentity;
  std::function<bool(const QString &)> isModuleLoaded;
  std::function<bool(const QString &)> isToolInstalled;
  std::function<QString(const QString &)> queryToolVersion;
  std::function<QString(const QString &)> queryServiceStatus;
  std::function<HybridGraphicsInfo()> analyzeHybridGraphics;
  std::function<qint64()> nowUtcMs;
  QString sysfsRoot; // Defaults to "/sys" (or RO_CONTROL_OEM_SYSFS_ROOT)

  // ROC-OEM-002 injectable session, desktop entry, Ro-Store & safe control
  // hooks
  std::function<bool()> isGraphicalSession;
  std::function<bool(const QString &desktopId)> hasDesktopEntry;
  std::function<bool()> isRoStoreAvailable;
  std::function<bool(int *currentLevel, int *maxLevel)> queryKbdBacklightUpower;
  std::function<OemActionResult(const QString &profile)> setPerformanceProfile;
  std::function<OemActionResult(const QString &batteryName, int percent)>
      setBatteryChargeLimit;
  std::function<OemActionResult(const QString &deviceId, int level)>
      setKeyboardBacklight;
  std::function<bool(const QString &toolId, const QString &launchMethod,
                     const QString &target)>
      launchVendorTool;
  std::function<bool()> launchRoStoreApp;
};

// OEM vendor detection, provider selection, capability discovery, community
// tool integration, low-risk documented D-Bus controls, verified vendor app
// launching, and honest Ro-Store / RO-Repo handoff preparation.
// Never uses arbitrary command execution, never adds a generic sysfs writer or
// root helper, and never runs heavy probes on the GUI thread.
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
  Q_PROPERTY(QVariantMap keyboardBacklight READ keyboardBacklight NOTIFY
                 snapshotChanged)
  Q_PROPERTY(QVariantMap cooling READ cooling NOTIFY snapshotChanged)
  Q_PROPERTY(QVariantMap graphics READ graphics NOTIFY snapshotChanged)
  Q_PROPERTY(
      QVariantMap lastActionResult READ lastActionResult NOTIFY actionCompleted)
  Q_PROPERTY(bool showVendorTab READ showVendorTab NOTIFY snapshotChanged)
  Q_PROPERTY(QString vendorTabTitle READ vendorTabTitle NOTIFY snapshotChanged)
  Q_PROPERTY(QString vendorId READ vendorId NOTIFY snapshotChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(bool actionBusy READ actionBusy NOTIFY actionBusyChanged)

public:
  explicit OemCenter(QObject *parent = nullptr,
                     RoStoreClient store = RoStoreClient::system());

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
  QVariantMap keyboardBacklight() const;
  QVariantMap cooling() const;
  QVariantMap graphics() const;
  QVariantMap lastActionResult() const;
  bool showVendorTab() const {
    return m_snapshot.activeProvider.dynamicTabEligible;
  }
  QString vendorTabTitle() const {
    return m_snapshot.activeProvider.displayName;
  }
  QString vendorId() const { return m_snapshot.activeProvider.vendorId; }
  bool busy() const { return m_busy; }
  bool actionBusy() const { return m_actionBusy; }

  OemCenterSnapshot snapshot() const { return m_snapshot; }
  QJsonObject snapshotJson() const { return m_snapshot.toJson(); }

  // Synchronous evaluation (for CLI, background worker, and unit tests).
  OemCenterSnapshot evaluateSnapshot(bool forceRefresh = false);

  // Asynchronous refresh safe for QML/GUI (never blocks GUI event loop).
  Q_INVOKABLE void refreshAsync(bool forceRefresh = false);

  // Safe, low-risk, user-confirmed OEM controls with post-write re-read
  // verification (no generic sysfs writer, no arbitrary command execution).
  Q_INVOKABLE QVariantMap setPerformanceProfile(const QString &profile,
                                                bool userConfirmed);
  Q_INVOKABLE void setPerformanceProfileAsync(const QString &profile,
                                              bool userConfirmed);

  Q_INVOKABLE QVariantMap setBatteryChargeLimit(int percent,
                                                bool userConfirmed);
  Q_INVOKABLE void setBatteryChargeLimitAsync(int percent, bool userConfirmed);

  Q_INVOKABLE QVariantMap setKeyboardBacklightLevel(int level,
                                                    bool userConfirmed);
  Q_INVOKABLE void setKeyboardBacklightLevelAsync(int level,
                                                  bool userConfirmed);

  // Verified vendor application launch (allowlisted tools only, explicit user
  // confirmation required).
  Q_INVOKABLE QVariantMap launchVendorTool(const QString &toolId,
                                           bool userConfirmed);

  // Ro-Store package handoff (validated package IDs only, never fabricates
  // unverified CLI/D-Bus/URI contracts, never installs without user approval).
  Q_INVOKABLE QVariantMap requestRoStorePackageHandoff(const QString &packageId,
                                                       bool userConfirmed,
                                                       bool background = false);

  // Static allowlist of supported OEM provider IDs (excluding generic).
  static QStringList supportedVendorIds();

  // Strict RPM / package identifier validation.
  static bool isValidPackageId(const QString &packageId);

  // Numeric semantic version comparison (major.minor.patch).
  static bool isVersionAtLeast(const QString &actual, const QString &minimum);

  // Clear cached tool availability/version/service probes.
  static void invalidateToolCache();

signals:
  void snapshotChanged();
  void busyChanged();
  void actionBusyChanged();
  void actionCompleted(const QVariantMap &result);

private:
  OemActionResult applyPerformanceProfileImpl(const QString &profile,
                                              bool userConfirmed);
  OemActionResult applyBatteryChargeLimitImpl(int percent, bool userConfirmed);
  OemActionResult applyKeyboardBacklightImpl(int level, bool userConfirmed);
  void recordActionResult(const OemActionResult &result);

  OemProbeHooks m_hooks;
  const RoStoreClient m_store;
  RoStoreClient storeClient() const;
  OemCenterSnapshot m_snapshot;
  OemActionResult m_lastActionResult;
  qint64 m_toolCacheTtlMs = 60000;
  bool m_busy = false;
  bool m_actionBusy = false;
};

// Matches the running distribution against an OEM catalog entry's
// supportedDistros ("Fedora 44", ...). Fedora-family systems such as Ro-ASD
// (ID=ro-asd, ID_LIKE=fedora) are matched as Fedora of the same VERSION_ID.
// Returns an empty string when there is not enough data to decide.
QString oemDistributionCompatibility(const QString &distroId,
                                     const QString &distroVersion,
                                     bool fedoraFamily,
                                     const QStringList &supportedDistros);

} // namespace RoControl
