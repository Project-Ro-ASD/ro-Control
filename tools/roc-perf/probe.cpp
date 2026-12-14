#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSValue>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <cstdio>
#include <ctime>
#include <dlfcn.h>
#include <memory>
#include <unistd.h>

namespace {
static QElapsedTimer startup;
static qint64 processUs() {
  timespec now{};
  clock_gettime(CLOCK_MONOTONIC, &now);
  const auto startNs =
      qEnvironmentVariable("ROC_PROCESS_START_NS").toLongLong();
  return (now.tv_sec * 1000000000LL + now.tv_nsec - startNs) / 1000;
}
static qint64 threadCpuUs() {
  timespec now{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
  return now.tv_sec * 1000000LL + now.tv_nsec / 1000;
}
struct ProcCounters {
  long long cpuTicks = 0;
  long long minFlt = 0;
  long long majFlt = 0;
};
static ProcCounters procCounters() {
  QFile stat("/proc/self/stat");
  if (!stat.open(QIODevice::ReadOnly))
    return {};
  const QByteArray line = stat.readAll();
  const auto fields = line.mid(line.lastIndexOf(')') + 2).split(' ');
  if (fields.size() <= 12)
    return {};
  return {fields.at(11).toLongLong() + fields.at(12).toLongLong(),
          fields.at(7).toLongLong(), fields.at(9).toLongLong()};
}
static long long ticks() { return procCounters().cpuTicks; }

static qint64 runQueueWaitUs() {
  QFile schedstat("/proc/thread-self/schedstat");
  if (!schedstat.open(QIODevice::ReadOnly))
    return -1;
  const auto fields = schedstat.readAll().simplified().split(' ');
  if (fields.size() < 2)
    return -1;
  bool valid = false;
  const auto waitNs = fields.at(1).toLongLong(&valid);
  return valid ? waitNs / 1000 : -1;
}

static long long rss() {
  QFile statm("/proc/self/statm");
  if (!statm.open(QIODevice::ReadOnly))
    return 0;
  return statm.readAll().split(' ').at(1).toLongLong() * sysconf(_SC_PAGESIZE) /
         1024;
}

static bool pageReady(QQuickWindow *window) {
  auto *stack = window->findChild<QQuickItem *>("applicationPages");
  if (!stack)
    return false;
  // Non-page QObject children are excluded by childItems(), as in StackLayout.
  const auto items = stack->childItems();
  const auto i = stack->property("currentIndex").toInt();
  if (i < 0 || i >= items.size())
    return false;
  QQuickItem *item = items.at(i);
  if (item->metaObject()->indexOfProperty("item") >= 0)
    item = item->property("item").value<QQuickItem *>();
  return item && item->isVisible() && item->width() > 0 && item->height() > 0;
}

static void configure() {
  if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
    return;
  auto *window = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow());
  if (!window) {
    for (auto *entry : QGuiApplication::topLevelWindows())
      if ((window = qobject_cast<QQuickWindow *>(entry)))
        break;
  }
  if (!window) {
    QCoreApplication::exit(2);
    return;
  }
  const auto prefs = window->property("uiPreferences").value<QObject *>();
  if (!prefs) {
    QCoreApplication::exit(3);
    return;
  }

  window->resize(1280, 800);
  if (qEnvironmentVariableIsSet("CAP_REDUCED"))
    prefs->setProperty("reducedMotion", true);
  if (qEnvironmentVariableIsSet("ROC_SYNC_IPC")) {
    auto *timer = new QTimer(window);
    timer->setTimerType(Qt::PreciseTimer);
    timer->setInterval(20);
    auto *client = window->property("controlClient").value<QObject *>();
    QObject::connect(timer, &QTimer::timeout, window,
                     [window, client, last = processUs(),
                      lastThreadCpu = threadCpuUs(), lastProc = procCounters(),
                      lastRunQueue = runQueueWaitUs(),
                      state = QString()]() mutable {
      const auto now = processUs();
      const auto nowThreadCpu = threadCpuUs();
      const auto nowProc = procCounters();
      const auto nowRunQueue = runQueueWaitUs();
      if (now - last > 40000) {
        const auto gapUs = now - last;
        const auto route = window->property("activePageId").toString();
        std::fprintf(stderr, "gui-heartbeat-gap-us=%lld\n", gapUs);
        std::fprintf(stderr,
                     "gui-heartbeat-detail gap-us=%lld gui-cpu-us=%lld "
                     "proc-ticks=%lld majflt=%lld minflt=%lld rq-wait-us=%lld "
                     "process-us=%lld route=%s\n",
                     gapUs, nowThreadCpu - lastThreadCpu,
                     nowProc.cpuTicks - lastProc.cpuTicks,
                     nowProc.majFlt - lastProc.majFlt,
                     nowProc.minFlt - lastProc.minFlt,
                     nowRunQueue >= 0 && lastRunQueue >= 0
                         ? nowRunQueue - lastRunQueue : -1,
                     now, qPrintable(route));
      }
      last = now;
      lastThreadCpu = nowThreadCpu;
      lastProc = nowProc;
      lastRunQueue = nowRunQueue;
      if (client) {
        const auto next = client->property("connectionState").toString();
        if (next != state) {
          state = next;
          std::fprintf(stderr, "control-state=%s process-us=%lld\n",
                       qPrintable(state), now);
        }
      }
    });
    timer->start();
  }
  if (qEnvironmentVariableIsSet("ROC_PERF_PAIRED")) {
    window->resize(1280, 800);
    const QStringList routes{
        "hardware",    "drivers",   "telemetry", "cooling",  "monitor",
        "diagnostics", "local-ai",  "ecosystem", "overview", "hardware",
        "drivers",     "telemetry", "cooling",   "monitor",  "diagnostics",
        "local-ai",    "ecosystem", "hardware"};
    auto *timer = new QTimer(window);
    timer->setSingleShot(true);
    auto *readiness = new QTimer(window);
    readiness->setInterval(5);
    struct Measurement {
      qint64 start = 0;
      int step = 0;
      bool swapped = false;
      bool ready = false;
      bool provider = false;
      bool routeMatch = false;
      bool animationComplete = false;
      QString route;
      qint64 lastSwap = 0;
    };
    auto m = std::make_shared<Measurement>();
    auto sys = window->property("systemInfo").value<QObject *>();
    auto *stack = window->findChild<QQuickItem *>("applicationPages");
    QObject::connect(readiness, &QTimer::timeout, window, [=] {
      const auto platformReady =
          sys ? sys->property("hardwareReady") : QVariant{};
      if (!m->provider && sys &&
          (platformReady.isValid()
               ? platformReady.toBool()
               : !sys->property("osName").toString().isEmpty())) {
        m->provider = true;
        std::fprintf(stderr, "platform-ready-process-us=%lld\n", processUs());
      }
      if (!m->start || m->ready)
        return;
      bool reached = false;
      if (m->route == "dialog") {
        auto *panel = window->findChild<QObject *>("systemPage");
        reached =
            panel && !panel->property("generatedReport").toString().isEmpty();
      } else if (m->route != "popup") {
        reached = m->routeMatch && pageReady(window);
      }
      if (reached) {
        m->ready = true;
        std::fprintf(stderr, "ready-us=%lld\n", processUs() - m->start);
      }
    });
    readiness->start();
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [=] {
      if (!m->start)
        return;
      const auto now = processUs();
      if (!m->swapped) {
        m->swapped = true;
        m->routeMatch = window->property("activePageId").toString() == m->route;
        std::fprintf(stderr, "route-first-us=%lld\n", now - m->start);
        if (m->routeMatch && pageReady(window)) {
          m->ready = true;
          std::fprintf(stderr, "ready-us=%lld\n", now - m->start);
        }
      } else if (m->lastSwap && now - m->start < 250000) {
        std::fprintf(stderr, "frame-interval-us=%lld\n", now - m->lastSwap);
      }
      if (m->routeMatch && stack && !m->animationComplete &&
          qFuzzyCompare(stack->opacity(), 1.0)) {
        m->animationComplete = true;
        std::fprintf(stderr, "arrival-complete-us=%lld\n", now - m->start);
      }
      m->lastSwap = now;
    });
    QObject::connect(timer, &QTimer::timeout, window, [=] {
      if (m->start && (!m->swapped || (m->route == "dialog" && !m->ready))) {
        if (processUs() - m->start < 3500000) {
          timer->start(15);
          return;
        }
        std::fprintf(stderr, "frame-or-report-missing\n");
        QCoreApplication::exit(7);
        return;
      }
      if (m->step == routes.size() + 2) {
        QCoreApplication::quit();
        return;
      }
      m->swapped = false;
      m->ready = false;
      m->routeMatch = false;
      m->animationComplete = false;
      m->lastSwap = 0;
      const auto step = m->step++;
      m->route = step < routes.size()    ? routes.at(step)
                 : step == routes.size() ? QStringLiteral("dialog")
                                         : QStringLiteral("popup");
      std::fprintf(stderr, "event=%d route=%s\n", step, qPrintable(m->route));
      m->start = processUs();
      if (step < routes.size()) {
        window->setProperty("requestedPageId", m->route);
      } else {
        auto *panel = window->findChild<QObject *>("systemPage");
        if (!panel) {
          QCoreApplication::exit(8);
          return;
        }
        panel->setProperty("reportViewMode", 1);
        if (step == routes.size()) {
          QMetaObject::invokeMethod(panel, "openDiagnosticReport");
        } else {
          auto *format = window->findChild<QObject *>("diagnosticReportFormat");
          auto *popup =
              format ? format->property("popup").value<QObject *>() : nullptr;
          if (!popup) {
            QCoreApplication::exit(9);
            return;
          }
          QMetaObject::invokeMethod(popup, "open");
        }
      }
      std::fprintf(stderr, "command-us=%lld\n", processUs() - m->start);
      timer->start(330);
    });
    timer->start(1000);
    return;
  }
  if (const auto duration =
          qEnvironmentVariableIntValue("ROC_TELEMETRY_SECONDS");
      duration > 0) {
    if (qEnvironmentVariableIsSet("ROC_HIDDEN_CYCLE")) {
      QTimer::singleShot(duration * 1000 / 3, window, [window] {
        window->hide();
        std::fprintf(stderr, "window-hidden\n");
      });
      QTimer::singleShot(duration * 2000 / 3, window, [window] {
        window->show();
        std::fprintf(stderr, "window-restored\n");
      });
    }
    window->setProperty("requestedPageId", QStringLiteral("telemetry"));
    auto *panel = window->findChild<QObject *>("liveTelemetryPage");
    auto *history = window->findChild<QObject *>("sharedTelemetryHistory");
    if (!panel || !history) {
      QCoreApplication::exit(20);
      return;
    }
    panel->setProperty("currentView", QStringLiteral("cpu"));
    prefs->setProperty("chartWindowSeconds", 300);
    if (qEnvironmentVariableIsSet("ROC_SOAK_ROUTES")) {
      auto *routeTimer = new QTimer(window);
      routeTimer->setInterval(30000);
      QObject::connect(routeTimer, &QTimer::timeout, window, [window] {
        if (!window->isVisible())
          return;
        window->setProperty("requestedPageId", QStringLiteral("drivers"));
        QTimer::singleShot(1200, window, [window] {
          std::fprintf(stderr, "soak-drivers-active=%d\n",
                       window->property("activePageId") == QStringLiteral("drivers"));
          window->setProperty("requestedPageId", QStringLiteral("hardware"));
        });
        QTimer::singleShot(2500, window, [window] {
          auto *page = window->findChild<QObject *>("systemPage");
          if (page)
            QMetaObject::invokeMethod(page, "openDiagnosticReport");
        });
        QTimer::singleShot(5500, window, [window] {
          auto *page = window->findChild<QObject *>("systemPage");
          auto *dialog = window->findChild<QObject *>("diagnosticReportDialog");
          const bool ready = page && dialog && dialog->property("opened").toBool() &&
                             !page->property("generatedReport").toString().isEmpty();
          std::fprintf(stderr, "soak-report-ready=%d\n", ready);
          if (dialog)
            QMetaObject::invokeMethod(dialog, "close");
          window->setProperty("requestedPageId", QStringLiteral("telemetry"));
        });
      });
      routeTimer->start();
    }
    auto *timer = new QTimer(window);
    auto frameCount = std::make_shared<std::atomic<int>>(0);
    QObject::connect(
        window, &QQuickWindow::frameSwapped, timer,
        [frameCount] { ++*frameCount; }, Qt::DirectConnection);
    auto clock = QElapsedTimer{};
    clock.start();
    const auto startTicks = ticks();
    QObject::connect(timer, &QTimer::timeout, window, [=] {
      QJSValue points =
          history->property("buffers").value<QJSValue>().property("cpu");
      const int samples = points.property("length").toInt();
      const auto timestamp = history->property("now").toDouble();
      int count[3] = {};
      const int intervals[] = {30, 60, 300};
      for (int i = 0; i < samples; ++i) {
        const auto point = points.property(i);
        const double time = point.property("time").toNumber();
        if (point.property("status").toString() != "ready" || time > timestamp)
          continue;
        for (int slot = 0; slot < 3; ++slot)
          if (time >= timestamp - intervals[slot] * 1000)
            ++count[slot];
      }
      const double elapsed = clock.elapsed() / 1000.0;
      const double cpu =
          (ticks() - startTicks) * 100.0 / (elapsed * sysconf(_SC_CLK_TCK));
      QFile status(QStringLiteral("/proc/self/status"));
      int threads = 0;
      if (status.open(QIODevice::ReadOnly)) {
        for (const auto &line : status.readAll().split('\n')) {
          if (line.startsWith("Threads:")) {
            threads = line.sliced(8).trimmed().toInt();
            break;
          }
        }
      }
      std::fprintf(stderr,
                   "elapsed=%.1f cpu-avg=%.2f rss-kib=%lld frames=%d "
                   "cpu-rows=%d ready-30=%d ready-60=%d ready-300=%d "
                   "threads=%d visible=%d\n",
                   elapsed, cpu, rss(), frameCount->load(), samples, count[0],
                   count[1], count[2], threads, window->isVisible());
      if (elapsed >= duration)
        QCoreApplication::exit(count[0] >= 17 ? 0 : 21);
    });
    timer->setInterval(10000);
    timer->start();
    return;
  }
  if (qEnvironmentVariableIsSet("CAP_BENCHMARK")) {
    QTimer::singleShot(3000, window, [window] {
      const auto initialTicks = ticks();
      QTimer::singleShot(7000, window, [initialTicks] {
        const double cpu =
            (ticks() - initialTicks) * 100.0 / (7.0 * sysconf(_SC_CLK_TCK));
        std::fprintf(stderr, "idle-cpu=%.2f rss-kib=%lld\n", cpu, rss());
        QCoreApplication::quit();
      });
    });
    return;
  }

