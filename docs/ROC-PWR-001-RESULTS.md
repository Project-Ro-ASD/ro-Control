# ROC-PWR-001 Güç yönetimi, termal güvenlik ve enerji verimliliği

## 1–2. Git ve ROC-DRV-001 kapanışı

Başlangıç `feat/roc-drv-001-driver-firmware-management`, HEAD `1f8e5d8`. İndeks boştu. 15 izlenen ve altı yeni dosya ROC-DRV-001 raporu, uyumluluk matrisi, sürücü ve firmware kaynakları, bunların QML/teşhis bağlantıları ve testleriyle eşleşiyordu. `0f10d56` ROC-SEC-001, `83e5826` ROC-DIAG-001 ve `2d476ac` biçimlendirme geçmişte doğrulandı. ROC-DRV-001 kapsamı `3d9b25e` yerel commit’inde kapatıldı. Önceki kabul notları tarihsel kanıt olarak değerlendirildi. Bu oturumun yeniden çalıştırılan Release tabanı **PASS**, 30/30, 60,25 s. [ROC-DRV-001 sonuçları](ROC-DRV-001-RESULTS.md) · [ROC-DRV-001 matrisi](ROC-DRV-001-COMPATIBILITY.md)

Teslim dalı `feat/roc-pwr-001-power-thermal-management`, HEAD `3d9b25e`. ROC-PWR-001 değişiklikleri çalışma ağacında ve indeks boş. Uzak Git veya yayın işlemi yapılmadı. ROC-DRV-001’in fiziksel sürücü/firmware ve kurulu RPM kabulü **BLOCKED**.

## 3–7. Mimari, uygulama, sözleşme ve profiller

[Güç ve termal yönetim mimarisi](ROC-PWR-001-ARCHITECTURE.md) bileşenlerin veri kaynaklarını, yetkilerini, güvenlik sınırlarını ve hata davranışlarını içerir. [Sağlayıcı uyumluluk matrisi](ROC-PWR-001-COMPATIBILITY.md) Linux ve OEM sağlayıcılarını, profil eşlemelerini ve doğrulama durumunu verir.

