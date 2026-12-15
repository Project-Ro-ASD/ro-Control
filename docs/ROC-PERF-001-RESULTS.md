# ROC-PERF-001 teknik sonuç raporu

| Kabul alanı | Karar | Gerekçe |
| --- | --- | --- |
| ro-Control Application Performance | **FAIL** | Drivers ve raporun ilk görünür karesi hızlandı. Tam platform hazırlığı yavaşladı. Fiziksel sunum ve bağlı/gecikmeli arayüz ölçümleri açık. |
| System Performance & Gaming Management | **BLOCKED** | GameMode gözlemi, profil tercihleri ve yalıtılmış hold yaşam döngüsü çalışıyor. Canlı yazma kapısı ile gerçek oyun ve fiziksel güvenlik kabulü açık. |
| Fiziksel güvenlik | **BLOCKED** | QEMU konuğunda fiziksel termal koruma, GPU aileleri ve üretim yetki sınırları doğrulanamadı. |
| Genel ürün ve ROC-RC-001 | **BLOCKED** | Termal çalışma hedefi ve fiziksel/üretim kapıları açık. |

## 1. Git başlangıcı ve bitiş

Başlangıçta `feat/roc-ui-006-r3-final-polish` başı `4296b66` idi. İndeks ve çalışma ağacı temizdi. Yerel `main` `1f001ad` ve fetch sonrası `origin/main` `2765d7e` olarak doğrulandı. İlk fetch sırasında uzak ana dal başlangıcın atasıydı. Devir sırasında yerel main ve origin/main `f17bc6c` oldu. Bu uç R4 zincirini içeriyor ve kaynak farkı ROC-SEC-001 raporuyla sınırlı. Entegrasyon Giti değiştirilmeden doğrulandı. Yeni dal `feat/roc-perf-001-performance-gaming` doğrudan `4296b66` üzerinden açıldı. Son kaynak ve teslim dosyaları bu dalın çalışma ağacında. Push, merge, force push, tag veya release yapılmadı.

## 2. R4 kapanışı ve kaynak bütünlüğü

**PASS**. `748a918` ROC-STAB-001, `04c5f20` R3 ve `345b880` R4 commit’leri başlangıcın atası. R4 teslimi `4296b66f597bfb85de956c3875b9a12e3ba26d0b` ve altı WebP görsel içeriyor. Tarihsel R4 rapor ve ham günlüklerinde Release 32/32, 72,24 s. ASan/UBSan 32/32, 81,78 s. Dört ölçekte QML 57/57 ve DriverPage 10/10. Python 16/16, Cooling 7/7 ve dört dilde 1.642 kaynak anahtarı. Termal maksimum 257/266 ms, 900 ms güç gecikmesinde 250/260 ms ve 375 ms fixture **PASS**. R4 yük matrisi **NOT TESTED**. R3/R4 eş koşu özetleri ve R4 ikili SHA-256 kaydı ayrıca incelendi. [R4 raporu](ROC-UI-006-R4-RESULTS.md)

## 3. Karşılaştırmalı ölçüm metodolojisi

R4 teslim ağacından bağımsız Release referansı derlendi. Önceki R4 ikilisinin kayıtlı SHA-256 değeriyle yerel kopyası eşleşti. Yeni referans ve aday için aynı Fedora 45 AArch64, Qt 6.12.1, GCC, LTO ve yazılım çizimi kullanıldı. Başlatmalar dönüşümlü. Rota durumları süreç içinde ilk ve ikinci ziyaret olarak ayrıldı. Dosya önbelleği soğuk koşu ve bağlı/gecikmeli IPC altında eşlenmiş GUI ölçümü **NOT TESTED**. [Application Performance Report](roc-perf-001/APPLICATION-PERFORMANCE.md)

## 4. Açılış optimizasyonu

Overview için işletim sistemi, çekirdek ve masaüstü bilgisi hızlı yerel yoldan okunur. Donanım envanteri, DMI, CUDA ve grafik API sorguları işçide tamamlanır. Grafik API özetinde ayrı bir CUDA taraması tekrar edilmez. Güç kaynağı ve SELinux durumu normal başlangıç yolunda okunur. İlk kabuk/yerleşim, çekirdek sağlayıcı durumu, geçerli ilk CPU kullanım örneği ve tam platform envanteri ayrı ölçülür. On çiftte ilk kullanılabilir kabuk medyanı 414,29 → 161,54 ms, ilk Overview veri karesi 414,31 → 161,56 ms. Tam platform envanteri 414,79 → 627,18 ms. İlk geçerli CPU kullanımını izleyen swap 2.028,01 → 1.405,91 ms.

