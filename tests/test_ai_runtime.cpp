#include <QJsonArray>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QtTest>

#include "backend/ai/airuntimecenter.h"
#include "cli/cli.h"

using namespace RoControl;

namespace {

const AiRuntimeStatus *findRuntime(const AiRuntimeSnapshot &snap,
                                   const QString &id) {
  for (const auto &rt : snap.runtimes) {
    if (rt.id == id) {
      return &rt;
    }
  }
  return nullptr;
}

HardwareProbe::SystemPlatformInfo fedoraPlatform(const QString &version,
                                                 const QString &arch) {
  HardwareProbe::SystemPlatformInfo p;
  p.osPrettyName = QStringLiteral("Fedora Linux %1").arg(version);
  p.distroId = QStringLiteral("fedora");
  p.distroVersion = version;
  p.architecture = arch;
  p.kernelRelease = QStringLiteral("6.19.13-105.fc%1.%2").arg(version, arch);
  return p;
}

AiCpuCapability x86Cpu() {
  AiCpuCapability c;
  c.architecture = QStringLiteral("x86_64");
  c.modelName = QStringLiteral("AMD Ryzen 9 7950X");
  c.physicalCores = 16;
  c.logicalThreads = 32;
  c.instructionSets = {QStringLiteral("avx"), QStringLiteral("avx2"),
                       QStringLiteral("fma"), QStringLiteral("avx512f")};
  c.isaVerified = true;
  c.dataSource = QStringLiteral("fixture");
  c.measurementValid = true;
  return c;
}

AiMemoryCapability mem32GiB() {
  AiMemoryCapability m;
  m.totalRamMiB = 32768;
  m.availableRamMiB = 24576;
  m.usedRamMiB = 8192;
  m.valid = true;
  m.dataSource = QStringLiteral("fixture");
  return m;
}

HardwareProbe::GpuHardwareIdentity
makeGpu(const QString &pci, const QString &vendor, const QString &model,
        const QString &gpuClass, const QString &driver,
        const QString &powerStatus = QStringLiteral("active")) {
  HardwareProbe::GpuHardwareIdentity g;
  g.hardwareId = QStringLiteral("pci:") + pci;
  g.pciSlot = pci;
  g.vendor = vendor;
  g.model = model;
  g.gpuClass = gpuClass;
  g.integrated = (gpuClass == QStringLiteral("integrated"));
  g.isPci = true;
  g.driver = driver;
  g.kernelModule = driver;
  g.runtimePowerStatus = powerStatus;
  return g;
}

AiRuntimeProbeHooks
baseEmptyHooks(const QString &arch = QStringLiteral("x86_64")) {
  AiRuntimeProbeHooks hooks;
  hooks.queryPlatform = [arch](bool) {
    return fedoraPlatform(QStringLiteral("44"), arch);
  };
  hooks.queryCpu = []() { return x86Cpu(); };
  hooks.queryMemory = []() { return mem32GiB(); };
  hooks.queryGpus = [](bool) {
    return QList<HardwareProbe::GpuHardwareIdentity>{};
  };
  hooks.probeCuda = [](const auto &, bool) { return NvidiaCudaProbeData{}; };
  hooks.probeRocm = [](const auto &, bool) { return AmdRocmProbeData{}; };
  hooks.probeIntel = [](const auto &, bool) { return IntelAiProbeData{}; };
  hooks.probeVulkan = [](const auto &, bool) {
    return VulkanComputeProbeData{};
  };
  hooks.queryRpm = [](const QStringList &, bool) {
    HardwareProbe::RpmPackageSnapshot s;
    s.rpmAvailable = true;
    return s;
  };
  hooks.detectSentinel = []() {
    SentinelIntegrationStatus s;
    s.installed = false;
    s.connectionState = QStringLiteral("not_installed");
    s.supportedLocalEngines = {QStringLiteral("ollama"),
                               QStringLiteral("llama-cpp-server"),
                               QStringLiteral("lm-studio")};
    return s;
  };
  hooks.nowUtcMs = []() { return qint64{1700000000000LL}; };
  return hooks;
}

} // namespace

