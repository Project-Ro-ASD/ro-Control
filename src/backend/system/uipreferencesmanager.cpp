#include "uipreferencesmanager.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QtGlobal>
#include <cmath>

namespace {

struct ThemeModeEntry {
  const char *code;
};

constexpr ThemeModeEntry kThemeModes[] = {
    {"system"},
    {"light"},
    {"dark"},
};

QString themeModeLabel(const QString &code) {
  if (code == QStringLiteral("light")) {
    return QCoreApplication::translate("UiPreferencesManager", "Light");
  }
  if (code == QStringLiteral("system")) {
    return QCoreApplication::translate("UiPreferencesManager", "System");
  }
  if (code == QStringLiteral("dark")) {
    return QCoreApplication::translate("UiPreferencesManager", "Dark");
  }
  return code;
}

} // namespace

UiPreferencesManager::UiPreferencesManager(QObject *parent) : QObject(parent) {
  m_systemDarkMode = detectSystemDarkMode();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  auto *guiApplication =
      qobject_cast<QGuiApplication *>(QCoreApplication::instance());
  if (guiApplication != nullptr && guiApplication->styleHints() != nullptr) {
    connect(guiApplication->styleHints(), &QStyleHints::colorSchemeChanged,
            this, [this]() {
              const bool systemDarkMode = detectSystemDarkMode();
              if (systemDarkMode == m_systemDarkMode) {
                return;
              }

              m_systemDarkMode = systemDarkMode;
              if (m_themeMode == QStringLiteral("system"))
                emit themeModeChanged();
            });
  }
#endif

  QSettings settings;
  m_themeMode = normalizeThemeMode(
      settings.value(QStringLiteral("ui/themeMode"), QStringLiteral("system"))
          .toString());
  m_showAdvancedInfo =
      settings.value(QStringLiteral("ui/showAdvancedInfo"), m_showAdvancedInfo)
          .toBool();
  m_monitorRefreshInterval =
      settings
          .value(QStringLiteral("ui/monitorRefreshInterval"),
                 m_monitorRefreshInterval)
          .toInt();
  m_processRefreshInterval =
      settings
          .value(QStringLiteral("ui/processRefreshInterval"),
                 m_processRefreshInterval)
          .toInt();
  m_processListLimit =
      settings.value(QStringLiteral("ui/processListLimit"), m_processListLimit)
          .toInt();
  m_sidebarCompact =
      settings.value(QStringLiteral("ui/sidebarCompact"), false).toBool();
  m_reducedMotion =
      settings.value(QStringLiteral("ui/reducedMotion"), false).toBool();
  const int window = settings.value("ui/chartWindowSeconds", 60).toInt();
  if (window == 30 || window == 60 || window == 300)
    m_chartWindowSeconds = window;
  m_chartMetricMask = settings.value("ui/chartMetricMask", 31).toInt() & 2047;
  m_processSortMode =
      qBound(0, settings.value("ui/processSortMode", 0).toInt(), 5);
  m_processUserFilter =
      settings.value("ui/processUserFilter").toString().left(128).trimmed();
}

