# ROC-UI-006-R3 Automated Regression

The compilations on Fedora 45 aarch64, Qt 6.12.1. The `KF6Notifications` development RPM has been opened to the temporary array and CMake used that SDK. The main system did not have the RPM installation. The D-Bus runs have been done in separate session, without temporary XDG directories and physical mutation.

| Home | Evil | Karar |
| --- | --- | --- |
| Release CTest | 32/32, 69,66 s. D-Bus main 17,74 s and date 31,33 s. | PASS |
| Debug ASan/UBSan CTest | 32/32, 82,58 s. D-Bus main 23,10 s and date 31,39 s. `detect_leaks=1`, `abort_on_error=1`, `halt_on_error=1`. | PASS |
| Control1 two-processed tip | Release and Debug went on full runs. | PASS |
| 250 ms thermal target | Release baseline/auth/inventory 254/259/258 ms. Debug 257/270/268 ms. The largest during the Profile Set 251 and 265 ms. Under the projection threshold of 375 ms. | PASS (fixture) |
| CTest limits | D-Bus main/deadline 60 s, QML 30 s. | PASS |
| Four screen scale | 1, 1.25, 1.5 and 2 in QML 49/49, DriverPage 10/10. | PASS |
| New QML fixtures | Common RTL dropdown focus/Escape, Hardware outbound keyboard flow, CPU process cancel and focus rotation. | PASS |
| DriverPage popups | Six dialogs focus, Escape, page hiding and small window limit control. There are old refresh icon alert in the temporary asset directory of the test fixture. | PASS |
| Python paketleme | 16/16. | PASS |
| Language catalog | 1.617 active QML switch. 0 missing in each catalog in EN/TR/DE/ES. | PASS |
| Services/OEM fixture | Services 4/4, OEM/rota 11/11, dialog kesintisi 3/3. | PASS |
| Historical 552/603 ms root cause | These regressions do not solve the root cause. Physical thermal safety and production acceptance remain open. | BLOCKED |

Raw records under `build/roc-ui-006-r3/`. The same as QML and CTest limits, monotonic measurement and backend fixture sources upstream.

## ROC-STAB-001 load run

Three-series run in Release and Debug. Two busy cycles, tests and special D-Bus CPU session is limited to 0–1. In each run Control1 with tip and D-Bus main completed. The largest Release range recorded 263 ms, Debug range 289 ms. 375 ms breach was not observed. CPU printing **PASS**. ROC-STAB-001’s container memory printing matrix is at this R3 run **NOT TESTED**.

## Latest candidate UI verification

Last ComboBox pallet/RTL change and GPU process rejection test after Release and Debug target CTest**2/2 PASS** on four scale QML**50/50**, DriverPage**10/10**. Logs `*-final-ctest.log`, `qml-final-*.log` and `driver-final-*.log`.

| Last candidate additional fixture | Evil | Karar |
| --- | --- | --- |
| Control1 GUI breakdown and return on private session | CPU history with the first daemon 2, 5 in the break, reached 7 lines with the second daemon. | PASS |
| Firmware sub-view | Fake fwupd, single USB device and LVFS candidate. It blocked low battery threshold update. | PASS |
| Logs and process visual fixtures | Standby, idle, refused authorization and error; GPU ID declined and CPU priority approval. | PASS |

The last candidate worked on two series CTest processes in separate CPU sets. Release **32/32 PASS** (69,69 s), Debug ASan/UBSan **32/32 PASS** (79,65 s). Main/deadline Release 17,32/31,34 s and Debug 22,90/31,41 s. Monotonic thermal maximum Release 258 ms, Debug 268 ms. `release-final-full.log` and `debug-final-full.log`.

D-Bus activation record in the temporary `DESTDIR` installation, Polkit policy, system and user units and KDE notification record were verified. **PASS** (CMake installation content). Board RPM and production activation **BLOCKED**.
