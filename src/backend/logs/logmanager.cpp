#include "logs/logmanager.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>

namespace RoControl {

// ─── LogListModel ────────────────────────────────────────────────────────────

LogListModel::LogListModel(QObject *parent) : QAbstractListModel(parent) {}

int LogListModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) {
    return 0;
  }
  return m_entries.size();
}

QVariant LogListModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size()) {
    return {};
  }
  const LogEntry &entry = m_entries.at(index.row());
  switch (role) {
  case CursorRole:
    return entry.cursor;
  case TimestampRole:
    return entry.realtimeUsec;
  case FormattedTimeRole:
    return entry.formattedTime;
  case PriorityRole:
    return entry.priority;
  case PriorityLabelRole:
    return entry.priorityLabel;
  case MessageRole:
    return entry.message;
  case UnitRole:
    return entry.unit;
  case BootIdRole:
    return entry.bootId;
  case SyslogIdentifierRole:
    return entry.syslogIdentifier;
  default:
    return {};
  }
}

QHash<int, QByteArray> LogListModel::roleNames() const {
  return {
      {CursorRole, "cursor"},
      {TimestampRole, "timestamp"},
      {FormattedTimeRole, "formattedTime"},
      {PriorityRole, "priority"},
      {PriorityLabelRole, "priorityLabel"},
      {MessageRole, "message"},
      {UnitRole, "unit"},
      {BootIdRole, "bootId"},
      {SyslogIdentifierRole, "syslogIdentifier"},
  };
}

void LogListModel::setEntries(const QVector<LogEntry> &entries) {
  beginResetModel();
  m_entries = entries;
  endResetModel();
}

void LogListModel::appendEntries(const QVector<LogEntry> &entries) {
  if (entries.isEmpty()) {
    return;
  }
  const int first = m_entries.size();
  const int last = first + entries.size() - 1;
  beginInsertRows(QModelIndex(), first, last);
  m_entries.reserve(m_entries.size() + entries.size());
  for (const auto &e : entries) {
    m_entries.append(e);
  }
  endInsertRows();
}

void LogListModel::clear() {
  if (m_entries.isEmpty()) {
    return;
  }
  beginResetModel();
  m_entries.clear();
  endResetModel();
}

// ─── LogManager ──────────────────────────────────────────────────────────────

LogManager::LogManager(JournalProvider *provider, QObject *parent)
    : QObject(parent),
      m_provider(provider ? provider : new JournalProvider(this)) {
  connect(m_provider, &JournalProvider::pageFetched, this,
          &LogManager::onPageFetched);
}

QString LogManager::supportReport(bool includeLogs) const {
  QJsonObject report{
      {QStringLiteral("version"), QCoreApplication::applicationVersion()},
      {QStringLiteral("serviceId"), serviceId()},
      {QStringLiteral("journalState"), state()},
      {QStringLiteral("accessScope"), accessScope()},
      {QStringLiteral("boot"), bootFilter()},
      {QStringLiteral("timeRange"), timeRange()},
      {QStringLiteral("maxPriority"), maxPriority()}};
  if (includeLogs) {
    QJsonArray records;
    const auto &entries = m_model.entries();
    const qsizetype count = qMin<qsizetype>(entries.size(), 200);
    for (qsizetype i = 0; i < count; ++i) {
      const auto &entry = entries.at(i);
      records.append(QJsonObject{
          {QStringLiteral("timestamp"), entry.formattedTime},
          {QStringLiteral("priority"), entry.priority},
          {QStringLiteral("message"), entry.message.left(8192)},
          {QStringLiteral("messageTruncated"), entry.message.size() > 8192}});
    }
    report.insert(QStringLiteral("records"), records);
    report.insert(QStringLiteral("moreRecords"),
                  hasMore() || entries.size() > count);
  }
  return QString::fromUtf8(
      QJsonDocument(report).toJson(QJsonDocument::Compact));
}

bool LogManager::saveSupportReport(const QUrl &destination,
                                   const QString &report) const {
  if (!destination.isLocalFile() || report.isEmpty())
    return false;

  QSaveFile file(destination.toLocalFile());
  const QByteArray data = report.toUtf8();
  return file.open(QIODevice::WriteOnly) &&
         file.setPermissions(QFileDevice::ReadOwner |
                             QFileDevice::WriteOwner) &&
         file.write(data) == data.size() && file.commit();
}

void LogManager::openForService(const QString &serviceId) {
  const ServiceId parsed = ServiceId::fromKey(serviceId);
  const bool changed = (m_serviceId != parsed);
  m_serviceId = parsed;

  if (changed) {
    emit serviceChanged();
  }

  if (!m_serviceId.isValid()) {
    clear();
    return;
  }

  startFreshQuery();
}

void LogManager::refresh() {
  if (!m_serviceId.isValid()) {
    return;
  }
  startFreshQuery();
}

void LogManager::loadOlder() {
  if (!m_serviceId.isValid() || m_loading || m_loadingOlder || !m_hasMore ||
      m_nextCursor.isEmpty() || m_cursorInvalidated) {
    return;
  }

  m_loadingOlder = true;
  m_cursorErrorMessage.clear();
  emit stateChanged();

  m_provider->fetchPage(buildQuery(m_nextCursor), m_generation);
}

