#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "nvidia/detector.h"
#include "system/hardwareprobe.h"

namespace {
bool writeFile(const QString &path, const QByteArray &content,
               bool executable = false) {
  QFile file(path);
  if (!QDir().mkpath(QFileInfo(path).path()) ||
      !file.open(QIODevice::WriteOnly | QIODevice::Text) ||
      file.write(content) != content.size())
    return false;
  return !executable ||
         file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                             QFileDevice::ExeOwner);
}
} // namespace

class TestDetector : public QObject {
  Q_OBJECT

private slots:
  void testConstruction() {
    NvidiaDetector detector;
    Q_UNUSED(detector);
    QVERIFY(true);
  }

  void testGpuInfoDefaults() {
    NvidiaDetector::GpuInfo info{};
    QCOMPARE(info.found, false);
    QVERIFY(info.name.isEmpty());
    QVERIFY(info.driverVersion.isEmpty());
    QCOMPARE(info.driverPackageInstalled, false);
    QCOMPARE(info.driverLoaded, false);
    QCOMPARE(info.openKernelModulesInstalled, false);
    QCOMPARE(info.secureBootEnabled, false);
  }

  void testDetectDoesNotCrash() {
    NvidiaDetector detector;
    auto info = detector.detect();
    Q_UNUSED(info);
    QVERIFY(true);
  }

  void testHasNvidiaGpu() {
    NvidiaDetector detector;
    const bool hasGpu = detector.hasNvidiaGpu();
    const auto info = detector.detect();
    QCOMPARE(hasGpu, info.found);
  }

  void testIsDriverInstalled() {
    NvidiaDetector detector;
    const bool installed = detector.isDriverInstalled();
    const auto info = detector.detect();
    QCOMPARE(installed, !detector.installedDriverVersion().isEmpty() ||
                            info.driverPackageInstalled);
  }

  void testInstalledDriverVersion() {
    NvidiaDetector detector;
    QString version = detector.installedDriverVersion();
    if (!version.isEmpty()) {
      QVERIFY(version.contains(QChar('.')));
    }
  }

  void testDetectConsistency() {
    NvidiaDetector detector;
    auto info = detector.detect();
    if (!info.found) {
      QVERIFY(info.name.isEmpty());
    }
    if (info.driverVersion.isEmpty() && !info.driverPackageInstalled) {
      QVERIFY(!detector.isDriverInstalled());
    }
  }

  // verificationReport() en azından temel güvenlik bilgisini döndürmeli.
  void testVerificationReport() {
    NvidiaDetector detector;
    detector.refresh();
    const QString report = detector.verificationReport();
    QVERIFY(!report.isEmpty());
    QVERIFY(report.contains(QStringLiteral("GPU: ")));
    QVERIFY(report.contains(QStringLiteral("Driver Version: ")));
    QVERIFY(report.contains(QStringLiteral("Secure Boot")));
  }

  void testActiveDriverStringIsNeverEmpty() {
    NvidiaDetector detector;
    detector.refresh();
    QVERIFY(!detector.activeDriver().trimmed().isEmpty());
  }

  void testOpenKernelModuleIsNotMisclassifiedAsMixed() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString rpmPath = tempDir.filePath(QStringLiteral("fake-rpm.sh"));
    QFile rpm(rpmPath);
    QVERIFY(rpm.open(QIODevice::WriteOnly | QIODevice::Text));
    rpm.write("#!/bin/sh\n"
              "printf 'akmod-nvidia-open|0:570.1-1.fc42\\n'\n"
              "printf 'xorg-x11-drv-nvidia|0:570.1-1.fc42\\n'\n");
    rpm.close();
    QVERIFY(QFile::setPermissions(rpmPath, QFileDevice::ReadOwner |
                                               QFileDevice::WriteOwner |
                                               QFileDevice::ExeOwner));

    const QString modulesPath = tempDir.filePath(QStringLiteral("modules"));
    QFile modules(modulesPath);
    QVERIFY(modules.open(QIODevice::WriteOnly | QIODevice::Text));
    modules.write("nvidia 1 0 - Live 0x0\n");
    modules.close();

    const QString versionPath =
        tempDir.filePath(QStringLiteral("nvidia-version"));
    QFile version(versionPath);
    QVERIFY(version.open(QIODevice::WriteOnly | QIODevice::Text));
    version.write("NVRM version: NVIDIA UNIX Open Kernel Module for x86_64\n");
    version.close();

