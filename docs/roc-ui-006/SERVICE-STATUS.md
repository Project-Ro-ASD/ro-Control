# Service Status Matrix

ControlClient GUI confirms Control1 object with asynchronous introspection. The system bus activation record is directed to the same systemd unit. The user unit is compatibility bridge. The system unit `Type=dbus` and current BusName contract, Polkit decisions and daemon temperature cycle are maintained.

| Semantik | Provenness and effect | Home |
| --- | --- | --- |
| Connected | Control1 interface and FanCapabilities, FanStatus, PowerStatus methods were observed. It works after existing authorization/directed target controls. | PASS |
| Connecting / Reconnecting | Asenkron verification takes. Retry can not start new request. | PASS |
| Disconnected | D-Bus has disappeared. Fan/power policies are limited. The verification is repeated when it comes to again. | PASS |
| Unavailable | Bus or Control1 cannot be accessed. The root cause determines the service status and logs. | PASS |
| Unauthorized | If D-Bus has been denied access, the connection level. Polkit is the result of rejection process and does not drop the connection. | NOT TESTED |
| Incompatible | End point interface or expected methods are missing. | PASS |
| Limited | Control1 has launched the local CPU sample flow during the copule and reconnection. | PASS |
| Not installed / Not running | Package/work proof in optional components belongs to Sentinel and ecosystem providers. The package result is not derived from the absence of Control1 bus. | NOT TESTED |
| Unsupported / Not applicable | Provider ability and hardware inventory. | NOT TESTED |
| Missing / Stale | Measurement validity and age-related. | NOT TESTED |
| Unknown | UI hasn’t yet received no connection proof. | NOT TESTED |

Temporary CMake installation file layout, controlled Control1 owner and GUI copushu**PASS**. Production RPM activation and Polkit chain**BLOCKED**. The presence of the source target is not counted for the unit and package status in the production main machine.

## ROC-UI-006-R2

R2 adds verified inventory history for each systemd scope. Bus connection, ownership and accessible list are separate evidence. Control1 reading signatures are verified during connection.

## ROC-UI-006-R3

Services fixture includes start, support/access proof, disconnection, reconnection, blank list, error and keyboard status for System and User scope. The tip with Control1 works in two processes testing separately. Firmware and OEM support, journal authorization and optional Sentinel/RO Store contracts are connected to separate data sources. The visual cross scope of each state in all providers is **NOT TESTED**. Real production activation **BLOCKED**.
