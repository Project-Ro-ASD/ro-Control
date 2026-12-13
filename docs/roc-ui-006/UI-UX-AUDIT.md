# ROC-UI-006 UI ve UX denetim matrisi

Denetim tabanı `5979921`. Rotalar `Main.qml` içindeki canlı navigasyon modelinden, alt görünümler sayfaların görünüm seçicilerinden ve Loader bağlarından çıkarıldı. Kaynak gözlemi, etkileşim ve fiziksel kabul ayrı değerlendirilir.

| Alan | Kaynak bulgusu ve öncelik | Kabul |
| --- | --- | --- |
| Overview ve global kabuk | P1 servis adı sahipliği API kanıtı gibi gösteriliyor. Bağlantı rozeti yalnız Overview başlığında. | FAIL |
| Diagnostics | P1 Control1 mevcut/önceden bağlı ayrımı sınırlı. Yetkilendirme ve donanım ölçümü ayrı kanıt satırlarında. | FAIL |
| Hardware, Power, Ecosystem | P2 aynı SystemPage yükleyicisini paylaşıyor. Alt rota değişimi kaydırmayı sıfırlıyor. Ecosystem Control1 durumunu ayrı metne çeviriyor. | FAIL |
| System Monitor | Süreç, depolama ve ağ görünümü korunuyor. Süreç ve servis eylemleri ayrıca yetki gerektiriyor. | NOT TESTED |
| Live Telemetry | CPU, GPU, RAM, depolama, ağ ve güç görünümleri. Görünürlük kapıları ve geçerli örnek modeli mevcut. GPU ayrıntıları donanım kanıtına bağlı. | NOT TESTED |
| Drivers ve Firmware | Aynı sayfadaki alt görünüm. Salt okunur keşif ve onaylı kurulum yolları farklı. | NOT TESTED |
| Cooling | P1 servis durumu üç ayrı uyarıda tekrarlanıyor. Termal override ile bağlantı durumu ayrı öncelik gerektiriyor. | FAIL |
| OEM | Görünürlük OEM sağlayıcı kanıtına bağlı. Bu ortamda rota kapalı. | BLOCKED |
| Local AI | Overview, modeller, izinler ve teşhis önizlemesi. Sentinel envanter ve bağlantı kaynağı ayrı. | NOT TESTED |
| Services ve Logs | systemd envanteri ve journal verisi host erişimine bağlı. Rota geçişi servis kimliğini taşıyor. | BLOCKED |
| Settings | Sistem tema tercihi, Plasma animasyon çarpanı ve Reduced Motion mevcut. | NOT TESTED |
| Ortak bileşenler | P2 ActionButton, NavigationItem ve ViewSelector hazır. Etkileşim durumu ve hareket ortaklığı eksik. | FAIL |
| Animasyon ve render | Motion tek hızlı süre sunuyor. Sürekli yeniden çizim ve fiziksel kare zamanı ayrıca ölçülmeli. | NOT TESTED |
| Paketleme ve D-Bus | P1 RPM sistem birimi ile sahiplik politikası kuruyor. Control1 D-Bus aktivasyon dosyası eksik. Qt istemcisi başlangıçta yalnız kayıt sorguluyor. | FAIL |
| Erişilebilirlik ve yerelleştirme | Ortak odak halkaları ve çevrilebilir kaynaklar mevcut. Ekran okuyucu ve Türkçe/Almanca görsel kapsamı ayrı doğrulama gerektiriyor. | NOT TESTED |

Uygulama sırası Control1 aktivasyonu ve doğrulaması, ortak durum gösterimi, hareket ve etkileşim, ardından fixture ve görsel yeniden ölçümdür. Önceki ROC-SEC, ROC-PWR, ROC-INT ve ROC-AI üretim kabulleri açık kalır.


## Sonraki doğrulamada kalan alanlar

| Alan | Kanıt | Kabul |
| --- | --- | --- |
| 4K Overview | 3840 × 2160 mantıksal pikselde kartlar aşırı genişliyor ve dikey boşluk belirgin. | FAIL |
| Services başlangıç semantiği | Sistem bus'ı olmadan önceki bağlantısı kanıtlanmamış sağlayıcı "connection was lost" metni gösteriyor. | FAIL |
| Sağlayıcıya bağlı gerçek uçlar | OEM görünümü, fiziksel sensörler, canlı servis/journal, GPU çizimi ve ekran okuyucu bu ortamda kapalı. | BLOCKED |
| Kapsamlı eylem denetimi | Ortak gezinme/Retry ve seçili fixture'lar ayrı doğrulandı. Her sayfanın bütün dialog, bildirim ve eylem durumları açık. | NOT TESTED |

## ROC-UI-006-R2