## 5. Soğuk ve sıcak rotalar

Drivers artık ana uygulamanın zaten başlattığı algılamayı ilk açılışta GUI iş parçacığında tekrar çalıştırmaz. Persist edilmiş sürücü durumunun uzlaştırması işçide çalışır. Uzlaştırma sonucunun uygulandığı anda işlem revizyonu, hedef ve durum yeniden denetlenir. Katalog güncellemesi, sayfa ilk açıldığında veya NVIDIA algılama sonucu daha sonra geldiğinde mevcut akışı izler. StackLayout ve RetainedPage yaşam döngüsü, bölüm scroll konumu ve devam eden işlemler korunur. Hardware, Drivers, Live Telemetry, Cooling, Monitor, Diagnostics, AI ve Ecosystem rota ölçüleri ayrıntı raporunda. Ecosystem ilk bölüm ziyareti, Hardware/Power/Ecosystem ortak Loader’ı üzerinden ölçüldü. Soğuk Drivers ilk swap medyanı 263,72 → 50,77 ms.

## 6. IPC ve GUI iş parçacığı

Control1 async salt okunur işlemleri mevcut TTL, birleştirme, bağlam yaşam süresi ve sahip nesli korumasını kullanır. Ayrıcalıklı sınırlar ve mutasyon çağrılarının sözleşmesi korunur. Tüm senkron IPC çağrılarının maliyet atfı ve taşınması **NOT TESTED**. GameMode sorguları benzersiz sahip adı, 2 s çağrı zaman aşımı, istek nesli ve yeni sahip bildirimi ile çalışır. Mandallı bir işlem veya harici servis aktivasyonu göndermez.

## 7. Sistem raporu, dialog ve format popup

İlk dialog karesi rapor tamamlanmadan çizilir. Platform taraması işçide, GPU verisi mevcut asenkron örnekleme yolunda, RAM okuması ve küçük JSON/Markdown/düz metin biçimlendirmesi GUI tarafında. GPU alanları yayımlanan geçerli örneğe dayanır. Kartlar ve üç biçim bir anlık görüntüden hazırlanır. Biçim seçimi yeni donanım taraması başlatmaz. Kapalı veya terk edilmiş dialog bekleyen raporu kopyalamaz. Dışa aktarılan alan kümesi ve mevcut yazma sınırları korunur. Komut medyanı 488,12 → 2,77 ms. İlk swap 500,35 → 15,30 ms. Rapor verisi 488,46 → 432,75 ms. Format popup 10,52 → 7,20 ms.

## 8. Rendering ve telemetri

Offscreen yazılım çiziminde kare kuyruğu işaretleri, sayfa geliş animasyonunun tam opaklık karesi ve Qt profiler izleri ayrı tutuldu. Frame swap aralıklarından fiziksel GPU süresi çıkarılmadı. Mevcut sınırlı telemetri geçmişi ve örnek geçerliliği kuralları kullanılır. Rapor beklerken sürekli boyama yapan bir animasyon devreye girmez. Gizli görünüm ve uzun süre ölçümleri ayrı raporda.

## 9. GameMode sağlayıcı sözleşmesi

Power görünümü kullanıcı D-Bus üzerinden GameMode genel durumunu gösterir. System Monitor yalnız kullanıcıya ait seçili sürecin durumunu mevcut başlangıç zamanı ve pidfd ile doğrulayarak sorgular. PID ya da süreç kimliği değişirse bekleyen sonuç atılır. PID tabanlı eyleme geri dönüş yok. Uygulama diğer istemci kayıtlarını başlatmaz veya bırakmaz. Gerçek GameMode hizmeti bu konuğa kurulu değildi. [Gaming & GameMode Compatibility Matrix](roc-perf-001/GAMING-COMPATIBILITY.md)

## 10. Oyun ve uygulama algılama

Mevcut süreç envanteri Steam App ID, Proton, Flatpak ve masaüstü kapsamı için süreç kanıtını kullanır. Keşif, çalışan süreç, GameMode kaydı ve profil tercihi ayrı tutulur. Yalnız süreç adı veya Wine yolu doğrulanmış kimlik sayılmaz. Gerçek oyun ve mağaza kataloğu **BLOCKED**.

## 11. Uygulama profilleri

