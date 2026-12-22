#pragma once

#include <QHash>
#include <QString>
#include <QVector>

namespace RoControl {

// The facts about one running process that decide where it belongs.
// groupKey, icon and sessionProcess are filled in by groupProcesses().
struct ProcessFacts {
  int pid = 0;
  int ppid = 0;
  uint ownerId = 0;
  bool kernelThread = false;
  QString comm;       // /proc/<pid>/stat name, at most 15 characters
  QString executable; // argv[0]
  QString argument;   // first argument that is not an option
  QString cgroup;     // unified hierarchy path from /proc/<pid>/cgroup

  QString groupKey;
  QString icon;
  // Part of the desktop session itself: ending it logs the user out.
  bool sessionProcess = false;
};

// An application, a service or another set of processes that belong together.
struct ProcessGroup {
  QString key;
  // application, program, service, session, container or kernel
  QString kind;
  // applications, background, services or kernel
  QString section;
  // Empty when the name has to be translated by the caller (session, kernel
  // and container groups).
  QString name;
  // Icon name from the desktop entry, or an absolute file path.
  QString icon;
  // systemd unit, desktop entry id or container id
  QString detail;
  bool userUnit = false;
};

// Collects processes into groups the way a user thinks about them: by the
// systemd unit the desktop started the application in, then by desktop entry
// and parent process where no such unit exists. Reads desktop entries and unit
// descriptions from disk, so call it from a worker thread. Thread-safe.
QHash<QString, ProcessGroup> groupProcesses(QVector<ProcessFacts> &processes,
                                            const QString &language);

// The process name a user can recognise: the script rather than its
// interpreter, and the full name where the kernel cut it to 15 characters.
QString processDisplayName(const ProcessFacts &process);

} // namespace RoControl
