# Visual acceptance

[Current RC visual comparisons](../roc-rc-001/UI-VISUAL-BEFORE-AFTER.md) · [RC interface and availability acceptance](../roc-rc-001/UI-UX-ACCESSIBILITY-REPORT.md)

## ROC-UI-006-R3

Fedora aarch64 virtual machine, Qt Quick offscreen and software backend. The main gallery is 1280×800 open and dark, small 1024×768 TR, DE 1600×900, synthetic RTL, 3840×2160 and 2560×1080. 1, 1.25, 1.5 and 2 scales are caught. The main route squares are from the first R3 compilation, drop-down menu pallet and RTL squares from the last nomination. The capture of a screen has not counted on the component alone.

| Viewed | Karar | Evil |
| --- | --- | --- |
| Overview content width, narrow shell, 4K, ultrawide and four scales | PASS | [Access squares](r3-screens/adaptive.webp) |
| Open/determ placement in basic route and lower views | PASS (based screens that are fixed). Hidden, waiting and dynamic actions **NOT TESTED**. | [Open](r3-screens/routes-light.webp) · [Koyu](r3-screens/routes-dark.webp) |
| Hardware report Cards and Code/Export, TR/DE, 200% and drop-down menu | PASS (reduced variants). Dark theme selected line and closed/open text alignment at synthetic RTL was reviewed in the last candidate. | [Rapor kontrolleri](r3-screens/report-controls.webp) |
| Driver modal settlements | PASS (restart, current driver, source switch, license and MOK dark examples). In-filled driver action, all language and theme variants **NOT TESTED**. | [Driver dialogs](r3-screens/driver-dialogs.webp) |
| Firmware detail sub-view | PASS (simulated fwupd device, LVFS candidate and battery obstacle). The provider’s technical status codes are converted to localized user text **FAIL**. | [Firmware fixture](r3-screens/firmware-fixture.webp) |
| GPU process cancel/room and error, CPU priority approval | PASS (open theme fixture). All size/storning combinations **NOT TESTED**. | [Continuous dialogs](r3-screens/process-dialogs.webp) |
| Services first connection, disconnection, reconnection, access rejection, space and keyboard; OEM read-only, control absence, vehicle lack, faulty provider and approval | PASS (required fixture situations) | [Services and OEM](r3-screens/services-oem.webp) |
| Logs selected filter, keyboard focus, disabled, loading while waiting for pageing, empty, refused authorization and error | PASS (excellent fixture situations). Native Save dialog and all chip interactions **NOT TESTED**. | [Log cases](r3-screens/logs-states.webp) |
| OEM dialog opening, closing and sidebar | PASS (eyeed status passes). Sample square arrays are different from real-time video and physical square speed measurement. | [Open](r3-screens/dialog-open.webm) · [Coffee](r3-screens/dialog-close.webm) · [Sidebar](r3-screens/sidebar.webm) |
| Cooling hardware wizard and Curve Studio, all notification variants, hover/pressed matrix, each lower route × language × scale × theme | NOT TESTED | [Biiling control](BUTTON-POPUP-AUDIT.md) |
| Orca, real GPU / 60 FPS and physical DPI | BLOCKED | [Performans](PERFORMANCE.md#roc-ui-006-r3) |

Raw frames `build/roc-ui-006-r3/screens/`, fixture frames `service-fixtures/`, `oem/`, `process-fixtures/` and `log-fixtures/` indexes.
