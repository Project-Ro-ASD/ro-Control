# Final Release Handoff Checklist

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Starting candidate `d0ebf74`, branch `feat/roc-rc-001-release-readiness`. The current acceptance decision is [matriste](RELEASE-ACCEPTANCE-MATRIX.md) . The previous fails are stored in historical directories related to security and timing logs.

| Sorumlu | Required environment and operation | Success proof and risk |
| --- | --- | --- |
| Hardware, firmware/EC and kernel owners | Intel/AMD/NVIDIA/hibrit and OEM model combinations in physical plan. Independent temperature/RPM, manufacturer limits and approved operator. | Independent protection in Stall and unexpected closing. Full product BLOCKED when open P0. |
| System provider and security | Physical GPU/hwmon/PCI, disc, booted image and regulated authorization. Match the process and device ID with authorization return and tear mutation. | Zero effect to the wrong goal. Repeated goals, partial application and secure result verified for persistent failure. |
| VM owner and daemon | Host/QEMU lifecycle, scheduler and guest monotonic measurements together. Physical Linux run in the required case. | Full-generation trail and 375 ms limit. 451, 480, 780 and 1.088 ms violations FAIL. The full track is stored. The main machine correlation or physical Linux environment required. |
| Ro-Infrastructure and production QA | Fedora 44/45 x86_64/AArch64 isolated target, enforcing, signed repo and package. Full product clean installation, update, recovery, removal. | Real RPM/correction record of each transaction, accurate units, RPM and package signatures, Polkit and activation. |
| Preview paket sahibi | Separate Fedora 44/45 target and image with the previous full package. Clean installation and zero mutation first. Pass experiment with only verified physical Auto and closed old services. | Stale helper, old D-Bus, wrong package and zero effect for old policy. BLOCKED until the transition is proved to be physical return. |
| Plasma, localization and product holder | Normal and high refresh Wayland, accessibility/Orca, EN/TR/DE/ES, OEM and dialog matrix. | Ad, role, focus, modal return, tasting and real theme. The visual acceptance of the user is also saved. |
| Ro-Store, Sentinel and distribution | Applications released under the same user, real Navigation1, add-on, metadata and repo snapshot. | Not only navigation, CLI/IPC error and fallback, live inference and unauthorised system change. |
| RO-ASD road map holder | Share the original Rev03 document. | Compare the requirements on line basis with source document. Until the document is provided, BLOCKED. |
| Game and power provider | Steam/Proton and physical GPU, GameMode, TuneD PPD and external hold. | Frame time/energy record in the same stage and power condition. Thermal priority and externally maintained. |

Previous local Navigation1 client record, 33/33 Release CTest, 33/33 ASan/UBSan CTest and 16/16 packing test is completed. The board is broadcasted to be accepted with Ro-Store, hot and cold session, repository match and pre- navigation/finite package database records required. Local client test ( `../../build/roc-rc-001/local-integration/navigation-targeted.log`) · [Regretion records](RELEASE-ACCEPTANCE-MATRIX.md#local-software-closure)

Broadcast doors are separate for full product and preview. The general publication can be assessed by the artifacts and related acceptance records that target users can access.

Full candidate for local review [Without the starter](../../scripts/review-rc-ui.sh) opens. The launcher uses a temporary user directory, software drawing, isolated process/network areas and special D-Bus addresses. Run `./scripts/review-rc-ui.sh` from Wayland session. [Veral comparisons](UI-VISUAL-BEFORE-AFTER.md)

Current System Tray and v1.4.0-rc.1 results [closed](TRAY-AND-RELEASE-CLOSURE.md) .
