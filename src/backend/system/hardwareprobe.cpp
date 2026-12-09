#include "hardwareprobe.h"

#include "commandrunner.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QMutex>
#include <QRegularExpression>
#include <QTextStream>

#include <atomic>

#if defined(Q_OS_LINUX)
#include <sys/utsname.h>
#endif

namespace RoControl {
namespace HardwareProbe {

namespace {

constexpr qint64 kLspciCacheTtlMs = 15000;
constexpr qint64 kRpmCacheTtlMs = 5000;
constexpr qint64 kModinfoCacheTtlMs = 10000;

std::atomic<quint64> g_driverCacheGen{0};
std::atomic<quint64> g_hardwareCacheGen{0};

QMutex g_lspciMutex;
QElapsedTimer g_lspciTimer;
bool g_lspciValid = false;
QString g_lspciPath;
QString g_lspciOutput;
QList<PciDeviceInfo> g_pciDevices;
QList<GpuHardwareIdentity> g_gpuIdentities;

QMutex g_dmiMutex;
bool g_dmiValid = false;
DmiInfo g_dmiInfo;

QMutex g_platformMutex;
bool g_platformValid = false;
SystemPlatformInfo g_platformInfo;

struct ModinfoCacheEntry {
  QString path;
  QString version;
  QElapsedTimer timer;
  bool valid = false;
};
QMutex g_modinfoMutex;
QHash<QString, ModinfoCacheEntry> g_modinfoCache;

struct RpmCacheEntry {
  QString rpmPath;
  RpmPackageSnapshot snapshot;
  QElapsedTimer timer;
  bool valid = false;
};
QMutex g_rpmMutex;
QHash<QString, RpmCacheEntry> g_rpmCache;

QString readTrimmedFile(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }
  return QString::fromUtf8(file.readAll()).trimmed();
}

QString normalizeVendorName(const QString &rawVendor, const QString &rawName) {
  if (rawVendor.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ||
      rawName.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive)) {
    return QStringLiteral("NVIDIA");
  }
  if (rawVendor.contains(QStringLiteral("Intel"), Qt::CaseInsensitive) ||
      rawName.contains(QStringLiteral("Intel"), Qt::CaseInsensitive)) {
    return QStringLiteral("Intel");
  }
  if (rawVendor.contains(QStringLiteral("AMD"), Qt::CaseInsensitive) ||
      rawVendor.contains(QStringLiteral("ATI Technologies"),
                         Qt::CaseInsensitive) ||
      rawVendor.contains(QStringLiteral("AMD/ATI"), Qt::CaseInsensitive) ||
      rawVendor.contains(QStringLiteral("Advanced Micro Devices"),
                         Qt::CaseInsensitive) ||
      rawName.contains(QStringLiteral("Radeon"), Qt::CaseInsensitive)) {
    return QStringLiteral("AMD");
  }
  return rawVendor.trimmed();
}

QString cleanModelName(const QString &rawName, const QString &canonicalVendor) {
  QString name = rawName.trimmed();
  if (name.isEmpty()) {
    return {};
  }

  static const QRegularExpression bracketRegex(
      QStringLiteral("\\[([^\\]]+)\\]"));
  const auto match = bracketRegex.match(name);
  if (match.hasMatch()) {
    name = match.captured(1).trimmed();
  }

  static const QRegularExpression revRegex(
      QStringLiteral(
          "\\s*\\(rev\\s+[a-f0-9]+\\)|\\s*\\[rev\\s+[a-f0-9]+\\]|\\s+-r[a-"
          "f0-9]+"),
      QRegularExpression::CaseInsensitiveOption);
  name.remove(revRegex);

  name.remove(QStringLiteral("NVIDIA Corporation "), Qt::CaseInsensitive);
  name.remove(QStringLiteral("NVIDIA Corp "), Qt::CaseInsensitive);
  name.remove(QStringLiteral("Intel Corporation "), Qt::CaseInsensitive);
  name.remove(QStringLiteral("Advanced Micro Devices, Inc. "),
              Qt::CaseInsensitive);
  name.remove(QStringLiteral("AMD/ATI "), Qt::CaseInsensitive);
  name = name.trimmed();

  if (!canonicalVendor.isEmpty() &&
      !name.startsWith(canonicalVendor, Qt::CaseInsensitive)) {
    if (canonicalVendor == QStringLiteral("NVIDIA") ||
        canonicalVendor == QStringLiteral("Intel") ||
        canonicalVendor == QStringLiteral("AMD")) {
      name.prepend(canonicalVendor + QLatin1Char(' '));
    }
  }

  static const QRegularExpression spacesRegex(QStringLiteral("\\s+"));
  return name.replace(spacesRegex, QStringLiteral(" ")).trimmed();
}

bool isDisplayClass(const QString &deviceClass) {
  return deviceClass.contains(QStringLiteral("VGA"), Qt::CaseInsensitive) ||
         deviceClass.contains(QStringLiteral("3D controller"),
                              Qt::CaseInsensitive) ||
         deviceClass.contains(QStringLiteral("Display controller"),
                              Qt::CaseInsensitive);
}

bool isLikelyIntegratedGpu(const QString &vendor, const QString &deviceName) {
  const QString combined = vendor + QLatin1Char(' ') + deviceName;
  if (combined.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive)) {
    return false;
  }
  if (combined.contains(QStringLiteral("Intel"), Qt::CaseInsensitive)) {
    return !combined.contains(QStringLiteral("Arc A"), Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("Arc B"), Qt::CaseInsensitive);
  }
  if (combined.contains(QStringLiteral("AMD"), Qt::CaseInsensitive) ||
      combined.contains(QStringLiteral("ATI"), Qt::CaseInsensitive)) {
    return combined.contains(QStringLiteral("Radeon Graphics"),
                             Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Vega"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Cezanne"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Renoir"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Phoenix"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Raphael"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Rembrandt"),
                             Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Picasso"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Lucienne"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Barcelo"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Hawk Point"),
                             Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Strix"), Qt::CaseInsensitive);
  }
  return false;
}

