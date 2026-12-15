#include "airuntimecenter.h"

#include "drivers/drivercenter.h"
#include "ecosystem/ecosystemcenter.h"
#include "monitor/cpumonitor.h"
#include "monitor/gpumonitor.h"
#include "monitor/rammonitor.h"
#include "system/commandrunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>
#include <QtConcurrent>

#include <algorithm>
#include <unistd.h>

namespace RoControl {

namespace {

qint64 defaultNowUtcMs() { return QDateTime::currentMSecsSinceEpoch(); }

QJsonArray toJsonStringArray(const QStringList &values) {
  QJsonArray array;
  for (const QString &value : values) {
    array.append(value);
  }
  return array;
}

QString normalizePciKey(const QString &raw) {
  QString s = raw.trimmed().toLower();
  if (s.startsWith(QStringLiteral("pci:"))) {
    s = s.mid(4);
  }
  // Normalize 8-char nvidia-smi domain "00000000:01:00.0" -> "0000:01:00.0"
  if (s.size() == 16 && s.startsWith(QStringLiteral("00000000:"))) {
    s = s.mid(4);
  }
  // Normalize short "01:00.0" -> "0000:01:00.0"
  if (s.size() == 7 && s.at(2) == QLatin1Char(':') &&
      s.at(5) == QLatin1Char('.')) {
    s.prepend(QStringLiteral("0000:"));
  }
  return s;
}

bool sharedLibraryExists(const QStringList &filePatterns) {
  static const QStringList kLibDirs = {
      QStringLiteral("/usr/lib64"),
      QStringLiteral("/lib64"),
      QStringLiteral("/usr/lib"),
      QStringLiteral("/usr/lib/x86_64-linux-gnu"),
      QStringLiteral("/usr/lib/aarch64-linux-gnu"),
      QStringLiteral("/usr/local/cuda/lib64"),
      QStringLiteral("/opt/rocm/lib"),
      QStringLiteral("/opt/rocm/lib64"),
      QStringLiteral("/opt/intel/oneapi/compiler/latest/lib"),
  };
  for (const QString &dirPath : kLibDirs) {
    QDir dir(dirPath);
    if (!dir.exists()) {
      continue;
    }
    const QStringList matches =
        dir.entryList(filePatterns, QDir::Files | QDir::System);
    if (!matches.isEmpty()) {
      return true;
    }
  }
  return false;
}

bool checkDeviceReadWrite(const QString &path, bool *existsOut = nullptr) {
  const QByteArray native = QFile::encodeName(path);
  const bool exists = (::access(native.constData(), F_OK) == 0);
  if (existsOut) {
    *existsOut = exists;
  }
  if (!exists) {
    return false;
  }
  return (::access(native.constData(), R_OK | W_OK) == 0);
}

bool anyRenderNodeAccessible(bool *anyPresentOut = nullptr) {
  QDir driDir(QStringLiteral("/dev/dri"));
  if (!driDir.exists()) {
    if (anyPresentOut) {
      *anyPresentOut = false;
    }
    return false;
  }
  const QStringList nodes =
      driDir.entryList({QStringLiteral("renderD*")}, QDir::System);
  if (anyPresentOut) {
    *anyPresentOut = !nodes.isEmpty();
  }
  for (const QString &node : nodes) {
    if (checkDeviceReadWrite(driDir.filePath(node))) {
      return true;
    }
  }
  return false;
}

bool allVendorGpusSuspended(
    const QList<HardwareProbe::GpuHardwareIdentity> &gpus,
    const QString &vendor) {
  int matched = 0;
  int suspended = 0;
  for (const auto &gpu : gpus) {
    if (!vendor.isEmpty() &&
        gpu.vendor.compare(vendor, Qt::CaseInsensitive) != 0) {
      continue;
    }
    ++matched;
    if (gpu.runtimePowerStatus == QStringLiteral("suspended")) {
      ++suspended;
    }
  }
  return matched > 0 && matched == suspended;
}

QString formatRamGiB(qint64 mib) {
  if (mib <= 0) {
    return QStringLiteral("0 GiB");
  }
  return QStringLiteral("%1 GiB").arg(
      QString::number(static_cast<double>(mib) / 1024.0, 'f', 1));
}

NvidiaCudaProbeData
defaultProbeCuda(const QList<HardwareProbe::GpuHardwareIdentity> &gpus,
                 bool deepProbe) {
  NvidiaCudaProbeData data;
  data.libCudaPresent = sharedLibraryExists({QStringLiteral("libcuda.so*")});
  data.libCudaRtPresent =
      sharedLibraryExists({QStringLiteral("libcudart.so*")});

  data.nvidiaCtlAccessible = checkDeviceReadWrite(
      QStringLiteral("/dev/nvidiactl"), &data.nvidiaCtlPresent);
  data.nvidiaUvmAccessible = checkDeviceReadWrite(
      QStringLiteral("/dev/nvidia-uvm"), &data.nvidiaUvmPresent);

  const QString nvccPath =
      CommandRunner::resolveProgramPath(QStringLiteral("nvcc"));
  data.nvccPresent = !nvccPath.isEmpty();
  if (data.nvccPresent) {
    CommandRunner runner;
    CommandRunner::RunOptions opts;
    opts.timeoutMs = 2000;
    const auto res = runner.run(nvccPath, {QStringLiteral("--version")}, opts);
    if (res.success()) {
      const QRegularExpression re(
          QStringLiteral("release\\s+([0-9]+\\.[0-9]+)"));
      const auto match = re.match(res.stdout);
      if (match.hasMatch()) {
        data.nvccVersion = match.captured(1);
      }
    }
  }

  const QString smiPath =
      CommandRunner::resolveProgramPath(QStringLiteral("nvidia-smi"));
  data.nvidiaSmiAvailable = !smiPath.isEmpty();

  bool hasNvidia = false;
  for (const auto &gpu : gpus) {
    if (gpu.vendor.compare(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ==
        0) {
      hasNvidia = true;
      break;
    }
  }

  if (!data.nvidiaSmiAvailable || !hasNvidia) {
    return data;
  }

  if (!deepProbe && allVendorGpusSuspended(gpus, QStringLiteral("NVIDIA"))) {
    data.nvidiaSmiSkippedSuspended = true;
    return data;
  }

  data.nvidiaSmiQueried = true;
  CommandRunner runner;
  CommandRunner::RunOptions opts;
  opts.timeoutMs = 3000;

  // Query driver version, per-GPU compute_cap, PCI bus ID, and VRAM.
  const auto queryRes = runner.run(
      smiPath,
      {QStringLiteral(
           "--query-gpu=pci.bus_id,driver_version,compute_cap,memory.total,"
           "memory.free"),
       QStringLiteral("--format=csv,noheader,nounits")},
      opts);
  if (queryRes.success()) {
    data.nvidiaSmiSucceeded = true;
    const QStringList lines =
        queryRes.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
      const QStringList cols = line.split(QLatin1Char(','));
      if (cols.size() < 5) {
        continue;
      }
      const QString pci = normalizePciKey(cols.at(0));
      const QString drv = cols.at(1).trimmed();
      const QString cap = cols.at(2).trimmed();
      bool okTotal = false;
      bool okFree = false;
      const qint64 totalMiB = cols.at(3).trimmed().toLongLong(&okTotal);
      const qint64 freeMiB = cols.at(4).trimmed().toLongLong(&okFree);
      if (data.driverVersion.isEmpty() && !drv.isEmpty() &&
          drv != QStringLiteral("[N/A]")) {
        data.driverVersion = drv;
      }
      if (!pci.isEmpty()) {
        if (!cap.isEmpty() && cap != QStringLiteral("[N/A]")) {
          data.computeCapByPci.insert(pci, cap);
        }
        if (okTotal && totalMiB > 0) {
          data.vramTotalMiBByPci.insert(pci, totalMiB);
        }
        if (okFree && freeMiB >= 0) {
          data.vramFreeMiBByPci.insert(pci, freeMiB);
        }
      }
    }

    // Read reported CUDA Driver API version from header output (distinct from
    // installed CUDA Toolkit).
    const auto hdrRes = runner.run(smiPath, {}, opts);
    if (hdrRes.success()) {
      const QRegularExpression cudaRe(
          QStringLiteral("CUDA Version:\\s*([0-9]+\\.[0-9]+)"));
      const auto match = cudaRe.match(hdrRes.stdout);
      if (match.hasMatch()) {
        data.reportedCudaDriverApiVersion = match.captured(1);
      }
    }
  } else {
    data.errorMessage = queryRes.stderr.trimmed();
  }

  return data;
}

AmdRocmProbeData
defaultProbeRocm(const QList<HardwareProbe::GpuHardwareIdentity> &gpus,
                 bool deepProbe) {
  AmdRocmProbeData data;
  data.kfdDeviceAccessible =
      checkDeviceReadWrite(QStringLiteral("/dev/kfd"), &data.kfdDevicePresent);
  data.renderNodeAccessible = anyRenderNodeAccessible(&data.renderNodePresent);

  data.libAmdHipPresent =
      sharedLibraryExists({QStringLiteral("libamdhip64.so*")});
  data.libHsaRuntimePresent =
      sharedLibraryExists({QStringLiteral("libhsa-runtime64.so*")});

  const QString rocminfoPath =
      CommandRunner::resolveProgramPath(QStringLiteral("rocminfo"));
  data.rocminfoPresent = !rocminfoPath.isEmpty();
  data.rocmSmiPresent =
      !CommandRunner::resolveProgramPath(QStringLiteral("rocm-smi")).isEmpty();
  data.amdSmiPresent =
      !CommandRunner::resolveProgramPath(QStringLiteral("amd-smi")).isEmpty();

  // Read-only sysfs KFD topology scan (does not wake suspended GPUs).
  QDir kfdNodes(QStringLiteral("/sys/class/kfd/kfd/topology/nodes"));
  if (kfdNodes.exists()) {
    const QStringList nodeDirs =
        kfdNodes.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &nodeDir : nodeDirs) {
      QFile propsFile(
          kfdNodes.filePath(nodeDir + QStringLiteral("/properties")));
      if (!propsFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        continue;
      }
      quint32 gfxTarget = 0;
      quint32 simdCount = 0;
      quint32 domain = 0;
      quint32 locationId = 0;
      bool hasLocation = false;
      QTextStream in(&propsFile);
      while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        const QStringList parts = line.split(
            QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() < 2) {
          continue;
        }
        if (parts.at(0) == QStringLiteral("gfx_target_version")) {
          gfxTarget = parts.at(1).toUInt();
        } else if (parts.at(0) == QStringLiteral("simd_count")) {
          simdCount = parts.at(1).toUInt();
        } else if (parts.at(0) == QStringLiteral("domain")) {
          domain = parts.at(1).toUInt();
        } else if (parts.at(0) == QStringLiteral("location_id")) {
          locationId = parts.at(1).toUInt();
          hasLocation = true;
        }
      }
      if (simdCount > 0 && gfxTarget > 0) {
        const QString gfxArch =
            AiRuntimeCenter::parseAmdGfxTargetVersion(gfxTarget);
        if (!gfxArch.isEmpty()) {
          if (hasLocation) {
            const quint32 bus = (locationId >> 8) & 0xffU;
            const quint32 dev = (locationId >> 3) & 0x1fU;
            const quint32 func = locationId & 0x7U;
            const QString pci = QStringLiteral("%1:%2:%3.%4")
                                    .arg(domain, 4, 16, QLatin1Char('0'))
                                    .arg(bus, 2, 16, QLatin1Char('0'))
                                    .arg(dev, 2, 16, QLatin1Char('0'))
                                    .arg(func, 1, 16, QLatin1Char('0'));
            data.kfdArchByPci.insert(normalizePciKey(pci), gfxArch);
          } else {
            data.kfdArchByPci.insert(QStringLiteral("default"), gfxArch);
          }
        }
      }
    }
  }

  // Read-only AMDGPU sysfs VRAM (per-GPU, never wakes suspended devices).
  for (const auto &gpu : gpus) {
    if (gpu.vendor.compare(QStringLiteral("AMD"), Qt::CaseInsensitive) != 0 ||
        gpu.drmCard.isEmpty() ||
        gpu.runtimePowerStatus == QStringLiteral("suspended")) {
      continue;
    }
    const QString pci = normalizePciKey(gpu.pciSlot);
    if (pci.isEmpty()) {
      continue;
    }
    QFile totalFile(
        QStringLiteral("/sys/class/drm/%1/device/mem_info_vram_total")
            .arg(gpu.drmCard));
    if (totalFile.open(QIODevice::ReadOnly)) {
      bool ok = false;
      const qint64 bytes =
          QString::fromLatin1(totalFile.readAll()).trimmed().toLongLong(&ok);
      if (ok && bytes > 0) {
        data.vramTotalMiBByPci.insert(pci, bytes / (1024 * 1024));
      }
    }
    QFile usedFile(QStringLiteral("/sys/class/drm/%1/device/mem_info_vram_used")
                       .arg(gpu.drmCard));
    if (usedFile.open(QIODevice::ReadOnly)) {
      bool ok = false;
      const qint64 bytes =
          QString::fromLatin1(usedFile.readAll()).trimmed().toLongLong(&ok);
      if (ok && bytes >= 0) {
        data.vramUsedMiBByPci.insert(pci, bytes / (1024 * 1024));
      }
    }
  }

  // Only invoke rocminfo when AMD GPU present, KFD accessible, and GPU is not
  // suspended (or deepProbe explicitly requested).
  bool hasAmd = false;
  for (const auto &gpu : gpus) {
    if (gpu.vendor.compare(QStringLiteral("AMD"), Qt::CaseInsensitive) == 0) {
      hasAmd = true;
      break;
    }
  }

