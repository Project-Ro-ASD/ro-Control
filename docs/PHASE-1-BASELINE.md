# 1. Aşama Başlangıç Kaydı (Mevcut Davranış Envanteri)

**Referans sürüm:** `ro-Control 1.3.5` (`codex/system-control-center`)  
**Amaç:** Sistem servisi tek sahipliğine geçmeden önce GUI, CLI, `--daemon`, D-Bus, yapılandırma, donanım yazma yolları ve test sonuçlarının karşılaştırılabilir başlangıç kaydı.

---

## 1. `src/main.cpp` Başlangıç Yolları ve Sahiplik Haritası

| Başlangıç Yolu | Oluşturulan Denetleyici / Örnekleyiciler | Başlatılan Zamanlayıcılar | Donanıma / Sisteme Yazabilen Çağrılar |
| --- | --- | --- | --- |
| `--daemon` (`QCoreApplication`) | `CpuMonitor`, `GpuMonitor`, `RamMonitor`, `ProcessMonitor`, `DiskMonitor`, `NetworkMonitor`, `FanController`, `PowerController`, `HealthGuard`, `RoControlDBusService` | Tüm monitörler (1s), `FanController` (2s), `PowerController` (3s). `GpuMonitor`→`FanController` (`temperatureC`), `CpuMonitor`→`FanController`, `GpuMonitor`/`CpuMonitor`→`HealthGuard`, `GpuMonitor`→`PowerController` bağlı. (Not: `gpuFanSpeedPercent` ve `thermalLimitTemperatureC` daemon yolunda bağlı değil!) | `FanController` (`nvidia-settings`, `/sys/class/hwmon/.../pwm1*`), `PowerController` (`nvidia-smi` via `pkexec`, `nvidia-settings`, `net.hadess.PowerProfiles`, `powerprofilesctl`, `tuned-adm` via `pkexec`). |
| GUI (argümansız, `QApplication`) | `GuiInstance` (tek örnek yerel soketi), `NvidiaDetector`, `NvidiaInstaller`, `NvidiaUpdater`, `CpuMonitor`, `GpuMonitor`, `RamMonitor`, `ProcessMonitor`, `DiskMonitor`, `NetworkMonitor`, `FanController`, `PowerController`, `HealthGuard`, `SystemInfoProvider`, `RoControlDBusService`, `LanguageManager`, `UiPreferencesManager`, `QSystemTrayIcon` + `QMenu` | Monitörler faz kaydırmalı (0/111/333/444/666/999 ms) 1s (gizliyken 5s), `FanController` (2s), `PowerController` (3s). | `FanController` (QML `FanPage`, `FanSettingsPopup`, `FanRescanPopup`, `Main.qml` batarya senkronizasyonu, sistem tepsisi menüsü, D-Bus adaptor), `PowerController` (QML `MonitorPage`, sistem tepsisi menüsü, D-Bus adaptor), `NvidiaInstaller`/`NvidiaUpdater` (`pkexec` + helper), `ProcessMonitor` (`kill`/`renice`), `SystemInfoProvider` (`reboot`). |
| CLI (`executeCliCommand`, `QCoreApplication`) | Komuta özel geçici nesneler: `collectDiagnostics()` (`NvidiaDetector`, `NvidiaUpdater`, `CpuMonitor`, `GpuMonitor`, `RamMonitor`, `FanController`, `PowerController`, `ProcessMonitor`, `DiskMonitor`, `NetworkMonitor`) veya doğrudan `FanController` / `PowerController` / `GpuMonitor` / `ProcessMonitor` / `NvidiaInstaller` / `NvidiaUpdater`. | Geçici nesneler oluşturulup `stop()` çağrılır (ancak `FanController` ve `PowerController` yapıcıları ilk `refresh()` / `detectCapabilities()` çalıştırır). | `fan set-mode`, `fan set-speed`, `fan reset`, `fan set-smoothing` doğrudan `FanController` ile; `power set-limit`, `power set-preset`, `power set-persistence`, `power set-clocks` doğrudan `PowerController` ile donanıma yazar. |

