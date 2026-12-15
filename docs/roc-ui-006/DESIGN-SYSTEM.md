# ro-Control design system

The design is based on existing Ro-Theme tokens and Qt Quick Controls styles. `Theme.qml` converts light, dark and system palette into common color roles. `ControlMetrics.qml` manages specific typography, control size, graphic line and shell thresholds to implement specific typeography, control size, graphic line and shell. `RoTokens.qml` is produced from external Ro-Theme input.

| Rol | Uygulama | Home |
| --- | --- | --- |
| Surface Finish | Window, navigation, card and raised surface separation. The global service strip matches the navigation surface. | NOT TESTED |
| Semantik renk | The connection status is expressed in combination with text and neutral/definition color. Thermal critical situations use existing security indicators. | NOT TESTED |
| Tipografi | System font, page header 28, section 17, full size action 15, body 13, description 12, metric 30. Values are connected to the application scale. | NOT TESTED |
| Home | The existing local navigation assets and functional control names are protected. | NOT TESTED |
| Location | narrow navigation rail under 1120-scale pixels. The overview internal area is connected to two columns of main cards under the 960-scale pixel, the main sections pass to a column. | PASS |
| Grafik | Common Sparkline line 1.5 logical pixels. Unpassed examples leave space in line. | NOT TESTED |
| Tema | Physical Plasma theme acceptance with pallet changing and contrast fixture is individually monitored. | NOT TESTED |
| Elevation | Surface and edge line. The new blur, shader or layer effect is not added. | PASS |

[Biiling reference](COMPONENT-REFERENCE.md) · [Hareket](MOTION-DESIGN.md) · [Visual acceptance](VISUAL-ACCEPTANCE.md)

## ROC-UI-006-R2

R2 applies common workspace and Overview content width limits through ControlMetrics. Services and OEM actions use common ActionButton. ThemedDialog depends on existing theme roles.

## ROC-UI-006-R3

Text actions share the current semantic tone, hover, pressed and focus behavior of the ActionButton. The inner gap is growing with UI scale in compact and default variants. Selected log filters show backend filter with the same pallet. Dynamic standby and authorization depend on the relevant trading condition. Rich Hardware cards protect the content layout and marked the keyboard room. ThemedComboBox arrow and text gap Qt `mirrored` carry with the status. Pallet and Focus fixture **PASS**, all combinations of control states **NOT TESTED**.
