#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

class UiPreferencesManager : public QObject {
  Q_OBJECT

  Q_PROPERTY(
      qreal animationDurationFactor READ animationDurationFactor CONSTANT)

  Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY
                 themeModeChanged)
  Q_PROPERTY(
      QString selectedThemeMode READ selectedThemeMode NOTIFY themeModeChanged)
  Q_PROPERTY(QVariantList availableThemeModes READ availableThemeModes CONSTANT)
  Q_PROPERTY(bool showAdvancedInfo READ showAdvancedInfo WRITE
                 setShowAdvancedInfo NOTIFY showAdvancedInfoChanged)
  Q_PROPERTY(bool sidebarCompact READ sidebarCompact WRITE setSidebarCompact
                 NOTIFY sidebarCompactChanged)
  Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY
                 reducedMotionChanged)
  Q_PROPERTY(int monitorRefreshInterval READ monitorRefreshInterval WRITE
                 setMonitorRefreshInterval NOTIFY monitorRefreshIntervalChanged)
  Q_PROPERTY(int processRefreshInterval READ processRefreshInterval WRITE
                 setProcessRefreshInterval NOTIFY processRefreshIntervalChanged)
  Q_PROPERTY(int processListLimit READ processListLimit WRITE
                 setProcessListLimit NOTIFY processListLimitChanged)
  Q_PROPERTY(int chartWindowSeconds READ chartWindowSeconds WRITE
                 setChartWindowSeconds NOTIFY monitoringPreferencesChanged)
  Q_PROPERTY(int chartMetricMask READ chartMetricMask WRITE setChartMetricMask
                 NOTIFY monitoringPreferencesChanged)
  Q_PROPERTY(int processSortMode READ processSortMode WRITE setProcessSortMode
                 NOTIFY monitoringPreferencesChanged)
  Q_PROPERTY(QString processUserFilter READ processUserFilter WRITE
                 setProcessUserFilter NOTIFY monitoringPreferencesChanged)

public:
  explicit UiPreferencesManager(QObject *parent = nullptr);

  int chartWindowSeconds() const { return m_chartWindowSeconds; }
  void setChartWindowSeconds(int value);
  int chartMetricMask() const { return m_chartMetricMask; }
  void setChartMetricMask(int value);
  int processSortMode() const { return m_processSortMode; }
  void setProcessSortMode(int value);
  QString processUserFilter() const { return m_processUserFilter; }
  void setProcessUserFilter(const QString &value);

  qreal animationDurationFactor() const;
  QString themeMode() const;
  QString selectedThemeMode() const;
  QVariantList availableThemeModes() const;

  bool showAdvancedInfo() const;
  bool sidebarCompact() const { return m_sidebarCompact; }
  bool reducedMotion() const { return m_reducedMotion; }
  void setSidebarCompact(bool compact);
  void setReducedMotion(bool reduced);

  int monitorRefreshInterval() const;
  int processRefreshInterval() const;
  int processListLimit() const;

  Q_INVOKABLE void setThemeMode(const QString &themeMode);
  Q_INVOKABLE void setShowAdvancedInfo(bool showAdvancedInfo);
  Q_INVOKABLE void setMonitorRefreshInterval(int intervalMs);
  Q_INVOKABLE void setProcessRefreshInterval(int intervalMs);
  Q_INVOKABLE void setProcessListLimit(int limit);
  Q_INVOKABLE void resetAppearance();
  Q_INVOKABLE void resetToDefaults();

signals:
  void monitoringPreferencesChanged();
  void themeModeChanged();
  void showAdvancedInfoChanged();
  void sidebarCompactChanged();
  void reducedMotionChanged();
  void monitorRefreshIntervalChanged();
  void processRefreshIntervalChanged();
  void processListLimitChanged();

private:
  QString normalizeThemeMode(const QString &themeMode) const;
  bool detectSystemDarkMode() const;
  QString systemThemeMode() const;
  void persistValue(const QString &key, const QVariant &value) const;

  QString m_themeMode = QStringLiteral("light");
  bool m_systemDarkMode = false;
  bool m_showAdvancedInfo = true;
  bool m_sidebarCompact = false;
  bool m_reducedMotion = false;
  int m_monitorRefreshInterval = 1000;
  int m_processRefreshInterval = 2000;
  int m_chartWindowSeconds = 60;
  int m_chartMetricMask = 31;
  int m_processSortMode = 0;
  QString m_processUserFilter = {};
  int m_processListLimit = 50;
};
