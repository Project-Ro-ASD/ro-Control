#pragma once

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace RoControl {
class SystemdProvider;
struct ProcessServiceResult;
} // namespace RoControl

class ProcessListModel : public QAbstractListModel {
public:
  int rowCount(const QModelIndex &parent = {}) const override;
  QVariant data(const QModelIndex &index, int role) const override;
  QHash<int, QByteArray> roleNames() const override;
  void updateRows(const QVariantList &rows);

private:
  QVariantList m_rows;
};

class ProcessMonitor : public QObject {
  Q_OBJECT
  friend class GpuMonitor;
  Q_PROPERTY(QAbstractItemModel *processModel READ processModel CONSTANT)
  Q_PROPERTY(QString userFilter READ userFilter WRITE setUserFilter NOTIFY
                 userFilterChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(bool scanCompleted READ scanCompleted NOTIFY processesChanged)
  Q_PROPERTY(int resultPage READ resultPage WRITE setResultPage NOTIFY
                 filteredProcessesChanged)
  Q_PROPERTY(bool available READ available NOTIFY availableChanged)
  Q_PROPERTY(int processCount READ processCount NOTIFY processesChanged)
  Q_PROPERTY(
      int scannedProcessCount READ scannedProcessCount NOTIFY processesChanged)
  Q_PROPERTY(bool scanPermissionDenied READ scanPermissionDenied NOTIFY
                 processesChanged)
  Q_PROPERTY(
      QVariantList allProcesses READ allProcesses NOTIFY processesChanged)
  Q_PROPERTY(QVariantList filteredProcesses READ filteredProcesses NOTIFY
                 filteredProcessesChanged)
  Q_PROPERTY(int matchedProcessCount READ matchedProcessCount NOTIFY
                 filteredProcessesChanged)
  Q_PROPERTY(int displayedProcessCount READ displayedProcessCount NOTIFY
                 filteredProcessesChanged)
  Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY
                 searchTextChanged)
  Q_PROPERTY(
      int sortMode READ sortMode WRITE setSortMode NOTIFY sortModeChanged)
  Q_PROPERTY(
      int listLimit READ listLimit WRITE setListLimit NOTIFY listLimitChanged)
  Q_PROPERTY(
      QVariantList cpuTopProcesses READ cpuTopProcesses NOTIFY processesChanged)
  Q_PROPERTY(QVariantList memoryTopProcesses READ memoryTopProcesses NOTIFY
                 processesChanged)
  Q_PROPERTY(int updateInterval READ updateInterval WRITE setUpdateInterval
                 NOTIFY updateIntervalChanged)
  Q_PROPERTY(
      QString statusMessage READ statusMessage NOTIFY statusMessageChanged)

  // Persistent process selection (PID + /proc/<pid>/stat startTimeTicks)
  Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
  Q_PROPERTY(int selectedPid READ selectedPid NOTIFY selectionChanged)
  Q_PROPERTY(qint64 selectedStartTimeTicks READ selectedStartTimeTicks NOTIFY
                 selectionChanged)
  Q_PROPERTY(
      QVariantMap selectedProcess READ selectedProcess NOTIFY selectionChanged)

  // Async systemd service lookup for the currently selected process
  Q_PROPERTY(QString selectedServiceState READ selectedServiceState NOTIFY
                 selectedServiceChanged)
  Q_PROPERTY(QString selectedServiceId READ selectedServiceId NOTIFY
                 selectedServiceChanged)
  Q_PROPERTY(QString selectedServiceScope READ selectedServiceScope NOTIFY
                 selectedServiceChanged)
  Q_PROPERTY(QString selectedServiceName READ selectedServiceName NOTIFY
                 selectedServiceChanged)
  Q_PROPERTY(QString selectedServiceMessage READ selectedServiceMessage NOTIFY
                 selectedServiceChanged)

public:
  enum SortMode {
    SortByCpu = 0,
    SortByMemory = 1,
    SortByPid = 2,
    SortByName = 3,
    SortByUser = 4,
    SortByState = 5,
  };
  Q_ENUM(SortMode)

