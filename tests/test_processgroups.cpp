#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include "monitor/processgroups.h"

using RoControl::ProcessFacts;
using RoControl::ProcessGroup;

namespace {

ProcessFacts process(int pid, int ppid, const QString &comm,
                     const QString &executable, const QString &cgroup = {},
                     const QString &argument = {}, uint ownerId = 1000) {
  ProcessFacts facts;
  facts.pid = pid;
  facts.ppid = ppid;
  facts.comm = comm;
  facts.executable = executable;
  facts.cgroup = cgroup;
  facts.argument = argument;
  facts.ownerId = ownerId;
  return facts;
}

const QString kUserManager =
    QStringLiteral("/user.slice/user-1000.slice/user@1000.service");

} // namespace

class TestProcessGroups : public QObject {
  Q_OBJECT

private:
  void write(const QString &relativePath, const QByteArray &contents) {
    const QString path = m_dir.filePath(relativePath);
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(contents);
    file.close();
    QVERIFY(file.setPermissions(file.permissions() | QFile::ExeOwner));
  }

  ProcessGroup groupOf(QVector<ProcessFacts> processes, int pid,
                       const QString &language = QStringLiteral("tr_TR")) {
    const auto groups = RoControl::groupProcesses(processes, language);
    for (const ProcessFacts &facts : std::as_const(processes)) {
      if (facts.pid == pid)
        return groups.value(facts.groupKey);
    }
    return {};
  }

  QTemporaryDir m_dir;

private slots:
  void initTestCase() {
    QVERIFY(m_dir.isValid());
    qputenv("XDG_DATA_HOME", m_dir.filePath("home").toLocal8Bit());
    qputenv("XDG_DATA_DIRS", m_dir.filePath("share").toLocal8Bit());
    qputenv("XDG_CONFIG_HOME", m_dir.filePath("config").toLocal8Bit());
    qputenv("XDG_CONFIG_DIRS", m_dir.filePath("etc").toLocal8Bit());

    write(QStringLiteral("share/applications/com.example.Paint.desktop"),
          "[Desktop Entry]\nType=Application\nName=Paint\nName[tr]=Boyama\n"
          "Icon=example-paint\nExec=example-paint %U\n"
          "[Desktop Action new]\nName=New window\nExec=example-paint --new\n");
    write(QStringLiteral("share/applications/example-web.desktop"),
          QByteArrayLiteral("[Desktop Entry]\nType=Application\n"
                            "Name=Example Web\nIcon=example-web\nExec=") +
              m_dir.filePath("launch/example-web").toUtf8() + " %u\n");
    write(QStringLiteral("share/applications/com.example.agent.desktop"),
          "[Desktop Entry]\nType=Application\nName=Example Agent\n"
          "NoDisplay=true\nExec=example-agent\n");
    write(QStringLiteral("etc/autostart/example-applet.desktop"),
          "[Desktop Entry]\nType=Application\nName=Example Applet\n"
          "Icon=example-applet\nExec=example-applet\n");
    write(QStringLiteral("config/systemd/user/example-sync.service"),
          "[Unit]\nDescription=Example Sync\n[Service]\nExecStart=/bin/true\n");
    // Two programs of one tool collection.
    for (const char *tool : {"alpha", "beta"}) {
      const QString program = QStringLiteral("tools/bin/%1").arg(tool);
      write(program, "\x7f"
                     "ELF");
      write(QStringLiteral("share/applications/tool-%1.desktop").arg(tool),
            QByteArrayLiteral("[Desktop Entry]\nType=Application\nName=") +
                tool + "\nExec=" + m_dir.filePath(program).toUtf8() + "\n");
    }
    // A start script that takes over from its own directory.
    write(QStringLiteral("launch/example-web"),
          QByteArrayLiteral("#!/bin/sh\nexport A=1\nexec ") +
              m_dir.filePath("opt/web/web-bin").toUtf8() + " \"$@\"\n");
    write(QStringLiteral("opt/web/web-bin"), "\x7f"
                                             "ELF");
  }

