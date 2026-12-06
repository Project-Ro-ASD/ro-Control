#pragma once

#include <QMetaType>
#include <QString>
#include <QVector>

#include "services/servicetypes.h"

namespace RoControl {

enum class JournalErrorKind {
  None,
  AccessDenied,
  InvalidCursor,
  SourceError,
};

enum class JournalBootFilter {
  Current,
  Previous,
  All,
};

enum class JournalTimeRange {
  All,
  Last15Minutes,
  Last1Hour,
  Last24Hours,
  Last7Days,
};

enum class JournalAccessScope {
  Unknown,
  Full,
  UserPermissions,
  CurrentUserOnly,
};

struct JournalQuery {
  ServiceId serviceId;
  JournalBootFilter bootFilter = JournalBootFilter::Current;
  QString explicitBootId;
  JournalTimeRange timeRange = JournalTimeRange::All;
  qint64 sinceUsec = 0;
  qint64 untilUsec = 0;
  int maxPriority = 7;
  int pageSize = 100;
  QString beforeCursor;
};

struct LogEntry {
  QString cursor;
  quint64 realtimeUsec = 0;
  QString formattedTime;
  int priority = 6;
  QString priorityLabel;
  QString message;
  QString unit;
  QString bootId;
  QString syslogIdentifier;
};

struct JournalPageResult {
  bool ok = false;
  ServiceId serviceId;
  bool isOlderPage = false;
  JournalErrorKind errorKind = JournalErrorKind::None;
  QString errorMessage;
  JournalAccessScope accessScope = JournalAccessScope::Unknown;
  QString accessScopeMessage;
  QVector<LogEntry> entries;
  QString nextCursor;
  bool hasMore = false;
};

QString journalBootFilterToString(JournalBootFilter filter);
JournalBootFilter journalBootFilterFromString(const QString &value,
                                              bool *ok = nullptr);

QString journalTimeRangeToString(JournalTimeRange range);
JournalTimeRange journalTimeRangeFromString(const QString &value,
                                            bool *ok = nullptr);
qint64 computeSinceUsec(JournalTimeRange range, qint64 nowUsec);

QString journalAccessScopeToString(JournalAccessScope scope);
QString journalPriorityToLabel(int priority);
QString formatJournalTimestamp(quint64 realtimeUsec);

void registerJournalMetaTypes();

} // namespace RoControl

Q_DECLARE_METATYPE(RoControl::JournalPageResult)
