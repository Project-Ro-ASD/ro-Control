#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtGlobal>

#include <functional>

namespace RoControl {

struct SentinelModelInfo {
  QString providerId;
  QString modelId;
  QString displayName;
  bool installed = false;
  bool downloadable = false;
  bool selectable = false;
  bool active = false;
  qint64 sizeBytes = -1; // -1 when unknown
  QString quantization;
  QString health = QStringLiteral("unknown");
  QString catalogState = QStringLiteral("unknown");
  QString reason;
  QString capabilitiesSummary;
  QString runtimeBackend;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelModelOperationStatus {
  bool active = false;
  bool pulling = false;
  QString component;
  QString activeModel;
  int progress = 0; // 0..100
  QString statusText;
  QString errorText;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelPermissionSummary {
  bool verified = false;
  // "disabled", "ask_every_time", "trusted", "enabled", "unverified"
  QString policyState = QStringLiteral("unverified");
  // "online", "offline", "local_only", "unverified"
  QString networkMode = QStringLiteral("unverified");
  bool telemetryReadOnly = true;
  bool explicitConsentRequiredForModelOps = true;
  bool autonomousSystemChangesBlocked = true;
  bool polkitAuthoritative = true;
  bool permissionMutationSupported = false;
  QString summary;
  QStringList boundaries;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelCapabilitiesBoundary {
  QString hardwareContractId = QStringLiteral("ro-control.ai-capabilities.v1");
  QString hardwareContractVersion = QStringLiteral("1.0");
  bool hardwareContractReadOnly = true;
  bool sentinelConsumesHardwareContract = false;

  bool supportsDaemonStatus = false;
  bool supportsModelList = false;
  bool supportsModelCurrent = false;
  bool supportsModelSelect = false;
  bool supportsOllamaPull = false;
  bool supportsOllamaRemove = false;
  bool supportsModelStartStop = false;
  bool supportsPermissionInspection = false;
  bool supportsPermissionMutation = false;
  bool supportsAppLaunchFallback = false;

  QStringList upstreamRequiredFeatures;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelConnectionSnapshot {
  // Canonical ROC-AI-002 connection states:
  // "not_installed", "installed_not_running", "reachable",
  // "protocol_incompatible", "temporarily_unavailable",
  // "capabilities_available", "upstream_required", "error"
  QString connectionState = QStringLiteral("not_installed");
  bool installed = false;
  bool desktopAppInstalled = false;
  bool daemonRunning = false;
  bool reachable = false;
  bool protocolCompatible = false;

  int protocolMajor = 0;
  int protocolMinor = 0;
  QString protocolVersion = QStringLiteral("unknown");
  QString daemonVersion = QStringLiteral("unknown");
  qint64 uptimeMs = 0;
  int activeRuns = 0;
  int sessions = 0;

  QStringList negotiatedCapabilities;
  QString activeProviderId;
  QString activeModelId;
  QString inventoryState = QStringLiteral("unavailable");
  QString inventoryErrorCode;
  QList<SentinelModelInfo> models;
  SentinelModelOperationStatus operationStatus;
  SentinelPermissionSummary permissions;
  SentinelCapabilitiesBoundary boundary;

  QString errorCode;
  QString errorMessage;
  QString verificationSource = QStringLiteral("local_probe");
  qint64 capturedAtUtcMs = 0;

  // Public JSON intentionally excludes local socket paths, endpoints, tokens,
  // and user filesystem paths.
  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelActionResult {
  bool ok = false;
  bool requiresConfirmation = false;
  bool fallbackUsed = false;
  QString status; // "completed", "confirmation_required", "unsupported",
                  // "unavailable", "protocol_error", "launched_app", "failed"
  QString message;
  QString errorCode;

  QJsonObject toJson() const;
  QVariantMap toVariantMap() const;
};

struct SentinelClientHooks {
  std::function<QString()> socketPath;
  std::function<bool()> daemonBinaryInstalled;
  std::function<bool()> desktopBinaryInstalled;
  std::function<bool()> launchDesktopApp;
  std::function<bool(const QString &socketPath, QString *errorOut)>
      verifySocketSecurity;
  std::function<qint64()> nowUtcMs;
};

class SentinelClient : public QObject {
  Q_OBJECT

public:
  static constexpr int kProtocolMajor = 1;
  static constexpr int kProtocolMinor = 1;
  static constexpr qsizetype kMaxFrameBytes = 262144;
  static constexpr int kDefaultTimeoutMs = 2500;
  static constexpr int kMaxRetries = 1;

  explicit SentinelClient(QObject *parent = nullptr);

  void setHooks(const SentinelClientHooks &hooks);
  void setTimeoutMs(int timeoutMs);
  void setMaxRetries(int maxRetries);

  static QString defaultSocketPath();
  static bool verifyLocalSocketSecurity(const QString &socketPath,
                                        QString *errorOut = nullptr);

  // Safe synchronous snapshot probe intended for CLI, worker threads, and
  // deterministic tests. Uses bounded timeouts and never auto-starts Sentinel.
  SentinelConnectionSnapshot probeSnapshot() const;

  // Explicit user-confirmed actions over verified Sentinel IPC commands.
  // All actions fail closed when confirmed == false.
  SentinelActionResult selectModel(const QString &providerId,
                                   const QString &modelId,
                                   bool confirmed) const;
  SentinelActionResult pullOllamaModel(const QString &modelId,
                                       bool confirmed) const;
  SentinelActionResult cancelOllamaPull(bool confirmed) const;
  SentinelActionResult removeOllamaModel(const QString &modelId,
                                         bool confirmed) const;
  SentinelActionResult launchSentinelApp(bool confirmed) const;

  // Frame encoding/decoding helpers exposed for unit testing.
  static QByteArray encodeRequestFrame(const QString &id, const QString &name,
                                       const QJsonObject &payload,
                                       QString *errorOut = nullptr,
                                       int major = kProtocolMajor,
                                       int minor = kProtocolMinor);
  static bool parseEnvelopeLine(const QByteArray &line, QJsonObject *out,
                                QString *errorOut = nullptr);

private:
  QString resolveSocketPath() const;
  bool isDaemonInstalled() const;
  bool isDesktopInstalled() const;
  qint64 currentUtcMs() const;

  SentinelActionResult sendConfirmedCommand(const QString &commandName,
                                            const QJsonObject &payload,
                                            bool confirmed,
                                            const QString &actionLabel) const;

  SentinelClientHooks m_hooks;
  int m_timeoutMs = kDefaultTimeoutMs;
  int m_maxRetries = kMaxRetries;
};

} // namespace RoControl
