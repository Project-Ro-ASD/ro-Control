# Production Packaging Report

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

| Check | Evil | Status |
| --- | --- | --- |
| Target | Previous Ro-Infrastructure Fedora 44 production line. Development and previous regression Fedora 45 AArch64. [Current ecosystem](ECOSYSTEM-COMPATIBILITY-MATRIX.md) | PASS |
| Spec resolution | Local rpmspec ro-control-1.3.5-1.fc45.aarch64. Classified x86_64/aarch64, Qt6, KF6, Polkit, DNF, RPM and systemd dependency were reviewed. | PASS |
| Full package files | CLI/GUI, helper, Polkit, systemd system/user, system D-Bus desktop/AppStream, icon, man and completes. | PASS |
| Progressive CMake installation | DESTDIR and desktop-file-validate was used. /usr/local-configured build on installation /usr prefix does not change the systemd files and configuration of the created service paths in the instant prefix. Configure in the RPM spec resolution prefix/usr. The verification of the board paths remains open. | PASS |
| Source RPM | Fedora 45 local, unsigned SRPM was created on AArch64. Evidence build/roc-rc-001/rpm/sha256.txt. | PASS |
| Local dual RPM | Fedora 45 AArch64, ro-control-1.3.5-1.fc45.aarch64.rpm. Spec %check CTest 32/32 (70,27 s), Python 16/16 desktop and verification. | PASS |
| Extracted package content | RPM digest, desktop/AppStream verification and CLI --version successful. Under systemd files/usr/lib/systemd, ExecStart/usr/bin/ro-control. D-Bus activation pointed to systemd unit. | PASS |
| Python paketleme | 16/16, local dependence/manifest/provenance fixture. | PASS |
| Board RPM and working time | Production Fedora 44 image is necessary again with RPM and real activation. There is no local /dev/kvm and ready-test image. | BLOCKED |
| Preview package | Design and negative acceptance procedure is ready. Package and board proof remains open. | BLOCKED |

## Local record

Source revision d26e575719fca61bc69b318f1fcf159fb0acfa00. The local unsigned RPM SHA-256 was 683649310d5647ba5fc98c0de095d40185f81854fdae96a33039a79da23ecf4b. The extracted ro-control binary SHA-256 was 81d623414ed7e8995a49f6fd2e77d5449f9fa92de34bcdb27383fbf684c3c3e4. The package archive, file inventory, and scriptlet record are under build/roc-rc-001/rpm. The extracted contents were verified in a local directory. Installed-system operations remain **BLOCKED**.

## Responsible team and acceptance in production image

Package and image team signature RPM and old version reference Fedora 44 KDE x86_64 before the image is tested with snapshots on AArch64 based on the support scope. It is compared to the actual RPM file list instead of clean installation, update, distribution upgrade, lifting and rollback globs. Desktop/CLI routes work, user settings are protected and old service/Polkit no residue. systemd system/user units and D-Bus policy/activation shows effective names and the correct executable file. Enforcing SELinux, Polkit Allow/red and supported physical machine, the Secure Boot/modul chain is saved separately. P0 protection and physical safe pass is required for the full version. The signature is stored in the same record of the artifact and source SHA. In documents Fedora 44 old package proof is not used as proof of the candidate’s board.

## United candidate d0ebf74

14 December Ro-Infrastructure main `887e664501da` under the registration v1, target Fedora 44, x86_64/AArch64 and test/dev/beta/stable with separate kernel-experimental channel was seen. It was announced at #54. December 15, `f14bb2eeee44` #54 merged with commit and registry **Fedora 44 and 45** includes targets. Guest Fedora 45 AArch64. Fedora 44 container pattern was solved in pe64 manifestation. The general distribution decision is given on Ro-ASD production image, signed repo and active SELinux. [Upstream record](ECOSYSTEM-COMPATIBILITY-MATRIX.md)

Tam RPM’de Qt 6/KF6, Polkit, DNF and RPM dependency, desktop/AppStream/ikon/translation resources, KDE notification file and CLI all reviewed. The same executable system with CLI Control1/legacy daemon and user session bridge. Helper can be run on root, Polkit actions and system D-Bus activation is packed. The systemd units use the same service file name in their scope. Fedora In 45 subjects, SELinux is disabled. File permissions and unit isolation are a static review proof. Enforcing, Secure Boot and authorization agent should be verified in the installed production image.

Preview is compiled with independent `ro-control-preview.spec`. AArch64 Fedora 45 SRPM and `%check` with RPM production. Only `/usr/bin/ro-control-preview` in `rpm -qpl` output, there is separate desktop record and LICENSE. No Scriptile. `Conflicts: ro-control` available. RPM and test logs are within `build/roc-rc-001/closure/rpm/`. Broadcast signature, AppSamtre/Multilingual preview metadata and acceptance for system installation.

| Fedora 45 AArch64 preview | SHA-256 |
| --- | --- |
| `ro-control-preview-1.3.5-1.fc45.aarch64.rpm` | `6e0915ae79a0dd1b04343f50ca3904e724326786097d0cfd528f15d9d04afc39` |
| `ro-control-preview-1.3.5-1.fc45.src.rpm` | `77199d084c5ac2e714db04fe578a52ac4f764e078f78b00caf47ff8108685bad` |

Available in full production pass [dryer RPM smoke script](../../packaging/scripts/smoke-rpm.sh) used. Clean process and signature, normal update/downgrade and removal, user units with system, real Control1 Save activation and SELinux AVCs separately. Preview does not provide the current full product automatic deletion or physical device resetting process. The result of the wrong passage is assessed with the physical P0 in the risk record. [Payment acceptance](READ-ONLY-PREVIEW-CHECKLIST.md)