  if (hasAmd && data.rocminfoPresent && data.kfdDeviceAccessible) {
    if (!deepProbe && allVendorGpusSuspended(gpus, QStringLiteral("AMD"))) {
      data.rocminfoSkippedSuspended = true;
    } else if (deepProbe || data.libAmdHipPresent) {
      data.rocminfoQueried = true;
      CommandRunner runner;
      CommandRunner::RunOptions opts;
      opts.timeoutMs = 3000;
      const auto res = runner.run(rocminfoPath, {}, opts);
      if (res.success()) {
        data.rocminfoSucceeded = true;
        const QRegularExpression gfxRe(
            QStringLiteral("\\b(gfx[0-9a-fA-F]{3,4})\\b"));
        auto it = gfxRe.globalMatch(res.stdout);
        QSet<QString> seen;
        while (it.hasNext()) {
          const QString arch = it.next().captured(1).toLower();
          if (!seen.contains(arch)) {
            seen.insert(arch);
            data.rocminfoGpuAgents.append(arch);
          }
        }
      } else {
        data.errorMessage = res.stderr.trimmed();
      }
    }
  }

  return data;
}

IntelAiProbeData
defaultProbeIntel(const QList<HardwareProbe::GpuHardwareIdentity> & /*gpus*/,
                  bool /*deepProbe*/) {
  IntelAiProbeData data;
  data.renderNodeAccessible = anyRenderNodeAccessible(&data.renderNodePresent);
  data.levelZeroLoaderPresent =
      sharedLibraryExists({QStringLiteral("libze_loader.so*")});
  data.levelZeroIntelDriverPresent =
      sharedLibraryExists({QStringLiteral("libze_intel_gpu.so*")});
  data.oneApiSyclPresent = sharedLibraryExists({QStringLiteral("libsycl.so*")});
  data.oneApiRootPresent = QDir(QStringLiteral("/opt/intel/oneapi")).exists();
  data.openClLoaderPresent =
      sharedLibraryExists({QStringLiteral("libOpenCL.so*")});

  QDir oclVendors(QStringLiteral("/etc/OpenCL/vendors"));
  if (oclVendors.exists()) {
    const QStringList intelIcds =
        oclVendors.entryList({QStringLiteral("*intel*.icd")}, QDir::Files);
    data.openClIntelIcdPresent = !intelIcds.isEmpty();
  }
  if (!data.openClIntelIcdPresent) {
    data.openClIntelIcdPresent =
        sharedLibraryExists({QStringLiteral("libigdrcl.so*")});
  }
  data.openVinoLibPresent =
      sharedLibraryExists({QStringLiteral("libopenvino.so*")});
  return data;
}

VulkanComputeProbeData
defaultProbeVulkan(const QList<HardwareProbe::GpuHardwareIdentity> &gpus,
                   bool deepProbe) {
  VulkanComputeProbeData data;
  data.loaderPresent = sharedLibraryExists({QStringLiteral("libvulkan.so*")});

  static const QStringList kIcdDirs = {
      QStringLiteral("/usr/share/vulkan/icd.d"),
      QStringLiteral("/etc/vulkan/icd.d"),
  };
  for (const QString &dirPath : kIcdDirs) {
    QDir dir(dirPath);
    if (!dir.exists()) {
      continue;
    }
    const QStringList files =
        dir.entryList({QStringLiteral("*.json")}, QDir::Files);
    for (const QString &f : files) {
      data.icdManifests.append(dir.filePath(f));
    }
  }

  const QString vkInfoPath =
      CommandRunner::resolveProgramPath(QStringLiteral("vulkaninfo"));
  data.vulkaninfoPresent = !vkInfoPath.isEmpty();

  // Only invoke vulkaninfo when deepProbe is requested (avoids waking
  // suspended GPUs and keeps routine probes lightweight).
  if (data.loaderPresent && data.vulkaninfoPresent) {
    if (!deepProbe && !gpus.isEmpty() &&
        allVendorGpusSuspended(gpus, QString())) {
      data.vulkaninfoSkippedSuspended = true;
    } else if (deepProbe) {
      data.vulkaninfoQueried = true;
      CommandRunner runner;
      CommandRunner::RunOptions opts;
      opts.timeoutMs = 3000;
      const auto res =
          runner.run(vkInfoPath, {QStringLiteral("--summary")}, opts);
      if (res.success()) {
        data.vulkaninfoSucceeded = true;
        const QStringList lines =
            res.stdout.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QString currentName;
        QString currentType;
        auto flushDevice = [&]() {
          if (currentName.isEmpty()) {
            return;
          }
          data.physicalDevices.append(currentName);
          const bool isCpu = currentType.contains(QStringLiteral("CPU"),
                                                  Qt::CaseInsensitive) ||
                             currentName.contains(QStringLiteral("llvmpipe"),
                                                  Qt::CaseInsensitive) ||
                             currentName.contains(QStringLiteral("lavapipe"),
                                                  Qt::CaseInsensitive);
          if (!isCpu) {
            data.hardwareComputeDevices.append(currentName);
          }
          currentName.clear();
          currentType.clear();
        };
        for (const QString &line : lines) {
          const QString trimmed = line.trimmed();
          if (trimmed.startsWith(QStringLiteral("apiVersion")) &&
              data.apiVersion.isEmpty()) {
            const int eq = trimmed.indexOf(QLatin1Char('='));
            if (eq > 0) {
              data.apiVersion = trimmed.mid(eq + 1).trimmed();
            }
          } else if (trimmed.startsWith(QStringLiteral("deviceName"))) {
            flushDevice();
            const int eq = trimmed.indexOf(QLatin1Char('='));
            if (eq > 0) {
              currentName = trimmed.mid(eq + 1).trimmed();
            }
          } else if (trimmed.startsWith(QStringLiteral("deviceType"))) {
            const int eq = trimmed.indexOf(QLatin1Char('='));
            if (eq > 0) {
              currentType = trimmed.mid(eq + 1).trimmed();
            }
          }
        }
        flushDevice();
      } else {
        data.errorMessage = res.stderr.trimmed();
      }
    }
  }

  return data;
}

bool isKnownRocmArchSupported(const QString &gfxArch) {
  // Verified AMDGPU gfx targets with upstream ROCm/HIP compute support.
  // Unlisted targets are reported as compatibility_unknown rather than assumed.
  static const QSet<QString> kVerifiedRocmTargets = {
      QStringLiteral("gfx906"),  QStringLiteral("gfx908"),
      QStringLiteral("gfx90a"),  QStringLiteral("gfx942"),
      QStringLiteral("gfx1030"), QStringLiteral("gfx1100"),
      QStringLiteral("gfx1101"), QStringLiteral("gfx1102"),
      QStringLiteral("gfx1200"), QStringLiteral("gfx1201"),
  };
  return kVerifiedRocmTargets.contains(gfxArch.toLower());
}

} // namespace

// ─── Serialization ──────────────────────────────────────────────────────────

QJsonObject AiCpuCapability::toJson() const {
  return {
      {QStringLiteral("architecture"), architecture},
      {QStringLiteral("modelName"), modelName},
      {QStringLiteral("physicalCores"), physicalCores},
      {QStringLiteral("logicalThreads"), logicalThreads},
      {QStringLiteral("instructionSets"), toJsonStringArray(instructionSets)},
      {QStringLiteral("isaVerified"), isaVerified},
      {QStringLiteral("dataSource"), dataSource},
      {QStringLiteral("measuredAtUtcMs"), measuredAtUtcMs},
      {QStringLiteral("measurementValid"), measurementValid},
  };
}

QVariantMap AiCpuCapability::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject AiMemoryCapability::toJson() const {
  return {
      {QStringLiteral("totalRamMiB"), totalRamMiB},
      {QStringLiteral("availableRamMiB"), availableRamMiB},
      {QStringLiteral("usedRamMiB"), usedRamMiB},
      {QStringLiteral("valid"), valid},
      {QStringLiteral("dataSource"), dataSource},
      {QStringLiteral("measuredAtUtcMs"), measuredAtUtcMs},
  };
}

QVariantMap AiMemoryCapability::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject AiGpuCapability::toJson() const {
  return {
      {QStringLiteral("hardwareId"), hardwareId},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("vendorId"), vendorId},
      {QStringLiteral("deviceId"), deviceId},
      {QStringLiteral("model"), model},
      {QStringLiteral("gpuClass"), gpuClass},
      {QStringLiteral("architecture"), architecture},
      {QStringLiteral("architectureVerified"), architectureVerified},
      {QStringLiteral("computeCapability"), computeCapability},
      {QStringLiteral("memoryKind"), memoryKind},
      {QStringLiteral("dedicatedVramTotalMiB"), dedicatedVramTotalMiB},
      {QStringLiteral("dedicatedVramAvailableMiB"), dedicatedVramAvailableMiB},
      {QStringLiteral("dedicatedVramAvailableKnown"),
       dedicatedVramAvailableKnown},
      {QStringLiteral("dedicatedVramKnown"), dedicatedVramKnown},
      {QStringLiteral("sharedMemoryLimitMiB"), sharedMemoryLimitMiB},
      {QStringLiteral("driver"), driver},
      {QStringLiteral("driverVersion"), driverVersion},
      {QStringLiteral("kernelModule"), kernelModule},
      {QStringLiteral("kernelModuleLoaded"), kernelModuleLoaded},
      {QStringLiteral("runtimePowerStatus"), runtimePowerStatus},
      {QStringLiteral("computeCapabilities"),
       toJsonStringArray(computeCapabilities)},
      {QStringLiteral("runtimeCompatibilityEvidence"),
       toJsonStringArray(runtimeCompatibilityEvidence)},
      {QStringLiteral("uncertainties"), toJsonStringArray(uncertainties)},
      {QStringLiteral("measuredAtUtcMs"), measuredAtUtcMs},
      {QStringLiteral("measurementValid"), measurementValid},
  };
}

QVariantMap AiGpuCapability::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject AiRuntimeStatus::toJson() const {
  return {
      {QStringLiteral("id"), id},
      {QStringLiteral("name"), name},
      {QStringLiteral("vendor"), vendor},
      {QStringLiteral("category"), category},
      {QStringLiteral("status"), status},
      {QStringLiteral("installationState"), installationState},
      {QStringLiteral("hardwareEligibility"), hardwareEligibility},
      {QStringLiteral("userAccessState"), userAccessState},
      {QStringLiteral("runtimeAvailability"), runtimeAvailability},
      {QStringLiteral("inferenceVerification"), inferenceVerification},
      {QStringLiteral("sentinelCompatibility"), sentinelCompatibility},
      {QStringLiteral("sentinelCompatibilityReason"),
       sentinelCompatibilityReason},
      {QStringLiteral("sentinelEngines"), toJsonStringArray(sentinelEngines)},
      {QStringLiteral("version"), version},
      {QStringLiteral("driverApiVersion"), driverApiVersion},
      {QStringLiteral("toolkitVersion"), toolkitVersion},
      {QStringLiteral("driverApiAvailable"), driverApiAvailable},
      {QStringLiteral("runtimeLibraryAvailable"), runtimeLibraryAvailable},
      {QStringLiteral("toolkitInstalled"), toolkitInstalled},
      {QStringLiteral("matchingGpuIds"), toJsonStringArray(matchingGpuIds)},
      {QStringLiteral("detectedComponents"),
       toJsonStringArray(detectedComponents)},
      {QStringLiteral("missingComponents"),
       toJsonStringArray(missingComponents)},
      {QStringLiteral("reasons"), toJsonStringArray(reasons)},
      {QStringLiteral("evidence"), toJsonStringArray(evidence)},
      {QStringLiteral("uncertainties"), toJsonStringArray(uncertainties)},
      {QStringLiteral("verificationSource"), verificationSource},
      {QStringLiteral("verifiedAtUtcMs"), verifiedAtUtcMs},
  };
}

QVariantMap AiRuntimeStatus::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject AiPackageRecommendation::toJson() const {
  QJsonObject obj = package.toJson();
  obj.insert(QStringLiteral("runtimeId"), runtimeId);
  obj.insert(QStringLiteral("runtimeCategory"), runtimeCategory);
  obj.insert(QStringLiteral("gpuLabel"), gpuLabel);
  obj.insert(QStringLiteral("missingDependencies"),
             toJsonStringArray(missingDependencies));
  return obj;
}

QVariantMap AiPackageRecommendation::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SentinelIntegrationStatus::toJson() const {
  // Intentionally omit ipcSocketPath from public JSON to avoid leaking local
  // user filesystem paths (ROC-AI-002 security & CLI rule).
  return {
      {QStringLiteral("contractVersion"), contractVersion},
      {QStringLiteral("installed"), installed},
      {QStringLiteral("daemonRunning"), daemonRunning},
      {QStringLiteral("ipcSocketPresent"), ipcSocketPresent},
      {QStringLiteral("ipcProtocolVersion"), ipcProtocolVersion},
      {QStringLiteral("dbusServicePresent"), dbusServicePresent},
      {QStringLiteral("version"), version},
      {QStringLiteral("connectionState"), connectionState},
      {QStringLiteral("supportedLocalEngines"),
       toJsonStringArray(supportedLocalEngines)},
      {QStringLiteral("detectedLocalEngines"),
       toJsonStringArray(detectedLocalEngines)},
      {QStringLiteral("missingCapabilities"),
       toJsonStringArray(missingCapabilities)},
      {QStringLiteral("notes"), notes},
  };
}