  enum class ActionStatus {
    Success,
    InvalidArgument,
    ProcessExited,
    IdentityMismatch,
    PermissionDenied,
    Failed,
  };
  Q_ENUM(ActionStatus)

  struct ProcessInfo {
    int pid = 0;
    bool kernelThread = false;
    bool realProc = false;
    uint ownerId = 0;
    int ppid = 0;
    QString name;
    QString user;
    double cpuPercent = 0.0;
    bool cpuValid = false;
    qint64 memoryBytes = 0;        // RSS in bytes
    qint64 virtualMemoryBytes = 0; // VSZ in bytes
    qint64 readBytes = -1;
    qint64 writeBytes = -1;
    qint64 totalCpuTicks = 0; // utime + stime, raw ticks
    qint64 startTimeTicks = 0;
    QChar state = QLatin1Char('?');
    int priority = 0;
    int nice = 0;
    int threadCount = 0;
    QString cmdline;
  };

  explicit ProcessMonitor(QObject *parent = nullptr, bool autoStart = true);
  ~ProcessMonitor() override = default;

  void attachSystemdProvider(RoControl::SystemdProvider *provider);

  QAbstractItemModel *processModel() { return &m_processModel; }
  QString userFilter() const { return m_userFilter; }
  void setUserFilter(const QString &user);
  Q_INVOKABLE static bool verifyIdentity(int pid, qint64 startTimeTicks);
  static qint64 currentIdentity(int pid);

  bool running() const;
  bool available() const;
  int processCount() const;
  int scannedProcessCount() const { return m_scannedProcessCount; }
  bool scanPermissionDenied() const { return m_scanPermissionDenied; }
  QVariantList allProcesses() const;
  QVariantList filteredProcesses() const;
  int matchedProcessCount() const;
  int displayedProcessCount() const;
  QString searchText() const;
  int sortMode() const;
  int listLimit() const;
  QVariantList cpuTopProcesses() const;
  QVariantList memoryTopProcesses() const;
  int updateInterval() const;
  QString statusMessage() const;

  bool hasSelection() const;
  int selectedPid() const;
  qint64 selectedStartTimeTicks() const;
  QVariantMap selectedProcess() const;

  QString selectedServiceState() const;
  QString selectedServiceId() const;
  QString selectedServiceScope() const;
  QString selectedServiceName() const;
  QString selectedServiceMessage() const;

  Q_INVOKABLE void start();
  Q_INVOKABLE void stop();
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void refreshAsync();

  Q_INVOKABLE void setSearchText(const QString &text);
  Q_INVOKABLE void setSortMode(int mode);
  Q_INVOKABLE void setListLimit(int limit);
  bool scanCompleted() const { return m_scanCompleted; }
  int resultPage() const { return m_resultPage; }
  void setResultPage(int page);

  Q_INVOKABLE void selectProcess(int pid, qint64 startTimeTicks);
  Q_INVOKABLE void clearSelection();
  Q_INVOKABLE void refreshSelectedService();

  // Send a signal to a process. signal defaults to SIGTERM (15).
  Q_INVOKABLE bool killProcess(int pid, int signal = 15);

  // Target-verified kill using (pid, startTimeTicks) and pidfd when supported.
  // Returns { ok, status, message, usedPidfd }.
  Q_INVOKABLE QVariantMap killProcessVerified(int pid,
                                              qint64 expectedStartTimeTicks,
                                              int signal = 15);

  // Renice a process to the given nice value (-20..19).
  Q_INVOKABLE bool setProcessPriority(int pid, int niceValue);

  // Target-verified renice using (pid, startTimeTicks).
  // Returns { ok, status, message }.
  Q_INVOKABLE QVariantMap setProcessPriorityVerified(
      int pid, qint64 expectedStartTimeTicks, int niceValue);

  void setUpdateInterval(int intervalMs);

