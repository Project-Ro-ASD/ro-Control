# ROC-UI-006-R2 sonuç raporu

## Kabul kararı

**Yerel AAA ürün kabulü FAIL. Üretim kabulü BLOCKED. ROC-PERF-001'e geçiş kabulü FAIL.** 4K Overview ve Services ilk bağlantı düzeltmeleri aşağıdaki dar kapsamlı kabullere sahiptir. Bütün aktif buton durumlarının, özel popup'ların, bazı ayar formlarının, donanım dışı hata yollarının ve yerel erişilebilirliğin ürün genelinde kabulü açık.

## Git ve referanslar

| Kontrol | Başlangıç | Bitiş |
| --- | --- | --- |
| Dal | `feat/roc-ui-006-consistency-service-cleanup` | Aynı dal |
| HEAD | `b90e350fb43d9ad8f3b76f8b65090e6bddb4f0a4` | Aynı HEAD |
| İndeks | Boş | Boş |
| Çalışma ağacı | Temiz | R2 kaynakları, testleri ve kanıtları çalışma ağacında |

`d0bf3fe401b8c9eddde923584c3fcd56003dc942` biçimlendirme commit'i ve `5979921` kapanış commit'i geçmişte. İlk turun kaynakları, testleri ve belgeleri `b90e350` altında commit edilmişti. Referans GUI ikilisi ilk raporun SHA-256 değeriyle eşleşti. İkinci turun karşılaştırması bu ikiliyle yapıldı. Push, merge, force push, tag ve release işlemi yapılmadı.

Depoda sekiz referans belgesi ve ilk sonuç raporu var. Orijinal ilk tur promptunun bağımsız metni bulunamadı. Matris ilk raporu, sekiz eki, mevcut kodu ve R2 isteğini karşılaştırır. Bu nedenle ilk prompta karşı birebir izlenebilirlik **NOT TESTED**.

- [İlk sonuç raporu](ROC-UI-006-RESULTS.md) ve [UI/UX denetimi](roc-ui-006/UI-UX-AUDIT.md)
- [Servis durumları](roc-ui-006/SERVICE-STATUS.md), [tasarım sistemi](roc-ui-006/DESIGN-SYSTEM.md), [hareket](roc-ui-006/MOTION-DESIGN.md) ve [bileşenler](roc-ui-006/COMPONENT-REFERENCE.md)
- [Legacy cleanup](roc-ui-006/LEGACY-CLEANUP.md), [görsel kabul](roc-ui-006/VISUAL-ACCEPTANCE.md) ve [performans](roc-ui-006/PERFORMANCE.md)

## Açık kabul matrisi

