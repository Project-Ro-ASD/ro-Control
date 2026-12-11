#include "sentinelclient.h"

#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalSocket>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#ifdef Q_OS_LINUX
#include <sys/socket.h>
#endif
#include <unistd.h>
#endif

namespace RoControl {

namespace {

QJsonArray toJsonArray(const QStringList &items) {
  QJsonArray out;
  for (const auto &item : items) {
    out.append(item);
  }
  return out;
}

QStringList defaultPermissionBoundaries() {
  return {
      QStringLiteral("Hardware and runtime telemetry shared by ro-Control is "
                     "strictly read-only."),
      QStringLiteral("Model selection, download, and removal require explicit "
                     "user confirmation."),
      QStringLiteral("AI agents cannot automatically alter fan, power, driver, "
                     "or hardware settings."),
      QStringLiteral("Polkit remains authoritative for all privileged "
                     "ro-Control actions; Sentinel approvals never bypass "
                     "Polkit."),
      QStringLiteral("Permission policy changes are owned by Sentinel and are "
                     "not mutated by ro-Control."),
  };
}

QStringList defaultUpstreamRequiredFeatures() {
  return {
      QStringLiteral("hardware_capabilities_ingest: Sentinel IPC has no "
                     "endpoint to consume ro-control.ai-capabilities.v1"),
      QStringLiteral("model_lifecycle_start_stop: Sentinel IPC v1.1 has no "
                     "dedicated model.start/model.stop daemon command"),
      QStringLiteral("permissions_readonly_summary: Sentinel IPC v1.1 does not "
                     "provide a supported read-only permission summary."),
  };
}

QString extractQuantization(const QString &text) {
  static const QRegularExpression re(
      QStringLiteral(
          "\\b(Q[2-8]_[0-9A-Za-z_]+|IQ[1-4]_[A-Za-z]+|F16|FP16|BF16|FP8|INT4|"
          "INT8|MXFP4)\\b"),
      QRegularExpression::CaseInsensitiveOption);
  const auto match = re.match(text);
  return match.hasMatch() ? match.captured(1).toUpper() : QString();
}

bool isValidIdentifier(const QString &value) {
  if (value.isEmpty() || value.size() > 256)
    return false;
  for (const QChar ch : value) {
    if (ch.unicode() < 0x20 || ch == QLatin1Char('\n') ||
        ch == QLatin1Char('\r')) {
      return false;
    }
  }
  return true;
}

class IpcSession {
public:
  IpcSession(const QString &socketPath, int timeoutMs)
      : m_socketPath(socketPath),
        m_timeoutMs(std::clamp(timeoutMs, 100, 15000)) {
    m_socket.setReadBufferSize(SentinelClient::kMaxFrameBytes);
  }

  bool connectToDaemon(QString *errorCodeOut, QString *errorMessageOut) {
    m_socket.connectToServer(m_socketPath, QIODevice::ReadWrite);
    if (!m_socket.waitForConnected(m_timeoutMs)) {
      const auto err = m_socket.error();
      if (err == QLocalSocket::SocketTimeoutError) {
        if (errorCodeOut)
          *errorCodeOut = QStringLiteral("connect-timeout");
      } else if (err == QLocalSocket::ConnectionRefusedError ||
                 err == QLocalSocket::ServerNotFoundError) {
        if (errorCodeOut)
          *errorCodeOut = QStringLiteral("daemon-not-running");
      } else {
        if (errorCodeOut)
          *errorCodeOut = QStringLiteral("connect-failed");
      }
      if (errorMessageOut)
        *errorMessageOut = m_socket.errorString();
      return false;
    }
#ifdef Q_OS_LINUX
    struct ucred peer{};
    socklen_t peerLength = sizeof(peer);
    if (::getsockopt(m_socket.socketDescriptor(), SOL_SOCKET, SO_PEERCRED,
                     &peer, &peerLength) == 0 &&
        peerLength == sizeof(peer) && peer.uid == ::getuid()) {
      return true;
    }
#endif
    m_socket.abort();
    if (errorCodeOut)
      *errorCodeOut = QStringLiteral("peer-identity-rejected");
    if (errorMessageOut)
      *errorMessageOut =
          QStringLiteral("Sentinel IPC peer UID could not be verified.");
    return false;
  }

  struct RpcReply {
    bool ok = false;
    bool timedOut = false;
    bool protocolError = false;
    bool frameTooLarge = false;
    bool remoteError = false;
    QString errorCode;
    QString errorMessage;
    QJsonObject payload;
  };

