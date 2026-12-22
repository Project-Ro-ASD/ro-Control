#include "detector.h"

#include "nvidiasupport.h"

#include "system/capabilityprobe.h"
#include "system/commandrunner.h"
#include "system/hardwareprobe.h"
#include "system/sessionutil.h"
#include "system/systeminfoprovider.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QRegularExpression>
#include <QTextStream>
#include <QtGlobal>

#include <optional>

namespace {

QString normalizedRpmDriverVersion(const QString &packageVersion) {
  QString version = packageVersion.trimmed();
  const int epochIndex = version.indexOf(QLatin1Char(':'));
  if (epochIndex >= 0) {
    version = version.mid(epochIndex + 1);
  }

  const int releaseIndex = version.indexOf(QLatin1Char('-'));
  if (releaseIndex > 0) {
    version = version.left(releaseIndex);
  }

  return version.trimmed();
}

QString overriddenSystemPath(const char *environmentVariable,
                             const QString &fallback) {
  const QString overridePath =
      qEnvironmentVariable(environmentVariable).trimmed();
  return overridePath.isEmpty() ? fallback : overridePath;
}

std::optional<bool> runningNvidiaModuleIsOpen() {
  QFile openRm(overriddenSystemPath(
      "RO_CONTROL_NVIDIA_OPENRM_PATH",
      QStringLiteral("/sys/module/nvidia/parameters/NVreg_OpenRm")));
  if (openRm.open(QIODevice::ReadOnly | QIODevice::Text)) {
    const QString value = QString::fromUtf8(openRm.readAll()).trimmed();
    if (value == QStringLiteral("1")) {
      return true;
    }
    if (value == QStringLiteral("0")) {
      return false;
    }
  }

  QFile procVersion(
      overriddenSystemPath("RO_CONTROL_NVIDIA_PROC_VERSION_PATH",
                           QStringLiteral("/proc/driver/nvidia/version")));
  if (!procVersion.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return std::nullopt;
  }

  const QString content = QString::fromUtf8(procVersion.readAll());
  if (content.contains(QStringLiteral("Open Kernel Module"),
                       Qt::CaseInsensitive)) {
    return true;
  }
  if (content.contains(QStringLiteral("NVRM version"), Qt::CaseInsensitive) ||
      content.contains(QStringLiteral("NVIDIA UNIX"), Qt::CaseInsensitive)) {
    return false;
  }
  return std::nullopt;
}

// A field of the NVIDIA module on disk for a kernel; empty when none is built.
QString builtModuleField(const QString &kernel, const QString &field) {
  if (!CapabilityProbe::isToolAvailable(QStringLiteral("modinfo")))
    return {};
  CommandRunner runner;
  const auto result =
      runner.run(QStringLiteral("modinfo"),
                 {QStringLiteral("-k"), kernel, QStringLiteral("-F"), field,
                  QStringLiteral("nvidia")});
  return result.success() ? result.stdout.trimmed() : QString();
}

// The file was already there when the computer started. Its modification time
// does not tell: packages set that to an older date.
bool predatesBoot(const QString &path) {
  QFile uptime(QStringLiteral("/proc/uptime"));
  const QFileInfo file(path);
  if (!file.exists() || !uptime.open(QIODevice::ReadOnly))
    return false;
  const double seconds = uptime.readAll().split(' ').value(0).toDouble();
  return seconds > 0 &&
         file.metadataChangeTime() <
             QDateTime::currentDateTime().addMSecs(-qRound64(seconds * 1000));
}

// akmods signs what it builds with a key of its own. Under Secure Boot the
// module only loads once that key is enrolled as a machine owner key.
QString detectSecureBootKeyState(const NvidiaDetector::GpuInfo &info) {
  if (info.secureBootKnown && !info.secureBootEnabled)
    return QStringLiteral("not_needed");
  if (!info.kernelModuleBuilt ||
      !CapabilityProbe::isToolAvailable(QStringLiteral("mokutil")))
    return QStringLiteral("unknown");

  const QString subject =
      builtModuleField(info.bootKernel, QStringLiteral("signer"));
  if (subject.isEmpty())
    return QStringLiteral("not_enrolled");

  CommandRunner runner;
  const auto listed = [&](const QString &option) {
    const auto keys = runner.run(QStringLiteral("mokutil"), {option});
    return keys.stdout.contains(QStringLiteral("CN=") + subject) ||
           keys.stdout.contains(QStringLiteral("CN = ") + subject);
  };
  if (listed(QStringLiteral("--list-enrolled")))
    return QStringLiteral("enrolled");
  if (listed(QStringLiteral("--list-new")))
    return QStringLiteral("pending_restart");
  return QStringLiteral("not_enrolled");
}

} // namespace

