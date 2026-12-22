#include "processgroups.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>

#include <memory>
#include <optional>

namespace RoControl {
namespace {

QString baseName(const QString &path) {
  return path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
}

// Programs that only start or interpret something else. They say nothing about
// the application that runs in them.
bool isWrapper(const QString &executable) {
  static const QRegularExpression pattern(QStringLiteral(
      "^(?:env|sh|bash|dash|zsh|fish|python[0-9.]*|perl|ruby|java|node|deno|"
      "bun|electron[0-9]*|gjs|gjs-console|mono|wine|flatpak|snap|bwrap|pkexec|"
      "sudo|gtk-launch|gapplication|xdg-open|systemd-run|uwsm|uwsm-app)$"));
  return pattern.match(executable).hasMatch();
}

QString directoryOf(const QString &path) {
  return path.left(path.lastIndexOf(QLatin1Char('/')));
}

// Directories that hold programs of many applications. Finding a program in
// one of them says nothing about where it belongs.
bool isSharedProgramDir(const QString &dir) {
  static const QRegularExpression pattern(QStringLiteral(
      "^(?:/usr(?:/local)?)?(?:/(?:s?bin|libexec|lib(?:64|32)?|share))?$|"
      "^/(?:opt|tmp|var|home)$|^/(?:home|var/home)/[^/]+(?:/\\.local)?"
      "(?:/(?:bin|lib|share))?$|^/root$"));
  return !dir.startsWith(QLatin1Char('/')) || pattern.match(dir).hasMatch();
}

// The directories an application keeps to itself, as far as the command that
// starts it shows them: where the program really is, and where its start
// script takes over from.
QStringList privateDirsOf(const QString &command) {
  const QString program = command.startsWith(QLatin1Char('/'))
                              ? command
                              : QStandardPaths::findExecutable(command);
  const QString path = QFileInfo(program).canonicalFilePath();
  QStringList dirs{directoryOf(path)};
  QFile file(path);
  if (!path.isEmpty() && file.size() < 64 * 1024 &&
      file.open(QIODevice::ReadOnly) && file.peek(2) == "#!") {
    static const QRegularExpression takeover(
        QStringLiteral("^\\s*exec\\s[^\n]*?(/[^\\s\"';|&$]+)"),
        QRegularExpression::MultilineOption);
    auto it = takeover.globalMatch(QString::fromUtf8(file.readAll()));
    while (it.hasNext())
      dirs.append(directoryOf(it.next().captured(1)));
  }
  for (QString &dir : dirs) {
    if (dir.endsWith(QStringLiteral("/bin")))
      dir = directoryOf(dir);
  }
  dirs.removeIf([](const QString &dir) { return isSharedProgramDir(dir); });
  dirs.removeDuplicates();
  return dirs;
}

// ── Desktop entries ─────────────────────────────────────────────────────────

struct DesktopEntry {
  QString id;
  QString name;
  QString icon;
  bool visible = false;
};

class DesktopEntryIndex {
public:
  // The index is shared and rebuilt only when a directory or the language
  // changed.
  static std::shared_ptr<const DesktopEntryIndex>
  current(const QString &language);

  const DesktopEntry *byId(const QString &id) const {
    const auto exact = m_entries.constFind(id);
    if (exact != m_entries.cend())
      return &*exact;
    return find(m_foldedIds, id.toLower());
  }

  const DesktopEntry *byExecutable(const QString &executable) const {
    return find(m_executables, executable.toLower());
  }

  // The application whose private directory holds this program.
  const DesktopEntry *byLocation(const QString &path) const {
    QString dir = directoryOf(path);
    for (int level = 0; level < 3 && !isSharedProgramDir(dir); ++level) {
      if (const DesktopEntry *entry = find(m_directories, dir))
        return entry;
      dir = directoryOf(dir);
    }
    return nullptr;
  }

private:
  const DesktopEntry *find(const QHash<QString, QString> &ids,
                           const QString &name) const {
    const auto entry = m_entries.constFind(ids.value(name));
    return entry == m_entries.cend() ? nullptr : &*entry;
  }
  void read(const QString &path, const QString &id, const QString &language,
            bool autostart);