QString fullPciSlotAddress(const QString &slot) {
  const QString trimmed = slot.trimmed();
  if (trimmed.isEmpty()) {
    return {};
  }
  if (trimmed.count(QLatin1Char(':')) == 1) {
    return QStringLiteral("0000:") + trimmed;
  }
  return trimmed;
}

void parseLspciLocked(const QString &output) {
  g_pciDevices.clear();
  g_gpuIdentities.clear();
  if (output.isEmpty()) {
    return;
  }

  static const QRegularExpression quotedRe(QStringLiteral("\"([^\"]*)\""));
  const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (const QString &line : lines) {
    const int firstSpace = line.indexOf(QLatin1Char(' '));
    const QString slot =
        firstSpace > 0 ? line.left(firstSpace).trimmed() : QString();

    QStringList fields;
    auto it = quotedRe.globalMatch(line);
    while (it.hasNext()) {
      fields.append(it.next().captured(1));
    }
    if (fields.size() < 3) {
      continue;
    }

    PciDeviceInfo dev;
    dev.slot = slot;
    dev.deviceClass = fields.at(0);
    dev.vendorName = fields.at(1);
    dev.deviceName = fields.at(2);
    dev.isDisplayController = isDisplayClass(dev.deviceClass);

#if defined(Q_OS_LINUX)
    if (!slot.isEmpty()) {
      const QString sysDir =
          QStringLiteral("/sys/bus/pci/devices/") + fullPciSlotAddress(slot);
      dev.vendorId = readTrimmedFile(sysDir + QStringLiteral("/vendor"));
      dev.deviceId = readTrimmedFile(sysDir + QStringLiteral("/device"));
    }
#endif
    g_pciDevices.append(dev);

    if (dev.isDisplayController) {
      GpuHardwareIdentity gpu;
      gpu.pciSlot = fullPciSlotAddress(dev.slot);
      gpu.vendor = normalizeVendorName(dev.vendorName, dev.deviceName);
      gpu.vendorId = dev.vendorId;
      gpu.deviceId = dev.deviceId;
      gpu.rawName = dev.deviceName;
      gpu.model = cleanModelName(dev.deviceName, gpu.vendor);
      gpu.integrated = isLikelyIntegratedGpu(dev.vendorName, dev.deviceName);
      if (!gpu.pciSlot.isEmpty()) {
        gpu.hardwareId = QStringLiteral("pci:") + gpu.pciSlot;
      } else if (!gpu.vendorId.isEmpty() && !gpu.deviceId.isEmpty()) {
        gpu.hardwareId =
            QStringLiteral("pci:%1:%2").arg(gpu.vendorId, gpu.deviceId);
      } else {
        gpu.hardwareId = QStringLiteral("gpu:%1").arg(g_gpuIdentities.size());
      }
      g_gpuIdentities.append(gpu);
    }
  }
}

