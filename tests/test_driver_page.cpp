#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopedPointer>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QtQuickControls2/QQuickStyle>

#include "nvidia/drivertransaction.h"

class DetectorMock : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool gpuFound READ gpuFound WRITE setGpuFound NOTIFY infoChanged)
  Q_PROPERTY(QString gpuName READ gpuName WRITE setGpuName NOTIFY infoChanged)
  Q_PROPERTY(QString displayAdapterName READ displayAdapterName WRITE
                 setDisplayAdapterName NOTIFY infoChanged)
  Q_PROPERTY(QString driverVersion READ driverVersion WRITE setDriverVersion
                 NOTIFY infoChanged)
  Q_PROPERTY(bool driverPackageInstalled READ driverPackageInstalled WRITE
                 setDriverPackageInstalled NOTIFY infoChanged)
  Q_PROPERTY(bool driverLoaded READ driverLoaded WRITE setDriverLoaded NOTIFY
                 infoChanged)
  Q_PROPERTY(QString installedDriverSource READ installedDriverSource WRITE
                 setInstalledDriverSource NOTIFY infoChanged)
  Q_PROPERTY(QString installedDriverSourceLabel READ installedDriverSourceLabel
                 WRITE setInstalledDriverSourceLabel NOTIFY infoChanged)
  Q_PROPERTY(bool secureBootEnabled READ secureBootEnabled WRITE
                 setSecureBootEnabled NOTIFY infoChanged)
  Q_PROPERTY(QString requiredBranch MEMBER requiredBranch NOTIFY infoChanged)
  Q_PROPERTY(QString installedBranch MEMBER installedBranch NOTIFY infoChanged)
  Q_PROPERTY(QString installedPackageVersion MEMBER installedPackageVersion
                 NOTIFY infoChanged)
  Q_PROPERTY(QString bootKernel MEMBER bootKernel NOTIFY infoChanged)
  Q_PROPERTY(bool kernelModuleBuilt MEMBER kernelModuleBuilt NOTIFY infoChanged)
  Q_PROPERTY(
      bool kernelModuleBuilding MEMBER kernelModuleBuilding NOTIFY infoChanged)
  Q_PROPERTY(bool driverStartFailed MEMBER driverStartFailed NOTIFY infoChanged)
  Q_PROPERTY(
      QString secureBootKeyState MEMBER secureBootKeyState NOTIFY infoChanged)
  Q_PROPERTY(bool secureBootKnown READ secureBootKnown WRITE setSecureBootKnown
                 NOTIFY infoChanged)
  Q_PROPERTY(bool waylandSession READ waylandSession WRITE setWaylandSession
                 NOTIFY infoChanged)
  Q_PROPERTY(QString sessionType READ sessionType WRITE setSessionType NOTIFY
                 infoChanged)
  Q_PROPERTY(QString activeDriver READ activeDriver WRITE setActiveDriver NOTIFY
                 infoChanged)
  Q_PROPERTY(QString verificationReport READ verificationReport WRITE
                 setVerificationReport NOTIFY infoChanged)