Fedora 45 full SRPM and dual RPM were produced from the same source archive. The first full production was cut with 143, the clean is finished again. Full spec `%check` 32/32 and Python 16/16. The removed full product CLI version was confirmed by desktop and AppStream. Both RPM's package summary were verified and two were stored as a local unsigned artificulated artifact. The signature inspection is expected for local preview in separate record. The protected empty rpm root directly stopped the installation attempt chroot authority.

| Fedora 45 AArch64 tam aday | SHA-256 |
| --- | --- |
| `ro-control-1.3.5-1.fc45.aarch64.rpm` | `adff41c6591f1be1e38e4c5c2472e73836a535c44d467686e89a1ed064d4a154` |
| `/usr/bin/ro-control` from RPM | `f9afffa71da3f4a1668a9122d504b0cbd7a6e74f9d435531d4bd94bd05c35615` |
| `/usr/bin/ro-control-preview` from RPM | `b1c32fd76e2e98ed2b0a6d0ac5a36bdd375bdf187ac18df97d164019797689b0` |

Payload record (`../../build/roc-rc-001/closure/rpm/fc45-payload-check.log`) · Full RPM compilation log ( `../../build/roc-rc-001/closure/rpm/full-retry.log` )

### Fedora 44 AArch64 preview

Fedora 44 pe64 base image manifest summary `sha256:c96e0cfbbc8d1b1b6822c593382f870d9f76abc98c88d60d16a5a7ec1af7658e`. The first bonding-mount was transferred to rootless Podman via the source archive stdin after the permission error. SRPM/RPM with Qt 6.11.3, `%check`clean DNF processing test, installation, `rpm -V`JSON and negative CLI, offscreen window, reinstallation and removal **PASS**. Passing from the previous full version, physical Auto/default and Ro-ASD image are separate. Container record (`../../build/roc-rc-001/closure/rpm/f44-preview/retry.log`)

| Aday target package | SHA-256 |
| --- | --- |
| Fedora 44 AArch64 preview RPM | `85003e3131ec86b640a369c463a6581a573bfeb72c045a74627ccc9fc92876f7` |
| Fedora 44 AArch64 preview SRPM | `1d2d4552eedc0c32e753a4981b7d6f9cbb733247b093041ec84a1c2fe2766e80` |
| Tam Fedora 45 AArch64 SRPM | `dc6803da29a34da73a42174b11c5ca62225e2d688b2f876d0872d65c6f85dadc` |
| Candidate tar.gz source of both products | `6563b2854b06a8bab9e96291075d2e665bede9f2e96433ad259d1b985cd1b75d` |

The second one that does not have any tools Fedora The preview RPM in 44 containers was installed with clean DNF operation again, `rpm -V` and window opening passed. Separate test tools have been added after. Special data is on the road Control1 and two of the legacy mutation calls `ServiceUnknown` rotated. CLI snapshot and negative options, reinstallation and removal **PASS**. Temiz runtime makbuzu (`../../build/roc-rc-001/closure/rpm/f44-preview/clean-runtime.log`)

### Full Fedora 44 AArch64 Package

Qt 6.11.3 based on target container, source and dual RPM were produced. Package `%check` **32/32**, Python **16/16**. The initial board test start counted two RPM in the same array. Repeated with only full RPM **PASS**. DNF pre-treatment, installation and re-installation, updated from 1.3.1 to 1.3.5, installed CLI/helper/policy, custom D-Bus Control1/legacy and session bridge, GUI simultaneous opening and process loss after recovery, back to 1.3.1 and removal is completed. Native systemd PID 1 activation, enforcing, Secure Boot, x86_64 and Ro-ASD distribution image separate doors.

| Fedora 44 AArch64 tam paket | SHA-256 |
| --- | --- |
| Dual RPM | `6fd4fed9c19790dc4b1e23d0d1c2b47da60a9959f7287178c98239c7c7f00a5c` |
| SRPM | `fc4361824dc67f6bac293939020f2ecd4225fb371897bb3ab60e716617fe215f` |

Fedora 44 derleme makbuzu (`../../build/roc-rc-001/closure/rpm/f44-full/run.log`) · Kurulu paket makbuzu (`../../build/roc-rc-001/closure/rpm/f44-full/smoke-retry/run.log`)

### Installed Fedora 45 AArch64 Full Package

Temiz Fedora 45 arm64 konteyner manifesti `sha256:dc4565da9a995282fb0de7fbb78f1d7b6d1c7c50289019a3e4a1a7dc6c8145a0`. DNF processing test without assembly dependency, full package installation and reinstallation passed. Fedora 44 structure Fedora 45 structure package change, `rpm -V`Two interfaces on CLI/helper and special data path, GUI single sample and process loss recovery, Fedora Backing to 44 RPM and final removal is completed. This process is the same Fedora The RPM change in 45 containers. Adopted Ro-ASD 44→45 operating system pass separately. Board package record (`../../build/roc-rc-001/closure/rpm/f45-runtime/run.log`)

Fedora 45 AArch64 separate preview container in base also clean RPM installation, `rpm -V`, offscreen GUI, snapshot, negative CLI and custom Control1/legacy mutation calls have been refused with ServiceUnknown, reinstallation and removal. Board preview record (`../../build/roc-rc-001/closure/rpm/f45-preview/clean-runtime.log`)