| Gereksinim | Uygulama sınıfı | R2 kanıtı ve kalan kabul | Karar |
| --- | --- | --- | --- |
| Overview 4K ve adaptive grid | Uygulandı ve doğrulandı | Overview 1/2/4 metrik sütunu, en fazla 1440 birim içerik, paylaşılan çalışma alanında 1920 birim sınır ve grafik için 100–220 birim aralık. Test, 3840 × 2160 mantıksal pikselle sınırları doğruluyor. | PASS |
| Diğer rotalarda genişleme ve taşma | Kısmen uygulandı | Ortak çalışma alanı sınırı tüm rotalara uygulanıyor. Her alt görünüm, dropdown ve uzun metin birleşimi doğrulanmadı. | NOT TESTED |
| Services ilk bağlantı ve kayıp | Uygulandı ve doğrulandı | Sistem ve kullanıcı kapsamlarında bağımsız başarılı liste kanıtı. Bağlanma, başarısız ilk istek, eksik sağlayıcı, kopuş, yeniden bağlanma, yetki reddi ve boş liste ayrı. Bkz. aşağıdaki servis matrisi. | PASS |
| Control1 protokol ve yeniden deneme | Kısmen uygulandı | Async introspection üç okuma metodunun `s → s` imzalarını doğruluyor. Önceki başarı, sahiplik ve protokol durumu ayrı. Tekrarlanan Retry ve geç sahip fixture'ı çalışıyor. Çakışan bağımsız istemci istekleri ve introspection için D-Bus politika reddi ayrı doğrulanmadı. | NOT TESTED |
| Kurulu RPM ve D-Bus aktivasyonu | Ortam nedeniyle engellendi | Geçici CMake kurulumunda aktivasyon, birimler ve sistem bus politikası var. Fedora üzerinde gerçek RPM ve systemd aktivasyonu için uygun doğrulanmış izole üretim ortamı yok. | BLOCKED |
| Ortak renk, tipografi, spacing ve responsive ölçüler | Kısmen uygulandı | Mevcut Theme, RoTokens ve ControlMetrics kullanıldı. Native ve özel kontrol yüzeyleri ürün genelinde tek tek doğrulanmadı. | NOT TESTED |
| Global etkileşim ve işlevsel varyantlar | Kısmen uygulandı | Services ve OEM ortak eylem bileşenine taşındı. Stop tehlike tonu, seçim ve klavye odağı korunuyor. Her dinamik kontrol örneğinin işlevi, yükleme, yetki ve görsel durum izi açık. | NOT TESTED |
| Kartlar, formlar ve liste bileşenleri | Kısmen uygulandı | Overview kart genişliği ve yükseklik dengesi ile Services eylem sarımı düzeltildi. Metrik değişiminde titreşim ve her forma ilişkin klavye/hata incelemesi açık. | NOT TESTED |
| Dialog ve bildirim sistemi | Kısmen uygulandı | ThemedDialog sayfa dialoglarına ortak palet, yüzey ve hareket verdi. Sayfa gizlenirse açık dialog kapanır. İşlem uyarıları tam metni sarıyor. Özel popup'ların, her onay türünün ve bildirim davranışının kabulü açık. | NOT TESTED |
| Motion ve Reduced Motion | Kısmen uygulandı | Dialog geçişleri merkezi süreyle çalışıyor. Reduced Motion fixture'ı Escape, rota değişikliği, yeniden açılma ve açık onayı doğruluyor. Sekme, dropdown, tooltip, progress ve bütün etkileşimler için görsel hareket kabulü açık. | NOT TESTED |
| Loading, empty, stale ve hata durumları | Kısmen uygulandı | Services sağlayıcı ve filtre boşluğu, hata ve istek durumları ayrı. OEM fixture'larında salt okunur ve kullanılamayan kontroller görüldü. Diğer sağlayıcıların her varyantı açık. | NOT TESTED |
| Navigasyon ve yaşam döngüsü | Kısmen uygulandı | Main rotaları, hızlı geçiş fixture'ı, dialog açıkken OEM'den Settings'e geçiş ve mevcut paylaşılan sistem yükleyicisi. Hardware, Power ve Ecosystem için seçilen üç kaydırma konumu fixture ile doğrulandı. Gerçek veri güncellemeleriyle tüm dönüşler ve bellek profili açık. | NOT TESTED |
| Telemetri ve grafik tutarlılığı | Kısmen uygulandı | Overview yüksekliği ve görünürlük, RTL görseli ve eksik veri fixture'ları incelendi. Her grafiğin klavye, ölçü birimi, tooltip ve canlı sağlayıcı kombinasyonu açık. | NOT TESTED |
| Kapsamlı legacy cleanup | Kısmen uygulandı | Services'in özel durum çipleri ve Open Logs boyaması, boş listede tekrar eden metinler ve kullanılmayan StatusBanner fallback nesnesi kaldırıldı. Yerel QML ve CMake kaydında yeni dialog mevcut. Tüm C++, kaynak, polling ve eski çeviri envanterinde silme uygunluğu açık. | NOT TESTED |
| OEM fixture | Uygulandı ve doğrulandı | ASUS, eksik araç, salt okunur ve kullanılamayan kontroller, sağlayıcı hatası, onay ve desteklenmeyen OEM için rota gizleme görüntülendi. Capabilities görünümünde gizli satırların boşluk ayırmasını engelleyen test eklendi. | PASS |
| Fiziksel OEM, GPU ve erişilebilirlik | Ortam nedeniyle engellendi | Offscreen software ve test backend'leri kullanıldı. Fiziksel OEM, Orca/KDE Wayland ve 60 FPS kabulü için kanıt eksik. | BLOCKED |
| Yerelleştirme katalogları | Uygulandı ve doğrulandı | Etkin QML anahtarları için EN/TR/DE/ES kapsamı denetlendi. Almanca ve Türkçe ekranlar ile sentetik RTL görüntülendi. Doğal dil redaksiyonu ayrı kabul. | PASS |
| Ürün genelinde görsel ve animasyon kabulü | Kısmen uygulandı | Açık/koyu, 4K, ultrawide, dört ölçek, seçili alt sayfa ve dialog durumları. Bütün kontrol durumları ve animasyon video kaydı açık. | NOT TESTED |
| Önceki sürüm performans farklarının nedeni | Kısmen uygulandı | Rota seçimi ile pencere boyutlandırma ayrı iş yükleri. Soğuk ve sıcak örnekler, hareket açık/kapalı ve swap gecikmesi ölçüldü. Kesin GUI/render thread atfı açık. | NOT TESTED |
| Doğrudan servis sahibi değişimi | Uygulandı ancak doğrulanmadı | ServiceWatcher eski sahibin ayrılmasını ve yeni sahibin yeniden sorgulanmasını ele alıyor. İki sahibin atomik devir senaryosu için bağımsız fixture eksik. | NOT TESTED |
| Bütün bildirim varyantlarının tasarım ve hareket kabulü | Uygulanmadı | Mevcut inline sonuç ve kritik uyarı yolları korunuyor. Bildirimlerin ürün genelindeki tam etkileşim kabulü açık. | NOT TESTED |
| Yerel AAA ürün kabulü ve ROC-PERF-001'e geçiş | Başarısız | Kontrol, form, hareket, özel popup ve erişilebilirlik matrislerinde yerel kapsam açık. | FAIL |
| Politikalar ve riskler | Ortam nedeniyle engellendi | GUI ayrıcalıkları, Polkit ve donanım izinleri aynı. Gerçek RPM/SELinux, daemon stall/kill, fiziksel termal koruma, aygıt ve PID kimliği yarışı ile donanım geri okuması açık. | BLOCKED |

