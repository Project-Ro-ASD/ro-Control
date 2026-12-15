#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace RoControl {

class ApplicationProfileManager : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool providerAvailable READ providerAvailable NOTIFY stateChanged)
  Q_PROPERTY(bool holdSupported READ holdSupported NOTIFY stateChanged)
  Q_PROPERTY(bool holdActionsEnabled READ holdActionsEnabled CONSTANT)
  Q_PROPERTY(QString providerId READ providerId NOTIFY stateChanged)
  Q_PROPERTY(
      QString activeSystemProfile READ activeSystemProfile NOTIFY stateChanged)
  Q_PROPERTY(QStringList supportedProviderProfiles READ
                 supportedProviderProfiles NOTIFY stateChanged)
  Q_PROPERTY(bool autoApplyEnabled READ autoApplyEnabled WRITE
                 setAutoApplyEnabled NOTIFY preferencesChanged)
  Q_PROPERTY(bool acOnlyPerformance READ acOnlyPerformance WRITE
                 setAcOnlyPerformance NOTIFY preferencesChanged)
  Q_PROPERTY(bool onBattery READ onBattery NOTIFY stateChanged)
  Q_PROPERTY(
      bool thermalSafetyActive READ thermalSafetyActive NOTIFY stateChanged)
  Q_PROPERTY(bool conflictActive READ conflictActive NOTIFY stateChanged)
  Q_PROPERTY(bool readbackMismatch READ readbackMismatch NOTIFY stateChanged)
  Q_PROPERTY(bool requestInFlight READ requestInFlight NOTIFY stateChanged)
  Q_PROPERTY(
      QString lastOperationCode READ lastOperationCode NOTIFY stateChanged)
  Q_PROPERTY(
      QString lastOperationDetail READ lastOperationDetail NOTIFY stateChanged)
  Q_PROPERTY(QVariantList availableIntents READ availableIntents CONSTANT)
  Q_PROPERTY(QVariantList discoveredApplications READ discoveredApplications
                 NOTIFY inventoryChanged)
  Q_PROPERTY(QVariantList runningApplications READ runningApplications NOTIFY
                 inventoryChanged)
  Q_PROPERTY(
      QVariantList profileRules READ profileRules NOTIFY preferencesChanged)
  Q_PROPERTY(QVariantList activeHolds READ activeHolds NOTIFY stateChanged)
  Q_PROPERTY(int externalHoldCount READ externalHoldCount NOTIFY stateChanged)

public:
  enum class HoldMode { Observe, Fixture };

  struct ProcessApplicationIdentity {
    bool identityVerified = false;
    bool ownedByCurrentUser = false;
    QString appId;
    QString displayName;
    QString sourceKind = QStringLiteral("process_only");
    QString evidenceSource;
    QString steamAppId;
    QString runtimeHint;

    QVariantMap toVariantMap() const;
  };

  explicit ApplicationProfileManager(
      QObject *parent = nullptr,
      QDBusConnection bus = QDBusConnection::systemBus(),
      QString settingsFilePath = QString(),
      QString procRoot = QStringLiteral("/proc"),
      HoldMode holdMode = HoldMode::Observe);
  ~ApplicationProfileManager() override;

  bool providerAvailable() const { return m_providerAvailable; }
  bool holdActionsEnabled() const { return m_holdMode == HoldMode::Fixture; }
  bool holdSupported() const { return m_holdSupported; }
  QString providerId() const { return m_providerId; }
  QString activeSystemProfile() const { return m_activeSystemProfile; }
  QStringList supportedProviderProfiles() const {
    return m_supportedProviderProfiles;
  }
  bool autoApplyEnabled() const;
  void setAutoApplyEnabled(bool enabled);
  bool acOnlyPerformance() const;
  void setAcOnlyPerformance(bool acOnly);
  bool onBattery() const { return m_onBattery; }
  bool thermalSafetyActive() const { return m_thermalSafetyActive; }
  bool conflictActive() const { return m_conflictActive; }
  bool readbackMismatch() const { return m_readbackMismatch; }
  bool requestInFlight() const { return m_pendingRequests > 0; }
  QString lastOperationCode() const { return m_lastOperationCode; }
  QString lastOperationDetail() const { return m_lastOperationDetail; }

  QVariantList availableIntents() const;
  QVariantList discoveredApplications() const;
  QVariantList runningApplications() const { return m_runningApplications; }
  QVariantList profileRules() const;
  QVariantList activeHolds() const;
  int externalHoldCount() const { return m_externalHoldCount; }

  QVariantMap diagnosticSnapshot() const;

  static ProcessApplicationIdentity
  inspectProcessIdentity(int pid, qint64 startTimeTicks,
                         const QString &fallbackName = QString(),
                         const QString &procRoot = QStringLiteral("/proc"));
  static QString mapIntentToProviderProfile(const QString &intent,
                                            const QString &customProfile = {});
  static bool isValidVerifiedAppId(const QString &appId);

  Q_INVOKABLE QVariantMap describeProcess(int pid, qint64 startTimeTicks,
                                          const QString &processName = {});
  Q_INVOKABLE void refreshProvider();
  Q_INVOKABLE void updateProcessInventory(const QVariantList &processes);
  Q_INVOKABLE bool setApplicationRule(
      const QString &appId, const QString &displayName, const QString &intent,
      const QString &customProviderProfile = {}, bool userApproved = true,
      bool autoApply = false, bool allowOnBattery = false);
  Q_INVOKABLE bool removeApplicationRule(const QString &appId);
  Q_INVOKABLE QVariantMap ruleForApplication(const QString &appId) const;
  Q_INVOKABLE void requestHoldForApplication(const QString &appId, int pid = 0,
                                             qint64 startTimeTicks = 0);
  Q_INVOKABLE void releaseHoldForApplication(const QString &appId);
  Q_INVOKABLE void
  releaseAllOwnedHolds(const QString &reason = QStringLiteral("user_released"));

  void setOnBattery(bool onBattery);
  void setThermalSafetyActive(bool active);
  void handleSuspend(bool sleeping);
  void setProcRoot(const QString &procRoot);

