#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <functional>
#include <limits>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

#include "backend/ai/airuntimecenter.h"
#include "backend/ai/modelcompatibility.h"
#include "backend/ai/sentinelclient.h"
#include "backend/store/repometadata.h"

using namespace RoControl;

namespace {

class MockSentinelServerThread : public QThread {
public:
  using Handler = std::function<QByteArray(const QJsonObject &request)>;

  MockSentinelServerThread(QString socketPath, Handler handler)
      : m_socketPath(std::move(socketPath)), m_handler(std::move(handler)) {}
  ~MockSentinelServerThread() override { stopServer(); }

  bool waitReady(int timeoutMs = 2000) {
    QElapsedTimer t;
    t.start();
    while (!m_ready.load() && !m_failed.load() && t.elapsed() < timeoutMs) {
      QThread::msleep(5);
    }
    return m_ready.load();
  }

  void stopServer() {
    quit();
    wait(2000);
  }

protected:
  void run() override {
    QLocalServer server;
    QLocalServer::removeServer(m_socketPath);
    if (!server.listen(m_socketPath)) {
      m_failed.store(true);
      return;
    }
    QObject::connect(&server, &QLocalServer::newConnection, &server, [&]() {
      while (auto *sock = server.nextPendingConnection()) {
        auto buf = std::make_shared<QByteArray>();
        QObject::connect(
            sock, &QLocalSocket::readyRead, sock, [this, sock, buf]() {
              buf->append(sock->readAll());
              while (true) {
                const qsizetype nl = buf->indexOf('\n');
                if (nl < 0)
                  break;
                const QByteArray line = buf->left(nl);
                buf->remove(0, nl + 1);
                const QJsonObject req = QJsonDocument::fromJson(line).object();
                if (m_handler) {
                  const QByteArray resp = m_handler(req);
                  if (!resp.isEmpty()) {
                    sock->write(resp);
                    sock->flush();
                  }
                }
              }
            });
        QObject::connect(sock, &QLocalSocket::disconnected, sock,
                         &QLocalSocket::deleteLater);
      }
    });
    m_ready.store(true);
    exec();
    server.close();
  }

private:
  QString m_socketPath;
  Handler m_handler;
  std::atomic<bool> m_ready{false};
  std::atomic<bool> m_failed{false};
};

QByteArray makeEnvelope(const QString &type, const QString &id,
                        const QString &name, const QJsonObject &payload,
                        int major = 1, int minor = 1) {
  const QJsonObject env{
      {QStringLiteral("version"),
       QJsonObject{{QStringLiteral("major"), major},
                   {QStringLiteral("minor"), minor}}},
      {QStringLiteral("type"), type},
      {QStringLiteral("id"), id},
      {QStringLiteral("name"), name},
      {QStringLiteral("payload"), payload},
  };
  return QJsonDocument(env).toJson(QJsonDocument::Compact) + '\n';
}

QString createPrivateSocketDir(QTemporaryDir &tmp) {
  const QString path = tmp.path();
#ifdef Q_OS_UNIX
  ::chmod(path.toLocal8Bit().constData(), 0700);
#endif
  return path;
}

} // namespace

class TestSentinelIntegration : public QObject {
  Q_OBJECT

private slots:
  void testNotInstalledAndInstalledNotRunning() {
    SentinelClient client;
    SentinelClientHooks hooks;
    hooks.socketPath = []() {
      return QStringLiteral("/tmp/nonexistent-roc-sentinel.sock");
    };
    hooks.daemonBinaryInstalled = []() { return false; };
    hooks.desktopBinaryInstalled = []() { return false; };
    client.setHooks(hooks);

    const auto notInst = client.probeSnapshot();
    QCOMPARE(notInst.connectionState, QStringLiteral("not_installed"));
    QVERIFY(!notInst.installed);
    QVERIFY(!notInst.reachable);
    QVERIFY(!notInst.permissions.verified);
    QVERIFY(notInst.permissions.polkitAuthoritative);
    QVERIFY(notInst.permissions.telemetryReadOnly);

    hooks.daemonBinaryInstalled = []() { return true; };
    hooks.desktopBinaryInstalled = []() { return true; };
    client.setHooks(hooks);
    const auto notRunning = client.probeSnapshot();
    QCOMPARE(notRunning.connectionState,
             QStringLiteral("installed_not_running"));
    QVERIFY(notRunning.installed);
    QVERIFY(notRunning.desktopAppInstalled);
    QVERIFY(!notRunning.reachable);
  }