## Services ve Control1

`SystemdProvider` önce bus soketine erişimi yönetici bağlantısı gibi işaretliyordu. `ServiceManager` bu nedenle ilk başarısız isteği kopuş olarak yayımlayabiliyordu. Geçerli liste yanıtı bağlantı geçmişini oluşturur ve boş yanıt da başarılı bir sorgudur. System ve User kapsamları geçmişi paylaşmaz. Sahiplik değişimi yeniden sorgu başlatır. Kayıp sırasında liste ve seçili ayrıntı geçersizleşir. Qt erişilebilirlik ağacına servis satırının adı, seçimi ve klavye etkinleştirmesi eklendi.

| Systemd | Sunum ve davranış | Karar |
| --- | --- | --- |
| İlk istek ve bekleme | Kapsama özgü bağlanıyor iletisi. Yenileme devam eden istek boyunca kapalı. | PASS |
| Bus ulaşılamaz / manager yok | Ulaşılamayan bus ve `ServiceUnknown` ayrı. Retry yeni salt okunur liste sorgusu yapar. | PASS |
| Önceki bağlantı koptu | Kopuş iletisi ve koşullu Retry. Sağlayıcı geri geldiğinde yeniden sorgu. | PASS |
| Yeniden bağlanıyor | Önceki başarılı kapsama özgü bekleme. Başarılı liste geldikten sonra güncellenir. | PASS |
| Yetki reddi ve başarı | Politika reddi kapsam adıyla gösterilir. Geçerli liste veya geçerli boş sorgu ayrı durum. | PASS |

