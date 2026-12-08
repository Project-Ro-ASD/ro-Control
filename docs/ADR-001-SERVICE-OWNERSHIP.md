# ADR-001: Sistem Servisi Sahipliği ve Yetki Sınırı

**Durum:** Kabul edildi (1. Aşama temel kararı)  
**Tarih:** 2026-12-06  
**İlgili belge:** [1. Aşama Başlangıç Kaydı](PHASE-1-BASELINE.md)

---

## 1. Bileşen Sorumluluk Dağılımı

| Bileşen | Sorumluluk |
| --- | --- |
| **Sistem servisi** (`ro-control --daemon` / `ro-control.service`) | Fan ve GPU güç ayarlarının **tek yazma sahibi**. Kalıcı makine politikasını (`/var/lib/ro-control/policy.conf` veya `RO_CONTROL_POLICY_FILE`) yönetir, sıcaklık örnekleyicilerini ve termal güvenlik politikasını yürütür, D-Bus çağıran kimliğini Polkit üzerinden doğrular, cihaz/parametre doğrulaması yapar, donanım yazma işlemlerini cihaz başına sıralar, sonucu donanımdan geri okur ve işlem kaydı tutar. |
| **Grafik arayüzü** (`ro-control`) | Sistem servisinden durumu okur, kullanıcı girdisini toplar, istek sürerken durumu gösterir ve doğrulanmış sonucu ekrana yazar. Tema, dil, gezinme ve yenileme tercihlerini kullanıcı kapsamında (`XDG_CONFIG_HOME`) tutar. Donanıma doğrudan yazmaz; kendi `FanController` / `PowerController` yazma döngüsünü çalıştırmaz. |
| **CLI** (`ro-control fan ...`, `ro-control power ...`) | Aynı işlemleri sistem servisi istemcisi üzerinden çağırır. Mevcut komutları, JSON sözleşmesini ve çıkış kodlarını korur (`0` başarı, `1` çalışma/yetki/servis hatası, `2` geçersiz CLI kullanımı). Donanıma doğrudan yazmaz. |
| **Oturum bileşeni** (GUI tepsisi / `ro-control-user.service`) | Masaüstü bildirimleri (`HealthGuard` uyarıları) ile kullanıcı oturumuna özgü entegrasyonları yürütür. Geçiş süresince mevcut oturum D-Bus çağrılarını (`io.github.ProjectRoASD.rocontrol`) sistem servisine ileten uyumluluk köprüsü olarak çalışır. |

---

## 2. Sistem D-Bus, Arayüz Sürümü ve Servis Birimi İlişkisi

- **Sistem D-Bus adı:** `io.github.ProjectRoASD.rocontrol` (sistem veriyolu). Testler, sistem bağlantısı için özel bir D-Bus adresi kullanır. Oturum veriyolundaki Control1 çağrıları Polkit yetkisi alamaz.
- **Nesne yolu:** `/io/github/ProjectRoASD/rocontrol`
- **Sürümlenmiş kontrol arayüzü:** `io.github.ProjectRoASD.rocontrol.Control1`
  - Yapılandırılmış JSON yanıtları, kararlı cihaz kimlikleri (`deviceId`), işlem sonucu kodları (`ok`, `unauthorized`, `invalid_argument`, `invalid_target`, `unsupported`, `thermal_override_active`, `busy`, `provider_error`, `service_unavailable`), istenen (`requested*`) ve uygulanan (`applied*`) durum ayrımı, örnek kullanılabilirliği (`sampleAvailable`).
  - Sinyaller: `FanStateChanged(QString deviceId, QString stateJson)`, `PowerStateChanged(QString deviceId, QString stateJson)`, `ThermalAlert(QString source, int temperatureC, int thresholdC)`, `AuditEvent(QString eventJson)`.
- **Uyumluluk arayüzü:** `io.github.ProjectRoASD.rocontrol` (mevcut 15 yöntem ve 2 sinyal korunur; yazma yöntemleri dahili olarak `Control1` yetki ve doğrulama hattından geçer).
- **Systemd birimleri:**
  - `data/systemd/ro-control.service.in`: Sistem birimi (`Type=dbus`, `BusName=io.github.ProjectRoASD.rocontrol`), `ExecStart=@CMAKE_INSTALL_FULL_BINDIR@/ro-control --daemon --system`. D-Bus nesne/ad kaydı başarısız olursa anlaşılır hata mesajıyla sıfır dışı çıkış kodu (`1`) vererek sonlanır.
  - `data/dbus/io.github.ProjectRoASD.rocontrol.conf`: Sistem D-Bus politika dosyası (`root` adın sahibi, yerel kullanıcılar `Control1` ve uyumluluk arayüzlerini çağırabilir; yazma yetkisi servis içinde Polkit ile denetlenir).
  - `data/systemd/ro-control-user.service.in`: Kullanıcı oturumunda yalnızca masaüstü bildirimleri ve geriye dönük uyumlu oturum D-Bus yönlendiricisi olarak çalışır (`--session-bridge`), donanım denetleyicisi başlatmaz. Geçiş süresi 1.x serisi boyunca korunur, 2.0'da kaldırılır.