  QHash<QString, DesktopEntry> m_entries;
  QHash<QString, QString> m_foldedIds;
  QHash<QString, QString> m_executables;
  QHash<QString, QString> m_directories;
  QHash<QString, QString> m_directoryPrograms;
  // Entries that start their program without further arguments are the
  // application itself rather than one of its actions.
  QHash<QString, int> m_arguments;
};

// The first word of an Exec line that names the program, and how many literal
// arguments follow it.
QString execProgram(const QString &exec, int &arguments) {
  static const QRegularExpression word(
      QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\"|(\\S+)"));
  QString program;
  arguments = 0;
  auto it = word.globalMatch(exec);
  while (it.hasNext()) {
    const auto match = it.next();
    const QString token =
        match.captured(1).isEmpty() ? match.captured(2) : match.captured(1);
    if (!program.isEmpty()) {
      if (!token.startsWith(QLatin1Char('%')))
        ++arguments;
      continue;
    }
    if (token == QStringLiteral("env") ||
        token.endsWith(QStringLiteral("/env")) ||
        token.contains(QLatin1Char('=')))
      continue;
    program = token;
  }
  return program;
}

void DesktopEntryIndex::read(const QString &path, const QString &id,
                             const QString &language, bool autostart) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text) ||
      file.size() > 1024 * 1024)
    return;

  const QString exactName = QStringLiteral("Name[%1]").arg(language);
  const QString shortName =
      QStringLiteral("Name[%1]").arg(language.section(QLatin1Char('_'), 0, 0));
  DesktopEntry entry;
  entry.id = id;
  QString exec;
  QString plain;
  QString localized;
  QString exact;
  bool application = false;
  bool hidden = autostart;
  bool terminal = false;
  bool inEntry = false;
  while (!file.atEnd()) {
    const QString line = QString::fromUtf8(file.readLine()).trimmed();
    if (line.startsWith(QLatin1Char('['))) {
      if (inEntry)
        break;
      inEntry = line == QStringLiteral("[Desktop Entry]");
      continue;
    }
    const int separator = line.indexOf(QLatin1Char('='));
    if (!inEntry || separator <= 0 || line.startsWith(QLatin1Char('#')))
      continue;
    const QString key = line.left(separator).trimmed();
    const QString value = line.mid(separator + 1).trimmed();
    const bool enabled =
        value.compare(QStringLiteral("true"), Qt::CaseInsensitive) == 0;
    if (key == QStringLiteral("Type"))
      application = value == QStringLiteral("Application");
    else if (key == QStringLiteral("Name"))
      plain = value;
    else if (key == exactName)
      exact = value;
    else if (key == shortName)
      localized = value;
    else if (key == QStringLiteral("Icon"))
      entry.icon = value;
    else if (key == QStringLiteral("Exec"))
      exec = value;
    else if (key == QStringLiteral("Terminal"))
      terminal = enabled;
    else if (key == QStringLiteral("NoDisplay") ||
             key == QStringLiteral("Hidden"))
      hidden = hidden || enabled;
  }
  entry.name = !exact.isEmpty()       ? exact
               : !localized.isEmpty() ? localized
                                      : plain;
  if (!application || entry.name.isEmpty())
    return;
  entry.visible = !hidden;
  m_entries.insert(id, entry);
  if (!m_foldedIds.contains(id.toLower()))
    m_foldedIds.insert(id.toLower(), id);

  int arguments = 0;
  const QString command = execProgram(exec, arguments);
  const QString program = baseName(command);
  if (program.isEmpty() || autostart || terminal || isWrapper(program))
    return;
  // Hidden entries still name helpers, but never in place of an application.
  if (hidden)
    arguments += 1000;
  const auto claim = [&](QHash<QString, QString> &ids, const QString &name) {
    if (ids.contains(name) && m_arguments.value(name) <= arguments)
      return;
    ids.insert(name, id);
    m_arguments.insert(name, arguments);
  };
  claim(m_executables, program.toLower());
  const QStringList dirs = privateDirsOf(command);
  for (const QString &dir : dirs) {
    // A directory with the programs of several applications, like that of the
    // Qt tools, belongs to none of them.
    const QString owner = m_directoryPrograms.value(dir, program);
    if (owner == program) {
      m_directoryPrograms.insert(dir, program);
      claim(m_directories, dir);
    } else {
      m_directoryPrograms.insert(dir, QString());
      m_directories.insert(dir, QString());
    }
  }
}