void ensureLspciLoadedLocked(bool forceRefresh) {
  const QString lspciPath =
      CommandRunner::resolveProgramPath(QStringLiteral("lspci"));
  if (lspciPath.isEmpty()) {
    g_lspciOutput.clear();
    g_pciDevices.clear();
    g_gpuIdentities.clear();
    g_lspciPath.clear();
    g_lspciValid = false;
    return;
  }

  if (!forceRefresh && g_lspciValid && g_lspciPath == lspciPath &&
      g_lspciTimer.isValid() && g_lspciTimer.elapsed() < kLspciCacheTtlMs) {
    return;
  }

  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 1500;
  const auto result =
      runner.run(QStringLiteral("lspci"), {QStringLiteral("-mm")}, opts);
  g_lspciOutput = result.success() ? result.stdout : QString();
  g_lspciPath = lspciPath;
  g_lspciTimer.start();
  g_lspciValid = true;
  parseLspciLocked(g_lspciOutput);
}

} // namespace

QJsonObject PciDeviceInfo::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("slot"), slot);
  obj.insert(QStringLiteral("deviceClass"), deviceClass);
  obj.insert(QStringLiteral("vendorName"), vendorName);
  obj.insert(QStringLiteral("deviceName"), deviceName);
  if (!vendorId.isEmpty()) {
    obj.insert(QStringLiteral("vendorId"), vendorId);
  }
  if (!deviceId.isEmpty()) {
    obj.insert(QStringLiteral("deviceId"), deviceId);
  }
  obj.insert(QStringLiteral("isDisplayController"), isDisplayController);
  return obj;
}

QJsonObject GpuHardwareIdentity::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("hardwareId"), hardwareId);
  obj.insert(QStringLiteral("pciSlot"), pciSlot);
  obj.insert(QStringLiteral("vendor"), vendor);
  if (!vendorId.isEmpty()) {
    obj.insert(QStringLiteral("vendorId"), vendorId);
  }
  if (!deviceId.isEmpty()) {
    obj.insert(QStringLiteral("deviceId"), deviceId);
  }
  obj.insert(QStringLiteral("model"), model);
  obj.insert(QStringLiteral("integrated"), integrated);
  return obj;
}

QJsonObject DmiInfo::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("boardVendor"), boardVendor);
  obj.insert(QStringLiteral("boardName"), boardName);
  obj.insert(QStringLiteral("sysVendor"), sysVendor);
  obj.insert(QStringLiteral("productName"), productName);
  obj.insert(QStringLiteral("biosVersion"), biosVersion);
  obj.insert(QStringLiteral("biosDate"), biosDate);
  obj.insert(QStringLiteral("chassisType"), chassisType);
  obj.insert(QStringLiteral("chassisVendor"), chassisVendor);
  return obj;
}