Uygulama kimliğine profil amacı atama ve kalıcı tercih yerel fixture kapsamında **PASS**. Normal uygulamada sağlayıcı gözlemi ve tercihler kullanılabilir. Hold gönderme ve otomatik uygulama fiziksel doğrulama tamamlanana dek fixture ile sınırlı. Gerçek sağlayıcı profilleri mevcut Power görünümünde geri okunur. Gaming ve benzeri uygulama amaçları bir donanım yeteneği olarak sunulmaz. [Application Profile Lifecycle](roc-perf-001/APPLICATION-PROFILE-LIFECYCLE.md)

## 12. Profil sahipliği ve yaşam döngüsü

TuneD PPD’nin iki D-Bus adı aynı canlı servis sahibine çözülüyor. QEMU konuğunda API 0.23, etkin balanced, ilan edilen power-saver, balanced ve performance. Hold ve release imzaları ile sahiplik kuralları görüldü. Çoklu uygulama, harici hold, kullanıcı değişikliği, süreç kapanışı, sahip kopuşu, sahte suspend/resume ve termal öncelik yalıtılmış fixture kapsamında **PASS**. Gerçek hold, AC/batarya ve fiziksel suspend/resume **BLOCKED**.

## 13. CPU/GPU uyumluluğu

Konuğun DRM aygıtı virtio-pci. Fiziksel NVIDIA, AMD ve Intel GPU, multi-GPU ve hibrit topoloji, sürücü ve donanım kontrol uyumluluğu **BLOCKED**. Mevcut backend sınırları korundu.

## 14. Enerji yönetimi

ROC-PWR-001 AC ve güç profili geri okuması ve batarya geçerlilik sözleşmesi korunur. Toplam sistem gücü, batarya ömrü ve enerji tasarrufu için fiziksel sayaç karşılaştırması **BLOCKED**. [Resource & Energy Management Architecture](roc-perf-001/RESOURCE-ENERGY-ARCHITECTURE.md)

## 15. Sentinel runtime entegrasyonu

AI Runtime ve mevcut Sentinel IPC fixture’ları regresyon kapsamındadır. QEMU oturumunda varsayılan Sentinel daemon soketi yoktu. Canlı SEN-RT-001/SEN-MDL-002, aktif inference, süreç RSS ve model VRAM atfı **BLOCKED**.

## 16. HealthGuard ve kritik bildirimler

Control1 `ThermalAlertDetailed` sinyali kanıtlanan şiddeti taşır. Eski `ThermalAlert` eski istemciler ve oturum köprüsü için sürer. Yeni masaüstü istemcisi aynı sahibin uyumluluk sinyalini ikinci kez sunmaz. Eski daemon şiddet bilgisi vermediğinde KDE ayarlarında nötr sıcaklık olayı kullanılır. Sahte freedesktop sunucusunda kritik olay urg=2 ve süresiz, uyarı varsayılan zaman aşımıyla, eski şiddetsiz olay nötr olarak görüldü. Gerçek fiziksel Plasma ve üretim oturumu **BLOCKED**. Daemon 250 ms hedefi, 375 ms fixture sınırı, termal havuz ve monotonic gecikme/atım muhasebesi değişmedi.

## 17. DiagnosticsCenter

Mevcut teşhis şeması sağlayıcı kopuşunu, profil çakışmasını ve geri okuma farkını taşır. Fixture bu kanıtları doğrular. Fiziksel yükte teşhis davranışı **BLOCKED**. Yüksek oyun veya inference kullanımı tek başına arıza olarak gösterilmez.

## 18. Görsel kanıt

Yerel offscreen, 1280 × 800 ve koyu tema **PASS**. Görsellerde sanal konuğun sağlayıcı durumu var. [Power ve profil gözlem kapısı](roc-perf-001/screens/power-application-profiles.webp) · [Önceki Power ve GameMode kaydı](roc-perf-001/screens/power-gamemode.webp) · [Rapor bekleme durumu](roc-perf-001/screens/report-pending.webp) · [Hazır rapor](roc-perf-001/screens/report-ready.webp)

## 19. Uzun süreli performans

Bkz. [Long-Running Stability Report](roc-perf-001/LONG-RUNNING-STABILITY.md). Çok saatli test, canlı model envanteri değişimi ve uzun süreli üretim servis kopuşu **NOT TESTED**.

## 20. Otomatik regresyon