public:
  bool gpuFound() const { return m_gpuFound; }
  QString gpuName() const { return m_gpuName; }
  QString displayAdapterName() const { return m_displayAdapterName; }
  QString driverVersion() const { return m_driverVersion; }
  bool driverPackageInstalled() const { return m_driverPackageInstalled; }
  bool driverLoaded() const { return m_driverLoaded; }
  QString installedDriverSource() const { return m_installedDriverSource; }
  QString installedDriverSourceLabel() const {
    return m_installedDriverSourceLabel;
  }
  bool secureBootEnabled() const { return m_secureBootEnabled; }
  bool secureBootKnown() const { return m_secureBootKnown; }
  bool waylandSession() const { return m_waylandSession; }
  QString sessionType() const { return m_sessionType; }
  QString activeDriver() const { return m_activeDriver; }
  QString verificationReport() const { return m_verificationReport; }

  void setGpuFound(bool value) {
    if (m_gpuFound == value) {
      return;
    }
    m_gpuFound = value;
    emit infoChanged();
  }

  void setGpuName(const QString &value) {
    if (m_gpuName == value) {
      return;
    }
    m_gpuName = value;
    emit infoChanged();
  }

  void setDisplayAdapterName(const QString &value) {
    if (m_displayAdapterName == value) {
      return;
    }
    m_displayAdapterName = value;
    emit infoChanged();
  }

  void setDriverVersion(const QString &value) {
    if (m_driverVersion == value) {
      return;
    }
    m_driverVersion = value;
    emit infoChanged();
  }

  void setDriverPackageInstalled(bool value) {
    if (m_driverPackageInstalled == value) {
      return;
    }
    m_driverPackageInstalled = value;
    emit infoChanged();
  }

  void setDriverLoaded(bool value) {
    if (m_driverLoaded == value) {
      return;
    }
    m_driverLoaded = value;
    emit infoChanged();
  }

  void setInstalledDriverSource(const QString &value) {
    if (m_installedDriverSource == value) {
      return;
    }
    m_installedDriverSource = value;
    emit infoChanged();
  }

  void setInstalledDriverSourceLabel(const QString &value) {
    if (m_installedDriverSourceLabel == value) {
      return;
    }
    m_installedDriverSourceLabel = value;
    emit infoChanged();
  }

  void setSecureBootEnabled(bool value) {
    if (m_secureBootEnabled == value) {
      return;
    }
    m_secureBootEnabled = value;
    emit infoChanged();
  }

  void setWaylandSession(bool value) {
    if (m_waylandSession == value) {
      return;
    }
    m_waylandSession = value;
    emit infoChanged();
  }

  void setSecureBootKnown(bool value) {
    if (m_secureBootKnown == value) {
      return;
    }
    m_secureBootKnown = value;
    emit infoChanged();
  }

  void setSessionType(const QString &value) {
    if (m_sessionType == value) {
      return;
    }
    m_sessionType = value;
    emit infoChanged();
  }

  void setActiveDriver(const QString &value) {
    if (m_activeDriver == value) {
      return;
    }
    m_activeDriver = value;
    emit infoChanged();
  }

  void setVerificationReport(const QString &value) {
    if (m_verificationReport == value) {
      return;
    }
    m_verificationReport = value;
    emit infoChanged();
  }

  Q_INVOKABLE void refresh() { emit infoChanged(); }

  QString requiredBranch = QStringLiteral("current");
  QString installedBranch;
  QString installedPackageVersion;
  QString bootKernel = QStringLiteral("7.3.10-200.fc44.x86_64");
  bool kernelModuleBuilt = false;
  bool kernelModuleBuilding = false;
  bool driverStartFailed = false;
  QString secureBootKeyState = QStringLiteral("not_needed");

signals:
  void infoChanged();

private:
  bool m_gpuFound = false;
  QString m_gpuName;
  QString m_displayAdapterName;
  QString m_driverVersion;
  bool m_driverPackageInstalled = false;
  bool m_driverLoaded = false;
  QString m_installedDriverSource = QStringLiteral("none");
  QString m_installedDriverSourceLabel =
      QStringLiteral("No driver source detected");
  bool m_secureBootEnabled = false;
  bool m_secureBootKnown = false;
  bool m_waylandSession = false;
  QString m_sessionType = QStringLiteral("unknown");
  QString m_activeDriver = QStringLiteral("Not Installed");
  QString m_verificationReport = QStringLiteral("GPU: Unavailable");
};

class InstallerMock : public QObject {
  Q_OBJECT
  Q_PROPERTY(
      bool proprietaryAgreementRequired READ proprietaryAgreementRequired WRITE
          setProprietaryAgreementRequired NOTIFY proprietaryAgreementChanged)
  Q_PROPERTY(
      QString proprietaryAgreementText READ proprietaryAgreementText WRITE
          setProprietaryAgreementText NOTIFY proprietaryAgreementChanged)
  Q_PROPERTY(bool busy READ busy WRITE setBusy NOTIFY busyChanged)
  Q_PROPERTY(QObject *transaction READ transaction CONSTANT)

public:
  void setTransaction(QObject *tx) { m_transaction = tx; }
  QObject *transaction() const { return m_transaction; }
  bool proprietaryAgreementRequired() const {
    return m_proprietaryAgreementRequired;
  }
  QString proprietaryAgreementText() const {
    return m_proprietaryAgreementText;
  }
  bool busy() const { return m_busy; }

  void setProprietaryAgreementRequired(bool value) {
    if (m_proprietaryAgreementRequired == value) {
      return;
    }
    m_proprietaryAgreementRequired = value;
    emit proprietaryAgreementChanged();
  }

  void setProprietaryAgreementText(const QString &value) {
    if (m_proprietaryAgreementText == value) {
      return;
    }
    m_proprietaryAgreementText = value;
    emit proprietaryAgreementChanged();
  }

  void setBusy(bool value) {
    if (m_busy == value) {
      return;
    }
    m_busy = value;
    emit busyChanged();
  }