  void testFullHandshakeModelsAndCommandsOverUnixSocket() {
    QTemporaryDir tmp(QStringLiteral("/tmp/roc-s-XXXXXX"));
    QVERIFY(tmp.isValid());
    const QString sockPath =
        createPrivateSocketDir(tmp) + QStringLiteral("/d.sock");

    QMutex actionMutex;
    QString lastSelectedModel;
    QString lastPulledModel;
    std::atomic<int> attemptedPermissionQueries{0};

    MockSentinelServerThread server(
        sockPath, [&](const QJsonObject &req) -> QByteArray {
          const QString id = req.value(QStringLiteral("id")).toString();
          const QString name = req.value(QStringLiteral("name")).toString();
          const QJsonObject payload =
              req.value(QStringLiteral("payload")).toObject();

          if (name == QStringLiteral("hello")) {
            return makeEnvelope(
                QStringLiteral("response"), id, name,
                QJsonObject{
                    {QStringLiteral("major"), 1},
                    {QStringLiteral("minor"), 1},
                    {QStringLiteral("daemon_version"),
                     QStringLiteral("1.0.0-rc.8")},
                    {QStringLiteral("capabilities"),
                     QJsonArray{QStringLiteral("chat"),
                                QStringLiteral("model-selection"),
                                QStringLiteral("approval")}},
                });
          }
          if (name == QStringLiteral("daemon.status")) {
            return makeEnvelope(
                QStringLiteral("response"), id, name,
                QJsonObject{
                    {QStringLiteral("running"), true},
                    {QStringLiteral("daemon_version"),
                     QStringLiteral("1.0.0-rc.8")},
                    {QStringLiteral("endpoint"),
                     sockPath}, // Must be stripped from public JSON!
                    {QStringLiteral("uptime_ms"), 42000},
                    {QStringLiteral("active_runs"), 1},
                    {QStringLiteral("sessions"), 3},
                });
          }
          if (name == QStringLiteral("model.current")) {
            return makeEnvelope(
                QStringLiteral("response"), id, name,
                QJsonObject{
                    {QStringLiteral("provider_id"), QStringLiteral("ollama")},
                    {QStringLiteral("model_id"),
                     QStringLiteral("qwen2.5:7b-q4_K_M")}});
          }
          if (name == QStringLiteral("model.list")) {
            return makeEnvelope(
                QStringLiteral("response"), id, name,
                QJsonObject{{QStringLiteral("models"),
                             QJsonArray{
                                 QJsonObject{
                                     {QStringLiteral("provider_id"),
                                      QStringLiteral("ollama")},
                                     {QStringLiteral("model_id"),
                                      QStringLiteral("qwen2.5:7b-q4_K_M")},
                                     {QStringLiteral("health"),
                                      QStringLiteral("ready")},
                                     {QStringLiteral("catalog"),
                                      QStringLiteral("local")},
                                     {QStringLiteral("size_bytes"),
                                      qint64(4800) * 1024 * 1024},
                                 },
                                 QJsonObject{
                                     {QStringLiteral("provider_id"),
                                      QStringLiteral("ollama")},
                                     {QStringLiteral("model_id"),
                                      QStringLiteral("llama3.1:70b-q4_K_M")},

                                 },
                             }}});
          }
          if (name == QStringLiteral("model.helper_state")) {
            return makeEnvelope(
                QStringLiteral("response"), id, name,
                QJsonObject{{QStringLiteral("component"),
                             QStringLiteral("ollamaPuller")},
                            {QStringLiteral("properties"),
                             QJsonObject{
                                 {QStringLiteral("pulling"), true},
                                 {QStringLiteral("activeModel"),
                                  QStringLiteral("mistral:7b")},
                                 {QStringLiteral("progress"), 65},
                                 {QStringLiteral("statusText"),
                                  QStringLiteral("Downloading layer")},
                                 {QStringLiteral("errorText"), QString()},
                             }}});
          }
          if (name == QStringLiteral("desktop.settings_service")) {
            ++attemptedPermissionQueries;
          }
          if (name == QStringLiteral("model.select")) {
            const QMutexLocker lock(&actionMutex);
            lastSelectedModel =
                payload.value(QStringLiteral("model_id")).toString();
            return makeEnvelope(QStringLiteral("response"), id, name, payload);
          }
          if (name == QStringLiteral("model.helper_action")) {
            const QMutexLocker lock(&actionMutex);
            const auto value = payload.value(QStringLiteral("value"));
            const bool removing = payload.value(QStringLiteral("action")) ==
                                  QStringLiteral("removeModel");
            if (!removing)
              lastPulledModel = value.toString();
            const bool accepted =
                !removing ||
                payload.value(QStringLiteral("confirmation")) == value;
            return makeEnvelope(
                QStringLiteral("response"), id, name,
                QJsonObject{{QStringLiteral("accepted"), accepted}});
          }
          return makeEnvelope(QStringLiteral("error"), id,
                              QStringLiteral("ProtocolError"),
                              QJsonObject{{QStringLiteral("code"),
                                           QStringLiteral("unknown-command")}});
        });

    server.start();
    QVERIFY(server.waitReady());

    SentinelClient client;
    SentinelClientHooks hooks;
    hooks.socketPath = [&]() { return sockPath; };
    hooks.daemonBinaryInstalled = []() { return true; };
    hooks.desktopBinaryInstalled = []() { return true; };
    client.setHooks(hooks);

    const auto snap = client.probeSnapshot();
    QCOMPARE(snap.connectionState, QStringLiteral("capabilities_available"));
    QVERIFY(snap.reachable);
    QVERIFY(snap.protocolCompatible);
    QCOMPARE(snap.protocolVersion, QStringLiteral("1.1"));
    QCOMPARE(snap.daemonVersion, QStringLiteral("1.0.0-rc.8"));
    QCOMPARE(snap.activeProviderId, QStringLiteral("ollama"));
    QCOMPARE(snap.activeModelId, QStringLiteral("qwen2.5:7b-q4_K_M"));
    QCOMPARE(snap.models.size(), 2);
    QVERIFY(snap.models.at(0).active);
    QCOMPARE(snap.models.at(0).quantization, QStringLiteral("Q4_K_M"));
    QVERIFY(snap.operationStatus.pulling);
    QCOMPARE(snap.operationStatus.progress, 65);
    QVERIFY(!snap.permissions.verified);
    QVERIFY(!snap.boundary.supportsPermissionInspection);
    QCOMPARE(attemptedPermissionQueries.load(), 0);
    QVERIFY(!snap.models.at(1).installed);
    QVERIFY(snap.models.at(1).selectable);
    QCOMPARE(snap.models.at(1).sizeBytes, -1);
    QVERIFY(snap.permissions.polkitAuthoritative);
    QVERIFY(snap.permissions.telemetryReadOnly);
    QVERIFY(!snap.boundary.sentinelConsumesHardwareContract);

    // Public JSON MUST NOT leak local socket path or daemon endpoint key!
    const QJsonObject snapObj = snap.toJson();
    const QByteArray jsonBytes =
        QJsonDocument(snapObj).toJson(QJsonDocument::Compact);
    QVERIFY(!jsonBytes.contains(sockPath.toUtf8()));
    QVERIFY(!snapObj.contains(QStringLiteral("endpoint")));
    QVERIFY(!jsonBytes.contains("ipcSocketPath"));

    // User confirmation enforcement: confirmed=false must fail closed.
    const auto unconfirmedSelect = client.selectModel(
        QStringLiteral("ollama"), QStringLiteral("llama3.1:70b-q4_K_M"), false);
    QVERIFY(!unconfirmedSelect.ok);
    QVERIFY(unconfirmedSelect.requiresConfirmation);
    {
      const QMutexLocker lock(&actionMutex);
      QVERIFY(lastSelectedModel.isEmpty());
    }

    const auto confirmedSelect = client.selectModel(
        QStringLiteral("ollama"), QStringLiteral("llama3.1:70b-q4_K_M"), true);
    QVERIFY(confirmedSelect.ok);
    {
      const QMutexLocker lock(&actionMutex);
      QCOMPARE(lastSelectedModel, QStringLiteral("llama3.1:70b-q4_K_M"));
    }

    const auto unconfirmedPull =
        client.pullOllamaModel(QStringLiteral("gemma2:9b"), false);
    QVERIFY(!unconfirmedPull.ok);
    QVERIFY(unconfirmedPull.requiresConfirmation);
    {
      const QMutexLocker lock(&actionMutex);
      QVERIFY(lastPulledModel.isEmpty());
    }

    const auto confirmedPull =
        client.pullOllamaModel(QStringLiteral("gemma2:9b"), true);
    QVERIFY(confirmedPull.ok);
    {
      const QMutexLocker lock(&actionMutex);
      QCOMPARE(lastPulledModel, QStringLiteral("gemma2:9b"));
    }

    const auto unconfirmedRemove =
        client.removeOllamaModel(QStringLiteral("gemma2:9b"), false);
    QVERIFY(unconfirmedRemove.requiresConfirmation);
    QVERIFY(client.removeOllamaModel(QStringLiteral("gemma2:9b"), true).ok);

    server.stopServer();
  }