  RpcReply call(const QString &name, const QJsonObject &payload) {
    RpcReply reply;
    if (m_socket.state() != QLocalSocket::ConnectedState) {
      reply.errorCode = QStringLiteral("socket-closed");
      reply.errorMessage = QStringLiteral("Sentinel IPC session is closed.");
      return reply;
    }
    const auto closeOnFailure = qScopeGuard([&]() {
      if (!reply.ok && !reply.remoteError)
        m_socket.abort();
    });
    const QString reqId = QStringLiteral("roc-%1").arg(
        QUuid::createUuid().toString(QUuid::Id128));
    QString encodeErr;
    const QByteArray frame =
        SentinelClient::encodeRequestFrame(reqId, name, payload, &encodeErr);
    if (frame.isEmpty()) {
      reply.protocolError = true;
      reply.frameTooLarge = encodeErr.contains(QStringLiteral("size"));
      reply.errorCode = QStringLiteral("encode-failed");
      reply.errorMessage = encodeErr;
      return reply;
    }

    if (m_socket.write(frame) != frame.size() ||
        !m_socket.waitForBytesWritten(m_timeoutMs)) {
      reply.timedOut = (m_socket.error() == QLocalSocket::SocketTimeoutError);
      reply.errorCode = reply.timedOut ? QStringLiteral("write-timeout")
                                       : QStringLiteral("write-failed");
      reply.errorMessage = m_socket.errorString();
      return reply;
    }

    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < m_timeoutMs) {
      const qsizetype newlineIdx = m_buffer.indexOf('\n');
      if (newlineIdx >= 0) {
        if (newlineIdx + 1 > SentinelClient::kMaxFrameBytes) {
          reply.protocolError = true;
          reply.frameTooLarge = true;
          reply.errorCode = QStringLiteral("frame-too-large");
          reply.errorMessage = QStringLiteral(
              "Sentinel IPC frame exceeded 262144 byte protocol limit.");
          return reply;
        }
        const QByteArray line = m_buffer.left(newlineIdx);
        m_buffer.remove(0, newlineIdx + 1);

        QJsonObject env;
        QString parseErr;
        if (!SentinelClient::parseEnvelopeLine(line, &env, &parseErr)) {
          reply.protocolError = true;
          reply.errorCode = QStringLiteral("invalid-frame");
          reply.errorMessage = parseErr;
          return reply;
        }

        const QString type = env.value(QStringLiteral("type")).toString();
        const QString id = env.value(QStringLiteral("id")).toString();
        if (type == QStringLiteral("event")) {
          // Ignore asynchronous events while awaiting a synchronous RPC reply.
          continue;
        }
        if (id != reqId) {
          // Only a reply correlated to this request can complete it.
          continue;
        }
        if (type == QStringLiteral("error")) {
          reply.remoteError = true;
          const QJsonObject errPayload =
              env.value(QStringLiteral("payload")).toObject();
          reply.errorCode = errPayload.value(QStringLiteral("code")).toString();
          if (reply.errorCode.isEmpty())
            reply.errorCode = QStringLiteral("protocol-error");
          reply.errorMessage =
              errPayload.value(QStringLiteral("message")).toString();
          if (reply.errorMessage.isEmpty())
            reply.errorMessage = reply.errorCode;
          reply.protocolError = true;
          return reply;
        }
        if (type == QStringLiteral("response")) {
          if (env.value(QStringLiteral("name")).toString() != name) {
            reply.protocolError = true;
            reply.errorCode = QStringLiteral("unexpected-response-name");
            reply.errorMessage =
                QStringLiteral("Sentinel replied with a different RPC name.");
            return reply;
          }
          const QJsonObject ver =
              env.value(QStringLiteral("version")).toObject();
          if (ver.value(QStringLiteral("major")).toInt(-1) !=
              SentinelClient::kProtocolMajor) {
            reply.protocolError = true;
            reply.errorCode = QStringLiteral("incompatible-major");
            reply.errorMessage =
                QStringLiteral("Sentinel IPC response major protocol version "
                               "is incompatible.");
            return reply;
          }
          reply.ok = true;
          reply.payload = env.value(QStringLiteral("payload")).toObject();
          return reply;
        }
        reply.protocolError = true;
        reply.errorCode = QStringLiteral("unexpected-envelope-type");
        reply.errorMessage =
            QStringLiteral("Unexpected IPC envelope type: %1").arg(type);
        return reply;
      }

      if (m_buffer.size() >= SentinelClient::kMaxFrameBytes) {
        reply.protocolError = true;
        reply.frameTooLarge = true;
        reply.errorCode = QStringLiteral("frame-too-large");
        reply.errorMessage = QStringLiteral(
            "Sentinel IPC frame exceeded 262144 byte protocol limit.");
        return reply;
      }

      const int remaining = static_cast<int>(m_timeoutMs - timer.elapsed());
      if (remaining <= 0)
        break;
      if (m_socket.bytesAvailable() == 0 &&
          !m_socket.waitForReadyRead(remaining)) {
        if (m_socket.bytesAvailable() > 0) {
          m_buffer.append(m_socket.read(SentinelClient::kMaxFrameBytes + 16));
          continue;
        }
        if (m_socket.error() == QLocalSocket::SocketTimeoutError) {
          reply.timedOut = true;
          reply.errorCode = QStringLiteral("read-timeout");
          reply.errorMessage =
              QStringLiteral("Timed out waiting for Sentinel IPC response.");
        } else {
          reply.errorCode = QStringLiteral("socket-closed");
          reply.errorMessage = m_socket.errorString();
        }
        return reply;
      }
      m_buffer.append(m_socket.read(SentinelClient::kMaxFrameBytes + 16));
    }

    reply.timedOut = true;
    reply.errorCode = QStringLiteral("read-timeout");
    reply.errorMessage =
        QStringLiteral("Timed out waiting for Sentinel IPC response.");
    return reply;
  }

  void close() {
    if (m_socket.state() != QLocalSocket::UnconnectedState) {
      m_socket.disconnectFromServer();
      m_socket.abort();
    }
  }

private:
  QString m_socketPath;
  int m_timeoutMs = SentinelClient::kDefaultTimeoutMs;
  QLocalSocket m_socket;
  QByteArray m_buffer;
};

} // namespace

// ─── JSON / QVariantMap Serializers ──────────────────────────────────────────