  Q_INVOKABLE void refreshProprietaryAgreement() {}
  Q_INVOKABLE void install(bool accepted) {
    calls << (accepted ? QStringLiteral("install") : QStringLiteral("refused"));
  }
  Q_INVOKABLE void rebuildKernelModules() {
    calls << QStringLiteral("rebuild");
  }
  Q_INVOKABLE void installVideoCodecs(const QString &vendor) {
    calls << QStringLiteral("codecs ") + vendor;
  }
  Q_INVOKABLE QString secureBootEnrollCommand() const {
    return QStringLiteral("mokutil");
  }
  Q_INVOKABLE void remove() { calls << QStringLiteral("remove"); }
  Q_INVOKABLE void deepClean() { calls << QStringLiteral("clean"); }
  Q_INVOKABLE void cancelOperation() {
    emit progressMessage(QStringLiteral("Cancel requested."));
  }

  QStringList calls;

signals:
  void progressMessage(const QString &message);
  void proprietaryAgreementChanged();
  void busyChanged();
  void installFinished(bool success, const QString &message);
  void removeFinished(bool success, const QString &message);

private:
  bool m_proprietaryAgreementRequired = false;
  QString m_proprietaryAgreementText;
  bool m_busy = false;
  QObject *m_transaction = nullptr;
};

class UpdaterMock : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool updateAvailable READ updateAvailable WRITE setUpdateAvailable
                 NOTIFY updateAvailableChanged)
  Q_PROPERTY(QString currentVersion READ currentVersion WRITE setCurrentVersion
                 NOTIFY currentVersionChanged)
  Q_PROPERTY(QString latestVersion READ latestVersion WRITE setLatestVersion
                 NOTIFY latestVersionChanged)
  Q_PROPERTY(QStringList availableVersions READ availableVersions WRITE
                 setAvailableVersions NOTIFY availableVersionsChanged)
  Q_PROPERTY(bool busy READ busy WRITE setBusy NOTIFY busyChanged)
  Q_PROPERTY(QObject *transaction READ transaction CONSTANT)

public:
  void setTransaction(QObject *tx) { m_transaction = tx; }
  QObject *transaction() const { return m_transaction; }
  bool updateAvailable() const { return m_updateAvailable; }
  QString currentVersion() const { return m_currentVersion; }
  QString latestVersion() const { return m_latestVersion; }
  QStringList availableVersions() const { return m_availableVersions; }
  bool busy() const { return m_busy; }

  void setUpdateAvailable(bool value) {
    if (m_updateAvailable == value) {
      return;
    }
    m_updateAvailable = value;
    emit updateAvailableChanged();
  }

  void setCurrentVersion(const QString &value) {
    if (m_currentVersion == value) {
      return;
    }
    m_currentVersion = value;
    emit currentVersionChanged();
  }

  void setLatestVersion(const QString &value) {
    if (m_latestVersion == value) {
      return;
    }
    m_latestVersion = value;
    emit latestVersionChanged();
  }

  void setAvailableVersions(const QStringList &value) {
    if (m_availableVersions == value) {
      return;
    }
    m_availableVersions = value;
    emit availableVersionsChanged();
  }

  void setBusy(bool value) {
    if (m_busy == value) {
      return;
    }
    m_busy = value;
    emit busyChanged();
  }

  Q_INVOKABLE void checkForUpdate() {}
  Q_INVOKABLE void applyUpdate() { ++m_applyUpdateCount; }
  Q_INVOKABLE void applyVersion(const QString &) {}
  Q_INVOKABLE void refreshAvailableVersions() {}
  Q_INVOKABLE void cancelOperation() {
    emit progressMessage(QStringLiteral("Cancel requested."));
  }
  int applyUpdateCount() const { return m_applyUpdateCount; }

signals:
  void updateAvailableChanged();
  void currentVersionChanged();
  void latestVersionChanged();
  void availableVersionsChanged();
  void busyChanged();
  void progressMessage(const QString &message);
  void checkFinished(bool success, const QString &message);
  void updateFinished(bool success, const QString &message);

private:
  bool m_updateAvailable = false;
  QString m_currentVersion;
  QString m_latestVersion;
  QStringList m_availableVersions;
  bool m_busy = false;
  int m_applyUpdateCount = 0;
  QObject *m_transaction = nullptr;
};

// Repeater delegates are only reachable through the visual tree.
QList<QQuickItem *> visualItems(QQuickItem *root, const QString &name) {
  QList<QQuickItem *> found;
  const auto children = root->childItems();
  for (QQuickItem *child : children) {
    if (child->objectName() == name)
      found << child;
    found << visualItems(child, name);
  }
  return found;
}