  void testProtocolIncompatibleMalformedOversizedAndTimeout() {
    QTemporaryDir tmp(QStringLiteral("/tmp/roc-e-XXXXXX"));
    QVERIFY(tmp.isValid());
    const QString dir = createPrivateSocketDir(tmp);

    // 1. Incompatible major version
    {
      const QString sockPath = dir + QStringLiteral("/incompat.sock");
      MockSentinelServerThread server(sockPath, [](const QJsonObject &req) {
        return makeEnvelope(QStringLiteral("error"),
                            req.value(QStringLiteral("id")).toString(),
                            QStringLiteral("ProtocolError"),
                            QJsonObject{{QStringLiteral("code"),
                                         QStringLiteral("incompatible-major")}},
                            2, 0);
      });
      server.start();
      QVERIFY(server.waitReady());

      SentinelClient client;
      SentinelClientHooks hooks;
      hooks.socketPath = [&]() { return sockPath; };
      client.setHooks(hooks);
      const auto snap = client.probeSnapshot();
      QCOMPARE(snap.connectionState, QStringLiteral("protocol_incompatible"));
      QVERIFY(!snap.protocolCompatible);
      server.stopServer();
    }

    // 2. Malformed JSON response
    {
      const QString sockPath = dir + QStringLiteral("/badjson.sock");
      MockSentinelServerThread server(sockPath, [](const QJsonObject &) {
        return QByteArray("{not-valid-json\n");
      });
      server.start();
      QVERIFY(server.waitReady());

      SentinelClient client;
      SentinelClientHooks hooks;
      hooks.socketPath = [&]() { return sockPath; };
      client.setHooks(hooks);
      const auto snap = client.probeSnapshot();
      QCOMPARE(snap.connectionState, QStringLiteral("error"));
      QCOMPARE(snap.errorCode, QStringLiteral("invalid-frame"));
      server.stopServer();
    }

    // 3. Oversized frame (> 262144 bytes)
    {
      const QString sockPath = dir + QStringLiteral("/huge.sock");
      MockSentinelServerThread server(sockPath, [](const QJsonObject &) {
        return QByteArray(SentinelClient::kMaxFrameBytes + 1024, 'x') + '\n';
      });
      server.start();
      QVERIFY(server.waitReady());

      SentinelClient client;
      SentinelClientHooks hooks;
      hooks.socketPath = [&]() { return sockPath; };
      client.setHooks(hooks);
      const auto snap = client.probeSnapshot();
      QCOMPARE(snap.connectionState, QStringLiteral("error"));
      QCOMPARE(snap.errorCode, QStringLiteral("frame-too-large"));
      server.stopServer();
    }

    // 4. Silent server timeout -> temporarily_unavailable
    {
      const QString sockPath = dir + QStringLiteral("/timeout.sock");
      MockSentinelServerThread server(sockPath, [](const QJsonObject &) {
        return QByteArray(); // no reply
      });
      server.start();
      QVERIFY(server.waitReady());

      SentinelClient client;
      client.setTimeoutMs(200);
      client.setMaxRetries(0);
      SentinelClientHooks hooks;
      hooks.socketPath = [&]() { return sockPath; };
      client.setHooks(hooks);
      const auto snap = client.probeSnapshot();
      QCOMPARE(snap.connectionState, QStringLiteral("temporarily_unavailable"));
      server.stopServer();
    }
  }