std::shared_ptr<const DesktopEntryIndex>
DesktopEntryIndex::current(const QString &language) {
  QStringList dataDirs =
      QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
  // Applications from these stores stay visible even when the session did not
  // export their directories.
  dataDirs << QDir::homePath() +
                  QStringLiteral("/.local/share/flatpak/exports/share")
           << QStringLiteral("/var/lib/flatpak/exports/share")
           << QStringLiteral("/var/lib/snapd/desktop");
  dataDirs.removeDuplicates();

  QStringList applicationDirs;
  for (const QString &dir : std::as_const(dataDirs))
    applicationDirs << QDir::cleanPath(dir) + QStringLiteral("/applications");
  applicationDirs.removeDuplicates();
  QStringList autostartDirs;
  for (const QString &dir :
       QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation))
    autostartDirs << QDir::cleanPath(dir) + QStringLiteral("/autostart");

  QString signature = language;
  for (const QString &dir : applicationDirs + autostartDirs)
    signature += QStringLiteral("\n%1 %2").arg(dir).arg(
        QFileInfo(dir).lastModified().toMSecsSinceEpoch());

  static QMutex mutex;
  static QString cachedSignature;
  static std::shared_ptr<const DesktopEntryIndex> cached;
  const QMutexLocker lock(&mutex);
  if (cached && cachedSignature == signature)
    return cached;

  auto index = std::make_shared<DesktopEntryIndex>();
  const auto readDirs = [&](const QStringList &dirs, bool autostart) {
    for (const QString &dir : dirs) {
      QDirIterator it(dir, {QStringLiteral("*.desktop")}, QDir::Files,
                      QDirIterator::Subdirectories);
      while (it.hasNext()) {
        const QString path = it.next();
        QString id = path.mid(dir.size() + 1);
        id.chop(int(sizeof(".desktop") - 1));
        id.replace(QLatin1Char('/'), QLatin1Char('-'));
        // Earlier directories override later ones.
        if (!index->m_entries.contains(id))
          index->read(path, id, language, autostart);
      }
    }
  };
  readDirs(applicationDirs, false);
  readDirs(autostartDirs, true);
  cached = index;
  cachedSignature = signature;
  return cached;
}

// ── systemd units ───────────────────────────────────────────────────────────

QString unescapeUnit(const QString &name) {
  static const QRegularExpression escape(
      QStringLiteral("\\\\x([0-9a-fA-F]{2})"));
  QByteArray bytes;
  qsizetype last = 0;
  auto it = escape.globalMatch(name);
  while (it.hasNext()) {
    const auto match = it.next();
    bytes += name.mid(last, match.capturedStart() - last).toUtf8();
    bytes += char(match.captured(1).toInt(nullptr, 16));
    last = match.capturedEnd();
  }
  bytes += name.mid(last).toUtf8();
  return QString::fromUtf8(bytes);
}

QString unitStem(const QString &unit) {
  return unit.left(unit.lastIndexOf(QLatin1Char('.')));
}

// Description= of a unit file, e.g. "Network Manager" for
// NetworkManager.service.
QString unitDescription(const QString &unit, bool userUnit) {
  static QMutex mutex;
  static QHash<QString, QString> cache;
  const QString key =
      (userUnit ? QStringLiteral("u:") : QStringLiteral("s:")) + unit;
  const QMutexLocker lock(&mutex);
  const auto known = cache.constFind(key);
  if (known != cache.cend())
    return *known;

  const int at = unit.indexOf(QLatin1Char('@'));
  const QString instance =
      at < 0 ? QString() : unescapeUnit(unitStem(unit).mid(at + 1));
  QStringList names{unit};
  if (at >= 0)
    names << unit.left(at + 1) + unit.mid(unit.lastIndexOf(QLatin1Char('.')));
  const QString scope =
      userUnit ? QStringLiteral("user") : QStringLiteral("system");
  QStringList dirs;
  if (userUnit)
    dirs << QStandardPaths::writableLocation(
                QStandardPaths::GenericConfigLocation) +
                QStringLiteral("/systemd/user");
  for (const char *root : {"/etc", "/run", "/usr/local/lib", "/usr/lib"})
    dirs << QStringLiteral("%1/systemd/%2")
                .arg(QString::fromLatin1(root), scope);

  QString description;
  for (const QString &dir : std::as_const(dirs)) {
    for (const QString &name : std::as_const(names)) {
      QFile file(dir + QLatin1Char('/') + name);
      if (!description.isEmpty() ||
          !file.open(QIODevice::ReadOnly | QIODevice::Text))
        continue;
      const auto lines = file.read(64 * 1024).split('\n');
      for (const QByteArray &line : lines) {
        if (line.startsWith("Description=")) {
          description = QString::fromUtf8(line.mid(12)).trimmed();
          break;
        }
      }
    }
  }
  description.replace(QStringLiteral("%i"), instance)
      .replace(QStringLiteral("%I"), instance);
  if (description.contains(QLatin1Char('%')))
    description.clear();
  cache.insert(key, description);
  return description;
}