qreal UiPreferencesManager::animationDurationFactor() const {
  const auto paths = QStandardPaths::locateAll(
      QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals"));
  for (const auto &path : paths) {
    QSettings settings(path, QSettings::IniFormat);
    const QString key = QStringLiteral("KDE/AnimationDurationFactor");
    if (!settings.contains(key))
      continue;
    bool ok = false;
    const qreal value = settings.value(key).toDouble(&ok);
    return ok && std::isfinite(value) && value >= 0 ? value : 1;
  }
  return 1;
}

QString UiPreferencesManager::themeMode() const {
  return m_themeMode == QStringLiteral("system") ? systemThemeMode()
                                                 : m_themeMode;
}

QString UiPreferencesManager::selectedThemeMode() const { return m_themeMode; }

QVariantList UiPreferencesManager::availableThemeModes() const {
  QVariantList modes;
  for (const auto &entry : kThemeModes) {
    const QString code = QString::fromLatin1(entry.code);
    QVariantMap mode;
    mode.insert(QStringLiteral("code"), code);
    mode.insert(QStringLiteral("label"), themeModeLabel(code));
    modes.append(mode);
  }
  return modes;
}

bool UiPreferencesManager::showAdvancedInfo() const {
  return m_showAdvancedInfo;
}

int UiPreferencesManager::monitorRefreshInterval() const {
  return m_monitorRefreshInterval;
}

int UiPreferencesManager::processRefreshInterval() const {
  return m_processRefreshInterval;
}

int UiPreferencesManager::processListLimit() const {
  return m_processListLimit;
}

void UiPreferencesManager::setThemeMode(const QString &themeMode) {
  const QString normalizedThemeMode = normalizeThemeMode(themeMode);
  if (normalizedThemeMode == m_themeMode) {
    return;
  }

  m_themeMode = normalizedThemeMode;
  persistValue(QStringLiteral("ui/themeMode"), m_themeMode);
  emit themeModeChanged();
}

void UiPreferencesManager::setShowAdvancedInfo(bool showAdvancedInfo) {
  if (showAdvancedInfo == m_showAdvancedInfo) {
    return;
  }

  m_showAdvancedInfo = showAdvancedInfo;
  persistValue(QStringLiteral("ui/showAdvancedInfo"), m_showAdvancedInfo);
  emit showAdvancedInfoChanged();
}

void UiPreferencesManager::setMonitorRefreshInterval(int intervalMs) {
  if (intervalMs < 250 || intervalMs == m_monitorRefreshInterval) {
    return;
  }
  m_monitorRefreshInterval = intervalMs;
  persistValue(QStringLiteral("ui/monitorRefreshInterval"),
               m_monitorRefreshInterval);
  emit monitorRefreshIntervalChanged();
}

void UiPreferencesManager::setProcessRefreshInterval(int intervalMs) {
  if (intervalMs < 250 || intervalMs == m_processRefreshInterval) {
    return;
  }
  m_processRefreshInterval = intervalMs;
  persistValue(QStringLiteral("ui/processRefreshInterval"),
               m_processRefreshInterval);
  emit processRefreshIntervalChanged();
}

void UiPreferencesManager::setProcessListLimit(int limit) {
  if (limit < 10 || limit > 500 || limit == m_processListLimit) {
    return;
  }
  m_processListLimit = limit;
  persistValue(QStringLiteral("ui/processListLimit"), m_processListLimit);
  emit processListLimitChanged();
}

void UiPreferencesManager::setChartWindowSeconds(int value) {
  if ((value != 30 && value != 60 && value != 300) ||
      m_chartWindowSeconds == value)
    return;
  m_chartWindowSeconds = value;
  persistValue(QStringLiteral("ui/chartWindowSeconds"), m_chartWindowSeconds);
  emit monitoringPreferencesChanged();
}

void UiPreferencesManager::setChartMetricMask(int value) {
  if ((value < 0 || value > 2047) || m_chartMetricMask == value)
    return;
  m_chartMetricMask = value;
  persistValue(QStringLiteral("ui/chartMetricMask"), m_chartMetricMask);
  emit monitoringPreferencesChanged();
}

void UiPreferencesManager::setProcessSortMode(int value) {
  if ((value < 0 || value > 5) || m_processSortMode == value)
    return;
  m_processSortMode = value;
  persistValue(QStringLiteral("ui/processSortMode"), m_processSortMode);
  emit monitoringPreferencesChanged();
}

void UiPreferencesManager::setProcessUserFilter(const QString &value) {
  const auto user = value.trimmed();
  if (user.size() > 128 || m_processUserFilter == user)
    return;
  m_processUserFilter = user;
  persistValue(QStringLiteral("ui/processUserFilter"), m_processUserFilter);
  emit monitoringPreferencesChanged();
}

void UiPreferencesManager::setSidebarCompact(bool compact) {
  if (m_sidebarCompact == compact)
    return;
  m_sidebarCompact = compact;
  persistValue(QStringLiteral("ui/sidebarCompact"), compact);
  emit sidebarCompactChanged();
}

void UiPreferencesManager::setReducedMotion(bool reduced) {
  if (m_reducedMotion == reduced)
    return;
  m_reducedMotion = reduced;
  persistValue(QStringLiteral("ui/reducedMotion"), reduced);
  emit reducedMotionChanged();
}

void UiPreferencesManager::resetAppearance() {
  setSidebarCompact(false);
  setReducedMotion(false);
  setThemeMode(QStringLiteral("system"));
}

void UiPreferencesManager::resetToDefaults() {
  resetAppearance();
  setShowAdvancedInfo(true);
  setMonitorRefreshInterval(1000);
  setProcessRefreshInterval(2000);
  setProcessListLimit(50);
  setChartWindowSeconds(60);
  setChartMetricMask(31);
  setProcessSortMode(0);
  setProcessUserFilter({});
}

QString
UiPreferencesManager::normalizeThemeMode(const QString &themeMode) const {
  const QString normalizedThemeMode = themeMode.trimmed().toLower();
  for (const auto &entry : kThemeModes) {
    if (normalizedThemeMode == QLatin1String(entry.code)) {
      return normalizedThemeMode;
    }
  }

  return QStringLiteral("system");
}

bool UiPreferencesManager::detectSystemDarkMode() const {
  auto *guiApplication =
      qobject_cast<QGuiApplication *>(QCoreApplication::instance());
  if (guiApplication == nullptr) {
    return false;
  }

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  if (guiApplication->styleHints() != nullptr) {
    const Qt::ColorScheme colorScheme =
        guiApplication->styleHints()->colorScheme();
    if (colorScheme == Qt::ColorScheme::Dark) {
      return true;
    }
    if (colorScheme == Qt::ColorScheme::Light) {
      return false;
    }
  }
#endif

  const QColor windowColor = guiApplication->palette().window().color();
  return ((0.2126 * windowColor.redF()) + (0.7152 * windowColor.greenF()) +
          (0.0722 * windowColor.blueF())) < 0.5;
}

QString UiPreferencesManager::systemThemeMode() const {
  return m_systemDarkMode ? QStringLiteral("dark") : QStringLiteral("light");
}

void UiPreferencesManager::persistValue(const QString &key,
                                        const QVariant &value) const {
  QSettings settings;
  settings.setValue(key, value);
}
