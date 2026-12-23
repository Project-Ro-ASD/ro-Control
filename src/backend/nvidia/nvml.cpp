#include "nvml.h"

#include <QDir>
#include <QFile>
#include <QLibrary>
#include <algorithm>
#include <cstdlib>
#include <unistd.h>
#include <utility>

namespace {

// The parts of NVIDIA's nvml.h that are used here.
using Device = void *;
constexpr int kSuccess = 0;
constexpr int kNotSupported = 3;
constexpr int kNoPermission = 4;
constexpr int kFunctionNotFound = 13;
constexpr unsigned int kManualFanPolicy = 1;
constexpr int kGraphicsClock = 0;
constexpr int kMemoryClock = 2;
constexpr int kMaximumPerformanceState = 0;
constexpr int kGpuTemperature = 0;
constexpr unsigned int kUuidBufferSize = 96;

struct TemperatureInfo {
  unsigned int version;
  int sensor;
  int temperatureC;
};

struct FanSpeedInfo {
  unsigned int version;
  unsigned int fan;
  unsigned int speed;
};

struct ClockOffsetInfo {
  unsigned int version;
  int clock;
  int performanceState;
  int offsetMHz;
  int minMHz;
  int maxMHz;
};

template <typename Struct> constexpr unsigned int structVersion() {
  return static_cast<unsigned int>(sizeof(Struct)) | (1U << 24U);
}

ClockOffsetInfo clockOffsetQuestion(int clock) {
  return {structVersion<ClockOffsetInfo>(),
          clock,
          kMaximumPerformanceState,
          0,
          0,
          0};
}

QString overrideLibraryPath() {
  // As with commands, the service that runs as root never honors an override.
  return ::geteuid() == 0
             ? QString()
             : qEnvironmentVariable("RO_CONTROL_NVML_LIBRARY").trimmed();
}

bool driverLoaded() {
  const QString overridePath = overrideLibraryPath();
  return QFile::exists(overridePath.isEmpty()
                           ? QStringLiteral("/proc/driver/nvidia/version")
                           : overridePath);
}

bool everyCardSleeps() {
  const QDir driver(QStringLiteral("/sys/bus/pci/drivers/nvidia"));
  const QStringList cards =
      driver.entryList({QStringLiteral("*:*:*")}, QDir::Dirs);
  return !cards.isEmpty() &&
         std::all_of(cards.begin(), cards.end(), [&](const QString &card) {
           QFile status(driver.filePath(card) +
                        QStringLiteral("/power/runtime_status"));
           return status.open(QIODevice::ReadOnly) &&
                  status.readAll().trimmed() == "suspended";
         });
}

} // namespace

struct NvmlGpu::Library {
  static std::shared_ptr<const Library> open(bool wakeCard = false) {
    if (wakeCard ? !driverLoaded() : !reachable()) {
      return nullptr;
    }
    auto library = std::make_shared<Library>();
    return library->load() ? library : nullptr;
  }

  ~Library() {
    if (initialized) {
      shutdown();
    }
    // A QLibrary does not do this by itself. The real one takes about 20 MB.
    file.unload();
  }

  bool load() {
    const QString overridePath = overrideLibraryPath();
    if (overridePath.isEmpty()) {
      file.setFileNameAndVersion(QStringLiteral("nvidia-ml"), 1);
    } else {
      file.setFileName(overridePath);
    }
    resolve(init, "nvmlInit_v2");
    resolve(shutdown, "nvmlShutdown");
    resolve(errorString, "nvmlErrorString");
    resolve(deviceCount, "nvmlDeviceGetCount_v2");
    resolve(deviceByIndex, "nvmlDeviceGetHandleByIndex_v2");
    resolve(uuid, "nvmlDeviceGetUUID");
    resolve(temperature, "nvmlDeviceGetTemperatureV");
    resolve(deprecatedTemperature, "nvmlDeviceGetTemperature");
    resolve(fanCount, "nvmlDeviceGetNumFans");
    resolve(fanSpeedRange, "nvmlDeviceGetMinMaxFanSpeed");
    resolve(fanSpeed, "nvmlDeviceGetFanSpeed_v2");
    resolve(targetFanSpeed, "nvmlDeviceGetTargetFanSpeed");
    resolve(fanSpeedRpm, "nvmlDeviceGetFanSpeedRPM");
    resolve(fanPolicy, "nvmlDeviceGetFanControlPolicy_v2");
    resolve(setFanSpeed, "nvmlDeviceSetFanSpeed_v2");
    resolve(setDefaultFanSpeed, "nvmlDeviceSetDefaultFanSpeed_v2");
    resolve(clockOffset, "nvmlDeviceGetClockOffsets");
    resolve(setClockOffset, "nvmlDeviceSetClockOffsets");
    initialized = init && shutdown && errorString && deviceCount &&
                  deviceByIndex && uuid && init() == kSuccess;
    return initialized;
  }

  bool canSetFans() const {
    return fanCount && fanSpeedRange && fanSpeed && fanPolicy && setFanSpeed &&
           setDefaultFanSpeed;
  }