class TestDriverPage : public QObject {
  Q_OBJECT

private slots:
  void testDriverInstalledLocallyUsesDetectorVersion();
  void testNvidiaHardwareAvailabilityRequiresDetectedGpu();
  void testOperationRunningStillTracksBackendBusyAfterManualStateChanges();
  void testCompletedInstallImmediatelyUpdatesDriverState();
  void testUpdateActionInvokesUpdater();
  void testNvidiaState_data();
  void testNvidiaState();
  void testActionsReachTheBackend();
  void testLicenseMustBeAccepted();
  void testWaylandRequirementIsExposedToPage();
  void testTransactionRecoveryAndRebootExposedToPage();
  void testRemovedDriverWaitsForRestart();
  void testDialogsCloseWithEscapeAndOnPageHide();
  void testPackageSourceLabelHidesFedoraRepositoryId();

private:
  QObject *createPage(DetectorMock *detector, InstallerMock *installer,
                      UpdaterMock *updater, QQmlEngine *engine) const;
};

QObject *TestDriverPage::createPage(DetectorMock *detector,
                                    InstallerMock *installer,
                                    UpdaterMock *updater,
                                    QQmlEngine *engine) const {
  const QString sourceRoot = QStringLiteral(RO_CONTROL_SOURCE_DIR);
  const QString sourcePagePath =
      QDir(sourceRoot).filePath(QStringLiteral("src/qml/pages/DriverPage.qml"));
  QFile sourceFile(sourcePagePath);
  if (!sourceFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
    qFatal("Failed to open DriverPage.qml from source tree");
  }

  QString pageSource = QString::fromUtf8(sourceFile.readAll());
  const QString importLine = QStringLiteral("import QtQuick.Layouts\n");
  const QString injectedImport =
      QStringLiteral("import QtQuick.Layouts\nimport \"../components\"\n");
  if (!pageSource.contains(importLine)) {
    qFatal("DriverPage.qml did not contain the expected import anchor");
  }
  pageSource.replace(importLine, injectedImport);

  QTemporaryDir tempDir;
  if (!tempDir.isValid()) {
    qFatal("Failed to create temporary directory for QML test");
  }

  const QString qmlRoot = tempDir.path() + QStringLiteral("/qml");
  const QString pagesDir = qmlRoot + QStringLiteral("/pages");
  const QString componentsDir = qmlRoot + QStringLiteral("/components");
  if (!QDir().mkpath(pagesDir) || !QDir().mkpath(componentsDir)) {
    qFatal("Failed to create temporary QML fixture directories");
  }

  const QString tempPagePath = pagesDir + QStringLiteral("/DriverPage.qml");
  QFile tempPageFile(tempPagePath);
  if (!tempPageFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
    qFatal("Failed to create temporary DriverPage.qml");
  }
  tempPageFile.write(pageSource.toUtf8());
  tempPageFile.close();

  const auto componentFiles =
      QDir(QDir(sourceRoot).filePath(QStringLiteral("src/qml/components")))
          .entryList({QStringLiteral("*.qml")}, QDir::Files);
  for (const QString &fileName : componentFiles) {
    const QString sourceComponentPath =
        QDir(sourceRoot)
            .filePath(QStringLiteral("src/qml/components/") + fileName);
    const QString targetComponentPath =
        componentsDir + QLatin1Char('/') + fileName;
    if (!QFile::copy(sourceComponentPath, targetComponentPath)) {
      qFatal("Failed to copy component fixture for DriverPage test");
    }
  }

  const QString sourceQmldirPath =
      QDir(sourceRoot).filePath(QStringLiteral("src/qml/components/qmldir"));
  const QString targetQmldirPath = componentsDir + QStringLiteral("/qmldir");
  if (!QFile::copy(sourceQmldirPath, targetQmldirPath)) {
    qFatal("Failed to copy qmldir fixture for DriverPage test");
  }

  const QString styleDir = qmlRoot + QStringLiteral("/style");
  QDir().mkpath(styleDir);
  for (const QString &file :
       {QStringLiteral("Theme.qml"), QStringLiteral("Motion.qml"),
        QStringLiteral("ControlMetrics.qml"), QStringLiteral("RoTokens.qml"),
        QStringLiteral("Palettes.js"), QStringLiteral("StatusText.js"),
        QStringLiteral("qmldir")}) {
    if (!QFile::copy(QDir(sourceRoot).filePath("src/qml/style/" + file),
                     styleDir + QLatin1Char('/') + file))
      qFatal("Failed to copy theme fixture");
  }

  QQmlComponent component(engine, QUrl::fromLocalFile(tempPagePath));

  if (!component.isReady()) {
    qFatal("%s", qPrintable(component.errorString()));
  }

  QVariantMap initialProperties;
  initialProperties.insert(QStringLiteral("width"), 1280);
  initialProperties.insert(QStringLiteral("height"), 900);
  initialProperties.insert(QStringLiteral("nvidiaDetector"),
                           QVariant::fromValue(detector));
  initialProperties.insert(QStringLiteral("nvidiaInstaller"),
                           QVariant::fromValue(installer));
  initialProperties.insert(QStringLiteral("nvidiaUpdater"),
                           QVariant::fromValue(updater));

  QObject *object = component.createWithInitialProperties(initialProperties);
  if (object == nullptr) {
    qFatal("Failed to create DriverPage test component");
  }

  return object;
}