Ham loglar `build/roc-perf-001/` altında. İlk Release ve Debug koşularında yakalanan GameMode sahip değişimi yarışı giderildi. Yalıtılmış provider fixture seçili süreç pidfd’sini aldı. Üretim gözlem modunun talep göndermediği ve yalıtılmış modda hold yaşam döngüsü doğrulandı.

| Doğrulama | Sonuç |
| --- | --- |
| Release CTest | **PASS**, 32/32, 74,66 s |
| Debug ASan/UBSan CTest | **PASS**, 32/32, 94,21 s, leak detection etkin |
| QML, dört ölçek | **PASS**, her ölçekte 59/59 |
| DriverPage, dört ölçek | **PASS**, her ölçekte 10/10 |
| CoolingDialogs | **PASS**, 7/7 |
| Python paketleme | **PASS**, 16/16 |
| EN/TR/DE/ES | **PASS**, her katalogda 1.739 etkin QML anahtarı ve sıfır eksik çeviri |

Bu tam koşulardan sonra ana GUI girişinde dış hold nedeniyle arka planda süreç izleme başlatılması engellendi ve bir Power durum metni genelleştirildi. Son Release GUI smoke kontrolü 2/2 geçti.

| Termal koşul | Release | Debug ASan/UBSan | Sonuç |
| --- | ---: | ---: | --- |
| Regresyon baseline/yetki/envanter maksimumu, ms | 256 / 270 / 261 | 259 / 270 / 256 | 375 ms **PASS**, 250 ms **FAIL** |
| 900 ms güç gecikmesi, maksimum ms | 254 | 267 | 375 ms **PASS**, 250 ms **FAIL** |
| CPU rekabeti, maksimum ms | 267 | 275 | 375 ms **PASS**, 250 ms **FAIL** |
| 512 MiB resident tahsis, maksimum ms | 269 | 256 | 375 ms **PASS**, 250 ms **FAIL** |

Yük tablosu devralınan bağımsız CPU ve bellek koşularına dayanır. Tam regresyonda D-Bus main/deadline sınırı 60 s ve QML sınırı 30 s.

## 21. Fiziksel performans kabulü

**BLOCKED**. QEMU yazılım çizimi ve virtio DRM, NVIDIA/AMD/Intel oyun matrisi, 60 FPS, güç tüketimi, AC/batarya ve native/Proton FPS kabulü için kanıt değildir. [Fiziksel deney ve RC kapıları](roc-perf-001/RC-HANDOFF-CHECKLIST.md)

## 22. Değiştirilen dosyalar

- Backend ve IPC `systeminfoprovider.*`, `drivertransaction.*`, `gpumonitor.*`, `gamemodestatus.*`, `controlclient.*`, `dbusservice.*` ve `main.cpp`.
- Arayüz `Main.qml`, `DriverPage.qml`, `SystemPage.qml`, `SystemMonitorPage.qml`, dört dil kataloğu ve KDE bildirim dosyaları.
- Doğrulama `test_control_owner_handover.cpp`, `tst_resource_metrics.qml`, `tools/roc-perf/`, derleme kaydı ve bu teslim belgeleri.

## 23. Açık riskler

| Seviye | Durum | Açık kayıt |
| --- | --- | --- |
| P0 | BLOCKED | Bağımsız fiziksel termal koruma ve üretim daemon stall/kill doğrulaması. |
| P1 | FAIL | Daemon 250 ms çalışma hedefi. Tarihsel 500, 552 ve 603 ms sapmalarının kök nedeni açık. |
| P1 | BLOCKED | Canlı GameMode, uygulama bazlı profil ve geçici talep yaşam döngüsü. |
| P2 | FAIL | Tam platform envanteri medyanı 414,79 → 627,18 ms. |
| P2 | NOT TESTED | Bağlı/gecikmeli GUI-IPC atfı, soğuk dosya önbelleği ve fiziksel Wayland/yenileme hızı. |
| P3 | NOT TESTED | Uzun dil/tema/ölçek çapraz matrisi, erişilebilir ekran okuyucu doğrulaması ve çok saatli soak. |

## 24. ROC-PERF-001 kararı

Hedefli yerel uygulama iyileştirmeleri teslim edildi. Tam kapsam **BLOCKED**. Fixture başarıları fiziksel termal, enerji, oyun veya ürün kabulüne aktarılmaz.

## 25. ROC-RC-001’e geçiş uygunluğu

**BLOCKED**. [RC Handoff Checklist](roc-perf-001/RC-HANDOFF-CHECKLIST.md)