  void testReadOnlyProbeStopsAfterConnectionFailureAndCanReconnect() {
    QTemporaryDir tmp(QStringLiteral("/tmp/roc-r-XXXXXX"));
    QVERIFY(tmp.isValid());
    const QString path =
        createPrivateSocketDir(tmp) + QStringLiteral("/d.sock");
    std::atomic<bool> respond{false};
    std::atomic<int> calls{0};
    MockSentinelServerThread server(path, [&](const QJsonObject &req) {
      const QString id = req.value(QStringLiteral("id")).toString();
      const QString name = req.value(QStringLiteral("name")).toString();
      if (name == QStringLiteral("hello")) {
        return makeEnvelope(
            QStringLiteral("response"), id, name,
            {{QStringLiteral("major"), 1}, {QStringLiteral("minor"), 1}});
      }
      ++calls;
      if (!respond.load())
        return QByteArray{};
      return makeEnvelope(QStringLiteral("response"), id, name, {});
    });
    server.start();
    QVERIFY(server.waitReady());
    SentinelClient client;
    SentinelClientHooks hooks;
    hooks.socketPath = [path]() { return path; };
    client.setHooks(hooks);
    client.setTimeoutMs(150);
    const auto failed = client.probeSnapshot();
    QCOMPARE(failed.connectionState, QStringLiteral("temporarily_unavailable"));
    QCOMPARE(failed.errorCode, QStringLiteral("read-timeout"));
    QCOMPARE(calls.load(), 1);
    respond = true;
    QCOMPARE(client.probeSnapshot().connectionState,
             QStringLiteral("capabilities_available"));
    QCOMPARE(calls.load(), 5);
  }