---

### D-Bus çağıran kimliği ve GPU seçimi

Adaptörler Qt tarafından dışa açılan servis nesnesinde kurulan çağrı bağlamını kullanır. Ortak işlem işleyicilerine bu bağlamdan alınan benzersiz gönderen adı ve D-Bus bağlantısı iletilir. Yetkilendirici sistem veriyolunu ve gönderenin veriyolu kimlik bilgilerini doğrular. Yetki kararı alınamadığında işlem reddedilir. Audit kaydı aynı çağrı bağlamından oluşturulur. Yetkili termal koruma yolu D-Bus işleyicilerinden bağımsız olarak doğrudan `FanController` üzerinden çalışır.

Legacy `SelectGpu(int) → bool`, paylaşılan izleme hedefini değiştirdiği ve seçili GPU'nun sıcaklığı fan ve termal koruma girdilerini etkilediği için `manage-fan` gerektirir. Qt D-Bus gecikmeli yanıtı kullanır. Gönderenin kimlik sorgusu, Polkit çağrısı ve son gönderen kontrolü asenkrondur. Yetki verildikten sonra envanter, termal örnekleme işçisinden ayrı bir Qt iş parçacığı havuzunda okunur. Servis aynı anda tek seçim isteği kabul eder. Bağlantısı kapanan veya 30 saniyelik süresi dolan istek sonlandırılır. Yetkilendirme sürüyorsa Polkit iptal kimliği gönderilir. Geç gelen yanıtlar güncel isteği etkileyemez.

İndeks başvuru anında önbellekteki NVIDIA UUID'sine çözülür. Yetkilendirmeden sonra indeks–UUID eşleşmesi yeniden doğrulanır. GPU telemetrisi indeksi, UUID'yi ve metrikleri aynı sağlayıcı satırından alır. Tekrarlanan indeks, UUID veya PCI adresi sağlayıcı yanıtını geçersiz kılar. Bir seçim değiştiğinde önceki örnekleme nesli atılır. GPU yeniden numaralandırılırsa görünen indeks UUID'ye göre güncellenir. GPU kaybolursa veya sıcaklık geçersizse fan ve HealthGuard son doğrulanmış termal girdilerini korur. UUID ile eşleşmeyen sensör verisi, seçilen NVIDIA GPU'nun sıcaklığı olarak kullanılamaz. GUI'nin GPU görüntüleme seçimi yerel izleyicide kalır.

Seçim kaydı, QSettings konumunun yanındaki `.gpu-selection` dosyasına UUID ve son görülen indeks olarak atomik kaydedilir. Mevcut `gpu/selectedIndex` değeri ilk geçişte doğrulanan bir başlangıç ipucudur. Başarılı kayıttan sonra çalışma zamanı seçimi yayımlanır. Kayıt başarısızlığı `false` döndürür ve audit ayrıntısı kaydedilir. Donanım sorguları tamamlandıktan sonraki dosya commit'i, kayıt ve yayın arasına başka bir seçim veya iptal callback'i girmemesi için servis iş parçacığında yapılır.

Sistem servisi oturum köprüsünden gelen çağrıları köprünün sistem D-Bus kimliğiyle yetkilendirir. Oturum istemcisinin özgün kimliği bu çağrıda taşınmaz. Köprünün geçici Polkit yetkileri veya yerel politika izinleri dolayısıyla bir oturum istemcisinin erişimi diğerinden ayrı değerlendirilemez.

---

## 3. Oturum Bağımlı Donanım Yolları