void TestDriverPage::testDriverInstalledLocallyUsesDetectorVersion() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;

  detector.setDriverVersion(QStringLiteral("580.126.18"));
  updater.setCurrentVersion(QString());

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));

  QTRY_VERIFY(page->property("driverInstalledLocally").toBool());
  QCOMPARE(page->property("installedVersionLabel").toString(),
           QStringLiteral("580.126.18"));
}

void TestDriverPage::testPackageSourceLabelHidesFedoraRepositoryId() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));

  const auto label = [&page](const QString &source) {
    QVariant result;
    const bool ok = QMetaObject::invokeMethod(page.get(), "packageSourceLabel",
                                              Q_RETURN_ARG(QVariant, result),
                                              Q_ARG(QVariant, source));
    return ok ? result.toString() : QStringLiteral("<invoke failed>");
  };
  QCOMPARE(label(QStringLiteral("fedora")),
           QStringLiteral("System repository"));
  QCOMPARE(label(QStringLiteral("ro-asd")), QStringLiteral("ro-asd"));
  QCOMPARE(label(QString()), QStringLiteral("Unknown source"));
}

void TestDriverPage::testNvidiaHardwareAvailabilityRequiresDetectedGpu() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;

  detector.setDriverVersion(QStringLiteral("580.126.18"));
  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));

  QVERIFY(page->property("driverInstalledLocally").toBool());
  QVERIFY(!page->property("nvidiaHardwareAvailable").toBool());

  detector.setGpuFound(true);
  QTRY_VERIFY(page->property("nvidiaHardwareAvailable").toBool());
}

void TestDriverPage::
    testOperationRunningStillTracksBackendBusyAfterManualStateChanges() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));

  QVERIFY(!page->property("operationRunning").toBool());

  QVERIFY(QMetaObject::invokeMethod(
      page.get(), "setOperationState",
      Q_ARG(QVariant, QVariant(QStringLiteral("Updater"))),
      Q_ARG(QVariant, QVariant(QStringLiteral("Checking"))),
      Q_ARG(QVariant, QVariant(QStringLiteral("info"))),
      Q_ARG(QVariant, QVariant(true))));
  QTRY_VERIFY(page->property("operationRunning").toBool());

  QVERIFY(QMetaObject::invokeMethod(
      page.get(), "finishOperation",
      Q_ARG(QVariant, QVariant(QStringLiteral("Updater"))),
      Q_ARG(QVariant, QVariant(true)),
      Q_ARG(QVariant, QVariant(QStringLiteral("Done")))));
  QTRY_VERIFY(!page->property("operationRunning").toBool());

  updater.setBusy(true);
  QTRY_VERIFY(page->property("operationRunning").toBool());

  updater.setBusy(false);
  QTRY_VERIFY(!page->property("operationRunning").toBool());
}

void TestDriverPage::testCompletedInstallImmediatelyUpdatesDriverState() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;

  updater.setLatestVersion(QStringLiteral("595.71.05"));

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));

  QVERIFY(!page->property("driverInstalledLocally").toBool());

  QVERIFY(QMetaObject::invokeMethod(
      page.get(), "markDriverActionStarted",
      Q_ARG(QVariant, QVariant(QStringLiteral("install")))));
  QVERIFY(QMetaObject::invokeMethod(page.get(), "markDriverActionFinished",
                                    Q_ARG(QVariant, QVariant(true))));

  QTRY_VERIFY(page->property("driverInstalledLocally").toBool());
  QVERIFY(page->property("pendingDriverStateText")
              .toString()
              .contains(QStringLiteral("595.71.05")));
}

void TestDriverPage::testUpdateActionInvokesUpdater() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  detector.setGpuFound(true);
  detector.setSessionType(QStringLiteral("wayland"));

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  QVERIFY(QMetaObject::invokeMethod(
      page.get(), "executeDriverAction",
      Q_ARG(QVariant, QVariant(QStringLiteral("update")))));
  QCOMPARE(updater.applyUpdateCount(), 1);
  QCOMPARE(page->property("requestedDriverAction").toString(),
           QStringLiteral("update"));
}

