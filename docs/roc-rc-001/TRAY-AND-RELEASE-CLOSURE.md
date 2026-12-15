# System Tray and v1.4.0-rc.1 Release Closure

## Source and desktop contract

| Home | Status | Evil |
| --- | --- | --- |
| Starting Git inventory | PASS | `feat/roc-rc-001-release-readiness` · HEAD `b514fd9` · upstream `46d826f` · two local commits, 24 modified and two unfollowed files, no staged change. Remote `main` `f17bc6c`, initially 4 remote/6 RC commit difference. |
| Remote versions and branch protection | PASS | Last released version `v1.3.5`. Remote labels `v1.0.0`, `v1.1.0`, `v1.2.0`, `v1.3.0`, `v1.3.1`, `v1.3.2`, `v1.3.4`, `v1.3.5`. `main` PR and current branch require two mandatory CI control. |
| Tray mimarisi | PASS | [main.cpp](../../src/main.cpp) Qt Widgets `QSystemTrayIcon` is using `QMenu` and `QAction`. Fedora 45 AArch64, KDE Plasma 6.8.4/Wayland and Qt 6.12.1 in the session `StatusNotifierWatcher`, `StatusNotifierItem` and `com.canonical.dbusmenu` were observed. |
| Menu and icon resources | PASS | Temadan `ro-control-symbolic` and monochrome symbolic action icons (`window-restore`, `speedometer-symbolic`, `view-process-all`, `office-chart-line`, `weather-clear-wind-symbolic`, `system-shutdown`, `configure`, `application-exit`) Selected. Board colorful ro-Control There is a return to embedded logo with the icon. Open ro-ControlSystem Health, System Monitor, Live Telemetry, Cooling, Power, Settings and Quit. Menu groups are using separator. The typeography and width are desktop specific. |
| Menu scope | PASS | Cooling and Power pages have replaced old fan mode and power front-end menus. The ID is located in tooltip and tray header. Local AI can be accessed from main navigation of other maintenance and management pages. |
| Single sample and bring forward | PASS | [GuiInstance](../../src/backend/system/guiinstance.cpp) user is using `QLockFile` and `QLocalServer` in the working directory. The second GUI call is spinning without creating tray icon, Open, route menu, notification action and second example goes to activation of the same window. It cleans the minimized flag, protects the enlarged status. |
| Closing and background agreement | PASS | Minimizes GUI. The general Qt ABI `QEvent::Close` event filter (`WindowCloseQuitFilter`) and Quit action cleans GUI (`Qt_*_PRIVATE_API` symbol does not produce). The GUI closing way does not send the system daemon to stop the command. |
| GUI startup tercihleri | PASS | Start at the source, Start minimized, Close to Tray or tray visibility adjustment. Available `QSettings` preferences, systemd `--session-bridge` and system `--daemon --system` entries are protected. |
| Telemetry and service status | PASS | The tray listens the managed `ControlClient.connectionStateChanged` signal. The verified connection is shown with separate texts of loss, reconnection, unreachable and unknown situation. The old GPU temperature, fan RPM and power numbers are removed. The tray does not start additional polling and IPC call. Daemon sampling frequency is the same. |
| Termal bildirim source yolu | PASS | `ThermalAlertDetailed` and HealthGuard goes to KNotification via [DesktopNotifier](../../src/notifications/desktopnotifier.cpp). Open event is updated per source and violence. Critical event is permanent. Tray registration status is not the condition of these connections. |
| Critical bildirim teslimi | PASS | On the private system and session bus, the two `ThermalAlertDetailed` events were sent in the row without the tray provider. The fake desktop notification receiver received the single `Notify` for the same source. Urgency 2 and time 0 with permanentness was verified. |
| Visual/visual desktop acceptance of the notification | NOT TESTED | Sound and warning visuals were not opened in the real panel. |
| Session termination | NOT TESTED | There were Plasma sessions. |
| Localization resources | PASS | EN/TR/DE/ES tray menu, tooltip, temperature and mapping text with informativerc event labels. |
| Panel keyboard focus | PASS | Plasma menu opened, Down key focused on Open ro-Control line. It was closed with Escape. |
| Display okuyucu | NOT TESTED | Menu names read via D-Bus. Orca and full keyboard flow were not verified. |
| Road map comparison | BLOCKED | [Rev03 acceptance record](ROADMAP-ACCEPTANCE.md) . |

## Last desktop and proof of regression