QJsonObject SystemPlatformInfo::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("osPrettyName"), osPrettyName);
  obj.insert(QStringLiteral("distroId"), distroId);
  obj.insert(QStringLiteral("distroVersion"), distroVersion);
  obj.insert(QStringLiteral("kernelRelease"), kernelRelease);
  obj.insert(QStringLiteral("architecture"), architecture);
  obj.insert(QStringLiteral("isRoKernel"), isRoKernel);
  return obj;
}

QJsonObject HardwareCapabilities::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("gpuCount"), gpuCount);
  obj.insert(QStringLiteral("hasNvidiaGpu"), hasNvidiaGpu);
  obj.insert(QStringLiteral("hasAmdGpu"), hasAmdGpu);
  obj.insert(QStringLiteral("hasIntelGpu"), hasIntelGpu);
  obj.insert(QStringLiteral("hasNvidiaSmi"), hasNvidiaSmi);
  obj.insert(QStringLiteral("hasLspci"), hasLspci);
  obj.insert(QStringLiteral("hasRpm"), hasRpm);
  obj.insert(QStringLiteral("hasDnf"), hasDnf);
  obj.insert(QStringLiteral("supportsRoAsdNvidiaDriverFlow"),
             supportsRoAsdNvidiaDriverFlow);
  obj.insert(QStringLiteral("architecture"), architecture);
  return obj;
}

QString queryLspciMachineReadable(bool forceRefresh) {
  QMutexLocker locker(&g_lspciMutex);
  ensureLspciLoadedLocked(forceRefresh);
  return g_lspciOutput;
}

QList<PciDeviceInfo> queryPciDevices(bool forceRefresh) {
  QMutexLocker locker(&g_lspciMutex);
  ensureLspciLoadedLocked(forceRefresh);
  return g_pciDevices;
}

QList<GpuHardwareIdentity> queryGpuIdentities(bool forceRefresh) {
  QMutexLocker locker(&g_lspciMutex);
  ensureLspciLoadedLocked(forceRefresh);
  return g_gpuIdentities;
}

DmiInfo queryDmiInfo(bool forceRefresh) {
  QMutexLocker locker(&g_dmiMutex);
  if (!forceRefresh && g_dmiValid) {
    return g_dmiInfo;
  }

  DmiInfo info;
#if defined(Q_OS_LINUX)
  info.boardVendor =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/board_vendor"));
  info.boardName =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/board_name"));
  info.sysVendor =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/sys_vendor"));
  info.productName =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/product_name"));
  info.biosVersion =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/bios_version"));
  info.biosDate =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/bios_date"));
  info.chassisType =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/chassis_type"));
  info.chassisVendor =
      readTrimmedFile(QStringLiteral("/sys/class/dmi/id/chassis_vendor"));
#endif

  g_dmiInfo = info;
  g_dmiValid = true;
  return g_dmiInfo;
}

SystemPlatformInfo queryPlatformInfo(bool forceRefresh) {
  QMutexLocker locker(&g_platformMutex);
  if (!forceRefresh && g_platformValid) {
    return g_platformInfo;
  }

  SystemPlatformInfo info;
  info.architecture = CapabilityProbe::normalizedCpuArchitecture();

#if defined(Q_OS_LINUX)
  QFile osRelease(QStringLiteral("/etc/os-release"));
  if (osRelease.open(QIODevice::ReadOnly | QIODevice::Text)) {
    QTextStream in(&osRelease);
    while (!in.atEnd()) {
      const QString line = in.readLine().trimmed();
      const auto extractQuoted = [&line](const QString &prefix) -> QString {
        QString val = line.mid(prefix.size()).trimmed();
        if (val.size() >= 2 && val.startsWith(QLatin1Char('"')) &&
            val.endsWith(QLatin1Char('"'))) {
          val = val.mid(1, val.size() - 2);
        }
        return val;
      };
      if (line.startsWith(QStringLiteral("PRETTY_NAME="))) {
        info.osPrettyName = extractQuoted(QStringLiteral("PRETTY_NAME="));
      } else if (line.startsWith(QStringLiteral("ID="))) {
        info.distroId = extractQuoted(QStringLiteral("ID="));
      } else if (line.startsWith(QStringLiteral("VERSION_ID="))) {
        info.distroVersion = extractQuoted(QStringLiteral("VERSION_ID="));
      }
    }
  }

  struct utsname uts{};
  if (uname(&uts) == 0) {
    info.kernelRelease = QString::fromLocal8Bit(uts.release).trimmed();
    info.isRoKernel = info.kernelRelease.contains(QStringLiteral("ro-kernel"),
                                                  Qt::CaseInsensitive) ||
                      info.kernelRelease.contains(QStringLiteral("roasd"),
                                                  Qt::CaseInsensitive);
  }
#endif

  g_platformInfo = info;
  g_platformValid = true;
  return g_platformInfo;
}