void TestDriverPage::testNvidiaState_data() {
  QTest::addColumn<QVariantMap>("detectorState");
  QTest::addColumn<QString>("latestVersion");
  QTest::addColumn<QString>("key");
  QTest::addColumn<QString>("action");

  const QVariantMap working{{"driverVersion", "620.85.02"},
                            {"installedPackageVersion", "620.85.02"},
                            {"driverPackageInstalled", true},
                            {"driverLoaded", true},
                            {"installedBranch", "current"},
                            {"kernelModuleBuilt", true}};
  const auto with = [](QVariantMap base, const QVariantMap &changes) {
    base.insert(changes);
    return base;
  };
  const QVariantMap notLoaded =
      with(working, {{"driverVersion", ""}, {"driverLoaded", false}});

  QTest::newRow("not installed")
      << QVariantMap{} << "620.85.02" << "not_installed" << "install";
  QTest::newRow("working") << working << "620.85.02" << "ok" << "";
  QTest::newRow("old card, not installed")
      << QVariantMap{{"requiredBranch", "580xx"}} << "580.196.07"
      << "not_installed" << "install";
  QTest::newRow("old card with the newest driver")
      << with(working, {{"requiredBranch", "580xx"}}) << "620.85.02"
      << "wrong_branch" << "install";
  QTest::newRow("card without a usable driver")
      << QVariantMap{{"requiredBranch", "470xx"}} << "" << "too_old" << "";
  QTest::newRow("unusable driver installed")
      << with(notLoaded,
              {{"requiredBranch", "470xx"}, {"installedBranch", "470xx"}})
      << "" << "too_old_installed" << "remove";
  QTest::newRow("unidentified card")
      << QVariantMap{{"requiredBranch", "unknown"}} << "" << "unidentified"
      << "";
  QTest::newRow("mixed packages")
      << with(working, {{"installedBranch", "mixed"}}) << "620.85.02"
      << "mixed" << "install";
  QTest::newRow("module not built")
      << with(notLoaded, {{"kernelModuleBuilt", false}}) << "620.85.02"
      << "not_built" << "rebuild";
  QTest::newRow("new kernel without the driver")
      << with(working, {{"kernelModuleBuilt", false}}) << "620.85.02"
      << "not_built" << "rebuild";
  QTest::newRow("system builds the driver")
      << with(working,
              {{"kernelModuleBuilt", false}, {"kernelModuleBuilding", true}})
      << "620.85.02" << "building" << "";
  QTest::newRow("updated, old version still running")
      << with(working, {{"driverVersion", "620.70.06"}}) << "620.85.02"
      << "restart" << "restart";
  QTest::newRow("still not running after a restart")
      << with(notLoaded, {{"driverStartFailed", true}}) << "620.85.02"
      << "not_started" << "rebuild";
  QTest::newRow("secure boot key missing")
      << with(notLoaded, {{"secureBootKeyState", "not_enrolled"}})
      << "620.85.02" << "secure_boot" << "mok";
  QTest::newRow("secure boot key pending")
      << with(notLoaded, {{"secureBootKeyState", "pending_restart"}})
      << "620.85.02" << "secure_boot_pending" << "restart";
  QTest::newRow("driver from NVIDIA's own installer")
      << with(working,
              {{"driverPackageInstalled", false}, {"installedBranch", ""}})
      << "620.85.02" << "manual" << "install";
  QTest::newRow("NVIDIA's own installer on a card without a usable driver")
      << with(working, {{"driverPackageInstalled", false},
                        {"installedBranch", ""},
                        {"requiredBranch", "470xx"}})
      << "" << "too_old_manual" << "";
  QTest::newRow("restart pending")
      << notLoaded << "620.85.02" << "restart" << "restart";
}

void TestDriverPage::testNvidiaState() {
  QFETCH(QVariantMap, detectorState);
  QFETCH(QString, latestVersion);
  QFETCH(QString, key);
  QFETCH(QString, action);

  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  detector.setGpuFound(true);
  detector.setSessionType(QStringLiteral("wayland"));
  for (auto it = detectorState.cbegin(); it != detectorState.cend(); ++it)
    QVERIFY(detector.setProperty(qPrintable(it.key()), it.value()));
  updater.setLatestVersion(latestVersion);

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  const QVariantMap state = page->property("nvidiaState").toMap();
  QCOMPARE(state.value(QStringLiteral("key")).toString(), key);
  QCOMPARE(state.value(QStringLiteral("action")).toString(), action);

  const auto cards = visualItems(qobject_cast<QQuickItem *>(page.get()),
                                 QStringLiteral("gpuDriverCard"));
  QCOMPARE(cards.size(), 1);
  const QQuickItem *card = cards.first();
  QCOMPARE(card->property("headline").toString(),
           state.value(QStringLiteral("headline")).toString());
  QCOMPARE(card->property("actionText").toString().isEmpty(), action.isEmpty());
}

