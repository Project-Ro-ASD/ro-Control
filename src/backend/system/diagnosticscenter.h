#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantMap>

namespace RoControl {

struct ServiceListResult;
struct ControlResult;
struct ProviderDescriptor;

class DiagnosticsCenter : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList checks READ checks NOTIFY changed)
  Q_PROPERTY(QVariantList events READ events NOTIFY changed)
  Q_PROPERTY(QVariantMap counts READ counts NOTIFY summaryChanged)
  Q_PROPERTY(QString thermalState READ thermalState NOTIFY summaryChanged)

public:
  enum class Severity { Normal, Informational, Warning, Critical, Unknown };
  struct Check {
    QString rule;
    QString source;
    QString subject;
    QString route;
    Severity severity = Severity::Unknown;
    QString validity = QStringLiteral("missing");
    QString verification = QStringLiteral("local_observation");
    QString control = QStringLiteral("read_only");
    QVariantMap measurements;
    QVariantMap localDetails;
    qint64 capturedAt = 0;
    quint64 generation = 0;
    qint64 firstSeen = 0;
    qint64 lastSeen = 0;
    qint64 freshForMs = 0;

    QString key() const;
    QVariantMap fields() const;
  };

  explicit DiagnosticsCenter(QObject *parent = nullptr);
  QVariantList checks() const;
  QVariantList events() const;
  QVariantMap counts() const;
  QString thermalState() const;
  static constexpr int MaxEvents = 200;

  void cpu(const QVariantMap &metrics, int warning, int critical, int interval);
  void memory(const QVariantMap &metrics, int interval);
  void battery(const QVariantMap &metrics);
  void gpu(const QList<ProviderDescriptor> &providers, bool inventoryObserved,
           int interval);
  void gpuPolicy(const QVariantMap &metrics, int warning, int critical,
                 int interval);
  void cooling(bool connected, bool observed, bool overrideActive,
               bool fanControl, bool powerControl, const QString &target);
  void storage(const QVariantMap &metrics, const QVariantList &mounts,
               int interval);
  void powerProfile(const QVariantMap &snapshot);
  void performanceManagement(const QVariantMap &profileSnapshot,
                             const QString &gameModeState);
  void smart(const QVariantMap &snapshot);
  void network(const QVariantMap &metrics, const QVariantList &interfaces,
               int interval);
  void services(const ServiceListResult &result);
  void serviceDisconnected(const QString &scope);
  void serviceAction(const QString &id, const QString &action,
                     const QString &result);
  void platform(const QVariantMap &environment);
  void driverEvidence(const QVariantMap &firmware, const QVariantMap &driver);
  void compatibility(const QVariantMap &snapshot, const QVariantList &drivers);
  void ecosystem(const QVariantList &components, const QVariantMap &sentinel,
                 const QString &oemState);
  void kernelJournal(const QString &state, int kernelErrors, int oomKills,
                     qint64 observedAt);
  void connection(bool connected, const QString &state = {});
  void gpuTiming(const QVariantMap &timing);
  void controlResult(const ControlResult &result, bool audit = false);

  Q_INVOKABLE void markSeen(const QString &eventId);
  Q_INVOKABLE void setHidden(const QString &eventId, bool hidden);
  Q_INVOKABLE QString reportPreview();
  Q_INVOKABLE QString aiAnalysisPreview() const;
  Q_INVOKABLE bool saveReport(const QUrl &destination, const QString &format);

public slots:
  void refresh() { emit refreshRequested(); }
  void requestAudit() { emit auditRequested(); }

signals:
  void changed();
  void summaryChanged();
  void refreshRequested();
  void auditRequested();

private:
  struct Event {
    Check check;
    QString id;
    QString state;
    bool seen = false;
    bool hidden = false;
    qint64 endedAt = 0;
  };

  void replace(const QString &group, QList<Check> rows,
               bool completeInventory = false);
  void updateEvent(const Check &check, bool removed = false);
  void scheduleExpiry();
  void publish();
  bool sustained(const QString &id, const Check &check, double value,
                 double enter, double exit, qint64 durationMs);
  QVariantMap sanitizedReport() const;

  QMap<QString, QList<Check>> m_groups;
  QList<Event> m_events;
  quint64 m_nextEventId = 0;
  QTimer m_expiry;
  bool m_publishPending = false;
  bool m_wasConnected = false;
  bool m_connected = false;
  quint64 m_connectionsLost = 0;
  quint64 m_reconnections = 0;
  QHash<QString, quint64> m_results;
  QVariantMap m_preparedReport;
  QVariantMap m_lastCounts;
  QString m_lastThermalState;
  struct Dwell {
    qint64 since = 0;
    qint64 sample = 0;
    bool active = false;
  };
  QHash<QString, Dwell> m_dwell;
};

} // namespace RoControl
