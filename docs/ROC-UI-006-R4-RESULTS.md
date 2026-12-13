# ROC-UI-006-R4 sonuç ve performans devir raporu

## 1. Git ve izlenebilirlik

| Denetim | Sonuç | Kanıt |
| --- | --- | --- |
| Başlangıç | PASS | `feat/roc-ui-006-r3-final-polish` yerel ve kayıtlı uzak dal başı `04c5f20`. İndeks ve çalışma ağacı temizdi. R3, `2765d7e` üzerine daha önce yerel commit olarak kaydedilmişti. R3 commit’i tekrar oluşturulmadı. |
| ROC-STAB-001 | PASS | `748a918` başlangıç HEAD’inin atası. R4 kapsamı QML, çeviriler, masaüstü bildirim sunumu, fixture ve teslim kanıtı. |
| İlk ROC-UI-006 isteğinin bağımsız metni | NOT TESTED | Çalışma ağacında ve erişilebilir Git geçmişinde bağımsız istek bulunamadı. İzlenebilirlik R3 raporu ve referanslarıyla başlıyor. |
| Bitiş | PASS | Aynı dalda R3 kaynak commit’i `04c5f20`, R4 kaynak commit’i `345b880`. Bu rapor görsel kanıtlarla ayrı yerel teslim commit’inde. Push, merge, tag veya release yapılmadı. |

