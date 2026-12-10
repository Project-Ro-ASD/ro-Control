#include "logs/journalprovider.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QtConcurrent/QtConcurrentRun>

#ifdef RO_CONTROL_HAS_LIBSYSTEMD
#include <systemd/sd-id128.h>
#include <systemd/sd-journal.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unistd.h>

namespace RoControl {

#ifdef RO_CONTROL_HAS_LIBSYSTEMD
namespace {

struct JournalCloser {
  void operator()(sd_journal *j) const noexcept {
    if (j) {
      sd_journal_close(j);
    }
  }
};

using JournalPtr = std::unique_ptr<sd_journal, JournalCloser>;

QString readField(sd_journal *j, const char *field) {
  const void *data = nullptr;
  size_t length = 0;
  const int r = sd_journal_get_data(j, field, &data, &length);
  if (r < 0 || !data || length == 0) {
    return {};
  }
  const auto *bytes = static_cast<const char *>(data);
  const auto *eq = static_cast<const char *>(std::memchr(bytes, '=', length));
  if (!eq) {
    return {};
  }
  const size_t prefixLen = static_cast<size_t>(eq - bytes) + 1;
  if (prefixLen > length) {
    return {};
  }
  return QString::fromUtf8(eq + 1, static_cast<qsizetype>(length - prefixLen));
}

QString readCursor(sd_journal *j) {
  char *cursor = nullptr;
  const int r = sd_journal_get_cursor(j, &cursor);
  if (r < 0 || !cursor) {
    return {};
  }
  QString result = QString::fromUtf8(cursor);
  std::free(cursor);
  return result;
}

QString currentBootIdString() {
  sd_id128_t bootId{};
  if (sd_id128_get_boot(&bootId) < 0) {
    return {};
  }
  char buf[SD_ID128_STRING_MAX];
  sd_id128_to_string(bootId, buf);
  return QString::fromLatin1(buf);
}

QString findPreviousBootId(sd_journal *j, const QString &currentBootId) {
  if (currentBootId.isEmpty()) {
    return {};
  }
  sd_journal_flush_matches(j);
  const QByteArray match =
      QByteArrayLiteral("_BOOT_ID=") + currentBootId.toLatin1();
  if (sd_journal_add_match(j, match.constData(),
                           static_cast<size_t>(match.size())) < 0) {
    return {};
  }
  if (sd_journal_seek_head(j) < 0 || sd_journal_next(j) <= 0) {
    // Current boot has no entries in this journal; fall back to the newest
    // available boot that differs from currentBootId.
    sd_journal_flush_matches(j);
    if (sd_journal_seek_tail(j) < 0 || sd_journal_previous(j) <= 0) {
      return {};
    }
    const QString boot = readField(j, "_BOOT_ID");
    return (boot != currentBootId) ? boot : QString();
  }

  // Positioned at the very first entry of the current boot. Clear matches and
  // step one entry backwards to land on the last entry of the previous boot.
  sd_journal_flush_matches(j);
  if (sd_journal_previous(j) <= 0) {
    return {};
  }
  const QString prevBoot = readField(j, "_BOOT_ID");
  return (prevBoot != currentBootId) ? prevBoot : QString();
}

struct SystemJournalProbe {
  bool foundFiles = false;
  bool anyReadable = false;
  bool anyPermissionDenied = false;
};

SystemJournalProbe probeSystemJournalFiles() {
  SystemJournalProbe probe;
  const QStringList roots = {
      QStringLiteral("/run/log/journal"),
      QStringLiteral("/var/log/journal"),
  };

  for (const QString &rootPath : roots) {
    QDir rootDir(rootPath);
    if (!rootDir.exists()) {
      continue;
    }
    const QFileInfoList machineDirs =
        rootDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &machineDirInfo : machineDirs) {
      const QByteArray dirPathUtf8 = machineDirInfo.absoluteFilePath().toUtf8();
      if (::access(dirPathUtf8.constData(), R_OK | X_OK) != 0) {
        if (errno == EACCES || errno == EPERM) {
          probe.foundFiles = true;
          probe.anyPermissionDenied = true;
        }
        continue;
      }

      QDir machineDir(machineDirInfo.absoluteFilePath());
      const QFileInfoList files = machineDir.entryInfoList(
          {QStringLiteral("system*.journal")}, QDir::Files);
      for (const QFileInfo &fileInfo : files) {
        probe.foundFiles = true;
        const QByteArray fileUtf8 = fileInfo.absoluteFilePath().toUtf8();
        if (::access(fileUtf8.constData(), R_OK) == 0) {
          probe.anyReadable = true;
        } else if (errno == EACCES || errno == EPERM) {
          probe.anyPermissionDenied = true;
        }
      }
    }
  }