### Kritik Başlangıç Bulguları
1. **Çift yazma sahipliği:** GUI, `--daemon` ve CLI ayrı `FanController` ve `PowerController` örnekleri oluşturur; hepsi aynı donanıma doğrudan yazar ve aynı kullanıcı `QSettings` dosyasını paylaşır.
2. **D-Bus ad çakışması ve sessiz kayıt hatası:** Hem GUI hem `--daemon` `QDBusConnection::sessionBus()` üzerinde `io.github.ProjectRoASD.rocontrol` adını almaya çalışır. `--daemon`, `dbusService.isRegistered()` değerini kontrol etmeden `"ro-Control daemon active..."` yazıp çalışmaya devam eder.
3. **D-Bus nesne kayıt hatası (ampirik bulgu):** `RoControlDBusService` kurucusu `bus.registerObject(kObjectPath, m_adaptor)` çağırıyor. Qt D-Bus'ta `QDBusAbstractAdaptor` üst nesneye (`this`) bağlıdır; adaptörün kendisi kaydedildiğinde `io.github.ProjectRoASD.rocontrol` arayüzü D-Bus üzerinde **hiç dışa aktarılmıyor** (`busctl --user introspect` yalnızca `Introspectable`, `Peer`, `Properties` döndürüyor). Mevcut `test_dbus_service` testi D-Bus üzerinden değil doğrudan C++ slot çağrısı yaptığı için bu hata yakalanmamış.

---

## 2. Mevcut Systemd Servis Birimleri

| Birim Dosyası | Kurulum Yolu | Çalıştığı Kullanıcı | Başlatma Komutu | D-Bus Bağlantısı | Sorun |
| --- | --- | --- | --- | --- | --- |
| `data/systemd/ro-control.service.in` | `/usr/lib/systemd/system/ro-control.service` | `root` (`AmbientCapabilities=CAP_SYS_ADMIN`) | `ro-control --daemon` | `QDBusConnection::sessionBus()` (kod sabit) | Sistem birimi olmasına rağmen oturum veriyoluna bağlanmaya çalışır; root ortamında oturum veriyolu yoktur. |
| `data/systemd/ro-control-user.service.in` | `/usr/lib/systemd/user/ro-control.service` | Oturum kullanıcısı (`PartOf=graphical-session.target`) | `ro-control --daemon` | `QDBusConnection::sessionBus()` | GUI ile aynı D-Bus adını ve aynı donanım yazma yollarını paylaşarak yarışır. |

---

## 3. Mevcut D-Bus Arayüzü ve CLI Sözleşmesi

### D-Bus Arayüzü (`io.github.ProjectRoASD.rocontrol`, `/io/github/ProjectRoASD/rocontrol`)
- **Yöntemler (15):** `GetTelemetry()`, `GetThermalStatus()`, `GetGpuHealth()`, `GetGpuProcesses()`, `GetGpuDevices()`, `SelectGpu(int)`, `SetFanMode(QString)`, `CycleFanMode()`, `ApplyFanCurvePreset(QString)`, `GetFanModes()`, `SetFanSpeed(int)`, `SetPowerLimit(double)`, `SetPersistenceMode(bool)`, `SetClockOffsets(int, int)`, `SetFanSmoothing(bool, int, int, int)`.
- **Sinyaller (2):** `ThermalAlert(QString source, int temperatureC, int thresholdC)`, `TelemetryUpdated()`.
- **`GetTelemetry()` JSON üst anahtarları:** `timestamp`, `cpu`, `gpu`, `ram`, `fan`, `power`, `disk`, `network`.

### CLI Başlangıç Çıktıları ve Çıkış Kodları

`./build/ro-control fan status --json` (çıkış kodu `0`):
```json
{
    "capability": "unsupported",
    "command": "fan-status",
    "controlSupported": false,
    "fanRpm": 0,
    "gpuFanSpeedPercent": 0,
    "gpuTemperatureC": 0,
    "hardwareType": "None",
    "mode": "auto",
    "safetyOverrideActive": false,
    "supported": false,
    "targetFanSpeedPercent": 0,
    "thermalThresholdC": 85
}
```

