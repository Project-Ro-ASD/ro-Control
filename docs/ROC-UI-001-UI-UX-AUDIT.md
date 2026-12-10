# ROC-UI-001 · UI/UX denetimi ve tasarım sistemi hazırlığı

İnceleme tabanı `be58a9b` · Qt 6/QML Release · 9 Aralık 2026

İlk uygulama önceliği, sayfa kimliklerini telemetri zamanlamasıyla birlikte güvenli biçimde taşımak ve işlem onaylarını ortaklaştırmaktır. Görsel tarafta en büyük kazanım, System sayfasındaki görevleri ayırmak, Monitor ile System Monitor arasında açık bir iş bölümü kurmak ve aynı durumun farklı ekranlarda aynı kelimelerle ifade edilmesini sağlamaktır. Aşağıdaki navigasyon ve tasarım değerleri ROC-UI-002 için değerlendirme önerileridir.

## 1. Mevcut QML mimarisi

- `Main.qml` 1280 × 800 varsayılan ve 960 × 600 asgari boyutlu bir `ApplicationWindow`. Üst satırda yatay `TabBar`, cihaz/güç özeti ve ayar düğmesi, altında çerçeve içinde `StackLayout` var. Sekme şeridi kırpılan yatay bir `ListView` kullanıyor. Ayarlar başlığa hizalanan, Escape ve dışarı tıklamayla kapanan bir `Popup`. [Main.qml](../src/qml/Main.qml#L34)
- Stack içindeki on sayfa doğrudan oluşturuluyor. C++ backend nesneleri başlangıç özellikleriyle enjekte ediliyor, ardından sayfalara bağlanıyor. `activeTabIndex` hem navigasyonu hem C++ örnekleme zamanlamasını etkiliyor. OEM sağlayıcı uygunluğu sekme görünürlüğünü belirliyor ve uygunluk kalkarsa Overview açılıyor. Local AI ve OEM ayrıca sayfa etkinliği alıyor. [Main.qml](../src/qml/Main.qml#L885) · [main.cpp](../src/main.cpp#L495)
- Overview kısayolları kaynaklar, sürücüler, hata filtresiyle servisler ve System gibi hedefleri açıyor. System Monitor seçilen hizmet kimliğini Services’e, Services seçilen unit’i Logs’a geçiriyor. Logs Services’e dönebiliyor. Bu bağlantılardaki filtre ve kimlikler navigasyon sözleşmesinin parçası. [Main.qml](../src/qml/Main.qml#L908)
- Qt Quick Controls Basic varsayılan stil. Yerel Controls paleti, Material ek özellikleri ve sayfa içi özel arka plan/delege stilleri aynı uygulamada bulunuyor. CMake QML ve SVG’leri kaynak modülüne paketliyor. [main.cpp](../src/main.cpp#L209) · [Main.qml](../src/qml/Main.qml#L155) · [CMakeLists.txt](../CMakeLists.txt#L240)

## 2. Sayfa ve bileşen envanteri

| Yüzey | Bugünkü kapsam |
| --- | --- |
| [Overview](../src/qml/pages/OverviewPage.qml#L364) | CPU, GPU, RAM, disk, ağ, donanım uyarıları, başarısız servisler, ekosistem özeti ve hızlı erişim |
| [Drivers](../src/qml/pages/DriverPage.qml#L710) | Evrensel envanter, sağlayıcı/sürüm, paket önerileri, kernel/Secure Boot, NVIDIA tescilli ve açık modüller, temizleme, yeniden derleme, güncelleme, yeniden başlatma, etkinlik günlüğü |
| [Monitor](../src/qml/pages/MonitorPage.qml#L580) | GPU seçimi ve yetenekler, canlı CPU/GPU/RAM, disk/ağ geçmişi, ayrıntılı sayaçlar, batarya, termal/güç durumu ve GPU süreçleri |
| [Cooling & Fans](../src/qml/pages/FanPage.qml#L200) | Kanallar, tarama ve kurulum sihirbazı, otomatik/sessiz/dengeli/performans/manüel/özel seçenekleri, eğri, yumuşatma ve batarya eşleme |
| [System](../src/qml/pages/SystemPage.qml#L320) | Donanım/OS/uyumluluk, masaüstü ve güç kontrolleri, işlem önizlemeli sistem güncellemeleri, ekosistem, tanı raporu, yeniden başlatma ve UEFI |
| [System Monitor](../src/qml/pages/SystemMonitorPage.qml#L395) | Süreçler, filtre/sıralama, detay ve hizmet bağlantısı, süreç sinyalleri, disk/ağ sayaçları, depolama ve ağ profili işlemleri |
| [Services](../src/qml/pages/ServicesPage.qml#L160) | Sistem/kullanıcı kapsamı, arama, durum filtreleri, liste, ayrıntı, servis eylemleri ve log geçişi |
| [Logs](../src/qml/pages/LogsPage.qml#L185) | Servis günlüğü, boot/zaman/öncelik, mesaj listesi, sayfalama ve destek raporu dışa aktarımı |
| [Local AI](../src/qml/pages/AiRuntimePage.qml#L186) | Donanım ve runtime uygunluğu, Sentinel IPC v1.1, modeller ve bellek uyumu, runtime/indirme durumu, izinler ve paket önerileri |
| [OEM Device Center](../src/qml/pages/VendorDevicePage.qml#L172) | Dinamik sağlayıcı kimliği, performans profili, şarj sınırı, klavye ışığı, soğutma/grafik yetenekleri, araçlar ve Ro-Store önerileri |
| [Ecosystem](../src/qml/pages/SystemPage.qml#L1039) | System’de kernel doğrulaması, repo kanalları, bileşen durumu ve paket geçişleri. Overview’da özet, Drivers/OEM’de öneri, Local AI’da entegrasyon sözleşmesi |
| [Settings](../src/qml/Main.qml#L690) | Dil, sistem dilini izleme, açık/koyu/sistem teması, gelişmiş bilgi, telemetri aralığı ve görünümü sıfırlama. Grafik/süreç tercihleri ilgili ekranlarda |

| Ortak bileşen | Görev |
| --- | --- |
| `SectionPanel`, `StatCard`, `DetailRow` | Başlık/açıklama ve yüzey, özet metrik, anahtar/değer satırı |
| `InfoBadge`, `StatusBanner` | Durum etiketi ve metinli durum alanı. Sayfalarda bunlara ek olarak yerel etiket, boş ekran ve hata panelleri var |
| `ActionButton`, `RefreshToolButton` | Temalandırılmış eylem, yenileme simgesi ve geri bildirim. Ayrıca yerel `Button`, `ToolButton`, `ComboBox`, `SpinBox`, `Slider`, `Switch`, `CheckBox`, `TextField` ve seçim düğmeleri kullanılıyor |
| `TelemetryHistory`, `TelemetrySparkline` | Sınırlı metrik geçmişi, görünürlük kapısı, aralık/metrik seçimi ve Canvas çizimi. Fan sayfasında küçük grafik, eğri editöründe ayrı etkileşimli Canvas |
| `FanSettingsPopup`, `FanRescanPopup` | Kanal, PWM/eğri ve canlı test ayarları; yeniden tarama/kurulum adımları |
| `SidebarMenu` | Paketlenip dışa aktarılan eski menü prototipi. Ana pencere örneklemiyor |

[Ortak bileşen manifesti](../src/qml/components/qmldir) · [Grafik](../src/qml/components/TelemetrySparkline.qml) · [Fan eğrisi](../src/qml/components/FanSettingsPopup.qml#L950)

**Diyaloglar ve bildirimler.** Drivers’ta restart, mevcut sürücü, kaynak geçişi engeli, lisans, işlem ve MOK pencereleri var. System masaüstü, güç, güncelleme, işlem önizleme, tanı raporu ve UEFI diyaloglarını içeriyor. System Monitor süreç sinyali ile depolama/ağ işlemlerine, Services unit işlemlerine, Logs destek raporu kaydına, Local AI Sentinel/Ro-Store geçişine, OEM sağlayıcı işlemlerine özel onaylar kullanıyor. Geri bildirim satır içi, banner, ilerleme göstergesi, araç ipucu veya zamanlı metin biçiminde. C++ tepsisinde termal uyarı ve kritik bildirimlerin ayrı yolu var. [DriverPage.qml](../src/qml/pages/DriverPage.qml#L1846) · [SystemPage.qml](../src/qml/pages/SystemPage.qml#L606) · [main.cpp](../src/main.cpp#L474)

## 3. Release ekran görüntüleri

[34 PNG dosyası](roc-ui-001/screenshots/) güncel Release ikilisinin Qt Quick penceresinden alındı. Bubblewrap oturumunun ayrı PID, ağ ve UTS alanları, geçici ev/runtime, donanım sysfs’siz dosya sistemi ve erişilemeyen D-Bus soketleri kullanıldı. Süreç görünümü boş bir proc kaynağına yönlendirildi. Yakalama yalnızca sekme, tema, ayar popup’ı ve kaydırma konumunu değiştirdi. Bu koşullarda günlükler ve kullanıcı verileri yok. Görsellerdeki donanım ve telemetri, izole ortamın sınırlı görünümünü temsil ediyor.

| 1440 × 900, %100 | Açık | Koyu |
| --- | --- | --- |
| Overview | [PNG](roc-ui-001/screenshots/overview-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/overview-1440x900-dark-scale1.png) |
| Drivers | [PNG](roc-ui-001/screenshots/drivers-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/drivers-1440x900-dark-scale1.png) |
| Monitor | [PNG](roc-ui-001/screenshots/monitor-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/monitor-1440x900-dark-scale1.png) |
| Cooling | [PNG](roc-ui-001/screenshots/cooling-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/cooling-1440x900-dark-scale1.png) |
| System | [PNG](roc-ui-001/screenshots/system-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/system-1440x900-dark-scale1.png) |
| System Monitor | [PNG](roc-ui-001/screenshots/system-monitor-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/system-monitor-1440x900-dark-scale1.png) |
| Services | [PNG](roc-ui-001/screenshots/services-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/services-1440x900-dark-scale1.png) |
| Logs | [PNG](roc-ui-001/screenshots/logs-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/logs-1440x900-dark-scale1.png) |
| Local AI | [PNG](roc-ui-001/screenshots/local-ai-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/local-ai-1440x900-dark-scale1.png) |
| OEM | — | [ASUS fixture](roc-ui-001/screenshots/oem-fixture-1440x900-dark-scale1.png) |
| Ayarlar ve tema seçici | [PNG](roc-ui-001/screenshots/settings-1440x900-light-scale1.png) | [PNG](roc-ui-001/screenshots/settings-1440x900-dark-scale1.png) |

- Ecosystem ve kaydırılmış içerik. [System ekosistem](roc-ui-001/screenshots/system-middle-1440x900-light-scale1.png) · [System alt bölüm](roc-ui-001/screenshots/system-bottom-1440x900-light-scale1.png) · [Local AI Sentinel ayrıntısı](roc-ui-001/screenshots/local-ai-details-1440x900-light-scale1.png)
- 1280 × 800 mantıksal, %150, koyu. PNG boyutu 1920 × 1200. [Monitor](roc-ui-001/screenshots/monitor-1280x800-dark-scale1.5.png) · [System Monitor](roc-ui-001/screenshots/system-monitor-1280x800-dark-scale1.5.png) · [System](roc-ui-001/screenshots/system-1280x800-dark-scale1.5.png) · [Local AI](roc-ui-001/screenshots/local-ai-1280x800-dark-scale1.5.png) · [Ayarlar](roc-ui-001/screenshots/settings-1280x800-dark-scale1.5.png)
- 1920 × 1080, %100, açık. [Monitor](roc-ui-001/screenshots/monitor-1920x1080-light-scale1.png) · [System Monitor](roc-ui-001/screenshots/system-monitor-1920x1080-light-scale1.png) · [System](roc-ui-001/screenshots/system-1920x1080-light-scale1.png) · [Local AI](roc-ui-001/screenshots/local-ai-1920x1080-light-scale1.png) · [Ayarlar](roc-ui-001/screenshots/settings-1920x1080-light-scale1.png)
- OEM görüntüsünde testteki ASUS G14 DMI kimliği ve destekleyici sysfs örneklerinin bir alt kümesi kullanıldı. Araç, daemon ve eylem hook’ları yüklenmedi. KWin pencere çerçevesi, yerel HiDPI/AT-SPI, hazır gerçek cihaz oturumları ve dolu journal/süreç listeleri bu yakalama kapsamında doğrulanmayı bekliyor. [OEM test fixture’ı](../tests/test_oem_providers.cpp#L218)

## 4. Sayfa bazında bulgular

Yüksek öncelik, erişimi, güvenliği veya temel durumun doğru anlaşılmasını etkiler. Orta öncelik, sık kullanılan akışlarda okunabilirlik ve yerleşim sorunlarını kapsar. Düşük öncelik, görsel ve sözel tutarlılık düzeltmeleridir. Klavye ve erişilebilirlik değerlendirmesi kaynak incelemesine dayanıyor.

| Sayfa | Öncelik ve kaynakla ilişkili bulgu |
| --- | --- |
| Overview | **Orta** · Kart vurguları benzer ağırlıkta. `ClickableOverviewCard` içindeki renkli şeritler ve alttaki Quick Access aynı hedeflerden bazılarını yineliyor. Hardware Alerts ve Failed Services kanıtlı anormallikte öne çıkmalı. Ağ/disk ve servislerde “bekleniyor”, “kullanılamıyor” ve “normal” ayrı görünmeli. **Düşük** · Ölçeklenmeyen 960/580 grid eşikleri özellikle büyük masaüstü yazı tipinde kart metninin sarımını etkileyebilir. [Kaynak](../src/qml/pages/OverviewPage.qml#L280) |
| Drivers | **Yüksek** · Temizleme, modül değiştirme, yeniden derleme ve reboot gibi farklı riskler aynı eylem gridi içinde. Mevcut işlem/lisans/MOK/onay ve blokaj akışları korunarak hedef paket, etkiler, yeniden başlatma ve yetki bekleme durumu aşamalı gösterilmeli. **Orta** · Evrensel GPU kartları, kernel satırı ve legacy NVIDIA alanı rekabet ediyor. Paket/uyumluluk açıklamalarını özet ve açılabilir kanıta ayır. Çok sütunlu gridde uzun çevirileri ve işlem günlüğünün odağını doğrula. [Kaynak](../src/qml/pages/DriverPage.qml#L1456) |
| Monitor | **Yüksek** · `GPU devices` altında uzun yetenek/uyumluluk dizileri ve grafiklerde boş örnekler canlı metriklerle aynı akışta. Geçersiz, eski, örnek bekleyen ve gerçek sıfır durumlarını ayır. **Orta** · %150 örneğinde ilk geçmiş grafikleri kıvrımın altında kalıyor. Sabit eşikleri kullanılabilir genişlikle ilişkilendir, kısa özet ve ölçek/birim etiketleri ekle. Klavye ile grafikte örnek inceleme davranışını sürdür. [Kaynak](../src/qml/pages/MonitorPage.qml#L580) · [Grafik klavyesi](../src/qml/components/TelemetrySparkline.qml#L23) |
| Cooling & Fans | **Yüksek** · Manüel/özel profil, eğri preset’i ve canlı %100 testinin kapsamı ve geri dönüş davranışı görünür olmalı. `FanSettingsPopup` uygulama/reset/test işlemlerini ayrı ele alıyor. Sürüklenen eğri için klavye ile sıcaklık/PWM düzenleme sunulmalı. **Orta** · Boş görünümde profil satırı ve sihirbaz, yetki yokluğu veya sensör yokluğuna göre eyleme dönük metinle gruplanmalı. Altı sütunlu profil dizisi ve renkli rozetleri dar yerleşimde test et. [FanPage](../src/qml/pages/FanPage.qml#L658) · [FanSettingsPopup](../src/qml/components/FanSettingsPopup.qml#L144) |
| System | **Yüksek** · Güncelleme onayı, rapor paylaşımı ve UEFI yeniden başlatma farklı güvenlik bağlamları. Önizleme, iptal, yetkilendirme ve sonucu ortak sözlükle belirt. **Orta** · Üstte dört eylem, ardından uzun uyumluluk listesi geliyor. %150 örneğinde ekosistem ve aşağıdaki operasyonlar ilk görünüm dışında. `refreshSystemData` akışında “refreshed” ve busy sonlandırılması asenkron ekosistem sonucunu beklemiyor. Son başarılı zaman ve kısmi hatayı göster. [Kontroller](../src/qml/pages/SystemPage.qml#L280) · [Güncelleme](../src/qml/pages/SystemPage.qml#L606) · [UEFI](../src/qml/pages/SystemPage.qml#L2371) |
| System Monitor | **Yüksek** · Süreç sinyali, depolama ve ağ işlemlerinde hedef kimlik ve yan etki onayda açık kalmalı. Süreç kimliğinin yeniden kullanımına karşı mevcut kontrolü sürdür. **Orta** · PID/ad/CPU/RAM/durum tablosunda duyarlı sütun önceliği ve adlandırılmış sıralama gerekli. Satırlarda Enter/Space var. Seçim değişimi ve ayrıntıdan listeye dönüş ekran okuyucuyla doğrulanmalı. “0 süreç”, filtre sonucu ve veri kaynağı hatası ayrışmalı. [Süreç listesi](../src/qml/pages/SystemMonitorPage.qml#L671) · [Depolama ve ağ işlemleri](../src/qml/pages/SystemMonitorPage.qml#L20) |
| Services | **Yüksek** · Satır seçimi `MouseArea.onClicked` üzerinden. Süreç listesindeki klavye eşdeğerini burada da sağla. Başlıktaki “read-only” açıklaması mevcut yönetim eylemlerini hesaba katmalı. Ünite, sistem/kullanıcı kapsamı ve eylem onayda yer almalı. **Orta** · Bağlantı yokluğunda banner ile boş panel benzer mesaj veriyor. Dar genişlikte liste/ayrıntı düzenini tek bölmeye indirmek filtrelere ve eylemlere alan açar. [Onay](../src/qml/pages/ServicesPage.qml#L112) · [Satırlar](../src/qml/pages/ServicesPage.qml#L388) |
| Logs | **Yüksek** · Destek raporunda eklenebilen 200 mesaj için kapsam, önizleme ve hassas alan temizliği görünür olmalı. **Orta** · Servis seçilmediğinde geniş boş panel ve küçük dönüş eylemi baskın. Filtreler dar alanda sarılmalı. Odak sırası, erişim reddi, sıfır sonuç, sayfalama ve son kayıt durumları anlaşılır kalmalı. [Dışa aktarma](../src/qml/pages/LogsPage.qml#L73) · [Liste](../src/qml/pages/LogsPage.qml#L451) |
| Local AI | **Yüksek** · Sentinel başlatma ve Ro-Store devri için açık onay korunmalı. `Deep Probe` kapsamı eylem öncesi anlaşılmalı. Kurulum, yetki, donanım uygunluğu, doğrulama ve bağlantı durumları ayrı anlamlar. **Orta** · Dokuz dikey bölüm ve çok sayıda rozet, bağlantı/model işine ulaşmayı geciktiriyor. Üstte tek durum özeti ve bölüm bağlantıları önerilir. Sabit 900 genişlik eşiği ve uzun rozet/çevirileri kontrol et. [Bölümler](../src/qml/pages/AiRuntimePage.qml#L186) · [Onaylar](../src/qml/pages/AiRuntimePage.qml#L867) |
| OEM | **Yüksek** · `statusLabel` hata/reddedilme/doğrulanamama ile gerçek destek yokluğunu “Unsupported” altında topluyor. Okuma, cihaz değişikliği ve harici araç devirleri ayrı etiketlenmeli. Hedef cihaz, değer ve uygulama sonucu korunmalı. **Orta** · Dinamik sekme kalkınca odak güvenli hedefe dönmeli. Sabit iki sütun, büyük yazı ve uzun sağlayıcı adlarında tek sütuna açılmalı. [Durum eşlemesi](../src/qml/pages/VendorDevicePage.qml#L35) · [Onay](../src/qml/pages/VendorDevicePage.qml#L171) |
| Ecosystem | **Orta** · Overview, System, Drivers, AI ve OEM aynı bileşen/paket bilgisini farklı ayrıntıda sunuyor. Kernel/provider/repo doğrulama kanıtı ve güncellik merkezi bir hedefe taşınmalı. İş bağlamında kısa özet ve hedef bağlantısı kalsın. Ro-Store geçişinin kapsamı ilgili paketle görünür olmalı. [System bölümü](../src/qml/pages/SystemPage.qml#L1039) · [AI bölümü](../src/qml/pages/AiRuntimePage.qml#L823) |
| Settings ve kabuk | **Yüksek** · Yatay kırpılabilen sekme şeridinde klavye odağının görünür alana taşındığı ve dinamik OEM öğesiyle sıralamanın korunduğu test edilmeli. **Orta** · Popup yüksekliği sınırlı, içeriği kaydırılabilir bir kapsayıcı içinde değil. Büyük fontta ayarlara erişim ve Escape sonrası odak dönüşü doğrulanmalı. **Düşük** · Seçilen “System” ile etkin Light/Dark ayrı bilgilerdir. Menü dışındaki göstergeler seçilen tercihi açık göstermeli. [Sekmeler](../src/qml/Main.qml#L210) · [Ayarlar](../src/qml/Main.qml#L690) |

## 5. Kullanılmayan ve tekrarlanan bileşenler

- `SidebarMenu` çalışma zamanı QML çağrı noktası bulunmayan kayıtlı bir bileşen. Sabit `menuItems`, kendi `currentIndex` değeri ve MouseArea seçimi var. Yeni kabuk için görsel referans olarak değerlendirilebilir. Sayfa modeli, klavye ve dinamik sağlayıcı yeteneği yeniden ele alınmalı. [SidebarMenu.qml](../src/qml/components/SidebarMenu.qml)
- `icon-language.svg` ve `icon-theme.svg` paket manifestinde var. İncelenen runtime QML’de referans bulunmadı. Logo, ayar ve iki yenileme varyantı kullanılan varlıklar. [QML kaynak manifesti](../CMakeLists.txt#L276)
- `StatCard`, Overview’un yerel metrik kartı ve Drivers’ın yerel kartı benzer işleri farklı sözleşmelerle yapıyor. `SectionPanel` ve elle oluşturulmuş başlıklı Rectangle paneller, farklı iç boşluk ve vurgu kullanıyor. Envanter satırı ve durum rozetleri de tekrar ediyor. Görsel temeli paylaşırken tıklanabilir ve salt okunur kartların semantiği korunmalı. [Overview](../src/qml/pages/OverviewPage.qml#L280) · [Drivers](../src/qml/pages/DriverPage.qml#L90)
- Onay, busy/disabled, hata ve başarı yüzeyleri sayfaya göre ayrı uygulanıyor. Ortak bileşen eylem metadatasını almalı. Her işlemin iş kuralı ve backend geri dönüşü kendi çağrı noktasında kalmalı. `TelemetrySparkline` zaten paylaşılmış. Fan eğrisi editörünün canlı termal işaretleyicisi ve düzenleme davranışı ayrı bileşen olarak korunmalı.

## 6. Mevcut tema, tipografi ve erişilebilirlik altyapısı

- `Style.Theme` açık/koyu Ro paletlerini ve görünüm eşleştiğinde Qt `SystemPalette` rollerini birleştiriyor. Yerel highlight ve highlight metni kullanılabiliyor. Sistem modunda ikincil metin, kenarlık ve durum renkleri Ro fallback’inden geliyor. Özel KDE şemasında bütün rol çiftleri birlikte kontrast testine girmeli. [Theme.qml](../src/qml/style/Theme.qml) · [Palettes.js](../src/qml/style/Palettes.js)
- `RoTokens` boşluk 4/8/12/16/24, radius 4/8/12/18/24, 1 px temel kenarlık ve kısa animasyon değerleri içeriyor. Bazı sayfalar sabit ölçüleri doğrudan yazıyor. Uygulama platform font ailesini miras alıyor, ana metin 13 mantıksal px tabanlı ve `uiScale = max(1, platform yazı boyutu / 13)`. Mevcut 11 px alt etiketler, çeşitli ağırlıklar ve sabit breakpoint’ler ortak tipografi ölçeğiyle ele alınmalı. [RoTokens.qml](../src/qml/style/RoTokens.qml) · [Main.qml](../src/qml/Main.qml#L65)
- Uygulama markası yerel SVG ile, pencere/tepsi simgesi tema ikonu ve SVG fallback ile, sayfa içindeki bazı simgeler emoji ve metin işaretleriyle veriliyor. Sistem fontu ve emoji fallback’i aynı metrik satırında farklı yükseklik oluşturabilir. [QML varlıkları](../src/qml/assets/) · [main.cpp](../src/main.cpp#L221)
- `Motion.factor` başlangıçta KDE `AnimationDurationFactor` üzerinden besleniyor. Birçok özel geçiş ortak kısa süreyi kullanıyor. Odağı belirgin kılan sekmeler, bazı kontrollerde erişilebilir adlar, süreç satırlarında Enter/Space ve grafik örneklerinde ok tuşları mevcut. Yerel MouseArea delegeleri ve Canvas düzenleyicileri klavye/AT-SPI denetimini gerektiriyor. [Motion.qml](../src/qml/style/Motion.qml) · [Tercihler](../src/backend/system/uipreferencesmanager.cpp#L79)
- `qsTr`, `LanguageManager`, `QTranslator` ve EN/DE/ES/TR katalogları mevcut. Dinamik backend metinleri ve yerel birleşik etiketlerin uzun çevirileri, çoğul biçimleri ve kısaltmaları ayrıca denetlenmeli. [LanguageManager](../src/backend/system/languagemanager.cpp) · [i18n](../i18n/)
- `tools/sync-theme.py --check` `TelemetrySparkline.qml` içindeki sabit `#38bdf8` varsayılan çizgi rengi nedeniyle başarısız. Aynı satır `1062fc4` tabanında da mevcut. Tema testleri geçti, kaynak kuralı ihlali ROC-UI-002’ye taşınmalı. [TelemetrySparkline.qml](../src/qml/components/TelemetrySparkline.qml#L10)

## 7. RO-ASD görsel standartları

| Yerel kanıt | Tasarım kararına etkisi |
| --- | --- |
| Ro-Control’deki upstream Ro-Theme anlık görüntüsü `6d15ead` sürümüne pinli. Marka laciverti `#213966`, mürekkep `#2B2D2F` ve nötr gri ailesi var. Açık/koyu yüzeyler, platform fontu, opak ve sade uygulama katmanları, kısa geçişler ve `onAccent` rolü belgelenmiş. | Ortak kimliği mevcut semantik roller ve token kökeni üzerinden değerlendir. Üretilen dosyaları upstream eşleme yolu ile güncelle. [Entegrasyon](RO-THEME.md) · [Upstream pini](../data/theme/upstream.json) |
| Bağımsız Ro-Theme çalışma kopyası ve kurulu RO renk şeması yerel aramada bulunamadı. Breeze Classic, Light ve Dark kurulu. Ro-Theme belgesi Plasma pencere dekorasyonu, oturum ve dağıtım varsayılanlarının ayrı paketlerde olduğunu belirtiyor. | Yerel Ro-Theme pencere dekorasyonu ve KDE renk şemasının canlı davranışı için ileride ilgili paketle doğrulama gerekir. |
| Ro-Store sistem fontunu canlı izliyor, KDE/Qt paleti ve platform ölçüleri kullanıyor. `ThemeMetrics` okunur vurgu metnini, radius ve tipografi rollerini sağlıyor. `ThemedActionButton` ve `ThemedIconButton` ortak etkileşim yaklaşımı sunuyor. | Sistem fontu, palet uyumu, durum/odak yaklaşımı ve ürünün kendi simgesi karşılaştırma noktası. Kirigami ölçü bağımlılığını ro-Control’e eklemek gerekmiyor. [ThemeMetrics](../../Ro-Store/qml/components/ThemeMetrics.qml) · [Düğme](../../Ro-Store/qml/components/ThemedActionButton.qml) · [Ro-Store simgesi](../../Ro-Store/assets/ro-store.svg) |
| Sentinel ayrı temalar, yoğunluk, azaltılmış hareket/saydamlık, yüksek kontrast ve ayrı motion/interaction tokenları sunuyor. Kendine ait ikon seti ve ürün yüzeyleri var. | Erişilebilirlik tercihleri ve etkileşim rolleri yararlı örnekler. Efekt maliyeti ve renk seçimi ro-Control’ün yazılım render yolu ve Ro-Theme sözleşmesiyle değerlendirilmeli. [SentinelTheme](../../sentinel/ui/qml/theme/SentinelTheme.qml) · [InteractionTokens](../../sentinel/ui/qml/theme/InteractionTokens.qml) · [MotionTokens](../../sentinel/ui/qml/theme/MotionTokens.qml) |

Marka önceliği olarak ürün SVG’sini, Ro-Theme rol dilini ve KDE pencere/font davranışını birlikte prototiplemek önerilir. Palet seçimi ve koyu/açık görünüm ayrıntıları kullanıcı incelemesine açık.

## 8. Önerilen navigasyon

Geniş pencerede kategori etiketli sidebar, dar içerik alanında erişilebilir isimli simge rayı ve uygun durumda klavye odaklı açılır menü önerilir. Bölümler route modeliyle üretilir. Profil değişimi, reboot veya güncelleme gibi sistem eylemleri sayfa seçimine bağlanmaz. Görsel referanslardan iş ayrımı, ölçülebilir hiyerarşi ve masaüstü uyumu alınır.

| Grup | Kimlik ve ekran | Mevcut işlevlerin yeni yeri |
| --- | --- | --- |
| Genel | `overview` · Overview | Sağlık özeti, kritik termal/hizmet uyarıları ve doğru filtreyle hedefe giden kısayollar |
| Genel | `hardware` · Hardware | System platform/CPU/GPU/RAM envanteri, Monitor GPU seçimi ve aygıt yetenekleri, hibrit topoloji, cihaz tanısı ve rapor inceleme |
| Genel | `resources` · System Monitor | Monitor canlı geçmişi ve ileri sayaçlar, System Monitor süreç/disk/ağ. İç görünümler CPU, bellek, GPU, depolama, ağ ve süreçleri ayırır. Disk/ağ yönetim girişleri ilgili görünümde |
| Cihaz yönetimi | `drivers` · Drivers | Sürücü ve paket envanteri, NVIDIA işlemleri, MOK, işlem günlüğü, ilgili kernel uyumluluk özeti ve paket geçişleri |
| Cihaz yönetimi | `cooling` · Cooling | Kanallar, sihirbaz, profil, eğri, sensör eşleme, termal durum ve fan kontrolü |
| Cihaz yönetimi | `power` · Power | System donanım/güç diyalogundaki profil ve güç yetenekleri, Monitor batarya/güç ölçümü, güçle ilişkili sınır ve durumlar. OEM yazma yeteneği sağlayıcı bağlamına bağlantıyla açılır |
| Cihaz yönetimi | `oem` · OEM sağlayıcı adı | Uygunluk varsa cihaz kontrolleri, klavye, şarj, soğutma/grafik desteği, araç ve paket devirleri. Sağlayıcı değişimi route kimliğini değiştirmez |
| Intelligence | `local-ai` · Local AI | Runtime, Sentinel ve model yönetimine geçiş, uygunluk, indirme ve izinler |
| Sistem | `services` · Services | Kullanıcı/sistem unit listesi, filtre, servis ayrıntısı ve eylemleri |
| Sistem | `logs` · Logs | Seçili ünite, filtreler, journal okuma ve destek raporu |
| Sistem | `ecosystem` · RO-ASD Ecosystem | Repo/kernel kanıtı, bileşen sağlığı, öneriler, sistem güncellemeleri ve önizleme. Drivers/OEM/AI’daki bağlamsal devirler korunur |
| Sistem | `settings` · Settings | Dil, görünüm, hareket, gelişmiş bilgi ve örnekleme tercihleri. Desktop Controls ayrı ayar bölümü olarak ses/ekran eylemlerini korur. Sistem işlemleri alt bölümünde mevcut yeniden başlatma/UEFI onayları erişilebilir kalır |

`activePageId`, route seçimi ve görünür alt görünümden üretilen telemetri ihtiyaçlarını ifade etsin. `activeTabIndex` geçici türetilmiş uyumluluk özelliği olarak kalsın. C++ ilk açılış gecikmeleri, görünürlük sinyali ve tercih değişimlerini aynı ihtiyaç haritasından çözsün. Eski linklerin servis kimliği, durum filtresi ve seçili log kapsamı korunmalı. OEM kaybolduğunda Overview’a dön ve odağı görünür navigasyon öğesine taşı. Soğutma düzeni ve termal güvenlik işleyicileri sayfa ömründen bağımsız kalmalı.

## 9. Ortak Design System önerisi

| Alan | Taslak sözleşme |
| --- | --- |
| Renk | `window`, `surface`, `surfaceRaised`, `surfaceOverlay`, `textPrimary`, `textSecondary`, `border`, `focus`, `accent`, `onAccent`, semantik info/success/warning/danger ve grafik seri çiftleri. Mevcut roller önce adaptörde eşlenir. Sistem modunda platform çiftleri, açık/koyu modda Ro fallback çiftleri ölçülür |
| Tipografi | Platform ailesi. Tartışma tabanı mantıksal px ile 12 açıklama, 14 gövde, 16 bölüm alt başlığı, 20 bölüm ve 24 sayfa başlığı. Metrik 24–32, sayısal tablolarda hizalı rakamlar ve mümkünse tabular rakam desteği |
| Geometri | Mevcut 4/8/12/16/24 spacing, içerik üst düzeyinde 24. 8 kontrol, 12 kart, 18 popup radius başlangıcı. 16 küçük ikon, 20 navigasyon, 24 marka simgesi, en az 32 mantıksal px tıklama alanı taslak hedefi. Bölme eşikleri gerçek içerik genişliği ve font ölçeğiyle hesaplanır |
| Yüzey ve kart | Opak pencere/section/overlay ayrımı. SectionPanel temelinde metrik kartı, ayrıntı kartı ve eylemli özet. Metrikte ad, değer, birim, geçerlilik ve gerektiğinde örnek zamanı |
| Grafik | Mevcut sınırlı Canvas geçmişi. Ölçek, zaman, birim, örnek boşlukları, seçili nokta ve metin özeti. Durum yalnız renkle kodlanmaz. Grafik için azaltılmış hareket ve klavye erişimi |
| Eylem ve etiket | Qt Quick Controls üzerine birincil, ikincil, düşük vurgulu ve yıkıcı eylem sözleşmesi. Normal/hover/focus/pressed/disabled/busy durumları. Durum etiketi kısa metin ve gerektiğinde simge alır |
| Liste ve form | ListView sanallaştırması, başlık ve sıralama durumu, klavye seçimi, dar görünümde sütun önceliği. Formlarda kalıcı etiket, birim, doğrulama, erişilebilir ad ve destek metni. Mevcut Qt kontrolleri temel alınır |
| Diyalog | Başlık, hedef, planlanan etki, bekleme/sonuç ve güvenli iptal. Yıkıcı eylem açık fiille adlandırılır, ilk odak güvenli kontroldedir ve kapanışta çağırana döner. Donanım işlemi, Polkit ve backend onayları korunur |
| Bildirim ve durum | Satır içi doğrulama, panel durumu ve kalıcı kritik uyarı. Başlangıç/yükleniyor, boş, filtre sonucu yok, çevrim dışı, yetkisiz, desteklenmiyor, eski/kısmi veri ve hata için ortak metin ve uygun toparlama eylemi |
| Hareket | RoTokens kısa sürelerini başlangıç al. Geçişler kısa ve odak konumunu koruyan türde olsun. KDE faktörü ve azaltılmış hareket tercihi animasyonu sıfırlayabilsin. Telemetri ve güvenlik zamanlayıcıları ayrı |

## 10. Performans ve erişilebilirlik gereksinimleri

- Bugünkü örnekleme matrisi. RAM Overview/Monitor/System, disk ve ağ Overview/Monitor/System Monitor, süreçler Overview/System Monitor, ileri CPU Overview/Monitor ve GPU süreçleri Monitor. Disk/ağ en az 2 sn, Overview süreçleri en az 3 sn. CPU/GPU tepsi ve HealthGuard için etkin kalıyor ve gizli pencere modunda en az 5 sn aralığa çekiliyor. Minimize durumu yardımcı örneklemeyi kapatıyor. Daemon termal, fan, güç ve HealthGuard akışı tam sıklıkta kalıyor. [main.cpp](../src/main.cpp#L120) · [Zamanlama](../src/main.cpp#L562)
- Sayfa ve alt görünüm ihtiyaçları işlev taşınırken yeniden eşlenmeli. Örneğin Hardware ve Power gerekli sensörleri edinmeli. Resources grafik ve süreç alt görünümleri birbirinin pahalı sayaçlarını açmamalı. Görünürlük değerlendirmesine pencere, route, alt görünüm ve açık overlay ihtiyaçları dahil edilmeli. Fan sayfasındaki görünürlük timer’ı ile başlangıç/resume bağlantıları korunmalı. [FanPage.qml](../src/qml/pages/FanPage.qml#L1208) · [MonitorPage.qml](../src/qml/pages/MonitorPage.qml#L693)
- Grafik başına mevcut 30/60/300 sn pencere, 300 sn saklama ve seri başına 1202 örnek tavanı korunmalı. Zamanlayıcı ve veri bağlantıları yalnız aktif grafikte çalışmalı. Yeniden çizim görünürlükle sınırlandırılmalı. [TelemetryHistory.qml](../src/qml/components/TelemetryHistory.qml#L15)
- Geç açılan ağır sayfalarda Loader ve sanallaştırılmış ListView düşünülmeli. Seçim, filtre, kaydırma ve bekleyen işlem durumlarının ömrü açık tanımlanmalı. Ağır blur, çok katmanlı efekt ve yinelenen Canvas nesnelerinden kaçın. Yazılım render yolu üzerinde bellek, nesne sayısı, ilk açılış ve sekme değişimi ölçülmeli.
- GPU uyumluluk önbelleğinin 15 sn süresi, aygıt/değişim nesli ve manuel yenileme geçersizleştirmesi korunmalı. Ekosistem worker’ı giriş snapshot’larıyla çalışmaya devam etmeli. GUI thread’de senkron probe, paket sorgusu ve bekleyen yetkilendirme oluşmamalı. Mevcut performans testini navigasyon ve minimize/gizle regresyonlarıyla birlikte çalıştır. [GPU cache](../src/backend/monitor/gpumonitor.cpp#L1446) · [Ekosistem worker](../src/backend/ecosystem/ecosystemcenter.cpp#L1089)
- Kabul ölçütü olarak normal metinde 4,5:1, büyük metinde ve anlam taşıyan kontrol sınırlarında 3:1 kontrast hedefle. Açık, koyu ve yerel KDE paleti ile vurgu metni/zemin çiftlerini ve odak halkasını ölç. Tam klavye geçişi, Shift+Tab, Enter/Space, Escape, görünür odak, durum duyurusu ve diyaloğun çağırana dönüşünü test et. Grafik çizgilerinin metin alternatifi olsun.
- 960 × 600 asgari, 1280 × 800, 1440 × 900, 1920 × 1080 ve %100/%125/%150/%200 test matrisine uzun DE/TR etiketleri ile büyük platform fontunu ekle. KWin, yerel sistem teması ve AT-SPI için canlı masaüstü kabulü, Release’in izole yakalamasını tamamlar.

## 11. ROC-UI-002 için önerilen sıra

1. Kullanıcıyla route grupları, ürün kimliği, açık/koyu/sistem yaklaşımı ve güvenlik onayı örneklerini gözden geçir. Overview, System Monitor ve bir işlem onayı üzerinden karar ver.
2. Mevcut route ve telemetri matrisi için regresyon ölçütlerini kaydet. Kararlı kimlikleri indeks üzerinden uyumluluk katmanıyla bağla, OEM ve Services/Logs geçişlerini doğrula.
3. Theme adaptörüne semantik roller, tipografi ve yerleşim ölçülerini ekle. Kaynak tema denetimini düzelt. Ortak eylem, durum, panel, form ve diyalog bileşenlerini temsilî ekranlarda dene.
4. Daraltılabilir kabuk ile Settings’i kur. Overview ve salt okunur Hardware/Resources görünümünü taşı. Grafik, filtre, odak, örnekleme ve küçük pencereyi ölç.
5. Drivers, Cooling, Power ve OEM akışlarını mevcut yetki ve onay sözleşmeleriyle taşı. Services, Logs, Ecosystem ve Local AI bağlantılarıyla bütünleştir.
6. Release karşılaştırma görüntülerini, erişilebilirlik ve performans testlerini tamamla. ROC-QA-002 paketleme/sürüm hazırlığı bundan sonra ele alınabilir.

## 12. Git durumu ve doğrulama

- Açılışta `test/roc-qa-001-integrated-quality-assurance` ve uzak takip referansı `be58a9b` üzerindeydi. Çalışma ağacı temizdi. `1062fc4..be58a9b` tam yedi dosyadan oluşuyor. GPU raporu cache koşulları, worker’a alınan değer snapshot’ları ve eklenen testler incelendi. `git diff --check 1062fc4 HEAD` geçti.
- Kapanış işi zaten `be58a9b fix(qa): harden async ecosystem refresh lifetime and cache GPU compatibility probes` ile commit edilmişti. İstenen farklı konu satırı için geçmiş değişikliği veya boş commit gerekirdi. Var olan commit korundu. Yerel `design/roc-ui-001-design-system` dalı bu commit’ten açıldı.
- `cmake --build build --target ro-control -j 4` güncel Release hedefini doğruladı. `test_theme`, `test_performance` ve `test_kernel_ecosystem` geçti. Tema kaynak denetimindeki önceden var olan çizgi rengi bulgusu bölüm 6’da kayıtlı.
- Teslim edilen yerel değişiklik rapor ve ekran görüntülerinden oluşuyor. Uygulama kaynaklarına, karşı projelere ve sistem paketlerine yazılmadı. Push, merge ve release yapılmadı.