Control1 doğrulaması SystemdProvider durumundan bağımsız. Sentinel, firmware ve diğer sağlayıcıların ayrı sözleşmeleri korunuyor. `connected` değeri introspection sözleşmesinin karşılandığını bildirir. Donanım verisi, işlem yetkisi ve veri geçerliliğinin kendi kanıtları vardır. Kurulu ama çalışmayan daemon'ın gerçek systemd aktivasyonu **BLOCKED**. Aktivasyon kaydı, sertleştirilmiş systemd birimi ve RPM dosya yolu kaynak ve geçici kurulumda **PASS**.

## Etkileşim ve bileşen envanteri

Aşağıdaki sayılar Main navigasyon ağacının bağladığı sayfalardaki QML tanımlarını gösterir. Bir Repeater tanımı çok sayıda çalışma zamanı öğesi oluşturabilir. Satır başındaki tanımlar ve doğrudan delegate'ler sayılmıştır. Ortak bileşenlerin iç kontrolleri ve dolaylı çağrılar ayrı sayılmadı.

| Rota | Kontrol ve bileşen tanımları |
| --- | --- |
| Overview | `ActionButton` ×1, `DisclosureButton` ×1, `MetricCard` ×4, `OverviewAction` ×10, `StatusBanner` ×1, `StatusIndicator` ×2, `SurfaceCard` ×5, `TelemetryChart` ×2, `ThemedScrollBar` ×1 |
| System Health | `ActionButton` ×1, `DisclosureButton` ×1, `ListView` ×1, `ScrollBar` ×1, `StatusIndicator` ×2, `SurfaceCard` ×1, `ThemedCheckBox` ×1, `ThemedComboBox` ×1, `ThemedDialog` ×1, `ViewSelector` ×1 |
| Hardware, Power, Ecosystem | `ActionButton` ×4, `BusyIndicator` ×2, `Button` ×20, `DisclosureButton` ×4, `ListView` ×2, `MouseArea` ×5, `Popup` ×2, `Slider` ×2, `StatusIndicator` ×1, `SurfaceCard` ×6, `ThemedComboBox` ×1, `ThemedDialog` ×5, `ThemedScrollBar` ×2, `ToolButton` ×2 |
| Settings | `ActionButton` ×1, `SurfaceCard` ×3, `ThemedComboBox` ×2, `ThemedSpinBox` ×1, `ThemedSwitch` ×4 |
| System Monitor | `ActionButton` ×6, `BusyIndicator` ×1, `Button` ×15, `DisclosureButton` ×2, `InfoBadge` ×8, `ListView` ×3, `MouseArea` ×1, `Popup` ×1, `SectionPanel` ×4, `ThemedDialog` ×2, `ThemedScrollBar` ×3, `ThemedTextField` ×2, `ToolButton` ×1, `ViewSelector` ×1 |
| Live Telemetry | `ActionButton` ×2, `Button` ×4, `DisclosureButton` ×3, `NavigationItem` ×1, `Popup` ×1, `SectionPanel` ×3, `SurfaceCard` ×4, `TelemetryChart` ×1, `ThemedComboBox` ×3 |
| Drivers, Firmware | `ActionButton` ×3, `BusyIndicator` ×1, `Button` ×3, `DisclosureButton` ×6, `MouseArea` ×1, `Popup` ×6, `RefreshToolButton` ×1, `StatusBanner` ×1, `SurfaceCard` ×3, `TapHandler` ×1, `ThemedCheckBox` ×1, `ToolButton` ×1 |
| Cooling | `Button` ×6, `DisclosureButton` ×1, `MouseArea` ×1, `RefreshToolButton` ×1, `SurfaceCard` ×1, `TelemetryChart` ×1, `TelemetrySparkline` ×1, `ThemedSwitch` ×2, `ToolButton` ×1 |
| OEM | `ActionButton` ×1, `DisclosureButton` ×1, `ThemedDialog` ×1, `VendorAction` ×8, `ViewSelector` ×1 |
| Local AI | `ActionButton` ×7, `DisclosureButton` ×2, `InfoBadge` ×2, `SectionPanel` ×9, `StatusIndicator` ×1, `ThemedDialog` ×3, `ThemedScrollBar` ×1, `ViewSelector` ×1 |
| Services | `ActionButton` ×6, `InfoBadge` ×1, `ListView` ×1, `MouseArea` ×1, `RefreshToolButton` ×1, `SectionPanel` ×1, `StatusBanner` ×2, `ThemedDialog` ×1, `ThemedScrollBar` ×1, `ThemedTextField` ×1, `ViewSelector` ×1 |
| Logs | `ActionButton` ×1, `Button` ×10, `InfoBadge` ×2, `ListView` ×1, `RefreshToolButton` ×1, `SectionPanel` ×1, `StatusBanner` ×1, `ThemedCheckBox` ×1, `ThemedDialog` ×1, `ThemedScrollBar` ×1 |

