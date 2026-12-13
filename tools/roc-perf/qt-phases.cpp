// Optional ELF/GCC interposer for the Qt 6 entry points used by main.cpp.
#include <QAnyStringView>
#include <QMap>
#include <QObject>
#include <QVariant>
#include <QtQml/qqmldebug.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <dlfcn.h>

namespace {
template <class Function> Function nextSymbol(const char *name) {
  auto *address = dlsym(RTLD_NEXT, name);
  if (!address) {
    std::fprintf(stderr, "Qt phase probe could not resolve %s\n", name);
    std::abort();
  }
  return reinterpret_cast<Function>(address);
}

void processMark(const char *phase) {
  const auto *origin = std::getenv("ROC_PROCESS_START_NS");
  if (!origin)
    return;
  timespec now{};
  clock_gettime(CLOCK_MONOTONIC, &now);
  const auto startNs = std::strtoll(origin, nullptr, 10);
  const auto elapsedUs =
      (now.tv_sec * 1000000000LL + now.tv_nsec - startNs) / 1000;
  std::fprintf(stderr, "%s-process-us=%lld\n", phase, elapsedUs);
}
} // namespace

extern "C" void qtApplicationConstructor(void *, int &, char **,
                                         int) asm("_ZN12QApplicationC1ERiPPci");
void qtApplicationConstructor(void *self, int &argc, char **argv, int flags) {
  static const auto original = nextSymbol<decltype(&qtApplicationConstructor)>(
      "_ZN12QApplicationC1ERiPPci");
  processMark("application-begin");
  original(self, argc, argv, flags);
  processMark("application-created");
}

extern "C" void
qtEngineConstructor(void *,
                    QObject *) asm("_ZN21QQmlApplicationEngineC1EP7QObject");
void qtEngineConstructor(void *self, QObject *parent) {
  static const auto original = nextSymbol<decltype(&qtEngineConstructor)>(
      "_ZN21QQmlApplicationEngineC1EP7QObject");
#if QT_CONFIG(qml_debug)
  const int port = qEnvironmentVariableIntValue("ROC_QML_PROFILER_PORT");
  if (port > 0 && port <= 65535) {
    QQmlDebuggingEnabler::enableDebugging(true);
    QQmlDebuggingEnabler::setServices(QQmlDebuggingEnabler::profilerServices());
    if (!QQmlDebuggingEnabler::startTcpDebugServer(
            port, QQmlDebuggingEnabler::WaitForClient,
            QStringLiteral("127.0.0.1"))) {
      std::fprintf(stderr, "QML profiler could not open the loopback port\n");
      std::abort();
    }
  }
#endif
  processMark("qml-engine-begin");
  original(self, parent);
  processMark("qml-engine-created");
}

extern "C" void qtEngineSetInitialProperties(void *, const QVariantMap &) asm(
    "_ZN21QQmlApplicationEngine20setInitialPropertiesERK4QMapI7QString8QVariant"
    "E");
void qtEngineSetInitialProperties(void *self, const QVariantMap &properties) {
  static const auto original =
      nextSymbol<decltype(&qtEngineSetInitialProperties)>(
          "_ZN21QQmlApplicationEngine20setInitialPropertiesERK4QMapI7QString8QV"
          "ariantE");
  original(self, properties);
  processMark("qml-initial-properties");
}

extern "C" void
qtEngineLoadFromModule(void *, QAnyStringView, QAnyStringView) asm(
    "_ZN21QQmlApplicationEngine14loadFromModuleE14QAnyStringViewS0_");
void qtEngineLoadFromModule(void *self, QAnyStringView uri,
                            QAnyStringView type) {
  static const auto original = nextSymbol<decltype(&qtEngineLoadFromModule)>(
      "_ZN21QQmlApplicationEngine14loadFromModuleE14QAnyStringViewS0_");
  processMark("qml-load-begin");
  original(self, uri, type);
  processMark("qml-load-return");
}