`./build/ro-control power status --json` (çıkış kodu `0`):
```json
{
    "command": "power-status",
    "controlSupported": false,
    "defaultPowerLimitW": 0,
    "maxPowerLimitW": 0,
    "minPowerLimitW": 0,
    "persistenceMode": false,
    "powerDrawW": 0,
    "powerLimitW": 0,
    "powerPreset": "balanced",
    "supported": false
}
```

`./build/ro-control resources --json` (çıkış kodu `0`):
```json
{
    "command": "resources",
    "cpuTemperatureC": 0,
    "cpuUsagePercent": 0,
    "diskCount": 0,
    "networkInterfaceCount": 1,
    "processCount": 3,
    "ramTotalMiB": 7901,
    "ramUsagePercent": 56,
    "ramUsedMiB": 4476
}
```

- Geçersiz alt komut / argüman (ör. `ro-control fan mode invalid`): `stderr`'a kullanım hatası yazar, çıkış kodu `2`.
- Donanım desteklenmiyorsa veya işlem başarısızsa (ör. `fan set-speed`, `power set-limit`): `stderr`'a `"Error: ..."` yazar, çıkış kodu `1`.

---

## 4. Ayar ve Durum Envanteri

| Ayar / Durum | Mevcut Depo (`QSettings` grubu / anahtarı) | Hedef Sınıflandırma |
| --- | --- | --- |
| Tema, gelişmiş bilgi, izleme/süreç yenileme aralığı, süreç limiti | `ui/themeMode`, `ui/showAdvancedInfo`, `ui/monitorRefreshInterval`, `ui/processRefreshInterval`, `ui/processListLimit` | **Oturum tercihi** (kullanıcı kapsamı) |
| Dil tercihi | `LanguageManager` (`QSettings`) | **Oturum tercihi** (kullanıcı kapsamı) |
| Bildirim açık/kapalı | `HealthGuard/NotificationsEnabled` | **Oturum tercihi** (masaüstü bildirimi) |
| Fan görünen adları (`displayName`), donanım kurulumu tamamlandı bayrağı | `FanControl/displayName`, `FanControl_cpu/displayName`, `FanControl_sys/displayName`, `FanControl/hardwareSetupComplete` | **Oturum tercihi** veya makine meta verisi |
| Fan modu, manuel hız, özel eğri noktaları, yumuşatma (`smoothingEnabled`, `rampUpRate`, `rampDownRate`, `hysteresisTempC`), termal eşik (`thermalThreshold`), batarya senkronizasyonu | `FanControl/*`, `FanControl_cpu/*`, `FanControl_sys/*` | **Kalıcı makine politikası** (sistem servisi deposu) |
| GPU güç ön ayarı (`Preset`), son hedef Watt (`LastTargetWatts`), kalıcılık modu (`PersistenceMode`), saat ofsetleri (`CoreClockOffset`, `MemoryClockOffset`) | `Power/*` | **Kalıcı makine politikası** (sistem servisi deposu) |
| Sağlık eşikleri (`GpuWarningThreshold`, `GpuCriticalThreshold`, `CpuWarningThreshold`, `CpuCriticalThreshold`) | `HealthGuard/*` | **Kalıcı makine politikası** (sistem servisi) |
| Seçili GPU indeksi | `GpuMonitor` (`QSettings`) | **Geçici / Oturum seçimi** (kalıcı cihaz eşlemesi kararlı donanım kimliğiyle yapılmalı) |
| Etkin termal koruma (`safetyOverrideActive`), son uygulanan yüzde, son değerlendirilen sıcaklık, test hızı | Bellek içi (`FanController`) | **Geçici kontrol durumu** (servis çalışma zamanı) |

---

## 5. Donanım Uygulama ve Geri Okuma Yolları

