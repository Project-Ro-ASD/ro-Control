# ROC-PWR-001 Güç ve termal yönetim mimarisi

## Bileşen denetimi

| Bileşen | Veri ve sorumluluk | İşlem yetkisi, sınır ve hata davranışı |
| --- | --- | --- |
| PowerController | PowerProfiles anlık durumu, ro-Control yerel preset seçimi, mevcut NVIDIA güç telemetrisi ve limitleri. GUI örneği ControlClient vekili. | Profil yalnızca sağlayıcı API’si üzerinden değiştirilir. GPU limiti, persistence mode ve saat ofseti ayrı mevcut işlemlerdir. Açık limit isteği mevcut yetki ve hedef kontrollerine tabidir. Eski NVIDIA indeks ve geri okuma borcu P1 olarak izlenir. |
| FanController | hwmon RPM/PWM, NVIDIA ve mevcut OEM yolları, fan kimliği, otomatik/manuel mod, eğri, rampalar ve histerezis. | Mevcut hedef, yetki ve geri okuma sözleşmesi. Geçersiz GPU sıcaklığında manuel komut üretme durur, yürürlükteki manuel ayar için otomatik moda dönüş denenir. Okuma/yazma uyumsuzluğu hata olarak kalır. |
| HealthGuard | CPU sıcaklığı ve GPU kimliğine bağlı geçerli termal ölçüm, eşik ve güvenlik olayları. | Güvenlik müdahalesi mevcut FanController bağlantısından yürür. Profil seçimi, kullanıcı uyarı tercihleri ve teşhis görünümü bu korumanın ayarlarını değiştirmez. |
| GpuMonitor | NVIDIA sağlayıcısı, DRM/sysfs ve hwmon. Birden fazla kart, UUID/PCI, telemetri geçerliliği, zaman ve nesil. | Ölçüm ve seçim kanıtı. Askıda, eksik veya değişen aygıt için doğrulama düşer. GPU frekansı tek başına termal kısıtlama kanıtı vermez. |
| CpuMonitor | procfs, cpufreq politika/topoloji, hwmon/thermal ve varsa powercap enerji alanları. | Ölçüm. Sayaç farkı ve örnek süresiyle paket gücü tahmin edilir. Geçersiz sayaç, eksik topoloji veya politika bilgisi eksik kanıt olarak kalır. |
| HardwareProbe ve ProviderRegistry | PCI/DRM, DMI, sysfs bağları, modüller, araçlar ve sağlayıcının kabiliyet/kanıt düzeyi. | Salt okunur keşif. Donanım kimliği, sürücü bağı, telemetri, kontrol kabiliyeti ve fiziksel doğrulama bağımsız tutulur. |
| OEM Device Center | DMI model eşleşmesi, mevcut ASUS sağlayıcısı, sysfs ve sağlayıcı D-Bus özellikleri. | Ürün ve özellik başına doğrulama. Şarj eşiği ve fan özellikleri OEM kanıtı ve mevcut kullanıcı yetkisiyle sınırlı. |
| Desktop Controls ve DeviceManagement | logind/backlight, masaüstü ses sağlayıcısı, PowerProfiles ve okunabilir power_supply/hwmon gözlemleri. | Masaüstü altında ilgili sistem servisi kendi yetkilendirmesini uygular. Sağlayıcı zaman aşımı, readback hatası ve eksik telemetri ayrı durumlar. |
| ControlClient ve Control1 | Sürümlü D-Bus vekili, mevcut durum JSON’u ve yapılandırılmış işlem sonucu. Legacy köprü korunur. | Kontrollere mevcut Polkit eylemi gerekir. Bağlantı kaybı hedefi geçersizleştirir. Profil işlemi mevcut arayüzden gecikmeli yanıt verir. |
| PolkitAuthorizer ve PolicyStore | D-Bus çağıran kimliği, yetki, hedef nesli, makine politika ayarları. | Yetki reddi taşıma öncesi kesilir. Politika yazımı mevcut tek sıralı işçi ve atomik dosya doğrulamasından geçer. |
| DiagnosticsCenter | Geçerlilik, süre, nesil, önem, olay geçmişi ve gizlilik süzgeci. | PowerProfiles için sağlayıcı erişimi, seçenek sayısı ve doğrulanamayan geri okuma toplu kanıt olarak işlenir. Sahip adı, ham hata ve kullanıcı talebi dışa aktarılmaz. |
| Power görünümü | `SystemPage.qml` içindeki Power bölümü. Profiller, bileşen gücü, bataryalar ve hwmon. Monitor ve tepsi doğrulanmış profili izler. | Sağlayıcının sunduğu seçenekleri gösterir. Fan ve OEM denetimleri kendi sayfalarında kendi yetkilerine tabi. Geri okuma ve geri dönüş uyarıları metinseldir. |
| systemd üniteleri | Sistem servisi `Type=dbus`, `Restart=on-failure`, 3 s yeniden başlatma gecikmesi. Kullanıcı birimi grafik oturuma bağlı köprü, `Type=simple` ve 5 s yeniden başlatma gecikmesi. | SIGTERM Qt kapanışına iletilir. Servis kaybı, kill veya olay döngüsü stall için fiziksel otomatik moda dönme kanıtı gerekir. |