QVariantMap SentinelIntegrationStatus::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject AiRuntimeSnapshot::toJson() const {
  QJsonArray gpuArray;
  for (const auto &gpu : gpus) {
    gpuArray.append(gpu.toJson());
  }
  QJsonArray runtimeArray;
  for (const auto &rt : runtimes) {
    runtimeArray.append(rt.toJson());
  }
  QJsonArray recArray;
  for (const auto &rec : recommendations) {
    recArray.append(rec.toJson());
  }
  QJsonArray compatArray;
  for (const auto &compat : modelCompatibilities) {
    compatArray.append(compat.toJson());
  }
  return {
      {QStringLiteral("schemaVersion"), schemaVersion},
      {QStringLiteral("contractId"), contractId},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
      {QStringLiteral("measurementValid"), measurementValid},
      {QStringLiteral("deepProbePerformed"), deepProbePerformed},
      {QStringLiteral("executionEnvironment"), executionEnvironment},
      {QStringLiteral("physicalValidation"), QStringLiteral("unverified")},
      {QStringLiteral("platformDistro"), platformDistro},
      {QStringLiteral("platformVersion"), platformVersion},
      {QStringLiteral("architecture"), architecture},
      {QStringLiteral("cpu"), cpu.toJson()},
      {QStringLiteral("memory"), memory.toJson()},
      {QStringLiteral("gpus"), gpuArray},
      {QStringLiteral("multiGpu"), multiGpu},
      {QStringLiteral("hybridGraphics"), hybridGraphics},
      {QStringLiteral("vramPooled"), vramPooled},
      {QStringLiteral("runtimes"), runtimeArray},
      {QStringLiteral("recommendations"), recArray},
      {QStringLiteral("roStoreBoundary"), roStoreBoundary.toJson()},
      {QStringLiteral("sentinel"), sentinel.toJson()},
      {QStringLiteral("sentinelConnection"), sentinelConnection.toJson()},
      {QStringLiteral("modelCompatibilities"), compatArray},
      {QStringLiteral("overallSummary"), overallSummary},
      {QStringLiteral("uncertainties"), toJsonStringArray(uncertainties)},
  };
}

QVariantMap AiRuntimeSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject AiRuntimeSnapshot::toSentinelContractJson() const {
  QJsonArray gpuArray;
  for (const auto &gpu : gpus) {
    gpuArray.append(QJsonObject{
        {QStringLiteral("hardwareId"), gpu.hardwareId},
        {QStringLiteral("vendor"), gpu.vendor},
        {QStringLiteral("model"), gpu.model},
        {QStringLiteral("gpuClass"), gpu.gpuClass},
        {QStringLiteral("architecture"), gpu.architecture},
        {QStringLiteral("architectureVerified"), gpu.architectureVerified},
        {QStringLiteral("computeCapability"), gpu.computeCapability},
        {QStringLiteral("memoryKind"), gpu.memoryKind},
        {QStringLiteral("dedicatedVramTotalMiB"), gpu.dedicatedVramTotalMiB},
        {QStringLiteral("dedicatedVramAvailableMiB"),
         gpu.dedicatedVramAvailableMiB},
        {QStringLiteral("dedicatedVramAvailableKnown"),
         gpu.dedicatedVramAvailableKnown},
        {QStringLiteral("dedicatedVramKnown"), gpu.dedicatedVramKnown},
        {QStringLiteral("sharedMemoryLimitMiB"), gpu.sharedMemoryLimitMiB},
        {QStringLiteral("measurementValid"), gpu.measurementValid},
        {QStringLiteral("measuredAtUtcMs"), gpu.measuredAtUtcMs},
        {QStringLiteral("driver"), gpu.driver},
        {QStringLiteral("driverVersion"), gpu.driverVersion},
        {QStringLiteral("kernelModuleLoaded"), gpu.kernelModuleLoaded},
        {QStringLiteral("runtimePowerStatus"), gpu.runtimePowerStatus},
    });
  }

  QJsonArray runtimeArray;
  QStringList allMissing;
  for (const auto &rt : runtimes) {
    runtimeArray.append(QJsonObject{
        {QStringLiteral("id"), rt.id},
        {QStringLiteral("status"), rt.status},
        {QStringLiteral("installationState"), rt.installationState},
        {QStringLiteral("hardwareEligibility"), rt.hardwareEligibility},
        {QStringLiteral("userAccessState"), rt.userAccessState},
        {QStringLiteral("runtimeAvailability"), rt.runtimeAvailability},
        {QStringLiteral("inferenceVerification"), rt.inferenceVerification},
        {QStringLiteral("sentinelCompatibility"), rt.sentinelCompatibility},
        {QStringLiteral("sentinelEngines"),
         toJsonStringArray(rt.sentinelEngines)},
        {QStringLiteral("missingComponents"),
         toJsonStringArray(rt.missingComponents)},
        {QStringLiteral("matchingGpuIds"),
         toJsonStringArray(rt.matchingGpuIds)},
        {QStringLiteral("verifiedAtUtcMs"), rt.verifiedAtUtcMs},
    });
    for (const QString &missing : rt.missingComponents) {
      if (!allMissing.contains(missing)) {
        allMissing.append(missing);
      }
    }
  }

  return {
      {QStringLiteral("contractId"), contractId},
      {QStringLiteral("contractVersion"), sentinel.contractVersion},
      {QStringLiteral("readOnly"), true},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
      {QStringLiteral("measurementValid"), measurementValid},
      {QStringLiteral("vramPooled"), false},
      {QStringLiteral("executionEnvironment"), executionEnvironment},
      {QStringLiteral("physicalValidation"), QStringLiteral("unverified")},
      {QStringLiteral("cpu"),
       QJsonObject{
           {QStringLiteral("architecture"), cpu.architecture},
           {QStringLiteral("physicalCores"), cpu.physicalCores},
           {QStringLiteral("logicalThreads"), cpu.logicalThreads},
           {QStringLiteral("instructionSets"),
            toJsonStringArray(cpu.instructionSets)},
           {QStringLiteral("isaVerified"), cpu.isaVerified},
           {QStringLiteral("dataSource"), cpu.dataSource},
           {QStringLiteral("measurementValid"), cpu.measurementValid},
           {QStringLiteral("measuredAtUtcMs"), cpu.measuredAtUtcMs},
       }},
      {QStringLiteral("memory"), memory.toJson()},
      {QStringLiteral("gpus"), gpuArray},
      {QStringLiteral("runtimes"), runtimeArray},
      {QStringLiteral("missingDependencies"), toJsonStringArray(allMissing)},
      {QStringLiteral("sentinelConnection"),
       QJsonObject{
           {QStringLiteral("installed"), sentinel.installed},
           {QStringLiteral("daemonRunning"), sentinel.daemonRunning},
           {QStringLiteral("ipcSocketPresent"), sentinel.ipcSocketPresent},
           {QStringLiteral("ipcProtocolVersion"), sentinel.ipcProtocolVersion},
           {QStringLiteral("dbusServicePresent"), sentinel.dbusServicePresent},
           {QStringLiteral("connectionState"), sentinel.connectionState},
           {QStringLiteral("detectedLocalEngines"),
            toJsonStringArray(sentinel.detectedLocalEngines)},
       }},
  };
}

// ─── Static Linux Probe Helpers ─────────────────────────────────────────────

QStringList
AiRuntimeCenter::parseCpuInstructionSets(const QString &cpuinfoText,
                                         const QString &architecture) {
  QSet<QString> tokens;
  const QStringList lines =
      cpuinfoText.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (const QString &line : lines) {
    const QString trimmed = line.trimmed();
    if (trimmed.startsWith(QStringLiteral("flags")) ||
        trimmed.startsWith(QStringLiteral("Features"))) {
      const int colon = trimmed.indexOf(QLatin1Char(':'));
      if (colon < 0) {
        continue;
      }
      const QStringList parts = trimmed.mid(colon + 1).split(
          QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
      for (const QString &p : parts) {
        tokens.insert(p.toLower());
      }
      break;
    }
  }

  QStringList result;
  const bool isArm =
      architecture.contains(QStringLiteral("aarch64"), Qt::CaseInsensitive) ||
      architecture.contains(QStringLiteral("arm64"), Qt::CaseInsensitive);
  if (isArm) {
    if (tokens.contains(QStringLiteral("asimd")) ||
        tokens.contains(QStringLiteral("neon"))) {
      result.append(QStringLiteral("neon"));
    }
    if (tokens.contains(QStringLiteral("fphp")) ||
        tokens.contains(QStringLiteral("asimdhp"))) {
      result.append(QStringLiteral("fp16"));
    }
    if (tokens.contains(QStringLiteral("asimddp"))) {
      result.append(QStringLiteral("dotprod"));
    }
    if (tokens.contains(QStringLiteral("i8mm"))) {
      result.append(QStringLiteral("i8mm"));
    }
    if (tokens.contains(QStringLiteral("bf16"))) {
      result.append(QStringLiteral("bf16"));
    }
    if (tokens.contains(QStringLiteral("sve"))) {
      result.append(QStringLiteral("sve"));
    }
    if (tokens.contains(QStringLiteral("sve2"))) {
      result.append(QStringLiteral("sve2"));
    }
  } else {
    static const QStringList kX86AiFlags = {
        QStringLiteral("sse4_2"),      QStringLiteral("avx"),
        QStringLiteral("avx2"),        QStringLiteral("fma"),
        QStringLiteral("f16c"),        QStringLiteral("avx512f"),
        QStringLiteral("avx512_vnni"), QStringLiteral("avx512_bf16"),
        QStringLiteral("amx_tile"),    QStringLiteral("amx_bf16"),
        QStringLiteral("amx_int8"),
    };
    for (const QString &flag : kX86AiFlags) {
      if (tokens.contains(flag)) {
        result.append(flag);
      }
    }
  }
  return result;
}

QString AiRuntimeCenter::parseAmdGfxTargetVersion(quint32 gfxTargetVersion) {
  if (gfxTargetVersion == 0) {
    return {};
  }
  const quint32 major = gfxTargetVersion / 10000U;
  const quint32 minor = (gfxTargetVersion / 100U) % 100U;
  const quint32 stepping = gfxTargetVersion % 100U;
  return QStringLiteral("gfx%1%2%3")
      .arg(major)
      .arg(minor, 1, 16)
      .arg(stepping, 1, 16);
}

AiCpuCapability AiRuntimeCenter::probeLocalCpu() {
  AiCpuCapability cap;
  cap.measuredAtUtcMs = defaultNowUtcMs();
  cap.architecture = QSysInfo::currentCpuArchitecture();
  if (cap.architecture == QStringLiteral("arm64")) {
    cap.architecture = QStringLiteral("aarch64");
  }
  cap.logicalThreads = std::max(0, QThread::idealThreadCount());

  QFile cpuinfo(QStringLiteral("/proc/cpuinfo"));
  if (cpuinfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
    const QString text = QString::fromUtf8(cpuinfo.readAll());
    cap.dataSource = QStringLiteral("/proc/cpuinfo");
    cap.instructionSets = parseCpuInstructionSets(text, cap.architecture);
    cap.isaVerified = !cap.instructionSets.isEmpty();

    QSet<QString> corePairs;
    QString currentPhysicalId;
    QString currentCoreId;
    int processorCount = 0;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
      const int colon = line.indexOf(QLatin1Char(':'));
      if (colon < 0) {
        if (!currentPhysicalId.isEmpty() && !currentCoreId.isEmpty()) {
          corePairs.insert(currentPhysicalId + QLatin1Char(':') +
                           currentCoreId);
        }
        currentPhysicalId.clear();
        currentCoreId.clear();
        continue;
      }
      const QString key = line.left(colon).trimmed().toLower();
      const QString val = line.mid(colon + 1).trimmed();
      if (key == QStringLiteral("processor")) {
        ++processorCount;
      } else if ((key == QStringLiteral("model name") ||
                  key == QStringLiteral("model")) &&
                 cap.modelName.isEmpty()) {
        cap.modelName = val;
      } else if (key == QStringLiteral("physical id")) {
        currentPhysicalId = val;
      } else if (key == QStringLiteral("core id")) {
        currentCoreId = val;
      }
    }
    if (!currentPhysicalId.isEmpty() && !currentCoreId.isEmpty()) {
      corePairs.insert(currentPhysicalId + QLatin1Char(':') + currentCoreId);
    }
    if (processorCount > 0 && cap.logicalThreads <= 0) {
      cap.logicalThreads = processorCount;
    }
    cap.physicalCores = static_cast<int>(corePairs.size());
    cap.measurementValid = (cap.logicalThreads > 0);
  } else {
    cap.dataSource = QStringLiteral("qsysinfo_fallback");
    cap.measurementValid = (cap.logicalThreads > 0);
  }

  return cap;
}

AiMemoryCapability AiRuntimeCenter::probeLocalMemory(const RamMonitor *ram) {
  AiMemoryCapability mem;
  mem.measuredAtUtcMs = defaultNowUtcMs();

  if (ram && ram->available() && ram->totalMiB() > 0) {
    mem.totalRamMiB = ram->totalMiB();
    mem.usedRamMiB = ram->usedMiB();
    mem.availableRamMiB = std::max<qint64>(0, mem.totalRamMiB - mem.usedRamMiB);
    mem.valid = true;
    mem.dataSource = QStringLiteral("ram_monitor");
    return mem;
  }

  QFile meminfo(QStringLiteral("/proc/meminfo"));
  if (meminfo.open(QIODevice::ReadOnly | QIODevice::Text)) {
    qint64 totalKiB = 0;
    qint64 availKiB = -1;
    const QStringList lines =
        QString::fromUtf8(meminfo.readAll()).split(QLatin1Char('\n'));
    for (const QString &line : lines) {
      if (line.startsWith(QStringLiteral("MemTotal:"))) {
        const QStringList parts = line.split(
            QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
          totalKiB = parts.at(1).toLongLong();
        }
      } else if (line.startsWith(QStringLiteral("MemAvailable:"))) {
        const QStringList parts = line.split(
            QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() >= 2) {
          bool ok = false;
          const auto value = parts.at(1).toLongLong(&ok);
          if (ok)
            availKiB = value;
        }
      }
    }
    if (totalKiB > 0 && availKiB >= 0 && availKiB <= totalKiB) {
      mem.totalRamMiB = totalKiB / 1024;
      mem.availableRamMiB = availKiB / 1024;
      mem.usedRamMiB =
          std::max<qint64>(0, mem.totalRamMiB - mem.availableRamMiB);
      mem.valid = true;
      mem.dataSource = QStringLiteral("/proc/meminfo");
    }
  }
  return mem;
}

