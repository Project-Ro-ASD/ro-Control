# ro-Control Design System

The app shell monitors form controls and content hierarchy KDE desktop behavior. Live graphics, source metrics and hardware details use the same theme roles. KDE window frame is protected system font and keyboard habits.

## Theme and components

`Theme.qml` is one color input point. Fixed Ro-Theme pallet provides brand, status, interaction and movement roles. `ControlMetrics.qml` The application-specific surface adds selection, telemetry and gauge roles. In the system mode, Qt window, text, surface and highlight palette are used. The product pallet is applied for light and Dark. RO Navy `#213966` and RO Ink `#2B2D2F` protected in the upper source. [Tema](../src/qml/style/Theme.qml) · [Ro-Theme entegrasyonu](RO-THEME.md)

| Rol | Dark | Light |
| --- | --- | --- |
| Window | `#111418` | `#F4F6F9` |
| Edge bar | `#171B21` | `#E9EDF3` |
| Surface Finish | `#1E242C` | `#FFFFFF` |
| Edge | `#303844` | `#DCE1E8` |
| Vurgu | `#80A6EA` | `#3059A5` |
| Home | `#283A54` | `#D8E3F7` |
| Birincil metin | `#F1F4F8` | `#18212D` |
| Secondary text | `#A7B0BE` | `#566273` |
| CPU / GPU / memory | `#6199E8` / `#48B99A` / `#A28AE5` | `#3468AB` / `#16785F` / `#7156AE` |
| Storage/network | `#D9A454` / `#50B5D0` | `#906011` / `#15758C` |

Title, section, body, description and metric start sizes are 28, 17, 13, 12 and 30 logical pixels respectively. The gap scale consists of 4, 8, 12, 16, 24 and 32 steps. The page edge starts from 24, in-card 16, card radius 12, compact control radius 8 and control height 36 logical pixels. The Qt HiDPI conversion and the font coefficient of the application is applied. The focus ring is defined in common components of cases and symbol accessible names given by text. The animation time monitors the plasma preference and can be reset with Reduce motion option. The local symbol is licensed for the G-PL-3.0-P-P-PV and the project is licensed.

## Navigation and measurement

The sidebar uses two widths starting from 224 or 64 logical pixels. The user choice is stored in QSettings and narrow settlement temporarily selects compact appearance. The pages are opened with ID. If the required OEM provider disappears, the Overview opens. The hardware uses separate parts of the same System component. The Live Telemetry and System Tracker are separate targets for measurement and process management.

Overview and Live Telemetry share the signal of the provider, which exists via `TelemetryBuffer`. The storage window is 5 minutes and the upper limit per metric 1.202 sample. Timestamps form horizontal axis. Overview core GPU example, Live Telemetry reads the selected GPU example to monitor if it is. When the sampled GPU changes, the GPU history starts for the new device. Invalid examples and the ranges that the sampling stops cut the line. Zero is a valid example. Separate labels are used for missing, old and unsupported data. Visible page ID will determine which means the client ID.

## ROC-UI-002 closing measurements

Release measurements were taken three times in the isolated offscreen session, with the Qt Quick software drawing, 1280×800 logical pixels and 100% scale. From the first square Qt starting hook, CPU usage was measured in 3–10 seconds and RSS 10 seconds.

| Measurements | ROC-QA-001 media | ROC-UI-002 media |
| --- | ---: | ---: |
| First square | 882 ms | 785 ms |
| Empty CPU | %0,86 | %1,86 |
| RSS | 143,6 MiB | 150,9 MiB |

The ROC-UI-003 measurements showed increases in idle CPU usage and RSS.
