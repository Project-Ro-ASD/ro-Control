#include <QFile>
#include <QTest>

namespace {

QString readFile(const QString &relativePath) {
  QFile file(QStringLiteral(RO_CONTROL_SOURCE_DIR) + QLatin1Char('/') +
             relativePath);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return {};
  }

  return QString::fromUtf8(file.readAll());
}

} // namespace

class TestMetadata : public QObject {
  Q_OBJECT

private slots:
  void testDesktopEntryContainsCoreFields() {
    const QString desktop = readFile(
        QStringLiteral("data/icons/io.github.projectroasd.rocontrol.desktop"));
    QVERIFY(!desktop.isEmpty());
    QVERIFY(desktop.contains(QStringLiteral("[Desktop Entry]")));
    QVERIFY(desktop.contains(QStringLiteral("Exec=ro-control")));
    QVERIFY(desktop.contains(
        QStringLiteral("Icon=io.github.projectroasd.rocontrol")));
    QVERIFY(desktop.contains(
        QStringLiteral("Categories=Settings;HardwareSettings;")));
    // Application naming v1: functional visible name, old brand stays
    // searchable through Keywords.
    QVERIFY(desktop.contains(QStringLiteral("\nName=Hardware Center\n")));
    QVERIFY(desktop.contains(QStringLiteral("\nName[tr]=Donanım Merkezi\n")));
    QVERIFY(!desktop.contains(QStringLiteral("\nName=ro-Control")));
    QVERIFY(desktop.contains(QStringLiteral("Keywords=ro-Control;roControl;")));
    QVERIFY(
        desktop.contains(QStringLiteral("Keywords[tr]=ro-Control;roControl;")));
    QVERIFY(desktop.contains(QStringLiteral("SingleMainWindow=true")));
  }

  void testAppStreamContainsExpectedIdsAndUrls() {
    const QString metainfo = readFile(QStringLiteral(
        "data/icons/io.github.projectroasd.rocontrol.metainfo.xml"));
    QVERIFY(!metainfo.isEmpty());
    QVERIFY(metainfo.contains(
        QStringLiteral("<id>io.github.projectroasd.rocontrol.desktop</id>")));
    QVERIFY(metainfo.contains(QStringLiteral("<name>Hardware Center</name>")));
    QVERIFY(metainfo.contains(
        QStringLiteral("<name xml:lang=\"tr\">Donanım Merkezi</name>")));
    QVERIFY(metainfo.contains(
        QStringLiteral("<launchable "
                       "type=\"desktop-id\">io.github.projectroasd.rocontrol."
                       "desktop</launchable>")));
    QVERIFY(metainfo.contains(
                QStringLiteral("<developer id=\"io.github.projectroasd\">")) ||
            metainfo.contains(
                QStringLiteral("<developer_name>Sopwit</developer_name>")));
    QVERIFY(metainfo.contains(QStringLiteral("<name>Sopwit</name>")) ||
            metainfo.contains(QStringLiteral("<name>Project Ro ASD</name>")) ||
            metainfo.contains(
                QStringLiteral("<developer_name>Sopwit</developer_name>")));
    QVERIFY(
        metainfo.contains(QStringLiteral("<url "
                                         "type=\"homepage\">https://github.com/"
                                         "Project-Ro-ASD/ro-Control</url>")));
    QVERIFY(metainfo.contains(
        QStringLiteral("<url "
                       "type=\"help\">https://github.com/Project-Ro-ASD/"
                       "ro-Control#readme</url>")));
    QVERIFY(metainfo.contains(
        QStringLiteral("<url "
                       "type=\"bugtracker\">https://github.com/Project-Ro-ASD/"
                       "ro-Control/issues</url>")));
  }