SentinelIntegrationStatus AiRuntimeCenter::detectLocalSentinelIntegration() {
  SentinelIntegrationStatus status;
  status.contractVersion = QStringLiteral("1.0");
  status.ipcProtocolVersion = QStringLiteral("1.1");
  status.dbusServicePresent = false;
  status.supportedLocalEngines = {
      QStringLiteral("ollama"),
      QStringLiteral("llama-cpp-server"),
      QStringLiteral("lm-studio"),
  };
  status.ipcSocketPath =
      QDir::homePath() + QStringLiteral("/.sentinel/run/daemon.sock");

  const auto localDetection = EcosystemCenter::detectLocalSentinel();
  status.installed = localDetection.installed;
  status.daemonRunning = localDetection.running;
  status.version = localDetection.version;
  status.ipcSocketPresent = QFileInfo::exists(status.ipcSocketPath);

  if (!CommandRunner::resolveProgramPath(QStringLiteral("ollama")).isEmpty()) {
    status.detectedLocalEngines.append(QStringLiteral("ollama"));
  }
  if (!CommandRunner::resolveProgramPath(QStringLiteral("llama-server"))
           .isEmpty()) {
    status.detectedLocalEngines.append(QStringLiteral("llama-cpp-server"));
  }

  if (!status.installed) {
    status.connectionState = QStringLiteral("not_installed");
    status.missingCapabilities.append(
        QStringLiteral("sentinel_desktop_package"));
    status.notes = QStringLiteral(
        "Sentinel is not installed locally. ROC-AI-002 will connect to "
        "Sentinel via its local Unix socket IPC (protocol v1.1) and does not "
        "protocol v1.1) when available.");
  } else if (status.ipcSocketPresent || status.daemonRunning) {
    status.connectionState = QStringLiteral("contract_pending_roc_ai_002");
    status.notes = QStringLiteral(
        "Sentinel installation detected. Read-only AI hardware capability "
        "contract (v1.0) is ready; live Sentinel IPC bridge is deferred to "
        "ROC-AI-002.");
  } else {
    status.connectionState = QStringLiteral("installed_not_running");
    status.notes = QStringLiteral(
        "Sentinel is installed, but sentinel-daemon socket is not active. "
        "Live IPC integration is deferred to ROC-AI-002.");
  }

  return status;
}

// ─── AiRuntimeCenter Lifecycle ──────────────────────────────────────────────

AiRuntimeCenter::AiRuntimeCenter(QObject *parent, RoStoreClient store)
    : QObject(parent), m_store(std::move(store)) {}

void AiRuntimeCenter::attachMonitors(CpuMonitor *cpuMonitor,
                                     GpuMonitor *gpuMonitor,
                                     RamMonitor *ramMonitor,
                                     DriverCenter *driverCenter,
                                     EcosystemCenter *ecosystemCenter) {
  m_cpuMonitor = cpuMonitor;
  m_gpuMonitor = gpuMonitor;
  m_ramMonitor = ramMonitor;
  m_driverCenter = driverCenter;
  m_ecosystemCenter = ecosystemCenter;
}

void AiRuntimeCenter::setProbeHooks(const AiRuntimeProbeHooks &hooks) {
  m_hooks = hooks;
  m_snapshot = {};
}

void AiRuntimeCenter::setSentinelClientHooks(const SentinelClientHooks &hooks) {
  m_sentinelClientHooks = hooks;
  m_sentinelClient.setHooks(hooks);
  m_snapshot = {};
}

void AiRuntimeCenter::setCacheTtlMs(qint64 ttlMs) {
  m_cacheTtlMs = std::max<qint64>(0, ttlMs);
}

QVariantMap AiRuntimeCenter::cpuCapability() const {
  return m_snapshot.cpu.toVariantMap();
}

QVariantMap AiRuntimeCenter::memoryCapability() const {
  return m_snapshot.memory.toVariantMap();
}

QVariantList AiRuntimeCenter::gpus() const {
  QVariantList list;
  for (const auto &gpu : m_snapshot.gpus) {
    list.append(gpu.toVariantMap());
  }
  return list;
}

QVariantList AiRuntimeCenter::runtimes() const {
  QVariantList list;
  for (const auto &rt : m_snapshot.runtimes) {
    list.append(rt.toVariantMap());
  }
  return list;
}

QVariantList AiRuntimeCenter::recommendations() const {
  QVariantList list;
  for (const auto &rec : m_snapshot.recommendations) {
    list.append(rec.toVariantMap());
  }
  return list;
}

QVariantMap AiRuntimeCenter::roStoreBoundary() const {
  return m_snapshot.roStoreBoundary.toVariantMap();
}

QVariantMap AiRuntimeCenter::sentinel() const {
  return m_snapshot.sentinel.toVariantMap();
}

QVariantMap AiRuntimeCenter::sentinelConnection() const {
  return m_snapshot.sentinelConnection.toVariantMap();
}

QVariantList AiRuntimeCenter::localModels() const {
  QVariantList list;
  for (const auto &m : m_snapshot.sentinelConnection.models) {
    list.append(m.toVariantMap());
  }
  return list;
}

QVariantList AiRuntimeCenter::modelCompatibilities() const {
  QVariantList list;
  for (const auto &c : m_snapshot.modelCompatibilities) {
    list.append(c.toVariantMap());
  }
  return list;
}

QVariantMap AiRuntimeCenter::activeRuntimeStatus() const {
  return {
      {QStringLiteral("daemonRunning"),
       m_snapshot.sentinelConnection.daemonRunning},
      {QStringLiteral("reachable"), m_snapshot.sentinelConnection.reachable},
      {QStringLiteral("connectionState"),
       m_snapshot.sentinelConnection.connectionState},
      {QStringLiteral("daemonVersion"),
       m_snapshot.sentinelConnection.daemonVersion},
      {QStringLiteral("statusKnown"),
       m_snapshot.sentinelConnection.boundary.supportsDaemonStatus},
      {QStringLiteral("selectionKnown"),
       m_snapshot.sentinelConnection.boundary.supportsModelCurrent},
      {QStringLiteral("activeProviderId"),
       m_snapshot.sentinelConnection.activeProviderId},
      {QStringLiteral("activeModelId"),
       m_snapshot.sentinelConnection.activeModelId},
      {QStringLiteral("activeRuns"), m_snapshot.sentinelConnection.activeRuns},
      {QStringLiteral("sessions"), m_snapshot.sentinelConnection.sessions},
      {QStringLiteral("uptimeMs"), m_snapshot.sentinelConnection.uptimeMs},
      {QStringLiteral("operationStatus"),
       m_snapshot.sentinelConnection.operationStatus.toVariantMap()},
  };
}

QVariantMap AiRuntimeCenter::sentinelPermissions() const {
  return m_snapshot.sentinelConnection.permissions.toVariantMap();
}

QVariantMap AiRuntimeCenter::sentinelBoundary() const {
  return m_snapshot.sentinelConnection.boundary.toVariantMap();
}

QString AiRuntimeCenter::overallSummary() const {
  return m_snapshot.overallSummary;
}

QString AiRuntimeCenter::lastVerifiedDisplay() const {
  if (m_snapshot.capturedAtUtcMs <= 0)
    return {};
  return QLocale().toString(
      QDateTime::fromMSecsSinceEpoch(m_snapshot.capturedAtUtcMs).toLocalTime(),
      QLocale::ShortFormat);
}

// ─── Core Evaluation Engine ─────────────────────────────────────────────────

AiRuntimeSnapshot AiRuntimeCenter::evaluateSnapshot(bool forceRefresh,
                                                    bool deepProbe) const {
  const qint64 now = m_hooks.nowUtcMs ? m_hooks.nowUtcMs() : defaultNowUtcMs();
  if (!forceRefresh && m_snapshot.capturedAtUtcMs > 0 &&
      (!deepProbe || m_snapshot.deepProbePerformed) &&
      (now - m_snapshot.capturedAtUtcMs) < m_cacheTtlMs) {
    return m_snapshot;
  }

  AiRuntimeSnapshot fresh = evaluateUncached(forceRefresh, deepProbe);
  m_snapshot = fresh;
  return fresh;
}