  template <typename Function>
  void resolve(Function &function, const char *symbol) {
    function = reinterpret_cast<Function>(file.resolve(symbol));
  }

  QLibrary file;
  bool initialized = false;
  int (*init)() = nullptr;
  int (*shutdown)() = nullptr;
  const char *(*errorString)(int) = nullptr;
  int (*deviceCount)(unsigned int *) = nullptr;
  int (*deviceByIndex)(unsigned int, Device *) = nullptr;
  int (*uuid)(Device, char *, unsigned int) = nullptr;
  int (*temperature)(Device, TemperatureInfo *) = nullptr;
  int (*deprecatedTemperature)(Device, int, unsigned int *) = nullptr;
  int (*fanCount)(Device, unsigned int *) = nullptr;
  int (*fanSpeedRange)(Device, unsigned int *, unsigned int *) = nullptr;
  int (*fanSpeed)(Device, unsigned int, unsigned int *) = nullptr;
  int (*targetFanSpeed)(Device, unsigned int, unsigned int *) = nullptr;
  int (*fanSpeedRpm)(Device, FanSpeedInfo *) = nullptr;
  int (*fanPolicy)(Device, unsigned int, unsigned int *) = nullptr;
  int (*setFanSpeed)(Device, unsigned int, unsigned int) = nullptr;
  int (*setDefaultFanSpeed)(Device, unsigned int) = nullptr;
  int (*clockOffset)(Device, ClockOffsetInfo *) = nullptr;
  int (*setClockOffset)(Device, ClockOffsetInfo *) = nullptr;
};

bool NvmlGpu::reachable() {
  return driverLoaded() &&
         (!overrideLibraryPath().isEmpty() || !everyCardSleeps());
}

std::unique_ptr<NvmlGpu> NvmlGpu::withSettableFans(bool *driverAnswered) {
  const auto library = Library::open();
  unsigned int count = 0;
  const bool answered = library && library->deviceCount(&count) == kSuccess;
  if (driverAnswered) {
    *driverAnswered = answered;
  }
  if (!answered || !library->canSetFans()) {
    return nullptr;
  }
  for (unsigned int index = 0; index < count; ++index) {
    Device device = nullptr;
    unsigned int fans = 0;
    unsigned int min = 0;
    unsigned int max = 0;
    // Most laptops answer with no fan at all: their firmware runs the fans.
    if (library->deviceByIndex(index, &device) != kSuccess ||
        library->fanCount(device, &fans) != kSuccess || fans == 0 ||
        library->fanSpeedRange(device, &min, &max) != kSuccess || max == 0 ||
        min > max) {
      continue;
    }
    std::unique_ptr<NvmlGpu> gpu(
        new NvmlGpu(library, static_cast<int>(index), device));
    gpu->m_fanCount = static_cast<int>(fans);
    gpu->m_fanSpeedRange = {static_cast<int>(min), static_cast<int>(max)};
    return gpu;
  }
  return nullptr;
}

std::unique_ptr<NvmlGpu> NvmlGpu::at(int index, bool wakeCard) {
  const auto library = Library::open(wakeCard);
  Device device = nullptr;
  if (index < 0 || !library ||
      library->deviceByIndex(static_cast<unsigned int>(index), &device) !=
          kSuccess) {
    return nullptr;
  }
  return std::unique_ptr<NvmlGpu>(new NvmlGpu(library, index, device));
}

NvmlGpu::NvmlGpu(std::shared_ptr<const Library> library, int index,
                 void *device)
    : m_library(std::move(library)), m_index(index), m_device(device) {}

NvmlGpu::~NvmlGpu() = default;

QString NvmlGpu::uuid() const {
  char buffer[kUuidBufferSize] = {};
  return m_library->uuid(m_device, buffer, kUuidBufferSize) == kSuccess
             ? QString::fromLatin1(buffer)
             : QString();
}

std::optional<int> NvmlGpu::temperatureC() const {
  TemperatureInfo info{structVersion<TemperatureInfo>(), kGpuTemperature, 0};
  if (m_library->temperature &&
      m_library->temperature(m_device, &info) == kSuccess &&
      info.temperatureC > 0) {
    return info.temperatureC;
  }
  // Older drivers only have this function, newer ones may drop it.
  unsigned int temperature = 0;
  if (m_library->deprecatedTemperature &&
      m_library->deprecatedTemperature(m_device, kGpuTemperature,
                                       &temperature) == kSuccess &&
      temperature > 0) {
    return static_cast<int>(temperature);
  }
  return std::nullopt;
}

std::optional<int> NvmlGpu::fanSpeedPercent() const {
  unsigned int percent = 0;
  if (m_fanCount == 0 ||
      m_library->fanSpeed(m_device, 0, &percent) != kSuccess) {
    return std::nullopt;
  }
  return static_cast<int>(percent);
}

std::optional<int> NvmlGpu::targetFanSpeedPercent() const {
  unsigned int percent = 0;
  if (m_fanCount == 0 || !m_library->targetFanSpeed ||
      m_library->targetFanSpeed(m_device, 0, &percent) != kSuccess) {
    return std::nullopt;
  }
  return static_cast<int>(percent);
}

