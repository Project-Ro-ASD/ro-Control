# ROC-SEC-001 — Güvenlik Mimarisi ve Yetkilendirme Matrisi

Bu belge, **ro-Control** (`v1.3.5`) masaüstü kontrol merkezinin ayrıcalık ayrımı (privilege separation) mimarisini, güven sınırlarını, D-Bus ve Polkit yetkilendirme sözleşmelerini, donanım kontrol emniyet mekanizmalarını ve ekosistem sınırlarını tanımlar. Mimari tasarım kararları `docs/ARCHITECTURE.md` ve `docs/ADR-001-SERVICE-OWNERSHIP.md` ile uyumludur.

---

## 1. Güven Sınırları ve Ayrıcalık Modeli (En Az Ayrıcalık İlkesi)

ro-Control, tek parça ayrıcalıklı bir masaüstü uygulaması yerine dört katmanlı savunmacı güven sınırına ayrılmıştır:

```
┌────────────────────────────────────────────────────────────────────────────┐
│ 1. KULLANICI OTURUMU (Ayrıcalıksız UID != 0)                               │
│  • ro-Control GUI (QML + C++ istemci vekilleri) ve salt okunur CLI         │
│  • Salt okunur yerel telemetri: /proc, /sys/class/{drm,hwmon,power_supply} │
│  • Kullanıcı oturumu işlemleri: PipeWire/pactl, kullanıcı systemd birimleri│
│  • RoControlSessionBridge (--session-bridge): yalnızca salt okunur röle    │
└───────────────────┬────────────────────────────────────┬───────────────────┘
                    │ System D-Bus (Control1)            │ pkexec (tek seferlik)
                    ▼                                    ▼
┌───────────────────────────────────────┐  ┌─────────────────────────────────┐
│ 2. SİSTEM SERVİSİ (root, systemd)     │  │ 3. İŞLEM YARDIMCISI (root)      │
│  • ro-control --daemon --system       │  │  • /usr/libexec/ro-control-helper│
│  • Tekil donanım yazma sahibi         │  │  • Sabit alt-komut izin listesi │
│  • PolkitAuthorizer (system-bus-name) │  │  • pkcheck (PID,START_TIME,UID) │
│  • 250 ms termal döngü + güvenlik kilidi│ │  • /run/lock/ro-control/        │
│  • /var/lib/ro-control/policy.conf    │  │    driver-transaction.lock      │
└───────────────────┬───────────────────┘  └────────────────┬────────────────┘
                    │                                       │
                    ▼                                       ▼
┌────────────────────────────────────────────────────────────────────────────┐
│ 4. ÇEKİRDEK / SİSTEM BİLEŞENLERİ VE DIŞ EKOSİSTEM SINIRLARI                │
│  • Donanım sürücüleri (NVML/nvidia-smi, NV-CONTROL, DRM/sysfs hwmon)       │
│  • Sistem servisleri (systemd, logind, UDisks2, NetworkManager, tuned/ppd) │
│  • Dış yerel bileşenler: Sentinel IPC (yalnızca aynı UID Unix soketi),     │
│    RO Store (yalnızca ayrıcalıksız uygulama başlatma / salt okunur durum)  │
└────────────────────────────────────────────────────────────────────────────┘
```

### Temel Güvenlik İlkeleri
1. **Ayrıcalıksız GUI:** Masaüstü arayüzü masaüstü başlatıcısından oturum kullanıcısının kimliğiyle çalışır. İkili dosyada `setuid` biti yoktur. Yerel telemetri için ayrıcalık yükseltilmez.
2. **Tekil Donanım Politikası Sahipliği (`ADR-001`):** Sürekli fan eğrisi, termal koruma (`HealthGuard`) ve GPU güç politikası yalnızca sistem servisi (`ro-control --daemon --system`) tarafından yürütülür. İstemci vekilleri (`ControlClient` bağlı `FanController` / `PowerController`) doğrudan donanıma yazmaz.
3. **Başarısız-Kapalı (Fail-Closed) Yetkilendirme:** Polkit servisine ulaşılamadığında, yetkilendirme zaman aşımına uğradığında (etkileşimsiz `4 s`, etkileşimli `30 s`), istemci D-Bus bağlantısı koptuğunda veya yanıt belirsiz olduğunda işlem reddedilir (`Unauthorized` / `ServiceUnavailable`) ve mutasyon işleyicisi çağrılmaz. Yetkilendirme sürerken bilinen GPU envanteri, seçili GPU, birincil fan hedefi veya uyku durumu değişirse fan/güç isteği `InvalidTarget` sonucu alır.
4. **Oturum ve Sistem Ayrımı:** Kullanıcı oturumu veri yolundaki `RoControlSessionBridge`, durum değiştirici çağrıları (`SetFanMode`, `SetPowerLimit` vb.) yerel olarak `org.freedesktop.DBus.Error.AccessDenied` ile reddederek çapraz istemci yetki devrini (confused-deputy) engeller.
5. **Atomik Kalıcılık ve Sembolik Bağ Koruması:** Makine genelindeki politika dosyası (`/var/lib/ro-control/policy.conf`) `0600` izinleriyle (`StateDirectoryMode=0700`, `UMask=0077`) saklanır. `PolicyStore` sembolik bağları, normal dosya dışındaki hedefleri ve 1 MiB üzerindeki mevcut politika dosyalarını okumadan veya yazmadan önce reddeder. Kurulu servis sınırı, makine politikasının root denetimindeki dizinde tutulmasına dayanır.

