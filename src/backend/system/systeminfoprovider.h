#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

class SystemInfoProvider : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool hardwareReady READ hardwareReady NOTIFY infoChanged)
  Q_PROPERTY(QString osName READ osName NOTIFY infoChanged)
  Q_PROPERTY(
      QString desktopEnvironment READ desktopEnvironment NOTIFY infoChanged)
  Q_PROPERTY(QVariantMap upgradePreview READ upgradePreview NOTIFY
                 upgradePreviewChanged)
  Q_PROPERTY(QVariantMap updates READ updates NOTIFY updatesChanged)
  Q_PROPERTY(QString selinuxMode READ selinuxMode NOTIFY infoChanged)
  Q_PROPERTY(QString kernelVersion READ kernelVersion NOTIFY infoChanged)
  Q_PROPERTY(QString cpuModel READ cpuModel NOTIFY infoChanged)
  Q_PROPERTY(QString deviceType READ deviceType NOTIFY infoChanged)
  Q_PROPERTY(QVariantMap executionEnvironment READ executionEnvironment NOTIFY
                 infoChanged)
  Q_PROPERTY(bool virtualMachine READ virtualMachine NOTIFY infoChanged)
  Q_PROPERTY(
      QString virtualizationType READ virtualizationType NOTIFY infoChanged)
  Q_PROPERTY(QString motherboardModel READ motherboardModel NOTIFY infoChanged)
  Q_PROPERTY(QString biosVersion READ biosVersion NOTIFY infoChanged)
  Q_PROPERTY(QString cudaVersion READ cudaVersion NOTIFY infoChanged)
  Q_PROPERTY(
      QString graphicsApiSummary READ graphicsApiSummary NOTIFY infoChanged)
  Q_PROPERTY(bool onBattery READ onBattery NOTIFY infoChanged)
  Q_PROPERTY(QString powerSource READ powerSource NOTIFY infoChanged)
  Q_PROPERTY(
      QString integratedGpuName READ integratedGpuName NOTIFY infoChanged)
  Q_PROPERTY(
      QString integratedGpuMemory READ integratedGpuMemory NOTIFY infoChanged)
  Q_PROPERTY(
      QString diagnosticReportFormat READ diagnosticReportFormat WRITE
          setDiagnosticReportFormat NOTIFY diagnosticReportPreferencesChanged)
  Q_PROPERTY(
      QString diagnosticReportDestination READ diagnosticReportDestination WRITE
          setDiagnosticReportDestination NOTIFY
              diagnosticReportPreferencesChanged)

public:
  explicit SystemInfoProvider(QObject *parent = nullptr,
                              bool deferHardware = false);

  bool hardwareReady() const { return m_staticHardwareLoaded; }

  QString osName() const { return m_hardware.osName; }
  QString desktopEnvironment() const { return m_hardware.desktopEnvironment; }
  QVariantMap upgradePreview() const { return m_upgradePreview; }
  QVariantMap updates() const { return m_updates; }
  QString selinuxMode() const { return m_selinuxMode; }
  QString kernelVersion() const { return m_hardware.kernelVersion; }
  QString cpuModel() const { return m_hardware.cpuModel; }
  QString motherboardModel() const { return m_hardware.motherboardModel; }
  QString biosVersion() const { return m_hardware.biosVersion; }
  QString cudaVersion() const { return m_hardware.cudaVersion; }
  QString graphicsApiSummary() const { return m_hardware.graphicsApiSummary; }
  QString deviceType() const { return m_hardware.deviceType; }
  QVariantMap executionEnvironment() const {
    return m_hardware.executionEnvironment;
  }
  bool virtualMachine() const {
    return !m_hardware.virtualizationType.isEmpty();
  }
  QString virtualizationType() const { return m_hardware.virtualizationType; }
  bool onBattery() const { return m_onBattery; }
  QString powerSource() const { return m_powerSource; }
  QString integratedGpuName() const {
    return localizeGpuName(m_hardware.integratedGpuName);
  }
  QString integratedGpuMemory() const { return m_hardware.integratedGpuMemory; }
  QString diagnosticReportFormat() const { return m_diagnosticReportFormat; }
  QString diagnosticReportDestination() const {
    return m_diagnosticReportDestination;
  }

  Q_INVOKABLE static QString localizeGpuName(const QString &rawName);

  Q_INVOKABLE void refresh();
  Q_INVOKABLE void checkUpdates(bool refreshMetadata);
  Q_INVOKABLE void previewUpgrade(bool refreshMetadata);
  Q_INVOKABLE void rescanHardware();
  Q_INVOKABLE void requestHardwareRescan();
  Q_INVOKABLE bool requestRestart();
  Q_INVOKABLE bool requestRebootToFirmware();
  Q_INVOKABLE bool copyToClipboard(const QString &text);
  Q_INVOKABLE void setDiagnosticReportFormat(const QString &format);
  Q_INVOKABLE void setDiagnosticReportDestination(const QString &destination);
  Q_INVOKABLE QString generateSystemReport(
      const QString &gpuName = QString(), const QString &driverVer = QString(),
      const QString &vramStr = QString(), const QString &ramStr = QString(),
      const QString &pcieStr = QString(), const QString &secureBoot = QString(),
      const QString &format = QStringLiteral("markdown"));

signals:
  void infoChanged();
  void hardwareRescanFinished();
  void updatesChanged();
  void upgradePreviewChanged();
  void diagnosticReportPreferencesChanged();

private:
  struct HardwareInfo {
    QString osName;
    QString desktopEnvironment;
    QString kernelVersion;
    QString cpuModel;
    QString motherboardModel;
    QString biosVersion;
    QString cudaVersion;
    QString graphicsApiSummary;
    QString deviceType;
    QVariantMap executionEnvironment;
    QString virtualizationType;
    QString integratedGpuName;
    QString integratedGpuMemory;
  };
  struct ProbeOnly {};
  explicit SystemInfoProvider(ProbeOnly);
  void requestHardwareInfo(bool rescan);

  HardwareInfo m_hardware;
  bool m_hardwareProbePending = false;
  bool m_rescanQueued = false;
  quint64 m_hardwareRevision = 0;
  QString detectOsName() const;
  QString detectKernelVersion() const;
  QString detectCpuModel() const;
  QString detectMotherboardModel() const;
  QString detectBiosVersion() const;
  QString detectCudaVersion() const;
  QString detectGraphicsApiSummary() const;
  QString detectDeviceType() const;
  QString detectDesktopEnvironment() const;
  QString detectVirtualizationType() const;
  QString detectIntegratedGpuName() const;
  QString detectIntegratedGpuMemory() const;
  bool detectOnBattery(QString *sourceLabel = nullptr) const;
  void initializeStaticInfo(bool includeGraphics = true);
  void collectGraphicsInfo();
  void loadDiagnosticReportPreferences();
  void saveDiagnosticReportPreferences() const;

  QString m_selinuxMode;
  QVariantMap m_updates;
  QVariantMap m_upgradePreview;
  bool m_onBattery = false;
  bool m_staticHardwareLoaded = false;
  QString m_powerSource;
  QString m_diagnosticReportFormat = QStringLiteral("markdown");
  QString m_diagnosticReportDestination = QStringLiteral("preview");
};