bool isKernelModuleLoaded(const QString &moduleName) {
  const QString trimmed = moduleName.trimmed();
  if (trimmed.isEmpty()) {
    return false;
  }

  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_PROC_MODULES_PATH").trimmed();
  const QString modulesPath =
      overridePath.isEmpty() ? QStringLiteral("/proc/modules") : overridePath;

  QFile file(modulesPath);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return false;
  }

  QTextStream in(&file);
  while (!in.atEnd()) {
    const QString line = in.readLine();
    if (line.startsWith(trimmed + QLatin1Char(' '))) {
      return true;
    }
  }
  return false;
}

QString queryModuleVersion(const QString &moduleName, bool forceRefresh) {
  const QString trimmed = moduleName.trimmed();
  if (trimmed.isEmpty()) {
    return {};
  }

  const QString sysVersion =
      readTrimmedFile(QStringLiteral("/sys/module/%1/version").arg(trimmed));
  if (!sysVersion.isEmpty()) {
    return sysVersion;
  }

  const QString modinfoPath =
      CommandRunner::resolveProgramPath(QStringLiteral("modinfo"));
  if (modinfoPath.isEmpty()) {
    return {};
  }

  QMutexLocker locker(&g_modinfoMutex);
  auto it = g_modinfoCache.find(trimmed);
  if (!forceRefresh && it != g_modinfoCache.end() && it->valid &&
      it->path == modinfoPath && it->timer.isValid() &&
      it->timer.elapsed() < kModinfoCacheTtlMs) {
    return it->version;
  }

  CommandRunner runner;
  const auto res = runner.run(QStringLiteral("modinfo"), {trimmed});
  QString version;
  if (res.success()) {
    static const QRegularExpression re(QStringLiteral("^version:\\s+(.+)$"),
                                       QRegularExpression::MultilineOption);
    const auto match = re.match(res.stdout);
    if (match.hasMatch()) {
      version = match.captured(1).trimmed();
    }
  }

  ModinfoCacheEntry entry;
  entry.path = modinfoPath;
  entry.version = version;
  entry.timer.start();
  entry.valid = true;
  g_modinfoCache.insert(trimmed, entry);
  return version;
}

