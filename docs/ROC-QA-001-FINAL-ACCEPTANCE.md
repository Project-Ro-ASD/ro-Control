# ROC-QA-001 · Arayüz kabulü ve sürüm hazırlığı

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

**Fiziksel donanım ve entegrasyon kabulüne geçilebilir. Genel sürüm onayı BLOCKED.** NVIDIA, AMD ve Intel fiziksel donanımı, OEM kontrol yolları, Sentinel ve Ro-Store uçtan uca kabulü, RO-Kernel ve Secure Boot doğrulaması açık. Bu rapordaki otomatik ve sanal makine sonuçları ilgili kapsam için geçerlidir.

**Denetim tarihi** 10 Aralık 2026.

## Git ve ROC-UI-005 kabulü

| Kontrol | Durum | Kanıt |
| --- | --- | --- |
| Başlangıç dalı ve HEAD | PASS | `feat/roc-ui-005-final-refinement`, `8fbfc202675479b0dfeef89671f1e2f8a3d71849`. İndeks boştu. 28 değiştirilmiş ve 2 izlenmeyen dosya önceki ROC-UI-005 dosya listesiyle eşleşti. |
| Önceki çalışmaların korunması | PASS | `868a3c5` (ROC-UI-003), `d2ba6b5`, `4603bab` (biçimlendirme) ve `8fbfc20` (ROC-UI-004) atalar olarak duruyor. |
| ROC-UI-005 kabulü | PASS | 30 dosyanın farkı incelendi. Ayrı commit `8e95486` ile kapatıldı. Release ve ASan/UBSan CTest 29/29, QML her ölçekte 36/36, Python 16/16. Dört dilde 1.432 etkin QML iletisi yeniden çıkarılıp doğrulandı. |
| ROC-QA-001 bitişi | PASS | `qa/roc-qa-001-release-readiness`, HEAD `8e95486`. QA düzeltmeleri ve bu rapor çalışma ağacında incelemeye hazır. Push, merge, tag, release ve geçmiş değişikliği yapılmadı. |

## Bulunan hatalar ve düzeltmeler

| Bulgu | Düzeltme ve doğrulama |
| --- | --- |
| **P2 · Grafikte bayat dönem boyunca çizgi devam edebiliyordu.** Bağlantısı kesilen ağ arayüzü her yenilemede silinip tekrar oluşuyor ve zaman damgasız kayıtlarda cihaz bilgisi birikebiliyordu. | Örnek yaş sınırına ulaşınca çizgi bölünüyor. Bağlantısı kesilmiş arayüzde geçerli eski örnekler pencere içinde tutuluyor, yeni hız gösterimi kesiliyor. Kaldırılan ağ ve disk kimliklerinin durumu ve geçmişi temizleniyor. Yeni ve genişletilen QML regresyonları bunu kapsıyor. |
| **P2 · Kart ve grafik okumaları karşılaştırılırken örnek zamanı belirsizdi.** | Grafik açıklaması gösterilen son grafik örneklerini adlandırıyor. Kartlar güncel ölçüm ve geçerlilik durumunu koruyor. Bir ölçüm süresi henüz tamamlanmadığında iki alanın ayrışması beklenen davranış. Ok tuşlarıyla örnek zamanı ve değeri incelenebiliyor. |
| **P2 · Power sayfası %101 kapasiteyi gösterebiliyor, tam kapasite değeri sıfırken yapay 0 saniye üretebiliyor ve çevre birimi bataryasını sistem bataryası sayabiliyordu.** | Kapasite 0–100 aralığında doğrulanıyor. Tahmin için pozitif tam kapasite ve geçerli enerji/güç alanları gerekiyor. Sistem dışı `scope=Device` aygıtları eleniyor. Gerçek %0 ve geçerli 0 saniye korunuyor. Beş sistem paketi ve bir çevre birimi içeren C++ fixture’ı ile doğrulandı. |
| **P2 · Ekosistem kartlarında çalışma, bağlantı ve protokol durumu birbirine karışıyordu.** Özellikle erişilebilir ama uyumsuz bir Sentinel, çalışır durum ve doğrulanmış protokol bakımından ayrı değerlendirme gerektiriyor. | Altı alan ayrı gösteriliyor. Geniş yüzeyde iki sütun kullanılıyor. Teknik açıklama, sözleşme sürümü, kontrol zamanı, systemd bağlantısı ve Sentinel yetenekleri açılabiliyor. Depo kanalları tanımlı, yapılandırılmış ve etkin olarak ayrı sayılıyor. |
| **P3 · Power, Drivers, Local AI ve Ecosystem içinde bazı durumlar İngilizce veya makine kodu olarak görünüyordu.** | Güç kaynağı, modül imzası, Güvenli Önyükleme durumu, mağaza devri ve Local AI çalışma zamanı özeti için çevrilen sunum kullanılıyor. Teknik kimlik ve veri değerleri korunuyor. |