  void testInventoryEvidenceAndGeneration() {
    QTemporaryDir tmp(QStringLiteral("/tmp/roc-i-XXXXXX"));
    QVERIFY(tmp.isValid());
    const QString path =
        createPrivateSocketDir(tmp) + QStringLiteral("/d.sock");
    std::atomic<int> scenario{0};
    MockSentinelServerThread server(path, [&](const QJsonObject &req) {
      const auto id = req.value("id").toString();
      const auto name = req.value("name").toString();
      QJsonObject payload;
      if (name == "hello")
        payload = {{"major", 1}, {"minor", 1}, {"server_generation", "first"}};
      else if (name == "daemon.status")
        payload = {{"server_generation", scenario == 4 ? "second" : "first"}};
      else if (name == "model.list") {
        if (scenario == 1)
          return makeEnvelope("error", id, name,
                              {{"code", "permission-denied"}});
        if (scenario == 2)
          payload = {{"models", "invalid"}};
        else if (scenario == 3)
          payload = {
              {"models", QJsonArray{QJsonObject{{"model_id", "model"}}}}};
        else
          payload = {{"models", QJsonArray{}}};
      } else if (name == "model.helper_state" && scenario == 5) {
        return QByteArray{};
      }
      return makeEnvelope("response", id, name, payload);
    });
    server.start();
    QVERIFY(server.waitReady());
    SentinelClient client;
    SentinelClientHooks hooks;
    hooks.socketPath = [path] { return path; };
    client.setHooks(hooks);
    client.setTimeoutMs(150);

    QCOMPARE(client.probeSnapshot().inventoryState, QStringLiteral("empty"));
    scenario = 1;
    const auto denied = client.probeSnapshot();
    QVERIFY(denied.reachable);
    QCOMPARE(denied.inventoryState, QStringLiteral("unavailable"));
    QCOMPARE(denied.inventoryErrorCode, QStringLiteral("permission-denied"));
    scenario = 2;
    QCOMPARE(client.probeSnapshot().inventoryState, QStringLiteral("invalid"));
    scenario = 3;
    const auto malformed = client.probeSnapshot();
    QCOMPARE(malformed.inventoryState, QStringLiteral("invalid"));
    QVERIFY(malformed.models.isEmpty());
    scenario = 4;
    const auto restarted = client.probeSnapshot();
    QCOMPARE(restarted.errorCode, QStringLiteral("generation-changed"));
    QVERIFY(!restarted.reachable);
    scenario = 5;
    const auto disconnected = client.probeSnapshot();
    QCOMPARE(disconnected.inventoryState, QStringLiteral("unavailable"));
    QVERIFY(!disconnected.reachable);
    scenario = 0;
    QCOMPARE(client.probeSnapshot().inventoryState, QStringLiteral("empty"));
  }

  void testMutationRejectsIncompatibleHelloAndDoesNotRetryUnknownOutcome() {
    QTemporaryDir tmp(QStringLiteral("/tmp/roc-m-XXXXXX"));
    QVERIFY(tmp.isValid());
    const QString path =
        createPrivateSocketDir(tmp) + QStringLiteral("/d.sock");
    std::atomic<int> helloMajor{2};
    std::atomic<int> mutationCalls{0};
    MockSentinelServerThread server(path, [&](const QJsonObject &req) {
      const QString id = req.value(QStringLiteral("id")).toString();
      const QString name = req.value(QStringLiteral("name")).toString();
      if (name == QStringLiteral("hello")) {
        return makeEnvelope(QStringLiteral("response"), id, name,
                            {{QStringLiteral("major"), helloMajor.load()},
                             {QStringLiteral("minor"), 1}});
      }
      ++mutationCalls;
      return makeEnvelope(QStringLiteral("response"),
                          QStringLiteral("other-id"), name, {});
    });
    server.start();
    QVERIFY(server.waitReady());

    SentinelClient client;
    SentinelClientHooks hooks;
    hooks.socketPath = [&]() { return path; };
    client.setHooks(hooks);
    client.setTimeoutMs(150);
    client.setMaxRetries(3);
    const auto select = [&]() {
      return client.selectModel(QStringLiteral("ollama"),
                                QStringLiteral("test"), true);
    };
    QCOMPARE(select().errorCode, QStringLiteral("incompatible-hello"));
    QCOMPARE(mutationCalls.load(), 0);

    helloMajor = 1;
    const auto result = select();
    QVERIFY(!result.ok);
    QCOMPARE(result.status, QStringLiteral("outcome_unknown"));
    QCOMPARE(result.errorCode, QStringLiteral("read-timeout"));
    QCOMPARE(mutationCalls.load(), 1);
  }

