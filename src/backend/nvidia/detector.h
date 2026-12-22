#pragma once

#include <QObject>
#include <QString>

// NvidiaDetector inspects the local NVIDIA GPU and driver state.
class NvidiaDetector : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool gpuFound READ gpuFound NOTIFY infoChanged)
  Q_PROPERTY(QString gpuName READ gpuName NOTIFY infoChanged)
  Q_PROPERTY(
      QString displayAdapterName READ displayAdapterName NOTIFY infoChanged)
  Q_PROPERTY(QString driverVersion READ driverVersion NOTIFY infoChanged)
  Q_PROPERTY(bool driverPackageInstalled READ driverPackageInstalled NOTIFY
                 infoChanged)
  Q_PROPERTY(bool driverLoaded READ driverLoaded NOTIFY infoChanged)
  Q_PROPERTY(QString installedDriverSource READ installedDriverSource NOTIFY
                 infoChanged)
  Q_PROPERTY(QString installedDriverSourceLabel READ installedDriverSourceLabel
                 NOTIFY infoChanged)
  // Driver branch this system's NVIDIA GPU needs: "current", "580xx",
  // "470xx", "390xx", "unsupported" or "unknown".
  Q_PROPERTY(QString requiredBranch READ requiredBranch NOTIFY infoChanged)
  // Branch of the installed driver packages: empty when none is installed,
  // "mixed" when several kernel packages are.
  Q_PROPERTY(QString installedBranch READ installedBranch NOTIFY infoChanged)
  Q_PROPERTY(QString installedPackageVersion READ installedPackageVersion NOTIFY
                 infoChanged)
  // The kernel that starts next, and whether the installed driver version is
  // built for it or being built right now.
  Q_PROPERTY(QString bootKernel READ bootKernel NOTIFY infoChanged)
  Q_PROPERTY(bool kernelModuleBuilt READ kernelModuleBuilt NOTIFY infoChanged)
  Q_PROPERTY(
      bool kernelModuleBuilding READ kernelModuleBuilding NOTIFY infoChanged)
  // The driver was ready when the computer started, and still does not run.
  Q_PROPERTY(bool driverStartFailed READ driverStartFailed NOTIFY infoChanged)
  // Whether Secure Boot will accept the built module: "not_needed",
  // "enrolled", "pending_restart", "not_enrolled" or "unknown".
  Q_PROPERTY(
      QString secureBootKeyState READ secureBootKeyState NOTIFY infoChanged)
  Q_PROPERTY(bool secureBootEnabled READ secureBootEnabled NOTIFY infoChanged)
  Q_PROPERTY(bool secureBootKnown READ secureBootKnown NOTIFY infoChanged)
  Q_PROPERTY(QString sessionType READ sessionType NOTIFY infoChanged)
  Q_PROPERTY(bool waylandSession READ waylandSession NOTIFY infoChanged)
  Q_PROPERTY(QString activeDriver READ activeDriver NOTIFY infoChanged)
  Q_PROPERTY(
      QString verificationReport READ verificationReport NOTIFY infoChanged)

public:
  struct GpuInfo {
    bool found = false;
    QString name;
    QString displayAdapterName;
    QString driverVersion;
    QString vbiosVersion;
    bool driverPackageInstalled = false;
    bool driverLoaded = false;
    QString requiredBranch = QStringLiteral("unknown");
    QString installedBranch;
    QString installedPackageVersion;
    QString bootKernel;
    bool kernelModuleBuilt = false;
    bool kernelModuleBuilding = false;
    bool driverStartFailed = false;
    QString secureBootKeyState = QStringLiteral("unknown");
    bool openKernelModulesInstalled = false;
    bool closedSourceDriverInstalled = false;
    bool openSourceDriverInstalled = false;
    bool secureBootEnabled = false;
    bool secureBootKnown = false;
    QString sessionType;
  };

  explicit NvidiaDetector(QObject *parent = nullptr);

  bool gpuFound() const { return m_info.found; }
  QString gpuName() const;
  QString displayAdapterName() const;
  QString driverVersion() const { return m_info.driverVersion; }
  bool driverPackageInstalled() const { return m_info.driverPackageInstalled; }
  bool driverLoaded() const { return m_info.driverLoaded; }
  QString installedDriverSource() const;
  QString installedDriverSourceLabel() const;
  QString requiredBranch() const { return m_info.requiredBranch; }
  QString installedBranch() const { return m_info.installedBranch; }
  QString installedPackageVersion() const {
    return m_info.installedPackageVersion;
  }
  QString bootKernel() const { return m_info.bootKernel; }
  bool kernelModuleBuilt() const { return m_info.kernelModuleBuilt; }
  bool kernelModuleBuilding() const { return m_info.kernelModuleBuilding; }
  bool driverStartFailed() const { return m_info.driverStartFailed; }
  QString secureBootKeyState() const { return m_info.secureBootKeyState; }
  bool secureBootEnabled() const { return m_info.secureBootEnabled; }
  bool secureBootKnown() const { return m_info.secureBootKnown; }
  QString sessionType() const { return m_info.sessionType; }
  bool waylandSession() const {
    return m_info.sessionType.compare(QStringLiteral("wayland"),
                                      Qt::CaseInsensitive) == 0;
  }
  QString activeDriver() const;
  QString verificationReport() const;

  Q_INVOKABLE void refresh();

  void setDetectionResult(const GpuInfo &info);

  GpuInfo detect() const;
  bool hasNvidiaGpu() const;
  bool isDriverInstalled() const;
  QString installedDriverVersion() const;
  QString detectDriverPackageVersion() const;

  static QString cleanGpuName(const QString &rawName,
                              const QString &vendor = QString());
  static QString detectGpuNameFromProc();
  Q_INVOKABLE static QString localizeGpuName(const QString &rawName);

signals:
  void infoChanged();

private:
  QString detectGpuName() const;
  QString detectDisplayAdapterName() const;
  QString detectDriverVersion() const;
  bool detectDriverPackageInstalled() const;
  void detectModuleSource(GpuInfo &info) const;
  bool isModuleLoaded(const QString &moduleName) const;
  bool detectSecureBoot(bool *known = nullptr) const;
  bool detectSecureBootFromEfivars(bool *enabled, bool *known) const;

  GpuInfo m_info;
};
