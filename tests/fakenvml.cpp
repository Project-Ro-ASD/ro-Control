// Stands in for the NVIDIA driver's library. The cards live in an INI file, so
// that like real ones they keep a fan speed after the process that set it.
//
//   cards=1               Number of cards.
//   writes=0              Counts the fan writes.
//   [errors]              <function>=<code> makes a function fail; setN and
//                         restoreN do so for a single fan, setMemoryOffset for
//                         one of the two clocks.
//   [card0]               uuid, fans, min, max, rpm, coreOffset, memoryOffset;
//                         speedN and fixedN for every fan. A card without
//                         "temperature" does not report one.

#include <QByteArray>
#include <QSettings>
#include <cstdint>

namespace {

constexpr int kSuccess = 0;
constexpr int kInvalidArgument = 2;
constexpr int kNotSupported = 3;
constexpr int kNoPermission = 4;
constexpr int kMemoryClock = 2;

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

struct State : QSettings {
  State()
      : QSettings(qEnvironmentVariable("FAKE_NVML_STATE"),
                  QSettings::IniFormat) {}

  int number(const QString &key, int fallback = 0) const {
    return value(key, fallback).toInt();
  }
  void read(const QString &key, unsigned int *result, int fallback = 0) const {
    *result = static_cast<unsigned int>(number(key, fallback));
  }
  void countWrite() {
    setValue(QStringLiteral("writes"), number(QStringLiteral("writes")) + 1);
  }
};

QString key(void *card, const char *name) {
  return QStringLiteral("card%1/%2")
      .arg(reinterpret_cast<std::uintptr_t>(card) - 1)
      .arg(QLatin1String(name));
}

QString key(void *card, const char *name, unsigned int fan) {
  return key(card, name) + QString::number(fan);
}

QString offsetKey(void *card, int clock) {
  return key(card, clock == kMemoryClock ? "memoryOffset" : "coreOffset");
}

} // namespace

#define FAIL_IF_ASKED()                                                        \
  if (const int error =                                                        \
          State().number(QStringLiteral("errors/") + QLatin1String(__func__))) \
  return error

extern "C" {

Q_DECL_EXPORT int nvmlInit_v2() {
  FAIL_IF_ASKED();
  return kSuccess;
}

Q_DECL_EXPORT int nvmlShutdown() { return kSuccess; }

Q_DECL_EXPORT const char *nvmlErrorString(int code) {
  return code == kNoPermission   ? "Insufficient Permissions"
         : code == kNotSupported ? "Not Supported"
                                 : "Unknown Error";
}

Q_DECL_EXPORT int nvmlDeviceGetCount_v2(unsigned int *count) {
  FAIL_IF_ASKED();
  State().read(QStringLiteral("cards"), count);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetHandleByIndex_v2(unsigned int index,
                                                void **card) {
  if (static_cast<int>(index) >= State().number(QStringLiteral("cards"))) {
    return kInvalidArgument;
  }
  *card = reinterpret_cast<void *>(static_cast<std::uintptr_t>(index) + 1);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetUUID(void *card, char *buffer,
                                    unsigned int size) {
  const QByteArray uuid = State().value(key(card, "uuid")).toByteArray();
  qstrncpy(buffer, uuid.constData(), size);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetNumFans(void *card, unsigned int *count) {
  FAIL_IF_ASKED();
  State().read(key(card, "fans"), count);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetMinMaxFanSpeed(void *card, unsigned int *min,
                                              unsigned int *max) {
  FAIL_IF_ASKED();
  State().read(key(card, "min"), min, 30);
  State().read(key(card, "max"), max, 100);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetFanSpeed_v2(void *card, unsigned int fan,
                                           unsigned int *speed) {
  FAIL_IF_ASKED();
  State().read(key(card, "speed", fan), speed);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetTemperatureV(void *card, TemperatureInfo *info) {
  FAIL_IF_ASKED();
  info->temperatureC = State().number(key(card, "temperature"));
  return info->temperatureC > 0 ? kSuccess : kNotSupported;
}

Q_DECL_EXPORT int nvmlDeviceGetTemperature(void *card, int /* sensor */,
                                           unsigned int *temperature) {
  FAIL_IF_ASKED();
  State().read(key(card, "temperature"), temperature);
  return *temperature > 0 ? kSuccess : kNotSupported;
}

Q_DECL_EXPORT int nvmlDeviceGetTargetFanSpeed(void *card, unsigned int fan,
                                              unsigned int *speed) {
  FAIL_IF_ASKED();
  State().read(key(card, "speed", fan), speed);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetFanSpeedRPM(void *card, FanSpeedInfo *info) {
  FAIL_IF_ASKED();
  State().read(key(card, "rpm"), &info->speed);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetFanControlPolicy_v2(void *card, unsigned int fan,
                                                   unsigned int *policy) {
  FAIL_IF_ASKED();
  State().read(key(card, "fixed", fan), policy);
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceSetFanSpeed_v2(void *card, unsigned int fan,
                                           unsigned int speed) {
  FAIL_IF_ASKED();
  State state;
  if (const int error = state.number(QStringLiteral("errors/set%1").arg(fan))) {
    return error;
  }
  const int requested = static_cast<int>(speed);
  if (static_cast<int>(fan) >= state.number(key(card, "fans")) ||
      requested < state.number(key(card, "min"), 30) ||
      requested > state.number(key(card, "max"), 100)) {
    return kInvalidArgument;
  }
  state.setValue(key(card, "fixed", fan), 1);
  state.setValue(key(card, "speed", fan), requested);
  state.countWrite();
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceSetDefaultFanSpeed_v2(void *card,
                                                  unsigned int fan) {
  State state;
  if (const int error =
          state.number(QStringLiteral("errors/restore%1").arg(fan))) {
    return error;
  }
  state.setValue(key(card, "fixed", fan), 0);
  state.countWrite();
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceGetClockOffsets(void *card, ClockOffsetInfo *info) {
  FAIL_IF_ASKED();
  const bool memory = info->clock == kMemoryClock;
  info->offsetMHz = State().number(offsetKey(card, info->clock));
  info->minMHz = memory ? -1000 : -300;
  info->maxMHz = memory ? 3000 : 300;
  return kSuccess;
}

Q_DECL_EXPORT int nvmlDeviceSetClockOffsets(void *card, ClockOffsetInfo *info) {
  FAIL_IF_ASKED();
  State state;
  const int memoryError =
      state.number(QStringLiteral("errors/setMemoryOffset"));
  if (memoryError && info->clock == kMemoryClock) {
    return memoryError;
  }
  state.setValue(offsetKey(card, info->clock), info->offsetMHz);
  return kSuccess;
}

} // extern "C"