  void testAsyncSelectionIgnoresDuplicateAndSurvivesCenterDestruction() {
    QTemporaryDir tmp(QStringLiteral("/tmp/roc-a-XXXXXX"));
    QVERIFY(tmp.isValid());
    const QString path =
        createPrivateSocketDir(tmp) + QStringLiteral("/d.sock");
    std::atomic<int> mutations{0};
    MockSentinelServerThread server(path, [&](const QJsonObject &req) {
      const QString id = req.value(QStringLiteral("id")).toString();
      const QString name = req.value(QStringLiteral("name")).toString();
      if (name == QStringLiteral("hello")) {
        return makeEnvelope(
            QStringLiteral("response"), id, name,
            {{QStringLiteral("major"), 1}, {QStringLiteral("minor"), 1}});
      }
      ++mutations;
      return makeEnvelope(
          QStringLiteral("error"), id, QStringLiteral("ProtocolError"),
          {{QStringLiteral("code"), QStringLiteral("permission-denied")}});
    });
    server.start();
    QVERIFY(server.waitReady());

    auto center = std::make_unique<AiRuntimeCenter>();
    SentinelClientHooks hooks;
    hooks.socketPath = [path]() { return path; };
    center->setSentinelClientHooks(hooks);
    QSignalSpy finished(center.get(),
                        &AiRuntimeCenter::sentinelSelectionFinished);
    center->selectSentinelModelAsync(QStringLiteral("ollama"),
                                     QStringLiteral("model-a"), true);
    QVERIFY(center->sentinelSelectionBusy());
    center->selectSentinelModelAsync(QStringLiteral("ollama"),
                                     QStringLiteral("model-b"), true);
    QTRY_COMPARE(finished.size(), 1);
    QVERIFY(!center->sentinelSelectionBusy());
    QCOMPARE(mutations.load(), 1);
    QCOMPARE(finished.first()
                 .first()
                 .toMap()
                 .value(QStringLiteral("errorCode"))
                 .toString(),
             QStringLiteral("permission-denied"));

    center->selectSentinelModelAsync(QStringLiteral("ollama"),
                                     QStringLiteral("model-a"), true);
    center.reset();
    QTRY_COMPARE(mutations.load(), 2);
  }

