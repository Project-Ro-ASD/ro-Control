#include "healthguard.h"

#include "policystore.h"

#include <QDateTime>
#include <QSettings>
#include <algorithm>
#include <memory>

namespace {

constexpr auto kSettingsGroup = "HealthGuard";
constexpr auto kKeyNotifications = "NotificationsEnabled";
constexpr auto kKeyGpuWarning = "GpuWarningThreshold";
constexpr auto kKeyGpuCritical = "GpuCriticalThreshold";
constexpr auto kKeyCpuWarning = "CpuWarningThreshold";
constexpr auto kKeyCpuCritical = "CpuCriticalThreshold";
constexpr qint64 kAlertCooldownSecs = 60;

} // namespace

HealthGuard::HealthGuard(QObject *parent) : QObject(parent) { loadSettings(); }

HealthGuard::~HealthGuard() { saveSettings(); }

bool HealthGuard::notificationsEnabled() const {
  return m_notificationsEnabled;
}

int HealthGuard::gpuWarningThresholdC() const { return m_gpuWarningThresholdC; }

int HealthGuard::gpuCriticalThresholdC() const {
  return m_gpuCriticalThresholdC;
}

int HealthGuard::cpuWarningThresholdC() const { return m_cpuWarningThresholdC; }

int HealthGuard::cpuCriticalThresholdC() const {
  return m_cpuCriticalThresholdC;
}

bool HealthGuard::alertActive() const { return m_alertActive; }

bool HealthGuard::lastAlertIsGpu() const { return m_lastAlertIsGpu; }

QString HealthGuard::lastAlertTitle() const { return m_lastAlertTitle; }

QString HealthGuard::lastAlertMessage() const { return m_lastAlertMessage; }

QString HealthGuard::lastAlertSeverity() const { return m_lastAlertSeverity; }

void HealthGuard::setNotificationsEnabled(bool enabled) {
  if (m_notificationsEnabled != enabled) {
    m_notificationsEnabled = enabled;
    emit notificationsEnabledChanged();
    saveSettings();
  }
}

void HealthGuard::setGpuWarningThresholdC(int tempC) {
  if (tempC > 40 && tempC < 110 && tempC < m_gpuCriticalThresholdC &&
      m_gpuWarningThresholdC != tempC) {
    m_gpuWarningThresholdC = tempC;
    emit thresholdsChanged();
    saveSettings();
  }
}

void HealthGuard::setGpuCriticalThresholdC(int tempC) {
  if (tempC > 45 && tempC < 115 && tempC > m_gpuWarningThresholdC &&
      m_gpuCriticalThresholdC != tempC) {
    m_gpuCriticalThresholdC = tempC;
    emit thresholdsChanged();
    saveSettings();
  }
}

void HealthGuard::setCpuWarningThresholdC(int tempC) {
  if (tempC > 40 && tempC < 115 && tempC < m_cpuCriticalThresholdC &&
      m_cpuWarningThresholdC != tempC) {
    m_cpuWarningThresholdC = tempC;
    emit thresholdsChanged();
    saveSettings();
  }
}

void HealthGuard::setCpuCriticalThresholdC(int tempC) {
  if (tempC > 50 && tempC < 125 && tempC > m_cpuWarningThresholdC &&
      m_cpuCriticalThresholdC != tempC) {
    m_cpuCriticalThresholdC = tempC;
    emit thresholdsChanged();
    saveSettings();
  }
}

void HealthGuard::clearAlert() {
  if (m_alertActive) {
    m_alertActive = false;
    m_lastAlertSeverity = QStringLiteral("normal");
    m_lastGpuAlertTime = 0;
    m_lastCpuAlertTime = 0;
    emit alertActiveChanged();
    emit alertChanged();
  }
}

void HealthGuard::loadSettings() {
  const QString policyFile = RoControl::PolicyStore::machinePolicyFilePath();
  std::unique_ptr<QSettings> settingsPtr =
      policyFile.isEmpty() ? std::make_unique<QSettings>()
                           : RoControl::PolicyStore(policyFile).openSettings();
  if (!settingsPtr) {
    return;
  }
  QSettings &settings = *settingsPtr;
  settings.beginGroup(QString::fromLatin1(kSettingsGroup));
  m_notificationsEnabled =
      settings.value(QString::fromLatin1(kKeyNotifications), true).toBool();
  m_gpuWarningThresholdC = std::clamp(
      settings.value(QString::fromLatin1(kKeyGpuWarning), 82).toInt(), 41, 109);
  m_gpuCriticalThresholdC = std::clamp(
      settings.value(QString::fromLatin1(kKeyGpuCritical), 88).toInt(), 46,
      114);
  if (m_gpuCriticalThresholdC <= m_gpuWarningThresholdC) {
    m_gpuCriticalThresholdC = std::min(114, m_gpuWarningThresholdC + 4);
    if (m_gpuCriticalThresholdC <= m_gpuWarningThresholdC) {
      m_gpuWarningThresholdC = m_gpuCriticalThresholdC - 2;
    }
  }
  m_cpuWarningThresholdC = std::clamp(
      settings.value(QString::fromLatin1(kKeyCpuWarning), 85).toInt(), 41, 114);
  m_cpuCriticalThresholdC = std::clamp(
      settings.value(QString::fromLatin1(kKeyCpuCritical), 95).toInt(), 51,
      124);
  if (m_cpuCriticalThresholdC <= m_cpuWarningThresholdC) {
    m_cpuCriticalThresholdC = std::min(124, m_cpuWarningThresholdC + 4);
    if (m_cpuCriticalThresholdC <= m_cpuWarningThresholdC) {
      m_cpuWarningThresholdC = m_cpuCriticalThresholdC - 2;
    }
  }
  settings.endGroup();
}