  if (qEnvironmentVariableIsSet("ROC_STARTUP_ONLY")) {
    QTimer::singleShot(2000, window, &QCoreApplication::quit);
    return;
  }
  QCoreApplication::exit(4);
}

static void schedule() {
  startup.start();
  QTimer::singleShot(0, qApp, [] {
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
      return;
    for (auto *entry : QGuiApplication::topLevelWindows()) {
      auto *window = qobject_cast<QQuickWindow *>(entry);
      if (!window)
        continue;
      auto logOverviewReady = [window] {
        const auto *system = window->property("systemInfo").value<QObject *>();
        const auto *cpu = window->property("cpuMonitor").value<QObject *>();
        const auto *ram = window->property("ramMonitor").value<QObject *>();
        return system && !system->property("osName").toString().isEmpty() &&
               cpu && cpu->property("available").toBool() && ram &&
               ram->property("available").toBool();
      };
      QObject::connect(
          window, &QQuickWindow::frameSwapped, window,
          [window, logOverviewReady, first = true, usable = false,
           overviewReady = false, firstCpuUsage = false]() mutable {
            if (first) {
              std::fprintf(stderr, "first-frame-ms=%lld\n",
                           static_cast<long long>(startup.elapsed()));
              if (qEnvironmentVariableIsSet("ROC_PROCESS_START_NS"))
                std::fprintf(stderr, "first-frame-process-us=%lld\n",
                             processUs());
              first = false;
            }
            if (!usable && window->isVisible() && pageReady(window)) {
              std::fprintf(stderr, "first-usable-ms=%lld\n",
                           static_cast<long long>(startup.elapsed()));
              if (qEnvironmentVariableIsSet("ROC_PROCESS_START_NS"))
                std::fprintf(stderr, "first-usable-process-us=%lld\n",
                             processUs());
              usable = true;
            }
            const auto *cpu = window->property("cpuMonitor").value<QObject *>();
            if (!firstCpuUsage && cpu &&
                cpu->property("metrics").toMap().contains("usagePercent")) {
              firstCpuUsage = true;
              std::fprintf(stderr, "cpu-usage-frame-process-us=%lld\n",
                           processUs());
            }
            if (!overviewReady &&
                window->property("activePageId").toString() == "overview" &&
                pageReady(window) && logOverviewReady()) {
              overviewReady = true;
              std::fprintf(stderr, "overview-data-frame-process-us=%lld\n",
                           processUs());
            }
          });
      break;
    }
  });
  if (qEnvironmentVariableIsSet("ROC_PROCESS_START_NS"))
    std::fprintf(stderr, "qt-startup-hook-process-us=%lld\n", processUs());
  QTimer::singleShot(0, qApp, configure);
}
} // namespace