  return probe;
}

int addMatchStr(sd_journal *j, const QByteArray &match) {
  return sd_journal_add_match(j, match.constData(),
                              static_cast<size_t>(match.size()));
}

bool applyQueryMatches(sd_journal *j, const JournalQuery &query,
                       const QString &resolvedBootId) {
  sd_journal_flush_matches(j);

  const QByteArray unitUtf8 = query.serviceId.unitName.trimmed().toUtf8();
  if (query.serviceId.scope == ServiceScope::User) {
    const QByteArray uidMatch =
        QByteArrayLiteral("_UID=") +
        QByteArray::number(static_cast<qulonglong>(::getuid()));
    const QByteArray userUnitMatch =
        QByteArrayLiteral("_SYSTEMD_USER_UNIT=") + unitUtf8;
    const QByteArray mgrUserUnitMatch =
        QByteArrayLiteral("USER_UNIT=") + unitUtf8;

    if (addMatchStr(j, uidMatch) < 0 || addMatchStr(j, userUnitMatch) < 0) {
      return false;
    }
    if (sd_journal_add_disjunction(j) < 0) {
      return false;
    }
    if (addMatchStr(j, uidMatch) < 0 || addMatchStr(j, mgrUserUnitMatch) < 0) {
      return false;
    }
  } else {
    const QByteArray sysUnitMatch =
        QByteArrayLiteral("_SYSTEMD_UNIT=") + unitUtf8;
    const QByteArray mgrUnitMatch = QByteArrayLiteral("UNIT=") + unitUtf8;

    if (addMatchStr(j, sysUnitMatch) < 0) {
      return false;
    }
    if (sd_journal_add_disjunction(j) < 0) {
      return false;
    }
    if (addMatchStr(j, QByteArrayLiteral("_PID=1")) < 0 ||
        addMatchStr(j, mgrUnitMatch) < 0) {
      return false;
    }
  }

  if (!resolvedBootId.isEmpty()) {
    if (sd_journal_add_conjunction(j) < 0) {
      return false;
    }
    const QByteArray bootMatch =
        QByteArrayLiteral("_BOOT_ID=") + resolvedBootId.toLatin1();
    if (addMatchStr(j, bootMatch) < 0) {
      return false;
    }
  }

  const int clampedMaxPrio = std::clamp(query.maxPriority, 0, 7);
  if (clampedMaxPrio < 7) {
    if (sd_journal_add_conjunction(j) < 0) {
      return false;
    }
    for (int prio = 0; prio <= clampedMaxPrio; ++prio) {
      const QByteArray prioMatch =
          QByteArrayLiteral("PRIORITY=") + QByteArray::number(prio);
      if (addMatchStr(j, prioMatch) < 0) {
        return false;
      }
    }
  }

  return true;
}

} // namespace
#endif

QVariantMap JournalProvider::kernelHealthSummary() {
  const auto now = QDateTime::currentMSecsSinceEpoch();
  QVariantMap data{{"capturedAtUtcMs", now}, {"state", "unavailable"}};
#ifdef RO_CONTROL_HAS_LIBSYSTEMD
  const auto access = probeSystemJournalFiles();
  if (!access.anyReadable) {
    if (access.anyPermissionDenied)
      data.insert("state", "access_denied");
    return data;
  }
  sd_journal *raw = nullptr;
  if (sd_journal_open(&raw, SD_JOURNAL_LOCAL_ONLY | SD_JOURNAL_SYSTEM) < 0)
    return data;
  JournalPtr journal(raw);
  const auto boot = currentBootIdString();
  if (boot.isEmpty() ||
      addMatchStr(raw, QByteArrayLiteral("_TRANSPORT=kernel")) < 0 ||
      addMatchStr(raw, QByteArrayLiteral("_BOOT_ID=") + boot.toLatin1()) < 0)
    return data;
  for (int priority = 0; priority <= 4; ++priority)
    if (addMatchStr(raw, QByteArrayLiteral("PRIORITY=") +
                             QByteArray::number(priority)) < 0)
      return data;
  if (sd_journal_seek_tail(raw) < 0)
    return data;
  const auto cutoff = quint64(now - 24LL * 60 * 60 * 1000) * 1000;
  int errors = 0;
  int oomKills = 0;
  int scanned = 0;
  for (; scanned < 200; ++scanned) {
    const int result = sd_journal_previous(raw);
    if (result < 0)
      return data;
    if (result == 0)
      break;
    uint64_t time = 0;
    if (sd_journal_get_realtime_usec(raw, &time) < 0)
      return data;
    if (time < cutoff)
      break;
    bool priorityOk = false;
    const int priority = readField(raw, "PRIORITY").toInt(&priorityOk);
    errors += priorityOk && priority <= 3;
    const auto message = readField(raw, "MESSAGE");
    oomKills +=
        message.startsWith(QLatin1String("Out of memory: Killed process ")) ||
        message.startsWith(
            QLatin1String("Memory cgroup out of memory: Killed process "));
  }
  data.insert("state", "ready");
  data.insert("kernelErrors", errors);
  data.insert("oomKills", oomKills);
  data.insert("entriesScanned", scanned);
#else
  data.insert("state", "unsupported");
#endif
  return data;
}

