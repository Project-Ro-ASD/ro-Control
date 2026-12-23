# Changelog

All notable changes to **ro-Control** will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [v1.5.1] — 2026-12-23

### Changed

- The background service ends 30 seconds after ro-Control has closed, and starts
  again by itself when it is needed. Until now it kept running with about 70 MB
  of memory and asked the graphics card every 15 seconds. While ro-Control is
  open, the service asks the card when a page needs its values, not every
  second. Where ro-Control can control the GPU fan, the service keeps running
  and measures the temperature every 250 ms, as before.
- The open window asks the graphics card every 15 seconds, not every second,
  while it is minimized or shows a page without values of the card.
- The services page starts with one sentence: all is well, or which service
  stopped, with a button that restarts it. More than a hundred common services
  have a plain name and say what they are for, for example "Printers" instead of
  `cups`. The words of systemd are under "Technical details".
- The services page offers only what a service can do at the moment. Before it
  stops one, it says what will no longer work. It asks less often otherwise.
- Templates, second names of a service and services that are not installed are
  no longer listed on the services page.

### Fixed

- The background service kept the library of the NVIDIA driver open when it had
  no more use for it, which took about 20 MB of memory.
- The services page showed the states of systemd in English in every language.
- When System Health opened a service, the list did not move to it, and a new
  check of the services moved the list back to its start.
- A service that stopped with an error right after its start was reported as
  started, and the details showed the old startup setting after a change.

## [v1.5.0] — 2026-12-23

### Added

- The process page groups processes by the application, background program or
  service they belong to. An arrow opens the group. Every row has an icon, and
  programs without one get a symbol for their kind.
- Process states are explained in plain words, with what to do about them. An
  application can be closed with all its processes, and a paused one resumed.
- The driver page has one card per graphics card, with one sentence on its
  state and the one thing to do about it. AMD, Intel and virtual cards get a
  card too, including an optional button for H.264/H.265 video decoding.
- ro-Control picks the NVIDIA driver from the card's PCI device ID. Maxwell,
  Pascal and Volta cards get the 580 series and an explanation why; on Kepler
  and older cards nothing is installed.
- A guide for approving the driver's signing key when Secure Boot blocks it.

### Changed

- `ro-control driver install` no longer has `--open-source`. The driver's
  packages choose the kernel module that the card supports.
- The newest version is the one the package repositories offer, not the one on
  NVIDIA's website, which ro-Control cannot install.
- System Health starts with what needs attention and what to do about it. Below
  that, every part of the computer shows its measured value. The long list of
  checks moved to "All checks".
- The Power page starts with the power mode, then shows how full and how worn
  the battery is and how much power the computer draws, in plain words.
- The page for the computer's maker is called "ASUS settings", or by the name
  of another maker, and has one card per setting. The charge limit and the
  keyboard light change with one click, without a confirmation window. What
  cannot be changed says why. The page is only in the menu if the computer has
  such a setting; most desktop computers do not.
- A system service has the same name everywhere in Turkish.
- `ro-control power set-clocks` accepts what the card reports as its range,
  instead of fixed limits, and refuses other values instead of changing them.
- The fan page only shows the wizard and the profiles when a fan can be set, and
  says why when none can.

### Removed

- The list of power mode requests by games and applications on the Power page.
  Its buttons were always disabled. The page no longer scans all processes.
- "Game mode and power profile" in the details of a process, and its row in
  System Health. A mode saved there for an application was never applied. The
  Power page still shows whether GameMode is on.
- The Coolbits setting, which only `nvidia-settings` needed.

### Fixed

- The fan speed and the clock offsets of NVIDIA cards could not be set. The
  service used `nvidia-settings`, which needs the desktop session of the user.
  It uses the driver's own library (NVML) now, so the temperature protection
  works on these cards too.
- After a crash of the service, or when the application was closed during a fan
  test, a fan stayed at the speed that ro-Control had set.
- A failed driver build was reported as a success, because `akmods` always
  exits with 0. The installed module is checked now.
- The driver was copied into the boot image. After an update outside ro-Control
  the old copy was loaded at startup. Existing copies are removed.