- **Linux `hwmon` (`/sys/class/hwmon`) ve `nvidia-smi` (güç limiti, kalıcılık modu):** Root yetkili sistem servisi tarafından oturumdan bağımsız olarak doğrudan okunur ve yazılır.
- **NVIDIA `nvidia-settings` (NV-CONTROL fan ve saat ofsetleri):** X11 `DISPLAY` ve `XAUTHORITY` gerektiren oturum bağımlı bir yoldur.
  - **Karar:** Politika kararının tek sahibi yine sistem servisidir.
  - Sistem servisi kendi bağlamında `hwmon` / `nvidia-smi` üzerinden doğrudan kontrol sağlar.
  - NV-CONTROL yalnızca etkin bir grafik oturumu ve Coolbits mevcutsa kullanılabilir; sistem servisinde `DISPLAY` yoksa bu kabiliyet açıkça `session_required` / `telemetry_only` olarak raporlanır, sessizce başarısız olmaz. Oturum köprüsü yalnızca sistem servisinin verdiği doğrulanmış politika kararını iletebilir; istemci kendi başına politika kararı veremez.

---

## 4. `HealthGuard` ve `FanController` Öncelik İlişkisi (Ürün Kararı)

- **Öncelik kuralı:** Termal güvenlik koruması (`safetyOverrideActive == true`, yani `gpuTemperatureC >= thermalThresholdC` veya `HealthGuard` kritik sıcaklık durumu) **her zaman** kullanıcı fan modu ve manuel hız isteklerinin üzerindedir.
- **Ürün kararı (Reddetme + Açık Bildirim):**
  - Termal koruma etkin olduğunda donanım fanı `%100` hızda kilitli tutulur.
  - Bu sırada gelen fan modu veya manuel hız değiştirme istekleri **reddedilir** ve yapılandırılmış `thermal_override_active` sonuç kodu döndürülür (donanım durumu ve güvenlik kilidi değişmez).
  - Termal koruma yalnızca sıcaklık `thermalThresholdC - 5°C` (toparlanma payı) altına indiğinde otomatik olarak sona erer ve kayıtlı politika yeniden uygulanır.
  - GUI ve CLI durum yanıtlarında `safetyOverrideActive`, `effectiveMode` (`"safety_override"`), `configuredMode` (kayıtlı politika), `gpuTemperatureC` ve `thermalThresholdC` alanlarını birlikte gösterir.

---

## 5. Servis Erişilemiyorken Davranış

- Sistem servisine ulaşılamadığında (`org.freedesktop.DBus.Error.ServiceUnknown`, `NoReply`, bağlantı yok):
  - **Durum sorguları ve ayar değişiklikleri** istemcide `service_unavailable` hatası döndürür.
  - GUI belirgin bir "Servis erişilemiyor" durumu gösterir ve kontrol düğmelerini devre dışı bırakır.
  - CLI `stderr`'a açık bir servis erişilemiyor hatası yazar ve çıkış kodu `1` ile döner (JSON modunda da durum/hata tutarlıdır).
  - **Doğrudan donanıma yazan ikinci bir geri dönüş (fallback) yolu kesinlikle açılmaz.** Bu, tek yazma sahipliği garantisini korur.

---

## 6. Karar Matrisi

| Senaryo | Kararı Veren Süreç | Beklenen Davranış |
| --- | --- | --- |
| **İki kullanıcı aynı cihazı açtığında** | Sistem servisi | Her iki GUI/CLI aynı sistem servisine bağlanır. Yazma istekleri cihaz başına sıraya alınır ve her çağıranın D-Bus benzersiz adı Polkit ile ayrı doğrulanır. Sonuçlar sinyallerle her iki istemciye yansır. |
| **GUI kapandığında** | Sistem servisi | Makine fan/güç politikası ve termal güvenlik koruması sistem servisinde kesintisiz devam eder. GUI kapanırken donanımı sıfırlamaz (`auto`'ya çekmez). |
| **Servis yeniden başladığında** | Sistem servisi | Kalıcı makine politikasını (`/var/lib/ro-control/policy.conf`) yükler, donanımı yeniden tarar, kararlı cihaz kimliklerini eşler ve politikayı uygular. İstemciler D-Bus `serviceRegistered` / bağlantı yenilemesiyle güncel durumu okur. |
| **Termal koruma devreye girdiğinde** | Sistem servisi (`FanController` + `HealthGuard`) | Donanım `%100` hıza zorlanır, `ThermalAlert` ve `FanStateChanged` sinyalleri yayınlanır. Kullanıcı değişiklik istekleri `thermal_override_active` koduyla reddedilir; GUI ve CLI etkin korumayı gösterir. |
| **İkinci daemon örneği başlatıldığında** | Sistem servisi | D-Bus adı zaten alınmış olduğu için ikinci örnek donanıma dokunmadan anlaşılır hata mesajı ve çıkış kodu `1` ile hemen sonlanır. |
