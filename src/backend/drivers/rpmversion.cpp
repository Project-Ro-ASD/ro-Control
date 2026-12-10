#include "rpmversion.h"

#include <QChar>

namespace RoControl {
namespace RpmVersion {

namespace {

bool isAsciiAlnum(QChar ch) {
  const ushort u = ch.unicode();
  return (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') ||
         (u >= 'a' && u <= 'z');
}

bool isAsciiDigit(QChar ch) {
  const ushort u = ch.unicode();
  return u >= '0' && u <= '9';
}

bool isAsciiAlpha(QChar ch) {
  const ushort u = ch.unicode();
  return (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z');
}

bool isSeparator(QChar ch) {
  return !isAsciiAlnum(ch) && ch != QLatin1Char('~') && ch != QLatin1Char('^');
}

} // namespace

Evr parseEvr(const QString &evrString) {
  Evr result;
  QString s = evrString.trimmed();
  if (s.isEmpty()) {
    return result;
  }

  // Optional epoch prefix: digits followed by ':'
  const int colonIdx = s.indexOf(QLatin1Char(':'));
  if (colonIdx > 0) {
    bool ok = false;
    const quint64 epochVal = s.left(colonIdx).toULongLong(&ok);
    if (ok) {
      result.epoch = epochVal;
      s = s.mid(colonIdx + 1);
    }
  } else if (colonIdx == 0) {
    s = s.mid(1);
  }

  // Optional release suffix: last '-' separates version and release
  const int dashIdx = s.lastIndexOf(QLatin1Char('-'));
  if (dashIdx > 0) {
    result.version = s.left(dashIdx);
    result.release = s.mid(dashIdx + 1);
  } else {
    result.version = s;
  }

  result.valid = !result.version.isEmpty();
  return result;
}

int compareSegment(const QString &lhs, const QString &rhs) {
  if (lhs == rhs) {
    return 0;
  }

  const qsizetype lenA = lhs.size();
  const qsizetype lenB = rhs.size();
  qsizetype i = 0;
  qsizetype j = 0;

  while (i < lenA || j < lenB) {
    while (i < lenA && isSeparator(lhs.at(i))) {
      ++i;
    }
    while (j < lenB && isSeparator(rhs.at(j))) {
      ++j;
    }

    const bool aTilde = (i < lenA && lhs.at(i) == QLatin1Char('~'));
    const bool bTilde = (j < lenB && rhs.at(j) == QLatin1Char('~'));
    if (aTilde || bTilde) {
      if (!aTilde) {
        return 1;
      }
      if (!bTilde) {
        return -1;
      }
      ++i;
      ++j;
      continue;
    }

    const bool aCaret = (i < lenA && lhs.at(i) == QLatin1Char('^'));
    const bool bCaret = (j < lenB && rhs.at(j) == QLatin1Char('^'));
    if (aCaret || bCaret) {
      if (i >= lenA) {
        return -1;
      }
      if (j >= lenB) {
        return 1;
      }
      if (!aCaret) {
        return 1;
      }
      if (!bCaret) {
        return -1;
      }
      ++i;
      ++j;
      continue;
    }

    if (i >= lenA || j >= lenB) {
      break;
    }

    const bool aNum = isAsciiDigit(lhs.at(i));
    const bool bNum = isAsciiDigit(rhs.at(j));

    const qsizetype startA = i;
    const qsizetype startB = j;

    if (aNum) {
      while (i < lenA && isAsciiDigit(lhs.at(i))) {
        ++i;
      }
    } else {
      while (i < lenA && isAsciiAlpha(lhs.at(i))) {
        ++i;
      }
    }

    if (bNum) {
      while (j < lenB && isAsciiDigit(rhs.at(j))) {
        ++j;
      }
    } else {
      while (j < lenB && isAsciiAlpha(rhs.at(j))) {
        ++j;
      }
    }

    // Numeric segments are always newer than alphabetic segments in RPM.
    if (aNum != bNum) {
      return aNum ? 1 : -1;
    }

    if (aNum) {
      // Strip leading zeros
      qsizetype nzA = startA;
      while (nzA < i && lhs.at(nzA) == QLatin1Char('0')) {
        ++nzA;
      }
      qsizetype nzB = startB;
      while (nzB < j && rhs.at(nzB) == QLatin1Char('0')) {
        ++nzB;
      }

      const qsizetype digitsA = i - nzA;
      const qsizetype digitsB = j - nzB;
      if (digitsA != digitsB) {
        return digitsA > digitsB ? 1 : -1;
      }
      for (qsizetype k = 0; k < digitsA; ++k) {
        const ushort ca = lhs.at(nzA + k).unicode();
        const ushort cb = rhs.at(nzB + k).unicode();
        if (ca != cb) {
          return ca > cb ? 1 : -1;
        }
      }
    } else {
      const QStringView segA = QStringView(lhs).mid(startA, i - startA);
      const QStringView segB = QStringView(rhs).mid(startB, j - startB);
      const int cmp = segA.compare(segB);
      if (cmp != 0) {
        return cmp > 0 ? 1 : -1;
      }
    }
  }

  if (i >= lenA && j >= lenB) {
    return 0;
  }
  return (i >= lenA) ? -1 : 1;
}

int compareEvr(const QString &lhs, const QString &rhs) {
  const Evr a = parseEvr(lhs);
  const Evr b = parseEvr(rhs);

  if (!a.valid && !b.valid) {
    return 0;
  }
  if (!a.valid) {
    return -1;
  }
  if (!b.valid) {
    return 1;
  }

  if (a.epoch != b.epoch) {
    return a.epoch > b.epoch ? 1 : -1;
  }

  const int verCmp = compareSegment(a.version, b.version);
  if (verCmp != 0) {
    return verCmp;
  }

  // If one side has no release specified, treat release as equal when versions
  // match only if both are empty; otherwise compare release segments.
  if (a.release.isEmpty() && b.release.isEmpty()) {
    return 0;
  }
  if (a.release.isEmpty()) {
    return -1;
  }
  if (b.release.isEmpty()) {
    return 1;
  }
  return compareSegment(a.release, b.release);
}

bool isNewer(const QString &candidateEvr, const QString &installedEvr) {
  const Evr cand = parseEvr(candidateEvr);
  const Evr inst = parseEvr(installedEvr);
  if (!cand.valid || !inst.valid) {
    return false;
  }
  return compareEvr(candidateEvr, installedEvr) > 0;
}

} // namespace RpmVersion
} // namespace RoControl