void LogManager::clear() {
  ++m_generation;
  const bool hadService = m_serviceId.isValid();
  m_serviceId = ServiceId{};
  m_model.clear();
  m_nextCursor.clear();
  m_state = QStringLiteral("idle");
  m_errorMessage.clear();
  m_loading = false;
  m_loadingOlder = false;
  m_hasMore = false;
  m_cursorInvalidated = false;
  m_cursorErrorMessage.clear();
  m_accessScope = JournalAccessScope::Unknown;
  m_accessScopeMessage.clear();

  if (hadService) {
    emit serviceChanged();
  }
  emit stateChanged();
  emit entryCountChanged();
}

void LogManager::setBootFilter(const QString &bootFilter) {
  bool ok = false;
  const JournalBootFilter parsed = journalBootFilterFromString(bootFilter, &ok);
  if (!ok || parsed == m_bootFilter) {
    return;
  }
  m_bootFilter = parsed;
  emit filterChanged();
  if (m_serviceId.isValid()) {
    startFreshQuery();
  }
}

void LogManager::setTimeRange(const QString &timeRange) {
  bool ok = false;
  const JournalTimeRange parsed = journalTimeRangeFromString(timeRange, &ok);
  if (!ok || parsed == m_timeRange) {
    return;
  }
  m_timeRange = parsed;
  emit filterChanged();
  if (m_serviceId.isValid()) {
    startFreshQuery();
  }
}

void LogManager::setMaxPriority(int maxPriority) {
  const int clamped = std::clamp(maxPriority, 0, 7);
  if (clamped == m_maxPriority) {
    return;
  }
  m_maxPriority = clamped;
  emit filterChanged();
  if (m_serviceId.isValid()) {
    startFreshQuery();
  }
}

void LogManager::setPageSize(int pageSize) {
  const int clamped = std::clamp(pageSize, 1, 1000);
  if (clamped == m_pageSize) {
    return;
  }
  m_pageSize = clamped;
  emit filterChanged();
  if (m_serviceId.isValid()) {
    startFreshQuery();
  }
}

JournalQuery LogManager::buildQuery(const QString &beforeCursor) const {
  JournalQuery q;
  q.serviceId = m_serviceId;
  q.bootFilter = m_bootFilter;
  q.timeRange = m_timeRange;
  q.maxPriority = m_maxPriority;
  q.pageSize = m_pageSize;
  q.beforeCursor = beforeCursor;
  return q;
}

void LogManager::startFreshQuery() {
  ++m_generation;
  m_model.clear();
  m_nextCursor.clear();
  m_state = QStringLiteral("loading");
  m_errorMessage.clear();
  m_loading = true;
  m_loadingOlder = false;
  m_hasMore = false;
  m_cursorInvalidated = false;
  m_cursorErrorMessage.clear();
  emit stateChanged();
  emit entryCountChanged();

  m_provider->fetchPage(buildQuery(QString()), m_generation);
}

void LogManager::onPageFetched(quint64 generation,
                               const JournalPageResult &result) {
  if (generation != m_generation) {
    return;
  }

  m_accessScope = result.accessScope;
  m_accessScopeMessage = result.accessScopeMessage;

  if (result.isOlderPage) {
    m_loadingOlder = false;
    if (!result.ok) {
      if (result.errorKind == JournalErrorKind::InvalidCursor) {
        m_cursorInvalidated = true;
        m_hasMore = false;
        m_cursorErrorMessage =
            result.errorMessage.isEmpty()
                ? QStringLiteral("The log cursor expired due to journal "
                                 "rotation or vacuuming. Refresh to load fresh "
                                 "entries.")
                : result.errorMessage;
      } else if (result.errorKind == JournalErrorKind::AccessDenied) {
        m_cursorErrorMessage = result.errorMessage;
        if (m_model.rowCount() == 0) {
          m_state = QStringLiteral("access_denied");
          m_errorMessage = result.errorMessage;
        }
      } else {
        m_cursorErrorMessage = result.errorMessage;
        if (m_model.rowCount() == 0) {
          m_state = QStringLiteral("error");
          m_errorMessage = result.errorMessage;
        }
      }
      emit stateChanged();
      return;
    }

    m_model.appendEntries(result.entries);
    if (!result.nextCursor.isEmpty()) {
      m_nextCursor = result.nextCursor;
    }
    m_hasMore = result.hasMore;
    emit stateChanged();
    emit entryCountChanged();
    return;
  }

  // First page response.
  m_loading = false;
  m_loadingOlder = false;

  if (!result.ok) {
    m_model.clear();
    m_nextCursor.clear();
    m_hasMore = false;
    if (result.errorKind == JournalErrorKind::AccessDenied) {
      m_state = QStringLiteral("access_denied");
    } else {
      m_state = QStringLiteral("error");
    }
    m_errorMessage = result.errorMessage;
    emit stateChanged();
    emit entryCountChanged();
    return;
  }

  m_model.setEntries(result.entries);
  m_nextCursor = result.nextCursor;
  m_hasMore = result.hasMore;
  m_state = result.entries.isEmpty() ? QStringLiteral("empty")
                                     : QStringLiteral("ready");
  m_errorMessage.clear();
  emit stateChanged();
  emit entryCountChanged();
}

} // namespace RoControl