AiRuntimeSnapshot AiRuntimeCenter::evaluateUncached(bool forceRefresh,
                                                    bool deepProbe) const {
  AiRuntimeSnapshot snap;
  const qint64 now = m_hooks.nowUtcMs ? m_hooks.nowUtcMs() : defaultNowUtcMs();
  snap.capturedAtUtcMs = now;
  snap.deepProbePerformed = deepProbe;

  const auto platform = m_hooks.queryPlatform
                            ? m_hooks.queryPlatform(forceRefresh)
                            : HardwareProbe::queryPlatformInfo(forceRefresh);
  snap.executionEnvironment = platform.executionEnvironment;
  snap.platformDistro = platform.distroId;
  snap.platformVersion = platform.distroVersion;
  snap.architecture = platform.architecture;

  snap.cpu = m_hooks.queryCpu ? m_hooks.queryCpu() : probeLocalCpu();
  if (snap.cpu.measuredAtUtcMs <= 0) {
    snap.cpu.measuredAtUtcMs = now;
  }
  if (snap.architecture.isEmpty() ||
      snap.architecture == QStringLiteral("unknown")) {
    snap.architecture = snap.cpu.architecture;
  }

  snap.memory = m_hooks.queryMemory ? m_hooks.queryMemory()
                                    : probeLocalMemory(m_ramMonitor);
  if (snap.memory.measuredAtUtcMs <= 0) {
    snap.memory.measuredAtUtcMs = now;
  }

  const auto gpuIdentities =
      m_hooks.queryGpus ? m_hooks.queryGpus(forceRefresh)
                        : HardwareProbe::queryAllGpuIdentities(forceRefresh);

  const auto cudaProbe = m_hooks.probeCuda
                             ? m_hooks.probeCuda(gpuIdentities, deepProbe)
                             : defaultProbeCuda(gpuIdentities, deepProbe);
  const auto rocmProbe = m_hooks.probeRocm
                             ? m_hooks.probeRocm(gpuIdentities, deepProbe)
                             : defaultProbeRocm(gpuIdentities, deepProbe);
  const auto intelProbe = m_hooks.probeIntel
                              ? m_hooks.probeIntel(gpuIdentities, deepProbe)
                              : defaultProbeIntel(gpuIdentities, deepProbe);
  const auto vulkanProbe = m_hooks.probeVulkan
                               ? m_hooks.probeVulkan(gpuIdentities, deepProbe)
                               : defaultProbeVulkan(gpuIdentities, deepProbe);

  snap.roStoreBoundary = m_store.boundary();
  snap.sentinel = m_hooks.detectSentinel ? m_hooks.detectSentinel()
                                         : detectLocalSentinelIntegration();
  snap.sentinelConnection = m_hooks.probeSentinelConnection
                                ? m_hooks.probeSentinelConnection()
                                : m_sentinelClient.probeSnapshot();

  // Keep legacy sentinel summary aligned with live IPC connection state when
  // IPC probe ran (while preserving local engine detection).
  if (snap.sentinelConnection.reachable) {
    snap.sentinel.installed = true;
    snap.sentinel.daemonRunning = snap.sentinelConnection.daemonRunning;
    snap.sentinel.ipcSocketPresent = true;
    snap.sentinel.ipcProtocolVersion = snap.sentinelConnection.protocolVersion;
    snap.sentinel.version = snap.sentinelConnection.daemonVersion;
    snap.sentinel.connectionState = snap.sentinelConnection.connectionState;
  } else if (!snap.sentinelConnection.connectionState.isEmpty() &&
             snap.sentinelConnection.connectionState !=
                 QStringLiteral("not_installed")) {
    snap.sentinel.installed = snap.sentinelConnection.installed;
    snap.sentinel.connectionState = snap.sentinelConnection.connectionState;
  }

  // ── Build Per-GPU Capability Records (no VRAM pooling, strict dedicated vs
  // shared distinction) ─────────────────────────────────────────────────────
  int integratedCount = 0;
  int discreteCount = 0;
  QStringList nvidiaGpuIds;
  QStringList amdGpuIds;
  QStringList intelGpuIds;
  QStringList allPhysicalGpuIds;

  bool nvidiaKernelReady = false;
  bool nvidiaNouveauActive = false;
  bool amdKernelAmdgpu = false;
  bool amdKernelRadeon = false;
  bool intelKernelReady = false;
  QStringList verifiedRocmArchs;
  QStringList unverifiedRocmArchs;

  for (const auto &id : gpuIdentities) {
    AiGpuCapability gpu;
    gpu.hardwareId = id.hardwareId;
    gpu.vendor = id.vendor;
    gpu.vendorId = id.vendorId;
    gpu.deviceId = id.deviceId;
    gpu.model = id.model.isEmpty() ? id.rawName : id.model;
    gpu.gpuClass =
        id.gpuClass.isEmpty() ? QStringLiteral("unknown") : id.gpuClass;
    gpu.driver = id.driver;
    gpu.kernelModule = id.kernelModule;
    gpu.kernelModuleLoaded = !id.kernelModule.isEmpty();
    gpu.runtimePowerStatus = id.runtimePowerStatus.isEmpty()
                                 ? QStringLiteral("unknown")
                                 : id.runtimePowerStatus;
    gpu.measuredAtUtcMs = now;
    gpu.measurementValid = !gpu.hardwareId.isEmpty();

    if (gpu.gpuClass == QStringLiteral("integrated") || id.integrated) {
      ++integratedCount;
      gpu.memoryKind = QStringLiteral("shared");
      if (snap.memory.valid && snap.memory.totalRamMiB > 0) {
        // Integrated GPUs share system RAM; never report as dedicated VRAM!
        gpu.sharedMemoryLimitMiB = snap.memory.totalRamMiB / 2;
      }
    } else if (gpu.gpuClass == QStringLiteral("discrete")) {
      ++discreteCount;
      gpu.memoryKind = QStringLiteral("dedicated");
    } else {
      gpu.memoryKind = QStringLiteral("unknown");
    }

    if (gpu.gpuClass != QStringLiteral("virtual")) {
      allPhysicalGpuIds.append(gpu.hardwareId);
    }

    const QString pciKey = normalizePciKey(id.pciSlot);

    if (gpu.vendor.compare(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) ==
        0) {
      nvidiaGpuIds.append(gpu.hardwareId);
      if (gpu.kernelModule == QStringLiteral("nvidia") ||
          gpu.driver == QStringLiteral("nvidia")) {
        nvidiaKernelReady = true;
      } else if (gpu.kernelModule == QStringLiteral("nouveau") ||
                 gpu.driver == QStringLiteral("nouveau")) {
        nvidiaNouveauActive = true;
      }
      if (!cudaProbe.driverVersion.isEmpty()) {
        gpu.driverVersion = cudaProbe.driverVersion;
      }
      if (!pciKey.isEmpty() && cudaProbe.computeCapByPci.contains(pciKey)) {
        gpu.computeCapability = cudaProbe.computeCapByPci.value(pciKey);
        gpu.architecture = QStringLiteral("sm_%1").arg(
            QString(gpu.computeCapability).remove(QLatin1Char('.')));
        gpu.architectureVerified = true;
        gpu.computeCapabilities.append(QStringLiteral("cuda_compute_") +
                                       gpu.computeCapability);
        gpu.runtimeCompatibilityEvidence.append(
            QStringLiteral("nvidia-smi compute_cap=%1")
                .arg(gpu.computeCapability));
      } else if (cudaProbe.nvidiaSmiSkippedSuspended) {
        gpu.uncertainties.append(
            QStringLiteral("GPU is runtime-suspended; skipped nvidia-smi query "
                           "to avoid waking device."));
      }
      if (!pciKey.isEmpty() && cudaProbe.vramTotalMiBByPci.contains(pciKey)) {
        gpu.memoryKind = QStringLiteral("dedicated");
        gpu.dedicatedVramTotalMiB = cudaProbe.vramTotalMiBByPci.value(pciKey);
        gpu.dedicatedVramAvailableMiB =
            cudaProbe.vramFreeMiBByPci.value(pciKey, 0);
        gpu.dedicatedVramAvailableKnown =
            cudaProbe.vramFreeMiBByPci.contains(pciKey) &&
            gpu.dedicatedVramAvailableMiB >= 0 &&
            gpu.dedicatedVramAvailableMiB <= gpu.dedicatedVramTotalMiB;
        gpu.dedicatedVramKnown = true;
      }
    } else if (gpu.vendor.compare(QStringLiteral("AMD"), Qt::CaseInsensitive) ==
               0) {
      amdGpuIds.append(gpu.hardwareId);
      if (gpu.kernelModule == QStringLiteral("amdgpu") ||
          gpu.driver == QStringLiteral("amdgpu")) {
        amdKernelAmdgpu = true;
      } else if (gpu.kernelModule == QStringLiteral("radeon") ||
                 gpu.driver == QStringLiteral("radeon")) {
        amdKernelRadeon = true;
      }
      QString kfdArch;
      if (!pciKey.isEmpty() && rocmProbe.kfdArchByPci.contains(pciKey)) {
        kfdArch = rocmProbe.kfdArchByPci.value(pciKey);
      } else if (gpuIdentities.size() == 1 &&
                 rocmProbe.kfdArchByPci.contains(QStringLiteral("default"))) {
        kfdArch = rocmProbe.kfdArchByPci.value(QStringLiteral("default"));
      }
      if (!kfdArch.isEmpty()) {
        gpu.architecture = kfdArch;
        gpu.architectureVerified = true;
        gpu.computeCapability = kfdArch;
        gpu.computeCapabilities.append(QStringLiteral("rocm_kfd_") + kfdArch);
        gpu.runtimeCompatibilityEvidence.append(
            QStringLiteral("KFD topology gfx_target=%1").arg(kfdArch));
        if (isKnownRocmArchSupported(kfdArch)) {
          verifiedRocmArchs.append(kfdArch);
        } else {
          unverifiedRocmArchs.append(kfdArch);
          gpu.uncertainties.append(
              QStringLiteral("AMDGPU architecture %1 is not in the verified "
                             "ROCm compute target list.")
                  .arg(kfdArch));
        }
      } else {
        gpu.uncertainties.append(
            QStringLiteral("AMDGPU KFD compute architecture could not be "
                           "verified from sysfs."));
      }
      if (!pciKey.isEmpty() && rocmProbe.vramTotalMiBByPci.contains(pciKey) &&
          gpu.gpuClass == QStringLiteral("discrete")) {
        gpu.memoryKind = QStringLiteral("dedicated");
        gpu.dedicatedVramTotalMiB = rocmProbe.vramTotalMiBByPci.value(pciKey);
        const qint64 used = rocmProbe.vramUsedMiBByPci.value(pciKey, -1);
        if (used >= 0 && used <= gpu.dedicatedVramTotalMiB) {
          gpu.dedicatedVramAvailableMiB = gpu.dedicatedVramTotalMiB - used;
          gpu.dedicatedVramAvailableKnown = true;
        }
        gpu.dedicatedVramKnown = true;
      }
    } else if (gpu.vendor.compare(QStringLiteral("Intel"),
                                  Qt::CaseInsensitive) == 0) {
      intelGpuIds.append(gpu.hardwareId);
      if (gpu.kernelModule == QStringLiteral("i915") ||
          gpu.kernelModule == QStringLiteral("xe") ||
          gpu.driver == QStringLiteral("i915") ||
          gpu.driver == QStringLiteral("xe")) {
        intelKernelReady = true;
      }
      gpu.uncertainties.append(
          QStringLiteral("Intel GPU presence alone does not guarantee AI "
                         "compute backend support."));
    }

    snap.gpus.append(gpu);
  }

  snap.multiGpu = snap.gpus.size() > 1;
  snap.hybridGraphics = (integratedCount > 0 && discreteCount > 0);
  snap.vramPooled = false;

  // ── 1. NVIDIA CUDA Runtime Assessment (Görev D) ───────────────────────────
  {
    AiRuntimeStatus cuda;
    cuda.id = QStringLiteral("cuda");
    cuda.name = QStringLiteral("NVIDIA CUDA");
    cuda.vendor = QStringLiteral("NVIDIA");
    cuda.category = QStringLiteral("gpu_compute");
    for (const auto &gpu : snap.gpus) {
      if (nvidiaGpuIds.contains(gpu.hardwareId) &&
          !gpu.computeCapability.isEmpty())
        cuda.matchingGpuIds.append(gpu.hardwareId);
    }
    cuda.driverApiVersion = cudaProbe.reportedCudaDriverApiVersion;
    cuda.driverApiAvailable = cudaProbe.libCudaPresent;
    cuda.runtimeLibraryAvailable = cudaProbe.libCudaRtPresent;
    cuda.toolkitInstalled = cudaProbe.nvccPresent;
    cuda.toolkitVersion = cudaProbe.nvccVersion;
    cuda.version = !cuda.driverApiVersion.isEmpty() ? cuda.driverApiVersion
                                                    : cudaProbe.driverVersion;
    cuda.verifiedAtUtcMs = now;
    cuda.verificationSource = cudaProbe.nvidiaSmiQueried
                                  ? QStringLiteral("probe_nvidia_smi_and_libs")
                                  : QStringLiteral("filesystem_and_sysfs");
    cuda.sentinelCompatibility = QStringLiteral("indirect_via_engine");
    cuda.sentinelEngines = {QStringLiteral("ollama"),
                            QStringLiteral("llama-cpp-server")};
    cuda.sentinelCompatibilityReason = QStringLiteral(
        "Sentinel delegates CUDA execution to local inference engines (Ollama "
        "or CUDA-enabled llama-server).");

    if (cudaProbe.libCudaPresent) {
      cuda.detectedComponents.append(QStringLiteral("libcuda.so (Driver API)"));
    }
    if (cudaProbe.libCudaRtPresent) {
      cuda.detectedComponents.append(
          QStringLiteral("libcudart.so (CUDA Runtime)"));
    }
    if (cudaProbe.nvccPresent) {
      cuda.detectedComponents.append(
          cudaProbe.nvccVersion.isEmpty()
              ? QStringLiteral("nvcc (CUDA Toolkit)")
              : QStringLiteral("nvcc %1 (CUDA Toolkit)")
                    .arg(cudaProbe.nvccVersion));
    }
    if (!cudaProbe.reportedCudaDriverApiVersion.isEmpty()) {
      cuda.evidence.append(
          QStringLiteral("nvidia-smi reports max CUDA Driver API %1 (does not "
                         "imply Toolkit installation)")
              .arg(cudaProbe.reportedCudaDriverApiVersion));
    }

    if (cudaProbe.nvccPresent && cudaProbe.libCudaPresent) {
      cuda.installationState = QStringLiteral("installed");
    } else if (cudaProbe.libCudaPresent || cudaProbe.libCudaRtPresent ||
               cudaProbe.nvccPresent) {
      cuda.installationState = QStringLiteral("partial");
    } else {
      cuda.installationState = QStringLiteral("not_installed");
    }

    if (nvidiaGpuIds.isEmpty()) {
      cuda.hardwareEligibility = QStringLiteral("no_matching_hardware");
      cuda.userAccessState = QStringLiteral("not_applicable");
      cuda.runtimeAvailability = QStringLiteral("unavailable");
      cuda.status = (cuda.installationState == QStringLiteral("not_installed"))
                        ? QStringLiteral("not_detected")
                        : QStringLiteral("hardware_unsupported");
      cuda.reasons.append(
          QStringLiteral("No NVIDIA GPU detected on this system."));
    } else if (nvidiaNouveauActive && !nvidiaKernelReady) {
      cuda.hardwareEligibility = QStringLiteral("supported");
      cuda.userAccessState = QStringLiteral("not_applicable");
      cuda.runtimeAvailability = QStringLiteral("unavailable");
      cuda.status = QStringLiteral("dependencies_missing");
      cuda.missingComponents.append(QStringLiteral("nvidia-kernel-driver"));
      if (!cudaProbe.libCudaPresent) {
        cuda.missingComponents.append(QStringLiteral("libcuda.so.1"));
      }
      cuda.reasons.append(QStringLiteral(
          "NVIDIA GPU is currently bound to nouveau; proprietary or open "
          "NVIDIA kernel driver is required for CUDA."));
    } else if (!nvidiaKernelReady) {
      cuda.hardwareEligibility = QStringLiteral("unknown");
      cuda.userAccessState = QStringLiteral("unknown");
      cuda.runtimeAvailability = QStringLiteral("unavailable");
      cuda.status = QStringLiteral("dependencies_missing");
      cuda.missingComponents.append(QStringLiteral("nvidia-kernel-driver"));
      cuda.reasons.append(
          QStringLiteral("Active NVIDIA kernel driver is not loaded."));
    } else if (!cudaProbe.libCudaPresent) {
      cuda.hardwareEligibility = QStringLiteral("supported");
      cuda.userAccessState = cudaProbe.nvidiaCtlAccessible
                                 ? QStringLiteral("accessible")
                                 : QStringLiteral("unknown");
      cuda.runtimeAvailability = QStringLiteral("unavailable");
      cuda.status = QStringLiteral("dependencies_missing");
      cuda.missingComponents.append(QStringLiteral("libcuda.so.1"));
      cuda.reasons.append(QStringLiteral(
          "NVIDIA driver is loaded, but CUDA Driver API library (libcuda.so.1) "
          "was not found."));
    } else if (cudaProbe.nvidiaCtlPresent && !cudaProbe.nvidiaCtlAccessible) {
      cuda.hardwareEligibility = QStringLiteral("supported");
      cuda.userAccessState = QStringLiteral("permission_required");
      cuda.runtimeAvailability = QStringLiteral("unavailable");
      cuda.status = QStringLiteral("permission_required");
      cuda.reasons.append(QStringLiteral(
          "Current user lacks read/write access to /dev/nvidiactl."));
    } else if (cudaProbe.nvidiaUvmPresent && !cudaProbe.nvidiaUvmAccessible) {
      cuda.hardwareEligibility = QStringLiteral("supported");
      cuda.userAccessState = QStringLiteral("permission_required");
      cuda.runtimeAvailability = QStringLiteral("unavailable");
      cuda.status = QStringLiteral("permission_required");
      cuda.reasons.append(QStringLiteral(
          "Current user lacks read/write access to /dev/nvidia-uvm."));
    } else if (!cudaProbe.errorMessage.isEmpty()) {
      cuda.hardwareEligibility = QStringLiteral("supported");
      cuda.userAccessState = QStringLiteral("accessible");
      cuda.runtimeAvailability = QStringLiteral("unknown");
      cuda.status = QStringLiteral("error");
      cuda.reasons.append(QStringLiteral("nvidia-smi query failed: %1")
                              .arg(cudaProbe.errorMessage));
    } else {
      cuda.hardwareEligibility = QStringLiteral("supported");
      cuda.userAccessState = QStringLiteral("accessible");
      if (cudaProbe.nvidiaSmiSucceeded &&
          !cudaProbe.computeCapByPci.isEmpty()) {
        // ROC-AI-002: Hardware + nvidia-smi + libcuda confirm runtime
        // availability, NOT real inference verification.
        cuda.runtimeAvailability = QStringLiteral("available");
        cuda.inferenceVerification = QStringLiteral("not_verified");
        cuda.status = QStringLiteral("available");
        cuda.reasons.append(QStringLiteral(
            "NVIDIA driver, CUDA Driver API (libcuda), device permissions, and "
            "GPU compute capability are available; real inference has not been "
            "executed."));
        cuda.uncertainties.append(QStringLiteral(
            "nvidia-smi and driver library checks do not replace real model "
            "inference verification."));
      } else {
        cuda.runtimeAvailability = QStringLiteral("available");
        cuda.status = QStringLiteral("available");
        if (cudaProbe.nvidiaSmiSkippedSuspended) {
          cuda.uncertainties.append(
              QStringLiteral("NVIDIA GPU is runtime-suspended; run deep probe "
                             "to verify active CUDA compute capability."));
        } else {
          cuda.uncertainties.append(
              QStringLiteral("CUDA Driver API is present, but active compute "
                             "capability was not verified via nvidia-smi."));
        }
        cuda.reasons.append(QStringLiteral(
            "NVIDIA driver and CUDA Driver API are available; full runtime "
            "verification not yet performed."));
      }
      if (!cudaProbe.nvccPresent) {
        cuda.uncertainties.append(QStringLiteral(
            "CUDA Toolkit (nvcc) is not installed; inference runtimes using "
            "Driver API or bundled libraries can still operate."));
      }
    }
    snap.runtimes.append(cuda);
  }

  // ── 2. AMD ROCm / HIP Runtime Assessment (Görev E) ────────────────────────
  {
    AiRuntimeStatus rocm;
    rocm.id = QStringLiteral("rocm");
    rocm.name = QStringLiteral("AMD ROCm / HIP");
    rocm.vendor = QStringLiteral("AMD");
    rocm.category = QStringLiteral("gpu_compute");
    for (const auto &gpu : snap.gpus) {
      if (amdGpuIds.contains(gpu.hardwareId) &&
          isKnownRocmArchSupported(gpu.architecture))
        rocm.matchingGpuIds.append(gpu.hardwareId);
    }
    rocm.runtimeLibraryAvailable = rocmProbe.libAmdHipPresent;
    rocm.driverApiAvailable = rocmProbe.libHsaRuntimePresent;
    rocm.version = rocmProbe.rocmVersion;
    rocm.verifiedAtUtcMs = now;
    rocm.verificationSource = rocmProbe.rocminfoQueried
                                  ? QStringLiteral("probe_rocminfo_and_kfd")
                                  : QStringLiteral("filesystem_and_kfd_sysfs");
    rocm.sentinelCompatibility = QStringLiteral("indirect_via_engine");
    rocm.sentinelEngines = {QStringLiteral("ollama"),
                            QStringLiteral("llama-cpp-server")};
    rocm.sentinelCompatibilityReason = QStringLiteral(
        "Sentinel delegates ROCm/HIP execution to local inference engines "
        "(ROCm-enabled Ollama or llama-server) on supported AMD GPUs.");

    if (rocmProbe.libAmdHipPresent) {
      rocm.detectedComponents.append(QStringLiteral("libamdhip64.so"));
    }
    if (rocmProbe.libHsaRuntimePresent) {
      rocm.detectedComponents.append(QStringLiteral("libhsa-runtime64.so"));
    }
    if (rocmProbe.rocminfoPresent) {
      rocm.detectedComponents.append(QStringLiteral("rocminfo"));
    }
    if (rocmProbe.rocmSmiPresent) {
      rocm.detectedComponents.append(QStringLiteral("rocm-smi"));
    }
    if (rocmProbe.amdSmiPresent) {
      rocm.detectedComponents.append(QStringLiteral("amd-smi"));
    }

    if (rocmProbe.libAmdHipPresent && rocmProbe.libHsaRuntimePresent) {
      rocm.installationState = QStringLiteral("installed");
    } else if (rocmProbe.libAmdHipPresent || rocmProbe.libHsaRuntimePresent ||
               rocmProbe.rocminfoPresent || rocmProbe.rocmSmiPresent ||
               rocmProbe.amdSmiPresent) {
      rocm.installationState = QStringLiteral("partial");
    } else {
      rocm.installationState = QStringLiteral("not_installed");
    }

    if (amdGpuIds.isEmpty()) {
      rocm.hardwareEligibility = QStringLiteral("no_matching_hardware");
      rocm.userAccessState = QStringLiteral("not_applicable");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = (rocm.installationState == QStringLiteral("not_installed"))
                        ? QStringLiteral("not_detected")
                        : QStringLiteral("hardware_unsupported");
      rocm.reasons.append(
          QStringLiteral("No AMD GPU detected on this system."));
    } else if (amdKernelRadeon && !amdKernelAmdgpu) {
      rocm.hardwareEligibility = QStringLiteral("unsupported");
      rocm.userAccessState = QStringLiteral("not_applicable");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = QStringLiteral("hardware_unsupported");
      rocm.reasons.append(QStringLiteral(
          "AMD GPU uses legacy radeon kernel driver; ROCm requires amdgpu and "
          "a supported compute architecture."));
    } else if (!amdKernelAmdgpu) {
      rocm.hardwareEligibility = QStringLiteral("unknown");
      rocm.userAccessState = QStringLiteral("unknown");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = QStringLiteral("dependencies_missing");
      rocm.missingComponents.append(QStringLiteral("amdgpu-kernel-driver"));
      rocm.reasons.append(
          QStringLiteral("Active amdgpu kernel driver is not loaded."));
    } else if (rocmProbe.kfdDevicePresent && !rocmProbe.kfdDeviceAccessible) {
      rocm.hardwareEligibility = verifiedRocmArchs.isEmpty()
                                     ? QStringLiteral("unknown")
                                     : QStringLiteral("supported");
      rocm.userAccessState = QStringLiteral("permission_required");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = QStringLiteral("permission_required");
      rocm.reasons.append(QStringLiteral(
          "Current user lacks read/write access to /dev/kfd (typically "
          "requires "
          "render/video group membership; ro-Control does not modify groups "
          "automatically)."));
    } else if (!rocmProbe.kfdDevicePresent) {
      rocm.hardwareEligibility = QStringLiteral("unsupported");
      rocm.userAccessState = QStringLiteral("not_applicable");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = QStringLiteral("hardware_unsupported");
      rocm.reasons.append(QStringLiteral(
          "/dev/kfd is not exposed by the kernel for this AMD GPU."));
    } else if (!rocmProbe.libAmdHipPresent || !rocmProbe.libHsaRuntimePresent) {
      rocm.hardwareEligibility = !verifiedRocmArchs.isEmpty()
                                     ? QStringLiteral("supported")
                                     : QStringLiteral("unknown");
      rocm.userAccessState = rocmProbe.renderNodeAccessible
                                 ? QStringLiteral("accessible")
                                 : QStringLiteral("permission_required");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = QStringLiteral("dependencies_missing");
      if (!rocmProbe.libAmdHipPresent) {
        rocm.missingComponents.append(QStringLiteral("libamdhip64.so"));
      }
      if (!rocmProbe.libHsaRuntimePresent) {
        rocm.missingComponents.append(QStringLiteral("libhsa-runtime64.so"));
      }
      rocm.reasons.append(
          QStringLiteral("ROCm/HIP user-space runtime libraries are missing."));
    } else if (!rocmProbe.renderNodeAccessible && rocmProbe.renderNodePresent) {
      rocm.hardwareEligibility = !verifiedRocmArchs.isEmpty()
                                     ? QStringLiteral("supported")
                                     : QStringLiteral("unknown");
      rocm.userAccessState = QStringLiteral("permission_required");
      rocm.runtimeAvailability = QStringLiteral("unavailable");
      rocm.status = QStringLiteral("permission_required");
      rocm.reasons.append(QStringLiteral(
          "Current user lacks read/write access to /dev/dri/renderD*."));
    } else if (verifiedRocmArchs.isEmpty()) {
      rocm.hardwareEligibility = QStringLiteral("unknown");
      rocm.userAccessState = QStringLiteral("accessible");
      rocm.runtimeAvailability = QStringLiteral("unknown");
      rocm.status = QStringLiteral("compatibility_unknown");
      rocm.reasons.append(QStringLiteral(
          "ROCm libraries are installed, but the AMD GPU architecture is not "
          "verified as an officially supported ROCm compute target."));
      rocm.uncertainties.append(QStringLiteral(
          "Library installation alone does not prove working ROCm inference on "
          "this GPU model."));
    } else if (!rocmProbe.errorMessage.isEmpty()) {
      rocm.hardwareEligibility = QStringLiteral("supported");
      rocm.userAccessState = QStringLiteral("accessible");
      rocm.runtimeAvailability = QStringLiteral("unknown");
      rocm.status = QStringLiteral("error");
      rocm.reasons.append(QStringLiteral("rocminfo probe failed: %1")
                              .arg(rocmProbe.errorMessage));
    } else {
      rocm.hardwareEligibility = QStringLiteral("supported");
      rocm.userAccessState = QStringLiteral("accessible");
      if (rocmProbe.rocminfoSucceeded &&
          !rocmProbe.rocminfoGpuAgents.isEmpty()) {
        // ROC-AI-002: rocminfo GPU agent enumeration confirms runtime
        // availability, NOT real inference verification.
        rocm.runtimeAvailability = QStringLiteral("available");
        rocm.inferenceVerification = QStringLiteral("not_verified");
        rocm.status = QStringLiteral("available");
        rocm.evidence.append(
            QStringLiteral("rocminfo enumerated GPU agent(s): %1")
                .arg(rocmProbe.rocminfoGpuAgents.join(QStringLiteral(", "))));
        rocm.reasons.append(QStringLiteral(
            "AMDGPU driver, KFD target architecture, /dev/kfd permissions, "
            "ROCm/HIP libraries, and rocminfo GPU agent are available; real "
            "inference has not been executed."));
        rocm.uncertainties.append(QStringLiteral(
            "rocminfo agent enumeration does not guarantee successful model "
            "inference."));
      } else {
        rocm.runtimeAvailability = QStringLiteral("available");
        rocm.status = QStringLiteral("available");
        if (rocmProbe.rocminfoSkippedSuspended) {
          rocm.uncertainties.append(
              QStringLiteral("AMD GPU is runtime-suspended; skipped rocminfo "
                             "to avoid waking device."));
        } else {
          rocm.uncertainties.append(QStringLiteral(
              "ROCm libraries and KFD topology are present, but rocminfo GPU "
              "agent enumeration has not been verified."));
        }
        rocm.reasons.append(QStringLiteral(
            "ROCm/HIP libraries and verified KFD target are available."));
      }
    }
    snap.runtimes.append(rocm);
  }

  // ── 3. Intel AI Runtimes Assessment (Görev F) ─────────────────────────────
  // Sentinel has zero direct integration with Level Zero, oneAPI, OpenCL, or
  // OpenVINO (verified from sentinel-projects/sentinel commit ee2781e).
  auto buildIntelRuntime = [&](const QString &id, const QString &name,
                               bool primaryInstalled,
                               bool driverPluginInstalled,
                               const QStringList &detected,
                               const QStringList &missing) {
    AiRuntimeStatus rt;
    rt.id = id;
    rt.name = name;
    rt.vendor = QStringLiteral("Intel");
    rt.category = QStringLiteral("gpu_compute");
    rt.matchingGpuIds = intelGpuIds;
    rt.runtimeLibraryAvailable = primaryInstalled;
    rt.detectedComponents = detected;
    rt.missingComponents = missing;
    rt.verifiedAtUtcMs = now;
    rt.verificationSource = QStringLiteral("filesystem_and_drm_sysfs");
    rt.sentinelCompatibility = QStringLiteral("unsupported_by_sentinel");
    rt.sentinelCompatibilityReason = QStringLiteral(
        "Sentinel (ee2781e) does not integrate this Intel compute backend "
        "directly; local inference uses Ollama or llama-server.");

    if (primaryInstalled && driverPluginInstalled) {
      rt.installationState = QStringLiteral("installed");
    } else if (primaryInstalled || driverPluginInstalled) {
      rt.installationState = QStringLiteral("partial");
    } else {
      rt.installationState = QStringLiteral("not_installed");
    }

    if (intelGpuIds.isEmpty()) {
      rt.hardwareEligibility = QStringLiteral("no_matching_hardware");
      rt.userAccessState = QStringLiteral("not_applicable");
      rt.runtimeAvailability = QStringLiteral("unavailable");
      rt.status = (rt.installationState == QStringLiteral("not_installed"))
                      ? QStringLiteral("not_detected")
                      : QStringLiteral("hardware_unsupported");
      rt.reasons.append(
          QStringLiteral("No Intel GPU detected on this system."));
    } else if (!intelKernelReady) {
      rt.hardwareEligibility = QStringLiteral("unknown");
      rt.userAccessState = QStringLiteral("unknown");
      rt.runtimeAvailability = QStringLiteral("unavailable");
      rt.status = QStringLiteral("dependencies_missing");
      rt.missingComponents.append(QStringLiteral("i915-or-xe-kernel-driver"));
      rt.reasons.append(QStringLiteral("Intel GPU detected, but neither i915 "
                                       "nor xe kernel driver is active."));
    } else if (intelProbe.renderNodePresent &&
               !intelProbe.renderNodeAccessible) {
      rt.hardwareEligibility = QStringLiteral("unknown");
      rt.userAccessState = QStringLiteral("permission_required");
      rt.runtimeAvailability = QStringLiteral("unavailable");
      rt.status = QStringLiteral("permission_required");
      rt.reasons.append(QStringLiteral(
          "Current user lacks read/write access to /dev/dri/renderD*."));
    } else if (rt.installationState == QStringLiteral("not_installed")) {
      rt.hardwareEligibility = QStringLiteral("unknown");
      rt.userAccessState = QStringLiteral("accessible");
      rt.runtimeAvailability = QStringLiteral("unavailable");
      rt.status = QStringLiteral("not_detected");
      rt.reasons.append(
          QStringLiteral("%1 runtime components are not installed.").arg(name));
    } else if (rt.installationState == QStringLiteral("partial")) {
      rt.hardwareEligibility = QStringLiteral("unknown");
      rt.userAccessState = QStringLiteral("accessible");
      rt.runtimeAvailability = QStringLiteral("unavailable");
      rt.status = QStringLiteral("dependencies_missing");
      rt.reasons.append(
          QStringLiteral("%1 is partially installed; required driver/ICD "
                         "components are missing.")
              .arg(name));
    } else {
      // Installed on Intel GPU, but hardware compute verification is not
      // assumed from GPU presence alone.
      rt.hardwareEligibility = QStringLiteral("unknown");
      rt.userAccessState = QStringLiteral("accessible");
      rt.runtimeAvailability = QStringLiteral("unknown");
      rt.status = QStringLiteral("installed");
      rt.reasons.append(
          QStringLiteral(
              "%1 libraries are installed alongside Intel i915/xe driver; "
              "active compute inference is not verified and not directly "
              "integrated by Sentinel.")
              .arg(name));
      rt.uncertainties.append(QStringLiteral(
          "Intel GPU presence and installed libraries do not guarantee "
          "working AI inference for this backend."));
    }
    return rt;
  };

  {
    QStringList detected, missing;
    if (intelProbe.levelZeroLoaderPresent) {
      detected.append(QStringLiteral("libze_loader.so"));
    } else {
      missing.append(QStringLiteral("libze_loader.so"));
    }
    if (intelProbe.levelZeroIntelDriverPresent) {
      detected.append(QStringLiteral("libze_intel_gpu.so"));
    } else {
      missing.append(QStringLiteral("libze_intel_gpu.so"));
    }
    snap.runtimes.append(buildIntelRuntime(
        QStringLiteral("intel_level_zero"), QStringLiteral("Intel Level Zero"),
        intelProbe.levelZeroLoaderPresent,
        intelProbe.levelZeroIntelDriverPresent, detected, missing));
  }
  {
    QStringList detected, missing;
    if (intelProbe.oneApiSyclPresent) {
      detected.append(QStringLiteral("libsycl.so"));
    } else {
      missing.append(QStringLiteral("libsycl.so"));
    }
    if (intelProbe.oneApiRootPresent) {
      detected.append(QStringLiteral("/opt/intel/oneapi"));
    }
    snap.runtimes.append(buildIntelRuntime(
        QStringLiteral("intel_oneapi"), QStringLiteral("Intel oneAPI / SYCL"),
        intelProbe.oneApiSyclPresent,
        intelProbe.oneApiSyclPresent || intelProbe.oneApiRootPresent, detected,
        missing));
  }
  {
    QStringList detected, missing;
    if (intelProbe.openClLoaderPresent) {
      detected.append(QStringLiteral("libOpenCL.so"));
    } else {
      missing.append(QStringLiteral("libOpenCL.so"));
    }
    if (intelProbe.openClIntelIcdPresent) {
      detected.append(QStringLiteral("Intel OpenCL ICD"));
    } else {
      missing.append(QStringLiteral("intel-opencl-icd"));
    }
    snap.runtimes.append(buildIntelRuntime(
        QStringLiteral("intel_opencl"), QStringLiteral("Intel OpenCL"),
        intelProbe.openClLoaderPresent, intelProbe.openClIntelIcdPresent,
        detected, missing));
  }
  {
    QStringList detected, missing;
    if (intelProbe.openVinoLibPresent) {
      detected.append(QStringLiteral("libopenvino.so"));
    } else {
      missing.append(QStringLiteral("libopenvino.so"));
    }
    snap.runtimes.append(buildIntelRuntime(
        QStringLiteral("intel_openvino"), QStringLiteral("Intel OpenVINO"),
        intelProbe.openVinoLibPresent, intelProbe.openVinoLibPresent, detected,
        missing));
  }

  // ── 4. Vulkan Compute Runtime Assessment (Görev G) ────────────────────────
  {
    AiRuntimeStatus vk;
    vk.id = QStringLiteral("vulkan_compute");
    vk.name = QStringLiteral("Vulkan Compute");
    vk.vendor = QStringLiteral("Khronos");
    vk.category = QStringLiteral("gpu_compute");
    // vulkaninfo currently reports names without stable per-device identifiers.
    vk.runtimeLibraryAvailable = vulkanProbe.loaderPresent;
    vk.version = vulkanProbe.apiVersion;
    vk.verifiedAtUtcMs = now;
    vk.verificationSource = vulkanProbe.vulkaninfoQueried
                                ? QStringLiteral("probe_vulkaninfo")
                                : QStringLiteral("filesystem_icd_scan");
    vk.sentinelCompatibility = QStringLiteral("indirect_via_engine");
    vk.sentinelEngines = {QStringLiteral("llama-cpp-server"),
                          QStringLiteral("ollama")};
    vk.sentinelCompatibilityReason = QStringLiteral(
        "Sentinel can use Vulkan compute indirectly when backed by a "
        "Vulkan-enabled llama-server or Ollama build.");

    if (vulkanProbe.loaderPresent) {
      vk.detectedComponents.append(QStringLiteral("libvulkan.so.1"));
    } else {
      vk.missingComponents.append(QStringLiteral("libvulkan.so.1"));
    }
    if (!vulkanProbe.icdManifests.isEmpty()) {
      vk.detectedComponents.append(QStringLiteral("%1 Vulkan ICD manifest(s)")
                                       .arg(vulkanProbe.icdManifests.size()));
    } else {
      vk.missingComponents.append(QStringLiteral("vulkan-icd"));
    }
    if (vulkanProbe.vulkaninfoPresent) {
      vk.detectedComponents.append(QStringLiteral("vulkaninfo"));
    }

    if (vulkanProbe.loaderPresent && !vulkanProbe.icdManifests.isEmpty()) {
      vk.installationState = QStringLiteral("installed");
    } else if (vulkanProbe.loaderPresent ||
               !vulkanProbe.icdManifests.isEmpty()) {
      vk.installationState = QStringLiteral("partial");
    } else {
      vk.installationState = QStringLiteral("not_installed");
    }

    if (vk.installationState == QStringLiteral("not_installed")) {
      vk.hardwareEligibility = allPhysicalGpuIds.isEmpty()
                                   ? QStringLiteral("no_matching_hardware")
                                   : QStringLiteral("unknown");
      vk.userAccessState = QStringLiteral("not_applicable");
      vk.runtimeAvailability = QStringLiteral("unavailable");
      vk.status = QStringLiteral("not_detected");
      vk.reasons.append(
          QStringLiteral("Vulkan loader and ICD manifests were not detected."));
    } else if (vk.installationState == QStringLiteral("partial")) {
      vk.hardwareEligibility = QStringLiteral("unknown");
      vk.userAccessState = QStringLiteral("unknown");
      vk.runtimeAvailability = QStringLiteral("unavailable");
      vk.status = QStringLiteral("dependencies_missing");
      vk.reasons.append(
          QStringLiteral("Vulkan loader or hardware ICD manifest is missing."));
    } else if (!vulkanProbe.errorMessage.isEmpty()) {
      vk.hardwareEligibility = QStringLiteral("unknown");
      vk.userAccessState = QStringLiteral("unknown");
      vk.runtimeAvailability = QStringLiteral("unknown");
      vk.status = QStringLiteral("error");
      vk.reasons.append(QStringLiteral("vulkaninfo failed: %1")
                            .arg(vulkanProbe.errorMessage));
    } else if (vulkanProbe.vulkaninfoSucceeded &&
               !vulkanProbe.hardwareComputeDevices.isEmpty()) {
      vk.hardwareEligibility = QStringLiteral("supported");
      vk.userAccessState = QStringLiteral("accessible");
      // ROC-AI-002: vulkaninfo physical device enumeration confirms runtime
      // availability, NOT real inference verification.
      vk.runtimeAvailability = QStringLiteral("available");
      vk.inferenceVerification = QStringLiteral("not_verified");
      vk.status = QStringLiteral("available");
      vk.evidence.append(
          QStringLiteral("vulkaninfo confirmed hardware device(s): %1")
              .arg(vulkanProbe.hardwareComputeDevices.join(
                  QStringLiteral(", "))));
      vk.reasons.append(QStringLiteral(
          "Vulkan loader, hardware ICD, and non-CPU physical device are "
          "available; real inference has not been executed."));
      vk.uncertainties.append(QStringLiteral(
          "Vulkan graphics/device enumeration does not replace model-level "
          "inference verification."));
    } else if (vulkanProbe.vulkaninfoSucceeded &&
               vulkanProbe.hardwareComputeDevices.isEmpty()) {
      vk.hardwareEligibility = QStringLiteral("unsupported");
      vk.userAccessState = QStringLiteral("accessible");
      vk.runtimeAvailability = QStringLiteral("unavailable");
      vk.status = QStringLiteral("hardware_unsupported");
      vk.reasons.append(QStringLiteral(
          "Only software/CPU Vulkan devices (e.g. llvmpipe) were reported; no "
          "hardware GPU Vulkan compute device found."));
    } else {
      // Loader + ICD present, but vulkaninfo not run yet: NEVER claim
      // verified_ready from graphics ICD presence alone!
      vk.hardwareEligibility = allPhysicalGpuIds.isEmpty()
                                   ? QStringLiteral("unknown")
                                   : QStringLiteral("partial");
      vk.userAccessState = QStringLiteral("unknown");
      vk.runtimeAvailability = QStringLiteral("unknown");
      vk.status = QStringLiteral("installed");
      vk.reasons.append(QStringLiteral(
          "Vulkan loader and ICD manifests are installed, but hardware compute "
          "enumeration has not been verified."));
      vk.uncertainties.append(QStringLiteral(
          "Vulkan graphics support alone does not prove AI compute inference "
          "readiness; run deep probe to enumerate physical devices."));
    }
    snap.runtimes.append(vk);
  }

  // ── 5. CPU Fallback Runtime Assessment (Görev G) ──────────────────────────
  {
    AiRuntimeStatus cpuRt;
    cpuRt.id = QStringLiteral("cpu_fallback");
    cpuRt.name = QStringLiteral("CPU Fallback");
    cpuRt.vendor = QStringLiteral("Generic");
    cpuRt.category = QStringLiteral("cpu_compute");
    cpuRt.installationState = QStringLiteral("installed");
    cpuRt.userAccessState = QStringLiteral("accessible");
    cpuRt.sentinelCompatibility = QStringLiteral("supported_fallback");
    cpuRt.sentinelEngines = {QStringLiteral("ollama"),
                             QStringLiteral("llama-cpp-server")};
    cpuRt.sentinelCompatibilityReason = QStringLiteral(
        "Sentinel supports CPU fallback through Ollama and llama-server when "
        "GPU acceleration is unavailable.");
    cpuRt.verifiedAtUtcMs = now;
    cpuRt.verificationSource = snap.cpu.dataSource;

    if (!snap.cpu.measurementValid || !snap.memory.valid) {
      cpuRt.hardwareEligibility = QStringLiteral("unknown");
      cpuRt.runtimeAvailability = QStringLiteral("unknown");
      cpuRt.status = QStringLiteral("compatibility_unknown");
      cpuRt.reasons.append(QStringLiteral(
          "CPU or system memory capability telemetry is incomplete."));
    } else {
      cpuRt.hardwareEligibility = QStringLiteral("supported");
      cpuRt.detectedComponents.append(
          QStringLiteral("%1 (%2C/%3T)")
              .arg(snap.cpu.architecture)
              .arg(snap.cpu.physicalCores > 0
                       ? QString::number(snap.cpu.physicalCores)
                       : QStringLiteral("?"))
              .arg(snap.cpu.logicalThreads));
      if (!snap.cpu.instructionSets.isEmpty()) {
        cpuRt.detectedComponents.append(QStringLiteral("ISA: %1").arg(
            snap.cpu.instructionSets.join(QStringLiteral(", "))));
      }
      cpuRt.evidence.append(
          QStringLiteral("System RAM: %1 total, %2 available")
              .arg(formatRamGiB(snap.memory.totalRamMiB),
                   formatRamGiB(snap.memory.availableRamMiB)));

      if (snap.memory.totalRamMiB >= 4096) {
        // ROC-AI-002: RAM capacity alone confirms CPU fallback availability,
        // NOT real inference verification.
        cpuRt.runtimeAvailability = QStringLiteral("available");
        cpuRt.inferenceVerification = QStringLiteral("not_verified");
        cpuRt.status = QStringLiteral("available");
        cpuRt.reasons.append(QStringLiteral(
            "CPU architecture, vector instruction sets, and system RAM "
            "capacity are available for CPU fallback; real inference has not "
            "been executed."));
        cpuRt.uncertainties.append(QStringLiteral(
            "System RAM capacity alone does not verify successful local "
            "inference."));
      } else {
        cpuRt.runtimeAvailability = QStringLiteral("available");
        cpuRt.status = QStringLiteral("available");
        cpuRt.reasons.append(QStringLiteral(
            "CPU fallback is available, but total system RAM is below 4 GiB "
            "which severely limits local model sizes."));
      }
    }
    snap.runtimes.append(cpuRt);
  }

  // ── Package Recommendations (Görev I) ─────────────────────────────────────
  const bool isFedora = snap.platformDistro.compare(QStringLiteral("fedora"),
                                                    Qt::CaseInsensitive) == 0;
  const bool isFedora44Or45 =
      isFedora && (snap.platformVersion == QStringLiteral("44") ||
                   snap.platformVersion == QStringLiteral("45"));
  const bool isX86_64 = snap.architecture == QStringLiteral("x86_64");
  const bool isAarch64 = snap.architecture == QStringLiteral("aarch64") ||
                         snap.architecture == QStringLiteral("arm64");

  const QStringList queryPkgs = {
      QStringLiteral("rocm-hip"),
      QStringLiteral("rocminfo"),
      QStringLiteral("vulkan-loader"),
      QStringLiteral("vulkan-tools"),
      QStringLiteral("oneapi-level-zero"),
      QStringLiteral("intel-compute-runtime"),
  };
  const auto rpmSnap =
      m_hooks.queryRpm
          ? m_hooks.queryRpm(queryPkgs, forceRefresh)
          : HardwareProbe::queryRpmPackages(queryPkgs, forceRefresh);

  auto addRecommendation = [&](const QString &runtimeId,
                               const QString &runtimeCategory,
                               const QString &pkgId, const QString &hardwareId,
                               const QString &gpuLabel,
                               const QStringList &missingDeps,
                               const QString &repoSource, const QString &repoId,
                               const QString &archCompat, const QString &reason,
                               bool packageVerifiedInDistro) {
    AiPackageRecommendation rec;
    rec.runtimeId = runtimeId;
    rec.runtimeCategory = runtimeCategory;
    rec.gpuLabel = gpuLabel;
    rec.missingDependencies = missingDeps;

    auto &p = rec.package;
    p.packageId = pkgId;
    p.componentCategory = runtimeCategory;
    p.hardwareId = hardwareId;
    p.architecture = snap.architecture;
    p.architectureCompatibility = archCompat;
    p.distributionCompatibility = isFedora44Or45
                                      ? QStringLiteral("supported")
                                      : (isFedora ? QStringLiteral("partial")
                                                  : QStringLiteral("unknown"));
    p.packageSource = repoSource;
    p.repositoryId = repoId;
    p.reason = reason;
    p.userConfirmationRequired = true;

    if (rpmSnap.rpmAvailable && rpmSnap.installedPackages.contains(pkgId)) {
      p.installedVersion = rpmSnap.installedVersions.value(pkgId);
      p.availabilityStatus = QStringLiteral("installed");
      p.verificationStatus = QStringLiteral("verified");
      p.verificationSource = QStringLiteral("rpm_db");
      p.compatibilityStatus = (archCompat == QStringLiteral("supported"))
                                  ? QStringLiteral("supported")
                                  : QStringLiteral("limited");
      p.handoffTarget = QStringLiteral("unavailable");
    } else if (archCompat == QStringLiteral("unsupported")) {
      p.availabilityStatus = QStringLiteral("unverified");
      p.verificationStatus = QStringLiteral("unverified");
      p.verificationSource = QStringLiteral("arch_policy");
      p.compatibilityStatus = QStringLiteral("unavailable");
      p.handoffTarget = QStringLiteral("unavailable");
    } else if (packageVerifiedInDistro && isFedora) {
      p.availabilityStatus = QStringLiteral("missing");
      p.verificationStatus = rpmSnap.rpmAvailable
                                 ? QStringLiteral("verified")
                                 : QStringLiteral("unverified");
      p.verificationSource = rpmSnap.rpmAvailable
                                 ? QStringLiteral("rpm_db_and_fedora_catalog")
                                 : QStringLiteral("fedora_catalog");
      p.compatibilityStatus = QStringLiteral("supported");
      p.handoffTarget = snap.roStoreBoundary.available
                            ? QStringLiteral("ro-store")
                            : QStringLiteral("manual_dnf");
    } else {
      p.availabilityStatus = QStringLiteral("unverified");
      p.verificationStatus = QStringLiteral("unverified");
      p.verificationSource = QStringLiteral("unverified_external_repo");
      p.compatibilityStatus = QStringLiteral("unknown");
      p.handoffTarget = QStringLiteral("unavailable");
    }
    snap.recommendations.append(rec);
  };

  // Emit targeted recommendations only for detected hardware with missing items
  for (const auto &rt : snap.runtimes) {
    if (rt.id == QStringLiteral("cuda") && !nvidiaGpuIds.isEmpty() &&
        rt.status == QStringLiteral("dependencies_missing")) {
      // CUDA Toolkit is external to Fedora base repos: never invent an
      // unverified package as "available".
      addRecommendation(
          rt.id, QStringLiteral("ai_runtime_cuda"),
          QStringLiteral("xorg-x11-drv-nvidia-cuda-libs"), nvidiaGpuIds.first(),
          QStringLiteral("NVIDIA GPU"), rt.missingComponents,
          QStringLiteral("rpmfusion-nonfree"),
          QStringLiteral("rpmfusion-nonfree"),
          (isX86_64 || isAarch64) ? QStringLiteral("supported")
                                  : QStringLiteral("unknown"),
          QStringLiteral(
              "CUDA Driver API library requires an enabled NVIDIA/RPM Fusion "
              "repository; verify repo availability before installing."),
          false);
    } else if (rt.id == QStringLiteral("rocm") && !amdGpuIds.isEmpty() &&
               (rt.status == QStringLiteral("dependencies_missing") ||
                rt.status == QStringLiteral("available"))) {
      if (rt.missingComponents.contains(QStringLiteral("libamdhip64.so")) ||
          !rocmProbe.libAmdHipPresent) {
        addRecommendation(
            rt.id, QStringLiteral("ai_runtime_rocm"),
            QStringLiteral("rocm-hip"), amdGpuIds.first(),
            QStringLiteral("AMD GPU"), rt.missingComponents,
            QStringLiteral("fedora"), QStringLiteral("fedora"),
            isX86_64 ? QStringLiteral("supported")
                     : QStringLiteral("unsupported"),
            isX86_64 ? QStringLiteral(
                           "Installs Fedora ROCm HIP user-space runtime for "
                           "supported AMD GPUs.")
                     : QStringLiteral(
                           "Fedora rocm-hip packages are not supported on %1.")
                           .arg(snap.architecture),
            isX86_64);
      }
      if (!rocmProbe.rocminfoPresent) {
        addRecommendation(
            rt.id, QStringLiteral("ai_runtime_rocm"),
            QStringLiteral("rocminfo"), amdGpuIds.first(),
            QStringLiteral("AMD GPU"), {QStringLiteral("rocminfo")},
            QStringLiteral("fedora"), QStringLiteral("fedora"),
            isX86_64 ? QStringLiteral("supported")
                     : QStringLiteral("unsupported"),
            isX86_64 ? QStringLiteral(
                           "Diagnostic tool to verify ROCm GPU compute agents.")
                     : QStringLiteral("Fedora rocminfo is not supported on %1.")
                           .arg(snap.architecture),
            isX86_64);
      }
    } else if (rt.id == QStringLiteral("intel_level_zero") &&
               !intelGpuIds.isEmpty() &&
               rt.installationState != QStringLiteral("installed")) {
      addRecommendation(
          rt.id, QStringLiteral("ai_runtime_intel"),
          QStringLiteral("oneapi-level-zero"), intelGpuIds.first(),
          QStringLiteral("Intel GPU"), rt.missingComponents,
          QStringLiteral("fedora"), QStringLiteral("fedora"),
          isX86_64 ? QStringLiteral("supported")
                   : QStringLiteral("unsupported"),
          isX86_64
              ? QStringLiteral(
                    "Intel Level Zero loader (note: not directly integrated by "
                    "Sentinel).")
              : QStringLiteral(
                    "Intel Level Zero GPU packages are x86_64-only on Fedora."),
          isX86_64);
    } else if (rt.id == QStringLiteral("vulkan_compute") &&
               !allPhysicalGpuIds.isEmpty() &&
               rt.installationState != QStringLiteral("installed")) {
      addRecommendation(rt.id, QStringLiteral("ai_runtime_vulkan"),
                        QStringLiteral("vulkan-loader"),
                        allPhysicalGpuIds.first(),
                        QStringLiteral("Physical GPU"), rt.missingComponents,
                        QStringLiteral("fedora"), QStringLiteral("fedora"),
                        (isX86_64 || isAarch64) ? QStringLiteral("supported")
                                                : QStringLiteral("unknown"),
                        QStringLiteral("Vulkan loader required for "
                                       "Vulkan-based local inference engines."),
                        true);
    }
  }

  // ── Model Compatibility Assessment (ROC-AI-002 Görev G) ───────────────────
  if (!snap.sentinelConnection.models.isEmpty()) {
    snap.modelCompatibilities = ModelCompatibilityEvaluator::evaluateAll(
        snap.sentinelConnection.models, snap);
  }

  // ── Overall Summary & Validity ────────────────────────────────────────────
  snap.measurementValid = snap.cpu.measurementValid && snap.memory.valid;
  QStringList readyNames;
  QStringList availNames;
  for (const auto &rt : snap.runtimes) {
    if (rt.status == QStringLiteral("verified_ready")) {
      readyNames.append(rt.name);
    } else if (rt.status == QStringLiteral("available")) {
      availNames.append(rt.name);
    }
  }
  if (!readyNames.isEmpty()) {
    snap.overallSummary = QStringLiteral("Verified ready: %1")
                              .arg(readyNames.join(QStringLiteral(", ")));
  } else if (!availNames.isEmpty()) {
    snap.overallSummary = QStringLiteral("Available (unverified): %1")
                              .arg(availNames.join(QStringLiteral(", ")));
  } else {
    snap.overallSummary =
        QStringLiteral("No verified AI compute runtimes detected.");
  }

  return snap;
}