void TestDriverPage::testActionsReachTheBackend() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));

  for (const QString &action :
       {QStringLiteral("install"), QStringLiteral("rebuild"),
        QStringLiteral("remove"), QStringLiteral("clean"),
        QStringLiteral("codecs-amd")})
    QVERIFY(QMetaObject::invokeMethod(page.get(), "executeDriverAction",
                                      Q_ARG(QVariant, QVariant(action))));
  QCOMPARE(installer.calls,
           QStringList({QStringLiteral("install"), QStringLiteral("rebuild"),
                        QStringLiteral("remove"), QStringLiteral("clean"),
                        QStringLiteral("codecs amd")}));
}

void TestDriverPage::testLicenseMustBeAccepted() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  installer.setProprietaryAgreementRequired(true);
  QQuickWindow window;
  window.resize(800, 700);
  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  auto *pageItem = qobject_cast<QQuickItem *>(page.get());
  pageItem->setSize(QSizeF(window.size()));
  pageItem->setParentItem(window.contentItem());
  window.show();

  auto *dialog =
      page->findChild<QObject *>(QStringLiteral("driverActionModalPopup"));
  QVERIFY(dialog);
  QVERIFY(QMetaObject::invokeMethod(
      dialog, "show", Q_ARG(QVariant, QVariant(QStringLiteral("install")))));
  QTRY_VERIFY(dialog->property("opened").toBool());
  auto *confirm =
      page->findChild<QObject *>(QStringLiteral("confirmDriverAction"));
  QVERIFY(confirm);
  QVERIFY(!confirm->property("enabled").toBool());
  dialog->setProperty("licenseAccepted", true);
  QVERIFY(confirm->property("enabled").toBool());
  QVERIFY(QMetaObject::invokeMethod(confirm, "clicked"));
  QCOMPARE(installer.calls, QStringList{QStringLiteral("install")});

  // Removing needs no license.
  QVERIFY(QMetaObject::invokeMethod(
      dialog, "show", Q_ARG(QVariant, QVariant(QStringLiteral("remove")))));
  QVERIFY(confirm->property("enabled").toBool());
}

void TestDriverPage::testWaylandRequirementIsExposedToPage() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  detector.setGpuFound(true);
  detector.setSessionType(QStringLiteral("x11"));

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  QVERIFY(!page->property("waylandDriverFlowSupported").toBool());
  QVERIFY(!page->property("canRunDriverMutation").toBool());
  QVariant reason;
  QVERIFY(QMetaObject::invokeMethod(page.get(), "driverMutationBlockedReason",
                                    Q_RETURN_ARG(QVariant, reason)));
  QVERIFY(!reason.toString().isEmpty());
}

void TestDriverPage::testTransactionRecoveryAndRebootExposedToPage() {
  QTemporaryDir stateDir;
  QVERIFY(stateDir.isValid());

  RoControl::DriverTransactionManager tx;
  tx.setStateDirectory(stateDir.path());
  tx.setSystemProbe(
      [](RoControl::DriverTransactionManager::Operation, const QString &) {
        RoControl::DriverTransactionManager::SystemSnapshot s;
        s.fedoraRelease = QStringLiteral("44");
        s.distroSupported = true;
        s.gpuFound = true;
        s.requiredBranch = QStringLiteral("current");
        s.driverPackageInstalled = true;
        s.sessionType = QStringLiteral("wayland");
        s.bootKernel = QStringLiteral("6.14.0-200.fc44.x86_64");
        s.kernelHeadersInstalled = true;
        s.dnfAvailable = true;
        s.rpmAvailable = true;
        s.rootFreeMiB = 4096;
        s.bootId = QStringLiteral("boot-test-1");
        return s;
      });
  tx.setActionExecutor(
      [](const QList<CommandRunner::PrivilegedAction> &,
         const RoControl::DriverTransactionManager::ExecutionCallbacks &cb) {
        cb.onErrorLine(
            QStringLiteral("ro-control-helper: action: nvidia-install-driver"));
        cb.onErrorLine(QStringLiteral(
            "ro-control-helper: action-done: nvidia-install-driver"));
        cb.onErrorLine(
            QStringLiteral("ro-control-helper: action: nvidia-build-akmods"));
        cb.onErrorLine(QStringLiteral(
            "ro-control-helper: action-failed: nvidia-build-akmods 1"));
        CommandRunner::Result r;
        r.exitCode = 1;
        r.stderr = QStringLiteral("akmods failed");
        return r;
      });

  const auto failRes = tx.executeTransaction(
      RoControl::DriverTransactionManager::Operation::InstallDriver, QString(),
      {{QStringLiteral("nvidia-install-driver"), {}},
       {QStringLiteral("nvidia-build-akmods"), {}}},
      std::make_shared<std::atomic_bool>(false), {}, true);
  QVERIFY(!failRes.success);
  QVERIFY(failRes.partialFailure);

  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  installer.setTransaction(&tx);
  UpdaterMock updater;
  detector.setGpuFound(true);
  detector.setSessionType(QStringLiteral("wayland"));

  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  QTRY_VERIFY(page->property("transactionVisible").toBool());
  QVERIFY(!page->property("transactionRebootRequired").toBool());

  QObject *card =
      page->findChild<QObject *>(QStringLiteral("driverTransactionCard"));
  QVERIFY(card != nullptr);
  QVERIFY(card->property("visible").toBool());
}