extern "C" bool qtApplicationNotify(void *, QObject *,
                                    QEvent *) asm("_ZN12QApplication6notifyEP7QObjectP6QEvent");
bool qtApplicationNotify(void *application, QObject *receiver, QEvent *event) {
  using Notify = bool (*)(void *, QObject *, QEvent *);
  static const auto original =
      reinterpret_cast<Notify>(dlsym(RTLD_NEXT, "_ZN12QApplication6notifyEP7QObjectP6QEvent"));
  static const bool enabled = qEnvironmentVariableIsSet("ROC_GUI_EVENT_TIMING");
  if (!enabled || !qApp || qApp->thread() != QThread::currentThread() ||
      !receiver || !event) {
    return original(application, receiver, event);
  }

  const QByteArray receiverClass(receiver->metaObject()->className());
  const int type = event->type();
  const auto start = processUs();
  const auto cpuStart = threadCpuUs();
  const bool handled = original(application, receiver, event);
  const auto end = processUs();
  if (end - start > 20000) {
    std::fprintf(stderr,
                 "gui-event type=%d receiver=%s wall-us=%lld gui-cpu-us=%lld "
                 "process-us=%lld\n",
                 type, receiverClass.constData(), end - start,
                 threadCpuUs() - cpuStart, end);
  }
  return handled;
}

