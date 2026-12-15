# ROC-UI-006-R3 Button and Popup control

Inventory `2765d7e` has been extracted from page files connected to the route. Inline `component …: Button` and `delegate: Button` definitions included. Shared component files and working time samples are out of count.

| Route and File | Home | Function, connection and decision |
| --- | ---: | --- |
| Hardware / Power / Ecosystem, `SystemPage.qml` | 20 | The volume level depends on the mute, brightness and renewing DeviceManagement. Apply and monitors the busy status of the mute. Cache, repo renewing and transaction preview depends on SystemInfo. Desktop uses the existing routes of Updates and Power shortcuts. Waiting text in hardware and Ecosystem renewals and disabled are maintained. The Ro Store action appears only with a handoff proof. The diagnostic card and firmware card remain private due to multi-line settlements. Both have the name and focus style. Copy gives feedback with real result. The firmware approval goes on the current path. **NOT TESTED** (all actions and results). |
| System Monitor, `SystemMonitorPage.qml` | 15 | Yenile, Wi-Fi scan, SMART, out, connect and mount actions are connected to existing DeviceManagement calls and snapshot busy status. Storage and network management open existing dialogs. The process service uses Retry and two deep connection selected service evidence. SIGTERM protects the rules of PID and ownership available to clean up some ±1 and selection. Process approval and Escape fixture **PASS**. All device mutations and error paths **NOT TESTED**. |
| Logs, `LogsPage.qml` | 10 | Copy and Save is enabled with the content of the report. Support Report and Services are protected backlink. Boot, range, priority options indicate LogManager value as selected. Cursor uses existing query ways to get new, Retry and older records. Pageing wait text and disable are protected. All visual and working time variants **NOT TESTED**. |
| Cooling, `FanPage.qml` | 6 | Wizard uses curve studio and preset joint action. Curve and preset use the right fan policy door available. Three dead actions and related code of fixed ranking are removed. Fan card allows access to existing setting popup. Physical feedback **BLOCKED**, all fixture results **NOT TESTED**. |
| Live Telemetry, `MonitorPage.qml` | 4 | GPU process list show/hide, End Task, Cancel and End process use common action. The GPU ID and process start time are verified. The cancellation gets the first focus. Backend error text remains in dialog. GPU ID declined, cancellation, focus and error text fixture **PASS**. All visual combinations **NOT TESTED**. |
| Drivers / Firmware, `DriverPage.qml` | 3 | The local style definitions of mini and dialog actions use the Common ActionButton. The MOK closure is called accessible to the icon. The driver's operation status comes from the license, Secure Boot and transaction conditions available backends. Six dialog Escape and page hiding fixture **PASS**. All the real transactions and variants **NOT TESTED**. |
| **Toplam** | **58** | 53 defines use common component, 3 unaccessible definition removed, 2 rich content card remains as local Qt Button. Source inventory **PASS**. |

`ActionButton` provides common hover, pressed, visible keyboard focus, enabled/disabled, selected and accessible name. The load text and re-input door are derived on the page from the existing provider. `NavigationItem` is connected to the selection of routes and appearance, `RefreshToolButton` icon, tooltip and waiting indicator, `VendorAction` OEM control state. The system file selector and Qt ComboBox pop-up behaviour uses its native Qt contract.

## Private popups

| Source | Start function | R3 application and acceptance |
| --- | --- | --- |
| `SystemPage.formatPopup` | Markdown / Plain Text / JSON | ThemedComboBox. Saves the choice and regenerates the report with the same choice. Keyboard and Escape fixture **PASS**. |
| `SystemPage.actionPopup` | Preview / Copy on Open | ThemedComboBox. Saves the target preference. The result of copying is a separate backend return. Keyboard fixture **PASS**. |
| `SystemMonitorPage.killConfirmDialog` | SIGTERM and quantity approval | ThemedDialog. Cancel in the opening, the previous focal or process list in the closing. Identity and Escape fixture **PASS**. |
| `MonitorPage.terminateProcessPopup` | GPU process approval and error | ThemedDialog. The first focus Cancel, closed End process without corrected ID. Fake GPU ID declined and visible error fixture **PASS**. Physical GPU **BLOCKED**. |
| `DriverPage.restartPopup` | Restart and MOK routing | ThemedDialog and available content. Escape, focus, hiding page and 640×460 limit fixture **PASS**. |
| `DriverPage.currentDriverPopup` | Effective driver detail | Same dialog life cycle fixture **PASS**. |
| `DriverPage.sourceSwitchBlockedPopup` | Source pass barrier | Same dialog life cycle fixture **PASS**. |
| `DriverPage.licensePopup` | Beechable license and clear acceptance | The same dialog life cycle fixture **PASS**. License content and approval separate function. |
| `DriverPage.driverActionModalPopup` | Setup/Uninstall/update and Secure Boot | The same dialog life cycle fixture **PASS**. Processing specific approval and acceptance conditions are maintained. |
| `DriverPage.mokGuidePopup` | MOK directive | The same dialog life cycle fixture **PASS**. Very stepd text and capping action is maintained. |

Cooling wizard and Curve Studio are two common private Popup except R2’s 10 definition. There are step stream, graphic editing and their life cycle. Each language in all popups, the longest content, theme, DPI, external click and movement combination **NOT TESTED**. [Visual acceptance](VISUAL-ACCEPTANCE.md#roc-ui-006-r3)