[R3 sonuçları](ROC-UI-006-R3-RESULTS.md) · [R3 denetim matrisi](roc-ui-006/UI-UX-AUDIT.md#roc-ui-006-r3) · [Buton ve popup kayıtları](roc-ui-006/BUTTON-POPUP-AUDIT.md) · [R3 görsel kabul](roc-ui-006/VISUAL-ACCEPTANCE.md#roc-ui-006-r3)

## 2. R3 açık kayıtlarının kapanış matrisi

| Kaynak ve bileşen | R4 işlemi ve doğrulama | Sonuç |
| --- | --- | --- |
| `DriverPage.qml` Firmware kartı, `StatusText.js` | Bilinen sağlayıcı, güç, aday ve işlem durumlarını kullanıcı metnine eşleştir. Teknik ayrıntıları ayrı açılır bölümde göster. Eşleme testi ve sahte fwupd. | PASS |
| `FanPage.qml`, `FanRescanPopup.qml`, `FanSettingsPopup.qml` | Kapsamı sihirbaz adımları, küçük pencere, ilk odak, eksik telemetri ve kaydetme geri bildirimiyle sınırla. Sıfır değer, dar pencere, tema, RTL ve Reduced Motion fixture’ları. | PASS |
| `Main.qml`, `OverviewPage.qml`, `desktopnotifier.cpp` | Control1 kabuk durumu, HealthGuard görünürlüğü, KDE olay tekrarı ve şiddet. Kopuş/yeniden bağlantı ve bildirim testleri. | PASS |
| `SystemPage.qml` Hardware / Power / Ecosystem | Donanım yenilemesinin tamamlandığını ileri süren metni istek bildirimi olarak düzelt. Var olan rapor formu, ses çıkışı seçici, ses ve parlaklık Slider, UEFI dialogu ve profil kanıtını incele. Ses/parlaklık sınırı, tüm onay ve güç formu durumları kapsam dışı kaldı. | NOT TESTED |
| `DiagnosticsPage.qml`, `ServicesPage.qml`, `LogsPage.qml` | Filtre, rapor, boş/ret/hata ve hizmet kopuşu fixture’larını tekrar çalıştır. Native kaydet dialogu, tüm filtre çipleri, şiddet ve boş durum bileşimleri açık. | NOT TESTED |
| `SystemMonitorPage.qml` ve `MonitorPage.qml` | Mevcut CPU/GPU işlem dialogları, odak dönüşü, sahte GPU hedef reddi ve grafik örnek geçerliliği. Depolama/Wi-Fi dialoglarının tüm mutasyonları ve tablo erişilebilirliği açık. | NOT TESTED |
| `DriverPage.qml` driver action, restart, lisans, MOK, kaynak geçişi ve etkin sürücü dialogları | Altı dialog için açılma, Escape, odak, dar boyut ve sayfa gizleme. Tüm işlem akışlarının ProgressBar, onay ve sonuç görselleri açık. | NOT TESTED |
| `VendorDevicePage.qml`, `AiRuntimePage.qml` | Mevcut capability, izin, runtime ve hata fixture’ları. Doğal dil ve erişilebilirlik çapraz kapsamı açık. Fiziksel OEM ve canlı Sentinel/RO Store kabulü engelli. | NOT TESTED |
| `SettingsPage.qml`, `ActionButton.qml`, `ThemedDialog.qml`, `ThemedComboBox.qml`, `ThemedSpinBox.qml`, `ThemedSwitch.qml` | Temsilî klavye, RTL dropdown, tema, hareket, disabled ve popup testlerini tekrar çalıştır. Tüm invalid/disabled, hover/pressed, dış tıklama ve çeviri kombinasyonları açık. | NOT TESTED |
| Uygulama kaynakları, `qmldir`, CMake, paketler, IPC ve ayar migrasyonu | Yalnız referansı bulunmayan yerel üye ve gereksiz tekrarları kaldır. Dinamik kaynak ve paket silme için geniş regresyon kapsamı açık. | NOT TESTED |
| `Main.qml`, rota yükleyicileri, ControlClient ve sağlayıcı başlangıç yolları | Aynı makinede R3/R4 ilk kare, soğuk/sıcak rota, modal, Reduced Motion ve telemetri ölç; önceki gerilemeyi ROC-PERF-001’e taşı. | FAIL |
| Fiziksel görüntü, erişilebilirlik ve üretim | Fiziksel ekran, GPU, RPM, gerçek systemd/Polkit/SELinux ve ekran okuyucu kabulü sonraki aşamada. | BLOCKED |

## 3. Firmware mesajları

| Backend kanıtı | Kullanıcıya gösterilen anlam | Sonuç |
| --- | --- | --- |
| `blocked_battery_threshold`, `blocked_ac_power` | Bataryayı şarj edin veya güç adaptörünü bağlayın. Güç gereksinimlerinin karşılanıp karşılanmadığı ayrıca gösterilir. | PASS |
| `not_installed`, `bus_unavailable`, `unavailable`, `access_denied`, `error` | Kurulu olmayan sağlayıcı, erişilemeyen sağlayıcı, reddedilen okuma izni ve envanter okuma hatası ayrı. | PASS |
| `no_update_available`, `read_only_device`, `blocked_device_locked`, `blocked_device_problem`, `eligible` | Aday yokluğu, bu sağlayıcı üzerinden desteklenmeyen güncelleme, kilit, aygıt engeli ve bildirilen gereksinimleri karşılayan aday ayrı. | PASS |
| `pending`, `needs-reboot`, yeniden başlatma/kapatma bayrakları | Bekleyen işlem, yeniden başlatma ve kapatma kanıtı ayrı gösterilir. | PASS |
| `failed`, `failed-transient`, `success`, tanınmayan giriş | Bildirilen işlem sonucu ile doğrulanamayan durum ayrı. Ham kodlar, aygıt sorunları ve sağlayıcı hata metni teknik bölümde düz metin. | PASS |
| Gerçek firmware güncellemesi ve yeniden başlatma | Salt okunur sahte fwupd aygıtı, LVFS adayı ve batarya eşiği kullanıldı. Fiziksel onay bekliyor. | BLOCKED |

## 4. Cooling sihirbazı ve Curve Studio

- **PASS**. Sihirbaz ortak ActionButton ile iptal, başlat, geri ve bitir kontrolü sunuyor. İlk odak iptalde. Başlangıç ve sonuç adımları yeniden açıldığında kaydırma başa dönüyor. Kontrol hizmeti kaybında önbellekteki kanal sayısı başarı üretmiyor. Tamamlanmış boş taramayla erişilemeyen tarama birbirinden ayrılıyor. Başlatılamayan akustik deneme için uyarı var. Tarama açıklaması salt okunur keşif kapsamını yansıtıyor.
- **PASS**. Curve Studio geçerli %0 değerini koruyor. Erişim kesilince eski hızı, RPM’yi ve sıcaklığı canlı değer olarak göstermiyor. Termal koruma ayrı açıklanıyor. Küçük pencerede eylemler kaydırılabilir. Slider odak çizgileri ve adları var. Grafik, görünür olduğunda veya boyut ve eksen rengi değiştiğinde yeniden çiziliyor. Yinelenen canlı veri sinyalleri yerine model değişikliği izleniyor.
- **PASS**. Kısmi ayar uygulamasında ilk hata sonraki adımca örtülmüyor. Aynı metin tek kez gösteriliyor. Başarı bildirimi bütün mevcut ayar çağrıları ve son doğrulama çağrısı başarılı olduğunda görünüyor. Hizmet veya ölçüm kaybında Apply kapalı. Testte yazma çağrıları yalnız QML taklidine gitti.
- **NOT TESTED**. Her fiziksel kanal, birleşik sensör/preset senaryosu, tüm tooltip kombinasyonları, ekran okuyucuyla eğri düzenleme ve doğal RTL dili. Eğri kontrolünde sayısal değer etiketleri ve klavye ile Slider düzenleme var. Ayrı sayısal eğri düzenleyicisi mevcut değil.
- **BLOCKED**. Fiziksel fan yazma/geri okuma, akustik doğrulama, gerçek GPU ve fiziksel fan/sıcaklık kalibrasyonu.

[Cooling fixture](../tests/qml/tst_cooling_dialogs.qml) · [R3 Cooling kayıtları](roc-ui-006/UI-UX-AUDIT.md#roc-ui-006-r3)

## 5. Bildirim ve kontrol durumları

| Durum | Doğrulama | Sonuç |
| --- | --- | --- |
| Bilgi, boş, bekleme ve disabled | Yerel StatusBanner, firmware başlangıç/yenileme, Services liste ve Cooling sonuçları. Hardware yenilemesi bir istek olarak gösteriliyor. | PASS |
| Başarı, yetki reddi, kısmi veya doğrulanamayan sonuç | Curve Studio taklidi, uygulama/yeniden uygulama ve ara adım reddi. DriverTransaction ve Services fixture’larında doğrulama, erişim reddi ve hata. | PASS |
| İptal ve devam eden işlem | Sihirbaz klavye iptali, sürücü transaction iptal fixture’ı ve altı dialogun Escape testi. Canlı paket işlemi iptali **BLOCKED**. | PASS |
| Bağlantı kaybı ve geri dönüş | Services’in boş, kopuş ve reconnect fixture’ları, iki süreçli Control1 sahip devri ve GUI kopuş deneyi. Yerel CPU geçmişi bağlıyken 1, kopuşta 4, ikinci sahip bağlıyken 6 örneğe ulaştı. | PASS |
| Masaüstü uyarısı, kritik, tekrar | Uyarı ve kritik ayrı olay türleri. Aynı açık olay güncellenir ve aynı metin tekrar gönderilmez. Sahte KDE bildirim sunucusunda 5 çağrı, 3 Notify ile sonuçlandı. Uyarı #21 aynı kimlikle güncellendi. Kritik #22 urgency 2 ve expiry 0 ile ayrı gönderildi. Wayland aktivasyon eylemi **BLOCKED**. | PASS |
| Donanım kaynaklı kritik olayın Plasma’da teslimi | D-Bus termal sinyali yalnız kaynak adı, sıcaklık ve eşik taşır. Bu yoldaki istemci uyarı düzeyini kullanır. Yerel HealthGuard kritik şiddeti taşır. Üretim öncesi uçtan uca kritik bildirim kanıtı açık. | BLOCKED |

## 6. Görsel karşılaştırmalar

Karşılaştırmalarda R3 solda, R4 sağda. Qt 6.12.1 yazılım çizimi ve fixture verileri kullanıldı.

| Örnek | Sonuç | Kanıt |
| --- | --- | --- |
| EN açık, 660 × 620, sihirbaz onayı | PASS | [İlk odak ve ortak eylemler](roc-ui-006/r4-screens/wizard-confirm.webp) |
| EN koyu, 480 × 400 ve 1,5 UI ölçeği, erişilemeyen sağlayıcı | PASS | [Kopuş sonucu](roc-ui-006/r4-screens/wizard-unreachable.webp) |
| EN koyu, Curve Studio, 660 × 620 | PASS | [0% eğri noktası, canlı sıcaklık ve sürgüler](roc-ui-006/r4-screens/studio-curve.webp) |
| EN açık, 480 × 400 ve 1,5 UI ölçeği, güncel örnek yok | PASS | [Eksik ölçümler](roc-ui-006/r4-screens/studio-unavailable.webp) |
| EN koyu Firmware ve dar TR açık Firmware | PASS | [EN düşük batarya ayrıntısı](roc-ui-006/r4-screens/firmware.webp) · [TR özet ve açılır bölümler](roc-ui-006/r4-screens/firmware-tr.webp) |

## 7. Erişilebilirlik ve yerelleştirme çapraz matrisi

| Risk dilimi | Kanıt | Sonuç |
| --- | --- | --- |
| Dört Qt ölçeği ve temel rotalar | 1,00 / 1,25 / 1,50 / 2,00. QML suite ve DriverPage fixture. | PASS |
| Dar pencere, yüksek iç ölçek, uzun açıklama | Cooling 480 × 400 ve 1,5 UI ölçeği görselleri. Qt Quick testte 420 × 380 ve 1,5 UI ölçeği. | PASS |
| RTL ve Reduced Motion | Sentetik RTL Curve Studio, ortak ComboBox ve TelemetryChart ekseni. Hareket kapalıyken Cooling focus ve adım değişimi. | PASS |
| Kataloglar | EN/TR/DE/ES, 1.642 etkin QML kaynak anahtarı. Her katalogda 0 eksik veya bitmemiş etkin anahtar. | PASS |
| Diğer kombinasyonlar | Her dil × tema × Qt ölçeği × rota, DE/ES Cooling ve Firmware’in yeni görsel metinleri, TR cihaz satırının açılmış görüntüsü, doğal RTL dili, tüm hover/pressed/disabled durumları, DPI ve yüksek ölçekli native dialoglar. | NOT TESTED |
| Orca/KDE Wayland | Ekran okuyucu ve fiziksel DPI/odak zinciri. | BLOCKED |

## 8. Legacy Cleanup

- **PASS**. `FanSettingsPopup.fanAngle` için QML, test, CMake ve Git kaynak referansı arandı ve yalnız tanımı bulundu. Üye kaldırıldı. Aynı fan modelini yeniden bağlayan RPM ve hız sinyali tüketicileri kaldırıldı. `systemFansChanged`, proxy ve yerel fan modeli değişimini iletiyor.
- **PASS**. Eski özel sihirbaz düğme boyamaları, erişilemeyen disabled tooltip ve kanıtsız ACPI/kalibrasyon açıklamaları kaldırıldı. Kullanıcının erişebildiği sihirbaz ve Curve Studio bileşenlerinin kaynak kayıtları korundu.
- **NOT TESTED**. Eski katalog girdileri, dinamik QML, SVG, sağlayıcı polling ve ayar migrasyonu genelinde silme uygunluğu. Paket/IPC ve ayar şemaları bu taramada silinmedi.

## 9. Otomatik regresyon

| Koşul | Kanıt | Sonuç |
| --- | --- | --- |
| Release CTest | 32/32, 72,24 s. D-Bus main/deadline 17,46/31,34 s. | PASS |
| Debug ASan/UBSan CTest | 32/32, 81,78 s. D-Bus main/deadline 23,72/31,42 s. ASan leak/abort ve UBSan halt etkin. | PASS |
| Dört Qt ölçeği | Release ve Debug’da her ölçekte QML 57/57, DriverPage 10/10. | PASS |
| Python paketleme testleri | 16/16. | PASS |
| Cooling, Firmware, Service ve bildirim fixture’ları | CoolingDialogs 7/7. DriverCenter backend ve sahte fwupd batarya engeli. Services erişim, liste ve reconnect. Qt/KDE bildirim bağlantısı sahte freedesktop sunucusuyla. | PASS |
| Control1 sahip devri | İki süreçli fixture Release ve Debug’da geçti. Ayrı GUI kopuş/reconnect koşusunda CPU geçmişi ilerledi. | PASS |
| CTest süre sınırı | CTest JSON çıktısında main/deadline 60 s, QML ve DriverPage 30 s. | PASS |
| Daemon/üretim istisnaları | Üretim systemd ve fiziksel nvidia-smi koşulları fixture ortamında atlandı. | BLOCKED |

Ham günlükler `build/roc-ui-006-r4/` altında. D-Bus oturumları yalıtıldı. Sınırlar D-Bus main/deadline için 60 s, uygulanan QML testi için 30 s.

## 10. Termal fixture

| Koşul | Release | Debug ASan/UBSan | Sonuç |
| --- | ---: | ---: | --- |
| En büyük termal örnek aralığı, baseline/yetki/envanter | 255/255/257 ms | 266/260/260 ms | PASS (375 ms fixture) |
| 900 ms güç profili Set sırasında en büyük termal aralık | 250 ms | 260 ms | PASS (375 ms fixture) |
| 250 ms termal çalışma hedefi | En büyük 257 ms | En büyük 266 ms | FAIL (ölçülen hedef) |
| R4 kontrollü CPU ve bellek baskısı | R3 tarihsel kontrollü CPU 263 ms | R3 tarihsel kontrollü CPU 289 ms | NOT TESTED (R4 yük tekrarları) |

250 ms çalışma hedefi ile 375 ms fixture eşiği ayrı değerlendirildi. Fiziksel koruma, motor tepkisi ve üretim güvenliği ayrı kabul kapılarıdır. Tarihsel 552/603 ms gecikmelerinin kök nedeni **BLOCKED**.

## 11. ROC-PERF-001 performans devri

R3 tarihsel referansı `2765d7e`. İlk kare ve ilk kullanılabilir kare 375 → 428 ms (+53 ms, %14,1). Sıcak Hardware 14,46 → 24,48 ms, Drivers 9,18 → 13,22 ms, Live Telemetry 9,63 → 16,83 ms. 60 rota geçişinde komut/ilk swap medyanı 1,36/9,32 → 5,34/16,66 ms. Reduced Motion 1,29/8,76 → 6,82/18,97 ms. Boşta %1,29 / 120,41 MiB → %2,00 / 120,98 MiB. Yaklaşık 20 saniye canlı CPU telemetrisi %0,61 → %1,95. R3 tarihsel koşuları farklı zaman dilimlerindeydi. Kontrol altındaki yük ve nedensel atıf açık. [R3 ham ölçüt tanımları](roc-ui-006/PERFORMANCE.md#roc-ui-006-r3)

### Eşlenmiş R3 ve R4

**PASS (ölçüm)**. Fedora 45 aarch64, Qt 6.12.1, offscreen yazılım çizimi, Basic kontroller, 1280 × 800 rota, Qt ölçeği 1,0, CPU 2–3, temiz XDG dizinleri ve erişilemeyen özel D-Bus adresleri. Birleşik QML/GUI/servis yükündeki farkların nedeni bu koşuda ayrıştırılmadı. Başlangıç ve boşta için dönüşümlü üçer örnek. Rota ve modal koşullarında aday sırası iş yükleri arasında ters çevrildi. Referans ikilisinin SHA-256 değeri `5121b5aadebc44b1096be5a362f22248fe7d0fa43b4c0c0d27adca0191410875`. R4 ikilisinin SHA-256 değeri `c7d3d178378b2b89b01a06a26f464ba1b948162db29a4b8f0c1dad4c4f3ad4c9`.

| Süreler medyan, ms | R3 | R4 | Sonuç |
| --- | ---: | ---: | --- |
| İlk swap ve kullanılabilir ilk swap, üçer başlangıç | 415 / 415 | 381 / 381 | PASS |
| İlk swap aralığı | 388–483 | 375–394 | PASS |
| Boşta CPU / RSS, 3 s ısınma + 7 s pencere | %0,86 / 120,55 MiB | %0,57 / 120,41 MiB | PASS |
| Tüm rota komutu / ilk swap, 60’ar geçiş | 1,99 / 12,80 | 1,85 / 13,16 | PASS |
| Sıcak rota komutu / ilk swap, 48’er geçiş | 1,48 / 11,20 | 1,39 / 11,76 | PASS |
| Reduced Motion sıcak rota komutu / ilk swap, 48’er geçiş | 5,11 / 17,02 | 2,98 / 12,09 | PASS |
| Soğuk Hardware komutu / ilk swap, birer örnek | 138,60 / 144,44 | 136,07 / 143,13 | PASS |
| Soğuk Drivers komutu / ilk swap, birer örnek | 267,97 / 275,54 | 247,88 / 253,57 | PASS |
| Soğuk Live Telemetry komutu / ilk swap, birer örnek | 20,97 / 25,81 | 20,73 / 26,33 | PASS |
| Soğuk Cooling komutu / ilk swap, birer örnek | 29,92 / 32,72 | 28,29 / 31,24 | PASS |
| Sıcak ilk swap, Hardware / Drivers / Live Telemetry / Cooling, rota başına dörder örnek | 22,11 / 10,31 / 11,19 / 8,09 | 18,72 / 11,13 / 15,71 / 7,98 | PASS |
| Hardware sistem raporu dialogu açma komutu / gözlenen ilk swap | 484,51 / 491,80 (5/8 kare) | 474,83 / 480,68 (3/8 kare) | PASS (komut), NOT TESTED (tam ilk kare dağılımı) |
| Format popup ilk swap, açma / kapama, sekizer örnek | 5,98 / 7,27 | 11,69 / 7,65 | PASS |
| Reduced Motion sistem raporu açma komutu / gözlenen ilk swap | 478,63 / 488,07 (5/8 kare) | 483,01 / 478,71 (3/8 kare) | PASS (komut), NOT TESTED (tam ilk kare dağılımı) |
| Reduced Motion format popup ilk swap, açma / kapama | 6,10 / 6,46 | 10,05 / 8,12 | PASS |
| Canlı CPU telemetrisi, yaklaşık 20 s | 19 geçerli örnek, %0,85 CPU, 127,54 MiB, 94 kare | 19 geçerli örnek, %0,85 CPU, 126,99 MiB, 95 kare | PASS |

Kullanılabilir kare ölçütü, görünür ve pozitif boyutlu etkin QML öğesini taşıyan ilk swap. Bağımsız sağlayıcıların hazır olması ayrıca ölçülmeli. Rota komutu `requestedPageId` ayarının senkron süresi. 500 ms aralıklı rota örneklemesi, R3’ün 240 ms penceresini aşan Drivers ilk karesini yakaladı. Modal tetiklemeler 350 ms periyotta. Sistem raporu komutu çoğu zaman bu periyodu aştığı için bir sonraki eylem öncesinde ilk karesi gözlenmeyen örnekler var. Popup ölçümlerinde sekiz açma ve sekiz kapama karesi gözlendi. R3’ün eski 375 ms başlangıç medyanı ile R4’ün 381 ms medyanı farklı koşulara ait. R4, tarihsel başlangıç ve sıcak rota sorunlarını kapatma kanıtı taşımıyor.

**PASS**. Render geri çağrısı her iki ikilide yazılım çiziminde GUI iş parçacığında çalıştı. Soğuk Hardware ve Drivers örneklerinin büyük bölümü senkron komut süresinde. Örneğin R4 Drivers’da 253,57 ms ilk swap süresinin 247,88 ms’si rota komutunda. Popup açmada komut 0,14 ms civarında. İlk swap’a kadarki yazılım render fazı medyanı R3 0,19, R4 3,11 ms. Zaman ölçümü `beforeRendering`–`afterRendering` fazını kapsıyor. QML oluşturma, IPC, render iş parçacığı ve fiziksel GPU’ya ayrıntılı maliyet atfı **NOT TESTED**.

### ROC-PERF-001 iş girdileri

| İş ve durum | Dayanak | Kod yolu | Doğrulama |
| --- | --- | --- | --- |
| Açılış / ilk kullanılabilirlik **FAIL** (açık tarihsel performans kabulü) | R3 tarihsel 375 → 428 ms. R3/R4 eş koşuda 415 → 381 ms, n=3. | `src/main.cpp`, uygulama yükleme ve ilk bağlam kurulumları, `Main.qml` | Soğuk/sıcak dosya önbelleğini ayrı tut. Aynı commit referansı ve sabit CPU ile dönüşümlü tekrarlar al. İlk swap ve erişilebilir hazır durumu için ayrı iz oluştur. |
| Soğuk rota, IPC ve sağlayıcı **FAIL** | R4 Drivers 247,88/253,57 ms, Hardware 136,07/143,13 ms, komut/ilk swap. | `Main.qml` RetainedPage, `DriverPage.qml`, `SystemPage.qml`, `drivercenter.cpp` envanter başlatma ve `controlclient.cpp` senkron D-Bus çağrıları | Bağlı ve geciken fixture bus koşullarını ayrı çalıştır. GUI çağrı, Loader, QML bağ, sağlayıcı başlangıcı ve ilk swap zamanlarını ilişkilendir. |
| Sıcak rota ve animasyon **FAIL** | R3 tarihsel rota 9,32 → 16,66 ms. R4 eş koşuda sıcak rota 11,20 → 11,76 ms ve Live Telemetry 11,19 → 15,71 ms. Reduced Motion sıcak rota 17,02 → 12,09 ms. | `Main.qml` StackLayout/RetainedPage ve `Motion.qml`, `MonitorPage.qml` | Sabit pencere ve tek rota çiftiyle tekrar et. Pencere boyutu, animasyon, geçici CPU yükü ve sağlayıcı durumunu ayrı değişkenler olarak ölç. |
| Modal ve popup **FAIL** | Sistem raporu açma komutu ~475–485 ms. Format popup ilk kare 5,98 → 11,69 ms. | `SystemPage.qml` openDiagnosticReport ve report view/format değişimleri, `ThemedDialog.qml`, `ThemedComboBox.qml` | Rapor veri toplama ve biçimlendirme çağrılarını zamanla. Sonraki girdiyi ilk kareden sonra vererek eksik swap örneklerini önle. First frame ve hareket tamamlanmasını ayrı kaydet. |
| Boşta CPU/RSS ve canlı çizim **NOT TESTED** (uzun süre ve atıf) | Tarihsel R3 boşta %2,00/120,98 MiB ve canlı CPU %1,95. R4 eş koşuda boşta %0,57/120,41 MiB. Canlı ölçüm yukarıdaki tabloda. | `TelemetryHistory.qml`, `TelemetryChart.qml`, `MonitorPage.qml` ve backend örnekleme | 20 s fixture’ı uzun görünür/gizli koşularla genişlet. QML/CPU profilini iş parçacığına ayır. GPU/Wayland zamanını ve örnek geçerliliğini ayrı ölç. |
| Fiziksel render performansı **BLOCKED** | Yazılım çiziminin render geri çağrısı GUI iş parçacığında ölçüldü. | Scene graph, Canvas grafikler, fiziksel GPU ve Wayland sunumu | Fiziksel oturumda render/GUI izleri ve doğal yenileme hızındaki kare zamanlarını kaydet. |

Ham veriler `build/roc-ui-006-r4/perf/` altında. Cooling için yerel düzeltme, gizli grafik için boyama istememek ve canlı modelden yinelenen işaretleri kaldırmakla sınırlı. Ayrı Cooling mikro ölçümü **NOT TESTED**.

## 12–14. Fiziksel ve üretim engelleri, yerel kabul ve aşama geçişi

| Kabul kapısı | Sonuç | Dayanak |
| --- | --- | --- |
| R4 hedefli yerel arayüz uygulaması | PASS | Firmware, Cooling, geri bildirim ve temsilî yerel kontroller. Matrisin açık uçları ayrıca kayıtlı. |
| Bağımsız orijinal istek ve tüm ürün kapsamı | NOT TESTED | İlk istek metni eksik, tüm ilgili durum ve dil/ölçek kombinasyonları yürütülmedi. |
| Fiziksel görsel kabul | BLOCKED | Fiziksel DPI ve GPU, doğal yenileme hızı, 60 FPS, Wayland/KDE ve Orca. |
| Fiziksel güvenlik ve üretim | BLOCKED | Kurulu RPM, gerçek systemd aktivasyonu, üretim Polkit/SELinux, fiziksel Secure Boot/firmware, OEM, fan/güç geri okuması, daemon stall/kill ve bağımsız termal koruma. |
| Performans kabulü | FAIL | Tarihsel R3 gerilemeleri açık. Ölçüm yeniden üretimi ve atıf ROC-PERF-001 kapsamında. |
| ROC-PERF-001’e geçiş | PASS | Başlangıç, rota, modal, telemetri ve profil kanıtları bu rapordaki ROC-PERF-001 iş girdilerine aktarıldı. |
| Genel yayın kabulü | BLOCKED | Fiziksel ve üretim kabul kapıları açık. |