Q_COREAPP_STARTUP_FUNCTION(schedule)

QDBusMessage QDBusConnection::call(const QDBusMessage &message,
                                  QDBus::CallMode mode, int timeout) const {
  using Call = QDBusMessage (*)(const QDBusConnection *, const QDBusMessage &,
                               QDBus::CallMode, int);
  static const auto original = reinterpret_cast<Call>(
      dlsym(RTLD_NEXT, "_ZNK15QDBusConnection4callERK12QDBusMessageN5QDBus8CallModeEi"));
  if (!qEnvironmentVariableIsSet("ROC_SYNC_IPC") || !qApp ||
      QThread::currentThread() != qApp->thread() || mode == QDBus::NoBlock ||
      QCoreApplication::arguments().contains(QStringLiteral("--owner")))
    return original(this, message, mode, timeout);
  QElapsedTimer clock;
  clock.start();
  auto reply = original(this, message, mode, timeout);
  std::fprintf(stderr, "gui-sync-dbus interface=%s member=%s work-us=%lld type=%d\n",
               qPrintable(message.interface()), qPrintable(message.member()),
               clock.nsecsElapsed() / 1000, int(reply.type()));
  return reply;
}

bool QProcess::waitForFinished(int timeout) {
  using Wait = bool (*)(QProcess *, int);
  static const auto original =
      reinterpret_cast<Wait>(dlsym(RTLD_NEXT, "_ZN8QProcess15waitForFinishedEi"));
  if (!qEnvironmentVariableIsSet("ROC_PROBE_COMMANDS") || !qApp)
    return original(this, timeout);
  QElapsedTimer clock;
  clock.start();
  const auto finished = original(this, timeout);
  const bool gui = QThread::currentThread() == qApp->thread();
  std::fprintf(stderr, "command-wait program=%s gui=%d work-us=%lld process-us=%lld\n",
               qPrintable(QFileInfo(program()).fileName()), gui,
               clock.nsecsElapsed() / 1000, processUs());
  return finished;
}

