#include "services/serviceguide.h"

#include <QRegularExpression>

namespace RoControl {

void ServiceGuide::add(Units units, const QString &title,
                       const QString &purpose, const QString &stopEffect) {
  ServiceDescription text;
  text.title = title;
  text.purpose = purpose;
  text.stopEffect = stopEffect;
  text.known = true;
  for (const char *unit : units)
    m_known.insert(QString::fromLatin1(unit), text);
}

void ServiceGuide::warnAtStart(Units units, const QString &effect) {
  for (const char *unit : units)
    m_known[QString::fromLatin1(unit)].startEffect = effect;
}

// Units go by their name without ".service". "user@" stands for all instances
// of user@.service.
ServiceGuide::ServiceGuide() {
  // ── Network ───────────────────────────────────────────────────────────────
  add({"NetworkManager"}, tr("Network connection"),
      tr("Sets up Wi-Fi and cable connections."),
      tr("Your Wi-Fi connection is cut, and no new connection can be "
         "made."));
  add({"NetworkManager-wait-online", "systemd-networkd-wait-online"},
      tr("Waiting for the network"),
      tr("Holds back programs at startup until the network is there."));
  add({"NetworkManager-dispatcher"}, tr("Network tasks"),
      tr("Runs small tasks when a connection starts or ends."));
  add({"wpa_supplicant", "iwd"}, tr("Wi-Fi security"),
      tr("Signs in to Wi-Fi networks that have a password."),
      tr("Your Wi-Fi connection is cut."));
  add({"ModemManager"}, tr("Mobile internet"),
      tr("Runs modems with a SIM card and USB internet sticks."),
      tr("The connection through a SIM card or an internet stick is "
         "cut."));
  add({"systemd-resolved"}, tr("Website addresses (DNS)"),
      tr("Finds the internet address behind a website's name."),
      tr("Websites no longer open, even though the connection stays "
         "up."));
  add({"firewalld"}, tr("Firewall"),
      tr("Blocks unwanted connections from the network."),
      tr("The computer is no longer protected against unwanted "
         "connections."));
  add({"avahi-daemon"}, tr("Devices on the network"),
      tr("Finds printers and computers on the same network."));
  add({"sshd"}, tr("Remote sign-in (SSH)"),
      tr("Lets you sign in to this computer from another one."));
  add({"chronyd", "systemd-timesyncd"}, tr("Clock"),
      tr("Sets the computer's clock over the internet."));

  // ── Devices ───────────────────────────────────────────────────────────────
  add({"bluetooth"}, tr("Bluetooth"),
      tr("Connects headphones, mice, keyboards and phones without a cable."),
      tr("Everything connected over Bluetooth is cut off, including a "
         "mouse or a keyboard."));
  add({"cups"}, tr("Printers"), tr("Sends documents to the printer."),
      tr("Printing stops, including a document that is being printed "
         "now."));
  add({"cups-browsed"}, tr("Network printers"),
      tr("Adds printers that others share on the network."));
  add({"udisks2"}, tr("Disks and USB sticks"),
      tr("Opens disks and USB sticks when you plug them in."));
  add({"bolt"}, tr("Thunderbolt"),
      tr("Approves devices on the Thunderbolt port."));
  add({"systemd-udevd"}, tr("Device detection"),
      tr("Recognizes devices you plug in and prepares their drivers."));
  add({"systemd-modules-load"}, tr("Drivers at startup"),
      tr("Loads drivers that are needed while the computer starts."));
  add({"upower"}, tr("Battery level"),
      tr("Reports how full the battery is and how long it lasts."));
  add({"colord"}, tr("Color profiles"),
      tr("Makes the screen and the printer show colors correctly."));
  add({"pcscd"}, tr("Smart card reader"),
      tr("Runs readers for e-signature and identity cards."));
  add({"fprintd"}, tr("Fingerprint reader"),
      tr("Recognizes your fingerprint when you sign in."));
  add({"iio-sensor-proxy"}, tr("Rotation and light sensors"),
      tr("Reports how the computer is held and how bright the room is."));
  add({"smartd"}, tr("Disk health"),
      tr("Watches the disks and warns when one shows signs of failing."));
  add({"mdmonitor"}, tr("Disk groups (RAID)"),
      tr("Warns when a disk in a disk group fails."));
  add({"lvm2-monitor"}, tr("Logical disks (LVM)"),
      tr("Watches storage that is spread over several disks."));
  add({"fstrim"}, tr("SSD care"),
      tr("Tells the SSD which storage is free, so that it stays fast."));
  add({"fwupd"}, tr("Device firmware updates"),
      tr("Finds and installs updates for the BIOS and other devices."),
      tr("Do not stop it while an update is being installed. That can "
         "damage the device."));
  add({"fwupd-refresh"}, tr("Search for firmware updates"),
      tr("Downloads the list of new firmware from time to time."));
  add({"passim"}, tr("Update sharing"),
      tr("Shares downloaded update information with computers on the same "
         "network."));
  add({"systemd-rfkill"}, tr("Wireless switch"),
      tr("Remembers whether Wi-Fi and Bluetooth were turned on."));
  add({"systemd-backlight@"}, tr("Brightness"),
      tr("Remembers the brightness of the screen and of the keyboard light."));

  // ── Sound ─────────────────────────────────────────────────────────────────
  add({"alsa-state", "alsa-restore"}, tr("Sound card settings"),
      tr("Saves the settings of the sound card and restores them at startup."));
  add({"rtkit-daemon"}, tr("Sound priority"),
      tr("Gives sound programs priority, so that the sound does not stutter."));
  add({"pipewire"}, tr("Sound and screen sharing"),
      tr("Plays sound and runs the microphone and screen sharing."),
      tr("The sound, the microphone and screen sharing stop."));
  add({"pipewire-pulse", "pulseaudio"}, tr("Sound of programs"),
      tr("Plays the sound of browsers and many other programs."),
      tr("Browsers and many other programs go silent."));
  add({"wireplumber"}, tr("Choice of sound device"),
      tr("Decides which speakers or headphones the sound comes from."),
      tr("The sound stops."));

  // ── Speed and power ───────────────────────────────────────────────────────
  add({"tuned", "tuned-ppd", "power-profiles-daemon"}, tr("Power mode"),
      tr("Applies the power mode: power saver, balanced or performance."));
  add({"thermald"}, tr("Heat protection"),
      tr("Keeps Intel processors from getting too hot."));
  add({"intel_lpmd"}, tr("Intel power saving"),
      tr("Moves light work to the economical processor cores."));
  add({"irqbalance"}, tr("Processor load"),
      tr("Spreads the work of the hardware across the processor cores."));
  add({"lm_sensors"}, tr("Temperature sensors"),
      tr("Prepares the temperature and fan sensors at startup."));
  add({"uresourced"}, tr("Desktop priority"),
      tr("Keeps the desktop smooth while programs work hard."));
  add({"systemd-oomd"}, tr("Memory protection"),
      tr("Closes the program that uses the most memory before it runs out."));
  add({"switcheroo-control"}, tr("Choice of graphics card"),
      tr("Helps games use the stronger card when there are two."));
  add({"gamemoded"}, tr("Game mode"), tr("Gives a running game more speed."));

  // ── Graphics cards and computer makers ────────────────────────────────────
  add({"nvidia-powerd"}, tr("NVIDIA power sharing"),
      tr("Shares power between the processor and the graphics card in "
         "laptops."));
  add({"nvidia-persistenced"}, tr("NVIDIA standby"),
      tr("Keeps the graphics card ready while no program uses it."));
  add({"nvidia-suspend", "nvidia-hibernate", "nvidia-suspend-then-hibernate",
       "nvidia-resume"},
      tr("NVIDIA and sleep"),
      tr("Saves the content of the graphics card before sleep and restores it "
         "afterwards."));
  add({"nvidia-fallback"}, tr("Substitute graphics driver"),
      tr("Loads the open source driver when the NVIDIA driver does not work."));
  add({"akmods", "akmods@"}, tr("Driver build"),
      tr("Builds drivers such as NVIDIA's for a new kernel."),
      tr("A driver that is being built now stays unfinished."));
  add({"asusd"}, tr("ASUS settings"),
      tr("Applies settings such as the charge limit and the keyboard light on "
         "ASUS laptops."));
  add({"supergfxd"}, tr("ASUS graphics switch"),
      tr("Switches ASUS laptops between their graphics cards."));

  // ── Signing in and security ───────────────────────────────────────────────
  add({"gdm", "sddm", "lightdm", "plasmalogin"}, tr("Sign-in screen"),
      tr("Shows the screen where you choose your user and type your "
         "password."));
  add({"accounts-daemon"}, tr("User accounts"),
      tr("Gives programs your user name and picture."));
  add({"polkit"}, tr("Administrator permission"),
      tr("Decides which tasks need the administrator password."));
  add({"systemd-logind"}, tr("Session management"),
      tr("Handles signing in, sleep and the power button."));
  add({"user@"}, tr("Your session"),
      tr("Runs all programs and services of a signed-in user."));
  add({"user-runtime-dir@"}, tr("Session folder"),
      tr("Creates the folder that programs need while you are signed in."));
  add({"systemd-homed"}, tr("Portable accounts"),
      tr("Manages encrypted user accounts that can move to another computer."));
  add({"systemd-userdbd"}, tr("User information"),
      tr("Gives programs the list of users and groups."));
  add({"auditd"}, tr("Security records"),
      tr("Records events that matter for security."));
  add({"setroubleshootd"}, tr("SELinux messages"),
      tr("Explains why the security system blocked a program."));
  add({"sssd"}, tr("Company accounts"),
      tr("Lets you sign in with an account from a company network."));
  add({"gpg-agent", "ssh-agent", "gcr-ssh-agent"}, tr("Keys"),
      tr("Keeps your SSH and encryption keys ready while you are signed in."));
  add({"plasma-polkit-agent"}, tr("Password window"),
      tr("Asks for the administrator password when a task needs it."),
      tr("Tasks that need the administrator password fail without "
         "asking for it."));
  add({"plasma-kwallet-pam"}, tr("Password store"),
      tr("Opens your saved passwords when you sign in."));

  // ── Core of the system ────────────────────────────────────────────────────
  add({"dbus-broker", "dbus-daemon"}, tr("Communication between programs"),
      tr("Passes messages between programs."));
  add({"systemd-journald"}, tr("System log"),
      tr("Collects the messages of the system and of programs."));
  add({"rsyslog"}, tr("Log files"),
      tr("Also writes the messages of the system to text files."));
  add({"crond"}, tr("Scheduled tasks"), tr("Starts tasks at fixed times."));
  add({"atd"}, tr("One-time tasks"),
      tr("Runs a task once at the time you set."));
  add({"systemd-machined"}, tr("Virtual machines"),
      tr("Keeps the list of running virtual machines and containers."));
  add({"systemd-hostnamed"}, tr("Computer name"),
      tr("Lets programs read and change the name of the computer."));
  add({"systemd-localed"}, tr("Language and keyboard"),
      tr("Lets settings change the language and the keyboard layout."));
  add({"systemd-timedated"}, tr("Date and time"),
      tr("Lets settings change the time and the time zone."));
  add({"systemd-tmpfiles-clean"}, tr("Temporary files"),
      tr("Deletes old temporary files."));
  add({"logrotate"}, tr("Log clean-up"),
      tr("Packs old log files and deletes the oldest."));
  add({"plocate-updatedb"}, tr("File list"),
      tr("Updates the list of files that the locate command searches."));
  add({"getty@"}, tr("Text sign-in"),
      tr("Offers a sign-in without a desktop, for example with Ctrl+Alt+F3."));
  add({"systemd-fsck@", "systemd-fsck-root"}, tr("Disk check"),
      tr("Checks a disk for errors while the computer starts."));
  add({"systemd-cryptsetup@"}, tr("Encrypted disk"),
      tr("Unlocks an encrypted disk while the computer starts."));
  add({"systemd-coredump@", "drkonqi-coredump-processor@",
       "drkonqi-coredump-launcher@", "abrtd", "abrt-journal-core", "abrt-oops",
       "abrt-xorg"},
      tr("Crash reports"),
      tr("Saves what helps to find out why a program crashed."));
  add({"mcelog"}, tr("Hardware errors"),
      tr("Records errors that the processor and the memory report."));
  add({"systemd-poweroff", "systemd-halt"}, tr("Shutting down"),
      tr("Turns the computer off."));
  add({"systemd-reboot", "systemd-kexec", "systemd-soft-reboot"},
      tr("Restarting the computer"), tr("Restarts the computer."));
  add({"systemd-suspend", "systemd-hibernate", "systemd-hybrid-sleep",
       "systemd-suspend-then-hibernate"},
      tr("Sleep"), tr("Puts the computer to sleep."));
  add({"systemd-exit"}, tr("End of the session"), tr("Closes your session."));
  add({"emergency", "rescue"}, tr("Repair mode"),
      tr("Offers only a text screen, to repair a system that does not start."));

  // ── Programs and updates ──────────────────────────────────────────────────
  add({"dnf5daemon-server", "packagekit"}, tr("Installing programs"),
      tr("Installs, updates and removes programs."),
      tr("An installation that is running now is interrupted. That "
         "can leave programs broken."));
  add({"dnf-makecache"}, tr("Program list"),
      tr("Downloads the list of available programs from time to time."));
  add({"flatpak-system-helper"}, tr("App installation (Flatpak)"),
      tr("Installs and updates Flatpak apps."));
  add({"flatpak-add-fedora-repos"}, tr("App source (Flatpak)"),
      tr("Adds Fedora's source for Flatpak apps once."));
  add({"ro-store-update-check"}, tr("Search for app updates"),
      tr("Checks once a day whether Ro-Store has updates."));
  add({"ro-store-firstboot"}, tr("First app installation"),
      tr("Installs the chosen apps after the first setup."));
  add({"plasma-setup"}, tr("First setup"),
      tr("Guides you through the setup when the computer starts for the first "
         "time."));
  add({"livesys", "livesys-late"}, tr("Live system"),
      tr("Prepares the system when it runs from a USB stick."));
  add({"ro-control", "ro-control-user"}, tr("Control service"),
      tr("Applies the fan and power settings of the Hardware Center."));

  // ── Virtual machines and containers ───────────────────────────────────────
  add({"qemu-guest-agent", "vboxservice", "vboxclient", "vmtoolsd", "vgauthd",
       "spice-vdagentd", "spice-vdagent"},
      tr("Virtual machine tools"),
      tr("Helps when this system itself runs in a virtual machine."));
  add({"libvirtd", "virtqemud"}, tr("Virtual machine manager"),
      tr("Starts and manages virtual machines on this computer."));
  add({"docker", "podman", "containerd"}, tr("Containers"),
      tr("Runs programs in containers."));

  // ── Desktop ───────────────────────────────────────────────────────────────
  add({"plasma-plasmashell"}, tr("Desktop and panels"),
      tr("Shows the desktop, the panels and the application menu."),
      tr("The panel, the application menu and the wallpaper "
         "disappear. Open programs stay open."));
  add({"plasma-kwin_wayland"}, tr("Window manager"),
      tr("Draws all windows on the screen."));
  add({"plasma-ksmserver"}, tr("Signing out"),
      tr("Closes programs properly when you sign out."));
  add({"plasma-kded6"}, tr("Desktop helpers"),
      tr("Runs small tasks of the desktop, for example for the network and the "
         "keyboard."));
  add({"plasma-krunner"}, tr("Quick search"),
      tr("Opens the search with Alt+Space."));
  add({"plasma-powerdevil"}, tr("Energy saving"),
      tr("Dims the screen, starts sleep and controls the brightness."),
      tr("The screen no longer turns off by itself, and the "
         "brightness keys stop working."));
  add({"plasma-kglobalaccel"}, tr("Keyboard shortcuts"),
      tr("Makes keyboard shortcuts work in every program."));
  add({"plasma-kactivitymanagerd"}, tr("Recently used"),
      tr("Remembers which files and programs you used."));
  add({"plasma-ksystemstats"}, tr("System load"),
      tr("Measures the load for the desktop's system monitor."));
  add({"xdg-desktop-portal", "plasma-xdg-desktop-portal-kde",
       "xdg-desktop-portal-gtk", "xdg-desktop-portal-gnome",
       "xdg-desktop-portal-hyprland", "xdg-desktop-portal-wlr",
       "xdg-document-portal", "xdg-permission-store", "flatpak-portal",
       "flatpak-session-helper"},
      tr("Permissions of apps"),
      tr("Lets apps open files and share the screen with your permission."));
  add({"plasma-xembedsniproxy"}, tr("Old tray icons"),
      tr("Shows the icons of older programs next to the clock."));
  add({"kde-baloo", "localsearch-3"}, tr("File search"),
      tr("Keeps a list of your files, so that the search finds them quickly."));
  add({"kio-fuse", "gvfs-daemon", "gvfs-metadata"}, tr("Network folders"),
      tr("Opens files from network folders and phones in programs."));
  add({"obex"}, tr("Files over Bluetooth"),
      tr("Sends and receives files over Bluetooth."));
  add({"mpris-proxy"}, tr("Headphone buttons"),
      tr("Makes the play button on Bluetooth headphones work."));
  add({"at-spi-dbus-bus"}, tr("Accessibility"),
      tr("Connects screen readers and other aids with programs."));
  add({"speech-dispatcher", "speech-dispatcherd"}, tr("Speech output"),
      tr("Reads texts aloud for programs."));
  add({"orca"}, tr("Screen reader"), tr("Reads aloud what is on the screen."));
  add({"dconf"}, tr("Program settings"),
      tr("Saves the settings of programs such as those from GNOME."));
  add({"xdg-user-dirs"}, tr("Your folders"),
      tr("Creates folders such as Documents, Music and Pictures."));
  add({"geoclue"}, tr("Location"),
      tr("Tells programs where you are if you allow it."));

  // ── What takes the session with it ────────────────────────────────────────
  const QString endsSession =
      tr("Your session can close at once. Save your work first.");
  for (const char *unit :
       {"gdm", "sddm", "lightdm", "plasmalogin", "systemd-logind", "user@",
        "user-runtime-dir@", "dbus-broker", "dbus-daemon",
        "plasma-kwin_wayland", "plasma-ksmserver"}) {
    ServiceDescription &text = m_known[QString::fromLatin1(unit)];
    text.stopEffect = endsSession;
    text.holdsSession = true;
    text.delicate = true;
  }

  // ── What must not be interrupted, not even for a moment ───────────────────
  for (const char *unit :
       {"fwupd", "dnf5daemon-server", "packagekit", "akmods", "akmods@"})
    m_known[QString::fromLatin1(unit)].delicate = true;

  // ── What starting one of these does at once ───────────────────────────────
  warnAtStart({"systemd-poweroff", "systemd-halt"},
              tr("The computer turns off at once. Unsaved work is lost."));
  warnAtStart({"systemd-reboot", "systemd-kexec", "systemd-soft-reboot"},
              tr("The computer restarts at once. Unsaved work is lost."));
  warnAtStart({"systemd-suspend", "systemd-hibernate", "systemd-hybrid-sleep",
               "systemd-suspend-then-hibernate"},
              tr("The computer goes to sleep at once."));
  warnAtStart({"systemd-exit"}, endsSession);
  warnAtStart({"emergency", "rescue"},
              tr("Everything closes at once and only a text screen remains. "
                 "Unsaved work is lost."));
}

// Desktops start applications as services of the session, for example
// app-org.kde.kgpg@autostart.service or dbus-:1.2-org.example.App@0.service.
bool ServiceGuide::describeProgram(const ServiceSummary &service,
                                   const QString &stem,
                                   ServiceDescription &text) {
  static const QRegularExpression application(
      QStringLiteral("^app-(.+?)(?:@(.*)|-[0-9a-fA-F]{4,})$"));
  static const QRegularExpression onRequest(
      QStringLiteral("^dbus-:[0-9.]+-(.+)@[0-9]+$"));
  const auto app = application.match(stem);
  const auto bus = onRequest.match(stem);
  if (!app.hasMatch() && !bus.hasMatch())
    return false;

  text.program = true;
  text.delicate = true;
  text.stopEffect = tr("The program closes. Unsaved work in it is lost.");
  QString id = app.hasMatch() ? app.captured(1) : bus.captured(1);
  // The desktop describes such a unit with the name of the application.
  if (app.hasMatch() && !service.description.isEmpty() &&
      service.description != service.name) {
    text.title = service.description;
    text.known = true;
  } else {
    text.title = id.replace(QStringLiteral("\\x2d"), QStringLiteral("-"));
  }
  if (bus.hasMatch()) {
    text.purpose = tr("A program that another program started.");
  } else if (app.captured(2) == QStringLiteral("autostart")) {
    text.purpose = tr("A program that starts when you sign in.");
  } else {
    text.purpose = tr("A program you opened.");
  }
  return true;
}

ServiceDescription ServiceGuide::describe(const ServiceSummary &service) const {
  QString stem = service.name;
  if (stem.endsWith(QStringLiteral(".service")))
    stem.chop(int(sizeof(".service") - 1));
  const auto instance = stem.indexOf(QLatin1Char('@'));
  const auto known =
      m_known.constFind(instance < 0 ? stem : stem.left(instance + 1));
  if (known != m_known.cend())
    return *known;

  ServiceDescription text;
  if (service.scope == ServiceScope::User &&
      describeProgram(service, stem, text))
    return text;

  text.title = stem;
  // The many small steps of starting and shutting down are not worth a name
  // each, but it helps to know that this is what they are.
  static const QRegularExpression step(QStringLiteral(
      "^(?:dracut|initrd|plymouth|breakpoint|kmod)-|^modprobe@|^ldconfig$|"
      "^systemd-(?:battery-check|binfmt|bless-boot|boot-|bsod|confext|"
      "factory-reset-complete|firstboot|growfs-|hibernate-(?:clear|resume)|"
      "homed-(?:activate|firstboot)|hwdb-update|journal-(?:catalog|flush)|"
      "machine-id-commit|network-generator|pcr|quotacheck|random-seed|"
      "remount-fs|repart|sysctl|sysext|sysusers|tmpfiles-setup|tpm2-setup|"
      "udev-|update-|user-sessions|userdb-load|vconsole-setup|volatile-root)"));
  if (step.match(stem).hasMatch())
    text.purpose =
        tr("Does a short job while the computer starts or shuts down.");
  return text;
}

} // namespace RoControl