QJsonObject SentinelModelInfo::toJson() const {
  return {
      {QStringLiteral("providerId"), providerId},
      {QStringLiteral("modelId"), modelId},
      {QStringLiteral("displayName"),
       displayName.isEmpty() ? modelId : displayName},
      {QStringLiteral("installed"), installed},
      {QStringLiteral("downloadable"), downloadable},
      {QStringLiteral("selectable"), selectable},
      {QStringLiteral("active"), active},
      {QStringLiteral("sizeBytes"), sizeBytes},
      {QStringLiteral("quantization"), quantization},
      {QStringLiteral("health"), health},
      {QStringLiteral("catalogState"), catalogState},
      {QStringLiteral("reason"), reason},
      {QStringLiteral("capabilitiesSummary"), capabilitiesSummary},
      {QStringLiteral("runtimeBackend"), runtimeBackend},
  };
}

QVariantMap SentinelModelInfo::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SentinelModelOperationStatus::toJson() const {
  return {
      {QStringLiteral("active"), active},
      {QStringLiteral("pulling"), pulling},
      {QStringLiteral("component"), component},
      {QStringLiteral("activeModel"), activeModel},
      {QStringLiteral("progress"), progress},
      {QStringLiteral("statusText"), statusText},
      {QStringLiteral("errorText"), errorText},
  };
}

QVariantMap SentinelModelOperationStatus::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SentinelPermissionSummary::toJson() const {
  return {
      {QStringLiteral("verified"), verified},
      {QStringLiteral("policyState"), policyState},
      {QStringLiteral("networkMode"), networkMode},
      {QStringLiteral("telemetryReadOnly"), telemetryReadOnly},
      {QStringLiteral("explicitConsentRequiredForModelOps"),
       explicitConsentRequiredForModelOps},
      {QStringLiteral("autonomousSystemChangesBlocked"),
       autonomousSystemChangesBlocked},
      {QStringLiteral("polkitAuthoritative"), polkitAuthoritative},
      {QStringLiteral("permissionMutationSupported"),
       permissionMutationSupported},
      {QStringLiteral("summary"), summary},
      {QStringLiteral("boundaries"), toJsonArray(boundaries)},
  };
}

QVariantMap SentinelPermissionSummary::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SentinelCapabilitiesBoundary::toJson() const {
  return {
      {QStringLiteral("hardwareContractId"), hardwareContractId},
      {QStringLiteral("hardwareContractVersion"), hardwareContractVersion},
      {QStringLiteral("hardwareContractReadOnly"), hardwareContractReadOnly},
      {QStringLiteral("sentinelConsumesHardwareContract"),
       sentinelConsumesHardwareContract},
      {QStringLiteral("supportsDaemonStatus"), supportsDaemonStatus},
      {QStringLiteral("supportsModelList"), supportsModelList},
      {QStringLiteral("supportsModelCurrent"), supportsModelCurrent},
      {QStringLiteral("supportsModelSelect"), supportsModelSelect},
      {QStringLiteral("supportsOllamaPull"), supportsOllamaPull},
      {QStringLiteral("supportsOllamaRemove"), supportsOllamaRemove},
      {QStringLiteral("supportsModelStartStop"), supportsModelStartStop},
      {QStringLiteral("supportsPermissionInspection"),
       supportsPermissionInspection},
      {QStringLiteral("supportsPermissionMutation"),
       supportsPermissionMutation},
      {QStringLiteral("supportsAppLaunchFallback"), supportsAppLaunchFallback},
      {QStringLiteral("upstreamRequiredFeatures"),
       toJsonArray(upstreamRequiredFeatures)},
  };
}

QVariantMap SentinelCapabilitiesBoundary::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SentinelConnectionSnapshot::toJson() const {
  QJsonArray modelArr;
  for (const auto &m : models) {
    modelArr.append(m.toJson());
  }
  return {
      {QStringLiteral("connectionState"), connectionState},
      {QStringLiteral("installed"), installed},
      {QStringLiteral("desktopAppInstalled"), desktopAppInstalled},
      {QStringLiteral("daemonRunning"), daemonRunning},
      {QStringLiteral("reachable"), reachable},
      {QStringLiteral("protocolCompatible"), protocolCompatible},
      {QStringLiteral("protocolMajor"), protocolMajor},
      {QStringLiteral("protocolMinor"), protocolMinor},
      {QStringLiteral("protocolVersion"), protocolVersion},
      {QStringLiteral("daemonVersion"), daemonVersion},
      {QStringLiteral("uptimeMs"), uptimeMs},
      {QStringLiteral("activeRuns"), activeRuns},
      {QStringLiteral("sessions"), sessions},
      {QStringLiteral("negotiatedCapabilities"),
       toJsonArray(negotiatedCapabilities)},
      {QStringLiteral("activeProviderId"), activeProviderId},
      {QStringLiteral("activeModelId"), activeModelId},
      {QStringLiteral("inventoryState"), inventoryState},
      {QStringLiteral("inventoryErrorCode"), inventoryErrorCode},
      {QStringLiteral("models"), modelArr},
      {QStringLiteral("operationStatus"), operationStatus.toJson()},
      {QStringLiteral("permissions"), permissions.toJson()},
      {QStringLiteral("boundary"), boundary.toJson()},
      {QStringLiteral("errorCode"), errorCode},
      {QStringLiteral("errorMessage"), errorMessage},
      {QStringLiteral("verificationSource"), verificationSource},
      {QStringLiteral("capturedAtUtcMs"), capturedAtUtcMs},
  };
}

QVariantMap SentinelConnectionSnapshot::toVariantMap() const {
  return toJson().toVariantMap();
}

QJsonObject SentinelActionResult::toJson() const {
  return {
      {QStringLiteral("ok"), ok},
      {QStringLiteral("requiresConfirmation"), requiresConfirmation},
      {QStringLiteral("fallbackUsed"), fallbackUsed},
      {QStringLiteral("status"), status},
      {QStringLiteral("message"), message},
      {QStringLiteral("errorCode"), errorCode},
  };
}

