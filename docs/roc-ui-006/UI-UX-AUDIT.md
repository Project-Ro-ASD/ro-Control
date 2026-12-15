# ROC-UI-006 UI and UX inspection matrix

The inspection base `5979921`. Routes were removed from the live navigation model in `Main.qml`, the bottom views were removed from the appearance selectors and Loader bonds of pages. The source observation, interaction and physical acceptance are evaluated separately.

| Field | Source bull and priority | Home |
| --- | --- | --- |
| Overview and global shell | The P1 service name is shown as API proof. The link badge is only in the Overview header. | FAIL |
| Diagnostics | P1 Control1 is limited to existing/frontally connected separation. Authorization and hardware measurement in separate proof lines. | FAIL |
| Hardware, Power, Ecosystem | P2 shares the same SystemPage installer. The lower route change resets the scroll. The Ecosystem Control1 status translates into separate text. | FAIL |
| System Monitor | Process, storage and network view are protected. Process and service actions also require authorization. | NOT TESTED |
| Live Telemetry | CPU, GPU, RAM, storage, network and power views. Visibility doors and current sample model available. GPU details depend on hardware proof. | NOT TESTED |
| Drivers and Firmwares | Bottom view on the same page. Read-only discovery and approved installation paths are different. | NOT TESTED |
| Cooling | P1 service status is repeated in three separate warnings. The connection status with thermal override requires separate priority. | FAIL |
| OEM | The visibility depends on the proof of the OEM provider. The route is closed in this environment. | BLOCKED |
| Local AI | Overview, models, permissions and diagnostic preview. Sentinel inventory and connection source separately. | NOT TESTED |
| Services and Logs | The systemd inventory and journal data are connected to host access. The route pass carries the service ID. | BLOCKED |
| Settings | System theme choice, Plasma animation multiplier and Reduced Motion available. | NOT TESTED |
| Common components | P2 ActionButton is ready for NavigationItem and ViewSelector. It is missing from the interaction status and movement partnership. | FAIL |
| Animation and rendering | Motion offers a single-speed time. Continuous re-definition and physical square time should also be measured. | NOT TESTED |
| Packing & D-Bus | The P1 RPM system is set up the ownership policy. The Control1 D-Bus activation file is missing. The Qt client is initially asked to register alone. | FAIL |
| Accessibility and localization | Common focus rings and convertible sources available. Display reader and Turkish/German visual coverage require separate verification. | NOT TESTED |

The application order Control1 activation and verification, common status display, movement and interaction, then the fixture and visual re-metering. The previous ROC-SEC, ROC-PWR, ROC-INT and ROC-AI production acceptance remain clear.


## Next verification of the remaining areas

| Field | Evil | Home |
| --- | --- | --- |
| 4K Overview | 3840 × 2160 cards in logical pixels are over wide and vertical space is marked. | FAIL |
| Services start semantics | The previous connection without the system bus shows the "connection was lost" text. | FAIL |
| Real tips connected to the provider | OEM appearance, physical sensors, live service/journal, GPU drawing and screen reader closed in this environment. | BLOCKED |
| Extensive action control | Common navigation/Retry and selected fixtures are confirmed separately. All dialog, notification and action status of each page are open. | NOT TESTED |

## ROC-UI-006-R2

See [RC interface and accessibility report](../roc-rc-001/UI-UX-ACCESSIBILITY-REPORT.md) for 4K, Services and outdoor acceptance.

## ROC-UI-006-R3

This matrix follows the first result report, R2 results and open areas in eight ROC-UI-006 inserts. Visual acceptance and resource/fixture acceptance are in separate columns.

