#include <QTest>

#include "nvidia/nvidiasupport.h"

using NvidiaSupport::Branch;

class TestNvidiaSupport : public QObject {
  Q_OBJECT

private slots:
  void testBranchForDeviceId_data() {
    QTest::addColumn<QString>("deviceId");
    QTest::addColumn<QString>("branch");
    QTest::newRow("RTX 4060 Max-Q") << "0x28e0" << "current";
    QTest::newRow("RTX 2060") << "0x1f08" << "current";
    QTest::newRow("GTX 1650") << "0x1f82" << "current";
    QTest::newRow("newer than the table") << "0x3fff" << "current";
    QTest::newRow("GTX 1060 6GB") << "0x1c03" << "580xx";
    QTest::newRow("no prefix, upper case") << "1C03" << "580xx";
    QTest::newRow("GTX 970") << "0x13c2" << "580xx";
    QTest::newRow("Titan V") << "0x1d81" << "580xx";
    QTest::newRow("GTX 780") << "0x1004" << "470xx";
    QTest::newRow("GTX 580") << "0x1080" << "390xx";
    QTest::newRow("GeForce 8800 GT") << "0x0611" << "unsupported";
    QTest::newRow("empty") << "" << "unknown";
    QTest::newRow("not a number") << "gpu" << "unknown";
  }

  void testBranchForDeviceId() {
    QFETCH(QString, deviceId);
    QFETCH(QString, branch);
    QCOMPARE(
        NvidiaSupport::branchId(NvidiaSupport::branchForDeviceId(deviceId)),
        branch);
  }

  void testOldestCardDecidesForTheSystem() {
    QCOMPARE(NvidiaSupport::branchForSystem({}), Branch::Unknown);
    QCOMPARE(NvidiaSupport::branchForSystem(
                 {QStringLiteral("0x28e0"), QStringLiteral("0x1c03")}),
             Branch::Legacy580);
  }

  void testPackages() {
    QCOMPARE(NvidiaSupport::kernelPackage(Branch::Current),
             QStringLiteral("akmod-nvidia"));
    QCOMPARE(NvidiaSupport::kernelPackage(Branch::Legacy580),
             QStringLiteral("akmod-nvidia-580xx"));
    QVERIFY(!NvidiaSupport::hasInstallableDriver(Branch::Legacy470));
    QVERIFY(NvidiaSupport::kernelPackage(Branch::Legacy470).isEmpty());
    for (const QString &package : NvidiaSupport::kernelPackages())
      QVERIFY(NvidiaSupport::branchForPackage(package) != Branch::Unknown);
    QCOMPARE(
        NvidiaSupport::branchForPackage(QStringLiteral("akmod-nvidia-470xx")),
        Branch::Legacy470);
  }
};

QTEST_GUILESS_MAIN(TestNvidiaSupport)
#include "test_nvidia_support.moc"