void TestDriverPage::testRemovedDriverWaitsForRestart() {
  using Manager = RoControl::DriverTransactionManager;
  QTemporaryDir stateDir;
  QVERIFY(stateDir.isValid());
  bool removed = false;
  Manager tx;
  tx.setStateDirectory(stateDir.path());
  tx.setSystemProbe([&](Manager::Operation, const QString &) {
    Manager::SystemSnapshot s;
    s.distroSupported = true;
    s.gpuFound = true;
    s.driverPackageInstalled = !removed;
    s.driverLoaded = true;
    s.sessionType = QStringLiteral("wayland");
    s.dnfAvailable = true;
    s.rpmAvailable = true;
    s.rootFreeMiB = 4096;
    s.bootId = QStringLiteral("boot-test-1");
    return s;
  });
  tx.setActionExecutor([&](const QList<CommandRunner::PrivilegedAction> &,
                           const Manager::ExecutionCallbacks &) {
    removed = true;
    CommandRunner::Result r;
    r.exitCode = 0;
    return r;
  });
  const auto result =
      tx.executeTransaction(Manager::Operation::RemoveDriver, QString(),
                            {{QStringLiteral("nvidia-remove-driver"), {}}},
                            std::make_shared<std::atomic_bool>(false));
  QVERIFY2(result.success, qPrintable(result.message));
  QVERIFY(result.rebootRequired);

  // The packages are gone; the old driver runs until the restart.
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  installer.setTransaction(&tx);
  UpdaterMock updater;
  detector.setGpuFound(true);
  detector.setSessionType(QStringLiteral("wayland"));
  detector.setDriverLoaded(true);
  detector.setDriverVersion(QStringLiteral("620.85.02"));
  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  const auto state = [&] {
    return page->property("nvidiaState")
        .toMap()
        .value(QStringLiteral("key"))
        .toString();
  };
  QCOMPARE(state(), QStringLiteral("removed"));
  // The operation card already has the restart button.
  const auto cards = visualItems(qobject_cast<QQuickItem *>(page.get()),
                                 QStringLiteral("gpuDriverCard"));
  QCOMPARE(cards.size(), 1);
  QCOMPARE(cards.first()->property("actionText").toString(), QString());
  detector.setDriverLoaded(false);
  detector.setDriverVersion(QString());
  QCOMPARE(state(), QStringLiteral("not_installed"));
}

void TestDriverPage::testDialogsCloseWithEscapeAndOnPageHide() {
  QQmlEngine engine;
  DetectorMock detector;
  InstallerMock installer;
  UpdaterMock updater;
  QQuickWindow window;
  window.resize(640, 460);
  QScopedPointer<QObject> page(
      createPage(&detector, &installer, &updater, &engine));
  auto *pageItem = qobject_cast<QQuickItem *>(page.get());
  QVERIFY(pageItem);
  pageItem->setSize(QSizeF(window.size()));
  pageItem->setParentItem(window.contentItem());
  window.show();

  const QStringList dialogNames{QStringLiteral("restartPopup"),
                                QStringLiteral("driverActionModalPopup"),
                                QStringLiteral("mokGuidePopup")};
  for (const QString &name : dialogNames) {
    auto *dialog = page->findChild<QObject *>(name);
    QVERIFY2(dialog, qPrintable(name));
    QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
    QTRY_VERIFY(dialog->property("opened").toBool());
    QTRY_VERIFY(dialog->property("activeFocus").toBool());
    QVERIFY(dialog->property("width").toReal() <= window.width());
    QVERIFY(dialog->property("height").toReal() <= window.height());
    QTest::keyClick(&window, Qt::Key_Escape);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
    QTRY_VERIFY(dialog->property("opened").toBool());
    pageItem->setVisible(false);
    QTRY_VERIFY(!dialog->property("visible").toBool());
    pageItem->setVisible(true);
  }
}

int main(int argc, char **argv) {
  QQuickStyle::setStyle(QStringLiteral("Basic"));

  QGuiApplication app(argc, argv);
  TestDriverPage testCase;
  return QTest::qExec(&testCase, argc, argv);
}
#include "test_driver_page.moc"