// ─── Async Coalesced Refresh & Safe Ro-Store Handoff ────────────────────────

void AiRuntimeCenter::refreshAsync(bool forceRefresh, bool deepProbe) {
  if (m_busy) {
    m_pendingForceRefresh = m_pendingForceRefresh || forceRefresh;
    m_pendingDeepProbe = m_pendingDeepProbe || deepProbe;
    return;
  }

  m_busy = true;
  m_pendingForceRefresh = false;
  m_pendingDeepProbe = false;
  emit busyChanged();

  auto *watcher = new QFutureWatcher<AiRuntimeSnapshot>(this);
  connect(watcher, &QFutureWatcher<AiRuntimeSnapshot>::finished, this,
          [this, watcher]() {
            const AiRuntimeSnapshot result = watcher->result();
            watcher->deleteLater();
            m_snapshot = result;
            m_busy = false;
            emit busyChanged();
            emit snapshotChanged();

            if (m_pendingForceRefresh || m_pendingDeepProbe) {
              const bool nextForce = m_pendingForceRefresh;
              const bool nextDeep = m_pendingDeepProbe;
              m_pendingForceRefresh = false;
              m_pendingDeepProbe = false;
              refreshAsync(nextForce, nextDeep);
            }
          });

  // Capture hooks/store safely for background thread execution.
  const auto hooks = m_hooks;
  const auto sentinelHooks = m_sentinelClientHooks;
  const auto store = m_store;
  const qint64 cacheTtl = m_cacheTtlMs;
  const auto cachedSnap = m_snapshot;
  const bool canUseCache =
      !forceRefresh && cachedSnap.capturedAtUtcMs > 0 &&
      (!deepProbe || cachedSnap.deepProbePerformed) &&
      ((hooks.nowUtcMs ? hooks.nowUtcMs() : defaultNowUtcMs()) -
       cachedSnap.capturedAtUtcMs) < cacheTtl;

  watcher->setFuture(
      QtConcurrent::run([hooks, sentinelHooks, store, cachedSnap, canUseCache,
                         forceRefresh, deepProbe]() {
        if (canUseCache) {
          return cachedSnap;
        }
        AiRuntimeCenter worker(nullptr, store);
        worker.setSentinelClientHooks(sentinelHooks);
        worker.setProbeHooks(hooks);
        return worker.evaluateSnapshot(forceRefresh, deepProbe);
      }));
}