JournalProvider::JournalProvider(QObject *parent) : QObject(parent) {
  registerJournalMetaTypes();
}

void JournalProvider::fetchPage(const JournalQuery &query, quint64 generation) {
  QPointer<JournalProvider> guard(this);
  (void)QtConcurrent::run([guard, query, generation]() {
    JournalPageResult result = JournalProvider::executeQuerySync(query);
    if (!guard) {
      return;
    }
    QMetaObject::invokeMethod(
        guard,
        [guard, generation, result = std::move(result)]() {
          if (guard) {
            emit guard->pageFetched(generation, result);
          }
        },
        Qt::QueuedConnection);
  });
}

JournalPageResult JournalProvider::executeQuerySync(const JournalQuery &query) {
  JournalPageResult result;
  result.serviceId = query.serviceId;
  result.isOlderPage = !query.beforeCursor.trimmed().isEmpty();

  if (!query.serviceId.isValid()) {
    result.errorKind = JournalErrorKind::SourceError;
    result.errorMessage = QStringLiteral("Invalid service identifier.");
    return result;
  }

#ifndef RO_CONTROL_HAS_LIBSYSTEMD
  result.errorKind = JournalErrorKind::SourceError;
  result.errorMessage =
      QStringLiteral("systemd journal is not available on this platform.");
  return result;
#else

  const int pageSize = std::clamp(query.pageSize, 1, 1000);
  const bool isRoot = (::geteuid() == 0);

  if (query.serviceId.scope == ServiceScope::User) {
    result.accessScope = JournalAccessScope::CurrentUserOnly;
    result.accessScopeMessage = QStringLiteral(
        "Showing user-scope logs accessible to your current account.");
  } else if (isRoot) {
    result.accessScope = JournalAccessScope::Full;
  } else {
    const SystemJournalProbe probe = probeSystemJournalFiles();
    if (probe.foundFiles && !probe.anyReadable && probe.anyPermissionDenied) {
      result.accessScope = JournalAccessScope::CurrentUserOnly;
      result.accessScopeMessage =
          QStringLiteral("Your account does not have permission to read system "
                         "journal files.");
      result.errorKind = JournalErrorKind::AccessDenied;
      result.errorMessage = QStringLiteral(
          "Access denied while reading system journal logs. Add your user to "
          "the systemd-journal or wheel group to inspect system service logs.");
      return result;
    }
    result.accessScope = JournalAccessScope::UserPermissions;
    result.accessScopeMessage = QStringLiteral(
        "Showing system logs accessible with your current user permissions.");
  }

  const int openFlags = (query.serviceId.scope == ServiceScope::User)
                            ? (SD_JOURNAL_LOCAL_ONLY | SD_JOURNAL_CURRENT_USER)
                            : (SD_JOURNAL_LOCAL_ONLY | SD_JOURNAL_SYSTEM);

  sd_journal *rawJournal = nullptr;
  const int openRc = sd_journal_open(&rawJournal, openFlags);
  if (openRc < 0 || !rawJournal) {
    const int errCode = -openRc;
    if (errCode == EACCES || errCode == EPERM) {
      result.errorKind = JournalErrorKind::AccessDenied;
      result.errorMessage =
          QStringLiteral("Access denied when opening systemd journal.");
    } else {
      result.errorKind = JournalErrorKind::SourceError;
      result.errorMessage =
          QStringLiteral("Failed to open systemd journal: %1")
              .arg(QString::fromLocal8Bit(std::strerror(errCode)));
    }
    return result;
  }

  JournalPtr journal(rawJournal);

  // Resolve boot ID filter.
  QString resolvedBootId;
  if (!query.explicitBootId.trimmed().isEmpty()) {
    resolvedBootId = query.explicitBootId.trimmed();
  } else if (query.bootFilter == JournalBootFilter::Current) {
    resolvedBootId = currentBootIdString();
  } else if (query.bootFilter == JournalBootFilter::Previous) {
    const QString curBoot = currentBootIdString();
    resolvedBootId = findPreviousBootId(journal.get(), curBoot);
    if (resolvedBootId.isEmpty()) {
      // No previous boot available in accessible journal files -> empty result.
      result.ok = true;
      result.hasMore = false;
      return result;
    }
  }

  if (!applyQueryMatches(journal.get(), query, resolvedBootId)) {
    result.errorKind = JournalErrorKind::SourceError;
    result.errorMessage =
        QStringLiteral("Failed to apply journald filter matches.");
    return result;
  }

  const qint64 nowUsec = QDateTime::currentMSecsSinceEpoch() * 1000LL;
  const qint64 effectiveSinceUsec =
      (query.sinceUsec > 0) ? query.sinceUsec
                            : computeSinceUsec(query.timeRange, nowUsec);

  if (result.isOlderPage) {
    const QByteArray cursorUtf8 = query.beforeCursor.trimmed().toUtf8();
    const int seekRc =
        sd_journal_seek_cursor(journal.get(), cursorUtf8.constData());
    if (seekRc < 0) {
      result.errorKind = JournalErrorKind::InvalidCursor;
      result.errorMessage = QStringLiteral(
          "The log cursor is invalid or expired. Refresh to load fresh logs.");
      return result;
    }

    const int prevRc = sd_journal_previous(journal.get());
    if (prevRc <= 0) {
      result.errorKind = JournalErrorKind::InvalidCursor;
      result.errorMessage = QStringLiteral(
          "The log cursor is no longer available in the journal (it may have "
          "been rotated or vacuumed). Refresh to load fresh logs.");
      return result;
    }

    const int testRc =
        sd_journal_test_cursor(journal.get(), cursorUtf8.constData());
    if (testRc <= 0) {
      result.errorKind = JournalErrorKind::InvalidCursor;
      result.errorMessage = QStringLiteral(
          "The log cursor expired due to journal rotation or vacuuming. "
          "Refresh to load fresh logs.");
      return result;
    }
  } else {
    const int seekRc = sd_journal_seek_tail(journal.get());
    if (seekRc < 0) {
      result.errorKind = JournalErrorKind::SourceError;
      result.errorMessage =
          QStringLiteral("Failed to seek to latest journal entries: %1")
              .arg(QString::fromLocal8Bit(std::strerror(-seekRc)));
      return result;
    }
  }

  result.entries.reserve(pageSize);
  int stepRc = 0;
  while ((stepRc = sd_journal_previous(journal.get())) > 0) {
    uint64_t realtimeUsec = 0;
    sd_journal_get_realtime_usec(journal.get(), &realtimeUsec);

    if (query.untilUsec > 0 &&
        realtimeUsec > static_cast<uint64_t>(query.untilUsec)) {
      continue;
    }
    if (effectiveSinceUsec > 0 &&
        realtimeUsec < static_cast<uint64_t>(effectiveSinceUsec)) {
      break;
    }

    if (result.entries.size() >= pageSize) {
      result.hasMore = true;
      break;
    }

    LogEntry entry;
    entry.cursor = readCursor(journal.get());
    entry.realtimeUsec = static_cast<quint64>(realtimeUsec);
    entry.formattedTime = formatJournalTimestamp(entry.realtimeUsec);

    const QString prioStr = readField(journal.get(), "PRIORITY");
    bool prioOk = false;
    const int parsedPrio = prioStr.toInt(&prioOk);
    entry.priority =
        (prioOk && parsedPrio >= 0 && parsedPrio <= 7) ? parsedPrio : 6;
    entry.priorityLabel = journalPriorityToLabel(entry.priority);

    entry.message = readField(journal.get(), "MESSAGE");
    entry.bootId = readField(journal.get(), "_BOOT_ID");
    entry.syslogIdentifier = readField(journal.get(), "SYSLOG_IDENTIFIER");

    if (query.serviceId.scope == ServiceScope::User) {
      entry.unit = readField(journal.get(), "_SYSTEMD_USER_UNIT");
      if (entry.unit.isEmpty()) {
        entry.unit = readField(journal.get(), "USER_UNIT");
      }
    } else {
      entry.unit = readField(journal.get(), "_SYSTEMD_UNIT");
      if (entry.unit.isEmpty()) {
        entry.unit = readField(journal.get(), "UNIT");
      }
    }
    if (entry.unit.isEmpty()) {
      entry.unit = query.serviceId.unitName;
    }

    result.entries.append(std::move(entry));
  }

  if (stepRc < 0) {
    result.errorKind = JournalErrorKind::SourceError;
    result.errorMessage =
        QStringLiteral("Error while reading journal entries: %1")
            .arg(QString::fromLocal8Bit(std::strerror(-stepRc)));
    return result;
  }

  if (!result.entries.isEmpty()) {
    result.nextCursor = result.entries.constLast().cursor;
  }
  result.ok = true;
  return result;
#endif
}

} // namespace RoControl
