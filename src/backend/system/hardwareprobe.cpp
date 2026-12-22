#include "hardwareprobe.h"

#include "commandrunner.h"
#include "drivers/rpmversion.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMap>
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
constexpr qint64 kRpmCacheTtlMs = 15000;
constexpr qint64 kModinfoCacheTtlMs = 15000;
constexpr qint64 kKernelInfoCacheTtlMs = 30000;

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

QMutex g_vendorIdentityMutex;
bool g_vendorIdentityValid = false;
VendorHardwareIdentity g_vendorIdentity;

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

QMutex g_kernelInfoMutex;
QElapsedTimer g_kernelInfoTimer;
bool g_kernelInfoValid = false;
QString g_kernelInfoRpmPath;
KernelInfo g_kernelInfo;

QMutex g_kernelCompatMutex;
QElapsedTimer g_kernelCompatTimer;
bool g_kernelCompatValid = false;
quint64 g_kernelCompatRevision = 0;
QString g_kernelCompatKey;
KernelCompatibilityProbe g_kernelCompatProbe;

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

bool isVirtualVendorOrDriver(const QString &vendorId, const QString &vendor,
                             const QString &name, const QString &driver,
                             const QString &kernelModule) {
  const bool knownPhysicalVendor = vendor == QStringLiteral("NVIDIA") ||
                                   vendor == QStringLiteral("AMD") ||
                                   vendor == QStringLiteral("Intel");
  const QString vId = vendorId.toLower();
  if (!knownPhysicalVendor &&
      (vId == QStringLiteral("0x1af4") ||  // Red Hat / Virtio
       vId == QStringLiteral("0x1b36") ||  // QEMU / Red Hat QXL
       vId == QStringLiteral("0x15ad") ||  // VMware
       vId == QStringLiteral("0x80ee") ||  // VirtualBox
       vId == QStringLiteral("0x1234") ||  // QEMU Bochs
       vId == QStringLiteral("0x1414"))) { // Microsoft Hyper-V
    return true;
  }
  const QString drv = driver.toLower();
  const QString mod = kernelModule.toLower();
  static const QStringList virtualDrivers = {
      QStringLiteral("virtio-pci"), QStringLiteral("virtio-gpu"),
      QStringLiteral("virtio_gpu"), QStringLiteral("vmwgfx"),
      QStringLiteral("qxl"),        QStringLiteral("bochs-drm"),
      QStringLiteral("bochs"),      QStringLiteral("vboxvideo"),
      QStringLiteral("vkms"),       QStringLiteral("hyperv_drm"),
      QStringLiteral("cirrus"),     QStringLiteral("xen-drmfront")};
  if (virtualDrivers.contains(drv) || virtualDrivers.contains(mod)) {
    return true;
  }
  const QString combined = vendor + QLatin1Char(' ') + name;
  return combined.contains(QStringLiteral("Virtio"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("VMware"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("QXL"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("VirtualBox"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("Bochs"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("Hyper-V"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("llvmpipe"), Qt::CaseInsensitive) ||
         combined.contains(QStringLiteral("VKMS"), Qt::CaseInsensitive);
}

bool isSocIntegratedDriver(const QString &driver, const QString &kernelModule) {
  static const QStringList socDrivers = {
      QStringLiteral("msm"),      QStringLiteral("panfrost"),
      QStringLiteral("panthor"),  QStringLiteral("etnaviv"),
      QStringLiteral("vc4"),      QStringLiteral("v3d"),
      QStringLiteral("lima"),     QStringLiteral("asahi"),
      QStringLiteral("apple"),    QStringLiteral("tegra"),
      QStringLiteral("exynos"),   QStringLiteral("mediatek"),
      QStringLiteral("rockchip"), QStringLiteral("sun4i-drm"),
      QStringLiteral("imx-drm")};
  const QString drv = driver.toLower();
  const QString mod = kernelModule.toLower();
  return socDrivers.contains(drv) || socDrivers.contains(mod);
}

bool isLikelyIntegratedGpu(const QString &vendor, const QString &deviceName) {
  const QString combined = vendor + QLatin1Char(' ') + deviceName;
  if (combined.contains(QStringLiteral("NVIDIA"), Qt::CaseInsensitive)) {
    return false;
  }
  if (combined.contains(QStringLiteral("Intel"), Qt::CaseInsensitive)) {
    return !combined.contains(QStringLiteral("Arc A"), Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("Arc B"), Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("Arc Pro"), Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("DG1"), Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("DG2"), Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("Alchemist"),
                              Qt::CaseInsensitive) &&
           !combined.contains(QStringLiteral("Battlemage"),
                              Qt::CaseInsensitive);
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
           combined.contains(QStringLiteral("Strix"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Van Gogh"), Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Mendocino"),
                             Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Granite Ridge"),
                             Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Dragon Range"),
                             Qt::CaseInsensitive) ||
           combined.contains(QStringLiteral("Krackan"), Qt::CaseInsensitive);
  }
  return false;
}

QString normalizeRuntimePowerStatus(const QString &raw) {
  const QString lower = raw.trimmed().toLower();
  if (lower == QStringLiteral("active") ||
      lower == QStringLiteral("suspended") ||
      lower == QStringLiteral("suspending") ||
      lower == QStringLiteral("resuming") ||
      lower == QStringLiteral("unsupported")) {
    return lower;
  }
  return QStringLiteral("unknown");
}

QString normalizeRuntimePowerControl(const QString &raw) {
  const QString lower = raw.trimmed().toLower();
  if (lower == QStringLiteral("auto") || lower == QStringLiteral("on")) {
    return lower;
  }
  return QStringLiteral("unknown");
}

void readDevicePowerAndBootState(const QString &devicePath,
                                 GpuHardwareIdentity &gpu) {
  const QString bootRaw =
      readTrimmedFile(devicePath + QStringLiteral("/boot_vga"));
  if (bootRaw == QStringLiteral("1")) {
    gpu.bootVga = true;
    gpu.bootVgaKnown = true;
  } else if (bootRaw == QStringLiteral("0")) {
    gpu.bootVga = false;
    gpu.bootVgaKnown = true;
  }
  gpu.runtimePowerStatus = normalizeRuntimePowerStatus(
      readTrimmedFile(devicePath + QStringLiteral("/power/runtime_status")));
  gpu.runtimePowerControl = normalizeRuntimePowerControl(
      readTrimmedFile(devicePath + QStringLiteral("/power/control")));
}

QString drmRootDir() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_DRM_ROOT").trimmed();
  return overridePath.isEmpty() ? QStringLiteral("/sys/class/drm")
                                : overridePath;
}

QString normalizePciSlotFromName(const QString &name) {
  static const QRegularExpression re(QStringLiteral(
      R"(\A(?:0000)?([0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\.[0-7])\z)"));
  return re.match(name.toLower()).captured(1);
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
      gpu.isPci = !gpu.pciSlot.isEmpty();
      gpu.alternativeId = gpu.pciSlot;
      gpu.vendor = normalizeVendorName(dev.vendorName, dev.deviceName);
      gpu.vendorId = dev.vendorId;
      gpu.deviceId = dev.deviceId;
      gpu.rawName = dev.deviceName;
      gpu.model = cleanModelName(dev.deviceName, gpu.vendor);
      gpu.integrated = isLikelyIntegratedGpu(dev.vendorName, dev.deviceName);
      if (!gpu.pciSlot.isEmpty()) {
        gpu.hardwareId = QStringLiteral("pci:") + gpu.pciSlot;
        const auto devicePath =
            QStringLiteral("/sys/bus/pci/devices/") + gpu.pciSlot;
        const QString sysVendor =
            readTrimmedFile(devicePath + QStringLiteral("/vendor")).toLower();
        const bool vendorMatchesSysfs =
            sysVendor.isEmpty() ||
            (gpu.vendor == QStringLiteral("NVIDIA") &&
             sysVendor == QStringLiteral("0x10de")) ||
            (gpu.vendor == QStringLiteral("AMD") &&
             sysVendor == QStringLiteral("0x1002")) ||
            (gpu.vendor == QStringLiteral("Intel") &&
             sysVendor == QStringLiteral("0x8086")) ||
            (gpu.vendor != QStringLiteral("NVIDIA") &&
             gpu.vendor != QStringLiteral("AMD") &&
             gpu.vendor != QStringLiteral("Intel"));
        if (vendorMatchesSysfs) {
          gpu.driver =
              QFileInfo(QFileInfo(devicePath + "/driver").symLinkTarget())
                  .fileName();
          gpu.kernelModule =
              QFileInfo(
                  QFileInfo(devicePath + "/driver/module").symLinkTarget())
                  .fileName();
          readDevicePowerAndBootState(devicePath, gpu);
        } else {
          gpu.vendorId.clear();
          gpu.deviceId.clear();
          gpu.runtimePowerStatus = QStringLiteral("unknown");
          gpu.runtimePowerControl = QStringLiteral("unknown");
        }
      } else {
        gpu.runtimePowerStatus = QStringLiteral("unknown");
        gpu.runtimePowerControl = QStringLiteral("unknown");
      }
      gpu.gpuClass = classifyGpu(gpu);
      gpu.integrated = (gpu.gpuClass == QStringLiteral("integrated"));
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
  if (!alternativeId.isEmpty()) {
    obj.insert(QStringLiteral("alternativeId"), alternativeId);
  }
  if (!drmCard.isEmpty()) {
    obj.insert(QStringLiteral("drmCard"), drmCard);
  }
  obj.insert(QStringLiteral("vendor"), vendor);
  if (!vendorId.isEmpty()) {
    obj.insert(QStringLiteral("vendorId"), vendorId);
  }
  if (!deviceId.isEmpty()) {
    obj.insert(QStringLiteral("deviceId"), deviceId);
  }
  obj.insert(QStringLiteral("model"), model);
  obj.insert(QStringLiteral("gpuClass"),
             gpuClass.isEmpty() ? QStringLiteral("unknown") : gpuClass);
  obj.insert(QStringLiteral("integrated"), integrated);
  obj.insert(QStringLiteral("isPci"), isPci);
  obj.insert(QStringLiteral("bootVgaKnown"), bootVgaKnown);
  if (bootVgaKnown) {
    obj.insert(QStringLiteral("bootVga"), bootVga);
  }
  obj.insert(QStringLiteral("driver"), driver);
  obj.insert(QStringLiteral("kernelModule"), kernelModule);
  obj.insert(QStringLiteral("runtimePowerStatus"),
             runtimePowerStatus.isEmpty() ? QStringLiteral("unknown")
                                          : runtimePowerStatus);
  obj.insert(QStringLiteral("runtimePowerControl"),
             runtimePowerControl.isEmpty() ? QStringLiteral("unknown")
                                           : runtimePowerControl);
  return obj;
}

QJsonObject DmiInfo::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("boardVendor"), boardVendor);
  obj.insert(QStringLiteral("boardName"), boardName);
  obj.insert(QStringLiteral("sysVendor"), sysVendor);
  obj.insert(QStringLiteral("productName"), productName);
  obj.insert(QStringLiteral("productFamily"), productFamily);
  obj.insert(QStringLiteral("productVersion"), productVersion);
  obj.insert(QStringLiteral("biosVendor"), biosVendor);
  obj.insert(QStringLiteral("biosVersion"), biosVersion);
  obj.insert(QStringLiteral("biosDate"), biosDate);
  obj.insert(QStringLiteral("chassisType"), chassisType);
  obj.insert(QStringLiteral("chassisVendor"), chassisVendor);
  return obj;
}

QJsonObject VendorHardwareIdentity::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("canonicalVendorId"), canonicalVendorId);
  obj.insert(QStringLiteral("canonicalVendorName"), canonicalVendorName);
  obj.insert(QStringLiteral("vendorRecognized"), vendorRecognized);
  obj.insert(QStringLiteral("sysVendorRaw"), sysVendorRaw);
  obj.insert(QStringLiteral("sysVendorNormalized"), sysVendorNormalized);
  obj.insert(QStringLiteral("productName"), productName);
  obj.insert(QStringLiteral("productModel"), productModel);
  obj.insert(QStringLiteral("productFamily"), productFamily);
  obj.insert(QStringLiteral("productVersion"), productVersion);
  obj.insert(QStringLiteral("boardVendorRaw"), boardVendorRaw);
  obj.insert(QStringLiteral("boardVendorNormalized"), boardVendorNormalized);
  obj.insert(QStringLiteral("boardCanonicalVendorId"), boardCanonicalVendorId);
  obj.insert(QStringLiteral("boardName"), boardName);
  obj.insert(QStringLiteral("biosVendor"), biosVendor);
  obj.insert(QStringLiteral("biosVersion"), biosVersion);
  obj.insert(QStringLiteral("biosDate"), biosDate);
  obj.insert(QStringLiteral("chassisTypeCode"), chassisTypeCode);
  obj.insert(QStringLiteral("deviceClass"), deviceClass);
  obj.insert(QStringLiteral("isVirtualMachine"), isVirtualMachine);
  obj.insert(QStringLiteral("virtualizationType"), virtualizationType);
  obj.insert(QStringLiteral("isCustomBuild"), isCustomBuild);
  obj.insert(QStringLiteral("isArmDevice"), isArmDevice);
  obj.insert(QStringLiteral("detectionSource"), detectionSource);
  obj.insert(QStringLiteral("detectionConfidence"), detectionConfidence);
  obj.insert(QStringLiteral("notes"), QJsonArray::fromStringList(notes));
  return obj;
}

QVariantMap VendorHardwareIdentity::toVariantMap() const {
  return toJson().toVariantMap();
}

bool SystemPlatformInfo::isFedoraFamily() const {
  if (distroId.compare(QStringLiteral("fedora"), Qt::CaseInsensitive) == 0 ||
      distroId.compare(QStringLiteral("ro-asd"), Qt::CaseInsensitive) == 0)
    return true;
  return distroIdLike.contains(QStringLiteral("fedora"), Qt::CaseInsensitive);
}

void applyOsRelease(SystemPlatformInfo &info, const QString &osReleaseText) {
  const QStringList lines = osReleaseText.split(QLatin1Char('\n'));
  for (const QString &rawLine : lines) {
    const QString line = rawLine.trimmed();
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
    } else if (line.startsWith(QStringLiteral("ID_LIKE="))) {
      info.distroIdLike = extractQuoted(QStringLiteral("ID_LIKE="))
                              .split(QLatin1Char(' '), Qt::SkipEmptyParts);
    } else if (line.startsWith(QStringLiteral("VERSION_ID="))) {
      info.distroVersion = extractQuoted(QStringLiteral("VERSION_ID="));
    }
  }
}

QJsonObject SystemPlatformInfo::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("osPrettyName"), osPrettyName);
  obj.insert(QStringLiteral("distroId"), distroId);
  obj.insert(QStringLiteral("distroIdLike"),
             QJsonArray::fromStringList(distroIdLike));
  obj.insert(QStringLiteral("distroVersion"), distroVersion);
  obj.insert(QStringLiteral("kernelRelease"), kernelRelease);
  obj.insert(QStringLiteral("architecture"), architecture);
  obj.insert(QStringLiteral("executionEnvironment"), executionEnvironment);
  obj.insert(QStringLiteral("containerType"), containerType);
  obj.insert(QStringLiteral("virtualMachineType"), virtualMachineType);
  obj.insert(QStringLiteral("isRoKernel"), isRoKernel);
  return obj;
}

