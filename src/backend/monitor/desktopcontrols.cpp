#include "monitor/devicemanagement.h"

#include "system/commandrunner.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cmath>

namespace {

QString errorText(const CommandRunner::Result &reply) {
  const QString text = reply.stderr.trimmed();
  return text.isEmpty()
             ? DeviceManagement::tr("The audio service did not respond.")
             : text;
}

CommandRunner::Result audioCommand(const QStringList &args) {
  CommandRunner runner;
  CommandRunner::RunOptions options;
  options.timeoutMs = 5000;
  return runner.run(QStringLiteral("pactl"), args, options);
}

QVariantMap audioSnapshot() {
  if (CommandRunner::resolveProgramPath(QStringLiteral("pactl")).isEmpty())
    return {{QStringLiteral("audioError"),
             DeviceManagement::tr("Audio controls require pactl.")}};

  const auto list =
      audioCommand({QStringLiteral("--format=json"), QStringLiteral("list"),
                    QStringLiteral("sinks")});
  const auto document = QJsonDocument::fromJson(list.stdout.toUtf8());
  if (!list.success() || !document.isArray())
    return {{QStringLiteral("audioError"), errorText(list)}};

  const auto selected = audioCommand({QStringLiteral("get-default-sink")});
  QVariantMap result;
  if (selected.success())
    result.insert(QStringLiteral("defaultSink"), selected.stdout.trimmed());
  else
    result.insert(QStringLiteral("audioError"), errorText(selected));

  QVariantList outputs;
  for (const auto &value : document.array()) {
    const auto sink = value.toObject();
    const QString name = sink.value(QStringLiteral("name")).toString();
    if (name.isEmpty() || name.startsWith(QLatin1Char('-')))
      continue;
    auto description = sink.value(QStringLiteral("description")).toString();
    if (description.isEmpty() || description == QStringLiteral("(null)"))
      description = name;

    QVariantMap output{
        {QStringLiteral("id"), name},
        {QStringLiteral("label"), description},
        {QStringLiteral("muted"), sink.value(QStringLiteral("mute")).toBool()}};
    double loudest = -1;
    const auto channels = sink.value(QStringLiteral("volume")).toObject();
    for (const auto &channel : channels) {
      const auto volume = channel.toObject().value(QStringLiteral("value"));
      if (volume.isDouble() && volume.toDouble() >= 0)
        loudest = qMax(loudest, volume.toDouble());
    }
    if (loudest >= 0)
      output.insert(QStringLiteral("volume"),
                    qRound(100.0 * loudest / 65536.0));
    outputs.append(output);
  }
  result.insert(QStringLiteral("sinks"), outputs);
  return result;
}

QString backlightRoot() {
  return qEnvironmentVariable("RO_CONTROL_BACKLIGHT_ROOT",
                              QStringLiteral("/sys/class/backlight"));
}

QVariantList displays() {
  QVariantList result;
  const QDir root(backlightRoot());
  static const QRegularExpression deviceName(
      QStringLiteral(R"(\A[A-Za-z0-9_.-]+\z)"));
  for (const auto &id : root.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    if (!deviceName.match(id).hasMatch())
      continue;
    QFile maximum(root.filePath(id + QStringLiteral("/max_brightness")));
    QFile brightness(root.filePath(id + QStringLiteral("/brightness")));
    if (!maximum.open(QIODevice::ReadOnly) ||
        !brightness.open(QIODevice::ReadOnly))
      continue;
    bool maximumOk = false;
    bool brightnessOk = false;
    const uint max = maximum.read(64).trimmed().toUInt(&maximumOk);
    const uint current = brightness.read(64).trimmed().toUInt(&brightnessOk);
    if (!maximumOk || !brightnessOk || max == 0 || current > max)
      continue;
    result.append(QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("maximum"), max},
        {QStringLiteral("level"), current},
        {QStringLiteral("minimumPercent"),
         qMax(1, static_cast<int>(std::ceil(100.0 / max)))},
        {QStringLiteral("percent"), qRound(100.0 * current / max)}});
  }
  return result;
}

QVariantMap findDevice(const QVariantList &list, const QString &id) {
  for (const auto &value : list) {
    const auto entry = value.toMap();
    if (entry.value(QStringLiteral("id")).toString() == id)
      return entry;
  }
  return {};
}