QVariantMap SentinelActionResult::toVariantMap() const {
  return toJson().toVariantMap();
}

// ─── SentinelClient ──────────────────────────────────────────────────────────

SentinelClient::SentinelClient(QObject *parent) : QObject(parent) {}

void SentinelClient::setHooks(const SentinelClientHooks &hooks) {
  m_hooks = hooks;
}

void SentinelClient::setTimeoutMs(int timeoutMs) {
  m_timeoutMs = std::clamp(timeoutMs, 100, 15000);
}

void SentinelClient::setMaxRetries(int maxRetries) {
  m_maxRetries = std::clamp(maxRetries, 0, 3);
}

QString SentinelClient::defaultSocketPath() {
  return QDir::homePath() + QStringLiteral("/.sentinel/run/daemon.sock");
}

bool SentinelClient::verifyLocalSocketSecurity(const QString &socketPath,
                                               QString *errorOut) {
  if (socketPath.isEmpty()) {
    if (errorOut)
      *errorOut = QStringLiteral("Sentinel socket path is empty.");
    return false;
  }
#ifdef Q_OS_UNIX
  struct stat sockInfo{};
  if (::lstat(socketPath.toLocal8Bit().constData(), &sockInfo) != 0) {
    if (errorOut)
      *errorOut = QStringLiteral("Sentinel socket does not exist.");
    return false;
  }
  if (!S_ISSOCK(sockInfo.st_mode)) {
    if (errorOut)
      *errorOut = QStringLiteral("Sentinel IPC path is not a Unix socket.");
    return false;
  }
  if (sockInfo.st_uid != ::getuid()) {
    if (errorOut)
      *errorOut =
          QStringLiteral("Sentinel IPC socket is not owned by current user.");
    return false;
  }
  const QString parentDir = QFileInfo(socketPath).absolutePath();
  struct stat dirInfo{};
  if (::lstat(parentDir.toLocal8Bit().constData(), &dirInfo) != 0 ||
      !S_ISDIR(dirInfo.st_mode) || dirInfo.st_uid != ::getuid()) {
    if (errorOut)
      *errorOut = QStringLiteral(
          "Sentinel IPC directory is not owned by current user.");
    return false;
  }
  if ((dirInfo.st_mode & 0077U) != 0) {
    if (errorOut)
      *errorOut = QStringLiteral(
          "Sentinel IPC directory permits group or other access.");
    return false;
  }
#endif
  return true;
}

QByteArray SentinelClient::encodeRequestFrame(const QString &id,
                                              const QString &name,
                                              const QJsonObject &payload,
                                              QString *errorOut, int major,
                                              int minor) {
  if (id.isEmpty() || id.size() > 128 || name.isEmpty()) {
    if (errorOut)
      *errorOut = QStringLiteral("Invalid Sentinel IPC request id or name.");
    return {};
  }
  const QJsonObject envelope{
      {QStringLiteral("version"),
       QJsonObject{{QStringLiteral("major"), major},
                   {QStringLiteral("minor"), minor}}},
      {QStringLiteral("type"), QStringLiteral("request")},
      {QStringLiteral("id"), id},
      {QStringLiteral("name"), name},
      {QStringLiteral("payload"), payload},
  };
  const QByteArray bytes =
      QJsonDocument(envelope).toJson(QJsonDocument::Compact) + '\n';
  if (bytes.size() > kMaxFrameBytes) {
    if (errorOut)
      *errorOut = QStringLiteral(
          "Encoded Sentinel IPC request exceeds 262144 byte size limit.");
    return {};
  }
  return bytes;
}

bool SentinelClient::parseEnvelopeLine(const QByteArray &line, QJsonObject *out,
                                       QString *errorOut) {
  if (line.isEmpty()) {
    if (errorOut)
      *errorOut = QStringLiteral("Empty Sentinel IPC frame.");
    return false;
  }
  if (line.size() + 1 > kMaxFrameBytes) {
    if (errorOut)
      *errorOut =
          QStringLiteral("Sentinel IPC frame exceeds 262144 byte limit.");
    return false;
  }
  QJsonParseError parseErr;
  const QJsonDocument doc = QJsonDocument::fromJson(line, &parseErr);
  if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
    if (errorOut)
      *errorOut = QStringLiteral("Malformed JSON in Sentinel IPC frame: %1")
                      .arg(parseErr.errorString());
    return false;
  }
  const QJsonObject obj = doc.object();
  const QString type = obj.value(QStringLiteral("type")).toString();
  if (type != QStringLiteral("response") && type != QStringLiteral("error") &&
      type != QStringLiteral("event") && type != QStringLiteral("request")) {
    if (errorOut)
      *errorOut = QStringLiteral("Invalid Sentinel IPC envelope type.");
    return false;
  }
  if (!obj.value(QStringLiteral("payload")).isObject() ||
      !obj.value(QStringLiteral("version")).isObject()) {
    if (errorOut)
      *errorOut = QStringLiteral("Missing payload or version in IPC envelope.");
    return false;
  }
  if (out)
    *out = obj;
  return true;
}

QString SentinelClient::resolveSocketPath() const {
  return m_hooks.socketPath ? m_hooks.socketPath() : defaultSocketPath();
}

bool SentinelClient::isDaemonInstalled() const {
  if (m_hooks.daemonBinaryInstalled)
    return m_hooks.daemonBinaryInstalled();
  return !QStandardPaths::findExecutable(QStringLiteral("sentinel-daemon"))
              .isEmpty() ||
         !QStandardPaths::findExecutable(QStringLiteral("sentinel-cli"))
              .isEmpty() ||
         !QStandardPaths::findExecutable(QStringLiteral("sentinel")).isEmpty();
}