  void testModelCompatibilityMultiGpuNoPoolingAndOverhead() {
    AiRuntimeSnapshot hw;
    hw.multiGpu = true;
    hw.vramPooled = false;
    hw.memory.valid = true;
    hw.memory.measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();
    hw.memory.totalRamMiB = 32768;
    hw.memory.availableRamMiB = 16384;

    // Two 8 GiB discrete GPUs — MUST NOT be pooled into 16 GiB!
    AiGpuCapability gpu1;
    gpu1.hardwareId = QStringLiteral("pci:gpu1");
    gpu1.measurementValid = true;
    gpu1.measuredAtUtcMs = hw.memory.measuredAtUtcMs;
    gpu1.dedicatedVramAvailableKnown = true;
    gpu1.vendor = QStringLiteral("NVIDIA");
    gpu1.model = QStringLiteral("RTX 4060");
    gpu1.memoryKind = QStringLiteral("dedicated");
    gpu1.dedicatedVramKnown = true;
    gpu1.dedicatedVramTotalMiB = 8192;
    gpu1.dedicatedVramAvailableMiB = 7800;

    AiGpuCapability gpu2 = gpu1;
    gpu2.hardwareId = QStringLiteral("pci:gpu2");
    gpu2.model = QStringLiteral("RTX 4060 #2");
    hw.gpus = {gpu1, gpu2};

    AiRuntimeStatus cuda;
    cuda.id = QStringLiteral("cuda");
    cuda.category = QStringLiteral("gpu_compute");
    cuda.status = QStringLiteral("available");
    cuda.inferenceVerification = QStringLiteral("not_verified");
    cuda.sentinelEngines = {QStringLiteral("ollama")};
    cuda.matchingGpuIds = {gpu1.hardwareId, gpu2.hardwareId};
    AiRuntimeStatus cpu;
    cpu.id = QStringLiteral("cpu_fallback");
    cpu.category = QStringLiteral("cpu_compute");
    cpu.status = QStringLiteral("available");
    cpu.sentinelEngines = cuda.sentinelEngines;
    hw.runtimes = {cuda, cpu};

    // Case 1: 4 GiB model -> est working memory ~5120 MiB -> fits single 7800
    // MiB GPU
    SentinelModelInfo mSmall;
    mSmall.providerId = QStringLiteral("ollama");
    mSmall.modelId = QStringLiteral("qwen2.5:7b-q4_K_M");
    mSmall.sizeBytes = qint64(4096) * 1024 * 1024;
    const auto rSmall = ModelCompatibilityEvaluator::evaluate(mSmall, hw);
    QCOMPARE(rSmall.compatibilityTier, QStringLiteral("likely_fits_gpu"));
    QVERIFY(rSmall.estimatedWorkingMemoryMiB > rSmall.modelFileSizeMiB);
    QVERIFY(!rSmall.exactCompatibilityGuaranteed);
    QVERIFY(!rSmall.inferenceVerified);
    QVERIFY(!rSmall.vramPooled);
    QVERIFY(rSmall.multiGpuLimitationApplies);
    QCOMPARE(rSmall.largestSingleGpuVramMiB, 7800);

    // Case 2: 10 GiB model -> MUST NOT fit GPU even though 2x8GiB=16GiB total!
    // Falls back to CPU RAM (10240 + 2560 = 12800 MiB <= 16384 MiB available
    // RAM).
    SentinelModelInfo mMedium;
    mMedium.providerId = QStringLiteral("ollama");
    mMedium.modelId = QStringLiteral("llama3:13b-q4_K_M");
    mMedium.sizeBytes = qint64(10240) * 1024 * 1024;
    const auto rMedium = ModelCompatibilityEvaluator::evaluate(mMedium, hw);
    QCOMPARE(rMedium.compatibilityTier, QStringLiteral("cpu_fallback_only"));
    QCOMPARE(rMedium.largestSingleGpuVramMiB, 7800);

    // Case 3: 40 GiB model -> insufficient_memory
    SentinelModelInfo mHuge;
    mHuge.providerId = QStringLiteral("ollama");
    mHuge.modelId = QStringLiteral("llama3:70b-q4_K_M");
    mHuge.sizeBytes = qint64(40960) * 1024 * 1024;
    const auto rHuge = ModelCompatibilityEvaluator::evaluate(mHuge, hw);
    QCOMPARE(rHuge.compatibilityTier, QStringLiteral("insufficient_memory"));

    // A larger GPU cannot lend its VRAM to a runtime that targets only GPU 1.
    hw.runtimes[0].matchingGpuIds = {gpu1.hardwareId};
    hw.gpus[1].dedicatedVramTotalMiB = 65536;
    hw.gpus[1].dedicatedVramAvailableMiB = 65536;
    hw.gpus[0].dedicatedVramAvailableMiB = 0;
    const auto fullGpu = ModelCompatibilityEvaluator::evaluate(mSmall, hw);
    QCOMPARE(fullGpu.compatibilityTier, QStringLiteral("cpu_fallback_only"));
    QCOMPARE(fullGpu.largestSingleGpuVramMiB, 0);

    hw.memory.measuredAtUtcMs -= 60000;
    hw.gpus[0].dedicatedVramAvailableMiB = 7800;
    hw.gpus[0].measuredAtUtcMs -= 60000;
    QCOMPARE(
        ModelCompatibilityEvaluator::evaluate(mSmall, hw).compatibilityTier,
        QStringLiteral("unknown"));

    hw.gpus[0].measuredAtUtcMs = QDateTime::currentMSecsSinceEpoch();
    hw.gpus[0].dedicatedVramAvailableKnown = false;
    QCOMPARE(
        ModelCompatibilityEvaluator::evaluate(mSmall, hw).compatibilityTier,
        QStringLiteral("unknown"));

    mHuge.sizeBytes = std::numeric_limits<qint64>::max();
    QVERIFY(ModelCompatibilityEvaluator::evaluate(mHuge, hw).modelFileSizeMiB >
            0);

    hw.executionEnvironment = QStringLiteral("container");
    QCOMPARE(
        ModelCompatibilityEvaluator::evaluate(mSmall, hw).compatibilityTier,
        QStringLiteral("unknown"));

    // Case 4: Unknown model size -> unknown
    SentinelModelInfo mUnknown;
    mUnknown.providerId = QStringLiteral("ollama");
    mUnknown.modelId = QStringLiteral("custom:latest");
    mUnknown.sizeBytes = -1;
    const auto rUnknown = ModelCompatibilityEvaluator::evaluate(mUnknown, hw);
    QCOMPARE(rUnknown.compatibilityTier, QStringLiteral("unknown"));
  }