class TestAiRuntime : public QObject {
  Q_OBJECT

private slots:
  void testCpuIsaParsingX86AndArm() {
    const QString x86Info = QStringLiteral(
        "processor\t: 0\n"
        "flags\t\t: fpu vme sse4_2 avx avx2 fma f16c avx512f avx512_vnni\n");
    const QStringList x86Flags = AiRuntimeCenter::parseCpuInstructionSets(
        x86Info, QStringLiteral("x86_64"));
    QVERIFY(x86Flags.contains(QStringLiteral("avx2")));
    QVERIFY(x86Flags.contains(QStringLiteral("fma")));
    QVERIFY(x86Flags.contains(QStringLiteral("avx512f")));
    QVERIFY(x86Flags.contains(QStringLiteral("avx512_vnni")));

    const QString armInfo =
        QStringLiteral("processor\t: 0\n"
                       "Features\t: fp asimd fphp asimddp i8mm bf16\n");
    const QStringList armFlags = AiRuntimeCenter::parseCpuInstructionSets(
        armInfo, QStringLiteral("aarch64"));
    QVERIFY(armFlags.contains(QStringLiteral("neon")));
    QVERIFY(armFlags.contains(QStringLiteral("fp16")));
    QVERIFY(armFlags.contains(QStringLiteral("dotprod")));
    QVERIFY(armFlags.contains(QStringLiteral("i8mm")));
    QVERIFY(armFlags.contains(QStringLiteral("bf16")));

    QCOMPARE(AiRuntimeCenter::parseAmdGfxTargetVersion(110000),
             QStringLiteral("gfx1100"));
    QCOMPARE(AiRuntimeCenter::parseAmdGfxTargetVersion(100300),
             QStringLiteral("gfx1030"));
  }

  void testCudaDriverApiVsToolkitDistinction() {
    auto hooks = baseEmptyHooks();
    hooks.queryGpus = [](bool) {
      return QList<HardwareProbe::GpuHardwareIdentity>{
          makeGpu(QStringLiteral("0000:01:00.0"), QStringLiteral("NVIDIA"),
                  QStringLiteral("GeForce RTX 4070"),
                  QStringLiteral("discrete"), QStringLiteral("nvidia"))};
    };
    hooks.probeCuda = [](const auto &, bool) {
      NvidiaCudaProbeData d;
      d.nvidiaSmiAvailable = true;
      d.nvidiaSmiQueried = true;
      d.nvidiaSmiSucceeded = true;
      d.driverVersion = QStringLiteral("570.124");
      d.reportedCudaDriverApiVersion = QStringLiteral("12.8");
      d.computeCapByPci.insert(QStringLiteral("0000:01:00.0"),
                               QStringLiteral("8.9"));
      d.vramTotalMiBByPci.insert(QStringLiteral("0000:01:00.0"), 12288);
      d.vramFreeMiBByPci.insert(QStringLiteral("0000:01:00.0"), 11800);
      d.libCudaPresent = true;
      d.libCudaRtPresent = false;
      d.nvccPresent = false; // Toolkit NOT installed despite nvidia-smi 12.8!
      d.nvidiaCtlPresent = true;
      d.nvidiaCtlAccessible = true;
      return d;
    };

    AiRuntimeCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true, false);