Linux arayüzleri ve ürün kapsamı için [sağlayıcı matrisi](ROC-PWR-001-COMPATIBILITY.md). Mevcut ayrıcalık ve hedef kontrolleri için [ROC-SEC-001](ROC-SEC-001-SECURITY-ARCHITECTURE.md).

## Ortak veri sözleşmesi

| Alan | Kaynak ve anlam |
| --- | --- |
| Donanım kimliği ve fiziksel doğrulama | ProviderRegistry, HardwareProbe, ilgili GPU veya fan hedefi. Sistem profili makine geneli bir sağlayıcı eylemidir. Fiziksel kabul mevcut cihaz kanıtından ayrı tutulur. |
| Sağlayıcı kimliği | Profil gözleminde `providerId` ve Control1’de `systemPowerProvider`. Benzersiz D-Bus bağlantı adı işlem sırasında bellekte tutulur. |
| Ölçüm ve kontrol kabiliyeti | `providerAvailable`, `profiles` ve `selectableSystemPresets`. Telemetri kabiliyeti kaynak bazında, ayrı sözleşmede kalır. Profil listesi yalnız sağlayıcının ilan ettiği eylemleri içerir. |
| Geçerli sistem politikası | `ActiveProfile` alanından `activeProfile` ve `systemPowerProfile`. Önceki yerel `powerPreset` ayrı seçim kaydıdır. |
| Kullanıcı talebi ve sağlayıcı kabulü | `operation.requestedProfile`, `providerAccepted`. D-Bus yanıtını kaydeder. |
| Uygulanan profil ve geri okuma | `appliedProfile` ancak aynı sahibin geri okuması hedefle eşleşirse üretilir. `readback` eşleşme, uyuşmazlık, geçersizleşme ve erişilemezlik kanıtını taşır. İşlem belirsiz kalırsa yeni sahibin ayarıyla başarı kurulmaz. |
| Yetki, işlem ve kalıcılık | `authorization`, `result` ve sağlayıcıya ait `persistence`. Kullanıcı Control1 üzerinden geliyorsa ro-Control Polkit sonucu ayrı IPC katmanıdır. Yerel politika yazımı sonunda `policyPersistence` eklenir. |
| Güvenli dönüş | Geri dönüş doğrulanamadığında `rollback=unverified`. Aynı profile ikinci bir Set çağrısı ya da başka hedefe yazma üretilmez. |
| Ölçüm zamanı ve nesil | Power snapshot’ında `sampledAtUtcMs` ve `generation`, Control1’de `systemPowerProfileSampledAtUtcMs` ve `systemPowerProfileGeneration`. Teşhis profili 60 s sonra bayat sayar. Zaman ve nesil bir süreç içindeki gözlemi tanımlar. |

Profil keşfi modern D-Bus adını önce değerlendirir ve modern adın sahibi yoksa eski API’yi inceler. Bir sahip hatalı yanıt verdiğinde diğer ada yönlendirme yapılmaz. Ön inceleme `Profiles` ile destek kontrolü yapar. Yazma ve geri okuma başlangıç sahibinin benzersiz adına gider. IPC yetki kontrolünden sonra bu profil yolu donanıma özgü NVIDIA komutu çalıştırmaz. Arayüz çalışırken üçüncü taraf da profili değiştirebilir. Bu yüzden başarılı Set ve eşleşen geri okuma yalnız gözlem anı için doğrulamadır.

