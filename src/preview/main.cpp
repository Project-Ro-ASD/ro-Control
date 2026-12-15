#include "../backend/monitor/linuxmetrics.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>
#include <QTimer>

namespace {
using RoControl::LinuxMetrics::read;

QVariantMap snapshot() {
  QVariantList graphics;
  const QDir drm(QStringLiteral("/sys/class/drm"));
  for (const auto &card : drm.entryList({QStringLiteral("card*")},
                                        QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (card.contains('-'))
      continue;
    const auto device = drm.filePath(card + QStringLiteral("/device/"));
    graphics.append(QVariantMap{
        {"id", card},
        {"vendor",
         QString::fromLatin1(read(device + QStringLiteral("vendor")))},
        {"device",
         QString::fromLatin1(read(device + QStringLiteral("device")))}});
  }

  QVariantMap memory;
  for (const auto &line : read(QStringLiteral("/proc/meminfo")).split('\n')) {
    const auto fields = line.simplified().split(' ');
    if (fields.size() != 3 || fields.at(2) != "kB")
      continue;
    const auto key = fields.at(0);
    if (key != "MemTotal:" && key != "MemAvailable:")
      continue;
    bool ok = false;
    const auto value = fields.at(1).toULongLong(&ok);
    if (ok)
      memory.insert(key == "MemTotal:" ? "totalKiB" : "availableKiB", value);
  }

  return {{"system", QSysInfo::prettyProductName()},
          {"kernel", QSysInfo::kernelVersion()},
          {"architecture", QSysInfo::currentCpuArchitecture()},
          {"logicalProcessors", QThread::idealThreadCount()},
          {"memory", memory},
          {"graphics", graphics},
          {"cpuPressure", RoControl::LinuxMetrics::readPressure(
                              QStringLiteral("/proc/pressure/cpu"))}};
}
} // namespace

int main(int argc, char *argv[]) {
  QStringList arguments;
  for (int index = 0; index < argc; ++index)
    arguments.append(QString::fromLocal8Bit(argv[index]));

  QCommandLineParser parser;
  parser.setApplicationDescription(
      QStringLiteral("ro-Control read-only preview"));
  const auto help = parser.addHelpOption();
  const QCommandLineOption inventory(
      QStringLiteral("snapshot"),
      QStringLiteral("Print read-only telemetry as JSON."));
  parser.addOption(inventory);

  QTextStream error(stderr);
  if (!parser.parse(arguments) || !parser.positionalArguments().isEmpty()) {
    error << (parser.errorText().isEmpty()
                  ? QStringLiteral("Unexpected positional arguments.")
                  : parser.errorText())
          << Qt::endl;
    return 2;
  }
  QTextStream output(stdout);
  if (parser.isSet(help)) {
    output << parser.helpText();
    return 0;
  }
  if (parser.isSet(inventory)) {
    output
        << QJsonDocument::fromVariant(snapshot()).toJson(QJsonDocument::Compact)
        << Qt::endl;
    return output.status() == QTextStream::Ok ? 0 : 1;
  }

  QGuiApplication app(argc, argv);
  app.setApplicationName(QStringLiteral("ro-control-preview"));
  app.setDesktopFileName(
      QStringLiteral("io.github.projectroasd.rocontrol.preview"));
  QQuickStyle::setStyle(QStringLiteral("Basic"));

  QQmlApplicationEngine engine;
  engine.setInitialProperties({{"snapshot", snapshot()}});
  engine.load(QUrl(QStringLiteral("qrc:/preview/Preview.qml")));
  if (engine.rootObjects().isEmpty())
    return 1;

  QTimer refresh;
  QObject::connect(&refresh, &QTimer::timeout, &engine, [&engine] {
    auto *window = engine.rootObjects().constFirst();
    if (window->property("visible").toBool())
      window->setProperty("snapshot", snapshot());
  });
  refresh.start(2000);
  return app.exec();
}
