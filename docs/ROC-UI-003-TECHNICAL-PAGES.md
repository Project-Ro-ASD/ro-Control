# ROC-UI-003 Teknik sayfalar ve telemetri deneyimi

## 1. ROC-UI-002 kapanışı

Kapanış commit’i `0f6efd0` (`feat(ui): introduce hybrid design system, adaptive sidebar shell and redesigned overview`). Çalışma ağacındaki ROC-UI-002 kaynakları, CMake kaynak kayıtları, testler, denetim ve tasarım belgeleri ile Türkçe, Almanca ve İspanyolca katalogları zaten yerel commit dizisindeydi. Application Shell dalı çeviri commit’lerine fast-forward ile ilerletildi. Kapanış commit’i üç karşılaştırmalı performans medyanını ve ölçüm koşullarını kalıcı belgeye ekledi. Geçici görseller ve derleme çıktıları Git dışında tutuldu. [ROC-UI-002 ölçümleri](ROC-UI-002-DESIGN-SYSTEM.md#roc-ui-002-kapanış-ölçümleri)

## 2. Ortak bileşenler

Mevcut `Theme.qml`, Ro-Theme renk rolleri ve `ControlMetrics` kullanılıyor. System modu Qt sistem paletini kullanıyor. Light ve Dark ürün paletlerinin rolleri korundu. `SectionPanel` ve `SurfaceCard` aynı yüzey, başlık ve alt başlık düzenini kullanıyor. `InfoRow` uzun metinleri sarıyor ve sayısal değerleri sağa hizalayabiliyor. `ViewSelector`, `DisclosureButton` ve `EmptyState` görev seçimi, teknik ayrıntı ve eksik veri davranışlarını paylaşıyor.

## 3. Kenar çubuğu

Sistem İzleyici, Canlı Telemetri ve Power için KDE ikon adları ve proje lisansı altındaki çizgi SVG yedekleri tanımlandı. Seçim göstergesi, kontrastı artırılmış grup başlıkları ve kompakt görünümde fare veya klavye odağıyla açılan araç ipuçları kullanılıyor. Tekrarlanan servis dipnotu kaldırıldı. Bağlantı durumu Overview ve ilgili servis özelliklerinde gösteriliyor. Marka varlıkları, OEM dinamik girişleri, sayfa kimlikleri ve KWin pencere dekorasyonu korundu.

## 4. Sayfalar

| Sayfa | Uygulanan değişiklikler |
| --- | --- |
| Overview | CPU, GPU ve Memory kartları ortak geçmişten mini grafik gösteriyor ve ilgili Canlı Telemetri görünümüne gidiyor. Ayrıntılı geçmiş açıldığında kartlar kompakt göstergelere dönüyor. Storage kartı dosya sistemi kapasitesini ve mevcut fiziksel I/O geçmişini ayrı gösteriyor. Ağ bölümünde geçerli verilerden ayrı RX/TX çizgileri var. Quick Access kısayolları korunuyor. |
| Hardware | Sistem bilgisi, CPU, RAM, anakart ve ürün yazılımı duyarlı kartlarda sunuluyor. İşletim sistemi değerleri sarılabilir satırlarda. GPU envanterinin altında uyumluluk durumu, özet ve açılır teknik kanıt var. |
| System Monitor | Processes, Storage ve Network bağımsız alt görünümler. Sanallaştırılmış süreç modeli ad, PID, CPU, bellek, kullanıcı ve duruma göre sıralanabiliyor. Arama ve kullanıcı filtresi sayfalamadan önce uygulanıyor. Seçili süreç ayrıntıları, servis ve günlük bağlantıları ile bağlamsal işlemler tablonun altında. Ağ adresleri açılır ayrıntıda. |
| Live Telemetry | Duyarlı kaynak seçici ve büyük zaman grafiği. CPU, aygıt kimliğiyle GPU, Memory, Storage ve arayüz seçimiyle Network. CPU topolojisi ve mantıksal işlemciler, GPU sağlayıcı ayrıntıları, RAM/swap/ZRAM/PSI, disk IOPS/gecikme ve ağ sayaçları mevcut örneklerden okunuyor. |
| Drivers | Ortak başlık, sağlayıcı durumu ve doğrulanmış paket güncelleme etiketleri, açılır çekirdek ve depo ayrıntıları. NVIDIA aygıtı ve kurulu yığını bulunmadığında NVIDIA tanılaması kapalı başlıyor. |
| Cooling | Sıcaklık izleme, fan kontrol hedefi, boş durum, ortak sıcaklık geçmişi, kanal görünümü ve mevcut profil/eğri düzenleyicisi. Etkin profilde servis geri okuması kullanılıyor. |
| Power | Doğrulanmış sistem profili ve sağlayıcının sunduğu seçenekler. CPU ve GPU güç okumaları desteklendikçe gösteriliyor. Çoklu batarya satırlarında doluluk, kapasite, sağlık, döngü, şarj/deşarj gücü ve ölçüm uygunsa süre tahmini var. OEM batarya yönetimi mevcut OEM sayfasına yönlendiriliyor. |
| OEM Device Center | Kimlik ve sağlayıcı özeti ortak başlık altında. Cihaz ve Kontroller ile Yetenekler ve Araçlar görünümleri, sağlayıcı tabanlı mevcut OEM kontrollerini grupluyor. |
| Local AI | Overview, Compute Runtimes, Local Models ve Permissions and Diagnostics. Kurulum, donanım, erişim, davranış doğrulaması ve Sentinel bilgileri kaynaklarına göre sunuluyor. Eşleşen donanımı olmayan çalışma ortamları açılır. |
| Services | Ortak başlık ve yüzey bileşenleri. Var olan sistem/kullanıcı kapsamı, arama, filtre, durum sayıları ve detay paneli korunuyor. Çalışma durumu ile açılış yapılandırması ayrı alanlarda. |
| Logs | Ortak başlık ve yüzey bileşenleri. Seçili birim, zaman ve öncelik filtreleri, monospace kayıtlar, sayfalama, kopyalama ve destek raporu korunuyor. Services geçişi aynı servis kimliğini kullanıyor. |
| RO-ASD Ecosystem | Yapılandırılmış çalışan çekirdek, Secure Boot, imza ve paket kanalı ayrıntıları. ro-Control GUI, daemon bağlantısı ve systemd ayrı. Sentinel bileşeni yerel kurulum ve doğrulanmış IPC durumunu gösteriyor. |
| Settings | Language, Appearance, Navigation, Accessibility ve Monitoring grupları. Erişilebilir switch’ler, temalı seçim kutuları ve aynı QSettings anahtarları. |

## 5. Mevcut işlevler

UEFI onayı, masaüstü ve aygıt eylemleri, DNF önizlemesi, tanılama ve destek raporları, sürücü transaction ve kurtarma akışları, fan eğrisi düzenleme, OEM araç devri ve Sentinel model işlemleri mevcut uygulama girişlerinden erişilebilir. Arayüz sistem denetimini mevcut sağlayıcılara iletiyor. Gerçek ayrıcalıklı işlemler doğrulama sırasında çalıştırılmadı.

## 6. Veri tutarlılığı

- Bellek kullanımı her iki sayfada `RamMonitor.metrics` örneğinden okunuyor. Geçerli sıfır bir ölçümdür.
- Overview ve Power aynı profil kaynağı seçimini kullanıyor. `Balanced` etiketi yalnızca doğrulanmış profil değerinden geliyor.
- Dosya sistemi kapasitesi ve fiziksel disk aktivitesi ayrı metrikler. Geçerli I/O ölçümü kapasitenin okunabilir olduğu anlamına gelmez.
- GPU sürücü sürümü, kernel bağlaması ve çalışma zamanı sağlayıcısı amaçlarına göre etiketleniyor. İzlenen GPU seçimi fan/güç kontrol hedefini değiştirmiyor.
- Secure Boot bilinmiyorsa imzasız modüle ilişkin sonuç `unknown`. Kesin engel olmadığı varsayılmıyor.
- Ekosistem bileşeni eksik durumu `Not found`, telemetri örneği eksik durumu `No sample` olarak çevriliyor. Sentinel açıklaması desteklenen IPC v1.1 kapsamına güncellendi.
- Fan ve GPU güç kontrolleri, geçerli örnek ve hizmet durumunu dikkate alıyor. Fan profili, uygulanan profil geri okunana kadar aktif işaretlenmiyor.

## 7. Güvenlik ve termal kapsam

Süreç işlemleri PID ve starttime doğrulamasından ve mevcut onaydan geçiyor. PID 1, uygulamanın kendi PID’si, çekirdek thread’leri, bitmiş süreçler ve fixture süreçleri için bağlamsal işlemler devre dışı. Öncelik artırma için seçilen hedefin mevcut kullanıcı yetkisi ve nice sınırı kontrol ediliyor. Fan hedefi, servis bağlantısı, sensör örneği, istek durumu ve termal geçersiz kılma bilgileri arayüzde kontrol ediliyor. Fan kontrol arka ucu, watchdog, Polkit ve journal erişim kapsamı mevcut uygulama yollarında çalışıyor.

## 8. Performans

İlk kullanımda teknik sayfa yüklemesi ve gezinme sırasında durumun korunması, Overview’de süreç taramasının kaldırılması, System Monitor alt görünümüne göre kaynak çalıştırma ve tek görsel güncellemede geçmiş değişikliklerini biriktirme uygulandı. Boş ya da görünmeyen grafikte çizim planlanmıyor. Zaman damgalı ortak geçmiş, geçersiz örnek ve örnekleme aralarındaki kesintileri koruyor. Saklama penceresi 5 dakika ve metrik başına en çok 1.202 örnek.

1280 × 800, %100 ölçek, yalıtılmış Qt offscreen yazılım çizimi. Her ikili üç kez, sırayla ölçüldü. İlk kare Qt başlangıcından ilk `frameSwapped` sinyaline kadar, CPU 3–10. saniyelerde süreç sayaçlarından, RSS 10. saniyede ölçüldü.

| Release | İlk kare medyanı | Boşta CPU medyanı | RSS medyanı |
| --- | ---: | ---: | ---: |
| ROC-QA-001, önceki rapor | 882 ms | %0,86 | 143,6 MiB |
| ROC-UI-002, önceki rapor | 785 ms | %1,86 | 150,9 MiB |
| ROC-UI-002, bu oturum | 875 ms | %0,86 | 150,9 MiB |
| ROC-UI-003, son derleme | 309 ms | %0,29 | 108,1 MiB |

Bu oturumda ROC-UI-002 CPU değerleri %0,86–%1,00 aralığındaydı. ROC-UI-003 üç koşuda da %0,29 ölçüldü. Ölçümler değişikliklerin toplam etkisini gösteriyor. Her optimizasyon için ayrı etki ölçülmedi.

## 9. Yerleşim ve HiDPI

Duyarlı yerleşimler ve gerçek Release pencere kareleri, Qt yazılım çiziminde 1024 × 768, 1280 × 800, 1440 × 900 ve 1920 × 1080 mantıksal boyutlarda incelendi. Temsilî kareler %100, %125, %150 ve %200 ölçek, koyu/açık/sistem modu, kompakt kenar çubuğu ve Türkçe/Almanca metinleri kapsıyor. KDE Wayland pencere örneği de alındı.

## 10. Çeviri ve erişilebilirlik

ROC-UI-003 ile eklenen 167 ileti üç çeviri kataloğuna eklendi. Mevcut altyapı bazı teknik sağlayıcı açıklamalarını ham İngilizce kanıt metni olarak taşıyor. Sayfa başlıkları, durum etiketleri, komut adları ve araç ipuçları çeviri kapsamına alındı. Odak ve seçim renk dışında da belirgin. Klavye ile sayfa ve tablo denetimleri kullanılabiliyor. Grafiklerde örnekler ok tuşlarıyla inceleniyor.

## 11. Derleme ve test kapsamı

C++ regresyonları süreç sayfalaması, fixture süreçlerinin işlem uygunluğu ve bilinmeyen Secure Boot altında imzasız modül durumunu kapsıyor. QML senaryoları sayfa kimlikleri, tembel yükleme, kart yönlendirmeleri, OEM ve Services → Logs geçişi, tema, geçerli sıfır, grafik inceleme ve süreç onayını kapsıyor. İzole D-Bus fixture’ları mevcut güç profili ve arka ışık yazma/geri okuma testlerinde kullanıldı.

| Doğrulama | Sonuç |
| --- | --- |
| Release / Debug ASan ve UBSan derlemeleri | Başarılı |
| Release / Debug CTest tam paket | Her biri 29/29 |
| Son Overview değişikliği sonrası seçili Release / Debug CTest | Her biri 3/3 |
| QML / Python | 25/25 ve 16/16 |
| İzole güç ve arka ışık fixture’ları | Release ve Debug başarılı |
| `git diff --check` | Temiz |

İlk sanitizer koşusunda Qt’nin ekli `StackLayout` özelliğiyle tetiklenen QML sızıntısı, yükleme koşulu sayfa kimliğine bağlanınca kayboldu. LeakSanitizer etkin tutularak QML ve tam Debug paketi yeniden geçti. Release ekran görüntüsü sırasında örnekleyicilerin etkinliği her sayfa kimliği ve System Monitor alt görünümü için denetlendi.

## 12. Release ekran görüntüleri

`build/roc-ui-003/screenshots/isolated/` 39 gerçek Release uygulama karesini içerir. `build/roc-ui-003/screenshots/fixtures/` GPU, iki batarya, OEM ve süreç fixture’larına ait dört uygulama karesini içerir. Test ortamında özel ağ/journal içeriği ve gerçek sistem D-Bus adresleri pencereye aktarılmaz. KDE Wayland örneği de uygulamanın kendi Qt Quick yüzeyinden yakalandı.

## 13. Çalıştırılamayan doğrulamalar

Orca ile uçtan uca sesli ekran okuyucu doğrulaması ve gerçek donanım/paket değişiklikleri kapsam dışında kaldı. Dolu Sentinel model listesi ve servis üzerinden yazılabilir fan kanalı için Release ekran görüntüsü üretilmedi. Sentinel IPC ve fan güvenliği mevcut otomatik fixture testleriyle doğrulandı.

## 14. Açık sorunlar

Depo genelinde ROC-UI-002 ile aynı 13 dosyada clang-format ihlali var. Biçimlendirme ayrı çalışma olarak duruyor. Doğrulama temel sayfa setini ve temsilî varyantları kapsıyor. Tam sayfa × dil × tema × ölçek matrisi açık. Hizmete bağlı yerleşimler için gerçek aygıt okumaları ve erişilebilirlik saha testi açık.

## 15. ROC-UI-004 için devir

Orca ve AT-SPI ile klavye/ekran okuyucu turu, gerçek çoklu GPU ve fan kanalı olan bir sistemde görsel doğrulama, bağlı Sentinel model ve çalışan systemd günlükleriyle okunabilirlik turu ve temsilî HiDPI kapsamının genişletilmesi.

## 16. Git

Dal `feat/roc-ui-003-technical-pages-redesign`. ROC-UI-003 çalışma ağacında commit edilmemiş durumda. Önerilen commit `feat(ui): redesign technical control pages and unify telemetry user experience`. Tam diff istatistiği ve durum çıktıları `build/roc-ui-003/` altında tutulur.