QVariantMap AiRuntimeCenter::requestPackageHandoff(const QString &packageId,
                                                   bool confirmed,
                                                   bool background) {
  if (!confirmed) {
    return {
        {QStringLiteral("success"), false},
        {QStringLiteral("status"), QStringLiteral("confirmation_required")},
        {QStringLiteral("message"),
         QStringLiteral("Explicit user confirmation is required before opening "
                        "Ro-Store.")},
    };
  }

  for (const auto &rec : m_snapshot.recommendations) {
    if (rec.package.packageId == packageId) {
      if (rec.package.verificationStatus != QStringLiteral("verified") ||
          rec.package.architectureCompatibility ==
              QStringLiteral("unsupported")) {
        return {
            {QStringLiteral("success"), false},
            {QStringLiteral("status"), QStringLiteral("unverified_package")},
            {QStringLiteral("message"),
             QStringLiteral(
                 "Package recommendation is unverified or unsupported for this "
                 "architecture; automatic handoff is disabled.")},
        };
      }
      if (background)
        return m_store.openInBackground(rec.package, confirmed, this,
                                        [this](const QVariantMap &result) {
                                          emit roStoreHandoffFinished(result);
                                        });
      return m_store.open(rec.package, confirmed);
    }
  }

  return {
      {QStringLiteral("success"), false},
      {QStringLiteral("status"), QStringLiteral("not_found")},
      {QStringLiteral("message"),
       QStringLiteral("No matching AI runtime package recommendation found.")},
  };
}