---

## 2. Güvenlik Mimarisi Envanteri (18 Bileşen)

| # | Bileşen | Kaynak Dosyalar | Güven Sınırı | Erişim Kapsamı | Yetki Gereksinimi | Hata ve Güvenli Geri Dönüş Davranışı |
|---|---|---|---|---|---|---|
| 1 | **ro-Control GUI** | `src/main.cpp`, `src/qml/` | Ayrıcalıksız kullanıcı oturumu (`UID != 0`) | Yerel salt okunur telemetri, kullanıcı ayarları (`QSettings`), D-Bus istemci çağrıları | Normal kullanıcı. donanım/sistem değişikliklerini `ControlClient` veya `pkexec`/D-Bus üzerinden talep eder | Tek örnek kilidi (`QLocalServer`, `0700` çalışma dizini). servis yoksa salt okunur telemetri çalışmaya devam eder, kontrol kontrolleri devre dışı/uyarı durumuna geçer |
| 2 | **Sistem Daemon'u** | `src/main.cpp` (`--daemon --system`), `src/backend/system/dbusservice.cpp` | Ayrıcalıklı sistem servisi (`UID 0`, `ro-control.service`) | GPU/hwmon fan PWM, `nvidia-smi` / `nvidia-settings`, `/var/lib/ro-control`, sistem D-Bus | `root` (systemd `Type=dbus`, `NoNewPrivileges=yes`, `ProtectHome=yes`, `PrivateTmp=yes`) | Termal veri kaybolursa veya daemon kapanırsa fan kontrolünü mevcut koruma durumuna göre güvenli fan geri dönüşünü dener. Düzensiz kapanışta gerçek denetleyici davranışı fiziksel doğrulama gerektirir |
| 3 | **ControlClient** | `src/backend/system/controlclient.{h,cpp}` | Ayrıcalıksız istemci -> Sistem D-Bus vekili | `io.github.ProjectRoASD.rocontrol.Control1` yöntem ve sinyalleri | Çağrı başına sistem servisi tarafında Polkit doğrulaması | `QDBusServiceWatcher` ile servis kopuşunu anında algılar (`serviceAvailable=false`), yanıtlarda yapılandırılmış `ControlResultCode` döndürür, servis geldiğinde durumu yeniden senkronize eder |
| 4 | **Control1 D-Bus Sözleşmesi** | `src/backend/system/controltypes.{h,cpp}`, `dbusservice.{h,cpp}` | Sistem D-Bus IPC sınırı (`io.github.ProjectRoASD.rocontrol.Control1`) | Fan, güç, denetim günlüğü (`GetAuditLog`) ve durum sinyalleri | Yöntem başına Polkit eylemi + `GetConnectionUnixUser` / `GetConnectionUnixProcessID` istemci doğrulaması | İstemci başına en fazla `8`, toplam `32` eşzamanlı bekleyen işlem sınırı. `NaN`/`Inf`, aşırı büyük JSON (`>16 KiB`) ve geçersiz hedeflerde `InvalidArgument`/`InvalidTarget` + sanitize denetim kaydı |
| 5 | **Kullanıcı Oturumu Köprüsü** | `src/backend/system/dbusservice.{h,cpp}` (`RoControlSessionBridge`) | Kullanıcı oturumu D-Bus (`--session-bridge`, `UID != 0`) | Yalnızca salt okunur `GetTelemetry`, `GetThermalStatus`, `GetFanModes` ve uyarı sinyalleri | Çağıran istemcinin D-Bus UID değeri köprü süreci `geteuid()` ile eşleşmelidir | Tüm yazma/değişiklik çağrılarını `AccessDenied` ile reddeder. farklı UID çağrılarını reddeder |
| 6 | **PolkitAuthorizer** | `src/backend/system/polkitauthorizer.{h,cpp}` | Sistem servisi -> `org.freedesktop.PolicyKit1.Authority` | `CheckAuthorization` (`system-bus-name` öznesi) ve `CancelCheckAuthorization` | Sistem veri yolu üzerinden Polkit otoritesi sorgusu | Eşzamansız çalışır (termal olay döngüsünü bloklamaz). istemci bağlantısı koparsa veya süre dolarsa `CancelCheckAuthorization` çağırır ve `authorized=false` döner |
| 7 | **Yetki ve Politika Deposu** | `src/backend/system/policystore.{h,cpp}` | Makine politikası depolama sınırı (`/var/lib/ro-control/policy.conf`) | `FanControl`, `FanControl_cpu`, `FanControl_sys`, `Power`, `HealthGuard`, `Meta` INI grupları | Yalnızca `root` servis yazabilir (`0600`, dizin `0700`) | Arka plan iş parçacığı `QSettings::status()` ile kalıcılığı doğrular. Yazma başarısızsa `ProviderError` döner. İşleyici daha önce değişikliği uygulamış olabilir |
| 8 | **FanController** | `src/backend/fan/fancontroller.{h,cpp}` | GUI'de salt vekil. Daemon'da donanım fan denetleyicisi | Birincil doğrulanmış GPU fan hedefi (`NV-CONTROL` veya doğrulanmış `hwmon` PWM). ikincil CPU/kasa fanları salt okunur takometre | Değişiklikler için `manage-fan`. durum okuma için `read-status` | Yalnızca doğrulanmış birincil GPU hedefinde yazma yapar. sensör verisi bayatlarsa (örneğe ait geçerlilik süresi dolmuş veya geçersiz), hedef kaybolursa veya daemon kapanırsa mevcut geri dönüş yolunu çalıştırır. Kritik kilit etkinse geçersiz ölçüm kilidi otomatik kaldırmaz |
| 9 | **PowerController** | `src/backend/power/powercontroller.{h,cpp}` | GUI'de salt vekil. Daemon'da GPU güç ve sistem güç profili denetleyicisi | `nvidia-smi -pl/-pm`, `nvidia-settings` saat ofsetleri, `net.hadess.PowerProfiles` / `powerprofilesctl` / `tuned-adm` | Değişiklikler için `manage-power`. durum okuma için `read-status` | `std::isfinite` ve donanım min/maks sınır doğrulaması yapar. salt okunur/desteklenmeyen donanımda `Unsupported` döner ve yazma denemez |
| 10 | **HealthGuard** | `src/backend/system/healthguard.{h,cpp}` | Termal eşik ve güvenlik uyarısı izleyicisi | GPU ve CPU sıcaklık örnekleri, uyarı/kritik eşikleri | Daemon içinde yerel termal değerlendirme. uyarı sinyali yayını | Bozuk yapılandırmalarda eşikleri güvenli aralıklara (`41..124 °C`) sıkıştırır ve `uyarı < kritik` değişmezini zorunlu kılar. kritik eşikte `FanController` güvenlik kilidini tetikler. Sentinel veya GUI'den bağımsızdır |
| 11 | **Driver Center** | `src/backend/drivers/drivercenter.{h,cpp}`, `src/backend/nvidia/drivertransaction.cpp` | Ayrıcalıksız hazırlık/doğrulama + `pkexec ro-control-helper` işlem yürütümü | Çekirdek/sürücü uyumluluk analizi, `dnf`, `akmods`, `dracut`, `grubby` alt komutları | `io.github.ProjectRoASD.rocontrol.manage-drivers` (`auth_admin_keep`) | Serbest kabuk komutu çalıştırmaz. Paket adlarını ve çekirdek sürümlerini izin listesiyle doğrular. `/run/lock/ro-control/driver-transaction.lock` (`flock`) ile eşzamanlı işlemleri `EX_TEMPFAIL (75)` ile engeller |
| 12 | **SystemdProvider** | `src/backend/services/systemdprovider.{h,cpp}` | `org.freedesktop.systemd1` D-Bus istemcisi (sistem ve kullanıcı veri yolu) | Birim listeleme ve `StartUnit`/`StopUnit`/`RestartUnit`/`EnableUnitFiles`/`DisableUnitFiles` | Sistem birimlerinde systemd'nin kendi Polkit etkileşimli yetkilendirmesi (`allowInteractiveAuthorization`). Kullanıcı birimlerinde oturum sahibi yetkisi | Yalnızca geçerli birim adlarını kabul eder. İstek kimliği/nesil takibi ile eski yanıtları eler. Yetki reddi ve zaman aşımını kullanıcıya açık hata olarak sunar |
| 13 | **Process Management** | `src/backend/monitor/processmonitor.{h,cpp}`, `gpumonitor.cpp` | `/proc` kimlik okuyucusu ve Linux süreç işlemleri | Aynı kullanıcı süreçleri (`pidfd_open` + `pidfd_send_signal` / `setpriority`). Farklı kullanıcı süreçleri için `ro-control-helper` | Kendi süreçleri için oturum yetkisi. Ayrıcalıklı sinyal/negatif nice için `manage-processes` (`auth_admin`) | `PID <= 1` ve `getpid()` hedeflerini kesin reddeder. Sinyal kümesini `{1, 2, 9, 15, 18, 19}` ile sınırlar. Doğrudan sinyal pidfd üzerinden gider. Öncelik ve ayrıcalıklı yardımcı yolda başlangıç zamanı yeniden denetlenir ve sayısal PID çağrısında yarış penceresi kalır |
| 14 | **OEM Device Center** | `src/backend/oem/oemcenter.cpp`, `src/backend/monitor/devicemanagement.cpp`, `desktopcontrols.cpp` | Donanım keşfi (`/sys/class/dmi`, `/sys/bus/platform`, `power_supply`, `backlight`) + sistem D-Bus servisleri | Batarya telemetrisi, ASUS şarj sınırında sağlayıcı D-Bus ve açık kullanıcı onayı, `UPower`/`PowerProfiles`, `login1.Session.SetBrightness`, `UDisks2` bağlama/çıkarma, `NetworkManager`, PipeWire ses | Her alt sistemin kendi sistem D-Bus Polkit politikası (UDisks2, NetworkManager, login1, PowerProfiles) | Yalnızca sysfs üzerinde gerçekten mevcut ve yazılabilir OEM özelliklerini kontrol edilebilir işaretler. deneysel EC/MSR/voltaj yazması yapmaz. yazma sonrası geri okuma (readback) doğrulaması arar |
| 15 | **AI Runtime Center** | `src/backend/ai/airuntimecenter.cpp` | Ayrıcalıksız yerel çalışma zamanı keşfi | Yerel Ollama/vLLM/llama.cpp HTTP/süreç durumu (salt okunur yerel uç noktalar), GPU VRAM/uyumluluk analizi | Normal kullanıcı (ayrıcalıklı işlem yok) | Bağlantı zaman aşımı ve boyut sınırları uygular. model/çalışma zamanı verisini hiçbir zaman sistem komutu olarak yorumlamaz |
| 16 | **Sentinel Bağlantısı** | `src/backend/ai/sentinelclient.cpp` | Kullanıcıya özel yerel Unix alan soketi (`~/.sentinel/run/daemon.sock`) | Salt okunur durum/tanılama değişimi (`QLocalSocket`) | `SO_PEERCRED` ile karşı süreç `uid == geteuid()` doğrulaması + soket/dizin izin ve sembolik bağ kontrolü | Farklı UID (root dahil!), uygunsuz sahiplik/izin, sembolik bağ veya `>256 KiB` çerçevelerde bağlantıyı derhal kapatır. Sentinel'den gelen hiçbir metni komut veya donanım yazma talebi olarak çalıştırmaz |
| 17 | **RO Store Bağlantısı** | `src/backend/store/rostoreclient.cpp`, `repometadata.cpp`, `src/backend/ecosystem/ecosystemcenter.cpp` | Ayrıcalıksız masaüstü entegrasyonu (`launch_app_only`) ve yerel RPM depo üstveri okuyucusu | `/etc/yum.repos.d/*.repo` salt okunur ayrıştırma, `ro-store` masaüstü uygulaması algılama ve başlatma | Normal kullanıcı (`QProcess::startDetached`, ayrıcalık yükseltme yok) | Paket kurma/kaldırma ve GPG doğrulama sorumluluğunu RO Store / DNF katmanında tutar. URL/argüman enjeksiyonuna izin vermez. RO-Repo kaynak arşivi ile RPM paket deposu kimliklerini birbirinden ayırır |
| 18 | **Paketleme ve Servis Yapılandırmaları** | `packaging/rpm/ro-control.spec`, `data/systemd/*.service.in`, `data/dbus/*.conf`, `data/polkit/*.policy.in`, `data/helpers/ro-control-helper.sh.in` | RPM paket kurulumu, systemd birim izolasyonu, D-Bus veri yolu politikası ve Polkit kuralları | `/usr/bin/ro-control` (`0755`), `/usr/libexec/ro-control-helper` (`0755`), `/var/lib/ro-control` (`0700`) | RPM kök kurulumu. çalışma zamanında D-Bus `user="root"` sahipliği ve Polkit eylemleri | `AuditEvent` sinyalini D-Bus veri yolu politikasında yalnızca `root` alıcısına kısıtlar. `allow_gui` ek açıklaması içermez. systemd birimlerinde `NoNewPrivileges`, `ProtectHome`, `PrivateTmp`, `RestrictSUIDSGID`, `LockPersonality` izolasyonu uygular |

