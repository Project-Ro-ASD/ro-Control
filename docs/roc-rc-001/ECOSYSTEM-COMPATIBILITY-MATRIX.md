# Ecosystem compatibility

RC1 fixture results and outstanding installed-system checks.

| Integration | Verified in ro-Control | Pending on installed Fedora 44/45 |
| --- | --- | --- |
| [Store navigation](../STORE-NAVIGATION-IPC.md) | Navigation1 v1 fixture covered cold activation, active service, repository hints, unsupported versions, missing items, timeout, and service owner changes. Manual search guidance remains available. | Cold and warm navigation with the installed Store and configured repositories. |
| [Sentinel IPC](../SENTINEL-IPC.md) | Same-user IPC 1.1 fixture covered capability negotiation, daemon status and model metadata handling. | Installed same-user service, real model metadata and inference on supported hardware. |
| [Distribution metadata](../REPOSITORY-INTEGRATION.md) | RC1 RPM and source correspondence were recorded for Fedora 44 and 45. | Signed distribution channels, installed consumption and production image acceptance. |
| [Kernel and OEM](../HARDWARE-COMPATIBILITY.md) | Read-only RPM, sysfs and provider fixtures exercised inventory and unsupported states. | Physical GPU/OEM combinations, kernel modules, Secure Boot and installed service behavior. |

See the [RC acceptance matrix](RELEASE-ACCEPTANCE-MATRIX.md), [physical hardware
test plan](PHYSICAL-HARDWARE-TEST-PLAN.md), and [evaluation RPM source record](EVALUATION-RPM-SOURCE.md).
