#pragma once

#include <QString>
#include <memory>
#include <optional>

// One NVIDIA card, reached through the driver's own library (NVML). It needs no
// display, so the system service can use it. The library is loaded at run time
// because the driver may not be installed.
class NvmlGpu {
public:
  struct Range {
    int min = 0;
    int max = 0;
    bool operator==(const Range &) const = default;
  };
  struct ClockOffsets {
    int coreMHz = 0;
    int memoryMHz = 0;
    // What the card accepts; only filled in by clockOffsets().
    Range coreRange = {};
    Range memoryRange = {};
  };

  // False while the driver is not loaded or every card sleeps. A laptop card
  // would wake up to answer, so nothing below is worth asking then.
  static bool reachable();
  // The first card whose fan speed can be set, or nullptr. driverAnswered tells
  // "no such card" apart from "the driver could not be asked".
  static std::unique_ptr<NvmlGpu>
  withSettableFans(bool *driverAnswered = nullptr);
  // A change that someone asked for may wake a sleeping card.
  static std::unique_ptr<NvmlGpu> at(int index, bool wakeCard = false);

  ~NvmlGpu();
  NvmlGpu(const NvmlGpu &) = delete;
  NvmlGpu &operator=(const NvmlGpu &) = delete;

  int index() const { return m_index; }
  QString uuid() const;

  int fanCount() const { return m_fanCount; }
  Range fanSpeedRange() const { return m_fanSpeedRange; }
  std::optional<int> temperatureC() const;
  std::optional<int> fanSpeedPercent() const;
  std::optional<int> targetFanSpeedPercent() const;
  std::optional<int> fanSpeedRpm() const;
  // False while the card follows its own temperature curve.
  std::optional<bool> hasFixedFanSpeed() const;
  // False once a fan is known to have left the speed of setFanSpeed(percent).
  bool holdsFanSpeed(int percent) const;

  // Sets every fan, within fanSpeedRange(). The card keeps this speed whatever
  // its temperature, even after this process has ended, until
  // restoreAutomaticFans() is called.
  bool setFanSpeed(int percent);
  bool restoreAutomaticFans();

  std::optional<ClockOffsets> clockOffsets() const;
  bool setClockOffsets(const ClockOffsets &offsets);

  // About the last call that changes the card.
  QString errorText() const;
  bool accessDenied() const;
  bool notSupported() const;

private:
  struct Library;

  NvmlGpu(std::shared_ptr<const Library> library, int index, void *device);
  bool succeeded(int code);
  template <typename Setter> bool setEveryFan(Setter setter);

  std::shared_ptr<const Library> m_library;
  int m_index = 0;
  void *m_device = nullptr;
  int m_fanCount = 0;
  Range m_fanSpeedRange;
  int m_lastCode = 0;
};