  void testUnits_data() {
    QTest::addColumn<QString>("cgroup");
    QTest::addColumn<QString>("key");
    QTest::addColumn<QString>("section");
    QTest::addColumn<QString>("name");

    const auto app = QStringLiteral("app:1000:com.example.Paint");
    const auto applications = QStringLiteral("applications");
    const auto background = QStringLiteral("background");
    const auto services = QStringLiteral("services");
    const auto painted = QStringLiteral("Boyama");
    const QString slice = kUserManager + QStringLiteral("/app.slice/");
    QTest::newRow("scope of GNOME")
        << slice + "app-gnome-com.example.Paint-4242.scope" << app
        << applications << painted;
    QTest::newRow("service of Plasma")
        << slice + "app-com.example.Paint@0a1b2c3d.service" << app
        << applications << painted;
    QTest::newRow("scope of Flatpak")
        << slice + "app-flatpak-com.example.Paint-123456.scope" << app
        << applications << painted;
    QTest::newRow("started by the session bus")
        << slice + "dbus-:1.2-com.example.Paint@0.service" << app
        << applications << painted;
    QTest::newRow("escaped id")
        << slice + "app-Hyprland-example\\x2dweb-1f2e3d4c.scope"
        << "app:1000:example-web" << applications << "Example Web";
    QTest::newRow("autostart")
        << slice + "app-example\\x2dapplet@autostart.service"
        << "app:1000:example-applet" << background << "Example Applet";
    QTest::newRow("entry that is not listed in menus")
        << slice + "app-com.example.agent@1.service"
        << "app:1000:com.example.agent" << background << "Example Agent";
    QTest::newRow("application without an entry")
        << slice + "app-org.missing.Thing-7.scope"
        << "app:1000:org.missing.Thing" << applications << "Thing";
    QTest::newRow("snap") << slice + "snap.thing.thing-0a1b.scope"
                          << "app:1000:thing_thing" << applications
                          << "thing_thing";
    QTest::newRow("user service")
        << kUserManager + "/session.slice/example-sync.service"
        << "service:user:1000:example-sync.service" << background
        << "Example Sync";
    QTest::newRow("system service")
        << "/system.slice/example-missing.service"
        << "service:example-missing.service" << services << "example-missing";
    QTest::newRow("template instance")
        << "/system.slice/system-example.slice/example@tty1.service"
        << "service:example@tty1.service" << services << "example@tty1";
    QTest::newRow("container") << kUserManager + "/user.slice/libpod-" +
                                      QString(64, 'a') + ".scope/container"
                               << "container:aaaaaaaaaaaa" << background << "";
    QTest::newRow("container supervisor")
        << kUserManager + "/user.slice/libpod-conmon-" + QString(64, 'a') +
               ".scope"
        << "container:aaaaaaaaaaaa" << background << "";
    QTest::newRow("user manager")
        << kUserManager + "/init.scope" << "session:1000" << background << "";
    QTest::newRow("system manager")
        << "/init.scope"
        << "service:init.scope" << services << "init";
  }
  void testUnits() {
    QFETCH(QString, cgroup);
    QFETCH(QString, key);
    QFETCH(QString, section);
    QFETCH(QString, name);
    const auto group = groupOf({process(50, 1, QStringLiteral("worker"),
                                        QStringLiteral("/x"), cgroup)},
                               50);
    QCOMPARE(group.key, key);
    QCOMPARE(group.section, section);
    QCOMPARE(group.name, name);
  }

  void testLocalizedNameAndIcon() {
    const QVector<ProcessFacts> processes{
        process(7, 1, QStringLiteral("example-paint"),
                QStringLiteral("example-paint"))};
    const auto turkish = groupOf(processes, 7);
    QCOMPARE(turkish.key, QStringLiteral("app:1000:com.example.Paint"));
    QCOMPARE(turkish.kind, QStringLiteral("application"));
    QCOMPARE(turkish.name, QStringLiteral("Boyama"));
    QCOMPARE(turkish.icon, QStringLiteral("example-paint"));
    QCOMPARE(groupOf(processes, 7, QStringLiteral("de_DE")).name,
             QStringLiteral("Paint"));
  }

