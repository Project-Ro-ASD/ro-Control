# Final UI/UX & Accessibility Report

| Scope | Provenness and environment | Conclusion |
| --- | --- | --- |
| Home/sub pages, buttons, popup, dialog and notice | Previous UI-006 R1–R4 targeted visual evidence and current CTest. | PASS |
| QML, Drivers, Cooling | Release and Debug, 1/1,25/1.5/2 Qt scale, QML 59/59 and DriverPage 10/10. CoolingDialogs 7/7 in both CTest. | PASS |
| Movement, theme, error and empty status | Reduced Motion and QML theme/fixture scope, previous dark/open and adaptive images. [Visual acceptance](../roc-ui-006/VISUAL-ACCEPTANCE.md) | PASS |
| Right Top Control Service | Separate service situations and tip fixture with Control1. Real system activation is accepted in the package. [Service status](../roc-ui-006/SERVICE-STATUS.md) | PASS |
| Small, 4K and ultrawide | 1024×768 Turkish Reduced Motion, 3840×2160 German and 3440×1440 Spanish system theme candidate images. Offscreen software drawing. | PASS |
| RTL and long text | Four routes were checked in German at 1280 × 800 with forced RTL. Native RTL-language and full dialog review remain open. | PASS |
| Native-language review | Catalog coverage was 1,739/1,739 per language. The Ro-Store status detail on the German Drivers screen remained in English. This fixed backend message is outside the QML catalog count. | NOT TESTED |
| Orca, keyboard, and contrast | Local focus tests are available. Accessibility across all routes with Orca and the available themes remains open. | BLOCKED |
| Physical Wayland/GPU and renewal | R3 performance record offscreen software drawing. | BLOCKED |

Plasma and accessibility responsibilities measure the board package in the GPU accelerated Wayland session at the natural 60 Hz and at least a high refresh rate. The same route/animation profile, 4K and ultrawide, four scales and minimum windows with presentation square time, reduced squares and interaction lag. All routes with the keyboard are controlled by dialogue focus, Esc, visible focus, ad/rol/status anonsu and contrast in the theme situations. Long text is controlled from the right to left direction, system theme change and service status to the actual language. The main number is checked.


## Local sampling of the candidate

QML tests confirmed the graphics keyboard navigation, process approval Escape/chak behavior, report format keyboard selection and RTL drop-down menu room. The accessible names were observed in diagnostic filters and telemetry control fixtures. The main contrast of open theme for secondary and emphasis-over text is 16,23/6,19/6,78, dark theme 14,16/7,14/7,04. Inspection edge and card surface is 3,66 and 4,27. Fixed theme color pairs are specified in text and graphic combinations above specified text and chart combinations.BLOCKED**. [WCAG text contrast](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html) · [WCAG interface contrast](https://www.w3.org/WAI/WCAG22/Understanding/non-text-contrast.html)

The sandbox in the first candidate image run blocked the QLocalServer socket. The sandbox is cut off the old R2 probu open/koyu route directory with code 6 on the Power page. The current Power page requires process monitoring. The expectation of the probe was paired with the source contract. The logs of two run are built/roc-rc-001/visual and build/roc-rc-001/visual-escalated, the current probe is under the build/roc-rc-001/visual-updated-probe.

Six scenarios returned exit code 0 with the current probe. The capture covered 15 routes each in light and dark themes, four routes each for small windows, 4K, and RTL, and three routes in the system-themed ultrawide view, for a total of 45 PNG files. The auxiliary probe was updated only in the test output directory. Physical display and frame-rate acceptance remains **BLOCKED**.

## USA RC candidate d0ebf74

The upper Qt content header and bar placement area removed. The connection status is shown in System Health and Services, where the connection needed in Cooling. The action is connected to the same `ControlClient.probeConnection()` road. The expected connection is disabled. QML fixture was unfamiliar shell, the local keyboard activation and the rapid route passages. The current local repeat trial and Control1 have passed the rev regions.

System Health cards believed in 16 dp theme gap and the transition to the corresponding page was low-weight action. Raw target ID is in technical detail. Critical/semi/information/normal/non-asibility labels and filters are protected. Six options of the cooling profile cards are available connected to the FanController contract. Adaptive grid uses theme icons, multi-line description, focus, printed and enforceability situations. The active profile comes from backend reading.

GameMode and power provider queries in the Power card have different coverage. In their bonds, `Refresh GameMode` and `Refresh power information` were named. Long D-Bus provider id is in detail angle. The active power profile is connected to the common selected appearance and verified back-read. Local AI uses compact Refresh/Deep Probe. The last control time is individually metadata. Architectural, physical core and logical number of processors individually line, unknown values are translated.

Release on four scales and ASan/UBSan QML 59/59, DriverPage 10/10 and CoolingDialogs 7/7. 52 dp, sample screens, compact dimensions and action coverages provided by default header removal were recorded in separate documents. Available in the matched images of Local AI `DetailRow` Long labels can divide in words in narrow column. The Wayland has passed Cooling, MOK and AI dialog samples with magnification and restore. All hover/pressed situations with the courseer are open to natural RTL, physical Orca and final user approval. [Regional comparison](UI-VISUAL-BEFORE-AFTER.md) · [Eylem envanteri](BUTTON-AND-ACTION-INVENTORY.md) · [Localization](LOCALIZATION-QUALITY-REPORT.md)

## Cooling and firmware fixture evidence

The following offscreen runs exercised the local UI with simulated providers.

- [Cooling wizard keyboard focus](../roc-ui-006/r4-screens/wizard-confirm.webp) and [unreachable provider](../roc-ui-006/r4-screens/wizard-unreachable.webp).
- [Curve studio with telemetry](../roc-ui-006/r4-screens/studio-curve.webp) and [without a current sample](../roc-ui-006/r4-screens/studio-unavailable.webp).
- [Firmware details in English](../roc-ui-006/r4-screens/firmware.webp) and [the narrow Turkish view](../roc-ui-006/r4-screens/firmware-tr.webp).