QString writeBacklight(const QString &id, uint brightness) {
  const auto bus = QDBusConnection::systemBus();
  const auto service = QStringLiteral("org.freedesktop.login1");
  auto lookup = QDBusMessage::createMethodCall(
      service, QStringLiteral("/org/freedesktop/login1"),
      QStringLiteral("org.freedesktop.login1.Manager"),
      QStringLiteral("GetSessionByPID"));
  lookup << static_cast<uint>(QCoreApplication::applicationPid());
  QDBusReply<QDBusObjectPath> session = bus.call(lookup, QDBus::Block, 3000);
  const QString sessionId = qEnvironmentVariable("XDG_SESSION_ID");
  if (!session.isValid() && !sessionId.isEmpty()) {
    auto desktop = QDBusMessage::createMethodCall(
        service, QStringLiteral("/org/freedesktop/login1"),
        QStringLiteral("org.freedesktop.login1.Manager"),
        QStringLiteral("GetSession"));
    desktop << sessionId;
    session = bus.call(desktop, QDBus::Block, 3000);
  }
  if (session.isValid()) {
    auto request = QDBusMessage::createMethodCall(
        service, session.value().path(),
        QStringLiteral("org.freedesktop.login1.Session"),
        QStringLiteral("SetBrightness"));
    request << QStringLiteral("backlight") << id << brightness;
    const auto result = bus.call(request, QDBus::Block, 5000);
    if (result.type() == QDBusMessage::ReplyMessage)
      return {};
    return result.errorMessage();
  }

  return DeviceManagement::tr(
      "Brightness control requires a supported local login session.");
}

QVariantMap desktopSnapshot() {
  auto data = audioSnapshot();
  data.insert(QStringLiteral("displays"), displays());
  return data;
}

} // namespace

void DeviceManagement::refreshDesktop() {
  run(m_desktop, &DeviceManagement::desktopChanged, desktopSnapshot);
}

void DeviceManagement::setDesktopBrightness(const QString &device,
                                            int percent) {
  run(m_desktop, &DeviceManagement::desktopChanged, [device, percent] {
    const auto target = findDevice(displays(), device);
    QString error;
    uint expected = 0;
    if (target.isEmpty() || percent < 1 || percent > 100) {
      error = tr("The selected display or brightness level is unavailable.");
    } else {
      const uint maximum = target.value(QStringLiteral("maximum")).toUInt();
      expected =
          qBound(1U, static_cast<uint>(std::round(maximum * (percent / 100.0))),
                 maximum);
      error = writeBacklight(device, expected);
    }
    auto result = desktopSnapshot();
    const auto current =
        findDevice(result.value(QStringLiteral("displays")).toList(), device);
    if (error.isEmpty() &&
        (current.isEmpty() ||
         current.value(QStringLiteral("level")).toUInt() != expected))
      error = tr("The new brightness level could not be confirmed.");
    result.insert(QStringLiteral("error"), error);
    if (error.isEmpty())
      result.insert(QStringLiteral("message"), tr("Brightness updated."));
    return result;
  });
}

void DeviceManagement::setDesktopAudio(const QString &sink,
                                       const QString &action, int value) {
  run(m_desktop, &DeviceManagement::desktopChanged, [sink, action, value] {
    auto result = desktopSnapshot();
    const auto target =
        findDevice(result.value(QStringLiteral("sinks")).toList(), sink);
    QStringList arguments;
    if (action == QStringLiteral("default"))
      arguments = {QStringLiteral("set-default-sink"), sink};
    else if (action == QStringLiteral("volume") && value >= 0 && value <= 100)
      arguments = {QStringLiteral("set-sink-volume"), sink,
                   QStringLiteral("%1%").arg(value)};
    else if (action == QStringLiteral("mute") && (value == 0 || value == 1))
      arguments = {QStringLiteral("set-sink-mute"), sink,
                   QString::number(value)};
    if (target.isEmpty() || arguments.isEmpty()) {
      result.insert(QStringLiteral("error"),
                    tr("The selected audio output or setting is unavailable."));
      return result;
    }

    const auto reply = audioCommand(arguments);
    result = desktopSnapshot();
    const auto actual =
        findDevice(result.value(QStringLiteral("sinks")).toList(), sink);
    bool confirmed = !actual.isEmpty();
    if (action == QStringLiteral("volume"))
      confirmed = confirmed && actual.contains(QStringLiteral("volume")) &&
                  actual.value(QStringLiteral("volume")).toInt() == value;
    else if (action == QStringLiteral("mute"))
      confirmed = confirmed && actual.value(QStringLiteral("muted")).toBool() ==
                                   (value == 1);
    else
      confirmed =
          result.value(QStringLiteral("defaultSink")).toString() == sink;

    if (!reply.success())
      result.insert(QStringLiteral("error"), errorText(reply));
    else if (!confirmed)
      result.insert(QStringLiteral("error"),
                    tr("The new audio setting could not be confirmed."));
    else
      result.insert(QStringLiteral("message"), tr("Audio setting updated."));
    return result;
  });
}