- On a system with an older kernel, the installation added the newest kernel
  without its `kernel-modules` package.
- The driver is built for the kernel that starts next, not for the running one.
- After an update, ro-Control could report that nothing had changed and not ask
  for a restart.
- "Rebuild driver" did nothing when the driver had never been built.
- Removing the driver left most of its packages and its boot options behind.
- The GPU temperature was missing with NVIDIA 620 drivers, which write it with
  decimals (#107).
- Files in `/proc` and `/sys` were read as empty: disks, swap, the processor
  model and loaded kernel modules could be missing (#108).
- Laptop fans were not counted, had the wrong name or no temperature, and the
  CPU fan was listed twice (#109).
- The GPU fan could show the speed of another fan, and cards without a fan that
  can be controlled, such as most laptops, were offered fan control.
- A CPU that was already too hot when the service started raised no warning
  until its temperature changed.
- The background service ran `nvidia-smi` about five times a second, even with
  ro-Control closed. Now it asks the graphics card every 15 seconds, or every
  second while ro-Control is open. It does not ask an NVIDIA card that is
  asleep. Where ro-Control can control the GPU fan, it still measures the
  temperature every 250 ms, on NVIDIA cards through the driver's own library.
- Some icons were solid squares, depending on the icon theme. The application
  uses its own drawings now.
- The overview had no scroll bar, and the text of the storage card did not fit.
- The application's name was cut off in the sidebar, the AI page showed the
  card's vendor twice, and two filters on the services page had the same name
  in Turkish.
- The battery charge limit of ASUS laptops could not be changed. ro-Control used
  an old name of the ASUS service (`asusd`) and sent the limit as the wrong type
  of number.
- The Power page had no capacity and no power draw for batteries that report
  their charge instead of their energy, as ASUS laptops do.
- The power modes on the ASUS page were always disabled on Fedora and Ro-ASD,
  which use `tuned-ppd`.
- On a busy computer, the charge limit could stay disabled for a minute, and the
  ASUS page said that the ASUS service was not running. The service manager had
  only one second to answer.
- The ASUS page was partly in English in every language.
- 180 texts had no German, Spanish or Turkish translation. The confirmation on
  the AI page showed `\n` in these languages.
- English texts said "1 process(es)" instead of "1 process".

## [v1.4.3] — 2026-12-19

### Fixed

- NVIDIA driver installation stopped at the preflight check on every fresh
  system: it required `kernel-devel` for the running kernel to be installed
  beforehand, and a fresh Ro-ASD or Fedora KDE install has none (#57).
  - The proprietary and Open Kernel Modules installs now add
    `kernel-devel-<running kernel>` to the same DNF transaction. The helper
    reads the release from `/proc/sys/kernel/osrelease` and validates it.
  - Preflight checks whether the repositories offer that package. When the
    running kernel is older than the repositories, it asks the user to update
    the system and restart first, instead of reporting missing headers.
  - Headers for a different kernel no longer satisfy the check; akmods builds
    for the running kernel only.

## [v1.4.2] — 2026-12-19

### Removed

- The separate read-only `ro-control-preview` package, its `src/preview`
  sources and the `BUILD_READ_ONLY_PREVIEW` build option. The `ro-control`
  RPM obsoletes `ro-control-preview`, so an installed preview is replaced on
  upgrade. The read-only preview acceptance documents under `docs/roc-rc-001/`
  are kept as historical records.

## [v1.4.1] — 2026-12-17

### Changed

- The user-visible name follows the system language: "Donanım Merkezi" in
  Turkish, "Hardware Center" in English. Package, binary and D-Bus names are
  unchanged.
- Published as a complete, immutable release; the v1.4.0 release workflow
  stopped at its final identity check and v1.4.0 never reached the Ro-ASD
  channels.

## [v1.4.0] — 2026-12-16

### Changed

- Stable release of the 1.4.0 candidate. Ro-ASD is treated as a supported
  Fedora-family platform. RPM Release is `1`.

## [v1.4.0-rc.1] — 2026-12-15

### Added

- System Health diagnostics and exportable reports, richer Linux GPU and OEM
  inventory, driver and firmware compatibility views, local AI runtime
  assessment and application performance profiles.
- A separately built read-only inventory and telemetry preview.

### Changed

- Organize the desktop around an adaptive sidebar and page-specific status.
  Remove the global header.
- Use the tray for navigation. Cooling and Power open their respective pages.
  Tray activation and secondary GUI launches share the existing window path.

### Improved

- Reuse Control1 connection evidence in the native tray tooltip and update
  localized tray labels when the application language changes.
- Refresh static inventory independently from live telemetry and schedule
  optional monitors by visible route and active view.

### Fixed

- Guard Control1 reads and signal handling across owner changes and correlate
  GPU thermal samples with the selected GPU identity.
- Improve driver transaction, unavailable service and pending report states.

### Security

- Preserve caller identity and delayed Polkit authorization for GPU selection.
  Keep the preview isolated from the full service, helper, and D-Bus policy.
- Remove direct fan and power mutations from the tray.

### Performance

- Gate optional sampling by active view, batch telemetry history and defer
  background discovery during desktop startup.

### UI/UX

- Modernize diagnostic, thermal, power and monitoring pages with shared theme
  tokens and translated states. Deliver thermal alerts through KNotification.

### Packaging

- Prepare RPM Version `1.4.0` with Release `0.1.rc1` plus Fedora's dist suffix.
  RC tags can build internal artifacts. Publication and the Ro-Repo producer
  bundle require stable release metadata.

### Ecosystem Integration

- Use the live Ro-Store Navigation1 package/search surface where compatible,
  including repository hints and manual fallback. Maintain the Sentinel IPC 1.1
  client contract and RO-Kernel / Ro-Repo evidence reporting.

### Known Issues

- Independent physical thermal safety acceptance is blocked. The historical
  30-minute daemon timing run failed its 375 ms bound.
- Live Ro-Store and Sentinel services, real OEM/GPU coverage, installed
  production images and native desktop acceptance remain open.

## [v1.3.5] - 2026-10-21

### Fixed
- Prevent a startup crash when following a translated system language by handling
  locale changes separately from translator notifications and blocking reentry.
- Cover Turkish, German and Spanish startup with real translation catalogs,
  and run installed Fedora 44/45 RPM GUI checks under a Turkish locale.

## [v1.3.4] - 2026-10-21

### Fixed
- Keep a single GUI instance per user runtime directory. Reopening activates the
  existing window; hidden/minimized windows and startup requests are handled.
- Recover the GUI instance lock after a crash without affecting CLI/daemon modes.

### Changed
- Apply shared Ro-Theme light/dark palettes, navy accents, token-based geometry,
  keyboard focus and reduced-motion transitions.
- Verify simultaneous launches and crash recovery with the installed Fedora
  44/45 x86_64/aarch64 RPMs, in addition to the 15 CTest suites.
- Include the V2 packaging and publication fixes prepared below.

## [v1.3.3] - prepared only; not published

### Fixed
- Complete release publication using the workflow token's supported permissions.
  Repository immutability settings require administrator read access and are
  checked by the release operator before tagging; CI verifies the published
  release's actual immutable status and all artifact provenance.
- Include the Fedora 44/45 RPM and NVIDIA helper fixes prepared below.

## [v1.3.2] - 2026-10-20 (tag only; no GitHub Release)

The publication attempt stopped at an administrator-only settings query before
creating a release. The tag is preserved; its publication fix was prepared in v1.3.3 and ships in v1.3.4.


### Fixed
- Allow the installer's exact `env LANG=C dnf` privileged-helper wrapper;
  arbitrary environment assignments and commands remain rejected.

### Changed
- Prepare native Fedora 44/45 RPM and matching SRPM sets, per-distribution
  checksums, installed CLI/QML/D-Bus verification and package upgrade checks.
- Keep Fedora 45 evidence separate from the Fedora 44 Ro-Repo V2 contract.
- Add a booted Fedora 45 qualification runbook and read-only evidence collector.
- Physical NVIDIA installation, Secure Boot and reboot qualification remain
  tracked in issues #57 and #58; container results do not establish those claims.

## [v1.3.1] - 2026-09-07

### Added
- **Localized GPU Names:**
  - Friendly, localized names for common NVIDIA GPU models across the system, NVIDIA, and monitor providers, now shown on the Monitor and System pages (TR/DE/ES).
- **Fan Rescan Wizard V2:**
  - Redesigned discovery wizard with a discovered cooling channel list (per-fan type icon, live RPM/speed, Controllable/Monitored badges).
  - **Quick Acoustic Test (4s):** briefly forces a fan to 100% to verify audible airflow, then automatically restores the previous fan control state. Supported for CPU and GPU channels via `testFanSpeedForFan()` / `restoreFanControlForFan()`.
  - Clear empty state when hardware exposes no direct PWM tachometers (ACPI standard thermal mode).
- **Hardware re-detection:** `rescanHardware` forces a full hardware and platform re-detection from the GUI.
- **zram/zswap telemetry:** summary card with compressed memory stats, compression ratio, and physical footprint.
- **Modernized diagnostic report:** dynamic report cards, search/filter, and Markdown preview.

### Changed
- Fan RPM polling now backs off from five seconds to 30 seconds when the
  optional `nvidia-settings` endpoint is unavailable, while keeping sysfs
  telemetry and thermal safety evaluation live. This avoids repeated UI-thread
  subprocess timeouts on unsupported or headless sessions.
- The Monitor page now dispatches manual GPU refreshes asynchronously instead
  of running `nvidia-smi` on the QML/UI thread.
- Driver and System pages revamped with hover feedback and responsive card/grid layouts; the GPU driver card hides cleanly when no NVIDIA GPU is detected.
- Desktop entry uses the standard `SingleMainWindow` key and a single `Settings;HardwareSettings;Qt` menu category (no duplicate menu items).
- Documentation: new `docs/CONFIGURATION.md` (QSettings reference); build/install/packaging docs now target Fedora-based Ro-ASD only, with Debian and Arch packaging removed.
- FIFO/control settings and CLI reference aligned with the D-Bus surface (`SetFanSmoothing`, `SetClockOffsets`, `GetFanModes`, `GetGpuHealth`, ...).

### Fixed
- Fan telemetry: unreachable `nvidia-settings` fallback branches for RPM and speed queries are now actually reached.
- Power profiles verify the active `tuned` state and reject stale system profile data.
- zram telemetry accuracy and fan channel RPM/hardware reporting.
- Potential static-initialization crash in the updater; CPU thermal warning threshold handling.
- Redundant factory-success check in the `nvidia-settings` RPM query cleanup.

### Tests
- Expanded unit/integration coverage; 12/12 test targets passing (PowerController, HealthGuard, GpuMonitor multi-GPU/process, D-Bus service, GPU-name localization, CLI, metadata).

---

## [v1.3.0] - 2026-09-01

### Added
- **Multi-GPU & Process Management Subsystem:**
  - Multi-GPU enumeration, dynamic device selection, and per-card monitoring (`ro-control gpus [--json]`, `ro-control select-gpu <index>`).
  - Active GPU compute and display process tracking with VRAM consumption (`ro-control processes [--json]`).
  - Safe GPU process termination helper via PolKit (`ro-control kill-process <pid>`).
- **GPU Clock Offsetting & Tuning:**
  - Core and memory clock offset adjustment via `PowerController` (`ro-control power set-clocks <core_mhz> <mem_mhz>`).
  - D-Bus slot `SetClockOffsets(int coreMhz, int memMhz)`.
- **Fan Smoothing & Anti-Hunting Engine:**
  - Configurable ramp-up/ramp-down rate limits and directional hysteresis in `FanController` to eliminate rapid fan acoustic cycling (`ro-control fan set-smoothing <on|off> [ramp_up] [ramp_down] [hysteresis]`).
  - D-Bus slot `SetFanSmoothing(bool enabled, int rampUp, int rampDown, int hysteresis)`.
- **Extended Hardware Telemetry:**
  - Real-time Hotspot and Memory Junction temperature sensors across NVML backend, D-Bus telemetry payload, and QML dashboard.
- **Modernized Driver UI Experience:**
  - Replaced legacy button layouts with modern typography-driven `DriverActionTile` components.
  - Accurate stack descriptions for **NVIDIA Official Release** (`akmod-nvidia`) and **Community Open-Source Release** (`akmod-nvidia-open`).
  - Streamlined `ModernMiniButton` and `ModernDialogButton` controls for activity log and confirmation modals.
- **GPU Power & TDP Management Subsystem:**
  - Dynamic power limit control (`PowerController`) via Polkit and `nvidia-smi`.
  - Power preset switching (`Eco`, `Balanced`, `Performance`, `Custom`).
  - NVIDIA Driver persistence mode toggle and status tracking.
  - CLI integration: `ro-control power status [--json]`, `ro-control power set-limit <watts>`, `ro-control power set-preset <preset>`, `ro-control power set-persistence <on|off>`.
- **System Tray & Thermal Health Guard:**
  - `HealthGuard` subsystem with configurable thermal warning and critical limits.
  - Native desktop notifications (`QSystemTrayIcon::showMessage`) for critical overheating warnings.
  - Live tooltip with GPU temperature, fan RPM, and live power draw.
  - Context menu with quick Fan profile and Power preset switching.
- **Sentinel D-Bus IPC Service & Daemon Mode:**
  - Native D-Bus service registered at `io.github.ProjectRoASD.rocontrol` (`/io/github/ProjectRoASD/rocontrol`).
  - Methods for external telemetry queries (`GetTelemetry`, `GetGpuDevices`, `GetGpuProcesses`, `GetThermalStatus`, `GetGpuHealth`) and hardware control (`SelectGpu`, `SetFanMode`, `SetFanSpeed`, `SetFanSmoothing`, `SetPowerLimit`, `SetClockOffsets`, `SetPersistenceMode`).
  - Signals: `ThermalAlert`, `TelemetryUpdated`.
  - Headless daemon CLI command: `ro-control --daemon`.
- **Test Suite Expansion:**
  - Comprehensive unit test suites for `PowerController`, `HealthGuard`, `GpuMonitor` multi-GPU/process features, and `RoControlDBusService` (12/12 test targets passing 100%).

---

## [v1.2.0] - 2026-08-27

### Added
- **Dedicated Cooling & Fan Management Subsystem:**
  - Hardware-aware multi-fan detection for CPU and GPU fans via `hwmon` and vendor interfaces.
  - Interactive fan cards with real-time RPM telemetry, percentage indicators, and mode presets (Auto, Quiet, Balanced, Performance).
  - Custom temperature-to-RPM fan curve mapping and persistent configuration.
- **Architecture & CLI Enhancements:**
  - `ro-control --fan-status`, `--set-fan-speed`, and related cooling CLI commands.
  - Unified fan topology reporting across diverse hardware configurations.
- **Build & CI Automation:**
  - CMake custom targets `format` (`clang-format -i`) and `check-format` (`clang-format --dry-run --Werror`).
  - Automated dual-architecture (`x86_64` and `aarch64`) RPM packaging and release pipeline.

### Fixed
- **Headless & Virtualized Runner Compatibility:**
  - Fixed topology initialization in environments without dedicated GPU fan control (virtualized/CI runners), ensuring robust test execution.
- **UI & UX Polish:**
  - Streamlined cooling view layout, cleaned up duplicate setting icons, and aligned GPU naming conventions.
  - Improved responsive sizing and theme integration under KDE Plasma / Wayland.
- **Code Quality:**
  - Standardized C++20 formatting across all source and test files.

---

## [v1.1.0] - 2026-05-10

### Added
- Standalone architecture RPMs for `x86_64` and `aarch64` without companion noarch requirement.
- Full AppStream metadata integration with live screenshots and localized descriptions.
- Shell completions for Bash, Zsh, and Fish.

### Fixed
- Polkit helper permission rules alignment for non-root system control actions.
- Target Fedora 43+ build matrix synchronization.

---

## [v0.2.1] - 2026-03-30

### Added
- Initial power profile management and battery charge threshold control.
- Core D-Bus service integration and daemon lifecycle management.
- Qt6 / QML desktop shell UI foundation.