QJsonObject HardwareCapabilities::toJson() const {
  QJsonObject obj;
  obj.insert(QStringLiteral("gpuCount"), gpuCount);
  obj.insert(QStringLiteral("integratedGpuCount"), integratedGpuCount);
  obj.insert(QStringLiteral("discreteGpuCount"), discreteGpuCount);
  obj.insert(QStringLiteral("virtualGpuCount"), virtualGpuCount);
  obj.insert(QStringLiteral("hasNvidiaGpu"), hasNvidiaGpu);
  obj.insert(QStringLiteral("hasAmdGpu"), hasAmdGpu);
  obj.insert(QStringLiteral("hasIntelGpu"), hasIntelGpu);
  obj.insert(QStringLiteral("hasVirtualGpu"), hasVirtualGpu);
  obj.insert(QStringLiteral("isHybridGraphics"), isHybridGraphics);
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

QString classifyGpu(const GpuHardwareIdentity &gpu) {
  const QString name = gpu.rawName.isEmpty() ? gpu.model : gpu.rawName;
  if (isVirtualVendorOrDriver(gpu.vendorId, gpu.vendor, name, gpu.driver,
                              gpu.kernelModule)) {
    return QStringLiteral("virtual");
  }
  if (!gpu.isPci && gpu.pciSlot.isEmpty()) {
    if (isSocIntegratedDriver(gpu.driver, gpu.kernelModule)) {
      return QStringLiteral("integrated");
    }
    return QStringLiteral("unknown");
  }
  if (gpu.vendor == QStringLiteral("NVIDIA") ||
      gpu.vendorId.compare(QStringLiteral("0x10de"), Qt::CaseInsensitive) ==
          0) {
    return QStringLiteral("discrete");
  }
  if (gpu.vendor == QStringLiteral("Intel") ||
      gpu.vendorId.compare(QStringLiteral("0x8086"), Qt::CaseInsensitive) ==
          0) {
    if (name.contains(QStringLiteral("Arc A"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Arc B"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Arc Pro"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("DG1"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("DG2"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Alchemist"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Battlemage"), Qt::CaseInsensitive)) {
      return QStringLiteral("discrete");
    }
    if (gpu.integrated || isLikelyIntegratedGpu(gpu.vendor, name) ||
        gpu.pciSlot == QStringLiteral("0000:00:02.0")) {
      return QStringLiteral("integrated");
    }
    return QStringLiteral("unknown");
  }
  if (gpu.vendor == QStringLiteral("AMD") ||
      gpu.vendorId.compare(QStringLiteral("0x1002"), Qt::CaseInsensitive) ==
          0) {
    if (isLikelyIntegratedGpu(gpu.vendor, name)) {
      return QStringLiteral("integrated");
    }
    if (name.contains(QStringLiteral("Radeon RX"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Radeon PRO"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Navi"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("RDNA"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Instinct"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("FirePro"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Polaris"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("Ellesmere"), Qt::CaseInsensitive) ||
        name.contains(QStringLiteral("RX "), Qt::CaseInsensitive)) {
      return QStringLiteral("discrete");
    }
    return gpu.integrated ? QStringLiteral("integrated")
                          : QStringLiteral("unknown");
  }
  return QStringLiteral("unknown");
}

GpuHardwareIdentity describeDrmGpu(const QString &devicePath,
                                   const QString &pciSlot) {
  GpuHardwareIdentity gpu;
  gpu.pciSlot = pciSlot;
  gpu.isPci = !pciSlot.isEmpty();
  gpu.hardwareId = pciSlot.isEmpty() ? QStringLiteral("drm:") + devicePath
                                     : QStringLiteral("pci:") + pciSlot;
  gpu.alternativeId = pciSlot.isEmpty() ? gpu.hardwareId : pciSlot;
  gpu.vendorId = readTrimmedFile(devicePath + "/vendor");
  gpu.deviceId = readTrimmedFile(devicePath + "/device");
  gpu.driver =
      QFileInfo(QFileInfo(devicePath + "/driver").symLinkTarget()).fileName();
  gpu.kernelModule =
      QFileInfo(QFileInfo(devicePath + "/driver/module").symLinkTarget())
          .fileName();
  readDevicePowerAndBootState(devicePath, gpu);

  const QString vId = gpu.vendorId.toLower();
  if (vId == QStringLiteral("0x1002"))
    gpu.vendor = QStringLiteral("AMD");
  else if (vId == QStringLiteral("0x8086"))
    gpu.vendor = QStringLiteral("Intel");
  else if (vId == QStringLiteral("0x10de"))
    gpu.vendor = QStringLiteral("NVIDIA");
  else if (vId == QStringLiteral("0x1af4"))
    gpu.vendor = QStringLiteral("Virtio");
  else if (vId == QStringLiteral("0x15ad"))
    gpu.vendor = QStringLiteral("VMware");
  else if (vId == QStringLiteral("0x1b36") || vId == QStringLiteral("0x1234"))
    gpu.vendor = QStringLiteral("QEMU");
  else if (vId == QStringLiteral("0x80ee"))
    gpu.vendor = QStringLiteral("VirtualBox");

  if (!pciSlot.isEmpty()) {
    for (const auto &pci : queryGpuIdentities()) {
      if (pci.pciSlot != pciSlot ||
          (!pci.vendorId.isEmpty() && !gpu.vendorId.isEmpty() &&
           pci.vendorId != gpu.vendorId) ||
          (!pci.deviceId.isEmpty() && !gpu.deviceId.isEmpty() &&
           pci.deviceId != gpu.deviceId) ||
          (!gpu.vendor.isEmpty() && !pci.vendor.isEmpty() &&
           gpu.vendor != pci.vendor))
        continue;
      gpu.model = pci.model;
      gpu.rawName = pci.rawName;
      gpu.integrated = pci.integrated;
      if (gpu.vendor.isEmpty())
        gpu.vendor = pci.vendor;
      break;
    }
  }
  if (gpu.model.isEmpty())
    gpu.model = QStringList{gpu.vendor, gpu.deviceId}.join(' ').trimmed();
  if (gpu.model.isEmpty())
    gpu.model = gpu.driver.isEmpty() ? QStringLiteral("GPU") : gpu.driver;
  gpu.gpuClass = classifyGpu(gpu);
  gpu.integrated = (gpu.gpuClass == QStringLiteral("integrated"));
  return gpu;
}

QList<GpuHardwareIdentity> queryAllGpuIdentities(bool forceRefresh) {
  QMap<QString, GpuHardwareIdentity> byId;
  const auto namedDevices = queryGpuIdentities(forceRefresh);
  for (const auto &pci : namedDevices) {
    if (!pci.hardwareId.isEmpty()) {
      byId.insert(pci.hardwareId, pci);
    }
  }

  // A display controller can exist without a bound DRM driver or pciutils.
  // Keep DRM fixtures isolated unless they also supply a PCI sysfs root.
  const QString pciRoot = qEnvironmentVariable("RO_CONTROL_PCI_SYSFS_ROOT");
  if (namedDevices.isEmpty() &&
      (!pciRoot.isEmpty() ||
       drmRootDir() == QStringLiteral("/sys/class/drm"))) {
    const QDir pci(pciRoot.isEmpty() ? QStringLiteral("/sys/bus/pci/devices")
                                     : pciRoot);
    for (const auto &entry : pci.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      const auto slot = normalizePciSlotFromName(entry);
      if (slot.isEmpty() || byId.contains(QStringLiteral("pci:") + slot))
        continue;
      const auto path = pci.filePath(entry);
      bool ok = false;
      const auto deviceClass =
          readTrimmedFile(path + QStringLiteral("/class")).toUInt(&ok, 16);
      if (ok && (deviceClass >> 16) == 0x03)
        byId.insert(QStringLiteral("pci:") + slot, describeDrmGpu(path, slot));
    }
  }

  const auto cards =
      QDir(drmRootDir())
          .entryInfoList({QStringLiteral("card*")},
                         QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
  static const QRegularExpression cardRe(QStringLiteral(R"(^card\d+$)"));
  for (const auto &card : cards) {
    if (!cardRe.match(card.fileName()).hasMatch()) {
      continue;
    }
    const QString devicePath =
        QFileInfo(card.absoluteFilePath() + QStringLiteral("/device"))
            .canonicalFilePath();
    if (devicePath.isEmpty()) {
      continue;
    }
    const QString slot =
        normalizePciSlotFromName(QFileInfo(devicePath).fileName());
    auto drmGpu = describeDrmGpu(devicePath, slot);
    drmGpu.drmCard = card.fileName();
    if (byId.contains(drmGpu.hardwareId)) {
      auto &existing = byId[drmGpu.hardwareId];
      if ((!drmGpu.vendor.isEmpty() && !existing.vendor.isEmpty() &&
           drmGpu.vendor != existing.vendor) ||
          (!drmGpu.deviceId.isEmpty() && !existing.deviceId.isEmpty() &&
           drmGpu.deviceId != existing.deviceId)) {
        existing = drmGpu;
        continue;
      }
      existing.drmCard = drmGpu.drmCard;
      if (drmGpu.bootVgaKnown) {
        existing.bootVgaKnown = true;
        existing.bootVga = drmGpu.bootVga;
      }
      if (drmGpu.runtimePowerStatus != QStringLiteral("unknown")) {
        existing.runtimePowerStatus = drmGpu.runtimePowerStatus;
      }
      if (drmGpu.runtimePowerControl != QStringLiteral("unknown")) {
        existing.runtimePowerControl = drmGpu.runtimePowerControl;
      }
      if (existing.driver.isEmpty() && !drmGpu.driver.isEmpty()) {
        existing.driver = drmGpu.driver;
      }
      if (existing.kernelModule.isEmpty() && !drmGpu.kernelModule.isEmpty()) {
        existing.kernelModule = drmGpu.kernelModule;
      }
      if (existing.vendorId.isEmpty() && !drmGpu.vendorId.isEmpty()) {
        existing.vendorId = drmGpu.vendorId;
      }
      if (existing.deviceId.isEmpty() && !drmGpu.deviceId.isEmpty()) {
        existing.deviceId = drmGpu.deviceId;
      }
      existing.gpuClass = classifyGpu(existing);
      existing.integrated = (existing.gpuClass == QStringLiteral("integrated"));
    } else {
      byId.insert(drmGpu.hardwareId, drmGpu);
    }
  }

  return byId.values();
}

QString querySecureBootState() {
  const QString overrideState =
      qEnvironmentVariable("RO_CONTROL_SECURE_BOOT_STATE").trimmed().toLower();
  if (overrideState == QStringLiteral("enabled") ||
      overrideState == QStringLiteral("disabled") ||
      overrideState == QStringLiteral("unknown")) {
    return overrideState;
  }
#if defined(Q_OS_LINUX)
  QFile efivar(
      QStringLiteral("/sys/firmware/efi/efivars/"
                     "SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"));
  if (efivar.open(QIODevice::ReadOnly)) {
    const QByteArray data = efivar.read(8);
    if (data.size() >= 5) {
      return data.at(4) == 1 ? QStringLiteral("enabled")
                             : QStringLiteral("disabled");
    }
  }
#endif
  return QStringLiteral("unknown");
}

DmiInfo queryDmiInfo(bool forceRefresh) {
  QMutexLocker locker(&g_dmiMutex);
  if (!forceRefresh && g_dmiValid) {
    return g_dmiInfo;
  }

  DmiInfo info;
#if defined(Q_OS_LINUX)
  const QString overrideDir =
      qEnvironmentVariable("RO_CONTROL_DMI_DIR").trimmed();
  const QString dmiDir =
      overrideDir.isEmpty() ? QStringLiteral("/sys/class/dmi/id") : overrideDir;
  const auto readDmi = [&dmiDir](const QString &fileName) -> QString {
    return readTrimmedFile(QDir(dmiDir).filePath(fileName));
  };

  // Intentionally read only non-sensitive hardware descriptors.
  // Never read product_serial, board_serial, chassis_serial, or product_uuid.
  info.boardVendor = readDmi(QStringLiteral("board_vendor"));
  info.boardName = readDmi(QStringLiteral("board_name"));
  info.sysVendor = readDmi(QStringLiteral("sys_vendor"));
  info.productName = readDmi(QStringLiteral("product_name"));
  info.productFamily = readDmi(QStringLiteral("product_family"));
  info.productVersion = readDmi(QStringLiteral("product_version"));
  info.biosVendor = readDmi(QStringLiteral("bios_vendor"));
  info.biosVersion = readDmi(QStringLiteral("bios_version"));
  info.biosDate = readDmi(QStringLiteral("bios_date"));
  info.chassisType = readDmi(QStringLiteral("chassis_type"));
  info.chassisVendor = readDmi(QStringLiteral("chassis_vendor"));
#endif

  g_dmiInfo = info;
  g_dmiValid = true;
  return g_dmiInfo;
}

QString normalizeDmiValue(const QString &raw) {
  QString cleaned;
  cleaned.reserve(raw.size());
  for (const QChar ch : raw) {
    if (ch == QChar::Null || ch.unicode() == 0xFFFD ||
        (ch.isNonCharacter() ||
         (ch.category() == QChar::Other_Control && ch != QLatin1Char(' ') &&
          ch != QLatin1Char('\t')))) {
      continue;
    }
    cleaned.append(ch);
  }
  cleaned = cleaned.simplified();
  if (cleaned.isEmpty()) {
    return {};
  }

  const QString lower = cleaned.toLower();
  static const QSet<QString> kPlaceholders = {
      QStringLiteral("to be filled by o.e.m."),
      QStringLiteral("to be filled by oem"),
      QStringLiteral("default string"),
      QStringLiteral("system manufacturer"),
      QStringLiteral("system product name"),
      QStringLiteral("system version"),
      QStringLiteral("system family"),
      QStringLiteral("base board product name"),
      QStringLiteral("base board manufacturer"),
      QStringLiteral("chassis manufacture"),
      QStringLiteral("chassis manufacturer"),
      QStringLiteral("chassis version"),
      QStringLiteral("not specified"),
      QStringLiteral("not applicable"),
      QStringLiteral("n/a"),
      QStringLiteral("none"),
      QStringLiteral("unknown"),
      QStringLiteral("o.e.m."),
      QStringLiteral("oem"),
      QStringLiteral("invalid"),
      QStringLiteral("filled by o.e.m."),
      QStringLiteral("standard"),
      QStringLiteral("type1productconfigid"),
      QStringLiteral("sku"),
  };
  if (kPlaceholders.contains(lower) ||
      lower.contains(QStringLiteral("to be filled by")) ||
      lower.contains(QStringLiteral("default string"))) {
    return {};
  }

  // Reject strings made solely of repeated zeros, dashes, spaces, or 0xFF
  // bytes.
  static const QRegularExpression kJunkRe(
      QStringLiteral(R"(^[0\-_\.\?\*\#\s]+$)"));
  if (kJunkRe.match(cleaned).hasMatch()) {
    return {};
  }

  return cleaned;
}

QString normalizeSystemVendor(const QString &rawVendor,
                              QString *canonicalIdOut) {
  const QString cleaned = normalizeDmiValue(rawVendor);
  if (cleaned.isEmpty()) {
    if (canonicalIdOut) {
      *canonicalIdOut = QStringLiteral("generic");
    }
    return {};
  }

  const QString lower = cleaned.toLower();

  auto matchVendor = [&](const QString &id, const QString &display) -> QString {
    if (canonicalIdOut) {
      *canonicalIdOut = id;
    }
    return display;
  };

  // ASUS
  if (lower.contains(QStringLiteral("asustek")) ||
      lower == QStringLiteral("asus") ||
      lower.startsWith(QStringLiteral("asus ")) ||
      lower.contains(QStringLiteral("asus computer"))) {
    return matchVendor(QStringLiteral("asus"), QStringLiteral("ASUS"));
  }
  // Lenovo
  if (lower.contains(QStringLiteral("lenovo"))) {
    return matchVendor(QStringLiteral("lenovo"), QStringLiteral("Lenovo"));
  }
  // MSI
  if (lower.contains(QStringLiteral("micro-star")) ||
      lower.contains(QStringLiteral("micro star")) ||
      lower == QStringLiteral("msi") ||
      lower.startsWith(QStringLiteral("msi "))) {
    return matchVendor(QStringLiteral("msi"), QStringLiteral("MSI"));
  }
  // Dell / Alienware
  if (lower.contains(QStringLiteral("dell")) ||
      lower.contains(QStringLiteral("alienware"))) {
    return matchVendor(QStringLiteral("dell"), QStringLiteral("Dell"));
  }
  // HP / Hewlett-Packard
  if (lower == QStringLiteral("hp") ||
      lower.startsWith(QStringLiteral("hp ")) ||
      lower.startsWith(QStringLiteral("hp,")) ||
      lower.contains(QStringLiteral("hewlett-packard")) ||
      lower.contains(QStringLiteral("hewlett packard"))) {
    return matchVendor(QStringLiteral("hp"), QStringLiteral("HP"));
  }
  // Acer
  if (lower == QStringLiteral("acer") ||
      lower.startsWith(QStringLiteral("acer ")) ||
      lower.contains(QStringLiteral("acer inc")) ||
      lower.contains(QStringLiteral("acer incorporated"))) {
    return matchVendor(QStringLiteral("acer"), QStringLiteral("Acer"));
  }
  // Framework
  if (lower == QStringLiteral("framework") ||
      lower.startsWith(QStringLiteral("framework "))) {
    return matchVendor(QStringLiteral("framework"),
                       QStringLiteral("Framework"));
  }
  // Additional real Linux OEM families
  if (lower.contains(QStringLiteral("system76"))) {
    return matchVendor(QStringLiteral("system76"), QStringLiteral("System76"));
  }
  if (lower.contains(QStringLiteral("tuxedo"))) {
    return matchVendor(QStringLiteral("tuxedo"), QStringLiteral("TUXEDO"));
  }
  if (lower.contains(QStringLiteral("gigabyte")) ||
      lower.contains(QStringLiteral("aorus"))) {
    return matchVendor(QStringLiteral("gigabyte"), QStringLiteral("GIGABYTE"));
  }
  if (lower.contains(QStringLiteral("razer"))) {
    return matchVendor(QStringLiteral("razer"), QStringLiteral("Razer"));
  }
  if (lower.contains(QStringLiteral("clevo")) ||
      lower.contains(QStringLiteral("notebook"))) {
    if (lower.contains(QStringLiteral("clevo"))) {
      return matchVendor(QStringLiteral("clevo"), QStringLiteral("Clevo"));
    }
  }
  if (lower.contains(QStringLiteral("valve"))) {
    return matchVendor(QStringLiteral("valve"), QStringLiteral("Valve"));
  }
  if (lower.contains(QStringLiteral("samsung"))) {
    return matchVendor(QStringLiteral("samsung"), QStringLiteral("Samsung"));
  }
  if (lower == QStringLiteral("lg") ||
      lower.startsWith(QStringLiteral("lg electronics"))) {
    return matchVendor(QStringLiteral("lg"), QStringLiteral("LG"));
  }
  if (lower.contains(QStringLiteral("apple"))) {
    return matchVendor(QStringLiteral("apple"), QStringLiteral("Apple"));
  }
  if (lower.contains(QStringLiteral("asrock"))) {
    return matchVendor(QStringLiteral("asrock"), QStringLiteral("ASRock"));
  }

  if (canonicalIdOut) {
    *canonicalIdOut = QStringLiteral("generic");
  }
  return cleaned;
}

namespace {

QString detectVirtualizationFromStrings(const QString &sysVendor,
                                        const QString &productName,
                                        const QString &biosVendor,
                                        const QString &boardVendor,
                                        const QString &explicitHint) {
  const QString hint = explicitHint.trimmed().toLower();
  if (!hint.isEmpty() && hint != QStringLiteral("none")) {
    return hint;
  }

  const QString combined =
      (sysVendor + QLatin1Char(' ') + productName + QLatin1Char(' ') +
       biosVendor + QLatin1Char(' ') + boardVendor)
          .toLower();
  if (combined.contains(QStringLiteral("qemu"))) {
    return QStringLiteral("qemu");
  }
  if (combined.contains(QStringLiteral("kvm"))) {
    return QStringLiteral("kvm");
  }
  if (combined.contains(QStringLiteral("vmware"))) {
    return QStringLiteral("vmware");
  }
  if (combined.contains(QStringLiteral("virtualbox")) ||
      combined.contains(QStringLiteral("innotek")) ||
      combined.contains(QStringLiteral("vbox"))) {
    return QStringLiteral("virtualbox");
  }
  if (combined.contains(QStringLiteral("hyper-v")) ||
      combined.contains(QStringLiteral("virtual machine"))) {
    return QStringLiteral("hyperv");
  }
  if (combined.contains(QStringLiteral("parallels"))) {
    return QStringLiteral("parallels");
  }
  if (combined.contains(QStringLiteral("xen"))) {
    return QStringLiteral("xen");
  }
  if (combined.contains(QStringLiteral("bochs")) ||
      combined.contains(QStringLiteral("openstack")) ||
      combined.contains(QStringLiteral("amazon ec2")) ||
      combined.contains(QStringLiteral("google compute engine"))) {
    return QStringLiteral("vm");
  }
  return {};
}

QString classifyChassisType(const QString &chassisTypeCode,
                            const QString &productName,
                            const QString &productFamily, bool isVirtualMachine,
                            bool isArmDevice) {
  if (isVirtualMachine) {
    return QStringLiteral("virtual_machine");
  }

  const QString combined =
      (productName + QLatin1Char(' ') + productFamily).toLower();
  if (combined.contains(QStringLiteral("steam deck")) ||
      combined.contains(QStringLiteral("rog ally")) ||
      combined.contains(QStringLiteral("legion go")) ||
      (combined.contains(QStringLiteral("claw")) &&
       combined.contains(QStringLiteral("msi")))) {
    return QStringLiteral("handheld");
  }

  bool ok = false;
  const int code = chassisTypeCode.trimmed().toInt(&ok);
  if (ok) {
    switch (code) {
    case 8:  // Portable
    case 9:  // Laptop
    case 10: // Notebook
    case 14: // Sub Notebook
    case 31: // Convertible
    case 32: // Detachable
      return QStringLiteral("laptop");
    case 11: // Hand Held
      return QStringLiteral("handheld");
    case 30: // Tablet
      return QStringLiteral("tablet");
    case 3:  // Desktop
    case 4:  // Low Profile Desktop
    case 5:  // Pizza Box
    case 6:  // Mini Tower
    case 7:  // Tower
    case 13: // All in One
    case 15: // Space-saving
    case 16: // Lunch Box
    case 35: // Mini PC
      return QStringLiteral("desktop");
    case 17: // Main Server Chassis
    case 23: // Rack Mount Chassis
    case 25: // Multi-system
    case 28: // Blade
      return QStringLiteral("server");
    default:
      break;
    }
  }

  if (isArmDevice) {
    return QStringLiteral("embedded_arm");
  }
  return QStringLiteral("unknown");
}

QString readDeviceTreeModel() {
#if defined(Q_OS_LINUX)
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_DEVICETREE_MODEL_PATH").trimmed();
  const QString path = overridePath.isEmpty()
                           ? QStringLiteral("/proc/device-tree/model")
                           : overridePath;
  QFile f(path);
  if (f.open(QIODevice::ReadOnly)) {
    return normalizeDmiValue(QString::fromUtf8(f.readAll()));
  }
#endif
  return {};
}

} // namespace

VendorHardwareIdentity
buildVendorHardwareIdentity(const DmiInfo &dmi, const QString &architecture,
                            const QString &deviceTreeModel,
                            const QString &virtualizationHint) {
  VendorHardwareIdentity id;

  const QString arch = architecture.trimmed().isEmpty()
                           ? CapabilityProbe::normalizedCpuArchitecture()
                           : architecture.trimmed().toLower();
  id.isArmDevice = arch.contains(QStringLiteral("arm")) ||
                   arch.contains(QStringLiteral("aarch64"));

  id.sysVendorRaw = dmi.sysVendor.trimmed();
  id.boardVendorRaw = dmi.boardVendor.trimmed();
  id.boardName = normalizeDmiValue(dmi.boardName);
  id.productName = normalizeDmiValue(dmi.productName);
  id.productFamily = normalizeDmiValue(dmi.productFamily);
  id.productVersion = normalizeDmiValue(dmi.productVersion);
  id.biosVendor = normalizeDmiValue(dmi.biosVendor);
  id.biosVersion = normalizeDmiValue(dmi.biosVersion);
  id.biosDate = normalizeDmiValue(dmi.biosDate);
  id.chassisTypeCode = dmi.chassisType.trimmed();

  // Normalize motherboard vendor independently; NEVER copy board vendor into
  // system canonicalVendorId.
  QString boardCanonical;
  id.boardVendorNormalized =
      normalizeSystemVendor(dmi.boardVendor, &boardCanonical);
  if (!id.boardVendorNormalized.isEmpty()) {
    id.boardCanonicalVendorId = boardCanonical;
  }

  // Check virtualization first so VM hosts/hypervisors are never classified as
  // physical OEM systems.
  id.virtualizationType = detectVirtualizationFromStrings(
      dmi.sysVendor, dmi.productName, dmi.biosVendor, dmi.boardVendor,
      virtualizationHint);
  id.isVirtualMachine = !id.virtualizationType.isEmpty();

  const bool hasAnyDmi = !id.sysVendorRaw.isEmpty() ||
                         !id.productName.isEmpty() ||
                         !id.boardVendorRaw.isEmpty() ||
                         !id.boardName.isEmpty() || !id.biosVersion.isEmpty();

  if (id.isVirtualMachine) {
    id.canonicalVendorId = QStringLiteral("generic");
    id.canonicalVendorName = QStringLiteral("Generic Linux");
    id.vendorRecognized = false;
    id.sysVendorNormalized = normalizeDmiValue(dmi.sysVendor);
    id.productModel = !id.productName.isEmpty()
                          ? id.productName
                          : QStringLiteral("Virtual Machine");
    id.deviceClass = QStringLiteral("virtual_machine");
    id.detectionSource = hasAnyDmi ? QStringLiteral("dmi_sysfs")
                                   : QStringLiteral("virtualization_probe");
    id.detectionConfidence = QStringLiteral("high");
    id.notes.append(QStringLiteral("Virtual machine detected (%1); using "
                                   "Generic Linux fallback instead "
                                   "of physical OEM providers.")
                        .arg(id.virtualizationType));
    return id;
  }

  // Normalize system vendor strictly from sys_vendor (not board_vendor).
  QString sysCanonical = QStringLiteral("generic");
  id.sysVendorNormalized = normalizeSystemVendor(dmi.sysVendor, &sysCanonical);

  if (!id.sysVendorNormalized.isEmpty() &&
      sysCanonical != QStringLiteral("generic")) {
    id.canonicalVendorId = sysCanonical;
    id.canonicalVendorName = id.sysVendorNormalized;
    id.vendorRecognized = true;
  } else {
    id.canonicalVendorId = QStringLiteral("generic");
    id.canonicalVendorName = QStringLiteral("Generic Linux");
    id.vendorRecognized = false;
  }

  // Pick best cleaned product model string (Lenovo often puts the human model
  // in product_version and machine type code in product_name).
  if (id.canonicalVendorId == QStringLiteral("lenovo") &&
      !id.productVersion.isEmpty() &&
      id.productVersion.contains(QStringLiteral("Think"),
                                 Qt::CaseInsensitive)) {
    id.productModel = id.productVersion;
  } else if (!id.productName.isEmpty()) {
    id.productModel = id.productName;
  } else if (!id.productVersion.isEmpty()) {
    id.productModel = id.productVersion;
  } else if (!deviceTreeModel.trimmed().isEmpty()) {
    id.productModel = normalizeDmiValue(deviceTreeModel);
    if (id.productName.isEmpty()) {
      id.productName = id.productModel;
    }
  }

  // ARM DeviceTree fallback when DMI is absent or empty.
  const QString dtClean = normalizeDmiValue(deviceTreeModel);
  if (!hasAnyDmi && !dtClean.isEmpty()) {
    id.detectionSource = QStringLiteral("devicetree");
    id.productName = dtClean;
    id.productModel = dtClean;
    QString dtVendorId;
    const QString dtVendorName = normalizeSystemVendor(dtClean, &dtVendorId);
    if (dtVendorId != QStringLiteral("generic") && !dtVendorName.isEmpty()) {
      id.canonicalVendorId = dtVendorId;
      id.canonicalVendorName = dtVendorName;
      id.vendorRecognized = true;
      id.detectionConfidence = QStringLiteral("medium");
    } else {
      id.detectionConfidence = QStringLiteral("low");
    }
    id.deviceClass =
        classifyChassisType(id.chassisTypeCode, id.productName,
                            id.productFamily, false, id.isArmDevice);
    id.notes.append(QStringLiteral(
        "DMI sysfs unavailable; identity read from Linux DeviceTree."));
    return id;
  }

  // Classify chassis / device class.
  id.deviceClass = classifyChassisType(id.chassisTypeCode, id.productName,
                                       id.productFamily, false, id.isArmDevice);

  // Detect custom-built desktop PC: sys_vendor is empty/placeholder while a
  // discrete motherboard vendor/model is present. Do NOT promote board vendor
  // to system brand.
  const bool sysVendorMissing = id.sysVendorNormalized.isEmpty();
  if (sysVendorMissing && !id.boardVendorNormalized.isEmpty() &&
      (id.deviceClass == QStringLiteral("desktop") ||
       id.deviceClass == QStringLiteral("unknown"))) {
    id.isCustomBuild = true;
    id.canonicalVendorId = QStringLiteral("generic");
    id.canonicalVendorName = QStringLiteral("Generic Linux");
    id.vendorRecognized = false;
    id.notes.append(
        QStringLiteral(
            "System vendor DMI is unset while motherboard vendor (%1) is "
            "present; "
            "treated as custom/generic desktop without equating board brand to "
            "system OEM.")
            .arg(id.boardVendorNormalized));
  } else if (!sysVendorMissing && !id.boardVendorNormalized.isEmpty() &&
             id.boardCanonicalVendorId != id.canonicalVendorId &&
             !id.boardCanonicalVendorId.isEmpty() &&
             id.boardCanonicalVendorId != QStringLiteral("generic")) {
    id.notes.append(
        QStringLiteral(
            "System vendor (%1) differs from motherboard vendor (%2); kept "
            "separate.")
            .arg(id.sysVendorNormalized, id.boardVendorNormalized));
  }

  // Detection source & confidence.
  if (!hasAnyDmi) {
    id.detectionSource = QStringLiteral("fallback_none");
    id.detectionConfidence = QStringLiteral("unverified");
    id.notes.append(
        QStringLiteral("No readable DMI or DeviceTree identity was found."));
  } else {
    id.detectionSource = QStringLiteral("dmi_sysfs");
    if (id.vendorRecognized && !id.productModel.isEmpty()) {
      id.detectionConfidence = QStringLiteral("high");
    } else if (id.vendorRecognized || !id.productModel.isEmpty() ||
               id.isCustomBuild) {
      id.detectionConfidence = QStringLiteral("medium");
    } else {
      id.detectionConfidence = QStringLiteral("low");
      id.notes.append(QStringLiteral(
          "DMI fields were empty or contained placeholder values."));
    }
  }

  return id;
}

VendorHardwareIdentity queryVendorHardwareIdentity(bool forceRefresh) {
  QMutexLocker locker(&g_vendorIdentityMutex);
  if (!forceRefresh && g_vendorIdentityValid) {
    return g_vendorIdentity;
  }

  const DmiInfo dmi = queryDmiInfo(forceRefresh);
  const QString arch = CapabilityProbe::normalizedCpuArchitecture();
  const QString dtModel = readDeviceTreeModel();

  QString virtHint =
      qEnvironmentVariable("RO_CONTROL_VIRTUALIZATION_HINT").trimmed();
  if (virtHint.isEmpty()) {
    const QString dmiOverride =
        qEnvironmentVariable("RO_CONTROL_DMI_DIR").trimmed();
    if (dmiOverride.isEmpty())
      virtHint = queryPlatformInfo(forceRefresh).virtualMachineType;
  }

  g_vendorIdentity = buildVendorHardwareIdentity(dmi, arch, dtModel, virtHint);
  g_vendorIdentityValid = true;
  return g_vendorIdentity;
}

SystemPlatformInfo queryPlatformInfo(bool forceRefresh) {
  QMutexLocker locker(&g_platformMutex);
  if (!forceRefresh && g_platformValid) {
    return g_platformInfo;
  }

  SystemPlatformInfo info;
  info.architecture = CapabilityProbe::normalizedCpuArchitecture();

#if defined(Q_OS_LINUX)
  const auto virtProgram = QStringLiteral("systemd-detect-virt");
  if (isToolAvailable(virtProgram)) {
    CommandRunner runner;
    CommandRunner::RunOptions opts;
    opts.timeoutMs = 1000;
    const auto detect = [&](const QString &mode) -> QString {
      const auto result = runner.run(virtProgram, {mode}, opts);
      const auto id = result.stdout.trimmed();
      static const QRegularExpression idPattern(
          QStringLiteral(R"(\A[a-z0-9][a-z0-9_-]{0,63}\z)"));
      if (result.success() && id != QStringLiteral("none") &&
          idPattern.match(id).hasMatch())
        return id;
      return {};
    };
    info.containerType = detect(QStringLiteral("--container"));
    info.virtualMachineType = detect(QStringLiteral("--vm"));
    if (!info.containerType.isEmpty())
      info.executionEnvironment = QStringLiteral("container");
    else if (!info.virtualMachineType.isEmpty())
      info.executionEnvironment = QStringLiteral("virtual_machine");
  }

  QFile osRelease(QStringLiteral("/etc/os-release"));
  if (osRelease.open(QIODevice::ReadOnly | QIODevice::Text))
    applyOsRelease(info, QString::fromUtf8(osRelease.readAll()));

  struct utsname uts{};
  if (uname(&uts) == 0) {
    info.kernelRelease = QString::fromLocal8Bit(uts.release).trimmed();
    info.isRoKernel =
        info.kernelRelease.contains(QStringLiteral(".ro_stable"),
                                    Qt::CaseInsensitive) ||
        info.kernelRelease.contains(QStringLiteral(".ro_experimental"),
                                    Qt::CaseInsensitive) ||
        info.kernelRelease.contains(QStringLiteral("ro-kernel"),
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

  const QString underscoreName =
      QString(trimmed).replace(QLatin1Char('-'), QLatin1Char('_'));
  QTextStream in(&file);
  while (!in.atEnd()) {
    const QString line = in.readLine();
    if (line.startsWith(trimmed + QLatin1Char(' ')) ||
        line.startsWith(underscoreName + QLatin1Char(' '))) {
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

QString bootKernelRelease() {
  const QString overrideDir =
      qEnvironmentVariable("RO_CONTROL_MODULES_DIR").trimmed();
  const QDir modulesRoot(overrideDir.isEmpty() ? QStringLiteral("/lib/modules")
                                               : overrideDir);
  QString newest;
  // A removed kernel can leave its directory behind, but not its image.
  for (const QString &release :
       modulesRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (QFileInfo::exists(
            modulesRoot.filePath(release + QStringLiteral("/vmlinuz"))) &&
        (newest.isEmpty() || RpmVersion::compareEvr(release, newest) > 0)) {
      newest = release;
    }
  }
  return newest.isEmpty() ? queryPlatformInfo().kernelRelease : newest;
}

bool kernelModuleBuildRunning(const QString &procRoot) {
  const QDir proc(procRoot);
  for (const QString &pid :
       proc.entryList({QStringLiteral("[0-9]*")}, QDir::Dirs)) {
    if (readTrimmedFile(proc.filePath(pid + QStringLiteral("/comm"))) ==
        QStringLiteral("akmods")) {
      return true;
    }
  }
  return false;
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

QJsonObject ModuleSigningInfo::toJson() const {
  return QJsonObject{
      {QStringLiteral("moduleName"), moduleName},
      {QStringLiteral("verified"), verified},
      {QStringLiteral("signed"), signedModule},
      {QStringLiteral("signer"), signer},
      {QStringLiteral("sigId"), sigId},
      {QStringLiteral("status"), status},
      {QStringLiteral("reason"), reason},
  };
}

QJsonObject KernelCompatibilityProbe::toJson() const {
  QJsonObject fwPkgs;
  for (auto it = firmwarePackages.constBegin();
       it != firmwarePackages.constEnd(); ++it) {
    fwPkgs.insert(it.key(), it.value());
  }
  return QJsonObject{
      {QStringLiteral("runningKernel"), runningKernel},
      {QStringLiteral("installedKernelReleases"),
       QJsonArray::fromStringList(installedKernelReleases)},
      {QStringLiteral("newerKernelInstalled"), newerKernelInstalled},
      {QStringLiteral("latestInstalledKernel"), latestInstalledKernel},
      {QStringLiteral("kernelDevelPresent"), kernelDevelPresent},
      {QStringLiteral("kernelDevelVerified"), kernelDevelVerified},
      {QStringLiteral("kernelDevelPath"), kernelDevelPath},
      {QStringLiteral("firmwareDirPresent"), firmwareDirPresent},
      {QStringLiteral("firmwarePackages"), fwPkgs},
      {QStringLiteral("rpmAvailable"), rpmAvailable},
  };
}

ModuleSigningInfo queryModuleSigningInfo(const QString &moduleName) {
  ModuleSigningInfo info;
  info.moduleName = moduleName.trimmed();
  if (info.moduleName.isEmpty()) {
    info.status = QStringLiteral("unverified");
    info.reason = QStringLiteral("No kernel module specified.");
    return info;
  }

  const QString overrideState =
      qEnvironmentVariable("RO_CONTROL_MODULE_SIGNING_OVERRIDE").trimmed();
  if (!overrideState.isEmpty()) {
    const QString lower = overrideState.toLower();
    if (lower.startsWith(QStringLiteral("signed"))) {
      info.verified = true;
      info.signedModule = true;
      info.status = QStringLiteral("signed");
      const int colon = overrideState.indexOf(QLatin1Char(':'));
      info.signer = colon > 0 ? overrideState.mid(colon + 1).trimmed()
                              : QStringLiteral("Test Signer");
      info.sigId = QStringLiteral("PKCS#7");
      return info;
    }
    if (lower == QStringLiteral("unsigned")) {
      info.verified = true;
      info.signedModule = false;
      info.status = QStringLiteral("unsigned");
      info.reason = QStringLiteral("No kernel module signature found.");
      return info;
    }
    info.verified = false;
    info.signedModule = false;
    info.status = QStringLiteral("unverified");
    info.reason = QStringLiteral("Module signature could not be verified.");
    return info;
  }

  if (!isToolAvailable(QStringLiteral("modinfo"))) {
    info.status = QStringLiteral("unverified");
    info.reason =
        QStringLiteral("modinfo is unavailable; signature cannot be verified.");
    return info;
  }

  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 3000;
  const auto res =
      runner.run(QStringLiteral("modinfo"), {info.moduleName}, opts);
  if (!res.success() || res.stdout.trimmed().isEmpty()) {
    info.status = QStringLiteral("unverified");
    info.reason =
        QStringLiteral("modinfo could not inspect module '%1' for the running "
                       "kernel.")
            .arg(info.moduleName);
    return info;
  }

  info.verified = true;
  const QStringList lines =
      res.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (const QString &line : lines) {
    const int colon = line.indexOf(QLatin1Char(':'));
    if (colon <= 0) {
      continue;
    }
    const QString key = line.left(colon).trimmed().toLower();
    const QString val = line.mid(colon + 1).trimmed();
    if (key == QStringLiteral("signer")) {
      info.signer = val;
    } else if (key == QStringLiteral("sig_id")) {
      info.sigId = val;
    }
  }

  if (!info.signer.isEmpty() || !info.sigId.isEmpty()) {
    info.signedModule = true;
    info.status = QStringLiteral("signed");
  } else {
    info.signedModule = false;
    info.status = QStringLiteral("unsigned");
    info.reason =
        QStringLiteral("Module '%1' has no signer metadata in modinfo.")
            .arg(info.moduleName);
  }
  return info;
}

QJsonObject KernelModuleEvidence::toJson() const {
  return QJsonObject{
      {QStringLiteral("moduleName"), moduleName},
      {QStringLiteral("targetKernelRelease"), targetKernelRelease},
      {QStringLiteral("moduleAvailable"), moduleAvailable},
      {QStringLiteral("loadedInKernel"), loadedInKernel},
      {QStringLiteral("builtIn"), builtIn},
      {QStringLiteral("inTree"), inTree},
      {QStringLiteral("outOfTree"), outOfTree},
      {QStringLiteral("filename"), filename},
      {QStringLiteral("moduleVersion"), moduleVersion},
      {QStringLiteral("srcVersion"), srcVersion},
      {QStringLiteral("vermagic"), vermagic},
      {QStringLiteral("vermagicKernelRelease"), vermagicKernelRelease},
      {QStringLiteral("vermagicMatchesTarget"), vermagicMatchesTarget},
      {QStringLiteral("dependencies"),
       QJsonArray::fromStringList(dependencies)},
      {QStringLiteral("signatureState"), signatureState},
      {QStringLiteral("signatureReadable"), signatureReadable},
      {QStringLiteral("signedModule"), signedModule},
      {QStringLiteral("signer"), signer},
      {QStringLiteral("sigId"), sigId},
      {QStringLiteral("trustChainState"), trustChainState},
      {QStringLiteral("trustChainVerified"), trustChainVerified},
      {QStringLiteral("reason"), reason},
  };
}

QVariantMap KernelModuleEvidence::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SystemDeviceDriverRecord::toJson() const {
  return QJsonObject{
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("busType"), busType},
      {QStringLiteral("busAddress"), busAddress},
      {QStringLiteral("hardwareClass"), hardwareClass},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("model"), model},
      {QStringLiteral("subsystemName"), subsystemName},
      {QStringLiteral("activeDriver"), activeDriver},
      {QStringLiteral("kernelModule"), kernelModule},
      {QStringLiteral("driverBound"), driverBound},
      {QStringLiteral("isVirtual"), isVirtual},
      {QStringLiteral("compatibleModalias"), compatibleModalias},
      {QStringLiteral("detectionSource"), detectionSource},
  };
}

QVariantMap SystemDeviceDriverRecord::toVariantMap() const {
  return toJson().toVariantMap();
}

KernelModuleEvidence inspectKernelModule(const QString &moduleName,
                                         const QString &targetKernelRelease,
                                         const QString &secureBootState) {
  KernelModuleEvidence ev;
  ev.moduleName = moduleName.trimmed();
  const QString runningKernel = queryPlatformInfo(false).kernelRelease;
  ev.targetKernelRelease = targetKernelRelease.trimmed().isEmpty()
                               ? runningKernel
                               : targetKernelRelease.trimmed();
  const QString sb = secureBootState.trimmed().isEmpty()
                         ? querySecureBootState()
                         : secureBootState.trimmed();

  if (ev.moduleName.isEmpty()) {
    ev.reason = QStringLiteral("No kernel module specified.");
    return ev;
  }

  const bool targetsRunning =
      !runningKernel.isEmpty() && ev.targetKernelRelease == runningKernel;
  const QString normMod =
      QString(ev.moduleName).replace(QLatin1Char('-'), QLatin1Char('_'));

  if (targetsRunning) {
    ev.loadedInKernel = isKernelModuleLoaded(ev.moduleName);
    if (ev.loadedInKernel) {
      ev.moduleAvailable = true;
    }
  }

  const QString modulesDirOverride =
      qEnvironmentVariable("RO_CONTROL_MODULES_DIR").trimmed();
  const QString modulesRoot = modulesDirOverride.isEmpty()
                                  ? QStringLiteral("/lib/modules")
                                  : modulesDirOverride;
  const QString kernelModulesDir =
      ev.targetKernelRelease.isEmpty()
          ? QString()
          : QDir(modulesRoot).filePath(ev.targetKernelRelease);

  // Check modules.builtin for target kernel first.
  if (!kernelModulesDir.isEmpty()) {
    QFile builtinFile(
        QDir(kernelModulesDir).filePath(QStringLiteral("modules.builtin")));
    if (builtinFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
      QTextStream in(&builtinFile);
      while (!in.atEnd()) {
        const QString base = QFileInfo(in.readLine().trimmed()).baseName();
        const QString normBase =
            QString(base).replace(QLatin1Char('-'), QLatin1Char('_'));
        if (normBase == normMod) {
          ev.builtIn = true;
          ev.inTree = true;
          ev.moduleAvailable = true;
          if (targetsRunning) {
            ev.loadedInKernel = true;
          }
          ev.signatureState = QStringLiteral("builtin_not_applicable");
          ev.signatureReadable = true;
          break;
        }
      }
    }

    // When a custom modules fixture directory is supplied, search for .ko*
    // files directly so fixture tests work without invoking host modinfo.
    if (!ev.builtIn && !modulesDirOverride.isEmpty() &&
        QDir(kernelModulesDir).exists()) {
      QDirIterator it(kernelModulesDir, QDir::Files,
                      QDirIterator::Subdirectories);
      while (it.hasNext()) {
        const QString filePath = it.next();
        const QString fileName = QFileInfo(filePath).fileName();
        const int koIdx = fileName.indexOf(QStringLiteral(".ko"));
        if (koIdx <= 0) {
          continue;
        }
        const QString stem =
            fileName.left(koIdx).replace(QLatin1Char('-'), QLatin1Char('_'));
        if (stem == normMod) {
          ev.moduleAvailable = true;
          ev.filename = filePath;
          ev.outOfTree = filePath.contains(QStringLiteral("/extra/")) ||
                         filePath.contains(QStringLiteral("/updates/")) ||
                         filePath.contains(QStringLiteral("/weak-updates/"));
          ev.inTree = !ev.outOfTree;
          break;
        }
      }
    }
  }

  // Query modinfo when available (skipping host modinfo when an isolated
  // RO_CONTROL_MODULES_DIR fixture is active without -b basedir matching).
  if (!ev.builtIn && isToolAvailable(QStringLiteral("modinfo"))) {
    QStringList args;
    if (!modulesDirOverride.isEmpty()) {
      // modinfo -b <basedir> expects <basedir>/lib/modules/<kernel>; only call
      // if standard layout exists, otherwise rely on fixture file scan above.
    } else {
      if (!ev.targetKernelRelease.isEmpty()) {
        args << QStringLiteral("-k") << ev.targetKernelRelease;
      }
      args << ev.moduleName;
      CommandRunner runner;
      CommandRunner::RunOptions opts;
      opts.timeoutMs = 2500;
      const auto res = runner.run(QStringLiteral("modinfo"), args, opts);
      if (res.success() && !res.stdout.trimmed().isEmpty()) {
        ev.moduleAvailable = true;
        ev.signatureReadable = true;
        const QStringList lines =
            res.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
          const int colon = line.indexOf(QLatin1Char(':'));
          if (colon <= 0) {
            continue;
          }
          const QString key = line.left(colon).trimmed().toLower();
          const QString val = line.mid(colon + 1).trimmed();
          if (key == QStringLiteral("filename")) {
            ev.filename = val;
            if (val == QStringLiteral("(builtin)")) {
              ev.builtIn = true;
              ev.inTree = true;
              if (targetsRunning) {
                ev.loadedInKernel = true;
              }
            }
          } else if (key == QStringLiteral("version")) {
            ev.moduleVersion = val;
          } else if (key == QStringLiteral("srcversion")) {
            ev.srcVersion = val;
          } else if (key == QStringLiteral("vermagic")) {
            ev.vermagic = val;
            ev.vermagicKernelRelease = val.section(QLatin1Char(' '), 0, 0);
          } else if (key == QStringLiteral("depends")) {
            if (!val.isEmpty()) {
              ev.dependencies = val.split(QLatin1Char(','), Qt::SkipEmptyParts);
            }
          } else if (key == QStringLiteral("intree")) {
            ev.inTree =
                (val.compare(QStringLiteral("Y"), Qt::CaseInsensitive) == 0);
          } else if (key == QStringLiteral("signer")) {
            ev.signer = val;
          } else if (key == QStringLiteral("sig_id")) {
            ev.sigId = val;
          }
        }
        if (!ev.builtIn) {
          if (!ev.inTree && !ev.filename.isEmpty()) {
            ev.outOfTree =
                ev.filename.contains(QStringLiteral("/extra/")) ||
                ev.filename.contains(QStringLiteral("/updates/")) ||
                ev.filename.contains(QStringLiteral("/weak-updates/")) ||
                !ev.inTree;
          }
          if (!ev.signer.isEmpty() || !ev.sigId.isEmpty()) {
            ev.signedModule = true;
            ev.signatureState = QStringLiteral("signed");
          } else {
            ev.signedModule = false;
            ev.signatureState = QStringLiteral("unsigned");
          }
        } else {
          ev.signatureState = QStringLiteral("builtin_not_applicable");
        }
      }
    }
  }

  // Honour RO_CONTROL_MODULE_SIGNING_OVERRIDE for deterministic security tests.
  const QString overrideState =
      qEnvironmentVariable("RO_CONTROL_MODULE_SIGNING_OVERRIDE").trimmed();
  if (!overrideState.isEmpty() && !ev.builtIn) {
    const auto sig = queryModuleSigningInfo(ev.moduleName);
    if (sig.status == QStringLiteral("signed")) {
      ev.signatureReadable = true;
      ev.signedModule = true;
      ev.signatureState = QStringLiteral("signed");
      ev.signer = sig.signer;
      ev.sigId = sig.sigId;
    } else if (sig.status == QStringLiteral("unsigned")) {
      ev.signatureReadable = true;
      ev.signedModule = false;
      ev.signatureState = QStringLiteral("unsigned");
      ev.reason = sig.reason;
    } else {
      ev.signatureReadable = false;
      ev.signedModule = false;
      ev.signatureState = QStringLiteral("unreadable");
      ev.reason = sig.reason;
    }
  }

  if (ev.moduleVersion.isEmpty() && targetsRunning &&
      qEnvironmentVariableIsEmpty("RO_CONTROL_PROC_MODULES_PATH")) {
    ev.moduleVersion =
        readTrimmedFile(QStringLiteral("/sys/module/%1/version").arg(normMod));
  }

  if (!ev.vermagicKernelRelease.isEmpty() &&
      !ev.targetKernelRelease.isEmpty()) {
    ev.vermagicMatchesTarget =
        (ev.vermagicKernelRelease == ev.targetKernelRelease);
  }

  // The on-disk file can differ from the binary loaded earlier in this boot.
  ev.trustChainVerified = false;
  if (ev.builtIn) {
    ev.trustChainState = QStringLiteral("not_applicable");
  } else if (sb == QStringLiteral("enabled") && ev.signedModule) {
    ev.trustChainState = QStringLiteral("unverified_key_enrollment");
  } else if (sb == QStringLiteral("disabled")) {
    ev.trustChainState = QStringLiteral("not_enforced_secure_boot_disabled");
  }

  if (!ev.moduleAvailable && ev.reason.isEmpty()) {
    ev.reason = QStringLiteral("Module '%1' was not found for kernel '%2'.")
                    .arg(ev.moduleName, ev.targetKernelRelease);
  }
  return ev;
}

namespace {

QString sysfsRootDir() {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_SYSFS_ROOT").trimmed();
  return overridePath.isEmpty() ? QStringLiteral("/sys") : overridePath;
}

QString classifyPciHardwareClass(const QString &deviceClass,
                                 const QString &pciClassHex,
                                 const QString &vendorName,
                                 const QString &deviceName,
                                 const QString &driver, bool *isVirtualOut) {
  const QString clsLower = deviceClass.toLower();
  const QString hex = pciClassHex.trimmed().toLower();
  const bool virt =
      isVirtualVendorOrDriver(QString(), vendorName, deviceName, driver,
                              driver) ||
      driver.startsWith(QStringLiteral("virtio"), Qt::CaseInsensitive) ||
      driver.startsWith(QStringLiteral("vmw"), Qt::CaseInsensitive) ||
      driver.startsWith(QStringLiteral("hv_"), Qt::CaseInsensitive) ||
      driver.startsWith(QStringLiteral("xen"), Qt::CaseInsensitive);
  if (isVirtualOut) {
    *isVirtualOut = virt;
  }

  if (hex.startsWith(QStringLiteral("0x0280")) ||
      clsLower.contains(QStringLiteral("network controller")) ||
      clsLower.contains(QStringLiteral("wireless")) ||
      clsLower.contains(QStringLiteral("wi-fi")) ||
      deviceName.contains(QStringLiteral("Wi-Fi"), Qt::CaseInsensitive) ||
      deviceName.contains(QStringLiteral("Wireless"), Qt::CaseInsensitive) ||
      deviceName.contains(QStringLiteral("WLAN"), Qt::CaseInsensitive)) {
    return QStringLiteral("network_wifi");
  }
  if (hex.startsWith(QStringLiteral("0x0200")) ||
      clsLower.contains(QStringLiteral("ethernet"))) {
    return virt ? QStringLiteral("virtual_device")
                : QStringLiteral("network_ethernet");
  }
  if (hex.startsWith(QStringLiteral("0x0403")) ||
      hex.startsWith(QStringLiteral("0x0401")) ||
      clsLower.contains(QStringLiteral("audio")) ||
      clsLower.contains(QStringLiteral("multimedia audio"))) {
    return QStringLiteral("audio");
  }
  if (hex.startsWith(QStringLiteral("0x0108")) ||
      clsLower.contains(QStringLiteral("non-volatile memory")) ||
      clsLower.contains(QStringLiteral("nvme"))) {
    return QStringLiteral("storage_nvme");
  }
  if (hex.startsWith(QStringLiteral("0x0106")) ||
      hex.startsWith(QStringLiteral("0x0101")) ||
      hex.startsWith(QStringLiteral("0x0104")) ||
      hex.startsWith(QStringLiteral("0x0100")) ||
      clsLower.contains(QStringLiteral("sata")) ||
      clsLower.contains(QStringLiteral("ahci")) ||
      clsLower.contains(QStringLiteral("raid")) ||
      clsLower.contains(QStringLiteral("scsi")) ||
      clsLower.contains(QStringLiteral("mass storage"))) {
    return virt ? QStringLiteral("virtual_device")
                : QStringLiteral("storage_sata");
  }
  if (hex.startsWith(QStringLiteral("0x0c03")) ||
      clsLower.contains(QStringLiteral("usb controller"))) {
    return QStringLiteral("usb_controller");
  }
  if (isDisplayClass(deviceClass) || hex.startsWith(QStringLiteral("0x03"))) {
    return virt ? QStringLiteral("virtual_device")
                : QStringLiteral("drm_pci_generic");
  }
  if (virt) {
    return QStringLiteral("virtual_device");
  }
  return QString();
}

bool isKnownOemPlatformDriverOrNode(const QString &name,
                                    const QString &driver) {
  static const QStringList kOemTokens = {
      QStringLiteral("asus-wmi"),       QStringLiteral("asus-nb-wmi"),
      QStringLiteral("asus_armoury"),   QStringLiteral("thinkpad_acpi"),
      QStringLiteral("ideapad_acpi"),   QStringLiteral("ideapad_laptop"),
      QStringLiteral("lenovo"),         QStringLiteral("hp-wmi"),
      QStringLiteral("hp_wmi"),         QStringLiteral("dell-laptop"),
      QStringLiteral("dell-wmi"),       QStringLiteral("dell_smm_hwmon"),
      QStringLiteral("msi-wmi"),        QStringLiteral("msi-ec"),
      QStringLiteral("msi_ec"),         QStringLiteral("acer-wmi"),
      QStringLiteral("cros_ec"),        QStringLiteral("framework_laptop"),
      QStringLiteral("samsung-laptop"), QStringLiteral("surface_aggregator"),
  };
  const QString combined = (name + QLatin1Char(' ') + driver).toLower();
  for (const QString &tok : kOemTokens) {
    if (combined.contains(tok)) {
      return true;
    }
  }
  return false;
}

} // namespace

QList<SystemDeviceDriverRecord> querySystemDeviceDrivers(bool forceRefresh) {
  QList<SystemDeviceDriverRecord> records;
  QSet<QString> seenIds;
  const QString sysRoot = sysfsRootDir();
  const bool customSysfs =
      !qEnvironmentVariableIsEmpty("RO_CONTROL_SYSFS_ROOT");

  // 1. PCI devices (from shared lspci cache when using host /sys, plus direct
  // sysfs scan of <sysRoot>/bus/pci/devices so container/fixture hosts without
  // lspci still discover PCI devices reliably).
  QHash<QString, PciDeviceInfo> pciByFullSlot;
  if (!customSysfs) {
    for (const auto &pci : queryPciDevices(forceRefresh)) {
      pciByFullSlot.insert(fullPciSlotAddress(pci.slot), pci);
    }
  }

  const QDir pciBusDir(sysRoot + QStringLiteral("/bus/pci/devices"));
  QStringList pciSlots =
      pciBusDir.exists()
          ? pciBusDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)
          : pciByFullSlot.keys();
  for (const QString &lspciSlot : pciByFullSlot.keys()) {
    if (!pciSlots.contains(lspciSlot)) {
      pciSlots.append(lspciSlot);
    }
  }
  pciSlots.sort();

  for (const QString &slot : pciSlots) {
    const QString fullSlot = fullPciSlotAddress(slot);
    const QString devDir = pciBusDir.filePath(slot);
    const PciDeviceInfo lspciInfo = pciByFullSlot.value(fullSlot);
    const QString classHex = readTrimmedFile(devDir + QStringLiteral("/class"));
    const QString vendorId =
        !lspciInfo.vendorId.isEmpty()
            ? lspciInfo.vendorId
            : readTrimmedFile(devDir + QStringLiteral("/vendor"));
    const QString deviceId =
        !lspciInfo.deviceId.isEmpty()
            ? lspciInfo.deviceId
            : readTrimmedFile(devDir + QStringLiteral("/device"));
    const QString driver =
        QFileInfo(QFileInfo(devDir + QStringLiteral("/driver")).symLinkTarget())
            .fileName();
    const QString kernelMod =
        QFileInfo(QFileInfo(devDir + QStringLiteral("/driver/module"))
                      .symLinkTarget())
            .fileName();

    // Skip primary NVIDIA/AMD/Intel GPUs here only if caller classifies them
    // separately? Keep non-NVIDIA/AMD/Intel display controllers as
    // drm_pci_generic or virtual_device, and skip NVIDIA/AMD/Intel VGA devices
    // that are already represented in UniversalGpuDriverInfo.
    const bool isMajorVendorGpu =
        (lspciInfo.isDisplayController ||
         classHex.startsWith(QStringLiteral("0x03"))) &&
        (vendorId.compare(QStringLiteral("0x10de"), Qt::CaseInsensitive) == 0 ||
         vendorId.compare(QStringLiteral("0x1002"), Qt::CaseInsensitive) == 0 ||
         vendorId.compare(QStringLiteral("0x8086"), Qt::CaseInsensitive) == 0);
    if (isMajorVendorGpu) {
      continue;
    }

    bool isVirt = false;
    const QString hwClass = classifyPciHardwareClass(
        lspciInfo.deviceClass, classHex, lspciInfo.vendorName,
        lspciInfo.deviceName, driver, &isVirt);
    if (hwClass.isEmpty()) {
      continue;
    }

    SystemDeviceDriverRecord rec;
    rec.hardwareId = QStringLiteral("pci:") + fullSlot;
    rec.busType = QStringLiteral("pci");
    rec.busAddress = fullSlot;
    rec.hardwareClass = hwClass;
    rec.vendor =
        lspciInfo.vendorName.isEmpty() ? vendorId : lspciInfo.vendorName;
    rec.vendorId = vendorId;
    rec.deviceId = deviceId;
    rec.model = lspciInfo.deviceName.isEmpty()
                    ? (lspciInfo.deviceClass.isEmpty() ? fullSlot
                                                       : lspciInfo.deviceClass)
                    : lspciInfo.deviceName;
    rec.activeDriver = driver;
    rec.kernelModule = kernelMod.isEmpty() ? driver : kernelMod;
    rec.driverBound = !driver.isEmpty();
    rec.isVirtual = isVirt;
    rec.compatibleModalias =
        readTrimmedFile(devDir + QStringLiteral("/modalias"));
    rec.detectionSource = lspciInfo.slot.isEmpty()
                              ? QStringLiteral("sysfs_pci")
                              : QStringLiteral("lspci_sysfs");

    if (!seenIds.contains(rec.hardwareId)) {
      seenIds.insert(rec.hardwareId);
      records.append(rec);
    }
  }

  // 2. Network interfaces (/sys/class/net/*) for non-PCI or wireless/ethernet
  // enrichment.
  const QDir netDir(sysRoot + QStringLiteral("/class/net"));
  if (netDir.exists()) {
    for (const QString &ifName :
         netDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
      if (ifName == QStringLiteral("lo")) {
        continue;
      }
      const QString ifPath = netDir.filePath(ifName);
      const QFileInfo devLink(ifPath + QStringLiteral("/device"));
      if (!devLink.exists()) {
        continue;
      }
      const QString canonicalDev = devLink.canonicalFilePath().isEmpty()
                                       ? devLink.symLinkTarget()
                                       : devLink.canonicalFilePath();
      const QString devLeaf = QFileInfo(canonicalDev).fileName();
      const QString pciSlot = normalizePciSlotFromName(devLeaf);
      const bool isWireless =
          QDir(ifPath + QStringLiteral("/wireless")).exists() ||
          QDir(ifPath + QStringLiteral("/phy80211")).exists();

      if (!pciSlot.isEmpty()) {
        const QString pciId = QStringLiteral("pci:") + pciSlot;
        for (auto &existing : records) {
          if (existing.hardwareId == pciId) {
            existing.subsystemName = ifName;
            if (isWireless &&
                existing.hardwareClass != QStringLiteral("virtual_device")) {
              existing.hardwareClass = QStringLiteral("network_wifi");
            }
            break;
          }
        }
        continue;
      }

      const QString driver =
          QFileInfo(QFileInfo(canonicalDev + QStringLiteral("/driver"))
                        .symLinkTarget())
              .fileName();
      const QString kernelMod =
          QFileInfo(QFileInfo(canonicalDev + QStringLiteral("/driver/module"))
                        .symLinkTarget())
              .fileName();
      const bool isVirt =
          driver.startsWith(QStringLiteral("virtio"), Qt::CaseInsensitive) ||
          canonicalDev.contains(QStringLiteral("virtio"));
      SystemDeviceDriverRecord rec;
      rec.hardwareId = QStringLiteral("net:") + ifName;
      rec.busType =
          isVirt ? QStringLiteral("virtual") : QStringLiteral("platform");
      rec.busAddress = devLeaf;
      rec.hardwareClass = isVirt       ? QStringLiteral("virtual_device")
                          : isWireless ? QStringLiteral("network_wifi")
                                       : QStringLiteral("network_ethernet");
      rec.model = ifName;
      rec.subsystemName = ifName;
      rec.activeDriver = driver;
      rec.kernelModule = kernelMod.isEmpty() ? driver : kernelMod;
      rec.driverBound = !driver.isEmpty();
      rec.isVirtual = isVirt;
      rec.compatibleModalias =
          readTrimmedFile(canonicalDev + QStringLiteral("/modalias"));
      rec.detectionSource = QStringLiteral("sysfs_net");
      if (!seenIds.contains(rec.hardwareId)) {
        seenIds.insert(rec.hardwareId);
        records.append(rec);
      }
    }
  }

  // 3. Bluetooth adapters (/sys/class/bluetooth/*).
  const QDir btDir(sysRoot + QStringLiteral("/class/bluetooth"));
  if (btDir.exists()) {
    for (const QString &hciName :
         btDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
      const QFileInfo devLink(btDir.filePath(hciName) +
                              QStringLiteral("/device"));
      const QString devPath = devLink.canonicalFilePath().isEmpty()
                                  ? devLink.symLinkTarget()
                                  : devLink.canonicalFilePath();
      const QString driver =
          devPath.isEmpty()
              ? QString()
              : QFileInfo(QFileInfo(devPath + QStringLiteral("/driver"))
                              .symLinkTarget())
                    .fileName();
      const QString kernelMod =
          devPath.isEmpty()
              ? QString()
              : QFileInfo(QFileInfo(devPath + QStringLiteral("/driver/module"))
                              .symLinkTarget())
                    .fileName();
      SystemDeviceDriverRecord rec;
      rec.hardwareId = QStringLiteral("bluetooth:") + hciName;
      rec.busType = devPath.contains(QStringLiteral("/usb"))
                        ? QStringLiteral("usb")
                        : QStringLiteral("platform");
      rec.busAddress = hciName;
      rec.hardwareClass = QStringLiteral("bluetooth");
      rec.model = QStringLiteral("Bluetooth Controller (%1)").arg(hciName);
      rec.subsystemName = hciName;
      rec.activeDriver = driver;
      rec.kernelModule = kernelMod.isEmpty() ? driver : kernelMod;
      rec.driverBound = !driver.isEmpty();
      rec.compatibleModalias =
          devPath.isEmpty()
              ? QString()
              : readTrimmedFile(devPath + QStringLiteral("/modalias"));
      rec.detectionSource = QStringLiteral("sysfs_bluetooth");
      if (!seenIds.contains(rec.hardwareId)) {
        seenIds.insert(rec.hardwareId);
        records.append(rec);
      }
    }
  }

  // 4. Sound cards (/sys/class/sound/card*) for non-PCI / SoC audio.
  const QDir sndDir(sysRoot + QStringLiteral("/class/sound"));
  if (sndDir.exists()) {
    for (const QString &cardName :
         sndDir.entryList({QStringLiteral("card*")},
                          QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
      const QString cardPath = sndDir.filePath(cardName);
      const QFileInfo devLink(cardPath + QStringLiteral("/device"));
      const QString devPath = devLink.canonicalFilePath().isEmpty()
                                  ? devLink.symLinkTarget()
                                  : devLink.canonicalFilePath();
      const QString devLeaf = QFileInfo(devPath).fileName();
      if (!normalizePciSlotFromName(devLeaf).isEmpty()) {
        continue; // Already captured via PCI audio scan
      }
      const QString driver =
          devPath.isEmpty()
              ? QString()
              : QFileInfo(QFileInfo(devPath + QStringLiteral("/driver"))
                              .symLinkTarget())
                    .fileName();
      const QString kernelMod =
          devPath.isEmpty()
              ? QString()
              : QFileInfo(QFileInfo(devPath + QStringLiteral("/driver/module"))
                              .symLinkTarget())
                    .fileName();
      const QString soundId = readTrimmedFile(cardPath + QStringLiteral("/id"));
      SystemDeviceDriverRecord rec;
      rec.hardwareId = QStringLiteral("sound:") + cardName;
      rec.busType = devPath.contains(QStringLiteral("/usb"))
                        ? QStringLiteral("usb")
                        : QStringLiteral("platform");
      rec.busAddress = devLeaf.isEmpty() ? cardName : devLeaf;
      rec.hardwareClass = QStringLiteral("audio");
      rec.model = soundId.isEmpty() ? cardName : soundId;
      rec.subsystemName = cardName;
      rec.activeDriver = driver;
      rec.kernelModule = kernelMod.isEmpty() ? driver : kernelMod;
      rec.driverBound = !driver.isEmpty();
      rec.detectionSource = QStringLiteral("sysfs_sound");
      if (!seenIds.contains(rec.hardwareId)) {
        seenIds.insert(rec.hardwareId);
        records.append(rec);
      }
    }
  }

  // 5. NVMe controllers (/sys/class/nvme/*) when not already captured via PCI.
  const QDir nvmeDir(sysRoot + QStringLiteral("/class/nvme"));
  if (nvmeDir.exists()) {
    for (const QString &ctrlName :
         nvmeDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
      const QString ctrlPath = nvmeDir.filePath(ctrlName);
      const QFileInfo devLink(ctrlPath + QStringLiteral("/device"));
      const QString devPath = devLink.canonicalFilePath().isEmpty()
                                  ? devLink.symLinkTarget()
                                  : devLink.canonicalFilePath();
      const QString pciSlot =
          normalizePciSlotFromName(QFileInfo(devPath).fileName());
      const QString model =
          readTrimmedFile(ctrlPath + QStringLiteral("/model"));
      if (!pciSlot.isEmpty()) {
        const QString pciId = QStringLiteral("pci:") + pciSlot;
        for (auto &existing : records) {
          if (existing.hardwareId == pciId) {
            existing.subsystemName = ctrlName;
            if (!model.isEmpty()) {
              existing.model = model;
            }
            break;
          }
        }
        continue;
      }
      const QString driver =
          devPath.isEmpty()
              ? QStringLiteral("nvme")
              : QFileInfo(QFileInfo(devPath + QStringLiteral("/driver"))
                              .symLinkTarget())
                    .fileName();
      SystemDeviceDriverRecord rec;
      rec.hardwareId = QStringLiteral("nvme:") + ctrlName;
      rec.busType = QStringLiteral("platform");
      rec.busAddress = ctrlName;
      rec.hardwareClass = QStringLiteral("storage_nvme");
      rec.model = model.isEmpty() ? ctrlName : model;
      rec.subsystemName = ctrlName;
      rec.activeDriver = driver;
      rec.kernelModule = driver;
      rec.driverBound = !driver.isEmpty();
      rec.detectionSource = QStringLiteral("sysfs_nvme");
      if (!seenIds.contains(rec.hardwareId)) {
        seenIds.insert(rec.hardwareId);
        records.append(rec);
      }
    }
  }

  // 6. Platform bus (/sys/bus/platform/devices/*) for ARM64/DeviceTree SoC
  // peripherals, USB platform controllers (dwc3/xhci-plat), and x86 OEM WMI/EC
  // platform drivers (bounded to 48 relevant nodes to keep scan < 5 ms).
  const QDir platDir(sysRoot + QStringLiteral("/bus/platform/devices"));
  if (platDir.exists()) {
    const QString arch = CapabilityProbe::normalizedCpuArchitecture();
    const bool isArm64 =
        (arch == QStringLiteral("aarch64") || arch == QStringLiteral("arm64"));
    int platformAdded = 0;
    for (const QString &nodeName :
         platDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
      if (platformAdded >= 48) {
        break;
      }
      if (nodeName.startsWith(QStringLiteral("serial8250")) ||
          nodeName.startsWith(QStringLiteral("reg-dummy")) ||
          nodeName.startsWith(QStringLiteral("Fixed MDIO")) ||
          nodeName.startsWith(QStringLiteral("pcspkr")) ||
          nodeName.startsWith(QStringLiteral("regulatory"))) {
        continue;
      }
      const QString nodePath = platDir.filePath(nodeName);
      const QString driver =
          QFileInfo(
              QFileInfo(nodePath + QStringLiteral("/driver")).symLinkTarget())
              .fileName();
      const QString kernelMod =
          QFileInfo(QFileInfo(nodePath + QStringLiteral("/driver/module"))
                        .symLinkTarget())
              .fileName();
      QString compatible;
      QFile compatFile(nodePath + QStringLiteral("/of_node/compatible"));
      if (compatFile.open(QIODevice::ReadOnly)) {
        const QByteArray raw = compatFile.read(256);
        QList<QByteArray> parts = raw.split('\0');
        QStringList compatList;
        for (const QByteArray &p : parts) {
          if (!p.trimmed().isEmpty()) {
            compatList.append(QString::fromUtf8(p.trimmed()));
          }
        }
        compatible = compatList.join(QStringLiteral(", "));
      }

      const bool isOem = isKnownOemPlatformDriverOrNode(nodeName, driver);
      const bool isPlatUsb =
          nodeName.contains(QStringLiteral("usb"), Qt::CaseInsensitive) ||
          driver.contains(QStringLiteral("xhci"), Qt::CaseInsensitive) ||
          driver.contains(QStringLiteral("dwc3"), Qt::CaseInsensitive) ||
          driver.contains(QStringLiteral("ehci"), Qt::CaseInsensitive);
      const bool isVirt =
          nodeName.contains(QStringLiteral("virtio"), Qt::CaseInsensitive) ||
          driver.contains(QStringLiteral("virtio"), Qt::CaseInsensitive) ||
          compatible.contains(QStringLiteral("virtio"), Qt::CaseInsensitive);

      if (!isOem && !isPlatUsb && !isVirt &&
          !(isArm64 && (!compatible.isEmpty() || !driver.isEmpty())) &&
          !(customSysfs && (!compatible.isEmpty() || !driver.isEmpty()))) {
        continue;
      }

      SystemDeviceDriverRecord rec;
      rec.hardwareId = QStringLiteral("platform:") + nodeName;
      rec.busType = QStringLiteral("platform");
      rec.busAddress = nodeName;
      rec.hardwareClass = isOem       ? QStringLiteral("oem_platform")
                          : isPlatUsb ? QStringLiteral("usb_controller")
                          : isVirt    ? QStringLiteral("virtual_device")
                                      : QStringLiteral("arm64_platform");
      rec.model = compatible.isEmpty()
                      ? nodeName
                      : QStringLiteral("%1 (%2)").arg(nodeName, compatible);
      rec.activeDriver = driver;
      rec.kernelModule = kernelMod.isEmpty() ? driver : kernelMod;
      rec.driverBound = !driver.isEmpty();
      rec.isVirtual = isVirt;
      rec.compatibleModalias =
          compatible.isEmpty()
              ? readTrimmedFile(nodePath + QStringLiteral("/modalias"))
              : compatible;
      rec.detectionSource = compatible.isEmpty()
                                ? QStringLiteral("sysfs_platform")
                                : QStringLiteral("sysfs_devicetree");
      if (!seenIds.contains(rec.hardwareId)) {
        seenIds.insert(rec.hardwareId);
        records.append(rec);
        ++platformAdded;
      }
    }
  }

  return records;
}

KernelCompatibilityProbe queryKernelCompatibilityProbe(bool forceRefresh) {
  const QString rpmPath =
      CommandRunner::resolveProgramPath(QStringLiteral("rpm"));
  const QString modulesDirOverride =
      qEnvironmentVariable("RO_CONTROL_MODULES_DIR").trimmed();
  const QString firmwareDirOverride =
      qEnvironmentVariable("RO_CONTROL_FIRMWARE_DIR").trimmed();
  const QString cacheKey = rpmPath + QLatin1Char('|') + modulesDirOverride +
                           QLatin1Char('|') + firmwareDirOverride;
  quint64 cacheRevision;
  {
    QMutexLocker locker(&g_kernelCompatMutex);
    cacheRevision = g_kernelCompatRevision;
    if (!forceRefresh && g_kernelCompatValid && g_kernelCompatKey == cacheKey &&
        g_kernelCompatTimer.isValid() &&
        g_kernelCompatTimer.elapsed() < kKernelInfoCacheTtlMs) {
      return g_kernelCompatProbe;
    }
  }

  KernelCompatibilityProbe probe;
  const auto platform = queryPlatformInfo(forceRefresh);
  probe.runningKernel = platform.kernelRelease;

  const QString modulesRoot = modulesDirOverride.isEmpty()
                                  ? QStringLiteral("/lib/modules")
                                  : modulesDirOverride;
  if (!probe.runningKernel.isEmpty()) {
    const QString buildPath =
        QDir(modulesRoot)
            .filePath(probe.runningKernel + QStringLiteral("/build"));
    probe.kernelDevelPath = buildPath;
    probe.kernelDevelVerified = true;
    probe.kernelDevelPresent = QFileInfo::exists(buildPath);
  }

  const QString firmwareRoot = firmwareDirOverride.isEmpty()
                                   ? QStringLiteral("/lib/firmware")
                                   : firmwareDirOverride;
  probe.firmwareDirPresent = QFileInfo(firmwareRoot).isDir();

  const QStringList queryPkgs = {
      QStringLiteral("kernel-devel"),
      QStringLiteral("ro-kernel-stable-devel"),
      QStringLiteral("ro-kernel-experimental-devel"),
      QStringLiteral("linux-firmware"),
      QStringLiteral("amd-gpu-firmware"),
      QStringLiteral("intel-gpu-firmware"),
  };
  const auto rpmSnap = queryRpmPackages(queryPkgs, forceRefresh);
  probe.rpmAvailable = rpmSnap.rpmAvailable;
  if (rpmSnap.rpmAvailable) {
    if (!probe.kernelDevelPresent &&
        (rpmSnap.installedPackages.contains(QStringLiteral("kernel-devel")) ||
         rpmSnap.installedPackages.contains(
             QStringLiteral("ro-kernel-stable-devel")) ||
         rpmSnap.installedPackages.contains(
             QStringLiteral("ro-kernel-experimental-devel")))) {
      // Package exists, though headers for the exact running kernel may still
      // require a matching kernel-devel release or reboot.
      probe.kernelDevelVerified = true;
    }
    for (const QString &fwPkg :
         {QStringLiteral("linux-firmware"), QStringLiteral("amd-gpu-firmware"),
          QStringLiteral("intel-gpu-firmware")}) {
      if (rpmSnap.installedVersions.contains(fwPkg)) {
        probe.firmwarePackages.insert(fwPkg,
                                      rpmSnap.installedVersions.value(fwPkg));
      }
    }

    // Query installed kernel-core and RO-Kernel core releases to detect
    // pending reboot after a kernel update.
    CommandRunner runner;
    CommandRunner::RunOptions opts;
    opts.timeoutMs = 3000;
    const auto res = runner.run(
        QStringLiteral("rpm"),
        {QStringLiteral("-q"), QStringLiteral("--qf"),
         QStringLiteral("%{NAME}|%{VERSION}-%{RELEASE}.%{ARCH}\\n"),
         QStringLiteral("kernel-core"), QStringLiteral("ro-kernel-stable-core"),
         QStringLiteral("ro-kernel-experimental-core")},
        opts);
    if (res.success() || !res.stdout.isEmpty()) {
      const QStringList lines =
          res.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
      for (const QString &line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty() ||
            trimmed.contains(QStringLiteral("is not installed"))) {
          continue;
        }
        const int sep = trimmed.indexOf(QLatin1Char('|'));
        const QString pkgName = sep > 0 ? trimmed.left(sep).trimmed()
                                        : QStringLiteral("kernel-core");
        QString rel = sep > 0 ? trimmed.mid(sep + 1).trimmed() : trimmed;
        // RO-Kernel RPM release uses .ro_stable / .ro_experimental buildid in
        // uname -r; normalize if needed while preserving standard Fedora format
        if (pkgName == QStringLiteral("ro-kernel-stable-core") &&
            !rel.contains(QStringLiteral(".ro_stable"), Qt::CaseInsensitive)) {
          const int lastDot = rel.lastIndexOf(QLatin1Char('.'));
          if (lastDot > 0) {
            rel.insert(lastDot, QStringLiteral(".ro_stable"));
          }
        } else if (pkgName == QStringLiteral("ro-kernel-experimental-core") &&
                   !rel.contains(QStringLiteral(".ro_experimental"),
                                 Qt::CaseInsensitive)) {
          const int lastDot = rel.lastIndexOf(QLatin1Char('.'));
          if (lastDot > 0) {
            rel.insert(lastDot, QStringLiteral(".ro_experimental"));
          }
        }
        if (!rel.isEmpty() && !probe.installedKernelReleases.contains(rel)) {
          probe.installedKernelReleases.append(rel);
        }
      }
    }

    // Compare installed kernel releases with running kernel using RPM EVR
    // semantics (stripping trailing .<arch> before comparison).
    auto stripArch = [](const QString &krel) -> QString {
      const int lastDot = krel.lastIndexOf(QLatin1Char('.'));
      if (lastDot > 0) {
        const QString tail = krel.mid(lastDot + 1);
        if (tail == QStringLiteral("x86_64") ||
            tail == QStringLiteral("aarch64") ||
            tail == QStringLiteral("arm64") ||
            tail == QStringLiteral("ppc64le") ||
            tail == QStringLiteral("s390x") ||
            tail == QStringLiteral("riscv64")) {
          return krel.left(lastDot);
        }
      }
      return krel;
    };

    const QString runningEvr = stripArch(probe.runningKernel);
    QString bestKernel;
    QString bestEvr;
    for (const QString &rel : probe.installedKernelReleases) {
      const QString relEvr = stripArch(rel);
      if (bestKernel.isEmpty() || RpmVersion::compareEvr(relEvr, bestEvr) > 0) {
        bestKernel = rel;
        bestEvr = relEvr;
      }
    }
    probe.latestInstalledKernel = bestKernel;
    if (!runningEvr.isEmpty() && !bestEvr.isEmpty() &&
        RpmVersion::compareEvr(bestEvr, runningEvr) > 0) {
      probe.newerKernelInstalled = true;
    }
  }

  {
    QMutexLocker locker(&g_kernelCompatMutex);
    if (cacheRevision == g_kernelCompatRevision) {
      g_kernelCompatProbe = probe;
      g_kernelCompatKey = cacheKey;
      g_kernelCompatTimer.restart();
      g_kernelCompatValid = true;
    }
  }
  return probe;
}

QJsonObject InstalledKernelPackage::toJson() const {
  return QJsonObject{
      {QStringLiteral("packageName"), packageName},
      {QStringLiteral("version"), version},
      {QStringLiteral("release"), release},
      {QStringLiteral("architecture"), architecture},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("provider"), provider},
      {QStringLiteral("isRoKernel"), isRoKernel},
      {QStringLiteral("verificationLevel"), verificationLevel},
      {QStringLiteral("develInstalled"), develInstalled},
      {QStringLiteral("isRunning"), isRunning},
  };
}

QVariantMap InstalledKernelPackage::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject KernelInfo::toJson() const {
  QJsonArray pkgArr;
  for (const auto &pkg : installedKernelPackages) {
    pkgArr.append(pkg.toJson());
  }
  return QJsonObject{
      {QStringLiteral("runningKernel"), runningKernel},
      {QStringLiteral("architecture"), architecture},
      {QStringLiteral("installedKernelPackages"), pkgArr},
      {QStringLiteral("installedKernelReleases"),
       QJsonArray::fromStringList(installedKernelReleases)},
      {QStringLiteral("latestInstalledKernel"), latestInstalledKernel},
      {QStringLiteral("runningMatchesLatestInstalled"),
       runningMatchesLatestInstalled},
      {QStringLiteral("newerKernelInstalled"), newerKernelInstalled},
      {QStringLiteral("kernelProvider"), kernelProvider},
      {QStringLiteral("kernelVendor"), kernelVendor},
      {QStringLiteral("roKernelStatus"), roKernelStatus},
      {QStringLiteral("roKernelBranch"), roKernelBranch},
      {QStringLiteral("roKernelSourceRepo"), roKernelSourceRepo},
      {QStringLiteral("kernelConfigStatus"), kernelConfigStatus},
      {QStringLiteral("kernelConfigSummary"),
       QJsonObject::fromVariantMap(kernelConfigSummary)},
      {QStringLiteral("loadedModules"),
       QJsonArray::fromStringList(loadedModules)},
      {QStringLiteral("outOfTreeModules"),
       QJsonArray::fromStringList(outOfTreeModules)},
      {QStringLiteral("kernelDevelPresent"), kernelDevelPresent},
      {QStringLiteral("kernelDevelVerified"), kernelDevelVerified},
      {QStringLiteral("kernelDevelPackage"), kernelDevelPackage},
      {QStringLiteral("latestKernelDevelPresent"), latestKernelDevelPresent},
      {QStringLiteral("latestKernelDevelVerified"), latestKernelDevelVerified},
      {QStringLiteral("secureBootState"), secureBootState},
      {QStringLiteral("moduleSigningSummary"), moduleSigningSummary},
      {QStringLiteral("rebootRequired"), rebootRequired},
      {QStringLiteral("rebootReason"), rebootReason},
      {QStringLiteral("dataSource"), dataSource},
      {QStringLiteral("verificationLevel"), verificationLevel},
      {QStringLiteral("notes"), QJsonArray::fromStringList(notes)},
      {QStringLiteral("uncertainties"),
       QJsonArray::fromStringList(uncertainties)},
  };
}

QVariantMap KernelInfo::toVariantMap() const { return toJson().toVariantMap(); }

namespace {

QString stripKernelArchSuffix(const QString &krel) {
  const int lastDot = krel.lastIndexOf(QLatin1Char('.'));
  if (lastDot > 0) {
    const QString tail = krel.mid(lastDot + 1);
    if (tail == QStringLiteral("x86_64") || tail == QStringLiteral("aarch64") ||
        tail == QStringLiteral("arm64") || tail == QStringLiteral("ppc64le") ||
        tail == QStringLiteral("s390x") || tail == QStringLiteral("riscv64")) {
      return krel.left(lastDot);
    }
  }
  return krel;
}

bool releaseHintsRoKernelStable(const QString &release) {
  return release.contains(QStringLiteral(".ro_stable"), Qt::CaseInsensitive) ||
         release.contains(QStringLiteral("ro-kernel-stable"),
                          Qt::CaseInsensitive);
}

bool releaseHintsRoKernelExperimental(const QString &release) {
  return release.contains(QStringLiteral(".ro_experimental"),
                          Qt::CaseInsensitive) ||
         release.contains(QStringLiteral("ro-kernel-experimental"),
                          Qt::CaseInsensitive);
}

bool releaseHintsRoKernelGeneric(const QString &release) {
  return releaseHintsRoKernelStable(release) ||
         releaseHintsRoKernelExperimental(release) ||
         release.contains(QStringLiteral("ro-kernel"), Qt::CaseInsensitive) ||
         release.contains(QStringLiteral("roasd"), Qt::CaseInsensitive);
}

QString classifyKernelPackageProvider(const QString &pkgName,
                                      const QString &vendor,
                                      bool *isRoKernelOut, QString *branchOut) {
  const QString lowerName = pkgName.trimmed().toLower();
  const QString lowerVendor = vendor.trimmed().toLower();

  if (lowerName.startsWith(QStringLiteral("ro-kernel-stable"))) {
    if (isRoKernelOut)
      *isRoKernelOut = true;
    if (branchOut)
      *branchOut = QStringLiteral("stable");
    return QStringLiteral("ro-kernel-stable");
  }
  if (lowerName.startsWith(QStringLiteral("ro-kernel-experimental"))) {
    if (isRoKernelOut)
      *isRoKernelOut = true;
    if (branchOut)
      *branchOut = QStringLiteral("experimental");
    return QStringLiteral("ro-kernel-experimental");
  }
  if (lowerVendor.contains(QStringLiteral("ro-asd"))) {
    if (isRoKernelOut)
      *isRoKernelOut = true;
    if (branchOut)
      *branchOut = QStringLiteral("unknown");
    return QStringLiteral("ro-kernel");
  }
  if (isRoKernelOut)
    *isRoKernelOut = false;
  if (branchOut)
    *branchOut = QStringLiteral("none");
  if (lowerVendor.contains(QStringLiteral("fedora")) ||
      lowerName == QStringLiteral("kernel-core") ||
      lowerName == QStringLiteral("kernel")) {
    return QStringLiteral("fedora");
  }
  if (!lowerVendor.isEmpty() && lowerVendor != QStringLiteral("(none)")) {
    return QStringLiteral("custom");
  }
  return QStringLiteral("unknown");
}

void readProcModulesSummary(QStringList &loadedOut, QStringList &outOfTreeOut) {
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_PROC_MODULES_PATH").trimmed();
  const QString modulesPath =
      overridePath.isEmpty() ? QStringLiteral("/proc/modules") : overridePath;
  QFile file(modulesPath);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return;
  }

  static const QSet<QString> kInterestingModules = {
      QStringLiteral("nvidia"),
      QStringLiteral("nvidia_drm"),
      QStringLiteral("nvidia_modeset"),
      QStringLiteral("nvidia_uvm"),
      QStringLiteral("nouveau"),
      QStringLiteral("amdgpu"),
      QStringLiteral("radeon"),
      QStringLiteral("i915"),
      QStringLiteral("xe"),
      QStringLiteral("asus_wmi"),
      QStringLiteral("asus_nb_wmi"),
      QStringLiteral("asus_armoury"),
      QStringLiteral("asus_ec_sensors"),
      QStringLiteral("ideapad_laptop"),
      QStringLiteral("thinkpad_acpi"),
      QStringLiteral("legion_laptop"),
      QStringLiteral("msi_ec"),
      QStringLiteral("msi_wmi"),
      QStringLiteral("msi_laptop"),
      QStringLiteral("dell_wmi"),
      QStringLiteral("dell_laptop"),
      QStringLiteral("hp_wmi"),
      QStringLiteral("acer_wmi"),
      QStringLiteral("cros_ec"),
      QStringLiteral("cros_ec_lpcs"),
      QStringLiteral("framework_laptop"),
      QStringLiteral("v4l2loopback"),
      QStringLiteral("vboxdrv"),
  };

  static const QSet<QString> kKnownOutOfTree = {
      QStringLiteral("nvidia"),          QStringLiteral("nvidia_drm"),
      QStringLiteral("nvidia_modeset"),  QStringLiteral("nvidia_uvm"),
      QStringLiteral("legion_laptop"),   QStringLiteral("msi_ec"),
      QStringLiteral("asus_ec_sensors"), QStringLiteral("v4l2loopback"),
      QStringLiteral("vboxdrv"),
  };

  QTextStream in(&file);
  while (!in.atEnd()) {
    const QString line = in.readLine().trimmed();
    if (line.isEmpty())
      continue;
    const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.isEmpty())
      continue;
    const QString modName = parts.at(0);
    const bool taintedOot = line.contains(QStringLiteral("(O")) ||
                            line.contains(QStringLiteral("O)"));
    if (kInterestingModules.contains(modName) || taintedOot) {
      if (!loadedOut.contains(modName)) {
        loadedOut.append(modName);
      }
    }
    if (taintedOot || kKnownOutOfTree.contains(modName)) {
      if (!outOfTreeOut.contains(modName)) {
        outOfTreeOut.append(modName);
      }
    }
  }
  loadedOut.sort();
  outOfTreeOut.sort();
}

void readKernelConfigSummary(const QString &runningKernel, QString &statusOut,
                             QVariantMap &summaryOut) {
  statusOut = QStringLiteral("unknown");
  summaryOut.clear();

  QStringList candidatePaths;
  const QString overridePath =
      qEnvironmentVariable("RO_CONTROL_KERNEL_CONFIG_PATH").trimmed();
  if (!overridePath.isEmpty()) {
    candidatePaths.append(overridePath);
  } else if (!runningKernel.isEmpty()) {
    candidatePaths.append(QStringLiteral("/boot/config-%1").arg(runningKernel));
    candidatePaths.append(
        QStringLiteral("/lib/modules/%1/config").arg(runningKernel));
  }

  QString foundSource;
  QFile cfgFile;
  for (const QString &path : candidatePaths) {
    if (QFileInfo::exists(path)) {
      cfgFile.setFileName(path);
      if (cfgFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        foundSource = path.startsWith(QStringLiteral("/boot/"))
                          ? QStringLiteral("boot_config")
                      : path.startsWith(QStringLiteral("/lib/modules/"))
                          ? QStringLiteral("modules_config")
                          : QStringLiteral("config_file");
        break;
      }
    }
  }

  if (!cfgFile.isOpen()) {
    statusOut = runningKernel.isEmpty() ? QStringLiteral("unknown")
                                        : QStringLiteral("unavailable");
    return;
  }

  statusOut = QStringLiteral("available");
  summaryOut.insert(QStringLiteral("source"), foundSource);

  QString preemption = QStringLiteral("unknown");
  QString moduleSig = QStringLiteral("unknown");
  QString moduleSigForce = QStringLiteral("unknown");
  QString drmAmdgpu = QStringLiteral("unknown");
  QString drmI915 = QStringLiteral("unknown");
  QString drmXe = QStringLiteral("unknown");

  QTextStream in(&cfgFile);
  while (!in.atEnd()) {
    const QString line = in.readLine().trimmed();
    if (line == QStringLiteral("CONFIG_MODULE_SIG=y"))
      moduleSig = QStringLiteral("enabled");
    else if (line == QStringLiteral("# CONFIG_MODULE_SIG is not set"))
      moduleSig = QStringLiteral("disabled");
    else if (line == QStringLiteral("CONFIG_MODULE_SIG_FORCE=y"))
      moduleSigForce = QStringLiteral("enabled");
    else if (line == QStringLiteral("# CONFIG_MODULE_SIG_FORCE is not set"))
      moduleSigForce = QStringLiteral("disabled");
    else if (line == QStringLiteral("CONFIG_PREEMPT_DYNAMIC=y"))
      preemption = QStringLiteral("dynamic");
    else if (line == QStringLiteral("CONFIG_PREEMPT=y") &&
             preemption == QStringLiteral("unknown"))
      preemption = QStringLiteral("full");
    else if (line == QStringLiteral("CONFIG_PREEMPT_VOLUNTARY=y") &&
             preemption == QStringLiteral("unknown"))
      preemption = QStringLiteral("voluntary");
    else if (line == QStringLiteral("CONFIG_DRM_AMDGPU=m") ||
             line == QStringLiteral("CONFIG_DRM_AMDGPU=y"))
      drmAmdgpu = QStringLiteral("enabled");
    else if (line == QStringLiteral("CONFIG_DRM_I915=m") ||
             line == QStringLiteral("CONFIG_DRM_I915=y"))
      drmI915 = QStringLiteral("enabled");
    else if (line == QStringLiteral("CONFIG_DRM_XE=m") ||
             line == QStringLiteral("CONFIG_DRM_XE=y"))
      drmXe = QStringLiteral("enabled");
  }

  summaryOut.insert(QStringLiteral("moduleSigning"), moduleSig);
  summaryOut.insert(QStringLiteral("moduleSigningForce"), moduleSigForce);
  summaryOut.insert(QStringLiteral("preemption"), preemption);
  summaryOut.insert(QStringLiteral("drmAmdgpu"), drmAmdgpu);
  summaryOut.insert(QStringLiteral("drmI915"), drmI915);
  summaryOut.insert(QStringLiteral("drmXe"), drmXe);
}

} // namespace

KernelInfo buildKernelInfo(
    const SystemPlatformInfo &platform,
    const QList<InstalledKernelPackage> &installedPackages,
    const QStringList &loadedModules, const QStringList &outOfTreeModules,
    bool runningDevelPresent, bool runningDevelVerified,
    const QString &runningDevelPackage, bool latestDevelPresent,
    bool latestDevelVerified, const QString &secureBootState,
    const QString &kernelConfigStatus, const QVariantMap &kernelConfigSummary,
    const QString &moduleSigningSummary, bool rpmAvailable) {
  KernelInfo info;
  info.runningKernel = platform.kernelRelease.trimmed();
  info.architecture = platform.architecture.trimmed().isEmpty()
                          ? QStringLiteral("unknown")
                          : platform.architecture.trimmed();
  info.loadedModules = loadedModules;
  info.outOfTreeModules = outOfTreeModules;
  info.kernelDevelPresent = runningDevelPresent;
  info.kernelDevelVerified = runningDevelVerified;
  info.kernelDevelPackage = runningDevelPackage;
  info.latestKernelDevelPresent = latestDevelPresent;
  info.latestKernelDevelVerified = latestDevelVerified;
  info.secureBootState = secureBootState.trimmed().isEmpty()
                             ? QStringLiteral("unknown")
                             : secureBootState.trimmed();
  info.kernelConfigStatus = kernelConfigStatus.trimmed().isEmpty()
                                ? QStringLiteral("unknown")
                                : kernelConfigStatus.trimmed();
  info.kernelConfigSummary = kernelConfigSummary;
  info.moduleSigningSummary = moduleSigningSummary.trimmed().isEmpty()
                                  ? QStringLiteral("unverified")
                                  : moduleSigningSummary.trimmed();

  QStringList sources;
  if (!info.runningKernel.isEmpty())
    sources.append(QStringLiteral("uname"));
  if (rpmAvailable && !installedPackages.isEmpty())
    sources.append(QStringLiteral("rpm"));
  if (!loadedModules.isEmpty())
    sources.append(QStringLiteral("procfs"));
  if (info.kernelConfigStatus == QStringLiteral("available"))
    sources.append(QStringLiteral("kernel_config"));
  info.dataSource = sources.isEmpty() ? QStringLiteral("unknown")
                                      : sources.join(QLatin1Char('+'));

  const QString runningEvr = stripKernelArchSuffix(info.runningKernel);
  QString bestKernel;
  QString bestEvr;
  const InstalledKernelPackage *matchedRunningPkg = nullptr;

  for (InstalledKernelPackage pkg : installedPackages) {
    bool isRo = false;
    QString branch;
    pkg.provider = classifyKernelPackageProvider(pkg.packageName, pkg.vendor,
                                                 &isRo, &branch);
    pkg.isRoKernel = isRo;
    pkg.verificationLevel = !pkg.packageName.isEmpty()
                                ? QStringLiteral("verified_rpm_metadata")
                                : QStringLiteral("unverified");
    pkg.isRunning = !info.runningKernel.isEmpty() &&
                    (pkg.release == info.runningKernel ||
                     stripKernelArchSuffix(pkg.release) == runningEvr);
    if (!pkg.release.isEmpty() &&
        !info.installedKernelReleases.contains(pkg.release)) {
      info.installedKernelReleases.append(pkg.release);
    }
    const QString relEvr = stripKernelArchSuffix(pkg.release);
    if (!pkg.release.isEmpty() &&
        (bestKernel.isEmpty() || RpmVersion::compareEvr(relEvr, bestEvr) > 0)) {
      bestKernel = pkg.release;
      bestEvr = relEvr;
    }
    info.installedKernelPackages.append(pkg);
  }

  for (const auto &pkg : info.installedKernelPackages) {
    if (pkg.isRunning) {
      matchedRunningPkg = &pkg;
      break;
    }
  }

  info.latestInstalledKernel = bestKernel;
  if (!runningEvr.isEmpty() && !bestEvr.isEmpty()) {
    const int cmp = RpmVersion::compareEvr(bestEvr, runningEvr);
    info.newerKernelInstalled = (cmp > 0);
    info.runningMatchesLatestInstalled = (cmp == 0);
    if (info.newerKernelInstalled) {
      info.rebootRequired = true;
      info.rebootReason =
          QStringLiteral("System is running kernel %1, while newer kernel %2 "
                         "is installed.")
              .arg(info.runningKernel, info.latestInstalledKernel);
    }
  }

  if (matchedRunningPkg) {
    info.kernelProvider = matchedRunningPkg->provider;
    info.kernelVendor = matchedRunningPkg->vendor.isEmpty()
                            ? QStringLiteral("unknown")
                            : matchedRunningPkg->vendor;
    if (matchedRunningPkg->isRoKernel) {
      info.roKernelStatus = QStringLiteral("verified");
      if (matchedRunningPkg->provider == QStringLiteral("ro-kernel-stable")) {
        info.roKernelBranch = QStringLiteral("stable");
      } else if (matchedRunningPkg->provider ==
                 QStringLiteral("ro-kernel-experimental")) {
        info.roKernelBranch = QStringLiteral("experimental");
      } else {
        info.roKernelBranch = QStringLiteral("unknown");
      }
      info.notes.append(
          QStringLiteral("RO-Kernel verified via RPM package metadata (%1).")
              .arg(matchedRunningPkg->packageName));
    } else {
      info.roKernelStatus = QStringLiteral("not_detected");
      info.roKernelBranch = QStringLiteral("none");
      if (releaseHintsRoKernelGeneric(info.runningKernel)) {
        info.uncertainties.append(
            QStringLiteral("Kernel release string contains an RO-Kernel-like "
                           "marker, but RPM "
                           "metadata identifies it as '%1' (%2).")
                .arg(matchedRunningPkg->packageName, info.kernelVendor));
      }
    }
    info.verificationLevel = QStringLiteral("verified");
  } else if (releaseHintsRoKernelGeneric(info.runningKernel)) {
    // Strictly never treat uname string alone as verified RO-Kernel origin.
    info.roKernelStatus = QStringLiteral("unverified_hint");
    info.kernelProvider = QStringLiteral("unknown");
    info.kernelVendor = QStringLiteral("unknown");
    info.roKernelBranch = releaseHintsRoKernelStable(info.runningKernel)
                              ? QStringLiteral("stable")
                          : releaseHintsRoKernelExperimental(info.runningKernel)
                              ? QStringLiteral("experimental")
                              : QStringLiteral("unknown");
    info.verificationLevel = QStringLiteral("partial");
    info.uncertainties.append(QStringLiteral(
        "Kernel release string resembles RO-Kernel, but no matching verified "
        "RO-Kernel RPM package metadata was found."));
  } else if (!info.runningKernel.isEmpty()) {
    info.roKernelStatus =
        rpmAvailable ? QStringLiteral("unknown") : QStringLiteral("unknown");
    info.roKernelBranch = QStringLiteral("unknown");
    info.kernelProvider = QStringLiteral("unknown");
    info.kernelVendor = QStringLiteral("unknown");
    info.verificationLevel =
        rpmAvailable ? QStringLiteral("partial") : QStringLiteral("unverified");
    info.uncertainties.append(QStringLiteral(
        "Running kernel could not be matched to an installed RPM kernel "
        "package; origin and provider remain unverified."));
  } else {
    info.roKernelStatus = QStringLiteral("unknown");
    info.roKernelBranch = QStringLiteral("unknown");
    info.verificationLevel = QStringLiteral("unverified");
    info.uncertainties.append(
        QStringLiteral("Running kernel release could not be read."));
  }

  return info;
}

KernelInfo queryKernelInfo(bool forceRefresh) {
  const QString rpmPath =
      CommandRunner::resolveProgramPath(QStringLiteral("rpm"));
  {
    QMutexLocker locker(&g_kernelInfoMutex);
    if (!forceRefresh && g_kernelInfoValid && g_kernelInfoRpmPath == rpmPath &&
        g_kernelInfoTimer.isValid() &&
        g_kernelInfoTimer.elapsed() < kKernelInfoCacheTtlMs) {
      return g_kernelInfo;
    }
  }

  const auto platform = queryPlatformInfo(forceRefresh);
  const auto compatProbe = queryKernelCompatibilityProbe(forceRefresh);
  const QString secureBoot = querySecureBootState();

  QStringList loadedModules;
  QStringList outOfTreeModules;
  readProcModulesSummary(loadedModules, outOfTreeModules);

  QString configStatus;
  QVariantMap configSummary;
  readKernelConfigSummary(platform.kernelRelease, configStatus, configSummary);

  QList<InstalledKernelPackage> installedPkgs;
  QHash<QString, QString> develByRelease;
  const bool rpmAvailable = !rpmPath.isEmpty();

  if (rpmAvailable) {
    CommandRunner runner;
    CommandRunner::RunOptions opts;
    opts.timeoutMs = 3000;

    // Query installed devel packages first to map release -> devel package.
    const auto develRes =
        runner.run(QStringLiteral("rpm"),
                   {QStringLiteral("-q"), QStringLiteral("--qf"),
                    QStringLiteral("%{NAME}|%{VERSION}-%{RELEASE}.%{ARCH}\\n"),
                    QStringLiteral("kernel-devel"),
                    QStringLiteral("ro-kernel-stable-devel"),
                    QStringLiteral("ro-kernel-experimental-devel")},
                   opts);
    if (develRes.success() || !develRes.stdout.isEmpty()) {
      for (const QString &line :
           develRes.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.contains(QStringLiteral("is not installed")))
          continue;
        const QStringList parts = line.split(QLatin1Char('|'));
        if (parts.size() >= 2) {
          const QString dPkg = parts.at(0).trimmed();
          QString dRel = parts.at(1).trimmed();
          if (dPkg == QStringLiteral("ro-kernel-stable-devel") &&
              !dRel.contains(QStringLiteral(".ro_stable"),
                             Qt::CaseInsensitive)) {
            const int dot = dRel.lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
              dRel.insert(dot, QStringLiteral(".ro_stable"));
          } else if (dPkg == QStringLiteral("ro-kernel-experimental-devel") &&
                     !dRel.contains(QStringLiteral(".ro_experimental"),
                                    Qt::CaseInsensitive)) {
            const int dot = dRel.lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
              dRel.insert(dot, QStringLiteral(".ro_experimental"));
          }
          develByRelease.insert(dRel, dPkg);
        }
      }
    }

    // Query installed kernel core packages with vendor metadata.
    const auto coreRes = runner.run(
        QStringLiteral("rpm"),
        {QStringLiteral("-q"), QStringLiteral("--qf"),
         QStringLiteral("%{NAME}|%{VERSION}-%{RELEASE}|%{ARCH}|%{VENDOR}\\n"),
         QStringLiteral("kernel-core"), QStringLiteral("ro-kernel-stable-core"),
         QStringLiteral("ro-kernel-experimental-core")},
        opts);
    if (coreRes.success() || !coreRes.stdout.isEmpty()) {
      for (const QString &line :
           coreRes.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.contains(QStringLiteral("is not installed")))
          continue;
        const QStringList parts = line.split(QLatin1Char('|'));
        if (parts.size() >= 4) {
          InstalledKernelPackage pkg;
          pkg.packageName = parts.at(0).trimmed();
          pkg.version = parts.at(1).trimmed();
          pkg.architecture = parts.at(2).trimmed();
          pkg.vendor = parts.at(3).trimmed();
          QString rel =
              QStringLiteral("%1.%2").arg(pkg.version, pkg.architecture);
          if (pkg.packageName == QStringLiteral("ro-kernel-stable-core") &&
              !rel.contains(QStringLiteral(".ro_stable"),
                            Qt::CaseInsensitive)) {
            const int dot = rel.lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
              rel.insert(dot, QStringLiteral(".ro_stable"));
          } else if (pkg.packageName ==
                         QStringLiteral("ro-kernel-experimental-core") &&
                     !rel.contains(QStringLiteral(".ro_experimental"),
                                   Qt::CaseInsensitive)) {
            const int dot = rel.lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
              rel.insert(dot, QStringLiteral(".ro_experimental"));
          }
          pkg.release = rel;
          pkg.develInstalled = develByRelease.contains(rel);
          installedPkgs.append(pkg);
        }
      }
    }
  }

  const QString runningDevelPkg = develByRelease.value(platform.kernelRelease);
  const QString modulesDirOverride =
      qEnvironmentVariable("RO_CONTROL_MODULES_DIR").trimmed();
  const QString modulesRoot = modulesDirOverride.isEmpty()
                                  ? QStringLiteral("/lib/modules")
                                  : modulesDirOverride;

  bool latestDevelPresent = false;
  bool latestDevelVerified = false;
  if (!compatProbe.latestInstalledKernel.isEmpty()) {
    latestDevelVerified = true;
    latestDevelPresent =
        develByRelease.contains(compatProbe.latestInstalledKernel) ||
        QFileInfo::exists(QDir(modulesRoot)
                              .filePath(compatProbe.latestInstalledKernel +
                                        QStringLiteral("/build")));
  }

  // Summarize module signing for active GPU/out-of-tree modules without
  // spawning unnecessary modinfo calls when none are loaded.
  QString signingSummary = QStringLiteral("unverified");
  int signedCnt = 0;
  int unsignedCnt = 0;
  for (const QString &mod : outOfTreeModules) {
    if (mod == QStringLiteral("nvidia") ||
        mod == QStringLiteral("legion_laptop") ||
        mod == QStringLiteral("msi_ec")) {
      const auto sig = queryModuleSigningInfo(mod);
      if (sig.status == QStringLiteral("signed"))
        ++signedCnt;
      else if (sig.status == QStringLiteral("unsigned"))
        ++unsignedCnt;
    }
  }
  if (signedCnt > 0 && unsignedCnt == 0)
    signingSummary = QStringLiteral("signed");
  else if (unsignedCnt > 0 && signedCnt == 0)
    signingSummary = QStringLiteral("unsigned");
  else if (signedCnt > 0 && unsignedCnt > 0)
    signingSummary = QStringLiteral("mixed");

  KernelInfo info = buildKernelInfo(
      platform, installedPkgs, loadedModules, outOfTreeModules,
      compatProbe.kernelDevelPresent || !runningDevelPkg.isEmpty(),
      compatProbe.kernelDevelVerified || rpmAvailable, runningDevelPkg,
      latestDevelPresent, latestDevelVerified, secureBoot, configStatus,
      configSummary, signingSummary, rpmAvailable);

  {
    QMutexLocker locker(&g_kernelInfoMutex);
    g_kernelInfo = info;
    g_kernelInfoRpmPath = rpmPath;
    g_kernelInfoTimer.start();
    g_kernelInfoValid = true;
  }
  return info;
}

HardwareCapabilities queryCapabilities(bool forceRefresh) {
  HardwareCapabilities caps;
  const auto gpus = queryAllGpuIdentities(forceRefresh);
  caps.gpuCount = static_cast<int>(gpus.size());
  for (const auto &gpu : gpus) {
    if (gpu.vendor == QStringLiteral("NVIDIA")) {
      caps.hasNvidiaGpu = true;
    } else if (gpu.vendor == QStringLiteral("AMD")) {
      caps.hasAmdGpu = true;
    } else if (gpu.vendor == QStringLiteral("Intel")) {
      caps.hasIntelGpu = true;
    }
    if (gpu.gpuClass == QStringLiteral("integrated")) {
      ++caps.integratedGpuCount;
    } else if (gpu.gpuClass == QStringLiteral("discrete")) {
      ++caps.discreteGpuCount;
    } else if (gpu.gpuClass == QStringLiteral("virtual")) {
      ++caps.virtualGpuCount;
      caps.hasVirtualGpu = true;
    }
  }
  caps.isHybridGraphics =
      caps.integratedGpuCount > 0 && caps.discreteGpuCount > 0;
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
  {
    QMutexLocker locker(&g_kernelInfoMutex);
    g_kernelInfoValid = false;
  }
  {
    QMutexLocker locker(&g_kernelCompatMutex);
    g_kernelCompatValid = false;
    ++g_kernelCompatRevision;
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
    QMutexLocker locker(&g_vendorIdentityMutex);
    g_vendorIdentityValid = false;
  }
  {
    QMutexLocker locker(&g_platformMutex);
    g_platformValid = false;
  }
  {
    QMutexLocker locker(&g_kernelInfoMutex);
    g_kernelInfoValid = false;
  }
  {
    QMutexLocker locker(&g_kernelCompatMutex);
    g_kernelCompatValid = false;
    ++g_kernelCompatRevision;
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