| Route/surface | Component and change | Function proof | Visual acceptance |
| --- | --- | --- | --- |
| Shell and Overview | `Main.qml`, `OverviewPage.qml`, SidebarMenu, MetricCard, and TelemetryChart. Narrow navigation, maximum workspace width, the 4K card threshold, and the chart axis. | **PASS** for the current adaptive layout, route switching, and RTL axis tests. | [Visual matrix](VISUAL-ACCEPTANCE.md#roc-ui-006-r3) |
| System Health | `DiagnosticsPage.qml`, ViewSelector, filter ComboBox/CheckBox, list and report. | **PASS** (filter and preview fixture). All violence, authority and blank status mergers **NOT TESTED**. | NOT TESTED |
| Hardware | `SystemPage.qml`, audio Output ComboBox and two Sliders, update and firmware dialogs, diagnostic ViewSelector/TextField/ComboBox. Counter and slider Apply gate on expected desktop operations. | **PASS** (rapor format/hedefi, keyboard and Escape). Slider border, device rejection and firmware approval combined fixture **NOT TESTED**. | **PASS** (Internal TR and DE report export); all mutation situations **NOT TESTED** |
| Power | `SystemPage.qml`, verified profile actions, battery cards, shared DeviceManagement. | **PASS** (temporary, zero value and profile rollback indicator). All form limits **NOT TESTED**. | NOT TESTED |
| Ecosystem | `SystemPage.qml`, repo and component lines, Ro Store handoff, Sentinel and Control1. | **PASS** (consistent separation and repo status count). Live handoff **BLOCKED**. | NOT TESTED |
| System Monitor | `SystemMonitorPage.qml`, Processes/Storage/Network, process list, search and filter TextField, process dialog, device and Wi-Fi forms. | **PASS** (PID/nice fixture and Escape focus return). Device form and table accessibility end to end**NOT TESTED**. | NOT TESTED |
| Live Telemetry | `MonitorPage.qml`, CPU/GPU/Memory/Storage/Network, graphic, hardware selectors and GPU process dialog. | **PASS** (example validity, RTL time axis, hot sample history and separate target ID). GPU process error dialog fixture visual **PASS**. | NOT TESTED |
| Drivers / Firmware | `DriverPage.qml`, six dialogs, drive actions, Secure Boot CheckBox, transaction progress. | **PASS** (mock drive, six dialog Escape, opening, focus, geometric upper limit, page hiding). All approval and ProgressBar situations **NOT TESTED**. | NOT TESTED |
| Cooling | `FanPage.qml`, fan card keyboard action, preset, fan sync/smoothing Switch and two special Popup. | **PASS** (cut control target fixture). Keyboard/RTL coverage that spreads to each fan card and popup step **NOT TESTED**. | NOT TESTED |
| OEM | `VendorDevicePage.qml`, VendorAction, ViewSelector, approval and provider alert. | **PASS** (Read-only, unaccessible and unsupported capability, approval, verification error). Physical OEM **BLOCKED**. | [Fixture kareleri](VISUAL-ACCEPTANCE.md#roc-ui-006-r3) |
| Local AI | `AiRuntimePage.qml`, models, runtime, permissions, approval and technical details. | **PASS** (current Sentinel and runtime fixture). Accessibility and natural language coverage **NOT TESTED**. | NOT TESTED |
| Services | `ServicesPage.qml`, Date ViewSelector, Filter TextField, list, action approval, Retry. | **PASS** (fixture first link, disconnection and reconnection, blank list, error and keyboard selection). | [Fixture kareleri](VISUAL-ACCEPTANCE.md#roc-ui-006-r3) |
| Logs | `LogsPage.qml`, boot/time/priority actions, list, CheckBox and report. | **PASS** (available journal, search, page and error contracts). All chip and dialog status **NOT TESTED**. | NOT TESTED |
| Settings | `SettingsPage.qml`, theme/dil ComboBox, SpinBox, preferences Switch and reset. | **PASS** (tercih tests, common ComboBox RTL keyboard/Escape and Motion factor). All invalid/disabled limits **NOT TESTED**. | NOT TESTED |

The form selection and display follow independent backend evidence. Cross-coverage across routes and providers for loading, empty, unsupported, unavailable, unknown, stale, permission denied, connecting, and reconnecting remains **NOT TESTED**. [Provider matrix](SERVICE-STATUS.md#roc-ui-006-r3)