bool HealthGuard::saveSettings() {
  const QString policyFile = RoControl::PolicyStore::machinePolicyFilePath();
  QMap<QString, QVariantMap> groups;
  QVariantMap hg;
  hg.insert(QString::fromLatin1(kKeyNotifications), m_notificationsEnabled);
  hg.insert(QString::fromLatin1(kKeyGpuWarning), m_gpuWarningThresholdC);
  hg.insert(QString::fromLatin1(kKeyGpuCritical), m_gpuCriticalThresholdC);
  hg.insert(QString::fromLatin1(kKeyCpuWarning), m_cpuWarningThresholdC);
  hg.insert(QString::fromLatin1(kKeyCpuCritical), m_cpuCriticalThresholdC);
  groups.insert(QString::fromLatin1(kSettingsGroup), hg);
  m_lastPersistenceOk =
      RoControl::PolicyStore::writeGroupsAtomically(policyFile, groups);
  return m_lastPersistenceOk;
}

void HealthGuard::updateGpuTemperature(int tempC, QDeadlineTimer deadline) {
  m_gpuTemperatureDeadline = deadline;
  m_currentGpuTempC = qMax(0, tempC);
  evaluateAlerts();
}

void HealthGuard::updateCpuTemperature(int tempC) {
  if (tempC <= 0) {
    return;
  }
  m_currentCpuTempC = tempC;
  evaluateAlerts();
}

void HealthGuard::evaluateAlerts() {
  const qint64 now = QDateTime::currentSecsSinceEpoch();

  if (m_gpuTemperatureDeadline.hasExpired() || m_currentGpuTempC == 0) {
    m_currentGpuTempC = 0;
    m_lastGpuAlertTime = 0;
    if (m_alertActive && m_lastAlertIsGpu) {
      clearAlert();
    }
  }

  // GPU check
  if (m_currentGpuTempC >= m_gpuCriticalThresholdC) {
    if (now - m_lastGpuAlertTime > kAlertCooldownSecs) {
      m_lastGpuAlertTime = now;
      m_lastAlertIsGpu = true;
      m_alertActive = true;
      m_lastAlertTitle = tr("GPU Critical Temperature Alert");
      m_lastAlertMessage =
          tr("GPU temperature reached %1°C (critical limit: %2°C). "
             "Cooling is throttled.")
              .arg(m_currentGpuTempC)
              .arg(m_gpuCriticalThresholdC);
      m_lastAlertSeverity = QStringLiteral("critical");
      emit alertActiveChanged();
      emit alertChanged();
      if (m_notificationsEnabled) {
        emit thermalAlertTriggered(m_lastAlertTitle, m_lastAlertMessage,
                                   m_lastAlertSeverity);
      }
    }
  } else if (m_currentGpuTempC >= m_gpuWarningThresholdC) {
    if (now - m_lastGpuAlertTime > kAlertCooldownSecs) {
      m_lastGpuAlertTime = now;
      m_lastAlertIsGpu = true;
      m_alertActive = true;
      m_lastAlertTitle = tr("GPU High Temperature Warning");
      m_lastAlertMessage = tr("GPU temperature is %1°C (warning limit: %2°C).")
                               .arg(m_currentGpuTempC)
                               .arg(m_gpuWarningThresholdC);
      m_lastAlertSeverity = QStringLiteral("warning");
      emit alertActiveChanged();
      emit alertChanged();
      if (m_notificationsEnabled) {
        emit thermalAlertTriggered(m_lastAlertTitle, m_lastAlertMessage,
                                   m_lastAlertSeverity);
      }
    }
  } else if (m_currentCpuTempC >= m_cpuCriticalThresholdC) {
    if (now - m_lastCpuAlertTime > kAlertCooldownSecs) {
      m_lastCpuAlertTime = now;
      m_lastAlertIsGpu = false;
      m_alertActive = true;
      m_lastAlertTitle = tr("CPU Critical Temperature Alert");
      m_lastAlertMessage =
          tr("CPU temperature reached %1°C (critical limit: %2°C).")
              .arg(m_currentCpuTempC)
              .arg(m_cpuCriticalThresholdC);
      m_lastAlertSeverity = QStringLiteral("critical");
      emit alertActiveChanged();
      emit alertChanged();
      if (m_notificationsEnabled) {
        emit thermalAlertTriggered(m_lastAlertTitle, m_lastAlertMessage,
                                   m_lastAlertSeverity);
      }
    }
  } else if (m_currentCpuTempC >= m_cpuWarningThresholdC) {
    if (now - m_lastCpuAlertTime > kAlertCooldownSecs) {
      m_lastCpuAlertTime = now;
      m_lastAlertIsGpu = false;
      m_alertActive = true;
      m_lastAlertTitle = tr("CPU High Temperature Warning");
      m_lastAlertMessage = tr("CPU temperature is %1°C (warning limit: %2°C).")
                               .arg(m_currentCpuTempC)
                               .arg(m_cpuWarningThresholdC);
      m_lastAlertSeverity = QStringLiteral("warning");
      emit alertActiveChanged();
      emit alertChanged();
      if (m_notificationsEnabled) {
        emit thermalAlertTriggered(m_lastAlertTitle, m_lastAlertMessage,
                                   m_lastAlertSeverity);
      }
    }
  } else if (m_alertActive &&
             m_currentGpuTempC < (m_gpuWarningThresholdC - 4) &&
             m_currentCpuTempC < (m_cpuWarningThresholdC - 4)) {
    clearAlert();
  }
}