bool SentinelClient::isDesktopInstalled() const {
  if (m_hooks.desktopBinaryInstalled)
    return m_hooks.desktopBinaryInstalled();
  return !QStandardPaths::findExecutable(QStringLiteral("sentinel-desktop"))
              .isEmpty();
}

qint64 SentinelClient::currentUtcMs() const {
  return m_hooks.nowUtcMs ? m_hooks.nowUtcMs()
                          : QDateTime::currentMSecsSinceEpoch();
}

SentinelConnectionSnapshot SentinelClient::probeSnapshot() const {
  SentinelConnectionSnapshot snap;
  snap.capturedAtUtcMs = currentUtcMs();
  snap.installed = isDaemonInstalled() || isDesktopInstalled();
  snap.desktopAppInstalled = isDesktopInstalled();
  snap.permissions.boundaries = defaultPermissionBoundaries();
  snap.permissions.summary =
      QStringLiteral("This Sentinel IPC contract does not expose a verified "
                     "permission summary.");
  snap.boundary.upstreamRequiredFeatures = defaultUpstreamRequiredFeatures();
  snap.boundary.supportsAppLaunchFallback = snap.desktopAppInstalled;

  const QString socketPath = resolveSocketPath();
  const bool socketExists =
      !socketPath.isEmpty() && QFileInfo::exists(socketPath);

  if (!socketExists) {
    snap.connectionState = snap.installed
                               ? QStringLiteral("installed_not_running")
                               : QStringLiteral("not_installed");
    snap.verificationSource = QStringLiteral("local_probe");
    return snap;
  }

  // Socket exists on disk -> Sentinel is at least locally present.
  snap.installed = true;

  QString secErr;
  const bool secOk = m_hooks.verifySocketSecurity
                         ? m_hooks.verifySocketSecurity(socketPath, &secErr)
                         : verifyLocalSocketSecurity(socketPath, &secErr);
  if (!secOk) {
    snap.connectionState = QStringLiteral("error");
    snap.errorCode = QStringLiteral("socket-security-rejected");
    snap.errorMessage = secErr;
    snap.verificationSource = QStringLiteral("socket_security_check");
    return snap;
  }

  // Attempt bounded connection + hello handshake.
  for (int attempt = 0; attempt <= m_maxRetries; ++attempt) {
    IpcSession session(socketPath, m_timeoutMs);
    QString connErrCode;
    QString connErrMsg;
    if (!session.connectToDaemon(&connErrCode, &connErrMsg)) {
      if (connErrCode == QStringLiteral("daemon-not-running")) {
        snap.connectionState = QStringLiteral("installed_not_running");
        snap.errorCode = connErrCode;
        snap.errorMessage = connErrMsg;
        return snap;
      }
      if (attempt < m_maxRetries &&
          connErrCode == QStringLiteral("connect-timeout")) {
        continue;
      }
      snap.connectionState =
          connErrCode == QStringLiteral("peer-identity-rejected")
              ? QStringLiteral("error")
              : QStringLiteral("temporarily_unavailable");
      snap.errorCode = connErrCode;
      snap.errorMessage = connErrMsg;
      return snap;
    }

    // 1. Handshake: hello
    const auto helloRes = session.call(
        QStringLiteral("hello"),
        QJsonObject{
            {QStringLiteral("client_id"), QStringLiteral("ro-control")},
            {QStringLiteral("major"), kProtocolMajor},
            {QStringLiteral("minor"), kProtocolMinor},
            {QStringLiteral("capabilities"),
             QJsonArray{QStringLiteral("model-selection")}},
        });
    if (!helloRes.ok) {
      session.close();
      if (helloRes.errorCode == QStringLiteral("incompatible-major")) {
        snap.connectionState = QStringLiteral("protocol_incompatible");
        snap.protocolCompatible = false;
        snap.errorCode = helloRes.errorCode;
        snap.errorMessage = helloRes.errorMessage;
        return snap;
      }
      if (helloRes.timedOut) {
        if (attempt < m_maxRetries)
          continue;
        snap.connectionState = QStringLiteral("temporarily_unavailable");
      } else {
        snap.connectionState = QStringLiteral("error");
      }
      snap.errorCode = helloRes.errorCode;
      snap.errorMessage = helloRes.errorMessage;
      return snap;
    }

    snap.reachable = true;
    snap.daemonRunning = true;
    snap.protocolMajor =
        helloRes.payload.value(QStringLiteral("major")).toInt();
    snap.protocolMinor =
        helloRes.payload.value(QStringLiteral("minor")).toInt(-1);
    snap.protocolVersion =
        QStringLiteral("%1.%2").arg(snap.protocolMajor).arg(snap.protocolMinor);
    snap.daemonVersion =
        helloRes.payload.value(QStringLiteral("daemon_version")).toString();
    if (snap.daemonVersion.isEmpty())
      snap.daemonVersion = QStringLiteral("unknown");

    if (snap.protocolMajor != kProtocolMajor || snap.protocolMinor < 0) {
      session.close();
      snap.connectionState = QStringLiteral("protocol_incompatible");
      snap.protocolCompatible = false;
      snap.errorCode = QStringLiteral("incompatible-major");
      snap.errorMessage =
          QStringLiteral("Sentinel daemon reported unsupported IPC version %1.")
              .arg(snap.protocolVersion);
      return snap;
    }

    snap.protocolCompatible = true;
    snap.connectionState = QStringLiteral("reachable");
    snap.verificationSource = QStringLiteral("sentinel_ipc_v1");

    const QJsonArray capsArr =
        helloRes.payload.value(QStringLiteral("capabilities")).toArray();
    for (const auto &v : capsArr) {
      const QString c = v.toString();
      if (!c.isEmpty() && !snap.negotiatedCapabilities.contains(c)) {
        snap.negotiatedCapabilities.append(c);
      }
    }

    const auto invalidateSnapshot = [&snap](const QString &code) {
      snap.connectionState = QStringLiteral("temporarily_unavailable");
      snap.reachable = false;
      snap.daemonRunning = false;
      snap.errorCode = code;
      snap.errorMessage =
          QStringLiteral("Sentinel snapshot could not be completed.");
      snap.inventoryState = QStringLiteral("unavailable");
      snap.inventoryErrorCode = code;
      snap.models.clear();
      snap.activeProviderId.clear();
      snap.activeModelId.clear();
      snap.negotiatedCapabilities.clear();
      snap.boundary.supportsDaemonStatus = false;
      snap.boundary.supportsModelCurrent = false;
      snap.boundary.supportsModelList = false;
      snap.boundary.supportsModelSelect = false;
      snap.uptimeMs = 0;
      snap.activeRuns = 0;
      snap.sessions = 0;
    };

    // Only hello and daemon.status carry a generation in IPC 1.1.
    const auto statusRes = session.call(QStringLiteral("daemon.status"), {});
    if (!statusRes.ok && !statusRes.remoteError) {
      invalidateSnapshot(statusRes.errorCode);
      return snap;
    }
    const auto helloGeneration =
        helloRes.payload.value(QStringLiteral("server_generation")).toString();
    const auto statusGeneration =
        statusRes.payload.value(QStringLiteral("server_generation")).toString();
    if (statusRes.ok && helloGeneration != statusGeneration) {
      invalidateSnapshot(QStringLiteral("generation-changed"));
      return snap;
    }
    if (statusRes.ok) {
      snap.boundary.supportsDaemonStatus = true;
      snap.daemonRunning =
          statusRes.payload.value(QStringLiteral("running")).toBool(true);
      snap.uptimeMs =
          statusRes.payload.value(QStringLiteral("uptime_ms")).toInteger(0);
      snap.activeRuns =
          statusRes.payload.value(QStringLiteral("active_runs")).toInt(0);
      snap.sessions =
          statusRes.payload.value(QStringLiteral("sessions")).toInt(0);
      const QString dv =
          statusRes.payload.value(QStringLiteral("daemon_version")).toString();
      if (!dv.isEmpty())
        snap.daemonVersion = dv;
    }

    // 3. model.current (read-only)
    const auto currentRes = session.call(QStringLiteral("model.current"), {});
    if (!currentRes.ok && !currentRes.remoteError) {
      invalidateSnapshot(currentRes.errorCode);
      return snap;
    }
    if (currentRes.ok) {
      snap.boundary.supportsModelCurrent = true;
      snap.activeProviderId =
          currentRes.payload.value(QStringLiteral("provider_id")).toString();
      snap.activeModelId =
          currentRes.payload.value(QStringLiteral("model_id")).toString();
    }

    // 4. model.list (read-only)
    const auto listRes = session.call(QStringLiteral("model.list"), {});
    if (!listRes.ok && !listRes.remoteError) {
      invalidateSnapshot(listRes.errorCode);
      return snap;
    }
    const auto modelsValue = listRes.payload.value(QStringLiteral("models"));
    if (!listRes.ok) {
      snap.inventoryErrorCode = listRes.errorCode;
    } else if (!modelsValue.isArray()) {
      snap.inventoryState = QStringLiteral("invalid");
      snap.inventoryErrorCode = QStringLiteral("invalid-model-list");
    } else {
      snap.boundary.supportsModelList = true;
      snap.boundary.supportsModelSelect = snap.negotiatedCapabilities.contains(
          QStringLiteral("model-selection"));
      const auto modelsArr = modelsValue.toArray();
      snap.inventoryState = modelsArr.isEmpty() ? QStringLiteral("empty")
                                                : QStringLiteral("available");
      QSet<QPair<QString, QString>> seen;
      for (const auto &val : modelsArr) {
        const QJsonObject obj = val.toObject();
        SentinelModelInfo m;
        m.providerId = obj.value(QStringLiteral("provider_id")).toString();
        m.modelId = obj.value(QStringLiteral("model_id")).toString();
        const auto identity = qMakePair(m.providerId, m.modelId);
        if (!isValidIdentifier(m.providerId) || !isValidIdentifier(m.modelId) ||
            seen.contains(identity)) {
          snap.inventoryState = QStringLiteral("invalid");
          snap.inventoryErrorCode = QStringLiteral("invalid-model-identity");
          snap.models.clear();
          snap.boundary.supportsModelSelect = false;
          break;
        }
        seen.insert(identity);
        m.displayName = obj.value(QStringLiteral("display_name")).toString();
        if (m.displayName.isEmpty())
          m.displayName = m.modelId;
        m.health = obj.value(QStringLiteral("health"))
                       .toString(QStringLiteral("unknown"));
        m.catalogState = obj.value(QStringLiteral("catalog"))
                             .toString(QStringLiteral("unknown"));
        m.reason = obj.value(QStringLiteral("reason")).toString();
        m.capabilitiesSummary =
            obj.value(QStringLiteral("capabilities")).toString();
        m.sizeBytes = obj.value(QStringLiteral("size_bytes")).toInteger(-1);
        m.quantization = obj.value(QStringLiteral("quantization")).toString();
        if (m.quantization.isEmpty())
          m.quantization = extractQuantization(m.modelId);
        // model.list can contain catalog identifiers with no installation
        // metadata.
        const QString catalog = m.catalogState.toLower();
        m.installed = obj.value(QStringLiteral("installed"))
                          .toBool(catalog == QStringLiteral("local"));
        m.downloadable =
            obj.value(QStringLiteral("downloadable")).toBool(false);
        m.selectable =
            isValidIdentifier(m.providerId) && isValidIdentifier(m.modelId) &&
            (m.installed ||
             (!m.downloadable && catalog != QStringLiteral("downloadable")));
        m.active =
            (!snap.activeModelId.isEmpty() && m.modelId == snap.activeModelId &&
             (snap.activeProviderId.isEmpty() ||
              m.providerId == snap.activeProviderId));
        // IPC model.list identifies a provider, not its compute backend.
        snap.models.append(m);
      }
    }

    // 5. model.helper_state (ollamaPuller — read-only download/removal status)
    const auto pullerRes =
        session.call(QStringLiteral("model.helper_state"),
                     QJsonObject{{QStringLiteral("component"),
                                  QStringLiteral("ollamaPuller")}});
    if (!pullerRes.ok && !pullerRes.remoteError) {
      invalidateSnapshot(pullerRes.errorCode);
      return snap;
    }
    if (pullerRes.ok) {
      const QJsonObject props =
          pullerRes.payload.value(QStringLiteral("properties")).toObject();
      snap.operationStatus.component = QStringLiteral("ollamaPuller");
      snap.operationStatus.pulling =
          props.value(QStringLiteral("pulling")).toBool(false);
      snap.operationStatus.active = snap.operationStatus.pulling;
      snap.operationStatus.activeModel =
          props.value(QStringLiteral("activeModel")).toString();
      snap.operationStatus.progress =
          std::clamp(props.value(QStringLiteral("progress")).toInt(0), 0, 100);
      snap.operationStatus.statusText =
          props.value(QStringLiteral("statusText")).toString();
      snap.operationStatus.errorText =
          props.value(QStringLiteral("errorText")).toString();
    }

    session.close();

    if (snap.boundary.supportsDaemonStatus || snap.boundary.supportsModelList ||
        snap.boundary.supportsModelCurrent) {
      snap.connectionState = QStringLiteral("capabilities_available");
    } else {
      snap.connectionState = QStringLiteral("reachable");
    }
    return snap;
  }

  snap.connectionState = QStringLiteral("temporarily_unavailable");
  return snap;
}