NvidiaDetector::NvidiaDetector(QObject *parent) : QObject(parent) {}

NvidiaDetector::GpuInfo NvidiaDetector::detect() const {
  GpuInfo info;

  info.displayAdapterName = detectDisplayAdapterName();
  info.name = detectGpuName();
  info.found = !info.name.isEmpty();
  info.driverVersion = detectDriverVersion();
  if (info.driverVersion.isEmpty()) {
    info.driverVersion = detectDriverPackageVersion();
  }
  info.driverPackageInstalled = detectDriverPackageInstalled();
  info.driverLoaded = isModuleLoaded(QStringLiteral("nvidia"));
  info.requiredBranch = NvidiaSupport::branchId(NvidiaSupport::systemBranch());
  detectModuleSource(info);
  info.secureBootEnabled = detectSecureBoot(&info.secureBootKnown);
  info.secureBootKeyState = detectSecureBootKeyState(info);
  info.driverStartFailed =
      info.kernelModuleBuilt && !info.driverLoaded &&
      info.bootKernel == QSysInfo::kernelVersion() &&
      info.secureBootKeyState != QStringLiteral("not_enrolled") &&
      info.secureBootKeyState != QStringLiteral("pending_restart") &&
      predatesBoot(
          builtModuleField(info.bootKernel, QStringLiteral("filename")));
  info.sessionType = SessionUtil::detectSessionType();

  return info;
}

bool NvidiaDetector::hasNvidiaGpu() const { return !detectGpuName().isEmpty(); }

QString NvidiaDetector::gpuName() const {
  return SystemInfoProvider::localizeGpuName(m_info.name);
}

QString NvidiaDetector::displayAdapterName() const {
  return SystemInfoProvider::localizeGpuName(m_info.displayAdapterName);
}

QString NvidiaDetector::localizeGpuName(const QString &rawName) {
  return SystemInfoProvider::localizeGpuName(rawName);
}

bool NvidiaDetector::isDriverInstalled() const {
  return !installedDriverVersion().isEmpty() || detectDriverPackageInstalled();
}

QString NvidiaDetector::installedDriverVersion() const {
  const QString activeVersion = detectDriverVersion();
  if (!activeVersion.isEmpty()) {
    return activeVersion;
  }
  return detectDriverPackageVersion();
}

QString NvidiaDetector::activeDriver() const {
  if (m_info.driverLoaded) {
    if (m_info.openKernelModulesInstalled) {
      return tr("NVIDIA Open Kernel Modules");
    }
    return tr("NVIDIA Driver");
  }
  if (m_info.driverPackageInstalled)
    return tr("Installed, Restart Required");
  return tr("Not Installed");
}

QString NvidiaDetector::installedDriverSource() const {
  if (m_info.closedSourceDriverInstalled && m_info.openSourceDriverInstalled) {
    return QStringLiteral("mixed");
  }
  if (m_info.closedSourceDriverInstalled) {
    return QStringLiteral("closed-source");
  }
  if (m_info.openSourceDriverInstalled) {
    return QStringLiteral("open-source");
  }
  return QStringLiteral("none");
}

QString NvidiaDetector::installedDriverSourceLabel() const {
  const QString source = installedDriverSource();
  if (source == QStringLiteral("closed-source")) {
    return tr("NVIDIA Proprietary Kernel Module detected");
  }
  if (source == QStringLiteral("open-source")) {
    return tr("NVIDIA Open Kernel Modules detected");
  }
  if (source == QStringLiteral("mixed")) {
    return tr("Mixed driver state detected");
  }
  return tr("No driver source detected");
}

QString NvidiaDetector::verificationReport() const {
  const QString gpuText = m_info.found ? m_info.name
                                       : (m_info.displayAdapterName.isEmpty()
                                              ? tr("Unavailable")
                                              : m_info.displayAdapterName);
  const QString versionText =
      m_info.driverVersion.isEmpty() ? tr("Unavailable") : m_info.driverVersion;

  return tr("GPU: %1\nDriver Version: %2\nSecure Boot: %3\nSession: %4\n"
            "Active Stack: %5")
      .arg(gpuText, versionText,
           m_info.secureBootKnown
               ? (m_info.secureBootEnabled ? tr("Enabled") : tr("Disabled"))
               : tr("Unknown"),
           m_info.sessionType.isEmpty() ? tr("Unknown") : m_info.sessionType,
           activeDriver());
}