Ortak kabukta SidebarMenu, NavigationItem, ActionButton ve global Control1 durumu var. Primary/neutral/tertiary/danger, seçili ve pasif ActionButton görünümleri gözden geçirildi. OEM'de salt okunur seçimin ayrı görünümü var. Services Retry ve Yenile, sorgu sürerken etkileşim almaz. Service Stop, OEM limit değişikliği ve mevcut donanım onay yolları ayrı geri bildirim ve yetkilendirme sözleşmelerini kullanır. Icon-only, Toggle, Navigation, doğrudan Qt Quick Controls, MouseArea ve TapHandler kaynak envanteri **PASS**, çalışma zamanındaki tüm kontrol örneklerinin işlevsel ve görsel kabulü **NOT TESTED**.

## Görsel kanıt

- [4K Overview önce ve sonra](roc-ui-006/r2-screens/overview-4k.webp)
- [Ultrawide Overview](roc-ui-006/r2-screens/overview-ultrawide.webp) ve [1024 × 768 Türkçe](roc-ui-006/r2-screens/overview-tr-small.webp)
- [Services fixture durumları](roc-ui-006/r2-screens/services-fixtures.webp) ve [OEM fixture durumları](roc-ui-006/r2-screens/oem-fixtures.webp)
- [Görsel koşul ve görüntü listesi](roc-ui-006/VISUAL-ACCEPTANCE.md#roc-ui-006-r2)

Aday Release ikilisi SHA-256 değeri `9b45cc96daa02a4825d01efecbaf5939d09a00beec5583fd592f0e655c8989c8`.

## Dosya kapsamı

- Backend ve testler. `systemdprovider.cpp`, `servicemanager.cpp/.h`, `servicetypes.h`, `controlclient.cpp`, `test_services.cpp`, `test_architecture.cpp` ve `tst_vendor_device.qml`.
- QML ve kayıtlar. `Main.qml`, `OverviewPage.qml`, `ServicesPage.qml`, `VendorDevicePage.qml`, `AiRuntimePage.qml`, `DiagnosticsPage.qml`, `LogsPage.qml`, `SystemMonitorPage.qml`, `SystemPage.qml`, `ControlMetrics.qml`, `StatusText.js`, `ActionButton.qml`, `StatusBanner.qml`, `ThemedDialog.qml`, `qmldir` ve `CMakeLists.txt`.
- Yerelleştirme ve kanıt. Dört `i18n/ro-control_*.ts` kataloğu, R2 raporu, ilgili kabul ve referans ekleri ve seçilmiş önce/sonra WebP levhaları.

## Otomatik regresyon ve güvenlik

İzole geçici D-Bus oturumu kullanıldı. Ana sistemde RPM kurulumu, gerçek fan/güç işlemi ve servis yapılandırma değişikliği yapılmadı. ASan ve UBSan kitaplıkları Debug test ikililerinde etkin, sızıntı ve hata durumunda durdurma seçenekleri açık.

| Doğrulama | Sonuç | Karar |
| --- | --- | --- |
| Release CTest | Son tam koşu 29/30. Termal yetkilendirme senaryosunda 603 ms görüldü, 375 ms sınırı aşıldı. Seri tekrar 1/1, D-Bus 46,53 s ve yetkilendirme aralığı 269 ms. Önceki tam koşu 30/30. | FAIL |
| Debug ASan/UBSan CTest | Son tam koşu 28/30. D-Bus 60 s ve QML 30 s sınırına takıldı. Seri tekrar 2/2, D-Bus 53,59 s ve QML 2,99 s. Önceki tam koşu 30/30. | FAIL |
| Python paketleme ve helper | 16/16 | PASS |
| QML ve DriverPage dört ölçek | Her ölçekte 46/46 ve 9/9 | PASS |
| EN/TR/DE/ES katalogları | 1.619 etkin QML anahtarında katalog başına 0 eksik mesaj | PASS |
| PowerProfiles ve login1 | Release ve Debug izole mock bus'ta gerçek isteği ve geri okumayı doğruladı. | PASS |
| GUI ve ro-control daemon | Özel oturumda geç daemon başlangıcı, bağlantı kaybı ve ikinci daemon ile toparlanma. CPU örnek sayısı kopuş ve yeniden bağlantı boyunca 1'den 6'ya ilerledi. | PASS |
| Control1 sözleşmesi | İlk ulaşılmazlık, var olan/geç sahip, aynı adla uyumsuz yöntem imzası, kayıp ve yeniden bağlantı. İlk retry sürerken yinelenen çağrılar. | PASS |
| Güvenlik ve donanım fixture'ları | CTest Polkit, IPC, termal, hwmon, fan kimliği ve sağlayıcı senaryoları. 250 ms hedef, 375 ms fixture sınırı ve 60 s CTest sınırı değiştirilmedi. Termal eşik ihlalinin nedeni açık. | FAIL |
| Geçici CMake kurulumu | Aktivasyon dosyası mevcut sertleştirilmiş systemd birimine işaret ediyor. D-Bus politikası, sistem ve kullanıcı birimleri geçici köke kuruldu. | PASS |
| Fiziksel ve kurulu kabul | Canlı systemd/journal, nvidia-smi, üretim RPM/SELinux, fiziksel termal koruma, Secure Boot, Sentinel GPU/inference ve RO ekosistem handoff yolları. | BLOCKED |

[ROC-SEC-001](ROC-SEC-001-RESULTS.md), [ROC-PWR-001](ROC-PWR-001-RESULTS.md), [ROC-INT-001](ROC-INT-001-RESULTS.md) ve [ROC-AI-001](ROC-AI-001-RESULTS.md) fiziksel ve üretim riskleri açık kalır. Ham test kanıtı `build/roc-ui-006-r2/` altında.

## Performans ve erişilebilirlik

Rota, yeniden boyutlandırma ve Reduced Motion iş yükleri ayrı. Hareket, pencere açılışı ve telemetri ölçümlerinde yazılım çizimi kullanıldı. Drivers ve Hardware ilk açılışlarında rota değişiminin senkron kısmı ilk swap süresinin büyük bölümünü oluşturdu. Azaltılmış hareket koşusunda az sayıda ara swap üretilen pencereler görüldü. Bu boşluklar tek başına eş uzunlukta bir GUI thread blokajı ölçmez. Fiziksel 60 FPS kabulü **BLOCKED**. [Ölçüm ve örneklem ayrıntıları](roc-ui-006/PERFORMANCE.md#roc-ui-006-r2)

Services satır klavye seçimi ve dialog Escape/odak testleri **PASS**. Sentetik RTL ve uzun Almanca örnekleri açıldı. Tüm dinamik kontrol adları, klavye dolaşımı, metin redaksiyonu ve yüksek DPI alt görünümlerinin eşleşmesi **NOT TESTED**. Orca/KDE Wayland **BLOCKED**.