  static QString actionStatusToString(ActionStatus status);

protected:
  enum class SignalDispatchOutcome {
    Delivered,
    ProcessExited,
    IdentityMismatch,
    PermissionDenied,
    DisabledInSimulatedProc,
    Failed,
  };

  struct SignalDispatchResult {
    SignalDispatchOutcome outcome = SignalDispatchOutcome::Failed;
    bool usedPidfd = false;
    int errorNumber = 0;
  };

  virtual SignalDispatchResult
  deliverSignalToVerifiedPid(int pid, qint64 expectedStartTimeTicks, int signal,
                             const QString &procRoot);

signals:
  void runningChanged();
  void userFilterChanged();
  void availableChanged();
  void processesChanged();
  void filteredProcessesChanged();
  void searchTextChanged();
  void sortModeChanged();
  void listLimitChanged();
  void updateIntervalChanged();
  void statusMessageChanged();
  void selectionChanged();
  void selectedServiceChanged();

private:
  static QString procPath();
  static QString readFileText(const QString &path);
  static bool parseProcStat(int pid, ProcessInfo &info, qint64 &rssBytes,
                            const QString &procRoot);
  static bool readCurrentStartTimeTicks(int pid, qint64 &startTimeTicks,
                                        const QString &procRoot);
  static qint64 readTotalCpuTicks();
  static int onlineCpuCount();
  QVariantMap selectedProcessToMap(const ProcessInfo &info) const;
  QVariantMap processToMap(const ProcessInfo &info) const;
  QVariantList topProcesses(bool byMemory, int limit) const;
  void rebuildFilteredProcesses();
  void reconcileSelection();
  void refreshAfterAction();
  void startSelectedServiceLookup();
  void setSelectedServiceState(const QString &state, const QString &serviceId,
                               const QString &scope, const QString &unitName,
                               const QString &message);
  void onProcessServiceResolved(quint64 requestId,
                                const RoControl::ProcessServiceResult &result);
  void setAvailable(bool value);
  void setStatusMessage(const QString &value);
  void clearProcesses();

  struct ScanSnapshot {
    bool available = false;
    bool permissionDenied = false;
    int scannedProcessCount = 0;
    QVector<ProcessInfo> processes;
    QHash<QPair<int, qint64>, qint64> cpuTicks;
    qint64 totalCpuTicks = 0;
  };
  static ScanSnapshot
  scanSnapshot(const QString &procRoot,
               const QHash<QPair<int, qint64>, qint64> &prevCpuTicks,
               qint64 prevTotalCpuTicks, qint64 elapsedMs);
  void applySnapshot(ScanSnapshot snapshot);

  QTimer m_timer;
  bool m_asyncRefreshInFlight = false;
  quint64 m_refreshGeneration = 0;
  bool m_available = false;
  QString m_statusMessage;
  QVector<ProcessInfo> m_processes;

  ProcessListModel m_processModel;
  QString m_userFilter;
  QString m_searchText;
  int m_sortMode = SortByCpu;
  int m_listLimit = 50;
  int m_resultPage = 0;
  bool m_scanCompleted = false;
  bool m_scanPermissionDenied = false;
  int m_scannedProcessCount = 0;
  QVariantList m_filteredProcesses;
  int m_matchedProcessCount = 0;

  int m_selectedPid = -1;
  qint64 m_selectedStartTimeTicks = 0;
  QVariantMap m_selectedProcess;

  RoControl::SystemdProvider *m_systemdProvider = nullptr;
  quint64 m_serviceLookupRequestId = 0;
  int m_lookupTargetPid = -1;
  qint64 m_lookupTargetStartTimeTicks = 0;
  QString m_selectedServiceState = QStringLiteral("idle");
  QString m_selectedServiceId;
  QString m_selectedServiceScope;
  QString m_selectedServiceName;
  QString m_selectedServiceMessage;

  QHash<QPair<int, qint64>, qint64> m_prevCpuTicks;
  qint64 m_prevTotalCpuTicks = 0;
  QElapsedTimer m_sampleTimer;
};