## Termal güvenlik ve yaşam döngüsü

- GPU termal hedefi 250 ms, fixture tavanı 375 ms ve D-Bus CTest sınırı 60 s. Profil D-Bus çağrıları daemon olay döngüsünden ayrı işçide yürür. Periyodik NVIDIA güç sorgusu da işçide yürür ve bir güç yazmasından önce başlayan sonuç daha sonra uygulanmaz.
- Daemon D-Bus isim sahibi değiştiğinde ve logind uyku/uyanma olaylarında profil gözlemini geçersiz kılar. Uyanış mevcut `handleSystemResume()` yolunu ve GPU ölçüm yenilemesini korur. İşlem uçuşta ise nesil değişimi gözlenen başarıyı geçersizleştirir. Dış servise teslim edilmiş bir işlem geri alınamaz.
- Batarya ve adaptör örnekleri sayfa açılışında ve açık yenilemede okunur. Adaptör, ayrı bataryalar ve çevre birimi filtreleri ayrı veridir. Eksik sensör veya batarya bilgisi kendi başına kritik arıza oluşturmaz. Bayat veri otomatik profil kararı üretmez.
- SIGTERM’de FanController yıkıcısı daha önce manuel yazma denenmişse mevcut otomatik kontrol dönüşünü dener. SIGKILL, güç kaybı veya olay döngüsü kilidinde yıkıcı çalışmayabilir. Yeniden başlatma gecikmesi ve tekrar keşif sırasında fiziksel ayarın ne olduğu model bazında doğrulanmalıdır.
- `WatchdogSec` ve `sd_notify` kullanılabilir servis liveness seçenekleridir. Mevcut ünite `WATCHDOG=1` beslemez. Sistem watchdog’u süreci sonlandırıp yeniden başlatabilir. Güvenli fiziksel dönüş için firmware/EC otomatik kontrolü, bağımsız kernel veya platform koruması ve model bazında arıza enjeksiyonu gerekir. Fiziksel fan ve güç riskleri P1 olarak açık. [systemd servis yaşam döngüsü](https://www.freedesktop.org/software/systemd/man/latest/systemd.service.html) · [logind D-Bus](https://www.freedesktop.org/software/systemd/man/latest/org.freedesktop.login1.html)

## Kalıcılık, kısmi sonuç ve güvenli dönüş

ROC-SEC-001’in kısmi sonuç örneğinde sağlayıcı ayarı uyguladıktan sonra yerel yazım başarısız olabilir. Control1 artık hata kodunun yanında varsa doğrulanmış `appliedValue`, `policyPersistence=failed` ve `rollback=unverified` taşır. Yerel politika yazımı dış sağlayıcının ayar deposunu doğrulamaz. Ayarın sürücü veya platform tarafından fiziksel olarak uygulandığını kanıtlamak ayrı bir adım gerektirir. Sağlayıcı güvenli koşullu geri dönüş sağlamadığında eski değeri tekrar yazmak sahip, hedef veya eşzamanlı politika değişikliklerini ihlal edebilir.

Doğrudan donanım limit işlemlerinin eski NVIDIA kontrol yolu ayrı kalır. Sağlayıcı komutu kabul ettikten sonra donanımın gerçekte ne uyguladığı ve aynı PCI/DRM/hwmon hedefinin devamlılığı P1 fiziksel kabul kapsamındadır. D-Bus sağlayıcısı ve Polkit kimlik kontrolleri bu açık fiziksel riski kapatmaz.

## Enerji ve politika

CPU paket gücü enerji sayacının farkı ve örnek aralığından türetilir. GPU watts ve batarya `power_now` sağlayıcının ölçümleridir. Batarya süre tahmini anlık hız ile enerjiye dayanır ve yük değişiminde kayabilir. Paket, GPU ve batarya ölçümleri farklı kapsam ve zamanlara sahiptir. Priz tüketimi, uzun dönem tasarruf yüzdesi veya batarya ömrü artışı için fiziksel AC ve batarya ölçümleri gerekir. Oyun ve AI otomasyonu ROC-PERF-001 ve ROC-AI-001 kapsamında kalır.