struct Unit {
  enum Kind { None, Application, Service, Container, UserManager, Scope };
  Kind kind = None;
  QString name;
  // Possible desktop entry ids, the most complete one first.
  QStringList appIds;
  bool user = false;
  bool autostart = false;
  uint uid = 0;
};

void parseApplicationUnit(Unit &unit) {
  const bool scope = unit.name.endsWith(QStringLiteral(".scope"));
  QString stem = unitStem(unit.name);

  if (stem.startsWith(QStringLiteral("snap."))) {
    // snap.<snap>.<app>[-<uuid>]
    const QString app = stem.section(QLatin1Char('.'), 2, 2);
    unit.kind = Unit::Application;
    unit.appIds << QStringLiteral("%1_%2").arg(
        stem.section(QLatin1Char('.'), 1, 1), app.section('-', 0, 0));
    return;
  }

  // dbus-:1.2-org.example.App@0.service is an application the session bus
  // started.
  static const QRegularExpression busUnit(
      QStringLiteral("^dbus-:[0-9.]+-(.+)@[0-9]+$"));
  const auto busMatch = busUnit.match(stem);
  if (busMatch.hasMatch()) {
    unit.appIds << unescapeUnit(busMatch.captured(1));
    return;
  }
  if (!stem.startsWith(QStringLiteral("app-")))
    return;

  // app[-<launcher>]-<id>[@<random>].service or app[-<launcher>]-<id>-<random>
  // .scope, with dashes inside the id escaped by launchers that follow the
  // specification.
  unit.kind = Unit::Application;
  stem.remove(0, 4);
  const int at = stem.indexOf(QLatin1Char('@'));
  static const QRegularExpression random(QStringLiteral("^[0-9a-fA-F]{4,}$"));
  QStringList parts;
  if (at >= 0) {
    unit.autostart = stem.mid(at + 1) == QStringLiteral("autostart");
    parts = stem.left(at).split(QLatin1Char('-'), Qt::SkipEmptyParts);
  } else {
    parts = stem.split(QLatin1Char('-'), Qt::SkipEmptyParts);
    if (parts.size() > 1 &&
        (scope || random.match(parts.constLast()).hasMatch()))
      parts.removeLast();
  }
  for (int first = 0; first < parts.size(); ++first) {
    QString id = unescapeUnit(parts.mid(first).join(QLatin1Char('-')));
    if (id.endsWith(QStringLiteral(".desktop")))
      id.chop(int(sizeof(".desktop") - 1));
    unit.appIds << id;
  }
  if (unit.appIds.isEmpty())
    unit.kind = scope ? Unit::Scope : Unit::Service;
}

Unit parseCgroup(const QString &path, uint ownerId) {
  Unit unit;
  unit.uid = ownerId;
  const auto segments = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
  for (const QString &segment : segments) {
    static const QRegularExpression owner(
        QStringLiteral("^user[-@]([0-9]+)\\.(slice|service)$"));
    const auto ownerMatch = owner.match(segment);
    if (ownerMatch.hasMatch()) {
      unit.uid = ownerMatch.captured(1).toUInt();
      unit.user =
          unit.user || ownerMatch.captured(2) == QStringLiteral("service");
      continue;
    }
    const bool scope = segment.endsWith(QStringLiteral(".scope"));
    if (!scope && !segment.endsWith(QStringLiteral(".service")))
      continue;

    unit.name = segment;
    // conmon only supervises the container it is named after.
    static const QRegularExpression container(QStringLiteral(
        "^(?:libpod(?:-conmon)?|docker|crio(?:-conmon)?|cri-containerd|nerdctl)"
        "-([0-9a-f]{12,64})\\.scope$"));
    const auto containerMatch = container.match(segment);
    if (containerMatch.hasMatch()) {
      unit.kind = Unit::Container;
      unit.name = containerMatch.captured(1).left(12);
      return unit;
    }
    if (segment == QStringLiteral("init.scope")) {
      unit.kind = unit.user ? Unit::UserManager : Unit::Service;
      return unit;
    }
    unit.kind = scope ? Unit::Scope : Unit::Service;
    if (unit.user)
      parseApplicationUnit(unit);
    return unit;
  }
  return unit;
}