Değişiklikler. `src/backend/monitor/devicemanagement.cpp`, `src/qml/components/{TelemetryBuffer,TelemetryChart}.qml`, `src/qml/pages/{AiRuntimePage,DriverPage,SystemPage}.qml`, `i18n/ro-control_{en,tr,de,es}.ts`, `tests/qml/{tst_monitoring_experience,tst_resource_metrics}.qml`, `tests/test_system_integration.cpp` ve bu rapor. Donanım yazma yetkileri, Polkit ve IPC sözleşmelerinde değişiklik yok.

## Kabul matrisi

| Kabul kriteri | Durum | Ortam ve kanıt |
| --- | --- | --- |
| Overview, Hardware, System Monitor, Live Telemetry, Drivers, Cooling, Power, Local AI, Services, Logs, RO-ASD Ecosystem, Settings | PASS | 960 × 600 mantıksal boyutta Release uygulamasının dört dil ve ölçek birleşimindeki üst görünümü. OEM ayrıca ASUS fixture’ı ile açıldı. |
| Kart, durum, başlık, ortak kontroller ve temalar | PASS | Açık, koyu ve sistem paleti. KDE üstünde Wayland pencere açılışı da kontrol edildi. |
| Küçük pencere, alt içeriğe erişim | PASS | 960 × 600 ve %200 Almanca koşusunda kaydırılabilir ana görünümler son konumlarına ulaştı, yatay taşma ölçülmedi. Services ve Logs boş durum yerleşimi görüldü. Dolu liste/ayrıntı için tüm dillerde manuel tur NOT TESTED. |
| Overview özetleri, geçerli sıfır, eksik, bekleyen, bayat ve geçersiz örnekler | PASS | QML fixture’ları, canlı yerel CPU ve RAM, ayrıca disk/ağ fixture’ı. Grafik ve kart farklı örneklerden okunabildiği için eşitlik şartı uygulanmadı. |
| 30, 60 ve 300 saniye | PASS | QML seçici ve klavye kontrolü, zaman ekseni ve filtre sınırları, 330 saniyelik gerçek süreç ölçümü. |
| Servis yokken yerel telemetri | PASS | İzole Release CPU/RAM ölçümleri ve 330 saniyelik canlı CPU grafiği, Control1 bağlantısı kapalıyken çalıştı. |
| Control1 servisinin kesilmesi ve yeniden bağlanması | PASS | İzole D-Bus oturumunda başlatılan daemon durdurulup yeniden başlatıldı. Bağlantı durumu açık → kapalı → açık olarak değişti. Yerel CPU tamponu kesinti sırasında 2’den 5’e ve yeniden bağlantıda 7 örneğe ilerledi. VM sistem birimiyle aynı akış BLOCKED. |
| GPU ve disk kimlikleri, cihaz geçişleri | PASS | QML ve C++ fixture’larında farklı GPU kimliği ve aynı disk adının yeni nesille tekrar kullanılması. Gerçek çoklu GPU ayrı açık görev. |
| System Monitor arama, kullanıcı filtresi, sıralama ve sayfalama | PASS | C++ süreç fixture’ları. Almanca dahil dört dilde sütun ve tablo düzeni kontrol edildi. İşlem komutları C++ testinin kendi alt sürecini veya fixture’ı hedefledi. |
| System Monitor klavye, erişilebilir adlar ve sanallaştırma | PASS | Qt Quick klavye testleri ve AT-SPI odak/isim olayları. 5.000 kayıtlı fixture’da sayfa başına 50 kayıt ve 19 ListView öğesi ölçüldü. |
| Ağ adreslerinin varsayılan gizliliği | PASS | Varsayılan filtre ve açma denetimi kaynakta incelendi. AT-SPI ağ adresleri seçeneğini kapalı gösterdi. |
| OEM Supported, Read-Only, Unsupported, Unavailable, Vendor Tool | PASS | ASUS sysfs/DMI ve QML sağlayıcı fixture’ları. Sağlayıcı kimliği ile kabiliyet ve kontrol modu ayrı değerlendirildi. Donanımda OEM doğrulaması BLOCKED. |
| Power tekli/çoklu batarya, şarj/deşarj/dolu/bilinmeyen/yok | PASS | Tekli C++ ve çoklu C++/QML fixture’ları, paket bulunmayan VM görünümü. Enerji, sağlık, döngü, güç ve süre için geçerli, geçersiz ve sıfır örnekler ayrı kontrol edildi. |
| Cooling watchdog, sıcaklık sınırı, fan/power yetkilendirmesi | PASS | Fan, HealthGuard, PowerController ve özel D-Bus testleri. Fiziksel sensör ve aktüatör kabulü BLOCKED. Paralel koşudaki termal zamanlama sapması aşağıda kayıtlı. |
| Ekosistem altı ayrı alan ve ayrıntı açma | PASS | QML durum regresyonu ve Release görünümü. Kanal sayısı yalnız yerel yapılandırmayı tanımlar. |
| Bileşenler kurulu değilken sistem kararlılığı | PASS | VM’de paket ve servis sorguları, izole Release sayfa açılışı, C++ entegrasyon fixture’ları. |
| EN/TR/DE/ES QML katalogları | PASS | Her dilde 1.445 etkin anahtar, eksik veya bitmemiş 0. |
| Uygulama genelinde tüm dinamik metinler | FAIL | Ad, sürüm, ID veya özgün kanıt olmayan bazı backend açıklamaları İngilizce kalıyor. Örneğin Drivers altındaki Ro-Store gerekçesi ile donanım sağlayıcısı uyumluluk gerekçeleri. |
| Yerel yüzde, ondalık, sıcaklık, enerji ve birim biçimleri | PASS | Genel metrikler, telemetri, süreç tablosu ve batarya örnekleri. Diğer teknik ayrıntılardaki tüm biçimlendirme dalları NOT TESTED. |
| Fixture ekran görüntüsü işaretleri | PASS | Fixture karelerinde `TEST DATA / TEST VERİSİ`, izole matriste izole QA bandı yer alıyor. |
| %100, %125, %150, %200 | PASS | Qt ölçek faktörü 1, 1.25, 1.5, 2. Her ölçekte 38/38 QML. Ekran görüntülerindeki uygulama alanı sırasıyla 960 × 600, 1200 × 750, 1440 × 900 ve 1920 × 1200 fiziksel piksel. |
| Orca ve AT-SPI | PASS | Gerçek KDE/Wayland, Orca 51.2 ve AT-SPI2 2.62.2. Orca navigasyon düğmelerini, süreç aramasını, kullanıcı filtresini, süreç adı/PID satırını ve grafikte iki farklı örnek zamanı/değerini konuşma çıkışına iletti. Klavye olayları Qt üzerinden gönderildi. Fiziksel ses ve tüm kontrolleri kapsayan manuel tur NOT TESTED. |
| Fiziksel GPU/OEM/batarya/fan/Secure Boot | BLOCKED | VM’de virtio grafik, fiziksel fan ve batarya yok. Aşağıdaki fiziksel kabul görevleri gerekiyor. |
| Sentinel, Ro-Store ve RO-Repo canlı kabulü | BLOCKED | Sentinel servisi, Ro-Store ve RO-Repo paketleri veya yapılandırılmış kanallar gözlenmedi. Gerçek protokol uçları ve paket kaynağı gerekli. |
| İlk kare, boşta CPU, RSS, uzun telemetri, sayfa geçişi, büyük liste | PASS | Üç tekrar, 330 saniyelik CPU grafiği ve 5.000 süreç fixture’ı. Hızlandırılmış fiziksel GPU ölçümü BLOCKED. |
| Sürücü/paket/kernel kurulumu ve gerçek donanım yazma | PASS | Bu işlemler yürütülmedi. Yazma senaryoları yalnız izole D-Bus ve dosya fixture’larında sınandı. |