std::optional<int> NvmlGpu::fanSpeedRpm() const {
  FanSpeedInfo info{structVersion<FanSpeedInfo>(), 0, 0};
  if (m_fanCount == 0 || !m_library->fanSpeedRpm ||
      m_library->fanSpeedRpm(m_device, &info) != kSuccess) {
    return std::nullopt;
  }
  return static_cast<int>(info.speed);
}

std::optional<bool> NvmlGpu::hasFixedFanSpeed() const {
  for (int fan = 0; fan < m_fanCount; ++fan) {
    unsigned int policy = 0;
    if (m_library->fanPolicy(m_device, static_cast<unsigned int>(fan),
                             &policy) != kSuccess) {
      return std::nullopt;
    }
    if (policy == kManualFanPolicy) {
      return true;
    }
  }
  return m_fanCount > 0 ? std::optional<bool>(false) : std::nullopt;
}

bool NvmlGpu::holdsFanSpeed(int percent) const {
  constexpr int kRoundingPercent = 2;
  const int expected =
      std::clamp(percent, m_fanSpeedRange.min, m_fanSpeedRange.max);
  for (unsigned int fan = 0; fan < static_cast<unsigned int>(m_fanCount);
       ++fan) {
    unsigned int policy = kManualFanPolicy;
    if (m_library->fanPolicy(m_device, fan, &policy) == kSuccess &&
        policy != kManualFanPolicy) {
      return false;
    }
    unsigned int target = 0;
    if (m_library->targetFanSpeed &&
        m_library->targetFanSpeed(m_device, fan, &target) == kSuccess &&
        std::abs(static_cast<int>(target) - expected) > kRoundingPercent) {
      return false;
    }
  }
  return true;
}

bool NvmlGpu::succeeded(int code) {
  m_lastCode = code;
  return code == kSuccess;
}

template <typename Setter> bool NvmlGpu::setEveryFan(Setter setter) {
  // One fan that fails must not keep the others at their old setting: at the
  // critical temperature each of them counts.
  int firstError = m_fanCount > 0 ? kSuccess : kNotSupported;
  for (int fan = 0; fan < m_fanCount; ++fan) {
    const int code = setter(static_cast<unsigned int>(fan));
    if (firstError == kSuccess) {
      firstError = code;
    }
  }
  return succeeded(firstError);
}

bool NvmlGpu::setFanSpeed(int percent) {
  const auto speed = static_cast<unsigned int>(
      std::clamp(percent, m_fanSpeedRange.min, m_fanSpeedRange.max));
  return setEveryFan([&](unsigned int fan) {
    return m_library->setFanSpeed(m_device, fan, speed);
  });
}

bool NvmlGpu::restoreAutomaticFans() {
  return setEveryFan([&](unsigned int fan) {
    return m_library->setDefaultFanSpeed(m_device, fan);
  });
}

std::optional<NvmlGpu::ClockOffsets> NvmlGpu::clockOffsets() const {
  if (!m_library->clockOffset || !m_library->setClockOffset) {
    return std::nullopt;
  }
  ClockOffsetInfo core = clockOffsetQuestion(kGraphicsClock);
  ClockOffsetInfo memory = clockOffsetQuestion(kMemoryClock);
  if (m_library->clockOffset(m_device, &core) != kSuccess ||
      m_library->clockOffset(m_device, &memory) != kSuccess) {
    return std::nullopt;
  }
  return ClockOffsets{core.offsetMHz,
                      memory.offsetMHz,
                      {core.minMHz, core.maxMHz},
                      {memory.minMHz, memory.maxMHz}};
}

bool NvmlGpu::setClockOffsets(const ClockOffsets &offsets) {
  if (!m_library->clockOffset || !m_library->setClockOffset) {
    return succeeded(kFunctionNotFound);
  }
  ClockOffsetInfo core = clockOffsetQuestion(kGraphicsClock);
  ClockOffsetInfo memory = clockOffsetQuestion(kMemoryClock);
  if (!succeeded(m_library->clockOffset(m_device, &core)) ||
      !succeeded(m_library->clockOffset(m_device, &memory))) {
    return false;
  }
  const int formerCoreMHz = core.offsetMHz;
  core.offsetMHz = std::clamp(offsets.coreMHz, core.minMHz, core.maxMHz);
  memory.offsetMHz =
      std::clamp(offsets.memoryMHz, memory.minMHz, memory.maxMHz);
  if (!succeeded(m_library->setClockOffset(m_device, &core))) {
    return false;
  }
  if (!succeeded(m_library->setClockOffset(m_device, &memory))) {
    // Half of a refused change must not stay on the card.
    core.offsetMHz = formerCoreMHz;
    m_library->setClockOffset(m_device, &core);
    return false;
  }
  return true;
}

QString NvmlGpu::errorText() const {
  return QString::fromLatin1(m_library->errorString(m_lastCode));
}

bool NvmlGpu::accessDenied() const { return m_lastCode == kNoPermission; }

bool NvmlGpu::notSupported() const { return m_lastCode == kNotSupported; }
