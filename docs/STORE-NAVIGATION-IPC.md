# Ro-Store Navigation1

ro-Control, log in for package detail and search D-Bus in `org.projectro.RoStore`
service, `/org/projectro/RoStore/Navigation` object and
`org.projectro.RoStore.Navigation1` uses interface. Client navigation
verifys the contract version and capabilities from the service owner prior to the service owner.
Compatible navigation or desktop ID `org.projectro.RoStore.desktop`
or manual search is offered with the start of `ro-store` without argument.

| Metot | D-Bus signature | Conclusion |
| --- | --- | --- |
| `GetCapabilities()` | `() → (u, as)` | Main contract version `1` and supported capabilities |
| `OpenPackage(s packageId, s repositoryId)` | `(ss) → ()` | Success when the detail view of full package ID is opened |
| `OpenSearch(s packageId, s repositoryId)` | `(ss) → ()` | When the package name is placed in search and the search appearance is opened, success |

Yetenekler `open_package`, `open_search` and `repository_hint`. Empty string is used for optional repository ID. Non-slip tip is only `repository_hint` When announced, it is sent and not silently passed to different repository. The first character of the package ID should be the ASCII letter or figure. For remaining characters, the ASCII letter, the figure, the point, the lower line, plus and the hyphen are accepted. The length is 1–128 characters. `..` array and `unknown` the value is rejected. The storage ID accepts the same length of the ASCII letter, figure, point, bottom line, two points and hyphens, the first character and `..` rules are the same. Server IDs are again verified. Package metadata Ro-Store solved by local rules.

Front attachment of interface errors `org.projectro.RoStore.Navigation1.Error.`. Recent inserts `InvalidArgument`, `NotFound`, `Unsupported`, `TemporarilyUnavailable` and `Failed`. The session connection is shown as `temporarily_unavailable` without disconnection or response time. The unsupported contract version `incompatible_contract`. The client returns error in the active call failure. The client offers manual search path in the application that has not support. It is allowed only to match the local version and the hardware ID if necessary.

Activation of local session fixture, version, repository tip, timeout and service
covers the change of the owner. Acceptance status with the board application
[akosystem matrix](roc-rc-001/ECOSYSTEM-COMPATIBILITY-MATRIX.md) is registered.
