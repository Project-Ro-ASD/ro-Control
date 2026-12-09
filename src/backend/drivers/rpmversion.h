#pragma once

#include <QString>

namespace RoControl {
namespace RpmVersion {

struct Evr {
  quint64 epoch = 0;
  QString version;
  QString release;
  bool valid = false;
};

// Parse an RPM EVR string formatted as "[epoch:]version[-release]".
Evr parseEvr(const QString &evrString);

// Compare two RPM version or release segments using librpm's rpmvercmp rules:
// - '~' sorts earlier than anything, including end of string
// - '^' sorts later than end of string, earlier than other characters
// - numeric segments compare numerically (ignoring leading zeros)
// - numeric segments sort newer than alphabetic segments
int compareSegment(const QString &lhs, const QString &rhs);

// Compare two RPM EVR strings.
// Returns < 0 if lhs < rhs, 0 if equal, > 0 if lhs > rhs.
int compareEvr(const QString &lhs, const QString &rhs);

// Convenience helper: returns true strictly when candidate is newer than
// installed according to RPM EVR semantics.
bool isNewer(const QString &candidateEvr, const QString &installedEvr);

} // namespace RpmVersion
} // namespace RoControl