RpmPackageSnapshot queryRpmPackages(const QStringList &packageNames,
                                    bool forceRefresh) {
  RpmPackageSnapshot empty;
  if (packageNames.isEmpty()) {
    return empty;
  }

  QStringList sorted = packageNames;
  sorted.removeDuplicates();
  sorted.sort();
  const QString cacheKey = sorted.join(QLatin1Char(','));

  const QString rpmPath =
      CommandRunner::resolveProgramPath(QStringLiteral("rpm"));
  if (rpmPath.isEmpty()) {
    return empty;
  }

  QMutexLocker locker(&g_rpmMutex);
  auto it = g_rpmCache.find(cacheKey);
  if (!forceRefresh && it != g_rpmCache.end() && it->valid &&
      it->rpmPath == rpmPath && it->timer.isValid() &&
      it->timer.elapsed() < kRpmCacheTtlMs) {
    return it->snapshot;
  }

  RpmPackageSnapshot snap;
  snap.rpmAvailable = true;
  snap.capturedAtUtcMs = QDateTime::currentMSecsSinceEpoch();

  QStringList args = {
      QStringLiteral("-q"), QStringLiteral("--qf"),
      QStringLiteral("%{NAME}|%{EPOCH}:%{VERSION}-%{RELEASE}\n")};
  args.append(sorted);

  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 1500;
  const auto result = runner.run(QStringLiteral("rpm"), args, opts);
  if (result.success() || !result.stdout.isEmpty()) {
    const QStringList lines =
        result.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
      if (line.contains(QStringLiteral("is not installed"))) {
        continue;
      }
      const QStringList parts = line.split(QLatin1Char('|'));
      if (parts.size() >= 2) {
        const QString pkgName = parts.at(0).trimmed();
        const QString rawVer = parts.at(1).trimmed();
        if (!pkgName.isEmpty()) {
          snap.installedPackages.insert(pkgName);
          snap.installedVersions.insert(pkgName, rawVer);
        }
      }
    }
  }

  RpmCacheEntry entry;
  entry.rpmPath = rpmPath;
  entry.snapshot = snap;
  entry.timer.start();
  entry.valid = true;
  g_rpmCache.insert(cacheKey, entry);
  return snap;
}

CapabilityProbe::ToolStatus probeTool(const QString &program) {
  return CapabilityProbe::probeTool(program);
}

bool isToolAvailable(const QString &program) {
  return CapabilityProbe::isToolAvailable(program);
}

HardwareCapabilities queryCapabilities(bool forceRefresh) {
  HardwareCapabilities caps;
  const auto gpus = queryGpuIdentities(forceRefresh);
  caps.gpuCount = static_cast<int>(gpus.size());
  for (const auto &gpu : gpus) {
    if (gpu.vendor == QStringLiteral("NVIDIA")) {
      caps.hasNvidiaGpu = true;
    } else if (gpu.vendor == QStringLiteral("AMD")) {
      caps.hasAmdGpu = true;
    } else if (gpu.vendor == QStringLiteral("Intel")) {
      caps.hasIntelGpu = true;
    }
  }
  caps.hasNvidiaSmi = isToolAvailable(QStringLiteral("nvidia-smi"));
  caps.hasLspci = isToolAvailable(QStringLiteral("lspci"));
  caps.hasRpm = isToolAvailable(QStringLiteral("rpm"));
  caps.hasDnf = isToolAvailable(QStringLiteral("dnf"));
  caps.supportsRoAsdNvidiaDriverFlow =
      CapabilityProbe::supportsRoAsdNvidiaDriverFlow();
  caps.architecture = CapabilityProbe::normalizedCpuArchitecture();
  return caps;
}

void invalidateDriverCaches() {
  {
    QMutexLocker locker(&g_rpmMutex);
    g_rpmCache.clear();
  }
  {
    QMutexLocker locker(&g_modinfoMutex);
    g_modinfoCache.clear();
  }
  g_driverCacheGen.fetch_add(1, std::memory_order_relaxed);
}

void invalidateHardwareCaches() {
  {
    QMutexLocker locker(&g_lspciMutex);
    g_lspciValid = false;
    g_lspciOutput.clear();
    g_pciDevices.clear();
    g_gpuIdentities.clear();
  }
  {
    QMutexLocker locker(&g_dmiMutex);
    g_dmiValid = false;
  }
  {
    QMutexLocker locker(&g_platformMutex);
    g_platformValid = false;
  }
  g_hardwareCacheGen.fetch_add(1, std::memory_order_relaxed);
}

void invalidateAllCaches() {
  invalidateDriverCaches();
  invalidateHardwareCaches();
}

quint64 driverCacheGeneration() {
  return g_driverCacheGen.load(std::memory_order_relaxed);
}

quint64 hardwareCacheGeneration() {
  return g_hardwareCacheGen.load(std::memory_order_relaxed);
}

} // namespace HardwareProbe
} // namespace RoControl
