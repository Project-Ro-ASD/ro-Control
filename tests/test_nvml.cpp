#include <QTest>

#include <dlfcn.h>

#include "fakenvidiadriver.h"
#include "nvidia/nvml.h"

class TestNvml : public QObject {
  Q_OBJECT

private slots:
  void missingDriverIsNotAnAnswer() {
    bool answered = true;
    QVERIFY(!NvmlGpu::reachable());
    QVERIFY(!NvmlGpu::withSettableFans(&answered));
    QVERIFY(!answered);
    QVERIFY(!NvmlGpu::at(0));
  }

  void failingDriverIsNotAnAnswer() {
    FakeNvidiaDriver driver;
    driver.set("errors/nvmlInit_v2", 999);
    bool answered = true;
    QVERIFY(NvmlGpu::reachable());
    QVERIFY(!NvmlGpu::withSettableFans(&answered));
    QVERIFY(!answered);
  }

  void libraryIsClosedWithItsLastUser() {
    const auto loaded = [] {
      void *library = ::dlopen(FAKE_NVML_LIBRARY, RTLD_LAZY | RTLD_NOLOAD);
      if (library) {
        ::dlclose(library);
      }
      return library != nullptr;
    };
    FakeNvidiaDriver driver;
    auto fans = NvmlGpu::withSettableFans();
    QVERIFY(fans);
    QVERIFY(NvmlGpu::at(0));
    // The other user has closed it again.
    QCOMPARE(fans->hasFixedFanSpeed(), false);
    QVERIFY(loaded());
    fans.reset();
    QVERIFY(!loaded());

    driver.set("errors/nvmlInit_v2", 999);
    QVERIFY(!NvmlGpu::at(0));
    QVERIFY(!loaded());
  }

  void cardWithoutSettableFanIsLeftOut_data() {
    QTest::addColumn<int>("fans");
    QTest::addColumn<int>("rangeError");
    QTest::newRow("laptop without fans") << 0 << 0;
    QTest::newRow("fans that only the card may set") << 1 << 3;
  }
  void cardWithoutSettableFanIsLeftOut() {
    QFETCH(int, fans);
    QFETCH(int, rangeError);
    FakeNvidiaDriver driver(1, fans);
    driver.set("errors/nvmlDeviceGetMinMaxFanSpeed", rangeError);
    bool answered = false;
    QVERIFY(!NvmlGpu::withSettableFans(&answered));
    QVERIFY(answered);
  }