SentinelActionResult
SentinelClient::sendConfirmedCommand(const QString &commandName,
                                     const QJsonObject &payload, bool confirmed,
                                     const QString &actionLabel) const {
  SentinelActionResult result;
  if (!confirmed) {
    result.ok = false;
    result.requiresConfirmation = true;
    result.status = QStringLiteral("confirmation_required");
    result.message =
        QStringLiteral("Explicit user confirmation is required before %1.")
            .arg(actionLabel);
    return result;
  }

  const QString socketPath = resolveSocketPath();
  if (socketPath.isEmpty() || !QFileInfo::exists(socketPath)) {
    result.ok = false;
    result.status = QStringLiteral("unavailable");
    result.errorCode = QStringLiteral("daemon-not-running");
    result.message =
        QStringLiteral("Sentinel daemon is not running; cannot %1.")
            .arg(actionLabel);
    return result;
  }

  QString secErr;
  const bool secOk = m_hooks.verifySocketSecurity
                         ? m_hooks.verifySocketSecurity(socketPath, &secErr)
                         : verifyLocalSocketSecurity(socketPath, &secErr);
  if (!secOk) {
    result.ok = false;
    result.status = QStringLiteral("failed");
    result.errorCode = QStringLiteral("socket-security-rejected");
    result.message = secErr;
    return result;
  }

  IpcSession session(socketPath, m_timeoutMs);
  QString connErrCode;
  QString connErrMsg;
  if (!session.connectToDaemon(&connErrCode, &connErrMsg)) {
    result.ok = false;
    result.status = QStringLiteral("unavailable");
    result.errorCode = connErrCode;
    result.message = connErrMsg;
    return result;
  }

  const auto helloRes = session.call(
      QStringLiteral("hello"),
      QJsonObject{
          {QStringLiteral("client_id"), QStringLiteral("ro-control")},
          {QStringLiteral("major"), kProtocolMajor},
          {QStringLiteral("minor"), kProtocolMinor},
          {QStringLiteral("capabilities"),
           QJsonArray{QStringLiteral("model-selection")}},
      });
  if (!helloRes.ok) {
    session.close();
    result.ok = false;
    result.status = QStringLiteral("protocol_error");
    result.errorCode = helloRes.errorCode;
    result.message = helloRes.errorMessage;
    return result;
  }

  if (helloRes.payload.value(QStringLiteral("major")).toInt(-1) !=
          kProtocolMajor ||
      helloRes.payload.value(QStringLiteral("minor")).toInt(-1) < 0) {
    result.status = QStringLiteral("protocol_error");
    result.errorCode = QStringLiteral("incompatible-hello");
    result.message =
        QStringLiteral("Sentinel reported an incompatible IPC version.");
    return result;
  }

  const auto cmdRes = session.call(commandName, payload);
  session.close();
  if (!cmdRes.ok) {
    result.ok = false;
    result.status = cmdRes.remoteError ? QStringLiteral("failed")
                                       : QStringLiteral("outcome_unknown");
    result.errorCode = cmdRes.errorCode;
    result.message =
        cmdRes.remoteError
            ? cmdRes.errorMessage
            : QStringLiteral("Sentinel did not confirm the outcome. Refresh "
                             "model state before retrying. %1")
                  .arg(cmdRes.errorMessage);
    return result;
  }

  if (commandName == QStringLiteral("model.select") &&
      (cmdRes.payload.value(QStringLiteral("provider_id")) !=
           payload.value(QStringLiteral("provider_id")) ||
       cmdRes.payload.value(QStringLiteral("model_id")) !=
           payload.value(QStringLiteral("model_id")))) {
    result.status = QStringLiteral("outcome_unknown");
    result.errorCode = QStringLiteral("selection-response-mismatch");
    result.message =
        QStringLiteral("Sentinel did not confirm the selected model. Refresh "
                       "model state before retrying.");
    return result;
  }

  if (commandName == QStringLiteral("model.helper_action") &&
      !cmdRes.payload.value(QStringLiteral("accepted")).toBool(false)) {
    result.ok = false;
    result.status = QStringLiteral("failed");
    result.errorCode = QStringLiteral("action-rejected");
    result.message =
        QStringLiteral("Sentinel declined the requested model action.");
    return result;
  }

  result.ok = true;
  result.status = QStringLiteral("completed");
  result.message =
      QStringLiteral("Sentinel accepted request to %1.").arg(actionLabel);
  return result;
}