    const auto *cuda = findRuntime(snap, QStringLiteral("cuda"));
    QVERIFY(cuda != nullptr);
    QCOMPARE(cuda->status, QStringLiteral("available"));
    QCOMPARE(cuda->inferenceVerification, QStringLiteral("not_verified"));
    QCOMPARE(cuda->driverApiVersion, QStringLiteral("12.8"));
    QVERIFY(cuda->driverApiAvailable);
    QVERIFY(!cuda->toolkitInstalled);
    QVERIFY(cuda->toolkitVersion.isEmpty());
    QCOMPARE(cuda->sentinelCompatibility,
             QStringLiteral("indirect_via_engine"));
    QCOMPARE(snap.gpus.size(), 1);
    QCOMPARE(snap.gpus.first().architecture, QStringLiteral("sm_89"));
    QCOMPARE(snap.gpus.first().dedicatedVramTotalMiB, 12288);
    QCOMPARE(snap.gpus.first().dedicatedVramAvailableMiB, 11800);
  }

  void testCudaNouveauAndPermissionsAndNoGpuToolkit() {
    // 1. NVIDIA GPU on nouveau -> dependencies_missing
    {
      auto hooks = baseEmptyHooks();
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:01:00.0"), QStringLiteral("NVIDIA"),
                    QStringLiteral("GeForce RTX 3060"),
                    QStringLiteral("discrete"), QStringLiteral("nouveau"))};
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *cuda = findRuntime(snap, QStringLiteral("cuda"));
      QVERIFY(cuda != nullptr);
      QCOMPARE(cuda->status, QStringLiteral("dependencies_missing"));
      QVERIFY(cuda->missingComponents.contains(
          QStringLiteral("nvidia-kernel-driver")));
    }

    // 2. /dev/nvidiactl inaccessible -> permission_required
    {
      auto hooks = baseEmptyHooks();
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:01:00.0"), QStringLiteral("NVIDIA"),
                    QStringLiteral("GeForce RTX 4070"),
                    QStringLiteral("discrete"), QStringLiteral("nvidia"))};
      };
      hooks.probeCuda = [](const auto &, bool) {
        NvidiaCudaProbeData d;
        d.libCudaPresent = true;
        d.nvidiaCtlPresent = true;
        d.nvidiaCtlAccessible = false;
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *cuda = findRuntime(snap, QStringLiteral("cuda"));
      QVERIFY(cuda != nullptr);
      QCOMPARE(cuda->status, QStringLiteral("permission_required"));
      QCOMPARE(cuda->userAccessState, QStringLiteral("permission_required"));
    }

    // 3. CUDA toolkit installed without NVIDIA GPU -> hardware_unsupported
    {
      auto hooks = baseEmptyHooks();
      hooks.probeCuda = [](const auto &, bool) {
        NvidiaCudaProbeData d;
        d.nvccPresent = true;
        d.nvccVersion = QStringLiteral("12.6");
        d.libCudaPresent = true;
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *cuda = findRuntime(snap, QStringLiteral("cuda"));
      QVERIFY(cuda != nullptr);
      QCOMPARE(cuda->status, QStringLiteral("hardware_unsupported"));
      QCOMPARE(cuda->installationState, QStringLiteral("installed"));
      QCOMPARE(cuda->hardwareEligibility,
               QStringLiteral("no_matching_hardware"));
    }
  }

  void testRocmVerifiedPermissionAndUnknownArch() {
    // 1. Verified ROCm on gfx1100
    {
      auto hooks = baseEmptyHooks();
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:03:00.0"), QStringLiteral("AMD"),
                    QStringLiteral("Radeon RX 7900 XTX"),
                    QStringLiteral("discrete"), QStringLiteral("amdgpu"))};
      };
      hooks.probeRocm = [](const auto &, bool) {
        AmdRocmProbeData d;
        d.kfdDevicePresent = true;
        d.kfdDeviceAccessible = true;
        d.renderNodePresent = true;
        d.renderNodeAccessible = true;
        d.kfdArchByPci.insert(QStringLiteral("0000:03:00.0"),
                              QStringLiteral("gfx1100"));
        d.vramTotalMiBByPci.insert(QStringLiteral("0000:03:00.0"), 24576);
        d.vramUsedMiBByPci.insert(QStringLiteral("0000:03:00.0"), 2048);
        d.libAmdHipPresent = true;
        d.libHsaRuntimePresent = true;
        d.rocminfoPresent = true;
        d.rocminfoQueried = true;
        d.rocminfoSucceeded = true;
        d.rocminfoGpuAgents = {QStringLiteral("gfx1100")};
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *rocm = findRuntime(snap, QStringLiteral("rocm"));
      QVERIFY(rocm != nullptr);
      QCOMPARE(rocm->status, QStringLiteral("available"));
      QCOMPARE(rocm->inferenceVerification, QStringLiteral("not_verified"));
      QCOMPARE(snap.gpus.first().architecture, QStringLiteral("gfx1100"));
      QCOMPARE(snap.gpus.first().dedicatedVramTotalMiB, 24576);
      QCOMPARE(snap.gpus.first().dedicatedVramAvailableMiB, 22528);
    }

    // 2. Installed ROCm libraries on unverified AMD arch ->
    // compatibility_unknown
    {
      auto hooks = baseEmptyHooks();
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:03:00.0"), QStringLiteral("AMD"),
                    QStringLiteral("Radeon Generic"),
                    QStringLiteral("discrete"), QStringLiteral("amdgpu"))};
      };
      hooks.probeRocm = [](const auto &, bool) {
        AmdRocmProbeData d;
        d.kfdDevicePresent = true;
        d.kfdDeviceAccessible = true;
        d.renderNodePresent = true;
        d.renderNodeAccessible = true;
        d.kfdArchByPci.insert(QStringLiteral("0000:03:00.0"),
                              QStringLiteral("gfx1012"));
        d.libAmdHipPresent = true;
        d.libHsaRuntimePresent = true;
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *rocm = findRuntime(snap, QStringLiteral("rocm"));
      QVERIFY(rocm != nullptr);
      QCOMPARE(rocm->status, QStringLiteral("compatibility_unknown"));
      QCOMPARE(rocm->installationState, QStringLiteral("installed"));
    }

    // 3. /dev/kfd permission denied -> permission_required
    {
      auto hooks = baseEmptyHooks();
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:03:00.0"), QStringLiteral("AMD"),
                    QStringLiteral("Radeon RX 7900 XTX"),
                    QStringLiteral("discrete"), QStringLiteral("amdgpu"))};
      };
      hooks.probeRocm = [](const auto &, bool) {
        AmdRocmProbeData d;
        d.kfdDevicePresent = true;
        d.kfdDeviceAccessible = false;
        d.libAmdHipPresent = true;
        d.libHsaRuntimePresent = true;
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *rocm = findRuntime(snap, QStringLiteral("rocm"));
      QVERIFY(rocm != nullptr);
      QCOMPARE(rocm->status, QStringLiteral("permission_required"));
      QCOMPARE(rocm->userAccessState, QStringLiteral("permission_required"));
    }
  }

  void testIntelRuntimesUnsupportedBySentinel() {
    auto hooks = baseEmptyHooks();
    hooks.queryGpus = [](bool) {
      return QList<HardwareProbe::GpuHardwareIdentity>{
          makeGpu(QStringLiteral("0000:00:02.0"), QStringLiteral("Intel"),
                  QStringLiteral("Arc Graphics"), QStringLiteral("integrated"),
                  QStringLiteral("xe"))};
    };
    hooks.probeIntel = [](const auto &, bool) {
      IntelAiProbeData d;
      d.renderNodePresent = true;
      d.renderNodeAccessible = true;
      d.levelZeroLoaderPresent = true;
      d.levelZeroIntelDriverPresent = true;
      d.openVinoLibPresent = true;
      d.openClLoaderPresent = true;
      d.openClIntelIcdPresent = false; // partial
      return d;
    };

    AiRuntimeCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true, false);

    const auto *l0 = findRuntime(snap, QStringLiteral("intel_level_zero"));
    const auto *ov = findRuntime(snap, QStringLiteral("intel_openvino"));
    const auto *ocl = findRuntime(snap, QStringLiteral("intel_opencl"));
    QVERIFY(l0 && ov && ocl);

    // Installed libraries on Intel GPU must NOT be promoted to verified_ready
    // or Sentinel-compatible!
    QCOMPARE(l0->status, QStringLiteral("installed"));
    QCOMPARE(l0->sentinelCompatibility,
             QStringLiteral("unsupported_by_sentinel"));
    QVERIFY(l0->sentinelEngines.isEmpty());

    QCOMPARE(ov->status, QStringLiteral("installed"));
    QCOMPARE(ov->sentinelCompatibility,
             QStringLiteral("unsupported_by_sentinel"));

    QCOMPARE(ocl->status, QStringLiteral("dependencies_missing"));
    QCOMPARE(ocl->installationState, QStringLiteral("partial"));
  }

  void testVulkanAndCpuFallback() {
    // 1. Vulkan loader + ICD without deep vulkaninfo -> installed (never
    // verified_ready)
    {
      auto hooks = baseEmptyHooks();
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:01:00.0"), QStringLiteral("AMD"),
                    QStringLiteral("Radeon RX 6800"),
                    QStringLiteral("discrete"), QStringLiteral("amdgpu"))};
      };
      hooks.probeVulkan = [](const auto &, bool) {
        VulkanComputeProbeData d;
        d.loaderPresent = true;
        d.icdManifests = {
            QStringLiteral("/usr/share/vulkan/icd.d/radeon_icd.json")};
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      const auto *vk = findRuntime(snap, QStringLiteral("vulkan_compute"));
      QVERIFY(vk != nullptr);
      QCOMPARE(vk->status, QStringLiteral("installed"));
      const auto *cpu = findRuntime(snap, QStringLiteral("cpu_fallback"));
      QVERIFY(cpu != nullptr);
      QCOMPARE(cpu->status, QStringLiteral("available"));
      QCOMPARE(cpu->inferenceVerification, QStringLiteral("not_verified"));
      QCOMPARE(cpu->sentinelCompatibility,
               QStringLiteral("supported_fallback"));
    }

    // 2. Vulkan with only software llvmpipe -> hardware_unsupported
    {
      auto hooks = baseEmptyHooks();
      hooks.probeVulkan = [](const auto &, bool) {
        VulkanComputeProbeData d;
        d.loaderPresent = true;
        d.icdManifests = {
            QStringLiteral("/usr/share/vulkan/icd.d/lvp_icd.json")};
        d.vulkaninfoQueried = true;
        d.vulkaninfoSucceeded = true;
        d.physicalDevices = {QStringLiteral("llvmpipe (LLVM 19.1)")};
        d.hardwareComputeDevices = {};
        return d;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, true);
      const auto *vk = findRuntime(snap, QStringLiteral("vulkan_compute"));
      QVERIFY(vk != nullptr);
      QCOMPARE(vk->status, QStringLiteral("hardware_unsupported"));
    }

    // 3. Invalid/missing hardware data -> compatibility_unknown
    {
      auto hooks = baseEmptyHooks();
      hooks.queryCpu = []() {
        AiCpuCapability c;
        c.measurementValid = false;
        return c;
      };
      hooks.queryMemory = []() {
        AiMemoryCapability m;
        m.valid = false;
        return m;
      };
      AiRuntimeCenter center;
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      QVERIFY(!snap.measurementValid);
      const auto *cpu = findRuntime(snap, QStringLiteral("cpu_fallback"));
      QVERIFY(cpu != nullptr);
      QCOMPARE(cpu->status, QStringLiteral("compatibility_unknown"));
    }
  }

  void testMultiGpuHybridSharedMemoryAndSuspendedNoWake() {
    auto hooks = baseEmptyHooks();
    hooks.queryGpus = [](bool) {
      return QList<HardwareProbe::GpuHardwareIdentity>{
          makeGpu(QStringLiteral("0000:00:02.0"), QStringLiteral("Intel"),
                  QStringLiteral("UHD Graphics"), QStringLiteral("integrated"),
                  QStringLiteral("i915"), QStringLiteral("active")),
          makeGpu(QStringLiteral("0000:01:00.0"), QStringLiteral("NVIDIA"),
                  QStringLiteral("RTX 4060 Laptop"), QStringLiteral("discrete"),
                  QStringLiteral("nvidia"), QStringLiteral("suspended"))};
    };
    hooks.probeCuda = [](const auto &, bool deepProbe) {
      NvidiaCudaProbeData d;
      d.libCudaPresent = true;
      d.nvidiaCtlPresent = true;
      d.nvidiaCtlAccessible = true;
      if (!deepProbe) {
        d.nvidiaSmiSkippedSuspended = true;
      } else {
        d.nvidiaSmiQueried = true;
        d.nvidiaSmiSucceeded = true;
        d.computeCapByPci.insert(QStringLiteral("0000:01:00.0"),
                                 QStringLiteral("8.9"));
        d.vramTotalMiBByPci.insert(QStringLiteral("0000:01:00.0"), 8192);
        d.vramFreeMiBByPci.insert(QStringLiteral("0000:01:00.0"), 8000);
      }
      return d;
    };

    AiRuntimeCenter center;
    center.setProbeHooks(hooks);
    const auto snap = center.evaluateSnapshot(true, false);

    QVERIFY(snap.multiGpu);
    QVERIFY(snap.hybridGraphics);
    QVERIFY(!snap.vramPooled);
    QCOMPARE(snap.gpus.size(), 2);

    // Integrated GPU must report shared memory, NOT dedicated VRAM
    QCOMPARE(snap.gpus.at(0).memoryKind, QStringLiteral("shared"));
    QVERIFY(!snap.gpus.at(0).dedicatedVramKnown);
    QCOMPARE(snap.gpus.at(0).dedicatedVramTotalMiB, 0);

    // Suspended discrete GPU should remain "available" (not woken for deep
    // probe)
    const auto *cuda = findRuntime(snap, QStringLiteral("cuda"));
    QVERIFY(cuda != nullptr);
    QCOMPARE(cuda->status, QStringLiteral("available"));
  }

  void testPackageRecommendationsArchAndRoStoreFallback() {
    bool storeLaunched = false;
    RoStoreClient::Adapter adapter;
    adapter.installed = []() { return true; };
    adapter.discover = []() {
      return RoStoreClient::Capabilities{
          RoStoreClient::Result::Unsupported, 0, {}};
    };
    adapter.launch = [&storeLaunched]() {
      storeLaunched = true;
      return true;
    };

    // 1. x86_64 AMD missing rocm-hip -> verified Fedora recommendation +
    // launch_app_only fallback
    {
      auto hooks = baseEmptyHooks(QStringLiteral("x86_64"));
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:03:00.0"), QStringLiteral("AMD"),
                    QStringLiteral("RX 7900 XT"), QStringLiteral("discrete"),
                    QStringLiteral("amdgpu"))};
      };
      hooks.probeRocm = [](const auto &, bool) {
        AmdRocmProbeData d;
        d.kfdDevicePresent = true;
        d.kfdDeviceAccessible = true;
        d.renderNodePresent = true;
        d.renderNodeAccessible = true;
        d.kfdArchByPci.insert(QStringLiteral("0000:03:00.0"),
                              QStringLiteral("gfx1100"));
        d.libAmdHipPresent = false;
        d.libHsaRuntimePresent = false;
        return d;
      };

      AiRuntimeCenter center(nullptr, RoStoreClient(adapter));
      center.setProbeHooks(hooks);
      const auto snap = center.evaluateSnapshot(true, false);
      QVERIFY(!snap.recommendations.isEmpty());

      // Without confirmation -> denied
      const auto denied =
          center.requestPackageHandoff(QStringLiteral("rocm-hip"), false);
      QVERIFY(!denied.value(QStringLiteral("success")).toBool());
      QCOMPARE(denied.value(QStringLiteral("status")).toString(),
               QStringLiteral("confirmation_required"));
      QVERIFY(!storeLaunched);

      // With confirmation -> Ro-Store launch_app_only fallback
      QCOMPARE(snap.roStoreBoundary.status, QStringLiteral("launch_app_only"));
      const auto allowed =
          center.requestPackageHandoff(QStringLiteral("rocm-hip"), true);
      QVERIFY(allowed.value(QStringLiteral("success")).toBool());
      QCOMPARE(allowed.value(QStringLiteral("status")).toString(),
               QStringLiteral("launched"));
      QVERIFY(storeLaunched);
    }

    // 2. aarch64 AMD -> rocm-hip marked architecture unsupported & blocked
    {
      auto hooks = baseEmptyHooks(QStringLiteral("aarch64"));
      hooks.queryGpus = [](bool) {
        return QList<HardwareProbe::GpuHardwareIdentity>{
            makeGpu(QStringLiteral("0000:03:00.0"), QStringLiteral("AMD"),
                    QStringLiteral("RX 7900 XT"), QStringLiteral("discrete"),
                    QStringLiteral("amdgpu"))};
      };
      hooks.probeRocm = [](const auto &, bool) {
        AmdRocmProbeData d;
        d.kfdDevicePresent = true;
        d.kfdDeviceAccessible = true;
        d.libAmdHipPresent = false;
        return d;
      };
      AiRuntimeCenter center(nullptr, RoStoreClient(adapter));
      center.setProbeHooks(hooks);
      center.evaluateSnapshot(true, false);
      const auto blocked =
          center.requestPackageHandoff(QStringLiteral("rocm-hip"), true);
      QVERIFY(!blocked.value(QStringLiteral("success")).toBool());
      QCOMPARE(blocked.value(QStringLiteral("status")).toString(),
               QStringLiteral("unverified_package"));
    }
  }

  void testRoAsdPlatformGetsFedoraPackageRecommendations() {
    const auto rocmRecommendationCompat =
        [](const HardwareProbe::SystemPlatformInfo &platform) {
          RoStoreClient::Adapter adapter;
          adapter.installed = []() { return false; };
          auto hooks = baseEmptyHooks(QStringLiteral("x86_64"));
          hooks.queryPlatform = [platform](bool) { return platform; };
          hooks.queryGpus = [](bool) {
            return QList<HardwareProbe::GpuHardwareIdentity>{
                makeGpu(QStringLiteral("0000:03:00.0"), QStringLiteral("AMD"),
                        QStringLiteral("RX 7900 XT"),
                        QStringLiteral("discrete"), QStringLiteral("amdgpu"))};
          };
          hooks.probeRocm = [](const auto &, bool) {
            AmdRocmProbeData d;
            d.kfdDevicePresent = true;
            d.kfdDeviceAccessible = true;
            d.renderNodePresent = true;
            d.renderNodeAccessible = true;
            d.kfdArchByPci.insert(QStringLiteral("0000:03:00.0"),
                                  QStringLiteral("gfx1100"));
            return d;
          };
          AiRuntimeCenter center(nullptr, RoStoreClient(adapter));
          center.setProbeHooks(hooks);
          const auto snap = center.evaluateSnapshot(true, false);
          for (const auto &rec : snap.recommendations) {
            if (rec.package.packageId == QStringLiteral("rocm-hip"))
              return rec.package.distributionCompatibility;
          }
          return QStringLiteral("missing");
        };

    auto roAsd = fedoraPlatform(QStringLiteral("44"), QStringLiteral("x86_64"));
    roAsd.osPrettyName = QStringLiteral("Ro-ASD 44 Beta");
    roAsd.distroId = QStringLiteral("ro-asd");
    roAsd.distroIdLike = {QStringLiteral("fedora")};
    QCOMPARE(rocmRecommendationCompat(roAsd), QStringLiteral("supported"));

    auto other = roAsd;
    other.osPrettyName = QStringLiteral("Ubuntu 24.04");
    other.distroId = QStringLiteral("ubuntu");
    other.distroIdLike = {QStringLiteral("debian")};
    QVERIFY(rocmRecommendationCompat(other) != QStringLiteral("supported"));
  }

  void testSentinelContractCacheAndAsyncCoalescing() {
    int probeCalls = 0;
    qint64 fakeNow = 1700000000000LL;
    auto hooks = baseEmptyHooks();
    hooks.nowUtcMs = [&fakeNow]() { return fakeNow; };
    hooks.queryCpu = [&probeCalls]() {
      ++probeCalls;
      return x86Cpu();
    };

    AiRuntimeCenter center;
    center.setCacheTtlMs(30000);
    center.setProbeHooks(hooks);

    const auto s1 = center.evaluateSnapshot(false, false);
    QCOMPARE(probeCalls, 1);
    const auto s2 = center.evaluateSnapshot(false, false);
    QCOMPARE(probeCalls, 1); // Served from TTL cache!
    QCOMPARE(s1.capturedAtUtcMs, s2.capturedAtUtcMs);

    fakeNow += 31000;
    center.evaluateSnapshot(false, false);
    QCOMPARE(probeCalls, 2); // Expired TTL triggers refresh

    // Sentinel ROC-AI-002 contract JSON checks
    const QJsonObject contract = center.sentinelContractJson();
    QCOMPARE(contract.value(QStringLiteral("contractId")).toString(),
             QStringLiteral("ro-control.ai-capabilities.v1"));
    QCOMPARE(contract.value(QStringLiteral("readOnly")).toBool(), true);
    QCOMPARE(contract.value(QStringLiteral("vramPooled")).toBool(), false);
    QVERIFY(contract.contains(QStringLiteral("cpu")));
    QVERIFY(contract.contains(QStringLiteral("memory")));
    QVERIFY(contract.contains(QStringLiteral("gpus")));
    QVERIFY(contract.contains(QStringLiteral("runtimes")));
    QVERIFY(contract.contains(QStringLiteral("sentinelConnection")));

    // Async coalescing check
    QSignalSpy doneSpy(&center, &AiRuntimeCenter::snapshotChanged);
    center.refreshAsync(true, false);
    center.refreshAsync(false, false); // coalesced while busy
    QVERIFY(doneSpy.wait(5000));
    QVERIFY(!center.busy());
  }

  void testCliAndQmlCompatibility() {
    const auto aiTextCmd = RoControlCli::parseArguments(
        {QStringLiteral("ro-control"), QStringLiteral("ai")},
        QStringLiteral("ro-control"), QStringLiteral("1.3.5"),
        QStringLiteral("test"));
    QCOMPARE(aiTextCmd.action, RoControlCli::CommandAction::PrintAiStatusText);

    const auto aiJsonCmd = RoControlCli::parseArguments(
        {QStringLiteral("ro-control"), QStringLiteral("ai"),
         QStringLiteral("--json")},
        QStringLiteral("ro-control"), QStringLiteral("1.3.5"),
        QStringLiteral("test"));
    QCOMPARE(aiJsonCmd.action, RoControlCli::CommandAction::PrintAiStatusJson);

    RoControlCli::DiagnosticsSnapshot diag;
    AiRuntimeCenter center;
    center.setProbeHooks(baseEmptyHooks());
    diag.aiRuntime = center.evaluateSnapshot(true, false).toJson();
    const QJsonObject diagJson =
        RoControlCli::renderDiagnosticsJsonObject(diag);
    QVERIFY(diagJson.contains(QStringLiteral("aiRuntime")));

    const QString renderedText =
        RoControlCli::renderAiStatusText(diag.aiRuntime);
    QVERIFY(
        renderedText.contains(QStringLiteral("Local AI Hardware & Runtimes")));
    QVERIFY(renderedText.contains(QStringLiteral("cpu_fallback")));

    // Load AiRuntimePage.qml directly to verify syntax & bindings
    QQmlEngine engine;
    const QString qmlPath = QStringLiteral(RO_CONTROL_SOURCE_DIR) +
                            QStringLiteral("/src/qml/pages/AiRuntimePage.qml");
    QQmlComponent comp(&engine, QUrl::fromLocalFile(qmlPath));
    QVERIFY2(comp.status() == QQmlComponent::Ready,
             qPrintable(comp.errorString()));
  }
};

QTEST_MAIN(TestAiRuntime)
#include "test_ai_runtime.moc"