QVariantMap AiRuntimeCenter::selectSentinelModel(const QString &providerId,
                                                 const QString &modelId,
                                                 bool confirmed) {
  const auto res = m_sentinelClient.selectModel(providerId, modelId, confirmed);
  if (res.ok || res.status == QStringLiteral("outcome_unknown")) {
    refreshAsync(true, false);
  }
  return res.toVariantMap();
}

void AiRuntimeCenter::selectSentinelModelAsync(const QString &providerId,
                                               const QString &modelId,
                                               bool confirmed) {
  if (m_sentinelSelectionBusy || m_busy)
    return;
  m_sentinelSelectionBusy = true;
  emit sentinelSelectionBusyChanged();

  auto *watcher = new QFutureWatcher<SentinelActionResult>(this);
  connect(watcher, &QFutureWatcher<SentinelActionResult>::finished, this,
          [this, watcher]() {
            const auto result = watcher->result();
            watcher->deleteLater();
            if (result.ok || result.status == QStringLiteral("outcome_unknown"))
              refreshAsync(true, false);
            m_sentinelSelectionBusy = false;
            emit sentinelSelectionBusyChanged();
            emit sentinelSelectionFinished(result.toVariantMap());
          });
  watcher->setFuture(QtConcurrent::run(
      [hooks = m_sentinelClientHooks, providerId, modelId, confirmed]() {
        SentinelClient client;
        client.setHooks(hooks);
        return client.selectModel(providerId, modelId, confirmed);
      }));
}

QVariantMap AiRuntimeCenter::pullSentinelModel(const QString &modelId,
                                               bool confirmed) {
  const auto res = m_sentinelClient.pullOllamaModel(modelId, confirmed);
  if (res.ok || res.status == QStringLiteral("outcome_unknown")) {
    refreshAsync(true, false);
  }
  return res.toVariantMap();
}

QVariantMap AiRuntimeCenter::cancelSentinelModelOperation(bool confirmed) {
  const auto res = m_sentinelClient.cancelOllamaPull(confirmed);
  if (res.ok || res.status == QStringLiteral("outcome_unknown")) {
    refreshAsync(true, false);
  }
  return res.toVariantMap();
}

QVariantMap AiRuntimeCenter::removeSentinelModel(const QString &modelId,
                                                 bool confirmed) {
  const auto res = m_sentinelClient.removeOllamaModel(modelId, confirmed);
  if (res.ok || res.status == QStringLiteral("outcome_unknown")) {
    refreshAsync(true, false);
  }
  return res.toVariantMap();
}

QVariantMap AiRuntimeCenter::launchSentinelApp(bool confirmed) const {
  return m_sentinelClient.launchSentinelApp(confirmed).toVariantMap();
}

} // namespace RoControl