## Otomatik sonuçlar

| Paket | ROC-UI-005 | QA son durum |
| --- | --- | --- |
| Release CTest | 29/29 PASS | 29/29 PASS |
| Debug ASan/UBSan CTest | 29/29 PASS | 29/29 PASS (seri son koşu) |
| QML %100 / %125 / %150 / %200 | Her biri 36/36 PASS | Her biri 38/38 PASS |
| Python paketleme ve yardımcı program | 16/16 PASS | 16/16 PASS |
| İzole D-Bus güç profili ve parlaklık yazma/geri okuma | Release ve Debug PASS | Release ve Debug PASS |
| Tema kaynak kontrolü ve `git diff --check` | PASS | PASS |

CTest özel D-Bus oturumu, çalışma başına ayrı XDG dizinleri ve offscreen QML kullandı. Debug çalıştırmasında ASan sızıntı kontrolü ve UBSan hata kesmesi etkindi. Yeni C++ batarya testi iki derlemede de geçti. Paralel Debug koşusunda tek bir GPU termal örnekleme aralığı yetkilendirme sırasında 552 ms ölçüldü (eşik 375 ms). Seri tekrarda 266 ms ölçüldü ve son derlemenin seri paketi de 29/29 geçti. Eşik değiştirilmedi. Son seri koşuda taban, yetkilendirme ve envanter boşlukları sırasıyla 268, 266 ve 256 ms.

