#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QScopeGuard>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QStringList>
#include <QTextStream>
#include <QTranslator>
#include <QVariant>
#include <QtConcurrent>
#include <QtQuickControls2/QQuickStyle>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <functional>
#include <unistd.h>

#include <QMenu>
#include <QSystemTrayIcon>

#include "backend/ai/airuntimecenter.h"
#include "backend/drivers/drivercenter.h"
#include "backend/ecosystem/ecosystemcenter.h"
#include "backend/fan/fancontroller.h"
#include "backend/logs/journalprovider.h"
#include "backend/logs/logmanager.h"
#include "backend/monitor/cpumonitor.h"
#include "backend/monitor/devicemanagement.h"
#include "backend/monitor/diskmonitor.h"
#include "backend/monitor/gpumonitor.h"
#include "backend/monitor/networkmonitor.h"
#include "backend/monitor/processmonitor.h"
#include "backend/monitor/rammonitor.h"
#include "backend/nvidia/detector.h"
#include "backend/nvidia/installer.h"
#include "backend/nvidia/updater.h"
#include "backend/oem/oemcenter.h"
#include "backend/power/applicationprofilemanager.h"
#include "backend/power/powercontroller.h"
#include "backend/services/servicemanager.h"
#include "backend/system/controlclient.h"
#include "backend/system/controltypes.h"
#include "backend/system/dbusservice.h"
#include "backend/system/diagnosticscenter.h"
#include "backend/system/dnfmanager.h"
#include "backend/system/gamemodestatus.h"
#include "backend/system/guiinstance.h"
#include "backend/system/healthguard.h"
#include "backend/system/languagemanager.h"
#include "backend/system/policystore.h"
#include "backend/system/providercontract.h"
#include "backend/system/systeminfoprovider.h"
#include "backend/system/uipreferencesmanager.h"
#include "cli/cli.h"
#include "cli/clirunner.h"
#include "notifications/desktopnotifier.h"

namespace {

volatile std::sig_atomic_t daemonStopFd = -1;

void requestDaemonStop(int) {
  const int savedErrno = errno;
  const int fd = daemonStopFd;
  if (fd >= 0) {
    const char event = 1;
    // A full pipe already has a stop notification pending.
    const auto written = ::write(fd, &event, sizeof(event));
    Q_UNUSED(written);
  }
  errno = savedErrno;
}

void configureGuiGraphicsEnvironment() {
#if defined(Q_OS_LINUX)
  // ro-Control is a driver management tool, not a GPU-accelerated UI. Using
  // Qt Quick's software renderer on Linux avoids EGL/DRI startup warnings and
  // keeps the app usable while the graphics driver stack is broken or changing.
  if (qEnvironmentVariableIsEmpty("RO_CONTROL_USE_HARDWARE_RENDER")) {
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
      qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("wayland"));
    }
    qputenv("QT_QUICK_BACKEND", QByteArrayLiteral("software"));
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    return;
  }

  // Keep an explicit escape hatch for hosts that still need software rendering.
  if (!qEnvironmentVariableIsEmpty("RO_CONTROL_FORCE_SOFTWARE_RENDER")) {
    qputenv("QT_QUICK_BACKEND", QByteArrayLiteral("software"));
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
  }
#endif
}

class WindowCloseQuitFilter final : public QObject {
public:
  explicit WindowCloseQuitFilter(QWindow *window)
      : QObject(window), m_window(window) {}

protected:
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (watched == m_window && event->type() == QEvent::Close) {
      QTimer::singleShot(0, m_window, [window = m_window] {
        if (!window->isVisible())
          QCoreApplication::quit();
      });
    }
    return QObject::eventFilter(watched, event);
  }

private:
  QWindow *m_window = nullptr;
};

// Qt may append applicationDisplayName to window titles. Translator changes
// send LanguageChange synchronously, before QML retranslation, so updating the
// display name here keeps it on the same language as the QML window title.
class DisplayNameTranslator final : public QObject {
public:
  explicit DisplayNameTranslator(const char *sourceText,
                                 QObject *parent = nullptr)
      : QObject(parent), m_sourceText(sourceText) {
    apply();
  }

  void apply() const {
    QGuiApplication::setApplicationDisplayName(
        QCoreApplication::translate("Main", m_sourceText));
  }

protected:
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (event->type() == QEvent::LanguageChange)
      apply();
    return QObject::eventFilter(watched, event);
  }

private:
  const char *m_sourceText = nullptr;
};

} // namespace