SentinelActionResult SentinelClient::selectModel(const QString &providerId,
                                                 const QString &modelId,
                                                 bool confirmed) const {
  if (!isValidIdentifier(providerId) || !isValidIdentifier(modelId)) {
    return SentinelActionResult{
        false,
        false,
        false,
        QStringLiteral("failed"),
        QStringLiteral("Invalid provider or model identifier."),
        QStringLiteral("invalid-identifier"),
    };
  }
  return sendConfirmedCommand(
      QStringLiteral("model.select"),
      QJsonObject{{QStringLiteral("provider_id"), providerId},
                  {QStringLiteral("model_id"), modelId}},
      confirmed, QStringLiteral("select Sentinel model '%1'").arg(modelId));
}

SentinelActionResult SentinelClient::pullOllamaModel(const QString &modelId,
                                                     bool confirmed) const {
  if (!isValidIdentifier(modelId)) {
    return SentinelActionResult{
        false,
        false,
        false,
        QStringLiteral("failed"),
        QStringLiteral("Invalid model identifier."),
        QStringLiteral("invalid-identifier"),
    };
  }
  return sendConfirmedCommand(
      QStringLiteral("model.helper_action"),
      QJsonObject{{QStringLiteral("component"), QStringLiteral("ollamaPuller")},
                  {QStringLiteral("action"), QStringLiteral("pull")},
                  {QStringLiteral("value"), modelId}},
      confirmed,
      QStringLiteral("download model '%1' via Sentinel").arg(modelId));
}