// ── The desktop session ─────────────────────────────────────────────────────

// Desktop shells, compositors and session managers. The user's applications
// are often their children without belonging to them. Names as in
// /proc/<pid>/stat, cut to 15 characters.
bool isDesktopShell(const QString &comm) {
  static const QSet<QString> names{
      QStringLiteral("plasmashell"),     QStringLiteral("kwin_wayland"),
      QStringLiteral("kwin_x11"),        QStringLiteral("kwin_wayland_wr"),
      QStringLiteral("startplasma-way"), QStringLiteral("startplasma-x11"),
      QStringLiteral("ksmserver"),       QStringLiteral("plasma_session"),
      QStringLiteral("krunner"),         QStringLiteral("gnome-shell"),
      QStringLiteral("gnome-session-b"), QStringLiteral("gnome-session-i"),
      QStringLiteral("gnome-session-s"), QStringLiteral("budgie-wm"),
      QStringLiteral("budgie-panel"),    QStringLiteral("budgie-session-"),
      QStringLiteral("budgie-daemon"),   QStringLiteral("budgie-desktop"),
      QStringLiteral("Hyprland"),        QStringLiteral(".Hyprland-wrapp"),
      QStringLiteral("start-hyprland"),  QStringLiteral("sway"),
      QStringLiteral("labwc"),           QStringLiteral("wayfire"),
      QStringLiteral("river"),           QStringLiteral("niri"),
      QStringLiteral("weston"),          QStringLiteral("mutter"),
      QStringLiteral("cosmic-comp"),     QStringLiteral("cosmic-session"),
      QStringLiteral("cosmic-panel"),    QStringLiteral("xfce4-session"),
      QStringLiteral("xfce4-panel"),     QStringLiteral("xfdesktop"),
      QStringLiteral("xfwm4"),           QStringLiteral("cinnamon"),
      QStringLiteral("cinnamon-sessio"), QStringLiteral("mate-session"),
      QStringLiteral("mate-panel"),      QStringLiteral("marco"),
      QStringLiteral("lxqt-session"),    QStringLiteral("lxqt-panel"),
      QStringLiteral("openbox"),         QStringLiteral("i3"),
      QStringLiteral("bspwm"),           QStringLiteral("awesome")};
  return names.contains(comm);
}

// Display servers and login helpers: just as essential, but they start nothing
// that the user would call an application.
bool isLoginProcess(const QString &comm) {
  static const QSet<QString> names{QStringLiteral("gdm-session-wor"),
                                   QStringLiteral("gdm-wayland-ses"),
                                   QStringLiteral("gdm-x-session"),
                                   QStringLiteral("sddm-helper"),
                                   QStringLiteral("sddm-helper-sta"),
                                   QStringLiteral("plasmalogin-hel"),
                                   QStringLiteral("Xorg"),
                                   QStringLiteral("Xwayland"),
                                   QStringLiteral("X"),
                                   QStringLiteral("uwsm")};
  return names.contains(comm);
}

QString executablePath(const ProcessFacts &process) {
  // Some programs rewrite their command line into a single string.
  return process.executable.section(QLatin1Char(' '), 0, 0);
}

QString readableAppId(const QString &id) {
  return id.count(QLatin1Char('.')) >= 2 ? id.section(QLatin1Char('.'), -1)
                                         : id;
}

} // namespace

QString processDisplayName(const ProcessFacts &process) {
  static const QRegularExpression script(
      QStringLiteral("^/\\S+$|^\\S+\\.(?:py|js|mjs|pl|rb|sh)$"));
  const QString program = baseName(executablePath(process));
  if (isWrapper(program) && script.match(process.argument).hasMatch())
    return baseName(process.argument);
  if (process.comm.size() == 15 && program.startsWith(process.comm))
    return program;
  return process.comm;
}