| Home | Status | Evil |
| --- | --- | --- |
| Plasma life cycle | PASS | The first opening, single SNI record, opening from the icon, selecting the System Monitor, minimizing, restored, preservation of enlarged state, second start, Quit and tray provider closure. |
| Control1 owner changes | PASS | A private bus verified the ownerless start (`Control1 connection lost`), service arrival (`Control1 connected`), departure (`Control1 connection lost`), return (`Control1 connected`), and absent bus (`Control1 unavailable` in English or `Control1 nicht verfügbar` in German) via `ControlClient::connectionStateChanged`. Plasma panel tooltip evidence was also captured. |
| Release CTest | PASS | 33/33. |
| Debug ASan/UBSan and leak detection | PASS | The last series run 33/33. With the starting range of thermal fixture on the previous run 391 ms **FAIL**. The first AppStream and enlarged window tests also received FAIL before correction. Running records are protected. |
| Four screen scale, Theme, CoolingDialogs and DriverPage | PASS | 1, 1.25, 1.5 and 2. Each scale in Release and Debug 59 Theme and 10 DriverPage test. CoolingDialogs worked in Theme. |
| Navigation1, Sentinel IPC 1.1 and GameMode | PASS | Local CTest fixtures. Navigation1 package and search, repository indian, lag, have patrol, old response and manual search paths covered. |
| Python paketleme | PASS | 16/16. |
| Thermal short load matrix | PASS | Idle on `3b400c9`, CPU, memory, combined and GUI scenarios Release and Debug 10 running (the largest sample range 291 ms <=375 ms); 12 running including cgroup in the previous `765b9f1` candidate (the largest range is 274 ms <=375 ms). |
| Long term thermal timing | FAIL | Historical 30 minutes 1.088 ms breach. Short fixture does not close this door. |
| Physical independent protection | BLOCKED | Physical hardware and independent sensor acceptance remains open. |
| Preview package limit | PASS | Fedora 45 AArch64 preview payload and CLI negatives. The package contains four file entries. GUI and snapshot external mutation, helper, service and Polkit input did not exist. |
| Language and desktop metadata | PASS | EN, TR, DE and ES catalogs, AppStream verification and RPM ranking. |

Three-second Plasma observation, software drawing and special D-Bus fixture.
`GetLayout` in one sample 19,15 ms. visible window from SNI Activation call
about 152 ms to observe. The test probe in the first measurement also worked and times
does not represent end-to-end interaction budget of the panel. Periodic telemetry
calls were not counted on the basis of the working time (**NOT TESTED**).

| Window | CPU | RSS, KiB | Thread | Presented frames |
| --- | ---: | ---: | ---: | ---: |
| Open | %2,00 | 147.060 | 15 | 22 |
| Gizli | %0,33 | 145.472 | 15 | 0 |
| Minimize | %0,67 | 150.120 | 16 | 1 |

Native Plasma panel evidence (`765b9f1` session capture) [head menu](tray-evidence/plasma-menu-dark.png),
[screen focus](tray-evidence/plasma-keyboard-focus.png),
[Unique tooltip](tray-evidence/plasma-tooltip.png) and
[link loss](tray-evidence/plasma-tooltip-loss.png) .
The latest `3b400c9` source KDE Breeze + `KIconLoader` and monochrom `speedometer-symbolic` icon with renewed QWidget menu comparisons [pretent root menu](tray-evidence/menu-before-light.png),
[last](tray-evidence/menu-after-light.png),
[after, dark theme](tray-evidence/menu-after-dark.png) and
[Almanca](tray-evidence/menu-german-light.png).
Application surface [first opening](tray-evidence/window-opened.png) and
[email protected](tray-evidence/window-restored.png) .
Outdoor Plasma theme and separate screenshot **NOT TESTED**.
Latest user acceptance on the live panel **BLOCKED**.

## Package and distribution ID

- Application, CLI and AppStream `1.4.0-rc.1`. CMake numerical project version
  `1.4.0`, son ek `-rc.1`.
- Full and preview RPMs use `1.4.0-0.1.rc1%{?dist}`. RPM comparison
  `1.3.5-1 < 1.4.0-0.1.rc1 < 1.4.0-1`.
- Available [Release workflow](../../.github/workflows/release.yml) `v*` push
  works in events. RC enters RPM compilation works. On open repository
  full product RPM loading, it connected release, smoke Ro-Repo manifesti and
  broadcast jobs are divided into stable version. Forced Fedora CI 44 RPM
  The assembly and installation control works for RC at the same time.