SentinelActionResult SentinelClient::cancelOllamaPull(bool confirmed) const {
  return sendConfirmedCommand(
      QStringLiteral("model.helper_action"),
      QJsonObject{{QStringLiteral("component"), QStringLiteral("ollamaPuller")},
                  {QStringLiteral("action"), QStringLiteral("cancel")},
                  {QStringLiteral("value"), QString()}},
      confirmed, QStringLiteral("cancel active Sentinel model download"));
}

SentinelActionResult SentinelClient::removeOllamaModel(const QString &modelId,
                                                       bool confirmed) const {
  if (!isValidIdentifier(modelId)) {
    return SentinelActionResult{
        false,
        false,
        false,
        QStringLiteral("failed"),
        QStringLiteral("Invalid model identifier."),
        QStringLiteral("invalid-identifier"),
    };
  }
  return sendConfirmedCommand(
      QStringLiteral("model.helper_action"),
      QJsonObject{{QStringLiteral("component"), QStringLiteral("ollamaPuller")},
                  {QStringLiteral("action"), QStringLiteral("removeModel")},
                  {QStringLiteral("value"), modelId},
                  {QStringLiteral("confirmation"), modelId}},
      confirmed, QStringLiteral("remove model '%1' via Sentinel").arg(modelId));
}

SentinelActionResult SentinelClient::launchSentinelApp(bool confirmed) const {
  SentinelActionResult result;
  if (!confirmed) {
    result.ok = false;
    result.requiresConfirmation = true;
    result.status = QStringLiteral("confirmation_required");
    result.message = QStringLiteral(
        "Explicit user confirmation is required before launching Sentinel.");
    return result;
  }
  if (!isDesktopInstalled()) {
    result.ok = false;
    result.status = QStringLiteral("unavailable");
    result.errorCode = QStringLiteral("sentinel-desktop-not-installed");
    result.message =
        QStringLiteral("Sentinel desktop application is not installed.");
    return result;
  }
  bool launched = false;
  if (m_hooks.launchDesktopApp) {
    launched = m_hooks.launchDesktopApp();
  } else {
    const QString exe =
        QStandardPaths::findExecutable(QStringLiteral("sentinel-desktop"));
    launched = !exe.isEmpty() && QProcess::startDetached(exe, {});
  }
  result.ok = launched;
  result.fallbackUsed = launched;
  result.status =
      launched ? QStringLiteral("launched_app") : QStringLiteral("failed");
  result.message =
      launched
          ? QStringLiteral("Opened Sentinel desktop application.")
          : QStringLiteral("Failed to launch Sentinel desktop application.");
  return result;
}

} // namespace RoControl