## Ortam ve yerelleştirme

Fedora KDE 45, aarch64, Linux `7.3.8-300.fc45.aarch64`, Qt 6.11.2. Varsayılan komut ortamı bir container. İzinli salt okunur sorgularda dış ortamın QEMU sanal makinesi, PID 1’in systemd ve aktif KDE oturumunun Wayland olduğu doğrulandı. VM’de UPower aktif, ro-Control sistem/kullanıcı birimleri, güç profili daemon’u ve Sentinel kullanıcı servisi bulunamadı. `systemctl is-system-running` sonucu `degraded`. Grafik sağlayıcısı virtio sanal GPU bildirdi. Bu katmanlar fiziksel donanım kanıtı sağlamıyor.

| Dil | Katalog | Release görünümü |
| --- | --- | --- |
| İngilizce | 1.445/1.445 | Koyu, %100. |
| Türkçe | 1.445/1.445 | Açık, %125. Batarya fixture’ında çevrilen güç kaynağı ve batarya alanları. |
| Almanca | 1.445/1.445 | Sistem, %150. Dolu süreç tablosunda “Benutzer”, “Zustand”, arama ve ondalık virgül. |
| İspanyolca | 1.445/1.445 | Koyu, %200. Ekosistem ve telemetri durumları. |

Denetlenen durum etiketleri.

