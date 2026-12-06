#include "logs/journaltypes.h"

#include <QDateTime>

namespace RoControl {

namespace {
constexpr qint64 kUsecPerSecond = 1000000LL;
}

QString journalBootFilterToString(JournalBootFilter filter) {
  switch (filter) {
  case JournalBootFilter::Current:
    return QStringLiteral("current");
  case JournalBootFilter::Previous:
    return QStringLiteral("previous");
  case JournalBootFilter::All:
    return QStringLiteral("all");
  }
  return QStringLiteral("current");
}

JournalBootFilter journalBootFilterFromString(const QString &value, bool *ok) {
  const QString normalized = value.trimmed().toLower();
  if (normalized == QStringLiteral("current")) {
    if (ok) {
      *ok = true;
    }
    return JournalBootFilter::Current;
  }
  if (normalized == QStringLiteral("previous")) {
    if (ok) {
      *ok = true;
    }
    return JournalBootFilter::Previous;
  }
  if (normalized == QStringLiteral("all")) {
    if (ok) {
      *ok = true;
    }
    return JournalBootFilter::All;
  }
  if (ok) {
    *ok = false;
  }
  return JournalBootFilter::Current;
}

QString journalTimeRangeToString(JournalTimeRange range) {
  switch (range) {
  case JournalTimeRange::All:
    return QStringLiteral("all");
  case JournalTimeRange::Last15Minutes:
    return QStringLiteral("15m");
  case JournalTimeRange::Last1Hour:
    return QStringLiteral("1h");
  case JournalTimeRange::Last24Hours:
    return QStringLiteral("24h");
  case JournalTimeRange::Last7Days:
    return QStringLiteral("7d");
  }
  return QStringLiteral("all");
}

JournalTimeRange journalTimeRangeFromString(const QString &value, bool *ok) {
  const QString normalized = value.trimmed().toLower();
  if (normalized == QStringLiteral("all")) {
    if (ok) {
      *ok = true;
    }
    return JournalTimeRange::All;
  }
  if (normalized == QStringLiteral("15m")) {
    if (ok) {
      *ok = true;
    }
    return JournalTimeRange::Last15Minutes;
  }
  if (normalized == QStringLiteral("1h")) {
    if (ok) {
      *ok = true;
    }
    return JournalTimeRange::Last1Hour;
  }
  if (normalized == QStringLiteral("24h")) {
    if (ok) {
      *ok = true;
    }
    return JournalTimeRange::Last24Hours;
  }
  if (normalized == QStringLiteral("7d")) {
    if (ok) {
      *ok = true;
    }
    return JournalTimeRange::Last7Days;
  }
  if (ok) {
    *ok = false;
  }
  return JournalTimeRange::All;
}

qint64 computeSinceUsec(JournalTimeRange range, qint64 nowUsec) {
  if (nowUsec <= 0) {
    return 0;
  }
  qint64 deltaSeconds = 0;
  switch (range) {
  case JournalTimeRange::All:
    return 0;
  case JournalTimeRange::Last15Minutes:
    deltaSeconds = 15LL * 60LL;
    break;
  case JournalTimeRange::Last1Hour:
    deltaSeconds = 60LL * 60LL;
    break;
  case JournalTimeRange::Last24Hours:
    deltaSeconds = 24LL * 60LL * 60LL;
    break;
  case JournalTimeRange::Last7Days:
    deltaSeconds = 7LL * 24LL * 60LL * 60LL;
    break;
  }
  const qint64 deltaUsec = deltaSeconds * kUsecPerSecond;
  return (nowUsec > deltaUsec) ? (nowUsec - deltaUsec) : 0;
}

QString journalAccessScopeToString(JournalAccessScope scope) {
  switch (scope) {
  case JournalAccessScope::Full:
    return QStringLiteral("full");
  case JournalAccessScope::UserPermissions:
    return QStringLiteral("user_permissions");
  case JournalAccessScope::CurrentUserOnly:
    return QStringLiteral("current_user_only");
  case JournalAccessScope::Unknown:
    return QStringLiteral("unknown");
  }
  return QStringLiteral("unknown");
}

QString journalPriorityToLabel(int priority) {
  switch (priority) {
  case 0:
    return QStringLiteral("emerg");
  case 1:
    return QStringLiteral("alert");
  case 2:
    return QStringLiteral("crit");
  case 3:
    return QStringLiteral("err");
  case 4:
    return QStringLiteral("warning");
  case 5:
    return QStringLiteral("notice");
  case 6:
    return QStringLiteral("info");
  case 7:
    return QStringLiteral("debug");
  default:
    return QStringLiteral("info");
  }
}

QString formatJournalTimestamp(quint64 realtimeUsec) {
  if (realtimeUsec == 0) {
    return {};
  }
  const qint64 msec = static_cast<qint64>(realtimeUsec / 1000ULL);
  return QDateTime::fromMSecsSinceEpoch(msec).toLocalTime().toString(
      QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

void registerJournalMetaTypes() {
  static const bool registered = []() {
    qRegisterMetaType<RoControl::JournalPageResult>(
        "RoControl::JournalPageResult");
    return true;
  }();
  Q_UNUSED(registered);
}

} // namespace RoControl