int main(int argc, char *argv[]) {
  constexpr auto kApplicationName = "ro-control";
  // The user-visible name is functional and follows the system language.
  // kApplicationName keeps the settings paths and application identity.
  constexpr auto kDisplayName = QT_TRANSLATE_NOOP("Main", "Hardware Center");
  constexpr auto kApplicationVersion = RO_CONTROL_APP_VERSION;
  const QString applicationDescription =
      QStringLiteral("ro-Control GPU driver manager and diagnostics CLI.");

  QStringList arguments;
  arguments.reserve(argc);
  for (int i = 0; i < argc; ++i) {
    arguments << QString::fromLocal8Bit(argv[i]);
  }

  const auto command = RoControlCli::parseArguments(
      arguments, QString::fromLatin1(kApplicationName),
      QString::fromLatin1(kApplicationVersion), applicationDescription);

  QTextStream out(stdout);
  QTextStream err(stderr);

  if (command.action == RoControlCli::CommandAction::PrintHelp ||
      command.action == RoControlCli::CommandAction::PrintVersion) {
    out << command.payload;
    if (!command.payload.endsWith(QLatin1Char('\n'))) {
      out << Qt::endl;
    }
    return 0;
  }

  if (command.action == RoControlCli::CommandAction::Invalid) {
    err << command.payload << Qt::endl;
    err << "Run `ro-control --help` for usage." << Qt::endl;
    return 2;
  }

  if (command.action == RoControlCli::CommandAction::RunDaemon) {
    QCoreApplication daemonApp(argc, argv);
    daemonApp.setApplicationName(QString::fromLatin1(kApplicationName));
    daemonApp.setApplicationVersion(QString::fromLatin1(kApplicationVersion));

    int stopPipe[2];
    if (::pipe2(stopPipe, O_NONBLOCK | O_CLOEXEC) != 0) {
      err << "Failed to initialize daemon shutdown notification." << Qt::endl;
      return 1;
    }
    const auto closeStopPipe = qScopeGuard([&] {
      daemonStopFd = -1;
      ::close(stopPipe[0]);
      ::close(stopPipe[1]);
    });
    struct sigaction stopAction{};
    struct sigaction previousAction{};
    stopAction.sa_handler = requestDaemonStop;
    ::sigemptyset(&stopAction.sa_mask);
    daemonStopFd = stopPipe[1];
    if (::sigaction(SIGTERM, &stopAction, &previousAction) != 0) {
      err << "Failed to install daemon shutdown handler." << Qt::endl;
      return 1;
    }
    const auto restoreStopAction =
        qScopeGuard([&] { ::sigaction(SIGTERM, &previousAction, nullptr); });
    QSocketNotifier stopNotifier(stopPipe[0], QSocketNotifier::Read);
    QObject::connect(&stopNotifier, &QSocketNotifier::activated, &daemonApp,
                     [&] {
                       stopNotifier.setEnabled(false);
                       daemonApp.quit();
                     });

    const QString legacyConfigPath =
        qEnvironmentVariable("RO_CONTROL_LEGACY_CONFIG_FILE").trimmed();
    if (!legacyConfigPath.isEmpty()) {
      RoControl::PolicyStore policyStore;
      policyStore.migrateFromLegacyFile(legacyConfigPath);
    }

    CpuMonitor cpuMonitor;
    const bool captureSamplingReceipt =
        qEnvironmentVariableIntValue("RO_CONTROL_TEST_THERMAL_RECEIPT") == 1;
    GpuMonitor gpuMonitor(nullptr, true, captureSamplingReceipt);
    gpuMonitor.setUpdateInterval(250);
    RamMonitor ramMonitor;
    DiskMonitor diskMonitor;
    NetworkMonitor networkMonitor;
    FanController fanController;
    PowerController powerController;
    HealthGuard healthGuard;

    // Keep thermal, fan, power, and HealthGuard monitors at full cadence.
    // RAM, disk, and network are refreshed on-demand (with 1s TTL) when
    // D-Bus clients query GetTelemetry(), eliminating idle daemon polling.
    ramMonitor.stop();
    diskMonitor.stop();
    networkMonitor.stop();

    const auto updateCpuTemperature = [&] {
      fanController.updateCpuTemperature(cpuMonitor.temperatureC());
      healthGuard.updateCpuTemperature(cpuMonitor.temperatureC());
    };
    QObject::connect(&cpuMonitor, &CpuMonitor::temperatureCChanged,
                     &fanController, updateCpuTemperature);
    QObject::connect(
        &gpuMonitor, &GpuMonitor::powerDrawWChanged, &powerController,
        [&]() { powerController.updatePowerDraw(gpuMonitor.powerDrawW()); });
    const bool forceSystem = (command.payload == QStringLiteral("system"));
    const bool forceSession = (command.payload == QStringLiteral("session"));

    RoControlDBusService dbusService(&daemonApp, &cpuMonitor, &gpuMonitor,
                                     &ramMonitor, &diskMonitor, &networkMonitor,
                                     &fanController, &powerController,
                                     &healthGuard, forceSystem, forceSession);

    if (!dbusService.isRegistered()) {
      err << "Failed to start ro-Control daemon: " << dbusService.lastError()
          << Qt::endl;
      return 1;
    }

    // The monitor took its first sample before it was connected.
    updateCpuTemperature();

    out << "ro-Control daemon active. D-Bus service: "
        << dbusService.serviceName() << " (Control1 + legacy compatibility)"
        << Qt::endl;
    const auto exitCode = daemonApp.exec();
    gpuMonitor.writeSamplingReceipt(out);
    return exitCode;
  }

  if (command.action == RoControlCli::CommandAction::RestoreFans) {
    QCoreApplication app(argc, argv);
    app.setApplicationName(QString::fromLatin1(kApplicationName));
    FanController::restoreFansOfEndedService();
    return 0;
  }

  if (command.action == RoControlCli::CommandAction::RunSessionBridge) {
    QCoreApplication bridgeApp(argc, argv);
    bridgeApp.setApplicationName(QString::fromLatin1(kApplicationName));
    bridgeApp.setApplicationVersion(QString::fromLatin1(kApplicationVersion));

    RoControl::ControlClient systemClient(&bridgeApp);
    RoControlSessionBridge sessionBridge(&systemClient, &bridgeApp);
    if (!sessionBridge.isRegistered()) {
      err << "Failed to start ro-Control session bridge: "
          << sessionBridge.lastError() << Qt::endl;
      return 1;
    }

    out << "ro-Control session bridge active." << Qt::endl;
    return bridgeApp.exec();
  }

  if (command.action != RoControlCli::CommandAction::LaunchGui) {
    QCoreApplication cliApp(argc, argv);
    cliApp.setApplicationName(QString::fromLatin1(kApplicationName));
    cliApp.setApplicationVersion(QString::fromLatin1(kApplicationVersion));

    const auto result = RoControlCli::executeCliCommand(
        command, cliApp.applicationName(), cliApp.applicationVersion());
    if (!result.stdoutText.isEmpty()) {
      out << result.stdoutText;
      if (!result.stdoutText.endsWith(QLatin1Char('\n'))) {
        out << Qt::endl;
      }
    }
    if (!result.stderrText.isEmpty()) {
      err << result.stderrText;
      if (!result.stderrText.endsWith(QLatin1Char('\n'))) {
        err << Qt::endl;
      }
    }
    return result.exitCode;
  }

  configureGuiGraphicsEnvironment();

  if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
    QQuickStyle::setStyle(QStringLiteral("Basic"));
  }

  // Set these before QApplication construction so Qt's portal services register
  // the correct application ID before any platform theme portal calls.
  QCoreApplication::setApplicationName(QString::fromLatin1(kApplicationName));
  QGuiApplication::setApplicationDisplayName(QString::fromUtf8(kDisplayName));
  QCoreApplication::setApplicationVersion(
      QString::fromLatin1(kApplicationVersion));
  QCoreApplication::setOrganizationName(QStringLiteral("Project-Ro-ASD"));
  QCoreApplication::setOrganizationDomain(
      QStringLiteral("github.com/Project-Ro-ASD"));
  // Links notifications and the Wayland window to the .desktop entry when the
  // desktop entry is actually installed/discoverable. Development builds that
  // run before installing the entry should not fail host portal registration.
  const QString desktopFileId =
      QStringLiteral("io.github.projectroasd.rocontrol");
  if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation,
                              desktopFileId + QStringLiteral(".desktop"))
           .isEmpty()) {
    QGuiApplication::setDesktopFileName(desktopFileId);
  }

  QApplication app(argc, argv);

  app.setWindowIcon(QIcon::fromTheme(
      "ro-control", QIcon(":/qt/qml/rocontrol/assets/ro-control-logo.svg")));

  QString instanceDirectory =
      QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  if (instanceDirectory.isEmpty())
    instanceDirectory =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
  GuiInstance guiInstance(
      QDir(instanceDirectory).filePath(QStringLiteral("ro-control-instance")));
  const auto instanceResult = guiInstance.start();
  if (instanceResult == GuiInstance::Result::ActivatedExisting)
    return 0;
  if (instanceResult == GuiInstance::Result::Error) {
    err << guiInstance.errorString() << Qt::endl;
    return 1;
  }

  QTranslator translator;
  NvidiaDetector detector;
  NvidiaInstaller installer;
  NvidiaUpdater updater;
  RoControl::DriverCenter driverCenter;
  driverCenter.attachNvidiaBackends(&detector, &installer, &updater);
  RoControl::OemCenter oemCenter;
  RoControl::EcosystemCenter ecosystemCenter;
  ecosystemCenter.attachCenters(&driverCenter, &oemCenter);
  RoControl::AiRuntimeCenter aiRuntimeCenter;
  CpuMonitor cpuMonitor(nullptr, true);
  GpuMonitor gpuMonitor(nullptr, false);
  RamMonitor ramMonitor;
  ProcessMonitor processMonitor(nullptr, false);
  DiskMonitor diskMonitor(nullptr, true);
  NetworkMonitor networkMonitor;
  DeviceManagement deviceManagement;
  RoControl::ServiceManager serviceManager;
  RoControl::LogManager logManager;
  processMonitor.attachSystemdProvider(serviceManager.provider());
  RoControl::ControlClient controlClient(
      &app, false, false, RoControl::ControlClient::ConnectionMode::Managed);
  FanController fanController(nullptr, &controlClient);
  // Quitting during a fan test must not leave the fan at the test speed.
  QObject::connect(&app, &QCoreApplication::aboutToQuit, &fanController, [&] {
    fanController.restoreFanControlForFan(fanController.primaryDeviceId());
  });
  PowerController powerController(nullptr, &controlClient);
  HealthGuard healthGuard;
  SystemInfoProvider systemInfo(nullptr, true);
  RoControl::GameModeStatus gameModeStatus;
  RoControl::GameModeStatus processGameModeStatus;
  RoControl::ApplicationProfileManager appProfileManager;

  QObject::connect(
      &gpuMonitor, &GpuMonitor::thermalSampleChanged, &healthGuard, [&]() {
        const auto sample = gpuMonitor.thermalSample();
        healthGuard.updateGpuTemperature(
            sample.isValid() ? sample.temperatureC : 0, sample.deadline);
      });

  QObject::connect(
      &cpuMonitor, &CpuMonitor::temperatureCChanged, &healthGuard,
      [&]() { healthGuard.updateCpuTemperature(cpuMonitor.temperatureC()); });

  RoControl::DiagnosticsCenter diagnostics;
  const auto updateCpuHealth = [&] {
    diagnostics.cpu(cpuMonitor.metrics(), healthGuard.cpuWarningThresholdC(),
                    healthGuard.cpuCriticalThresholdC(),
                    cpuMonitor.updateInterval());
    diagnostics.battery(cpuMonitor.batteryMetrics());
  };
  QObject::connect(&cpuMonitor, &CpuMonitor::metricsChanged, &diagnostics,
                   updateCpuHealth);
  QObject::connect(&healthGuard, &HealthGuard::thresholdsChanged, &diagnostics,
                   updateCpuHealth);
  updateCpuHealth();

  const auto updateGpuHealth = [&] {
    const auto metrics = gpuMonitor.metrics();
    QList<RoControl::ProviderDescriptor> descriptors;
    const auto devices = gpuMonitor.monitoringDevices();
    for (const auto &item : devices) {
      const auto id = item.toMap().value("uuid").toString();
      descriptors.append(RoControl::ProviderRegistry::describeGpuSample(
          gpuMonitor.monitoringMetrics(id)));
    }
    if (devices.isEmpty() && metrics.contains("providerId"))
      descriptors.append(
          RoControl::ProviderRegistry::describeGpuSample(metrics));
    diagnostics.gpu(descriptors,
                    !devices.isEmpty() || !descriptors.isEmpty() ||
                        gpuMonitor.inventoryObserved(),
                    gpuMonitor.updateInterval());
    diagnostics.gpuPolicy(metrics, healthGuard.gpuWarningThresholdC(),
                          healthGuard.gpuCriticalThresholdC(),
                          gpuMonitor.updateInterval());
    diagnostics.gpuTiming(gpuMonitor.samplingDiagnostics());
  };
  QObject::connect(&gpuMonitor, &GpuMonitor::metricsChanged, &diagnostics,
                   updateGpuHealth);
  QObject::connect(&healthGuard, &HealthGuard::thresholdsChanged, &diagnostics,
                   updateGpuHealth);
  updateGpuHealth();

  const auto updateMemoryHealth = [&] {
    diagnostics.memory(ramMonitor.metrics(), ramMonitor.updateInterval());
  };
  const auto updateDiskHealth = [&] {
    diagnostics.storage(diskMonitor.metrics(), diskMonitor.diskStats(),
                        diskMonitor.updateInterval());
  };
  const auto updateNetworkHealth = [&] {
    diagnostics.network(networkMonitor.metrics(), networkMonitor.interfaces(),
                        networkMonitor.updateInterval());
  };
  QObject::connect(&ramMonitor, &RamMonitor::metricsChanged, &diagnostics,
                   updateMemoryHealth);
  QObject::connect(&diskMonitor, &DiskMonitor::diskStatsChanged, &diagnostics,
                   updateDiskHealth);
  QObject::connect(&networkMonitor, &NetworkMonitor::networkStatsChanged,
                   &diagnostics, updateNetworkHealth);
  updateMemoryHealth();
  updateDiskHealth();
  updateNetworkHealth();
  QObject::connect(&deviceManagement, &DeviceManagement::powerChanged,
                   &diagnostics,
                   [&] { diagnostics.powerProfile(deviceManagement.power()); });
  const auto updatePerformanceDiagnostics = [&] {
    diagnostics.performanceManagement(appProfileManager.diagnosticSnapshot(),
                                      gameModeStatus.state());
  };
  QObject::connect(&appProfileManager,
                   &RoControl::ApplicationProfileManager::diagnosticsUpdated,
                   &diagnostics, updatePerformanceDiagnostics);
  QObject::connect(&gameModeStatus, &RoControl::GameModeStatus::stateChanged,
                   &diagnostics, updatePerformanceDiagnostics);
  const auto syncThermalSafetyToProfiles = [&] {
    const auto gpuSample = gpuMonitor.thermalSample();
    const bool gpuCritical =
        gpuSample.isValid() &&
        gpuSample.temperatureC >= healthGuard.gpuCriticalThresholdC();
    const bool cpuCritical =
        cpuMonitor.temperatureC() > 0 &&
        cpuMonitor.temperatureC() >= healthGuard.cpuCriticalThresholdC();
    appProfileManager.setThermalSafetyActive(
        fanController.safetyOverrideActive() || gpuCritical || cpuCritical);
  };
  QObject::connect(&fanController, &FanController::safetyOverrideActiveChanged,
                   &appProfileManager, syncThermalSafetyToProfiles);
  QObject::connect(&gpuMonitor, &GpuMonitor::thermalSampleChanged,
                   &appProfileManager, syncThermalSafetyToProfiles);
  QObject::connect(&cpuMonitor, &CpuMonitor::temperatureCChanged,
                   &appProfileManager, syncThermalSafetyToProfiles);
  QObject::connect(&healthGuard, &HealthGuard::thresholdsChanged,
                   &appProfileManager, syncThermalSafetyToProfiles);
  QObject::connect(
      &systemInfo, &SystemInfoProvider::infoChanged, &appProfileManager,
      [&] { appProfileManager.setOnBattery(systemInfo.onBattery()); });
  appProfileManager.setOnBattery(systemInfo.onBattery());
  QObject::connect(&processMonitor, &ProcessMonitor::processesChanged,
                   &appProfileManager, [&] {
                     if (processMonitor.scanCompleted())
                       appProfileManager.updateProcessInventory(
                           processMonitor.allProcesses());
                   });
  QObject::connect(&deviceManagement, &DeviceManagement::storageChanged,
                   &diagnostics,
                   [&] { diagnostics.smart(deviceManagement.storage()); });

  const auto updatePlatformDiagnostics = [&] {
    diagnostics.platform(systemInfo.executionEnvironment());
  };
  QObject::connect(&systemInfo, &SystemInfoProvider::infoChanged, &diagnostics,
                   updatePlatformDiagnostics);
  updatePlatformDiagnostics();
  QObject::connect(&serviceManager,
                   &RoControl::ServiceManager::diagnosticSnapshot, &diagnostics,
                   &RoControl::DiagnosticsCenter::services);
  QObject::connect(serviceManager.provider(),
                   &RoControl::SystemdProvider::connectionStateChanged,
                   &diagnostics,
                   [&](RoControl::ServiceScope scope, bool connected) {
                     if (!connected)
                       diagnostics.serviceDisconnected(
                           RoControl::serviceScopeToString(scope));
                   });
  QObject::connect(
      serviceManager.provider(),
      &RoControl::SystemdProvider::serviceActionFinished, &diagnostics,
      [&](const QString &id, const QString &action, const QString &result,
          const QString &,
          const QString &) { diagnostics.serviceAction(id, action, result); });
  const auto updateCompatibility = [&] {
    diagnostics.compatibility(driverCenter.compatibility(),
                              driverCenter.gpus());
    int unbound = 0;
    int unverified = 0;
    for (const auto &device : driverCenter.deviceInventory()) {
      const auto assessment = device.toMap().value("stateAssessment").toMap();
      unbound += !assessment.value("driverBoundToDevice").toBool();
      unverified += !assessment.value("driverVersionVerified").toBool();
    }
    const auto history = driverCenter.transactionHistory();
    const auto lastStatus =
        history.isEmpty() ? QString()
                          : history.first().toMap().value("status").toString();
    diagnostics.driverEvidence(
        driverCenter.firmware(),
        {{"deviceInventoryCount", driverCenter.deviceInventoryCount()},
         {"unboundDevices", unbound},
         {"unverifiedVersions", unverified},
         {"updateDataStale", driverCenter.updateDataStale()},
         {"postRebootVerificationPending",
          driverCenter.postRebootVerificationPending()},
         {"recentTransactionFailed",
          lastStatus == "failed" || lastStatus == "partial_failure"}});
  };
  QObject::connect(&driverCenter, &RoControl::DriverCenter::snapshotChanged,
                   &diagnostics, updateCompatibility);
  QObject::connect(&driverCenter, &RoControl::DriverCenter::historyChanged,
                   &diagnostics, updateCompatibility);
  updateCompatibility();
  const auto updateEcosystem = [&] {
    diagnostics.ecosystem(
        ecosystemCenter.components(), aiRuntimeCenter.sentinelConnection(),
        oemCenter.activeProvider().value("status").toString());
  };
  QObject::connect(&ecosystemCenter,
                   &RoControl::EcosystemCenter::snapshotChanged, &diagnostics,
                   updateEcosystem);
  QObject::connect(&aiRuntimeCenter,
                   &RoControl::AiRuntimeCenter::snapshotChanged, &diagnostics,
                   updateEcosystem);
  QObject::connect(&oemCenter, &RoControl::OemCenter::snapshotChanged,
                   &diagnostics, updateEcosystem);
  updateEcosystem();

  bool fanStatusObserved = false;
  const auto updateCooling = [&] {
    diagnostics.cooling(
        controlClient.isServiceAvailable(), fanStatusObserved,
        fanController.safetyOverrideActive(), fanController.controlSupported(),
        powerController.controlSupported(), fanController.primaryDeviceId());
  };
  QObject::connect(&fanController, &FanController::safetyOverrideActiveChanged,
                   &diagnostics, updateCooling);
  QObject::connect(&fanController, &FanController::controlSupportedChanged,
                   &diagnostics, updateCooling);
  QObject::connect(&powerController, &PowerController::controlSupportedChanged,
                   &diagnostics, updateCooling);
  QObject::connect(&controlClient,
                   &RoControl::ControlClient::serviceAvailableChanged,
                   &diagnostics, [&](bool connected) {
                     if (!connected) {
                       fanStatusObserved = false;
                       updateCooling();
                     }
                   });
  const auto updateConnection = [&] {
    diagnostics.connection(controlClient.isServiceAvailable(),
                           controlClient.connectionState());
  };
  QObject::connect(&controlClient,
                   &RoControl::ControlClient::connectionStateChanged,
                   &diagnostics, updateConnection);
  updateConnection();
  updateCooling();
  QObject::connect(
      &controlClient, &RoControl::ControlClient::requestCompleted, &diagnostics,
      [&](const QString &method, const RoControl::ControlResult &result) {
        if (method == "GetFanStatus") {
          fanStatusObserved =
              result.isOk() && result.data.contains("safetyOverrideActive");
          const auto timing =
              result.data.value("samplingDiagnostics").toObject();
          if (!timing.isEmpty())
            diagnostics.gpuTiming(timing.toVariantMap());
          // The controller applies this result in its own callback.
          QTimer::singleShot(0, &diagnostics, updateCooling);
        }
        if (!method.startsWith("Get"))
          diagnostics.controlResult(result);
      });
  QObject::connect(&controlClient, &RoControl::ControlClient::fanStateChanged,
                   &diagnostics,
                   [&](const QString &, const QJsonObject &state) {
                     if (state.contains("safetyOverrideActive")) {
                       fanStatusObserved = true;
                       updateCooling();
                     }
                   });
  QObject::connect(&diagnostics, &RoControl::DiagnosticsCenter::auditRequested,
                   &controlClient,
                   &RoControl::ControlClient::requestAuditSummary);
  QObject::connect(
      &controlClient, &RoControl::ControlClient::auditSummaryReceived,
      &diagnostics,
      [&](const auto &result) { diagnostics.controlResult(result, true); });
  QFutureWatcher<QVariantMap> kernelHealth;
  QObject::connect(
      &kernelHealth, &QFutureWatcher<QVariantMap>::finished, &diagnostics, [&] {
        const auto result = kernelHealth.result();
        diagnostics.kernelJournal(result.value("state").toString(),
                                  result.value("kernelErrors").toInt(),
                                  result.value("oomKills").toInt(),
                                  result.value("capturedAtUtcMs").toLongLong());
      });
  QObject::connect(&diagnostics,
                   &RoControl::DiagnosticsCenter::refreshRequested,
                   &diagnostics, [&] {
                     serviceManager.refreshDiagnostics();
                     fanController.refresh();
                     if (!kernelHealth.isRunning())
                       kernelHealth.setFuture(QtConcurrent::run(
                           &RoControl::JournalProvider::kernelHealthSummary));
                   });

  bool deferredDiscoveryStarted = false;
  const auto startDeferredBackgroundDiscovery = [&]() {
    if (deferredDiscoveryStarted)
      return;
    deferredDiscoveryStarted = true;
    oemCenter.refreshAsync(false);
    ecosystemCenter.refreshAsync(false);
    auto *detectionWatcher = new QFutureWatcher<NvidiaDetector::GpuInfo>(&app);
    QObject::connect(
        detectionWatcher, &QFutureWatcher<NvidiaDetector::GpuInfo>::finished,
        detectionWatcher, [&detector, &driverCenter, detectionWatcher]() {
          detector.setDetectionResult(detectionWatcher->result());
          driverCenter.refreshInventory(false);
          detectionWatcher->deleteLater();
        });
    detectionWatcher->setFuture(QtConcurrent::run([] {
      NvidiaDetector startupDetector;
      return startupDetector.detect();
    }));
  };

  UiPreferencesManager uiPreferencesManager;
  QQmlApplicationEngine engine;
  DisplayNameTranslator displayNameTranslator(kDisplayName);
  app.installEventFilter(&displayNameTranslator);
  LanguageManager languageManager(&app, &engine, &translator);

  const auto syncProcessPreferences = [&] {
    processMonitor.setSortMode(uiPreferencesManager.processSortMode());
    processMonitor.setUserFilter(uiPreferencesManager.processUserFilter());
  };
  syncProcessPreferences();
  QObject::connect(&uiPreferencesManager,
                   &UiPreferencesManager::monitoringPreferencesChanged,
                   &processMonitor, syncProcessPreferences);

  // Apply persisted monitor refresh preferences at startup and keep the live
  // monitors in sync when the user changes them at runtime.
  auto applyMonitorRefreshInterval = [&](int intervalMs) {
    cpuMonitor.setUpdateInterval(intervalMs);
    gpuMonitor.setUpdateInterval(intervalMs);
    ramMonitor.setUpdateInterval(intervalMs);
    diskMonitor.setUpdateInterval(intervalMs);
    networkMonitor.setUpdateInterval(intervalMs);
  };
  applyMonitorRefreshInterval(uiPreferencesManager.monitorRefreshInterval());
  processMonitor.setUpdateInterval(
      uiPreferencesManager.processRefreshInterval());
  QObject::connect(&uiPreferencesManager,
                   &UiPreferencesManager::monitorRefreshIntervalChanged,
                   &uiPreferencesManager, [&]() {
                     applyMonitorRefreshInterval(
                         uiPreferencesManager.monitorRefreshInterval());
                   });
  QObject::connect(&uiPreferencesManager,
                   &UiPreferencesManager::processRefreshIntervalChanged,
                   &uiPreferencesManager, [&]() {
                     processMonitor.setUpdateInterval(
                         uiPreferencesManager.processRefreshInterval());
                   });

  QMenu trayMenu;
  QSystemTrayIcon trayIcon(
      QIcon::fromTheme(
          QStringLiteral("ro-control-symbolic"),
          QIcon::fromTheme(
              QStringLiteral("ro-control"),
              QIcon(QStringLiteral(
                  ":/qt/qml/rocontrol/assets/ro-control-logo.svg")))),
      &app);

  auto *openAction = trayMenu.addAction(
      QIcon::fromTheme(QStringLiteral("window-restore")), QString());
  QObject::connect(openAction, &QAction::triggered, &guiInstance,
                   &GuiInstance::activateWindow);
  trayMenu.addSeparator();

  const auto addRoute = [&](const QString &icon, const QString &page) {
    auto *action = trayMenu.addAction(QIcon::fromTheme(icon), QString());
    QObject::connect(action, &QAction::triggered, &engine, [&, page] {
      const auto roots = engine.rootObjects();
      if (!roots.isEmpty())
        roots.constFirst()->setProperty("requestedPageId", page);
      guiInstance.activateWindow();
    });
    return action;
  };
  auto *healthAction = addRoute(QStringLiteral("speedometer-symbolic"),
                                QStringLiteral("diagnostics"));
  auto *monitorAction =
      addRoute(QStringLiteral("view-process-all"), QStringLiteral("monitor"));
  auto *telemetryAction = addRoute(QStringLiteral("office-chart-line"),
                                   QStringLiteral("telemetry"));
  auto *coolingAction = addRoute(QStringLiteral("weather-clear-wind-symbolic"),
                                 QStringLiteral("cooling"));
  auto *powerAction =
      addRoute(QStringLiteral("system-shutdown"), QStringLiteral("power"));
  trayMenu.addSeparator();
  auto *settingsAction =
      addRoute(QStringLiteral("configure"), QStringLiteral("settings"));
  auto *quitAction = trayMenu.addAction(
      QIcon::fromTheme(QStringLiteral("application-exit")), QString());
  QObject::connect(quitAction, &QAction::triggered, &app, &QApplication::quit);

  const auto updateTrayTooltip = [&] {
    const auto state = controlClient.connectionState();
    QString status;
    if (state == QStringLiteral("connected"))
      status = QCoreApplication::translate("Main", "Control1 connected");
    else if (state == QStringLiteral("disconnected"))
      status = QCoreApplication::translate("Main", "Control1 connection lost");
    else if (state == QStringLiteral("reconnecting"))
      status = QCoreApplication::translate("Main", "Reconnecting to Control1");
    else if (state == QStringLiteral("connecting") ||
             state == QStringLiteral("unknown"))
      status = QCoreApplication::translate("Main", "Control1 status unknown");
    else
      status = QCoreApplication::translate("Main", "Control1 unavailable");
    trayIcon.setToolTip(QCoreApplication::translate("Main", kDisplayName) +
                        QLatin1Char('\n') + status);
  };
  const auto retranslateTray = [&] {
    openAction->setText(
        QCoreApplication::translate("Main", "Open Hardware Center"));
    healthAction->setText(QCoreApplication::translate("Main", "System Health"));
    monitorAction->setText(
        QCoreApplication::translate("Main", "System Monitor"));
    telemetryAction->setText(
        QCoreApplication::translate("Main", "Live Telemetry"));
    coolingAction->setText(QCoreApplication::translate("Main", "Cooling"));
    powerAction->setText(QCoreApplication::translate("Main", "Power"));
    settingsAction->setText(QCoreApplication::translate("Main", "Settings"));
    quitAction->setText(QCoreApplication::translate("Main", "Quit"));
    updateTrayTooltip();
  };
  QObject::connect(&languageManager, &LanguageManager::currentLanguageChanged,
                   &trayMenu, retranslateTray);
  QObject::connect(&controlClient,
                   &RoControl::ControlClient::connectionStateChanged, &trayIcon,
                   updateTrayTooltip);
  retranslateTray();
  trayIcon.setContextMenu(&trayMenu);

  QObject::connect(&trayIcon, &QSystemTrayIcon::activated, &guiInstance,
                   [&guiInstance](QSystemTrayIcon::ActivationReason reason) {
                     if (reason == QSystemTrayIcon::Trigger ||
                         reason == QSystemTrayIcon::DoubleClick)
                       guiInstance.activateWindow();
                   });

  // Thermal alerts go through the desktop notification server (KNotification),
  // not QSystemTrayIcon::showMessage: they keep the app identity, can be
  // configured per event and critical alerts stay until dismissed.
  DesktopNotifier desktopNotifier;
  QObject::connect(&desktopNotifier, &DesktopNotifier::activateRequested,
                   [&guiInstance]() { guiInstance.activateWindow(); });

  QObject::connect(
      &controlClient, &RoControl::ControlClient::desktopThermalAlertReceived,
      &desktopNotifier,
      [&](const QString &source, int temperatureC, int thresholdC,
          const QString &severity) {
        desktopNotifier.thermalAlert(
            source,
            QCoreApplication::translate("Main", "%1°C (threshold: %2°C)")
                .arg(temperatureC)
                .arg(thresholdC),
            severity);
      });

  QObject::connect(&healthGuard, &HealthGuard::thermalAlertTriggered,
                   &desktopNotifier, &DesktopNotifier::thermalAlert);

  trayIcon.show();

  updater.setTransactionManager(installer.transactionManager());

  QVariantMap initialProperties;
  initialProperties.insert(QStringLiteral("nvidiaDetector"),
                           QVariant::fromValue(&detector));
  initialProperties.insert(QStringLiteral("nvidiaInstaller"),
                           QVariant::fromValue(&installer));
  initialProperties.insert(QStringLiteral("nvidiaUpdater"),
                           QVariant::fromValue(&updater));
  initialProperties.insert(QStringLiteral("driverCenter"),
                           QVariant::fromValue(&driverCenter));
  initialProperties.insert(QStringLiteral("oemCenter"),
                           QVariant::fromValue(&oemCenter));
  initialProperties.insert(QStringLiteral("ecosystemCenter"),
                           QVariant::fromValue(&ecosystemCenter));
  aiRuntimeCenter.attachMonitors(&cpuMonitor, &gpuMonitor, &ramMonitor,
                                 &driverCenter, &ecosystemCenter);
  initialProperties.insert(QStringLiteral("aiRuntimeCenter"),
                           QVariant::fromValue(&aiRuntimeCenter));
  initialProperties.insert(QStringLiteral("cpuMonitor"),
                           QVariant::fromValue(&cpuMonitor));
  initialProperties.insert(QStringLiteral("gpuMonitor"),
                           QVariant::fromValue(&gpuMonitor));
  initialProperties.insert(QStringLiteral("ramMonitor"),
                           QVariant::fromValue(&ramMonitor));
  initialProperties.insert(QStringLiteral("processMonitor"),
                           QVariant::fromValue(&processMonitor));
  initialProperties.insert(QStringLiteral("diskMonitor"),
                           QVariant::fromValue(&diskMonitor));
  initialProperties.insert(QStringLiteral("networkMonitor"),
                           QVariant::fromValue(&networkMonitor));
  initialProperties.insert(QStringLiteral("serviceManager"),
                           QVariant::fromValue(&serviceManager));
  initialProperties.insert(QStringLiteral("logManager"),
                           QVariant::fromValue(&logManager));
  initialProperties.insert(QStringLiteral("fanController"),
                           QVariant::fromValue(&fanController));
  initialProperties.insert(QStringLiteral("powerController"),
                           QVariant::fromValue(&powerController));
  initialProperties.insert(QStringLiteral("healthGuard"),
                           QVariant::fromValue(&healthGuard));
  initialProperties.insert(QStringLiteral("systemInfo"),
                           QVariant::fromValue(&systemInfo));
  initialProperties.insert(QStringLiteral("languageManager"),
                           QVariant::fromValue(&languageManager));
  initialProperties.insert(QStringLiteral("uiPreferences"),
                           QVariant::fromValue(&uiPreferencesManager));
  initialProperties.insert(QStringLiteral("deviceManagement"),
                           QVariant::fromValue(&deviceManagement));
  initialProperties.insert(QStringLiteral("controlClient"),
                           QVariant::fromValue(&controlClient));
  initialProperties.insert(QStringLiteral("diagnostics"),
                           QVariant::fromValue(&diagnostics));
  initialProperties.insert(QStringLiteral("gameModeStatus"),
                           QVariant::fromValue(&gameModeStatus));
  initialProperties.insert(QStringLiteral("processGameModeStatus"),
                           QVariant::fromValue(&processGameModeStatus));
  initialProperties.insert(QStringLiteral("applicationProfileManager"),
                           QVariant::fromValue(&appProfileManager));
  engine.setInitialProperties(initialProperties);

  QObject::connect(
      &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
      []() { QCoreApplication::exit(-1); }, Qt::QueuedConnection);

  engine.loadFromModule("rocontrol", "Main");

  const auto rootObjects = engine.rootObjects();
  if (!rootObjects.isEmpty()) {
    if (auto *window = qobject_cast<QQuickWindow *>(rootObjects.first())) {
      guiInstance.setWindow(window);
      window->installEventFilter(new WindowCloseQuitFilter(window));
      QObject::connect(
          window, &QQuickWindow::frameSwapped, &app,
          [&startDeferredBackgroundDiscovery]() {
            QTimer::singleShot(0, qApp, startDeferredBackgroundDiscovery);
          },
          Qt::SingleShotConnection);
      QTimer::singleShot(250, &app, startDeferredBackgroundDiscovery);

      // Optional sources only run on visible pages that consume them. Core
      // sources also serve HealthGuard. Daemon sampling is
      // separate.
      const auto visiblePage = [window] {
        return window->property("visiblePageId").toString();
      };
      const auto usesRam = [](const QString &page) {
        return page == "overview" || page == "telemetry" ||
               page == "hardware" || page == "diagnostics";
      };
      const auto usesDisk = [window](const QString &page) {
        return page == "overview" || page == "telemetry" ||
               page == "diagnostics" ||
               (page == "monitor" &&
                window->property("monitorView") == "storage");
      };
      const auto usesNetwork = [window](const QString &page) {
        return page == "overview" || page == "telemetry" ||
               page == "diagnostics" ||
               (page == "monitor" &&
                window->property("monitorView") == "network");
      };
      const auto usesProcesses = [window,
                                  &appProfileManager](const QString &page) {
        return page == "power" ||
               (page == "monitor" &&
                window->property("monitorView") == "processes") ||
               (appProfileManager.holdActionsEnabled() &&
                (appProfileManager.autoApplyEnabled() ||
                 !appProfileManager.activeHolds().isEmpty()));
      };
      auto syncMonitorScheduling = [&, window, visiblePage, usesRam, usesDisk,
                                    usesNetwork,
                                    usesProcesses](bool initialStagger) {
        const QString page = visiblePage();
        const int userMonitorMs = uiPreferencesManager.monitorRefreshInterval();
        const int userProcessMs = uiPreferencesManager.processRefreshInterval();

        const int coreMs =
            !page.isEmpty() ? userMonitorMs : std::max(5000, userMonitorMs);
        cpuMonitor.setUpdateInterval(coreMs);
        gpuMonitor.setUpdateInterval(coreMs);
        const bool needRam = usesRam(page);
        cpuMonitor.setAdvancedSamplingEnabled(
            page == "overview" || page == "telemetry" || page == "power" ||
            page == "diagnostics");
        gpuMonitor.setDiagnosticsInventoryEnabled(page == "diagnostics");
        gpuMonitor.setProcessSamplingEnabled(
            page == "telemetry" && window->property("telemetryView") == "gpu");
        const bool needProcess = usesProcesses(page);

        ramMonitor.setUpdateInterval(userMonitorMs);
        diskMonitor.setUpdateInterval(std::max(2000, userMonitorMs));
        networkMonitor.setUpdateInterval(std::max(2000, userMonitorMs));
        processMonitor.setUpdateInterval(userProcessMs);

        if (initialStagger) {
          cpuMonitor.stop();
          gpuMonitor.stop();
          ramMonitor.stop();
          processMonitor.stop();
          diskMonitor.stop();
          networkMonitor.stop();
          QTimer::singleShot(0, &gpuMonitor, &GpuMonitor::start);
          const int initialCpuDelayMs =
              std::max(1, cpuMonitor.remainingInitialSampleMs());
          QTimer::singleShot(initialCpuDelayMs, Qt::PreciseTimer, &cpuMonitor,
                             [&cpuMonitor] {
                               cpuMonitor.refresh();
                               cpuMonitor.start();
                             });
          QTimer::singleShot(111, window, [&, visiblePage, usesProcesses] {
            if (usesProcesses(visiblePage()) && !processMonitor.running()) {
              processMonitor.start();
              processMonitor.refreshAsync();
            }
          });
          QTimer::singleShot(444, window, [&, visiblePage, usesDisk] {
            if (usesDisk(visiblePage()))
              diskMonitor.start();
          });
          QTimer::singleShot(666, window, [&, visiblePage, usesRam] {
            if (usesRam(visiblePage()))
              ramMonitor.start();
          });
          QTimer::singleShot(999, window, [&, visiblePage, usesNetwork] {
            if (usesNetwork(visiblePage()))
              networkMonitor.start();
          });
          return;
        }

        if (needRam) {
          if (!ramMonitor.running()) {
            ramMonitor.start();
            QTimer::singleShot(0, &ramMonitor, &RamMonitor::refresh);
          }
        } else {
          ramMonitor.stop();
        }

        if (usesDisk(page)) {
          if (!diskMonitor.running()) {
            diskMonitor.start();
            QTimer::singleShot(0, &diskMonitor, &DiskMonitor::requestRefresh);
          }
        } else {
          diskMonitor.stop();
        }
        if (usesNetwork(page)) {
          if (!networkMonitor.running()) {
            networkMonitor.start();
            QTimer::singleShot(0, &networkMonitor, &NetworkMonitor::refresh);
          }
        } else {
          networkMonitor.stop();
        }

        if (needProcess) {
          if (!processMonitor.running()) {
            processMonitor.start();
            QTimer::singleShot(0, &processMonitor,
                               &ProcessMonitor::refreshAsync);
          }
        } else {
          processMonitor.stop();
        }
      };

      auto *pageSyncAction = new QAction(window);
      QObject::connect(
          pageSyncAction, &QAction::triggered, window,
          [syncMonitorScheduling]() { syncMonitorScheduling(false); });
      QObject::connect(window, SIGNAL(visiblePageIdChanged()), pageSyncAction,
                       SLOT(trigger()));
      QObject::connect(window, SIGNAL(monitorViewChanged()), pageSyncAction,
                       SLOT(trigger()));
      QObject::connect(window, SIGNAL(telemetryViewChanged()), pageSyncAction,
                       SLOT(trigger()));
      QObject::connect(
          &uiPreferencesManager,
          &UiPreferencesManager::monitorRefreshIntervalChanged, window,
          [syncMonitorScheduling]() { syncMonitorScheduling(false); });
      QObject::connect(
          &uiPreferencesManager,
          &UiPreferencesManager::processRefreshIntervalChanged, window,
          [syncMonitorScheduling]() { syncMonitorScheduling(false); });
      QObject::connect(
          &appProfileManager,
          &RoControl::ApplicationProfileManager::preferencesChanged, window,
          [syncMonitorScheduling]() { syncMonitorScheduling(false); });
      QObject::connect(
          &appProfileManager,
          &RoControl::ApplicationProfileManager::stateChanged, window,
          [syncMonitorScheduling]() { syncMonitorScheduling(false); });

      syncMonitorScheduling(true);
    }
  }

  return app.exec();
}