| İngilizce | Türkçe | Almanca | İspanyolca |
| --- | --- | --- | --- |
| Battery | Pil | Akku | Batería |
| Unknown | Bilinmiyor | Unbekannt | Desconocido |
| Unverified | Doğrulanmadı | Nicht verifiziert | Sin verificar |
| Unavailable | Kullanılamıyor | Nicht verfügbar | No disponible |
| Not supported | Desteklenmiyor | Nicht unterstützt | No compatible |
| Read-Only | Salt okunur | Schreibgeschützt | Solo lectura |
| Connection lost | Bağlantı kesildi | Verbindung verloren | Conexión perdida |

## Performans

1280 × 800 Release, üç tekrar. İlk kare, uygulama başlangıç kancasından ilk `frameSwapped` sinyaline kadar. CPU, 3 saniye ısınma sonrası 7 saniyelik işlem zamanı. RSS, pencere sonunda okundu. Her iki yazılım çiziminde de uygulama veriyolları izole edildi. KDE sütununda kareler gerçek Wayland birleştiricisine sunuldu. Ölçümler VM yüküne duyarlıdır. Son küçük ekosistem yerleşim düzenlemesi performans senaryosunun varsayılan Overview yoluna dokunmadı.

| Ölçüm | Bildirilen ROC-UI-005 referansı | Bağımsız ROC-UI-005 | QA offscreen | QA KDE Wayland, Qt Quick software |
| --- | ---: | ---: | ---: | ---: |
| İlk kare, medyan | 327 ms | 538 ms | 458 ms | 363 ms |
| Boşta CPU, medyan | %0,29 | %0,86 | %0,43 | %0,57 |
| RSS, medyan | 111,80 MiB | 112,34 MiB | 111,41 MiB | 124,28 MiB |

QA offscreen ilk kare dağılımı 332–649 ms, ROC-UI-005 yeniden ölçümü 325–590 ms. QA medyanı bağımsız ROC-UI-005 koşusundan 80 ms düşük ve bildirilen referanstan 131 ms yüksek. Ölçüm dağılımları örtüşüyor ve çalışmalar farklı zaman dilimlerine ait. Kod değişikliğinin katkısı belirsiz.

- **330 saniye canlı CPU grafiği.** QA telemetri düzeltmelerini içeren Release derlemesinde 330,2 saniye boyunca 1.313 sunulan kare, ortalama %1,71 işlem CPU’su ve 117,36–120,46 MiB RSS. Son RSS 119,48 MiB. 30/60/300 saniye pencerelerinde sırasıyla 30/60/300 geçerli örnek vardı. Son 20 saniyede tampon 300 örnekte sabit kaldı. Kare sayısı toplam pencere sunumlarına ait, Canvas çizim çağrıları ayrı ölçülmedi. Uzun koşudan sonra yapılan batarya ve ekosistem düzenlemeleri ölçüm yolunu değiştirmedi.
- **Sayfa geçişi ve büyük liste.** İlk ziyaretlerde istekten ilk sunulan kareye 8–337 ms. 5.000 sentetik kayıt, 50 satırlık sayfa ve 19 oluşturulan liste öğesi. İlk süreç sayfası 1.548 ms sonra yapılan ilk kontrolde hazırdı. Sonraki sayfa 50, belirli ad araması 1 sonuç verdi. Bu koşuda RSS 156,99–161,09 MiB. İzole Debug performans testinde asenkron süreç+CPU yenilemesi sırasında olay döngüsü sapması 5 ms ölçüldü.
- **KDE.** Etkin Wayland oturumunda üç yazılım çizimi ölçümü yapıldı. Grafik hızlandırmalı gerçek KDE yolu fiziksel donanım kabulüne bağlı.

## Ekran görüntüleri