  void testPolicyContainsExpectedActionIds() {
    const QString policy = readFile(QStringLiteral(
        "data/polkit/io.github.ProjectRoASD.rocontrol.policy.in"));
    QVERIFY(!policy.isEmpty());
    QVERIFY(policy.contains(QStringLiteral("@RO_CONTROL_POLICY_ID@")));
    QVERIFY(
        policy.contains(QStringLiteral("@RO_CONTROL_HELPER_INSTALL_PATH@")));
    QVERIFY(policy.contains(QStringLiteral(
        "<icon_name>io.github.projectroasd.rocontrol</icon_name>")));
    QVERIFY(!policy.contains(
        QStringLiteral("org.freedesktop.policykit.exec.allow_gui")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.read-status")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.read-processes")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.read-audit")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.manage-fan")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.manage-power")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.manage-processes")));
    QVERIFY(policy.contains(
        QStringLiteral("io.github.ProjectRoASD.rocontrol.system-reboot")));

    const QString dbusConf = readFile(
        QStringLiteral("data/dbus/io.github.ProjectRoASD.rocontrol.conf"));
    QVERIFY(!dbusConf.isEmpty());
    QVERIFY(dbusConf.contains(QStringLiteral("receive_member=\"AuditEvent\"")));
  }

  void testDesktopAndAppStreamIdsStayAligned() {
    const QString desktop = readFile(
        QStringLiteral("data/icons/io.github.projectroasd.rocontrol.desktop"));
    const QString metainfo = readFile(QStringLiteral(
        "data/icons/io.github.projectroasd.rocontrol.metainfo.xml"));

    QVERIFY(!desktop.isEmpty());
    QVERIFY(!metainfo.isEmpty());

    QVERIFY(desktop.contains(QStringLiteral("Exec=ro-control")));
    QVERIFY(metainfo.contains(
        QStringLiteral("<id>io.github.projectroasd.rocontrol.desktop</id>")));
  }

  void testAppStreamContainsCurrentReleaseVersion() {
    const QString metainfo = readFile(QStringLiteral(
        "data/icons/io.github.projectroasd.rocontrol.metainfo.xml"));
    QVERIFY(!metainfo.isEmpty());
#ifdef RO_CONTROL_PROJECT_VERSION
    const QString expectedVersion = QStringLiteral(RO_CONTROL_PROJECT_VERSION);
#else
    const QString expectedVersion = QStringLiteral("1.3.0");
#endif
    QVERIFY(metainfo.contains(QStringLiteral("<release version=\"") +
                              expectedVersion + QStringLiteral("\"")));
  }

  void testCliDocumentationAssetsExist() {
    const QString manPage = readFile(QStringLiteral("docs/man/ro-control.1"));
    const QString bashCompletion =
        readFile(QStringLiteral("data/completions/ro-control.bash"));
    const QString zshCompletion =
        readFile(QStringLiteral("data/completions/_ro-control"));
    const QString fishCompletion =
        readFile(QStringLiteral("data/completions/ro-control.fish"));

    QVERIFY(!manPage.isEmpty());
    QVERIFY(manPage.contains(QStringLiteral(".TH RO-CONTROL 1")));
    QVERIFY(manPage.contains(QStringLiteral("driver install")));
    QVERIFY(manPage.contains(QStringLiteral("status")));
    QVERIFY(manPage.contains(QStringLiteral("fan status")));
    QVERIFY(manPage.contains(QStringLiteral("fan set-mode")));

    QVERIFY(!bashCompletion.isEmpty());
    QVERIFY(bashCompletion.contains(QStringLiteral("driver_commands")));
    QVERIFY(bashCompletion.contains(QStringLiteral("deep-clean")));
    QVERIFY(bashCompletion.contains(QStringLiteral("fan_commands")));

    QVERIFY(!zshCompletion.isEmpty());
    QVERIFY(zshCompletion.contains(QStringLiteral("#compdef ro-control")));
    QVERIFY(zshCompletion.contains(QStringLiteral("diagnostics")));
    QVERIFY(zshCompletion.contains(QStringLiteral("fan_commands")));

    QVERIFY(!fishCompletion.isEmpty());
    QVERIFY(fishCompletion.contains(QStringLiteral("complete -c ro-control")));
    QVERIFY(fishCompletion.contains(QStringLiteral("accept-license")));
    QVERIFY(fishCompletion.contains(QStringLiteral("-a fan -d")));
  }
};

QTEST_MAIN(TestMetadata)
#include "test_metadata.moc"
