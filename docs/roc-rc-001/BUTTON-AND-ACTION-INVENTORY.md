# Button & Action Layout Inventory

Source `d0ebf74`. The following inventory page file and its function that the action is connected. A control inside the repeat produces an example per data. The short text that appears in the consensus actions is accessible instead of the name and tooltip from the common component.

| Route and File | Actions and backend bond | RC layout |
| --- | --- | --- |
| Kabuk · Main.qml / SidebarMenu.qml | Switch to page, sidebar width and choice. | Control1 status, retry and System Health shortcut came from the shell. Brand and navigation in place. |
| Overview · OverviewPage.qml | Diagnostic, service, power, drive, system knowledge and ecosystem navigation. Source and time interval in the chart. | Functions are contextual, no way to write the system. |
| System Health · DiagnosticsPage.qml | DiagnosticsCenter renew and reportPreview. visibility Event/okundu status, technical detail and transition to the corresponding route. The current authority for Audit. | More intensive cards, line detail and low-weight related route. Retry is only in the service condition. |
| Hardware · SystemPage.qml | Inventory renewing, technical angle, report or Firmware/Drivers navigation. | Inventory and service actions depend on data coverage. |
| System Monitor · SystemMonitorPage.qml | Process renewing and filter, verified process operations, storage/connection, network, GameMode. | Transactions requiring approval use the existing dialog. It was tested limited to dangerous action fixture. |
| Live Telemetry · MonitorPage.qml | CPU/memory/GPU/storage/network bottom view, chart range, shared buffer and related provider renew. | Available graphic controls and information anglers are protected. |
| Drivers · DriverPage.qml | Inventory and package status, fwupd queries, Ro-Store handoff, event console. | Package opening and manual Ro-Store fallback actions depend on the current conditions. Old English status translation was corrected. |
| Cooling · FanPage.qml | Telemetry renew, setup wizard, FanController profiles, trimmer and Curve Studio. | Adaptive card selection, local service retry, depending on and selected from the verified profile. |
| Power · SystemPage.qml | `refreshPower` and SystemInfo refresh, `GameModeStatus::refresh`, verified profile setting and app hold. | Two Refreshs were called separately. GameMode measurement in its line. D-Bus name is within the translation. |
| Local AI · AiRuntimePage.qml | `refreshAsync(true, false)` quick renew and `refreshAsync(true, true)` deep query. Sentinel opening, package proposal and diagnostic preview. | Compact toolbar, last control time metadata, deep query tooltip. |
| Services · ServicesPage.qml | Systemd system/copper scope, filter, inventory renewing, service detail, switching to logs. | Control1 retry service connection is connected to systemd retry inventory panel. |
| Logs · LogsPage.qml | LogManager coverage, tracking, filter, renewing, copying and export. | Scope-dependent actions on-site. Service navigation in the empty case is shown. |
| RO-ASD Ecosystem · SystemPage.qml | EcosystemCenter require, component details, Sentinel and Store handoff. | Detail Angle Technical Information on the card related to the opening of the external application. |
| Settings · SettingsPage.qml | Language, theme, appearance reset, Reduced Motion and sampling preferences. | The role of selective/toggle is maintained. |
| OEM · VendorDevicePage.qml | OEM provider, verified device capability and related technical detail. | The conditional real provider does not appear in this VM. Separate ASUS fixture was audited with real Qt rendering in two tabs. |

`ActionButton` The compact control uses 36 logical scale base height and content-based width. The wider size available for normal actions is maintained. The inner edge gap theme in the diagnostic card is maintained. `spaceMd` value, header range `spaceSm` it is worth. The icons of the cooling profile cards theme `iconSize` scaled with. Focus ring uses common tokens in hover and print situations. Corrected profile selection is also with selected status of Qt accessibility. [Visual evidence](UI-VISUAL-BEFORE-AFTER.md)