void NvidiaDetector::refresh() {
  m_info = detect();
  emit infoChanged();
}

void NvidiaDetector::setDetectionResult(const GpuInfo &info) {
  m_info = info;
  emit infoChanged();
}

QString NvidiaDetector::cleanGpuName(const QString &rawName,
                                     const QString &vendor) {
  QString name = rawName.trimmed();
  if (name.isEmpty()) {
    return {};
  }

  // 1. If lspci bracket format like "TU106 [GeForce RTX 2060 SUPER]" or
  // "[GeForce RTX 3080]"
  static const QRegularExpression bracketRegex(
      QStringLiteral("\\[([^\\]]+)\\]"));
  const auto match = bracketRegex.match(name);
  if (match.hasMatch()) {
    name = match.captured(1).trimmed();
  }

  // 2. Strip revision suffixes like (rev a1), (rev 01), [rev a1], -ra1, etc.
  static const QRegularExpression revRegex(
      QStringLiteral(
          "\\s*\\(rev\\s+[a-f0-9]+\\)|\\s*\\[rev\\s+[a-f0-9]+\\]|\\s+-r[a-"
          "f0-9]+"),
      QRegularExpression::CaseInsensitiveOption);
  name.remove(revRegex);

  // 3. Clean up redundant vendor prefixes
  name.remove(QStringLiteral("NVIDIA Corporation "), Qt::CaseInsensitive);
  name.remove(QStringLiteral("NVIDIA Corp "), Qt::CaseInsensitive);
  name.remove(QStringLiteral("Intel Corporation "), Qt::CaseInsensitive);
  name.remove(QStringLiteral("Advanced Micro Devices, Inc. "),
              Qt::CaseInsensitive);
  name.remove(QStringLiteral("AMD/ATI "), Qt::CaseInsensitive);
  name = name.trimmed();

  // 4. Properly prefix with canonical vendor name
  const bool isNvidia =
      vendor.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ||
      rawName.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("GeForce"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("RTX"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("GTX"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("Quadro"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("Tesla"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("Titan"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("A100"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("H100"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("B200"), Qt::CaseInsensitive) ||
      name.startsWith(QStringLiteral("L40"), Qt::CaseInsensitive);

  if (isNvidia) {
    if (!name.startsWith(QStringLiteral("NVIDIA"), Qt::CaseInsensitive)) {
      name.prepend(QStringLiteral("NVIDIA "));
    }
  } else if (vendor.contains(QStringLiteral("Intel"), Qt::CaseInsensitive) ||
             rawName.contains(QStringLiteral("Intel"), Qt::CaseInsensitive)) {
    if (!name.startsWith(QStringLiteral("Intel"), Qt::CaseInsensitive)) {
      name.prepend(QStringLiteral("Intel "));
    }
  } else if (vendor.contains(QStringLiteral("AMD"), Qt::CaseInsensitive) ||
             vendor.contains(QStringLiteral("ATI"), Qt::CaseInsensitive) ||
             rawName.contains(QStringLiteral("Radeon"), Qt::CaseInsensitive)) {
    if (!name.startsWith(QStringLiteral("AMD"), Qt::CaseInsensitive)) {
      name.prepend(QStringLiteral("AMD "));
    }
  }

  // Normalize duplicate spaces
  static const QRegularExpression spacesRegex(QStringLiteral("\\s+"));
  name = name.replace(spacesRegex, QStringLiteral(" ")).trimmed();

  return name;
}

QString NvidiaDetector::detectGpuNameFromProc() {
  const QDir nvidiaGpusDir(QStringLiteral("/proc/driver/nvidia/gpus"));
  if (nvidiaGpusDir.exists()) {
    const QStringList gpuDirs =
        nvidiaGpusDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &dir : gpuDirs) {
      const QString infoPath =
          nvidiaGpusDir.filePath(dir) + QStringLiteral("/information");
      QFile file(infoPath);
      if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&file);
        while (!in.atEnd()) {
          const QString line = in.readLine().trimmed();
          if (line.startsWith(QStringLiteral("Model:"), Qt::CaseInsensitive)) {
            const QString model = line.mid(6).trimmed();
            if (!model.isEmpty()) {
              return cleanGpuName(model, QStringLiteral("NVIDIA"));
            }
          }
        }
      }
    }
  }
  return {};
}

QString queryLspciMachineReadable() {
  return RoControl::HardwareProbe::queryLspciMachineReadable();
}

QString NvidiaDetector::detectDisplayAdapterName() const {
  const QString output = queryLspciMachineReadable();
  if (output.isEmpty()) {
    return {};
  }

  const QStringList lines = output.split(QLatin1Char('\n'));
  for (const QString &line : lines) {
    if (line.contains(QStringLiteral("VGA"), Qt::CaseInsensitive) ||
        line.contains(QStringLiteral("3D controller"), Qt::CaseInsensitive) ||
        line.contains(QStringLiteral("Display controller"),
                      Qt::CaseInsensitive)) {
      static const QRegularExpression re(QStringLiteral("\"([^\"]+)\""));
      auto it = re.globalMatch(line);
      QStringList parts;
      while (it.hasNext())
        parts << it.next().captured(1);

      if (parts.size() >= 3) {
        const QString vendor = parts.size() >= 2 ? parts[1] : QString();
        return cleanGpuName(parts[2], vendor);
      }
    }
  }

  return {};
}

QString NvidiaDetector::detectGpuName() const {
  // 1. Check direct Linux /proc/driver/nvidia/gpus/*/information (instant &
  // kernel-backed)
  const QString procName = detectGpuNameFromProc();
  if (!procName.isEmpty()) {
    return procName;
  }

  CommandRunner runner;

  // 2. Query nvidia-smi tool if available
  if (CapabilityProbe::isToolAvailable(QStringLiteral("nvidia-smi"))) {
    const auto result = runner.run(QStringLiteral("nvidia-smi"),
                                   {QStringLiteral("--query-gpu=name"),
                                    QStringLiteral("--format=csv,noheader")});
    if (result.success() && !result.stdout.trimmed().isEmpty()) {
      const QString name =
          result.stdout.split(QLatin1Char('\n')).value(0).trimmed();
      if (!name.isEmpty()) {
        return cleanGpuName(name, QStringLiteral("NVIDIA"));
      }
    }
  }

  // 3. Fallback to lspci (reuses short-lived cached lspci -mm output)
  const QString lspciOutput = queryLspciMachineReadable();
  if (!lspciOutput.isEmpty()) {
    const QStringList lines = lspciOutput.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
      if (line.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) &&
          (line.contains(QStringLiteral("VGA"), Qt::CaseInsensitive) ||
           line.contains(QStringLiteral("3D controller"),
                         Qt::CaseInsensitive) ||
           line.contains(QStringLiteral("Display controller"),
                         Qt::CaseInsensitive))) {
        static const QRegularExpression re(QStringLiteral("\"([^\"]+)\""));
        auto it = re.globalMatch(line);
        QStringList parts;
        while (it.hasNext())
          parts << it.next().captured(1);

        if (parts.size() >= 3) {
          const QString vendor =
              parts.size() >= 2 ? parts[1] : QStringLiteral("NVIDIA");
          return cleanGpuName(parts[2], vendor);
        }
      }
    }
  }

  return {};
}

QString NvidiaDetector::detectDriverVersion() const {
  // 1. Direct sysfs module version
  QFile sysModuleVersion(QStringLiteral("/sys/module/nvidia/version"));
  if (sysModuleVersion.open(QIODevice::ReadOnly | QIODevice::Text)) {
    const QString ver = QString::fromUtf8(sysModuleVersion.readAll()).trimmed();
    if (!ver.isEmpty()) {
      return ver;
    }
  }

  // 2. Direct proc driver nvidia version
  QFile procVersion(QStringLiteral("/proc/driver/nvidia/version"));
  if (procVersion.open(QIODevice::ReadOnly | QIODevice::Text)) {
    const QString content = QString::fromUtf8(procVersion.readAll());
    static const QRegularExpression re(
        QStringLiteral(R"(NVRM\s+version:.*?(\d+\.\d+(?:\.\d+)?))"),
        QRegularExpression::CaseInsensitiveOption);
    const auto match = re.match(content);
    if (match.hasMatch()) {
      return match.captured(1).trimmed();
    }
  }

  CommandRunner runner;

  if (CapabilityProbe::isToolAvailable(QStringLiteral("nvidia-smi"))) {
    const auto result =
        runner.run(QStringLiteral("nvidia-smi"),
                   {QStringLiteral("--query-gpu=driver_version"),
                    QStringLiteral("--format=csv,noheader")});

    if (result.success() && !result.stdout.trimmed().isEmpty())
      return result.stdout.trimmed();
  }

  return RoControl::HardwareProbe::queryModuleVersion(QStringLiteral("nvidia"));
}

struct InstalledPackagesSnapshot {
  QSet<QString> installedPackages;
  QString detectedVersion;
  QString branch;
};

InstalledPackagesSnapshot queryInstalledDriverPackages() {
  // The userspace package names the version users see, so it comes first.
  static const QStringList kNvidiaPackages =
      NvidiaSupport::userspacePackages() + NvidiaSupport::kernelPackages();

  const auto rpmSnap =
      RoControl::HardwareProbe::queryRpmPackages(kNvidiaPackages);
  InstalledPackagesSnapshot snapshot;
  snapshot.installedPackages = rpmSnap.installedPackages;
  for (const QString &pkg : kNvidiaPackages) {
    const auto it = rpmSnap.installedVersions.constFind(pkg);
    if (it != rpmSnap.installedVersions.cend() && !it->isEmpty()) {
      snapshot.detectedVersion = normalizedRpmDriverVersion(*it);
      const QString suffix = pkg.section(QLatin1Char('-'), -1);
      snapshot.branch = suffix.endsWith(QStringLiteral("xx"))
                            ? suffix
                            : QStringLiteral("current");
      break;
    }
  }

  // Two kernel packages build two modules with the same name. Releases up to
  // 1.4.3 left akmod-nvidia-open next to akmod-nvidia.
  int kernelPackages = 0;
  for (const QString &pkg : NvidiaSupport::kernelPackages())
    kernelPackages += snapshot.installedPackages.contains(pkg) ? 1 : 0;
  if (kernelPackages > 1)
    snapshot.branch = QStringLiteral("mixed");
  return snapshot;
}

QString NvidiaDetector::detectDriverPackageVersion() const {
  const auto snapshot = queryInstalledDriverPackages();
  return snapshot.detectedVersion;
}

bool NvidiaDetector::detectDriverPackageInstalled() const {
  const auto snapshot = queryInstalledDriverPackages();
  return !snapshot.installedPackages.isEmpty();
}

// akmod-nvidia builds the open or the closed kernel module depending on the
// GPU, so only the module itself tells which one is in use.
void NvidiaDetector::detectModuleSource(GpuInfo &info) const {
  const auto packages = queryInstalledDriverPackages();
  info.installedBranch = packages.branch;
  info.installedPackageVersion = packages.detectedVersion;

  // After an update the previous version's module can still be on disk. With
  // the new packages it does not work, so it does not count as built.
  info.bootKernel = RoControl::HardwareProbe::bootKernelRelease();
  const QString version =
      builtModuleField(info.bootKernel, QStringLiteral("version"));
  info.kernelModuleBuilt =
      !version.isEmpty() && (info.installedPackageVersion.isEmpty() ||
                             version == info.installedPackageVersion);
  info.kernelModuleBuilding =
      !info.kernelModuleBuilt &&
      RoControl::HardwareProbe::kernelModuleBuildRunning();

  std::optional<bool> open;
  if (info.driverLoaded)
    open = runningNvidiaModuleIsOpen();
  if (!open.has_value() && info.kernelModuleBuilt)
    open = builtModuleField(info.bootKernel, QStringLiteral("license"))
               .contains(QStringLiteral("GPL"));
  if (!open.has_value() &&
      packages.installedPackages.contains(QStringLiteral("akmod-nvidia-open")))
    open = true;
  // Installed but not built yet: the branch decides what akmods will build.
  if (!open.has_value() && !packages.branch.isEmpty())
    open = packages.branch == QStringLiteral("current");
  if (!open.has_value() && info.driverLoaded)
    open = false;

  info.openSourceDriverInstalled = open.value_or(false);
  info.closedSourceDriverInstalled = open.has_value() && !open.value();
  info.openKernelModulesInstalled = info.openSourceDriverInstalled;
}

bool NvidiaDetector::isModuleLoaded(const QString &moduleName) const {
  return RoControl::HardwareProbe::isKernelModuleLoaded(moduleName);
}

bool NvidiaDetector::detectSecureBoot(bool *known) const {
  bool enabled = false;
  bool efivarsKnown = false;
  if (detectSecureBootFromEfivars(&enabled, &efivarsKnown)) {
    if (known != nullptr) {
      *known = efivarsKnown;
    }
    return enabled;
  }

  const QString mokutilPath =
      CommandRunner::resolveProgramPath(QStringLiteral("mokutil"));
  const QString bootctlPath =
      CommandRunner::resolveProgramPath(QStringLiteral("bootctl"));
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_SECURE_BOOT_EFIVAR_PATH").trimmed();
  const QString cacheKey = mokutilPath + QLatin1Char('|') + bootctlPath +
                           QLatin1Char('|') + overridePath;

  static QMutex sbMutex;
  static QElapsedTimer sbTimer;
  static bool sbCacheValid = false;
  static QString sbCachedKey;
  static bool sbCachedEnabled = false;
  static bool sbCachedKnown = false;

  QMutexLocker locker(&sbMutex);
  if (overridePath.isEmpty() && sbCacheValid && sbCachedKey == cacheKey &&
      sbTimer.isValid() && sbTimer.elapsed() < 30000) {
    if (known != nullptr) {
      *known = sbCachedKnown;
    }
    return sbCachedEnabled;
  }

  auto storeAndReturn = [&](bool isEnabled, bool isKnown) {
    sbCachedEnabled = isEnabled;
    sbCachedKnown = isKnown;
    sbCachedKey = cacheKey;
    sbTimer.start();
    sbCacheValid = overridePath.isEmpty();
    if (known != nullptr) {
      *known = isKnown;
    }
    return isEnabled;
  };

  CommandRunner runner;

  if (!mokutilPath.isEmpty()) {
    const auto result =
        runner.run(QStringLiteral("mokutil"), {QStringLiteral("--sb-state")});
    // mokutil outputs: "SecureBoot enabled\n" or "SecureBoot disabled\n"
    // After toLower(): "secureboot enabled" or "secureboot disabled"
    const QString combined =
        (result.stdout + QLatin1Char(' ') + result.stderr).toLower().trimmed();

    if (combined.contains(QStringLiteral("secureboot enabled"))) {
      return storeAndReturn(true, true);
    }
    if (combined.contains(QStringLiteral("secureboot disabled"))) {
      return storeAndReturn(false, true);
    }
    // mokutil present but output unrecognized — do not mark as known
  }

  if (!bootctlPath.isEmpty()) {
    const auto result =
        runner.run(QStringLiteral("bootctl"), {QStringLiteral("status")});
    if (result.success()) {
      static const QRegularExpression sbRegex(
          QStringLiteral(R"(Secure\s*Boot:\s*(enabled|disabled))"),
          QRegularExpression::CaseInsensitiveOption);
      const auto match = sbRegex.match(result.stdout);
      if (match.hasMatch()) {
        return storeAndReturn(
            match.captured(1).compare(QStringLiteral("enabled"),
                                      Qt::CaseInsensitive) == 0,
            true);
      }
    }
  }

  return storeAndReturn(false, false);
}

bool NvidiaDetector::detectSecureBootFromEfivars(bool *enabled,
                                                 bool *known) const {
  if (enabled == nullptr || known == nullptr) {
    return false;
  }

  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_SECURE_BOOT_EFIVAR_PATH").trimmed();
  QString secureBootPath = overridePath;
  if (secureBootPath.isEmpty()) {
    QDir efivarsDir(QStringLiteral("/sys/firmware/efi/efivars"));
    const QStringList entries = efivarsDir.entryList(
        {QStringLiteral("SecureBoot-*")}, QDir::Files, QDir::Name);
    if (!entries.isEmpty()) {
      secureBootPath = efivarsDir.filePath(entries.constFirst());
    }
  }

  if (!secureBootPath.isEmpty()) {
    QFile file(secureBootPath);
    if (file.open(QIODevice::ReadOnly)) {
      const QByteArray raw = file.readAll();
      if (raw.size() >= 5) {
        *enabled = raw.at(4) != 0;
        *known = true;
        return true;
      }
    }
  }

  // Legacy sysfs efivars (/sys/firmware/efi/vars/SecureBoot/data)
  QFile legacyFile(QStringLiteral("/sys/firmware/efi/vars/SecureBoot/data"));
  if (legacyFile.open(QIODevice::ReadOnly)) {
    const QByteArray raw = legacyFile.readAll();
    if (!raw.isEmpty()) {
      *enabled = raw.at(0) != 0;
      *known = true;
      return true;
    }
  }

  return false;
}