- Ro-Infrastructure `f14bb2e` automatic giant discovery on source control GitHub
  excludes prerelease entries. Beta and stable promotions also to team approval
  depends on the direct operator resolution and wants the marked and verified manifestation.
- [README](../../README.md), [CHANGELOG](../../CHANGELOG.md) and
  [GitHub Release Notes draft](RELEASE-NOTES-v1.4.0-rc.1.md) local acceptance
  saves coverage and known obstacles.

## Open production doors

| Home | Status |
| --- | --- |
| Independent physical thermal protection | BLOCKED |
| Previous 30 minutes daemon run · 1.088 ms against 375 ms limit | FAIL |
| Real OEM/GPU, Ro-Store Navigation1 and Sentinel IPC 1.1 board services | BLOCKED |
| Signed board production image, full product–preview pass | BLOCKED |
| Last user visual acceptance | BLOCKED |
| RC and stable distribution | BLOCKED |

[Historical thermal evidence](LONG-RUNNING-STABILITY-REPORT.md) ·
[Payment Accept](READ-ONLY-PREVIEW-CHECKLIST.md) ·
[Overall acceptance matrix](RELEASE-ACCEPTANCE-MATRIX.md)

## Source record and Git target

Latest local Release/Debug executables and Fedora 45 AArch64 full + preview RPM archives
`3b400c98435a0f6ddf31f6d78f4f7b31e09ad795` source commit and
`9c75b5ca7490eeeba418ef30de151eb25cfd11f8` is produced and verified through the source tree.
There is no prohibited `Qt_*_PRIVATE_API` dependence on both dual RPM (`rpm -qpR`) and
The `/usr/bin/ro-control --version` output from the package was proved to be `1.4.0-rc.1`.
Only document/visual closing commit on the top does not change assembly or RPM shareload inputs.

| Artefakt (`3b400c9`) | SHA-256 |
| --- | --- |
| Release executable ( `build/ro-control` ) | `3151fd443d51495186287a3aab164dd1ff7c7ceeb3de6f3248a1b3cd1528477d` |
| Debug ASan/UBSan executable ( `build/roc-r3-asan/ro-control` ) | `438019fe60795bab5c91a1f668d90d2033bdb838a135cd0b6df284b56349771f` |
| `ro-control-1.4.0.tar.gz` source archive | `14c28372a77677609549bcb034b9d5a31f5eec4c0a5078eed7b505d8b0b6f5f4` |
| `ro-control-preview-1.4.0.tar.gz` source archive | `5d0fa2a0fd62c804e168463ecd3dbef8d716b70e5b245b6e57ef715e604ec93b` |
| `ro-control-1.4.0-0.1.rc1.fc45.aarch64.rpm` | `223213847ebc67775745ab3915336bc8b41a10bc74978e45493c60af48e60723` |
| `ro-control-1.4.0-0.1.rc1.fc45.src.rpm` | `62f5b9f5113052a3c4e32c14fed0a6816dbe69a4e8639ab459b800ff4117bb7c` |
| `/usr/bin/ro-control` in full RPM | `5e38710dbc619c56928b02bffc33376e6f4460d41e519e31e35ad8d7b5eb5b09` |
| `ro-control-preview-1.4.0-0.1.rc1.fc45.aarch64.rpm` | `04161a17a64f2ea1e3a0d4f6ccecda882e9e53775ae0e47e339ed2539a7bf4d5` |
| `ro-control-preview-1.4.0-0.1.rc1.fc45.src.rpm` | `3456aaedbe6b4b64464133e67efe8514e4c938521645c62fc46ceed1d78bd69c` |
| `/usr/bin/ro-control-preview` in preview RPM | `29ba0f9b90001162ec9278a0eccacccac4431b8b1f4c3488c8366ff444bdbe20` |

Local raw records `build/roc-rc-001/tray-final/closure-3b400c9/` and historical running
`build/roc-rc-001/tray-final/` is protected under. This report and
Selected screenshots are included in the Go. Local secret and artifact scan
**PASS**. `origin/main` `f17bc6c` was combined in RC branch. The set of rules
`Build & Test` and `RPM Build Check (Fedora 44)` require control.

Recommended label `v1.4.0-rc.1`. Ultimate target, admission doors and mandatory
The verified PR on `main`, protected after the controls are completed
will be the result. User evaluation and doors are completed until completed
Tag and release **BLOCKED**.
