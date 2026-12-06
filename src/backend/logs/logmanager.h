#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVector>

#include "logs/journalprovider.h"
#include "logs/journaltypes.h"

namespace RoControl {

class LogListModel : public QAbstractListModel {
  Q_OBJECT

public:
  enum Roles {
    CursorRole = Qt::UserRole + 1,
    TimestampRole,
    FormattedTimeRole,
    PriorityRole,
    PriorityLabelRole,
    MessageRole,
    UnitRole,
    BootIdRole,
    SyslogIdentifierRole,
  };
  Q_ENUM(Roles)

  explicit LogListModel(QObject *parent = nullptr);

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index,
                int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  void setEntries(const QVector<LogEntry> &entries);
  void appendEntries(const QVector<LogEntry> &entries);
  void clear();
  const QVector<LogEntry> &entries() const { return m_entries; }

private:
  QVector<LogEntry> m_entries;
};

class LogManager : public QObject {
  Q_OBJECT
  Q_PROPERTY(QAbstractItemModel *entriesModel READ entriesModel CONSTANT)
  Q_PROPERTY(QString serviceId READ serviceId NOTIFY serviceChanged)
  Q_PROPERTY(QString unitName READ unitName NOTIFY serviceChanged)
  Q_PROPERTY(QString scope READ scope NOTIFY serviceChanged)
  Q_PROPERTY(bool hasService READ hasService NOTIFY serviceChanged)
  Q_PROPERTY(QString bootFilter READ bootFilter WRITE setBootFilter NOTIFY
                 filterChanged)
  Q_PROPERTY(
      QString timeRange READ timeRange WRITE setTimeRange NOTIFY filterChanged)
  Q_PROPERTY(int maxPriority READ maxPriority WRITE setMaxPriority NOTIFY
                 filterChanged)
  Q_PROPERTY(int pageSize READ pageSize WRITE setPageSize NOTIFY filterChanged)
  Q_PROPERTY(QString state READ state NOTIFY stateChanged)
  Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY stateChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
  Q_PROPERTY(bool loadingOlder READ loadingOlder NOTIFY stateChanged)
  Q_PROPERTY(bool hasMore READ hasMore NOTIFY stateChanged)
  Q_PROPERTY(bool cursorInvalidated READ cursorInvalidated NOTIFY stateChanged)
  Q_PROPERTY(
      QString cursorErrorMessage READ cursorErrorMessage NOTIFY stateChanged)
  Q_PROPERTY(QString accessScope READ accessScope NOTIFY stateChanged)
  Q_PROPERTY(
      QString accessScopeMessage READ accessScopeMessage NOTIFY stateChanged)
  Q_PROPERTY(int entryCount READ entryCount NOTIFY entryCountChanged)

public:
  explicit LogManager(JournalProvider *provider = nullptr,
                      QObject *parent = nullptr);
  ~LogManager() override = default;

  QAbstractItemModel *entriesModel() { return &m_model; }
  QString serviceId() const { return m_serviceId.toKey(); }
  QString unitName() const { return m_serviceId.unitName; }
  QString scope() const { return serviceScopeToString(m_serviceId.scope); }
  bool hasService() const { return m_serviceId.isValid(); }

  QString bootFilter() const { return journalBootFilterToString(m_bootFilter); }
  QString timeRange() const { return journalTimeRangeToString(m_timeRange); }
  int maxPriority() const { return m_maxPriority; }
  int pageSize() const { return m_pageSize; }

  QString state() const { return m_state; }
  QString errorMessage() const { return m_errorMessage; }
  bool loading() const { return m_loading; }
  bool loadingOlder() const { return m_loadingOlder; }
  bool hasMore() const { return m_hasMore; }
  bool cursorInvalidated() const { return m_cursorInvalidated; }
  QString cursorErrorMessage() const { return m_cursorErrorMessage; }
  QString accessScope() const {
    return journalAccessScopeToString(m_accessScope);
  }
  QString accessScopeMessage() const { return m_accessScopeMessage; }
  int entryCount() const { return m_model.rowCount(); }
  QString nextCursor() const { return m_nextCursor; }
  quint64 generation() const { return m_generation; }

  Q_INVOKABLE QString supportReport(bool includeLogs) const;
  Q_INVOKABLE bool saveSupportReport(const QUrl &destination,
                                     const QString &report) const;
  Q_INVOKABLE void openForService(const QString &serviceId);
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void loadOlder();
  Q_INVOKABLE void clear();
  Q_INVOKABLE void setBootFilter(const QString &bootFilter);
  Q_INVOKABLE void setTimeRange(const QString &timeRange);
  Q_INVOKABLE void setMaxPriority(int maxPriority);
  Q_INVOKABLE void setPageSize(int pageSize);

signals:
  void serviceChanged();
  void filterChanged();
  void stateChanged();
  void entryCountChanged();

private slots:
  void onPageFetched(quint64 generation,
                     const RoControl::JournalPageResult &result);

private:
  JournalQuery buildQuery(const QString &beforeCursor) const;
  void startFreshQuery();

  JournalProvider *m_provider = nullptr;
  LogListModel m_model;

  ServiceId m_serviceId;
  JournalBootFilter m_bootFilter = JournalBootFilter::Current;
  JournalTimeRange m_timeRange = JournalTimeRange::All;
  int m_maxPriority = 7;
  int m_pageSize = 100;

  QString m_state = QStringLiteral("idle");
  QString m_errorMessage;
  bool m_loading = false;
  bool m_loadingOlder = false;
  bool m_hasMore = false;
  bool m_cursorInvalidated = false;
  QString m_cursorErrorMessage;
  JournalAccessScope m_accessScope = JournalAccessScope::Unknown;
  QString m_accessScopeMessage;

  QString m_nextCursor;
  quint64 m_generation = 0;
};

} // namespace RoControl