  void firstCardWithFansIsChosen() {
    FakeNvidiaDriver driver(2);
    driver.set("card0/fans", 0);
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu);
    QCOMPARE(gpu->index(), 1);
    QCOMPARE(gpu->uuid(), QStringLiteral("GPU-card1"));
  }

  void everyFanIsSetWithinTheRangeOfTheCard() {
    FakeNvidiaDriver driver;
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu);
    QCOMPARE(gpu->fanCount(), 2);
    QCOMPARE(gpu->fanSpeedRange().min, 30);
    QCOMPARE(gpu->hasFixedFanSpeed(), false);
    QVERIFY(!gpu->temperatureC());
    driver.set("card0/temperature", 61);
    QCOMPARE(gpu->temperatureC(), 61);
    // As with a driver that only has the older function.
    driver.set("errors/nvmlDeviceGetTemperatureV", 13);
    QCOMPARE(gpu->temperatureC(), 61);

    QVERIFY(gpu->setFanSpeed(55));
    QCOMPARE(driver.get("card0/speed0"), 55);
    QCOMPARE(driver.get("card0/speed1"), 55);
    QCOMPARE(gpu->fanSpeedPercent(), 55);
    QCOMPARE(gpu->targetFanSpeedPercent(), 55);
    QCOMPARE(gpu->hasFixedFanSpeed(), true);

    QVERIFY(gpu->setFanSpeed(5));
    QCOMPARE(driver.get("card0/speed1"), 30);

    QVERIFY(gpu->restoreAutomaticFans());
    QCOMPARE(gpu->hasFixedFanSpeed(), false);
  }

  void oneFailingFanDoesNotKeepTheOthersFixed() {
    FakeNvidiaDriver driver;
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu && gpu->setFanSpeed(60));
    driver.set("errors/restore0", 999);

    QVERIFY(!gpu->restoreAutomaticFans());
    QCOMPARE(gpu->errorText(), QStringLiteral("Unknown Error"));
    QCOMPARE(driver.get("card0/fixed0"), 1);
    QCOMPARE(driver.get("card0/fixed1"), 0);
    QCOMPARE(gpu->hasFixedFanSpeed(), true);
  }

  void oneFailingFanDoesNotKeepTheOthersSlow() {
    FakeNvidiaDriver driver;
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu && gpu->setFanSpeed(40));
    driver.set("errors/set0", 999);

    QVERIFY(!gpu->setFanSpeed(100));
    QCOMPARE(driver.get("card0/speed0"), 40);
    QCOMPARE(driver.get("card0/speed1"), 100);
  }

  void speedThatSomethingElseChangedIsNoticed() {
    FakeNvidiaDriver driver;
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu && gpu->setFanSpeed(60));
    QVERIFY(gpu->holdsFanSpeed(60));
    // The card may round what it was asked for.
    driver.set("card0/speed1", 59);
    QVERIFY(gpu->holdsFanSpeed(60));
    driver.set("card0/speed1", 30);
    QVERIFY(!gpu->holdsFanSpeed(60));
    // Only drivers since 520 report the speed that a fan was set to.
    driver.set("errors/nvmlDeviceGetTargetFanSpeed", 13);
    QVERIFY(gpu->holdsFanSpeed(60));
    driver.set("card0/fixed1", 0);
    QVERIFY(!gpu->holdsFanSpeed(60));

    // Less than the card accepts is set as its minimum.
    driver.set("errors/nvmlDeviceGetTargetFanSpeed", 0);
    QVERIFY(gpu->setFanSpeed(10));
    QVERIFY(gpu->holdsFanSpeed(10));
  }

  void refusedWritesAreExplained() {
    FakeNvidiaDriver driver;
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu);
    driver.set("errors/nvmlDeviceSetFanSpeed_v2", 4);
    QVERIFY(!gpu->setFanSpeed(60));
    QVERIFY(gpu->accessDenied());
    QVERIFY(!gpu->notSupported());
    QCOMPARE(gpu->errorText(), QStringLiteral("Insufficient Permissions"));
  }

  void speedInRpmIsOptional() {
    FakeNvidiaDriver driver;
    driver.set("card0/rpm", 1500);
    const auto gpu = NvmlGpu::withSettableFans();
    QVERIFY(gpu);
    QCOMPARE(gpu->fanSpeedRpm(), 1500);
    driver.set("errors/nvmlDeviceGetFanSpeedRPM", 3);
    QVERIFY(!gpu->fanSpeedRpm());
  }

  void clockOffsetsStayWithinTheRangeOfTheCard() {
    FakeNvidiaDriver driver;
    const auto gpu = NvmlGpu::at(0);
    QVERIFY(gpu);
    QVERIFY(gpu->setClockOffsets({.coreMHz = 100, .memoryMHz = 800}));
    QCOMPARE(gpu->clockOffsets()->coreMHz, 100);
    QCOMPARE(gpu->clockOffsets()->memoryMHz, 800);
    QCOMPARE(gpu->clockOffsets()->coreRange.max, 300);
    QCOMPARE(gpu->clockOffsets()->memoryRange.min, -1000);
    QVERIFY(gpu->setClockOffsets({.coreMHz = 500, .memoryMHz = -2000}));
    QCOMPARE(gpu->clockOffsets()->coreMHz, 300);
    QCOMPARE(gpu->clockOffsets()->memoryMHz, -1000);

    // A change that the card only takes for one clock is taken back.
    driver.set("errors/setMemoryOffset", 4);
    QVERIFY(!gpu->setClockOffsets({.coreMHz = 50, .memoryMHz = 50}));
    QVERIFY(gpu->accessDenied());
    QCOMPARE(gpu->clockOffsets()->coreMHz, 300);
    QCOMPARE(gpu->clockOffsets()->memoryMHz, -1000);

    driver.set("errors/nvmlDeviceGetClockOffsets", 3);
    QVERIFY(!gpu->clockOffsets());
    QVERIFY(!gpu->setClockOffsets({}));
    QVERIFY(gpu->notSupported());
  }
};

QTEST_GUILESS_MAIN(TestNvml)
#include "test_nvml.moc"