signals:
  void stateChanged();
  void preferencesChanged();
  void inventoryChanged();
  void diagnosticsUpdated();

private slots:
  void onProfileReleased(uint cookie, const QDBusMessage &message);
  void onPropertiesChanged(const QString &interfaceName,
                           const QVariantMap &changedProperties,
                           const QStringList &invalidatedProperties,
                           const QDBusMessage &message);
  void onPrepareForSleep(bool sleeping);

private:
  struct Rule {
    QString appId;
    QString displayName;
    QString intent = QStringLiteral("system_default");
    QString customProviderProfile;
    bool userApproved = false;
    bool autoApply = false;
    bool allowOnBattery = false;

    QVariantMap toVariantMap(const QStringList &supportedProfiles,
                             bool holdCapable) const;
  };

  struct OwnedHold {
    uint cookie = 0;
    QString appId;
    QString displayName;
    QString intent;
    QString requestedProfile;
    QString providerOwner;
    quint64 ownerGeneration = 0;
    int pid = 0;
    qint64 startTimeTicks = 0;
    bool allowOnBattery = false;
  };

  void ensurePreferencesLoaded() const;
  bool savePreferences() const;
  void ensureBusSubscriptions();
  void queryOwnerAndProperties(quint64 generation);
  void introspectHoldCapability(const QString &owner, quint64 generation);
  void queryPropertiesFromOwner(const QString &owner, quint64 generation,
                                const QString &expectedProfile = QString());
  void applyPropertiesSnapshot(const QString &owner, quint64 generation,
                               const QVariantMap &properties,
                               const QString &expectedProfile);
  void sendHoldRequest(const QString &appId, const QString &displayName,
                       const QString &intent, const QString &targetProfile,
                       int pid, qint64 startTimeTicks, bool allowOnBattery);
  void releaseCookie(const OwnedHold &hold, const QString &reason);
  void recomputeConflictsAndDiagnostics();
  void evaluateAutoHoldsForInventory();
  void setOperationOutcome(const QString &code,
                           const QString &detail = QString());
  bool verifyProcIdentity(int pid, qint64 expectedStartTimeTicks) const;

  QDBusConnection m_bus;
  QDBusServiceWatcher m_watcher;
  QString m_settingsFilePath;
  QString m_procRoot;
  const HoldMode m_holdMode;
  bool m_busSubscribed = false;

  mutable bool m_preferencesLoaded = false;
  mutable bool m_autoApplyEnabled = false;
  mutable bool m_acOnlyPerformance = true;
  mutable QHash<QString, Rule> m_rules;

  QString m_providerId;
  QString m_providerOwner;
  quint64 m_ownerGeneration = 1;
  quint64 m_snapshotGeneration = 0;
  qint64 m_sampledAtUtcMs = 0;
  bool m_providerAvailable = false;
  bool m_holdSupported = false;
  bool m_introspectedHoldMethod = false;
  QString m_activeSystemProfile;
  QStringList m_supportedProviderProfiles;

  bool m_onBattery = false;
  bool m_thermalSafetyActive = false;
  bool m_systemSleeping = false;
  bool m_conflictActive = false;
  bool m_readbackMismatch = false;
  bool m_unexpectedReleaseObserved = false;
  int m_pendingRequests = 0;
  int m_externalHoldCount = 0;
  QString m_lastOperationCode = QStringLiteral("idle");
  QString m_lastOperationDetail;

  QHash<uint, OwnedHold> m_ownedHolds;
  QVariantList m_providerHoldsRaw;
  QSet<QPair<int, qint64>> m_suppressedInstances;
  QHash<QPair<int, qint64>, ProcessApplicationIdentity> m_identityCache;
  QHash<QString, ProcessApplicationIdentity> m_discoveredByAppId;
  QVariantList m_runningApplications;
};

} // namespace RoControl
