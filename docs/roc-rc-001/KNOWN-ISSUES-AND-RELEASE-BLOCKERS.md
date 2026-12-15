# Known Issues & Release Blockers

| Gate | Status | Environment, owners, and required evidence |
| --- | --- | --- |
| Full product and general release | BLOCKED | Close the physical P0, long-running daemon stability, production RPM, and ecosystem acceptance gates together. |
| Preview | BLOCKED | A separate local RPM was built. Production image acceptance, migration from the previous service and helper, and verification of Auto mode on physical hardware remain open. |
| P0 independent thermal protection | BLOCKED | OEM/GPU maintainers and the operator must verify stalls, kills, sensor loss, and safe fallback to Auto mode on real devices with independent temperature and RPM readings. |
| RC and R3 continuity | FAIL | VM and daemon maintainers must reassess the current candidate’s 451/480/780/1,088 ms events, the previous RC’s 422/381 ms events, and R3’s 601/918/2,919 ms events against host and guest traces for the GUI and observer intervals. |
| Driver, firmware, power, and accessibility | BLOCKED | Fedora 44/45 images, signed kernels, a physical GPU and display running Plasma, Orca, and real power providers. |
| Ro-Store Navigation1 and Sentinel plugin | BLOCKED | Published, installed endpoints and live protocol tests. Local client transport has Navigation1 fixture coverage. Sentinel IPC 1.1 has separate fixture coverage. |
| Cold cache and native-language review | NOT TESTED | Use the same disk and cache protocol before each cold run in an isolated image, with 10 separate paired warm samples. Review all four languages with native speakers. |
| Rev03 traceability | BLOCKED | Map the local roadmap and acceptance items one-to-one against the original Rev03 document. |
| Ro-Store status translation | PASS | The English status leak on the German Drivers screen was fixed in d0ebf74. Other natural-language review remains separate. |
| Local AI label density | NOT TESTED | Long labels can break within words in narrow `DetailRow` columns. Final user review of each panel in all four languages remains open. |