R2 için 4K, Services ve ürün genelindeki açık kabul durumu bağımsız matrise taşındı. [R2 sonuç raporu](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

Bu matris ilk sonuç raporu, R2 sonuçları ve sekiz ROC-UI-006 ekindeki açık alanları izler. Görsel kabul ve kaynak/fixture kabulü ayrı sütunlardadır.

| Rota / yüzey | Bileşen ve değişiklik | İşlev kanıtı | Görsel kabul |
| --- | --- | --- | --- |
| Kabuk ve Overview | `Main.qml`, `OverviewPage.qml`, SidebarMenu, MetricCard ve TelemetryChart. Mevcut dar gezinme, max çalışma genişliği, 4K kart eşiği ve grafik ekseni. | **PASS** (mevcut adaptive layout, hızlı rota ve RTL eksen testleri) | [Görsel matris](VISUAL-ACCEPTANCE.md#roc-ui-006-r3) |
| System Health | `DiagnosticsPage.qml`, ViewSelector, filtre ComboBox/CheckBox, liste ve rapor. | **PASS** (filtre ve önizleme fixture). Tüm şiddet, yetki ve boş durum birleşimleri **NOT TESTED**. | NOT TESTED |
| Hardware | `SystemPage.qml`, ses Çıkışı ComboBox ve iki Slider, güncelleme ve firmware dialogları, tanılama ViewSelector/TextField/ComboBox. Bekleyen masaüstü işlemlerinde mute ve slider Apply kapısı. | **PASS** (rapor formatı/hedefi, klavye ve Escape). Slider sınır, cihaz reddi ve firmware onayı kombine fixture **NOT TESTED**. | **PASS** (dar TR ve DE rapor dışa aktarma); tüm mutasyon durumları **NOT TESTED** |
| Power | `SystemPage.qml`, doğrulanmış profil eylemleri, batarya kartları, paylaşılan DeviceManagement. | **PASS** (geçerlilik, sıfır değer ve profil rollback göstergesi). Tüm form sınırları **NOT TESTED**. | NOT TESTED |
| Ecosystem | `SystemPage.qml`, repo ve bileşen satırları, Ro Store handoff, Sentinel ve Control1. | **PASS** (sağlayıcı ayrımı ve repo durum sayımı). Canlı handoff **BLOCKED**. | NOT TESTED |
| System Monitor | `SystemMonitorPage.qml`, Processes/Storage/Network, süreç listesi, arama ve filtre TextField, süreç dialogu, cihaz ve Wi-Fi formları. | **PASS** (PID/nice fixture ve Escape odak dönüşü). Cihaz form ve tablo erişilebilirliği uçtan uca **NOT TESTED**. | NOT TESTED |
| Live Telemetry | `MonitorPage.qml`, CPU/GPU/Memory/Storage/Network, grafik, donanım seçiciler ve GPU süreç dialogu. | **PASS** (örnek geçerliliği, RTL zaman ekseni, sıcak örnek geçmişi ve ayrı hedef kimliği). GPU süreç hata dialogu fixture görseli **PASS**. | NOT TESTED |
| Drivers / Firmware | `DriverPage.qml`, altı dialog, sürücü eylemleri, Secure Boot CheckBox, transaction progress. | **PASS** (mock sürücü, altı dialog Escape, açılma, odak, geometrik üst sınır, sayfa gizleme). Tüm onay ve ProgressBar durumları **NOT TESTED**. | NOT TESTED |
| Cooling | `FanPage.qml`, fan kartı klavye eylemi, curve preset, fan sync/smoothing Switch ve iki özel Popup. | **PASS** (mevcut kontrol hedefi fixture). Her fan kartı ve popup adımına yayılan klavye/RTL kapsamı **NOT TESTED**. | NOT TESTED |
| OEM | `VendorDevicePage.qml`, VendorAction, ViewSelector, onay ve sağlayıcı uyarısı. | **PASS** (salt okunur, erişilemeyen ve destek dışı capability, onay, doğrulama hatası). Fiziksel OEM **BLOCKED**. | [Fixture kareleri](VISUAL-ACCEPTANCE.md#roc-ui-006-r3) |
| Local AI | `AiRuntimePage.qml`, modeller, runtime, permissions, onay ve teknik ayrıntılar. | **PASS** (mevcut Sentinel ve runtime fixture). Erişilebilirlik ve doğal dil kapsamı **NOT TESTED**. | NOT TESTED |
| Services | `ServicesPage.qml`, scope ViewSelector, filtre TextField, liste, eylem onayı, Retry. | **PASS** (fixture ilk bağlantı, kopuş ve yeniden bağlanma, boş liste, hata ve klavye seçimi). | [Fixture kareleri](VISUAL-ACCEPTANCE.md#roc-ui-006-r3) |
| Logs | `LogsPage.qml`, boot/time/priority eylemleri, liste, CheckBox ve rapor. | **PASS** (mevcut journal, cursor, sayfalama ve hata sözleşmeleri). Tüm çip ve dialog durumları **NOT TESTED**. | NOT TESTED |
| Settings | `SettingsPage.qml`, tema/dil ComboBox, SpinBox, tercihler Switch ve sıfırlama. | **PASS** (tercih testleri, ortak ComboBox RTL klavye/Escape ve Motion factor). Tüm invalid/disabled sınırları **NOT TESTED**. | NOT TESTED |

Form seçimi ve gösterimi bağımsız backend kanıtını izler. Loading, empty, unsupported, unavailable, unknown, stale, permission denied, connecting ve reconnecting için rota/sağlayıcı çapraz kapsamı **NOT TESTED**. [Sağlayıcı matrisi](SERVICE-STATUS.md#roc-ui-006-r3)