---

## 3. Polkit Eylem Politikaları

`data/polkit/io.github.ProjectRoASD.rocontrol.policy.in` içinde tanımlanan 8 Polkit eylemi ve varsayılan yetkilendirme kuralları:

| Polkit Eylem Kimliği (`action_id`) | Kapsam ve Amaç | `allow_any` | `allow_inactive` | `allow_active` | Etkileşimli Kimlik Doğrulama |
|---|---|---|---|---|---|
| `io.github.ProjectRoASD.rocontrol.read-status` | Genel sistem, termal, fan ve güç telemetrisi okuma (`GeneralTelemetry`) | `auth_admin` | `yes` | `yes` | Hayır (`flags = 0`, maks. `4 s`) |
| `io.github.ProjectRoASD.rocontrol.read-processes` | GPU üzerinde çalışan süreç listesini okuma (`SensitiveProcessTelemetry`) | `auth_admin` | `auth_admin` | `auth_admin_keep` | Evet (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.read-audit` | Servis içi güvenlik denetim günlüğünü okuma (`GetAuditLog`) | `auth_admin` | `auth_admin` | `auth_admin_keep` | Evet (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.manage-fan` | GPU fan modu, hızı, özel eğrisi, yumuşatma, termal eşik ve Coolbits işlemleri | `auth_admin` | `auth_admin` | `auth_admin_keep` | Evet (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.manage-power` | GPU güç limiti, güç profili, kalıcılık modu, saat ofsetleri ve `tuned` profili | `auth_admin` | `auth_admin` | `auth_admin_keep` | Evet (`flags = 1`, maks. `30 s`) |
| `io.github.ProjectRoASD.rocontrol.manage-processes` | Başka kullanıcıya ait süreçlere doğrulanmış sinyal gönderme ve negatif `nice` atama | `auth_admin` | `auth_admin` | `auth_admin` | Evet (`pkcheck --allow-user-interaction`) |
| `io.github.ProjectRoASD.rocontrol.manage-drivers` | `pkexec /usr/libexec/ro-control-helper` üzerinden sürücü/DNF/akmods/dracut işlemleri | `auth_admin` | `auth_admin` | `auth_admin_keep` | Evet (`pkexec`, `allow_gui` **yoktur**) |
| `io.github.ProjectRoASD.rocontrol.system-reboot` | Sürücü işlemi sonrası kontrollü sistem yeniden başlatma (`systemctl reboot`) | `auth_admin` | `auth_admin` | `auth_admin` | Evet (her seferinde `auth_admin`) |

---

## 4. D-Bus ve Yardımcı Araç Yetkilendirme Matrisi

### 4.1 `io.github.ProjectRoASD.rocontrol.Control1` (Sistem Veri Yolu — Birincil Sözleşme)

| D-Bus Yöntemi / Sinyali | Polkit Eylemi | Etkileşim | Girdi ve Hedef Doğrulaması | Denetim Kaydı (`AuditRecord`) | Kalıcılık (`PolicyStore`) |
|---|---|---|---|---|---|
| `GetFanCapabilities(deviceId)` | `read-status` | Hayır | `isValidDeviceTarget(deviceId)` | Yalnızca yetki reddinde (`unauthorized`) | Yok |
| `GetFanStatus(deviceId)` | `read-status` | Hayır | `isValidDeviceTarget(deviceId)` | Yalnızca yetki reddinde (`unauthorized`) | Yok |
| `SetFanMode(deviceId, mode)` | `manage-fan` | Evet | Geçerli mod kümesi (`auto`, `silent`, `balanced`, `performance`, `manual`, `custom`), birincil hedef, taze GPU sıcaklığı (`auto` hariç), `safetyOverrideActive == false`, hedef kilidi | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `SetFanSpeed(deviceId, percent)` | `manage-fan` | Evet | `0 <= percent <= 100`, birincil kontrol hedefi, taze GPU sıcaklığı, `safetyOverrideActive == false`, hedef kilidi | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `SetFanCurve(deviceId, curveJson)` | `manage-fan` | Evet | Birincil kontrol hedefi, UTF-8 boyut `<= 16384` bayt, geçerli JSON dizisi, `2..8` nokta (`20..100 °C`, `0..100%`) | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `ApplyFanCurvePreset(deviceId, preset)` | `manage-fan` | Evet | Birincil kontrol hedefi, `FanController::isValidCurvePresetName(preset)` izin listesi (bilinmeyen adlar reddedilir) | Başarı, yetki reddi ve güvenli doğrulama ayrıntısı | `FanControl*` (`policy.conf`) |
| `ResetFanCurve(deviceId)` | `manage-fan` | Evet | Birincil kontrol hedefi ve `controlSupported()` | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `SetFanSmoothing(deviceId, en, up, down, hyst)` | `manage-fan` | Evet | Birincil kontrol hedefi, `0 <= up,down <= 100`, `-1 <= hyst <= 15` | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `SetThermalThreshold(deviceId, tempC)` | `manage-fan` | Evet | Birincil kontrol hedefi, `50 <= tempC <= 105` (donanım `tlimit` varsa üstten sınırlanır) | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `ResetFanToAuto(deviceId)` | `manage-fan` | Evet | `SetFanMode(deviceId, "auto")` ile aynı doğrulama | Başarı, yetki reddi ve işleyicide kaydedilen hata | `FanControl*` (`policy.conf`) |
| `GetPowerStatus(deviceId)` | `read-status` | Hayır | `m_power->isValidDeviceTarget(deviceId)` | Yalnızca yetki reddinde (`unauthorized`) | Yok |
| `SetPowerLimit(deviceId, watts)` | `manage-power` | Evet | `std::isfinite(watts)` (`NaN`/`Inf` reddi), `0.0 < watts <= 2000.0`, donanım min/maks sınırları, hedef kilidi | Başarı, yetki reddi ve işleyicide kaydedilen hata | `Power` (`policy.conf`) |
| `SetPowerPreset(deviceId, preset)` | `manage-power` | Evet | `eco`, `balanced`, `performance`, `custom` izin listesi + geri okuma doğrulaması | Başarı, yetki reddi ve güvenli doğrulama ayrıntısı | `Power` (`policy.conf`) |
| `SetPersistenceMode(deviceId, enabled)` | `manage-power` | Evet | Geçerli güç hedefi, `0`/`1` bayrağı | Başarı, yetki reddi ve işleyicide kaydedilen hata | `Power` (`policy.conf`) |
| `SetClockOffsets(deviceId, core, mem)` | `manage-power` | Evet | Geçerli güç hedefi, `minCore..maxCore` ve `minMem..maxMem` sınırları, `controlSupported()` | Başarı, yetki reddi ve işleyicide kaydedilen hata | `Power` (`policy.conf`) |
| `GetAuditLog(limit)` | `read-audit` | Evet | `limit` pozitifse en çok 200, aksi halde varsayılan 50 | Yetki reddinde `unauthorized` kaydı | Yok |
| `Signal: FanStateChanged` | Veri yolu yayını | — | Yalnızca genel fan durum özeti (hassas süreç/denetim verisi içermez) | — | — |
| `Signal: PowerStateChanged` | Veri yolu yayını | — | Yalnızca genel güç durum özeti | — | — |
| `Signal: ThermalAlert` | Veri yolu yayını | — | Kaynak, sıcaklık ve eşik özeti | — | — |
| `Signal: AuditEvent` | **Devre dışı + `root` D-Bus kısıtı** | — | Kod tarafında D-Bus üzerinden yayınlanmaz. Ek savunma olarak `io.github.ProjectRoASD.rocontrol.conf` alıcıyı `root` ile sınırlar | — | — |

### 4.2 Uyumluluk Arayüzü (`io.github.ProjectRoASD.rocontrol`) — Sistem Veri Yolu vs. Oturum Köprüsü

| Yöntem | Sistem Veri Yolu (`ro-control.service`) | Kullanıcı Oturumu Köprüsü (`--session-bridge`) |
|---|---|---|
| `GetTelemetry()`, `GetThermalStatus()`, `GetFanModes()` | `read-status` (`flags = 0`) ile doğrulanır | Yalnızca aynı UID (`callerUid == geteuid()`) için `ControlClient` üzerinden salt okunur sunulur |
| `GetGpuHealth()`, `GetGpuDevices()` | `read-status` (`flags = 0`) | Sunulmaz |
| `GetGpuProcesses()` | `read-processes` (`auth_admin_keep`) zorunlu | Sunulmaz |
| `SelectGpu(index)` | `manage-fan` + canlı GPU UUID doğrulaması + yeniden doğrulama | Sunulmaz / reddedilir |
| `SetFanMode`, `CycleFanMode`, `ApplyFanCurvePreset`, `SetFanSpeed`, `SetFanSmoothing`, `SetPowerLimit`, `SetPersistenceMode`, `SetClockOffsets` | İlgili `manage-fan` veya `manage-power` Polkit eylemi + `Control1` işleyicileri + `PolicyStore` kalıcılığı | **Kesin Red (`org.freedesktop.DBus.Error.AccessDenied`):** Oturum köprüsü hiçbir yazma çağrısını yürütmez veya yönlendirmez |

### 4.3 `/usr/libexec/ro-control-helper` İzin Listesi ve İkinci Aşama Kategori Doğrulaması

`ro-control-helper`, `pkexec` giriş kapısında `manage-drivers` politikasıyla başlatılır. Sürücü kategorisi dışındaki alt komutlar çalıştırılmadan önce `enforce_category_policy` içinde `pkcheck --action-id <kategori_politikası> --process <pid,starttime,uid> --allow-user-interaction` ile kendi kategorisine ait Polkit eylemini ayrıca doğrular:

| Alt Komut Grubu | İzin Verilen Sabit Alt Komutlar | Ek Polkit Kategorisi (`pkcheck`) | Kilit ve Girdi Korumaları |
|---|---|---|---|
| Salt okunur sorgular | `auth-check`, `dnf-version` | Doğrudan çalıştırılabilir (salt okunur) | Sabit sorgu ve yürütülebilir dosya |
| DNF & NVIDIA sürücü işlemleri | `dnf-clean-all`, `dnf-install`, `dnf-remove`, `dnf-update`, `nvidia-enable-rpmfusion`, `nvidia-install-proprietary`, `nvidia-install-open`, `nvidia-update-driver`, `nvidia-install-wayland-support`, `nvidia-remove-driver`, `nvidia-deep-clean`, `nvidia-build-akmods`, `nvidia-rebuild-initramfs`, `nvidia-configure-boot-args` | `manage-drivers` (`pkexec` tarafından doğrulanır) | `/run/lock/ro-control/driver-transaction.lock` (`UID 0` sahipliği + normal dosya ve yol denetimi + `flock -n`), sabit NVIDIA paket izin listesi, çekirdek sürüm doğrulaması |
| Fan / Xorg Coolbits | `nvidia-enable-coolbits` | `manage-fan` | Sabit Coolbits ayarı ve hedef `/etc/X11/xorg.conf.d/90-nvidia-coolbits.conf` |
| Güç yönetimi | `gpu-set-power-limit`, `gpu-set-persistence-mode`, `power-set-tuned-profile` | `manage-power` | GPU indeksi (`0..63`), watt (`1..2000`), kalıcılık (`0`/`1`), `tuned` profili (`powersave`, `balanced`, `throughput-performance) |
| Süreç yönetimi | `process-signal`, `process-renice` | `manage-processes` | `PID > 1`, sinyal `{1, 2, 9, 15, 18, 19}`, nice `-20..19`, `/proc/<pid>/stat` `starttime` eşleşmesi |
| Sistem yaşam döngüsü | `system-reboot`, `system-reboot-firmware` | `system-reboot` | Sabit yeniden başlatma veya firmware isteği. Serbest argüman yok |

---

## 5. Sentinel ve Ekosistem Güvenlik Sınırları

### 5.1 Sentinel Yetki Modeli Sınırları
- **Sınırsız Erişim Yasağı:** Sentinel istemcisi (`SentinelClient`) yalnızca oturum kullanıcısına ait (`SO_PEERCRED` `uid == geteuid()`), erişimi kısıtlı dizindeki yerel Unix soketine bağlanır. `root` dahil farklı bir UID tarafından açılan soketleri reddeder.
- **Doğrudan İşlem Yasağı:** AI modeli veya Sentinel yanıtları hiçbir zaman doğrudan kabuk komutuna, `ro-control-helper` çağrısına veya `Control1` mutasyonuna dönüştürülmez.
- **Okuma ve Değiştirme Ayrımı:** Tanılama/telemetri okuma ile sistem değişikliği yetkileri tamamen ayrıdır. gelecekteki olası öneri akışlarında dahi her değişiklik işlemi açık kullanıcı onayı ve kendi Polkit eylemi (`manage-fan`, `manage-power`, `manage-drivers` vb.) üzerinden geçmek zorundadır.
- **Bağımsız Termal Koruma:** `HealthGuard` ve `FanController` termal güvenlik kilidi (`%100` acil soğutma ve donanım `auto` geri dönüşü), Sentinel bağlantısından ve AI çalışma zamanlarından tamamen bağımsız olarak sistem servisinde çalışır.

### 5.2 RO-Repo Arşivlenmesi, Ro-Infrastructure ve RO Store Sınırları
- **Kavramsal Ayrım:** **RO-Repo kaynak kod deposu** (GitHub üzerindeki yayın/doğrulama araçları deposu. arşivlenerek geliştirmenin **Ro-Infrastructure** çatısı altında sürdürülmesi planlanmaktadır) ile son kullanıcı sistemlerindeki **RPM paket deposu kanalları** (`/etc/yum.repos.d/*.repo` içindeki depo kimlikleri ve GPG imzalı `repomd.xml` üstverisi) birbirinden ayrı kavramlardır.
- **Yerel Servis Varsayımı Yok:** `Ro-Infrastructure` planlanan derleme, imzalama ve dağıtım altyapısının kapsamıdır. Gerçek `Ro-Infrastructure` entegrasyonu `ROC-INT-001` kapsamındadır.
- **RPM Depo Kimlikleri ve Paket Güvenliği:** Mevcut RPM depo kimlikleri doğrulama yapılmadan kaldırılmaz. `RepoMetadataParser` `/etc/yum.repos.d` dosyalarını yalnızca salt okunur olarak inceler ve `gpgcheck` / `repo_gpgcheck` / HTTPS durumunu raporlar.
- **RO Store Sorumluluk Sınırı:** Paket kurulumu, güncelleme ve depo güvenliği doğrulaması RO Store / DNF katmanının sorumluluğundadır. ro-Control içindeki `RoStoreClient` yalnızca `launch_app_only` sözleşmesiyle ayrıcalıksız masaüstü başlatıcısı olarak çalışır.

## 6. İşlem ve yetki ömrü

- D-Bus çağrısı benzersiz bağlantı adıyla Polkit'e bağlanır. İstemci kaybı ve süre sonu, yürütülmemiş isteği iptal eder. `Control1` ve uyumluluk imzaları korunur. Fan/güç ayarlamalarında yetki yanıtı geldiğinde bilinen hedef değişikliği isteği geçersiz kılar. `SelectGpu` ayrı olarak canlı UUID envanterini ve çağıranı yeniden doğrular. Bu denetim, işletim sisteminin henüz duyurmadığı aygıt değişimini kapsamaz.
- Yardımcı araç, ilk `pkexec` kapısından sonra gerekli kategoriyi aracı başlatan üst sürecin PID, başlangıç zamanı ve `PKEXEC_UID` üçlüsüyle doğrular. Eksik kimlik, kategori sorgusu veya komut yürütümü gerçekleşmeden reddedilir. [Polkit pkexec kaynak kodu](https://github.com/polkit-org/polkit/blob/main/src/programs/pkexec.c)
- `auth_admin_keep` eylem düzeyinde yeniden kullanılabilir. Her istek yine aynı eylem için sorgulanır ve hedef doğrulamasından geçer. Yetki sonrası başlatılmış bir dış işlem için geriye dönük iptal garantisi yoktur.
- Sistem güç profili, parlaklık, depolama ve systemd işlemleri ilgili servislerin yetki sınırında yürütülür. Beklenen son durum veya alınabilen geri okuma doğrulanır. systemd işi için D-Bus isteğinin alınması ve job sonucu farklı durumlardır.
- `PrepareForSleep` aboneliği `org.freedesktop.login1` sistem veri yolu sahibine bağlıdır. Uyanma GPU örnek neslini ve önbellekleri geçersizleştirir. Daemon başlangıcı GPU termal monitörünü 250 ms periyoda ayarlar. Bu zamanlayıcı GUI ve Sentinel yaşam döngüsünden bağımsızdır. Kodun Qt olay döngüsü ve sağlayıcı yürütüm süresine bağımlılığı sürer.
- `GetAuditLog` en çok 200 geçici kaydı tutar. UTC zaman, D-Bus istemci adı, eylem, hedef ve sonuç döner. Geçersiz hedefler etiketlenir ve depolama hatasının dosya yolu denetim kaydına yazılmaz. systemd ve dış sağlayıcı oturum kayıtları kendi servislerinin sorumluluğundadır.