QHash<QString, ProcessGroup> groupProcesses(QVector<ProcessFacts> &processes,
                                            const QString &language) {
  const auto desktop = DesktopEntryIndex::current(language);
  QHash<QString, ProcessGroup> groups;
  QHash<int, int> indexOfPid;
  QHash<QString, Unit> units;
  // Units that hold a desktop shell also hold everything it started without a
  // unit of its own; they do not describe a single service.
  QSet<QString> shellUnits;
  indexOfPid.reserve(processes.size());
  for (int i = 0; i < processes.size(); ++i) {
    const ProcessFacts &process = processes.at(i);
    indexOfPid.insert(process.pid, i);
    if (process.cgroup.isEmpty())
      continue;
    if (!units.contains(process.cgroup))
      units.insert(process.cgroup,
                   parseCgroup(process.cgroup, process.ownerId));
    if (isDesktopShell(process.comm))
      shellUnits.insert(units.value(process.cgroup).name);
  }

  const auto entryForProcess =
      [&](const ProcessFacts &process) -> const DesktopEntry * {
    const QString program = baseName(executablePath(process));
    const QString name = processDisplayName(process);
    if (const auto *entry =
            isWrapper(name) ? nullptr : desktop->byExecutable(name))
      return entry;
    if (isWrapper(program))
      return nullptr;
    if (const auto *entry = desktop->byExecutable(program))
      return entry;
    return desktop->byLocation(executablePath(process));
  };

  const auto addApplication = [&](uint uid, const DesktopEntry *entry,
                                  const QString &fallbackId, bool autostart) {
    const QString id = entry ? entry->id : fallbackId;
    const QString key = QStringLiteral("app:%1:%2").arg(uid).arg(id);
    if (!groups.contains(key)) {
      const bool application = entry ? entry->visible : !autostart;
      groups.insert(key, {key,
                          application ? QStringLiteral("application")
                                      : QStringLiteral("program"),
                          application ? QStringLiteral("applications")
                                      : QStringLiteral("background"),
                          entry ? entry->name : readableAppId(id),
                          entry ? entry->icon : QString(), id, true});
    }
    return key;
  };

  const auto addSession = [&](uint uid) {
    const QString key = QStringLiteral("session:%1").arg(uid);
    if (!groups.contains(key))
      groups.insert(key, {key, QStringLiteral("session"),
                          QStringLiteral("background"), QString(), QString(),
                          QString(), true});
    return key;
  };

  const auto addOwnRoot = [&](const ProcessFacts &process, uint uid) {
    if (const DesktopEntry *entry = entryForProcess(process))
      return addApplication(uid, entry, entry->id, false);
    const QString name = processDisplayName(process);
    const QString key = QStringLiteral("program:%1:%2").arg(uid).arg(name);
    if (!groups.contains(key)) {
      // Accounts below 1000 belong to the system on every distribution that
      // follows the Linux Standard Base.
      groups.insert(key, {key, QStringLiteral("program"),
                          uid < 1000 ? QStringLiteral("services")
                                     : QStringLiteral("background"),
                          name, QString(), QString(), true});
    }
    return key;
  };

  // The group that the unit of a process names, if it names one.
  const auto groupOfUnit =
      [&](const ProcessFacts &process) -> std::optional<QString> {
    if (process.kernelThread) {
      const QString key = QStringLiteral("kernel");
      if (!groups.contains(key))
        groups.insert(key, {key, key, key, QString(), QString(), QString()});
      return key;
    }
    const Unit unit = units.value(process.cgroup);
    const DesktopEntry *entry = nullptr;
    for (const QString &id : unit.appIds) {
      if ((entry = desktop->byId(id)))
        break;
    }
    switch (unit.kind) {
    case Unit::Application:
      return addApplication(unit.uid, entry, unit.appIds.constLast(),
                            unit.autostart);
    case Unit::Container: {
      const QString key = QStringLiteral("container:%1").arg(unit.name);
      if (!groups.contains(key))
        groups.insert(key, {key, QStringLiteral("container"),
                            QStringLiteral("background"), QString(), QString(),
                            unit.name, unit.user});
      return key;
    }
    case Unit::UserManager:
      return addSession(unit.uid);
    case Unit::Service: {
      if (shellUnits.contains(unit.name))
        return std::nullopt;
      if (unit.user) {
        if (!entry)
          entry = desktop->byId(
              unit.name == QStringLiteral("gnome-terminal-server.service")
                  ? QStringLiteral("org.gnome.Terminal")
                  : unitStem(unit.name));
        if (entry && entry->visible)
          return addApplication(unit.uid, entry, entry->id, false);
      }
      const QString key = unit.user
                              ? QStringLiteral("service:user:%1:%2")
                                    .arg(unit.uid)
                                    .arg(unit.name)
                              : QStringLiteral("service:%1").arg(unit.name);
      if (!groups.contains(key)) {
        QString name = unitDescription(unit.name, unit.user);
        if (name.isEmpty() && !unit.appIds.isEmpty())
          name = entry ? entry->name : processDisplayName(process);
        if (name.isEmpty())
          name = unescapeUnit(unitStem(unit.name));
        groups.insert(key, {key, QStringLiteral("service"),
                            unit.user ? QStringLiteral("background")
                                      : QStringLiteral("services"),
                            name, entry ? entry->icon : QString(), unit.name,
                            unit.user});
      }
      return key;
    }
    case Unit::Scope:
    case Unit::None:
      break;
    }
    return std::nullopt;
  };

  for (int i = 0; i < processes.size(); ++i) {
    if (!processes.at(i).groupKey.isEmpty())
      continue;
    // Walk up until an ancestor settles the group, then give it to everyone on
    // the way.
    QVector<int> chain;
    QString key;
    int current = i;
    while (key.isEmpty()) {
      ProcessFacts &process = processes[current];
      if (!process.groupKey.isEmpty()) {
        key = process.groupKey;
        break;
      }
      chain.append(current);
      const uint uid = process.cgroup.isEmpty()
                           ? process.ownerId
                           : units.value(process.cgroup).uid;
      if (const auto unitGroup = groupOfUnit(process)) {
        key = *unitGroup;
        break;
      }
      if (isDesktopShell(process.comm) || isLoginProcess(process.comm)) {
        key = addSession(uid);
        break;
      }
      const int parent = indexOfPid.value(process.ppid, -1);
      const bool startedBySession =
          parent < 0 || process.ppid <= 1 || chain.contains(parent) ||
          isDesktopShell(processes.at(parent).comm) ||
          units.value(processes.at(parent).cgroup).kind == Unit::UserManager;
      if (startedBySession)
        key = addOwnRoot(process, uid);
      else
        current = parent;
    }
    for (const int member : std::as_const(chain))
      processes[member].groupKey = key;
  }

  // Helpers that outlived their parent, such as crash handlers, are recognised
  // by the private directory they share with the main process of an
  // application.
  QHash<QString, QString> applicationDirs;
  for (const ProcessFacts &process : std::as_const(processes)) {
    if (!process.groupKey.startsWith(QStringLiteral("app:")))
      continue;
    const int parent = indexOfPid.value(process.ppid, -1);
    if (parent >= 0 && processes.at(parent).groupKey == process.groupKey)
      continue;
    const QString dir = directoryOf(executablePath(process));
    if (!isSharedProgramDir(dir))
      applicationDirs.insert(
          QStringLiteral("%1:%2").arg(process.ownerId).arg(dir),
          process.groupKey);
  }
  QSet<QString> used;
  for (ProcessFacts &process : processes) {
    if (process.groupKey.startsWith(QStringLiteral("program:"))) {
      const QString dir = directoryOf(executablePath(process));
      const auto application = applicationDirs.constFind(
          QStringLiteral("%1:%2").arg(process.ownerId).arg(dir));
      if (application != applicationDirs.cend())
        process.groupKey = *application;
    }
    used.insert(process.groupKey);
    // Wherever a shell was started from, it still holds the session.
    process.sessionProcess =
        process.groupKey.startsWith(QStringLiteral("session:")) ||
        isDesktopShell(process.comm) || isLoginProcess(process.comm);
    if (process.kernelThread)
      continue;
    if (const DesktopEntry *entry = entryForProcess(process))
      process.icon = entry->icon;
  }
  groups.removeIf([&](const auto &it) { return !used.contains(it.key()); });
  return groups;
}

} // namespace RoControl