    qputenv("RO_CONTROL_COMMAND_RPM", rpmPath.toUtf8());
    qputenv("RO_CONTROL_PROC_MODULES_PATH", modulesPath.toUtf8());
    qputenv("RO_CONTROL_NVIDIA_PROC_VERSION_PATH", versionPath.toUtf8());
    qputenv("RO_CONTROL_NVIDIA_OPENRM_PATH",
            tempDir.filePath(QStringLiteral("missing-openrm")).toUtf8());

    NvidiaDetector detector;
    detector.setDetectionResult(detector.detect());
    QCOMPARE(detector.installedDriverSource(), QStringLiteral("open-source"));

    qunsetenv("RO_CONTROL_COMMAND_RPM");
    qunsetenv("RO_CONTROL_PROC_MODULES_PATH");
    qunsetenv("RO_CONTROL_NVIDIA_PROC_VERSION_PATH");
    qunsetenv("RO_CONTROL_NVIDIA_OPENRM_PATH");
  }

  void testModuleIsCheckedForTheKernelThatStartsNext() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = [&dir](const char *name) {
      return dir.filePath(QString::fromLatin1(name));
    };
    // 6.9 is older than 6.10, and 6.11 was removed but left its folder behind.
    QVERIFY(writeFile(path("lib/6.9.9-300.fc44.x86_64/vmlinuz"), "x"));
    QVERIFY(writeFile(path("lib/6.10.1-200.fc44.x86_64/vmlinuz"), "x"));
    QVERIFY(writeFile(path("lib/6.11.0-1.fc44.x86_64/modules.dep"), "x"));
    QVERIFY(writeFile(path("modules"), "ext4 1 0 - Live 0x0\n"));
    QVERIFY(writeFile(path("rpm"),
                      "#!/bin/sh\n"
                      "echo 'akmod-nvidia|3:620.85.02-1.fc44'\n"
                      "echo 'xorg-x11-drv-nvidia|3:620.85.02-1.fc44'\n",
                      true));
    const auto writeModinfo = [&path](const QByteArray &version) {
      return writeFile(path("modinfo"),
                       "#!/bin/sh\n"
                       "[ \"$2\" = 6.10.1-200.fc44.x86_64 ] || exit 1\n"
                       "[ \"$4\" != version ] || echo " +
                           version + "\n",
                       true);
    };
    qputenv("RO_CONTROL_MODULES_DIR", path("lib").toUtf8());
    qputenv("RO_CONTROL_PROC_MODULES_PATH", path("modules").toUtf8());
    qputenv("RO_CONTROL_COMMAND_RPM", path("rpm").toUtf8());
    qputenv("RO_CONTROL_COMMAND_MODINFO", path("modinfo").toUtf8());

    QVERIFY(writeModinfo("620.85.02"));
    const auto built = NvidiaDetector().detect();
    // The module on disk belongs to the version before the update.
    QVERIFY(writeModinfo("615.40"));
    const auto stale = NvidiaDetector().detect();

    for (const char *name :
         {"RO_CONTROL_MODULES_DIR", "RO_CONTROL_PROC_MODULES_PATH",
          "RO_CONTROL_COMMAND_RPM", "RO_CONTROL_COMMAND_MODINFO"})
      qunsetenv(name);

    QCOMPARE(built.bootKernel, QStringLiteral("6.10.1-200.fc44.x86_64"));
    QCOMPARE(built.installedPackageVersion, QStringLiteral("620.85.02"));
    QVERIFY(built.kernelModuleBuilt);
    QVERIFY(!built.driverStartFailed);
    QVERIFY(!stale.kernelModuleBuilt);
  }

  void testRunningModuleBuildIsFound() {
    QTemporaryDir proc;
    QVERIFY(proc.isValid());
    QVERIFY(writeFile(proc.filePath(QStringLiteral("100/comm")), "bash\n"));
    QVERIFY(!RoControl::HardwareProbe::kernelModuleBuildRunning(proc.path()));
    QVERIFY(writeFile(proc.filePath(QStringLiteral("200/comm")), "akmods\n"));
    QVERIFY(RoControl::HardwareProbe::kernelModuleBuildRunning(proc.path()));
  }

  void testDriverSourceClassification() {
    NvidiaDetector detector;
    NvidiaDetector::GpuInfo info;

    info.closedSourceDriverInstalled = true;
    detector.setDetectionResult(info);
    QCOMPARE(detector.installedDriverSource(), QStringLiteral("closed-source"));
    QCOMPARE(detector.installedDriverSourceLabel(),
             QStringLiteral("NVIDIA Proprietary Kernel Module detected"));

    info.closedSourceDriverInstalled = false;
    info.openSourceDriverInstalled = true;
    detector.setDetectionResult(info);
    QCOMPARE(detector.installedDriverSource(), QStringLiteral("open-source"));
    QCOMPARE(detector.installedDriverSourceLabel(),
             QStringLiteral("NVIDIA Open Kernel Modules detected"));

    info.closedSourceDriverInstalled = true;
    detector.setDetectionResult(info);
    QCOMPARE(detector.installedDriverSource(), QStringLiteral("mixed"));
  }

  void testSecureBootEfivarOverride() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString efivarPath =
        tempDir.filePath(QStringLiteral("SecureBoot-test"));
    QFile file(efivarPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write(QByteArray::fromHex("0700000001")) == 5);
    file.close();

    qputenv("RO_CONTROL_SECURE_BOOT_EFIVAR_PATH", efivarPath.toUtf8());

    NvidiaDetector detector;
    const auto info = detector.detect();
    QVERIFY(info.secureBootKnown);
    QVERIFY(info.secureBootEnabled);

    qunsetenv("RO_CONTROL_SECURE_BOOT_EFIVAR_PATH");
  }

  void testSecureBootEfivarDisabledOverride() {
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    const QString efivarPath =
        tempDir.filePath(QStringLiteral("SecureBoot-disabled-test"));
    QFile file(efivarPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write(QByteArray::fromHex("0700000000")) == 5);
    file.close();

    qputenv("RO_CONTROL_SECURE_BOOT_EFIVAR_PATH", efivarPath.toUtf8());

    NvidiaDetector detector;
    const auto info = detector.detect();
    QVERIFY(info.secureBootKnown);
    QVERIFY(!info.secureBootEnabled);

    qunsetenv("RO_CONTROL_SECURE_BOOT_EFIVAR_PATH");
  }

  void testCleanGpuName() {
    // 1. Bracketed NVIDIA GPU with chip code
    QCOMPARE(NvidiaDetector::cleanGpuName(
                 QStringLiteral("TU106 [GeForce RTX 2060 SUPER]")),
             QStringLiteral("NVIDIA GeForce RTX 2060 SUPER"));

    // 2. Already clean NVIDIA GPU
    QCOMPARE(NvidiaDetector::cleanGpuName(
                 QStringLiteral("NVIDIA GeForce RTX 2060 SUPER")),
             QStringLiteral("NVIDIA GeForce RTX 2060 SUPER"));

    // 3. Bracketed with revision suffix and corporation prefix
    QCOMPARE(
        NvidiaDetector::cleanGpuName(
            QStringLiteral(
                "NVIDIA Corporation TU106 [GeForce RTX 2060 SUPER] (rev a1)"),
            QStringLiteral("NVIDIA Corporation")),
        QStringLiteral("NVIDIA GeForce RTX 2060 SUPER"));

    // 4. Ada Lovelace RTX 4090
    QCOMPARE(NvidiaDetector::cleanGpuName(
                 QStringLiteral("AD102 [GeForce RTX 4090]")),
             QStringLiteral("NVIDIA GeForce RTX 4090"));

    // 5. Intel integrated graphics
    QCOMPARE(NvidiaDetector::cleanGpuName(
                 QStringLiteral("Raptor Lake-S GT1 [UHD Graphics 770]"),
                 QStringLiteral("Intel Corporation")),
             QStringLiteral("Intel UHD Graphics 770"));

    // 6. AMD Radeon GPU
    QCOMPARE(NvidiaDetector::cleanGpuName(
                 QStringLiteral("Navi 21 [Radeon RX 6800/6800 XT / 6900 XT]"),
                 QStringLiteral("Advanced Micro Devices, Inc. [AMD/ATI]")),
             QStringLiteral("AMD Radeon RX 6800/6800 XT / 6900 XT"));

    // 7. Quadro GPU
    QCOMPARE(NvidiaDetector::cleanGpuName(QStringLiteral("Quadro RTX 4000")),
             QStringLiteral("NVIDIA Quadro RTX 4000"));
  }
};

QTEST_MAIN(TestDetector)
#include "test_detector.moc"