namespace {
template <typename Reply>
Reply timedBusLookup(const char *member, const QDBusConnectionInterface *bus,
                     const QString &name,
                     Reply (*lookup)(const QDBusConnectionInterface *, const QString &)) {
  if (!qEnvironmentVariableIsSet("ROC_SYNC_IPC") || !qApp ||
      QThread::currentThread() != qApp->thread() ||
      QCoreApplication::arguments().contains(QStringLiteral("--owner")))
    return lookup(bus, name);
  QElapsedTimer clock;
  clock.start();
  auto reply = lookup(bus, name);
  std::fprintf(stderr,
               "gui-sync-dbus interface=org.freedesktop.DBus member=%s work-us=%lld type=%d\n",
               member, clock.nsecsElapsed() / 1000,
               int(reply.isValid() ? QDBusMessage::ReplyMessage
                                   : QDBusMessage::ErrorMessage));
  return reply;
}
} // namespace

QDBusReply<bool>
QDBusConnectionInterface::isServiceRegistered(const QString &name) const {
  using Lookup = QDBusReply<bool> (*)(const QDBusConnectionInterface *, const QString &);
  static const auto original = reinterpret_cast<Lookup>(dlsym(
      RTLD_NEXT, "_ZNK24QDBusConnectionInterface19isServiceRegisteredERK7QString"));
  return timedBusLookup("NameHasOwner", this, name, original);
}

QDBusReply<QString> QDBusConnectionInterface::serviceOwner(const QString &name) const {
  using Lookup = QDBusReply<QString> (*)(const QDBusConnectionInterface *, const QString &);
  static const auto original = reinterpret_cast<Lookup>(dlsym(
      RTLD_NEXT, "_ZNK24QDBusConnectionInterface12serviceOwnerERK7QString"));
  return timedBusLookup("GetNameOwner", this, name, original);
}