### NVIDIA Yolu
- **Algılama:** `nvidia-settings -q [gpu:0]/GPUFanControlState -t` (salt okunur sorgu; `permission` / `Operation not permitted` durumunda `TelemetryOnly`).
- **Fan yazma:** `nvidia-settings -a [gpu:0]/GPUFanControlState=1 -a [fan:N]/GPUTargetFanSpeed=<pct>` (auto için `GPUFanControlState=0`). **Önemli kısıt:** `nvidia-settings` NV-CONTROL uzantısı üzerinden bir X11 ekran oturumu (`DISPLAY` + `XAUTHORITY`) ve Xorg Coolbits (`28`) gerektirir; saf sistem servisi bağlamında oturum olmadan erişilemeyebilir.
- **Fan geri okuma:** `nvidia-settings -q [fan:0]/GPUCurrentFanSpeedRPM -t` ve `GpuMonitor` (`nvidia-smi`). Mevcut kodda yazma sonrası `GPUFanControlState` / `GPUTargetFanSpeed` geri okunarak doğrulanmıyor.
- **Güç yazma/okuma:** `nvidia-smi -i 0 --query-gpu=...` (okuma); `nvidia-smi -i 0 -pl <W>` ve `-pm <0|1>` (`pkexec` + `ro-control-helper`); saat ofsetleri `nvidia-settings`.
- **Sistem güç profili:** `net.hadess.PowerProfiles` (sistem D-Bus), `powerprofilesctl`, veya `tuned-adm` (`pkexec`).

### Linux `hwmon` Yolu (`/sys/class/hwmon/hwmon*`)
- **Algılama:** `name` dosyası (`nvidia`/`amdgpu`/`radeon`/`gpu` veya tek hwmon), `pwm1` ve `pwm1_enable` varlığı ve yazılabilirliği (`QFileInfo::isWritable()`).
- **Fan yazma:** `pwm1_enable` dosyasına auto için `"2"`, manuel/eğri için `"1"`; `pwm1` dosyasına `0..255` (`(percent * 255) / 100`).
- **Fan geri okuma:** `fan*_input` (RPM) ve `pwm1` (0..255 → %0..100). Mevcut kodda yazma sonrası `pwm1_enable` / `pwm1` geri okuma doğrulaması yapılmıyor ve `hwmonN` dizin numarası yeniden başlatmada değişebilir (kararlı kimlik için `chipName` + PCI/device yolu + kanal adı gerekli).

---

## 6. Temiz Yapılandırmayla Başlangıç Test Sonuçları

Çalıştırma komutu: `XDG_CONFIG_HOME=/tmp/ro-control-baseline-cfg ctest --test-dir build --output-on-failure`

- **CTest:** 18 testten **17'si geçti**, 1 test başarısız oldu:
  - `test_fan_controller`: **Geçti** (temiz `XDG_CONFIG_HOME` ile kalıcılık dahil).
  - `test_preferences`: **Geçti**.
  - `test_gui_instance`: **Geçti** (yerel soket açma ve tek örnek aktivasyonu doğrulandı).
  - `test_dbus_service`, `test_cli`, `test_power_controller`, `test_health_guard`, `test_driver_page`, `test_main_window`, `test_theme`, `test_detector`, `test_updater`, `test_monitor`, `test_processmonitor`, `test_diskmonitor`, `test_networkmonitor`, `test_metadata`: **Geçti**.
  - `test_system_integration`: 19/20 alt test geçti, 1 atlandı (`nvidia-smi` bu ortamda yok), `testDnfManagerAvailabilityAndVersion` (`dnf --version`) kısıtlı ortamda başarısız oldu.
- **Yardımcı ve paket testleri (`python3 -m unittest discover -s packaging/tests -v`):** **8/8 geçti**.
- **Test ortamı donanımı:** Bu geliştirme ortamında `nvidia-smi`, `nvidia-settings` ve `/sys/class/hwmon/*` bulunmuyor; donanım yolları sahte sysfs (`RO_CONTROL_FAN_SYSFS_ROOT`), komut geçersiz kılmaları (`RO_CONTROL_COMMAND_*`) ve yalıtılmış `dbus-run-session` ile doğrulanabiliyor.