  void testRoInfrastructureRepoMetadataContracts() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QFile repoFile(tmp.path() + QStringLiteral("/ro-asd.repo"));
    QVERIFY(repoFile.open(QIODevice::WriteOnly | QIODevice::Text));
    repoFile.write(
        "[ro-asd-stable]\n"
        "enabled=1\n"
        "gpgcheck=1\n"
        "repo_gpgcheck=1\n"
        "sslverify=1\n"
        "mirrorlist=https://packages.ro-asd.org/channels/fedora/44/stable/"
        "x86_64.txt\n\n"
        "[ro-asd-kernel-experimental]\n"
        "enabled=0\n"
        "gpgcheck=1\n"
        "repo_gpgcheck=1\n"
        "sslverify=1\n"
        "mirrorlist=https://packages.ro-asd.org/channels/fedora/44/"
        "kernel-experimental/x86_64.txt\n\n"
        "[ro-asd-test]\n"
        "enabled=0\n"
        "gpgcheck=1\n"
        "repo_gpgcheck=1\n"
        "sslverify=1\n"
        "mirrorlist=https://test-packages.ro-asd.org/channels/fedora/44/test/"
        "x86_64.txt\n\n"
        "[ro-asd-dev]\n"
        "gpgcheck=1\n"
        "mirrorlist=https://packages.ro-asd.org.invalid/channels/fedora/44/dev/"
        "aarch64.txt\n\n"
        "[ro-asd-beta]\n"
        "mirrorlist=https://invalid.example/packages.ro-asd.org/beta\n\n"
        "[ro-asd-beta-legacy]\n"
        "baseurl=http://repo.ro-asd.org/legacy\n");
    repoFile.close();

    const QVariantList repos = readRoRepoConfiguration(tmp.path());
    auto findRepo = [&](const QString &id) -> QVariantMap {
      for (const auto &v : repos) {
        const auto m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id)
          return m;
      }
      return {};
    };

    const auto stable = findRepo(QStringLiteral("ro-asd-stable"));
    QCOMPARE(stable.value(QStringLiteral("configurationStatus")).toString(),
             QStringLiteral("configured"));
    QCOMPARE(stable.value(QStringLiteral("canonicalOrigin")).toString(),
             QStringLiteral("packages.ro-asd.org"));

    const auto kexp = findRepo(QStringLiteral("ro-asd-kernel-experimental"));
    QCOMPARE(kexp.value(QStringLiteral("configurationStatus")).toString(),
             QStringLiteral("configured"));
    QCOMPARE(kexp.value(QStringLiteral("canonicalOrigin")).toString(),
             QStringLiteral("packages.ro-asd.org"));

    const auto testRepo = findRepo(QStringLiteral("ro-asd-test"));
    QCOMPARE(testRepo.value(QStringLiteral("configurationStatus")).toString(),
             QStringLiteral("configured"));
    QCOMPARE(testRepo.value(QStringLiteral("canonicalOrigin")).toString(),
             QStringLiteral("test-packages.ro-asd.org"));
    const auto dev = findRepo(QStringLiteral("ro-asd-dev"));
    QCOMPARE(dev.value(QStringLiteral("canonicalOrigin")).toString(),
             QStringLiteral("custom_or_unknown"));
    QCOMPARE(dev.value(QStringLiteral("packageGpgCheck")).toString(),
             QStringLiteral("enabled"));
    QCOMPARE(findRepo(QStringLiteral("ro-asd-beta"))
                 .value(QStringLiteral("canonicalOrigin"))
                 .toString(),
             QStringLiteral("custom_or_unknown"));
    QCOMPARE(findRepo(QStringLiteral("ro-asd-beta-legacy"))
                 .value(QStringLiteral("canonicalOrigin"))
                 .toString(),
             QStringLiteral("legacy_repo_ro_asd_org"));
  }
};

QTEST_GUILESS_MAIN(TestSentinelIntegration)
#include "test_sentinel_integration.moc"