- **PASS**. Power ve Control1, modern ve uyumlu eski PowerProfiles uç noktaları için aynı profil işlemini kullanır. Sağlayıcı adı, desteklenen seçenekler, istenen profil, kabul, geri okuma, uygulanan profil ve yerel politika yazımı ayrı veridir. Benzersiz D-Bus sahibi esas alınır. Belirsiz, ayrılmış veya yenilenmiş sahibin geri okuması başarı üretmez.
- **PASS**. Profil seçimi artık GPU güç limiti üretmez. Power Saver, Balanced ve Performance için sağlayıcının ilan ettiği seçenek geçerlidir. Quiet yalnız açıkça sunulduğunda Power sayfasında seçilebilir. System Default dış politikanın gözlemidir. Custom yerel tercih olarak kalır.
- **PASS**. Profil çağrısı, periyodik profil sorgusu ve periyodik NVIDIA güç telemetrisi daemon olay döngüsünden ayrıldı. Mevcut GPU/fan explicit değişiklik zinciri ayrı güvenlik değerlendirmesine tabidir.
- **BLOCKED**. Kurulu TuneD/tuned-ppd, PowerDevil, gerçek Polkit ajanı ve eşzamanlı harici politika çatışması. Native `tuned-adm` ve CLI yazma yolları ortak profil zincirinden çıkarıldı. Fedora için PPD uyumluluk köprüsü esas alınır. [Fedora platform değişikliği](https://fedoraproject.org/wiki/Changes/TunedAsTheDefaultPowerProfileManagementDaemon)

## 8–11. CPU, GPU, batarya, fan ve termal

- CPU mevcut cpufreq sürücüsü/politika/frekans/topoloji, governor, opsiyonel EPP ve powercap gözlemlerini kullanır. Paket gücü, enerji sayacı ve örnek aralığına bağlıdır. Fiziksel hibrit, çok soketli, Intel/AMD ve ARM64 çeşitlilik kabulü **BLOCKED**.
- GPU ölçümleri sağlayıcı, UUID/PCI/DRM hedefi, örnek geçerliliği ve zamanla ilişkilidir. Güç sınırı ve telemetri ayrı alanlar. Mevcut explicit NVIDIA işlemleri korunuyor. AMD/Intel ve sanal sağlayıcılarda yeni güç kontrolü yok. Gerçek hotplug ve askı kabulü **BLOCKED**.
- Batarya ve adaptör **PASS** fixture kapsamında. Uygun alanlar varsa tasarım enerjisi, tam şarj enerjisi ve mevcut enerji ayrı gelir. Sağlık, aynı birimdeki geçerli tam/tasarım oranına dayanır. Çoklu batarya, çevre birimi ve harici besleme ayrımı korunur. AC online/offline ve kaldırma ayrı fixture adımları. Şarj eşiği mevcut OEM alanına bağlı. Fiziksel AC geçişi ve şarj kontrolü **BLOCKED**.
- FanController, RPM/PWM, mod, eğri, histerezis ve mevcut geri okuma kanıtını kullanır. HealthGuard önceliği fixture üzerinden geçti. GPU sıcaklığı kaybolduğunda otomatik soğutmaya dönüş davranışı mevcut fixture kapsamındadır. Fiziksel kontrol **BLOCKED**.

## 12–17. Watchdog, kalıcılık, OEM, enerji, teşhis ve yetki

- Güç profili gecikmesi fixture’ı termal örnekleri izledi. Sağlayıcı kaybolunca aktif profil geçersizleşti. logind uyanış mevcut GPU yeniden örnekleme yolunu korur. Daemon’a SIGTERM gönderimi ve D-Bus bağlantı kaybı farklı testlerdir. Tam fiziksel hibernate, kill ve stall kabulü **BLOCKED**.
- Profil geri okuması başarıyla sonuçlanıp yerel politika kaydı başarısız olabilir. Fixture’da `appliedValue=power-saver`, `policyPersistence=failed`, `rollback=unverified` ve `provider_error` birlikte gözlendi. Aktif profil seçili geçmiş politikadan bağımsız kalır. Sağlayıcıya ikinci bir dönüş yazımı gönderilmez. **PASS**.
- ASUS ve model bazlı mevcut fan/şarj kabiliyetleri korunur. Lenovo, HP, Dell, MSI, Acer ve Framework kapsamı aday kernel bağı ile ölçülen kabiliyeti ayrı tutar. Her OEM için fiziksel kabul **BLOCKED**. [OEM ayrıntıları](ROC-PWR-001-COMPATIBILITY.md#oem-hedefleri)
- Power görünümü CPU paket gücü, GPU gücü ve batarya gücünü kendi kapsamlarıyla gösterir. Batarya süresi tahmini, AC tüketimi ve üretim enerji tasarrufu ayrı ölçüm konularıdır. Uzun dönem fiziksel enerji tasarrufu **NOT TESTED**.
- DiagnosticsCenter, mevcut şema ve gizlilik sözleşmesinde `power.profile` kanıtını aldı. Eksik kaynak normal bir kullanılabilirlik durumudur. Geri okuması doğrulanamayan bir işlem uyarı olarak görünür. Teşhis işleme yolu termal denetimden bağımsızdır. Teşhis gizleme güvenlik eylemini değiştirmez. **PASS**.
- `manage-power`, mevcut fan/yardımcı işlem ve hedef doğrulama sınırları korunur. Üretim Polkit ve SELinux **BLOCKED**. D-Bus sahibi değişimi ve güç örneği nesli profil sonucu ile ilişkilendirilir. GPU indeks/PCI TOCTOU, saat ve güç limiti geri okuması ve fiziksel dönüş güvenlik borcu açık kalır.

## 18–20. Otomasyon, performans ve yerelleştirme

| Doğrulama | Durum | Bu oturumun kanıtı |
| --- | --- | --- |
| Release CTest | PASS | 30/30, 60,76 s. D-Bus CTest 46,35 s. |
| Debug ASan/UBSan CTest | PASS | 30/30, 73,57 s. D-Bus CTest 52,84 s. ASan ve UBSan etkin. |
| QML %100 / %125 / %150 / %200 | PASS | Her ölçekte 43/43. DriverPage ek koşusu her ölçekte 3/3. |
| Driver Center / Diagnostics QtTest | PASS | 15/15 ve 20/20. |
| Python paketleme | PASS | 16/16. |
| Özel D-Bus güç/parlaklık fixture | PASS | Hem Release hem Debug 4/4. |
| Fiziksel donanım, gerçek NVIDIA ve kurulu RPM/Polkit | BLOCKED | CTest seçili gerçek sağlayıcı alt senaryolarını ortam bulunmadığı için atladı. |

İlk aday regresyon koşusundaki iki IPC yetki testi, sağlayıcı yokken zaman ve neslin ilerlemesine takıldı. Sağlayıcının bulunmadığı tekrar sorguları artık yeni profil ölçümü üretmiyor. Yukarıdaki sonuçlar düzeltme sonrasındaki tam koşulardan.

### Aynı oturumda performans

Fedora 45 ARM64, QEMU, Qt 6.11.2 ve 1280 × 800 yazılım çizimi. ROC-DRV-001 referans ikilisi, kod değişikliğinden önce kopyalanan ve başlangıç CTest koşusuyla ilişkili Release ikilisidir. Açılış ve boşta ölçüm üç dönüşümlü tekrar, boşta 3 s ısınma ve 7 s gözlem. Sayfa açılışı ve canlı telemetri tek koşu. QEMU değerleri üretim donanımının enerji tasarrufu ölçümü kapsamına girmez.

| Ölçüm | ROC-DRV-001 tabanı | ROC-PWR-001 adayı |
| --- | ---: | ---: |
| İlk kare, medyan ve aralık | 257 ms (256–268) | 258 ms (255–261) |
| Boşta CPU medyanı | %1,86 | %1,86 |
| Boşta RSS medyanı | 113,56 MiB | 114,54 MiB |
| Power sayfasının ilk karesi | 117 ms | 117 ms |
| Canlı telemetride CPU ve RSS | %2,00 · 119,43 MiB | %1,85 · 121,59 MiB |
| Canlı CPU örnekleri ve kareler | 19/20 geçerli · 81 kare · 20,0 s | 20/21 geçerli · 88 kare · 20,5 s |
| Daemon fixture örnekleme aralığı | 244,8–254,6 ms | 244,6–255,0 ms |
| GPU örnekleme tepe aralığı, termal fixture Release | 259/266/260 ms | 257/255/256 ms |
| Profil sağlayıcısı gecikmesinde termal tepe aralığı | NOT TESTED | 900 ms Set sırasında Release ve Debug 253 ms |
| 600 ms Polkit gecikmesinde olay döngüsü, Release | 15 ilerleme, 43 ms en uzun aralık | 15 ilerleme, 42 ms en uzun aralık |

- **PASS**. Kontrollü CPU yükünde aday GPU örnekleme tepe aralıkları normal/yetki/envanter için 256/256/256 ms. 600 ms Polkit gecikmesinde 15 ilerleme, en uzun olay aralığı 45 ms. 250 ms hedefi, 375 ms fixture eşiği ve 60 s D-Bus CTest zaman sınırı korundu.
- **PASS**. Her iki daemon ikilisi SIGTERM ile 0 döndü. Kopuş koşusunda istemci çevrimdışıyken CPU örnekleri sürdü. Aday bağlantıyı beşinci saniyedeki kontrol noktasında yeniden kurdu.
- **PASS**. Sahte PowerProfiles D-Bus `GetAll` sorgusu 20 ölçümde 0,091 ms medyan, 0,085–0,114 ms aralık. Bu sayı yerel fixture taşımasını kapsar. Gerçek sağlayıcı gecikmesi **NOT TESTED**.
- Kanıt günlükleri `build/roc-pwr-001/` altında. Başlangıç regresyonu `build/roc-drv-001/logs/pwr-baseline-release-ctest.log`. Önceki rapordaki 292 ms, %0,71 ve 113,88 MiB farklı oturumun kayıtlarıdır.

| Fixture veya VM senaryosu | Durum ve kanıt |
| --- | --- |
| Desteklenen ve desteklenmeyen profil | PASS. Ön inceleme `Profiles` dışında kalan isteği reddediyor. Sağlayıcı Power Saver’ı kabul edip geri okuyor. |
| İstek, sağlayıcı kabulü ve gerçek gözlem | PASS. Performance talebi fixture’da kabul edilse de profil değişmiyor. Uyuşmazlık ve eksik readback ayrı. |
| Yetkilendirme reddi ve sağlayıcı hatası | PASS. Sahte PowerProfiles AccessDenied ve Control1 Polkit reddi ayrı. Readback D-Bus hata yanıtı başarısız sonuç üretiyor. Gerçek Polkit ajanı BLOCKED. |
| Yerel politika kaydı ve doğrulanamayan geri dönüş | PASS. Dizinle engellenen politika dosyasında yazım hatası. Uygulanan profil ve kalıcılık sonucu ayrı. |
| AC, batarya, çoklu batarya ve eksik ölçüm | PASS. Sistem bataryası ve çevre birimi filtresi, AC online/offline/kaldırma ile sıfır ve eksik kapasite. Fiziksel batarya/adaptör hotplug BLOCKED. |
| Bayat sıcaklık ve güç, GPU ve sensör kaybı | PASS. GPU telemetri nesli, sıcaklık geçerliliği, fan güvenlik önceliği ve bayat teşhis kaydı. Fiziksel termal sensör arızası BLOCKED. |
| Harici sağlayıcı kaybı ve istemci değişikliği | PASS. Control1 sağlayıcı kaybı ve kullanıcı profil talebi. Başka bir D-Bus sahibinin tamamlanmamış işlem sırasında devralması NOT TESTED. |
| Uyku/uyanma, başlangıç ve daemon yaşam döngüsü | PASS. logind uyanış; daemon başlangıç, SIGTERM ve D-Bus kopma/kurtarma. Fiziksel suspend/hibernate, daemon SIGKILL ve bağımsız koruma BLOCKED. |
| Eşzamanlı güç sorgusu, sağlayıcı gecikmesi ve termal örnekleme | PASS. 900 ms geciken sağlayıcı ve değişmeyen 375 ms sınırı. Eski explicit NVIDIA yazma çağrı yolu ayrı kalem. |
| DiagnosticsCenter durum tutarlılığı | PASS. Bilinmeyen kaynak, doğrulanamayan işlem, bayatlık ve kimlik gizliliği. |

Dört katalogda EN/TR/DE/ES için `lupdate` ile çıkarılan 1.606 etkin QML kaynak iletisi, eksik çeviri sıfır. Yeni profil erişilebilir adı, Tab odağı, desteklenmeyen seçeneğin yokluğu ve geri okuma durumu dört ölçekte test edildi. Mevcut sentetik uzun metin ve RTL senaryoları aynı pakette çalıştı. Ekran okuyucu, üretim RTL kataloğu ve fiziksel DPI doğrulaması **NOT TESTED**.

## 21–22. Değişen dosyalar ve ekranlar

- Güç ve ölçüm. `src/backend/power/powercontroller.{cpp,h}`, `src/backend/monitor/devicemanagement.{cpp,h}`.
- IPC ve teşhis. `src/backend/system/{dbusservice,diagnosticscenter}.{cpp,h}`, `src/main.cpp`.
- Arayüz. `src/qml/pages/{SystemPage,MonitorPage,DiagnosticsPage}.qml`, `src/qml/style/StatusText.js`, `i18n/ro-control_{de,en,es,tr}.ts`.
- Test. `tests/{test_dbus_service,test_system_integration,test_diagnostics}.cpp`, `tests/fixtures/power_profiles.py`, `tests/qml/tst_resource_metrics.qml`.
- Teslim. Bu rapor, bağımsız mimari ve sağlayıcı matrisi, `docs/roc-pwr-001/` ekranları.

- [Türkçe açık tema, yalıtılmış QEMU Power sayfası](roc-pwr-001/power-tr-qemu.png)
- [İngilizce koyu tema, sağlayıcı bulunmayan QEMU Power sayfası](roc-pwr-001/power-en-qemu.png)
- [İngilizce koyu tema, sahte PowerProfiles, adaptör, batarya ve sensör](roc-pwr-001/power-fixture-en.png)

## 23–24. Fiziksel doğrulama ve riskler

| Öncelik | Durum | Açık kalem |
| --- | --- | --- |
| P0 | NOT TESTED | Fiziksel güç kaybı ve üretici kritik termal arıza enjeksiyonu. Bu teslimde doğrulanmış bir P0 gözlemi yok. |
| P1 | BLOCKED | 552 ms tarihsel örnekleme sapmasının kök nedeni. Aynı eşikle kontrollü ölçüm geçse bile fiziksel stall, kill, donanım geri dönüşü ve bağımsız koruma doğrulanmalı. |
| P1 | BLOCKED | GPU indeks/PCI/DRM/hwmon, depolama hedefi ve PID tekrar kullanımı. Yetki ile eylem arasındaki yarış, gerçek hotplug ve birden fazla GPU ile tekrarlanmalı. |
| P1 | BLOCKED | Explicit GPU limit ve diğer eski donanım mutasyonlarının sağlayıcı gecikmesi, gerçek geri okuması ve fiziksel geri dönüşü. Yeni profil işçisinin bu yolları kapsadığı varsayılmamalı. |
| P1 | BLOCKED | Kurulu RPM/Polkit/SELinux, uyku/hibernate ve sysfs kontrol yolu. Bağımsız üretici otomatik kontrolü model, kernel ve firmware sürümüyle ayrı kanıtlanmalı. |
| P2 | BLOCKED | Canlı PPD/TuneD/PowerDevil politikası çatışması, güncel sağlayıcı erişimi ve ROC-INT-001 paket navigasyonu. |
| P2 | NOT TESTED | Power sayfası örneği açık yenileme ve sayfa açılışıyla güncellenir. Dış uygulamanın aynı sağlayıcı üzerinde arka arkaya profil değiştirmesi için görünüm senkronizasyonu test edilmedi. |
| P2 | NOT TESTED | İşlem işçisinde yetkiden sonra ve dış servis Set çağrısından önce istemcinin kopması. Halihazırda sağlayıcıya gönderilmiş işlemler iptal edilemez. |
| P3 | NOT TESTED | Fiziksel çizim performansı, erişilebilirlik araçları, uzun dönem enerji ve uyku ölçümü. |

Fiziksel kabulde OEM/model, firmware, kernel, paket ve etkin servis sürümleri, sabit cihaz kimliği, gerçek Polkit sonucu, en az bir normal ve bir kayıp/uyku/yeniden başlatma senaryosu kayda geçmeli. Fan veya güç yazması ancak ilgili sağlayıcı ve ürün için önceden doğrulanmış laboratuvar protokolünde uygulanabilir.

## 25–26. Kabul ve ekosistem

**PASS · Yerel yazılım, fixture ve QEMU kabulü.** Ortak profil sözleşmesi, doğrulanmış geri okuma, kısmi politika sonucu, salt okunur enerji gözlemleri, arayüz ve kontrollü termal zamanlama geçti.

**BLOCKED · Fiziksel termal güvenlik, kurulu RPM/Polkit/SELinux, gerçek sağlayıcı çatışmaları, ROC-INT-001 ve genel yayın kabulü.** Tarihsel 552 ms sapması, fiziksel donanım kimliği ve fiziksel ayarların arıza sonrası güvenli geri dönüşü açık P1 kalemleridir.

ROC-INT-001 kabulünde gerçek RPM sözleşmesi, mimari, imza, repo metadata doğrulaması, RO Store navigasyonu, kurulu Polkit/SELinux/sistem servisleri ve servis çakışması bulunur. RO-Repo kaynak arşivleme planı mevcut RPM repo kimliklerinden bağımsızdır. Ro-Infrastructure derleme, imzalama ve dağıtımı yürütür. RO-Kernel sürücü ve modül altyapısı, Sentinel ise öneri bölgesi olarak kalır. **BLOCKED**. [RPM repo sözleşmesi](ROC-INT-001-RO-REPO.md) · [RO Store sözleşmesi](ROC-INT-001-RO-STORE.md)