  void testChildrenFollowTheirApplication() {
    // The compositor starts applications without a unit of their own.
    const QString session =
        kUserManager + QStringLiteral("/session.slice/wayland-wm@x.service");
    QVector<ProcessFacts> processes{
        process(10, 1, QStringLiteral("Hyprland"), QStringLiteral("Hyprland"),
                session),
        process(20, 10, QStringLiteral("example-paint"),
                QStringLiteral("/usr/bin/example-paint"), session),
        process(21, 20, QStringLiteral("sh"), QStringLiteral("/bin/sh"),
                session),
        process(22, 21, QStringLiteral("helper"), QStringLiteral("helper"),
                session),
        process(30, 10, QStringLiteral("clipboard"),
                QStringLiteral("clipboard"), session)};
    const auto groups =
        RoControl::groupProcesses(processes, QStringLiteral("en"));
    const auto app = QStringLiteral("app:1000:com.example.Paint");
    QCOMPARE(processes.at(0).groupKey, QStringLiteral("session:1000"));
    QVERIFY(processes.at(0).sessionProcess);
    for (const int child : {1, 2, 3}) {
      QCOMPARE(processes.at(child).groupKey, app);
      QVERIFY(!processes.at(child).sessionProcess);
    }
    QCOMPARE(processes.at(4).groupKey,
             QStringLiteral("program:1000:clipboard"));
    QCOMPARE(groups.value(processes.at(4).groupKey).section,
             QStringLiteral("background"));
  }

  void testParentCycleEnds() {
    const auto group =
        groupOf({process(5, 6, QStringLiteral("a"), QStringLiteral("a")),
                 process(6, 5, QStringLiteral("b"), QStringLiteral("b"))},
                5);
    QVERIFY(!group.key.isEmpty());
  }

  void testProgramBehindStartScript() {
    const auto group =
        groupOf({process(8, 1, QStringLiteral("web-bin"),
                         m_dir.filePath(QStringLiteral("opt/web/web-bin")))},
                8);
    QCOMPARE(group.key, QStringLiteral("app:1000:example-web"));
  }

  void testOrphanedHelperJoinsItsApplication() {
    QVector<ProcessFacts> processes{
        process(8, 1, QStringLiteral("web-bin"),
                m_dir.filePath(QStringLiteral("opt/web/web-bin"))),
        process(9, 1, QStringLiteral("crashhelper"),
                m_dir.filePath(QStringLiteral("opt/web/crashhelper")))};
    RoControl::groupProcesses(processes, QStringLiteral("en"));
    QCOMPARE(processes.at(1).groupKey, processes.at(0).groupKey);
  }

  void testSharedToolDirectoryNamesNoApplication() {
    const auto group =
        groupOf({process(8, 1, QStringLiteral("gamma"),
                         m_dir.filePath(QStringLiteral("tools/bin/gamma")))},
                8);
    QCOMPARE(group.key, QStringLiteral("program:1000:gamma"));
  }

  void testKernelThreadsShareOneGroup() {
    auto first = process(2, 0, QStringLiteral("kthreadd"), {}, {}, {}, 0);
    auto second = process(90, 2, QStringLiteral("kworker/0:1"), {}, {}, {}, 0);
    first.kernelThread = second.kernelThread = true;
    const auto group = groupOf({first, second}, 90);
    QCOMPARE(group.key, QStringLiteral("kernel"));
    QCOMPARE(group.section, QStringLiteral("kernel"));
    QCOMPARE(groupOf({first, second}, 2).key, group.key);
  }

  void testSystemProgramsAreNotApplications() {
    const auto group =
        groupOf({process(40, 1, QStringLiteral("cupsd"),
                         QStringLiteral("/usr/sbin/cupsd"), {}, {}, 0)},
                40);
    QCOMPARE(group.section, QStringLiteral("services"));
  }

  void testDisplayName_data() {
    QTest::addColumn<QString>("comm");
    QTest::addColumn<QString>("executable");
    QTest::addColumn<QString>("argument");
    QTest::addColumn<QString>("name");
    QTest::newRow("cut by the kernel")
        << "very-long-progr" << "/usr/bin/very-long-program" << ""
        << "very-long-program";
    QTest::newRow("script") << "python3" << "/usr/bin/python3"
                            << "/usr/bin/some-tool" << "some-tool";
    QTest::newRow("interpreter alone")
        << "python3" << "/usr/bin/python3" << "" << "python3";
    QTest::newRow("renamed itself")
        << "Web Content" << "/opt/web/web-bin" << "tab" << "Web Content";
  }
  void testDisplayName() {
    QFETCH(QString, comm);
    QFETCH(QString, executable);
    QFETCH(QString, argument);
    QFETCH(QString, name);
    QCOMPARE(RoControl::processDisplayName(
                 process(3, 1, comm, executable, {}, argument)),
             name);
  }
};

QTEST_GUILESS_MAIN(TestProcessGroups)
#include "test_processgroups.moc"