- Açık tema · Türkçe · %125 (`../build/roc-qa-001/screenshots/overview-qa-light-125-tr.png`)
- Koyu tema · İngilizce · %100 (`../build/roc-qa-001/screenshots/overview-qa-dark-100-en.png`)
- Sistem teması · Almanca · %150 (`../build/roc-qa-001/screenshots/monitor-processes-qa-system-150-de.png`)
- Ekosistem · İspanyolca · %200 (`../build/roc-qa-001/screenshots/ecosystem-qa-dark-200-es.png`)
- ASUS fixture (`../build/roc-qa-001/screenshots/oem-capabilities-qa-asus-test.png`) · Çoklu batarya fixture (`../build/roc-qa-001/screenshots/power-qa-battery-test.png`) · Dolu süreç tablosu fixture (`../build/roc-qa-001/screenshots/monitor-processes-qa-process-test.png`)
- 30 sn (`../build/roc-qa-001/screenshots/telemetry-cpu-qa-range-30.png`) · 60 sn (`../build/roc-qa-001/screenshots/telemetry-cpu-qa-range-60.png`) · 300 sn (`../build/roc-qa-001/screenshots/telemetry-cpu-qa-range-300.png`)
- Release ekran görüntüleri arşivi (`../build/roc-qa-001/ROC-QA-001-screenshots.zip`) · Test ve ölçüm günlükleri (`../build/roc-qa-001/logs`)

Arşivde 74 PNG var. Görseller ve ham günlükler Git tarafından yok sayılan `build/roc-qa-001/` altında.

## Açık kabul görevleri ve riskler

| Öncelik | Durum | Açık görev |
| --- | --- | --- |
| P0 | PASS | İncelenen kapsamda P0 bulgu saptanmadı. |
| P1 | BLOCKED | Fiziksel NVIDIA, AMD ve Intel ile sağlayıcı, kimlik, sensör geçerliliği ve yeniden örnekleme. Çoklu GPU’da ayrı aygıt geçmişi ve askıdan dönüş. |
| P1 | BLOCKED | Fiziksel fan ve sıcaklık sensörleri, tekli/çoklu sistem bataryası, ASUS ve diğer OEM modellerinde salt okunur doğrulama. Yetkili donanım kontrol kabulü ayrı fiziksel aşamada. |
| P1 | BLOCKED | RO-Kernel Stable/Experimental açılışı, çalışan ve sonraki kernel, kernel-devel, gerçek Secure Boot ve modül imza denetimi. |
| P1 | BLOCKED | Gerçek Sentinel aynı kullanıcı altında IPC/model kataloğu ve izin verileri. Ro-Store Navigation1 ile paket seçimine geçiş. RO-Repo kanal, mimari, imza ve indeks güncelliği kabulü. |
| P1 | NOT TESTED | Önceki takip raporunda kayıtlı PID tabanlı öncelik işlemi yarış aralığının sürüm değerlendirmesi. Bu görevde süreç kimliği doğrulama mekanizmasına dokunulmadı. |
| P2 | NOT TESTED | Tam gezinme ve fiziksel ses kabulü. Fiziksel KDE oturumunda Orca ve Speech Dispatcher ile Tab/Shift+Tab, süreç arama/sıralama/satır seçimi, grafik ok tuşlarıyla zaman/değer ve kaydırma sırasında odağı dinle. Dört dil için doğru konuşma profilini kullan. |
| P2 | FAIL | Dinamik kullanıcı açıklamalarında kalan İngilizce metinler. Dört dilde durum düzeltmesi ve teknik kanıt alanlarının ayrı doğrulanması gerekiyor. |
| P3 | FAIL | Ağır eşzamanlı yük altındaki bir sanitizer koşusunda termal fixture zamanlama bütçesi aşıldı. Seri koşular geçti. Fiziksel yük altı termal süreklilik ölçümü açık. |
| P3 | NOT TESTED | Fiziksel KDE GPU hızlandırmasıyla uzun zamanlı kaynak kullanımı, genişletilmiş tüm alt görünümlerde manuel klavye turu ve tüm temaların tüm ölçeklerle çapraz matrisi. |

Önceki takip kaydı. [ROC-QA-001 sürüm öncesi takip](ROC-QA-001-RELEASE-FOLLOW-UP.md)
