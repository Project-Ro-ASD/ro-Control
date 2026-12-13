# ROC-UI-006-R3 Button ve Popup denetimi

Envanter `2765d7e` üzerindeki rotaya bağlı sayfa dosyalarından çıkarıldı. Inline `component …: Button` ve `delegate: Button` tanımları dahil. Paylaşılan bileşen dosyaları ve çalışma zamanı örnekleri sayım dışında.

| Rota ve dosya | Başlangıç | İşlev, bağlantı ve karar |
| --- | ---: | --- |
| Hardware / Power / Ecosystem, `SystemPage.qml` | 20 | Ses düzeyi, mute, parlaklık ve yenileme DeviceManagement’e bağlı. Apply ve mute busy durumunu izler. Cache, repo yenileme ve işlem önizlemesi SystemInfo’ya bağlı. Desktop, Updates ve Power kısayolları mevcut rotaları kullanır. Hardware ve Ecosystem yenilemelerinde bekleme metni ve disable korunur. Ro Store eylemi yalnız handoff kanıtıyla görünür. Tanılama kartı ve firmware kartı çok satırlı yerleşimleri nedeniyle özel kalır. Her ikisinin adı ve odak stili var. Kopyalama gerçek sonuçla geri bildirim verir. Firmware onayı mevcut yetki yoluna gider. **NOT TESTED** (tüm eylemler ve sonuçları). |
| System Monitor, `SystemMonitorPage.qml` | 15 | Yenile, Wi-Fi tara, SMART, çıkar, bağla ve mount eylemleri mevcut DeviceManagement çağrılarına ve snapshot busy durumuna bağlı. Depolama ve ağ yönetimi mevcut dialogları açar. Süreç servisi Retry ve iki derin bağlantı seçili servis kanıtını kullanır. SIGTERM, nice ±1 ve seçim temizleme mevcut PID ve sahiplik kurallarını korur. Süreç onayı ve Escape fixture’ı **PASS**. Tüm cihaz mutasyonları ve hata yolları **NOT TESTED**. |
| Logs, `LogsPage.qml` | 10 | Kopyala ve kaydet rapor içeriğiyle etkinleşir. Support Report ve Services geri bağlantısı korunur. Boot, aralık, öncelik seçenekleri LogManager değerini seçili olarak gösterir. Cursor yenile, Retry ve daha eski kayıtları al eylemleri mevcut sorgu yollarını kullanır. Sayfalama bekleme metni ve disable korunur. Tüm görsel ve çalışma zamanı varyantları **NOT TESTED**. |
| Cooling, `FanPage.qml` | 6 | Sihirbaz, eğri stüdyosu ve preset ortak eylemi kullanır. Eğri ve preset mevcut doğrulanmış fan politikası kapısını kullanır. Sabit sıralamanın üç ölü eylemi ve ilgili kod kaldırıldı. Fan kartı mevcut ayar popup’ına klavyeyle erişim sağlar. Fiziksel geri okuma **BLOCKED**, bütün fixture sonuçları **NOT TESTED**. |
| Live Telemetry, `MonitorPage.qml` | 4 | GPU süreç listesi göster/gizle, End Task, Cancel ve End process ortak eylemi kullanır. GPU kimliği ve süreç başlangıç zamanı doğrulanır. İptal ilk odağı alır. Backend hata metni dialogda kalır. GPU kimlik reddi, iptal, odak ve hata metni fixture **PASS**. Tüm görsel kombinasyonlar **NOT TESTED**. |
| Drivers / Firmware, `DriverPage.qml` | 3 | Mini ve dialog eylemlerinin yerel stil tanımları ortak ActionButton kullanır. MOK kapatma ikonuna erişilebilir ad verilir. Sürücü işlem durumu, lisans, Secure Boot ve transaction koşulları mevcut backend’lerden gelir. Altı dialogun Escape ve sayfa gizleme fixture’ı **PASS**. Tüm gerçek işlem ve varyantlar **NOT TESTED**. |
| **Toplam** | **58** | 53 tanım ortak bileşeni kullanır, 3 erişilemeyen tanım kaldırıldı, 2 zengin içerik kartı yerel Qt Button olarak kalır. Kaynak envanteri **PASS**. |

`ActionButton` ortak hover, pressed, görünür klavye odağı, enabled/disabled, selected ve erişilebilir ad sağlar. Loading metni ve yeniden giriş kapısı mevcut sağlayıcı durumundan sayfada türetilir. `NavigationItem` rota ve görünüm seçimine, `RefreshToolButton` ikon, tooltip ve bekleme göstergesine, `VendorAction` OEM kontrol durumuna bağlıdır. Sistem dosya seçicisi ve Qt ComboBox açılır davranışı kendi native Qt sözleşmesini kullanır.

## Özel popup’lar

| Kaynak | Başlangıç işlevi | R3 uygulaması ve kabul |
| --- | --- | --- |
| `SystemPage.formatPopup` | Markdown / Plain Text / JSON | ThemedComboBox. Seçim tercihi kaydeder ve raporu aynı seçimle yeniden üretir. Klavye ve Escape fixture **PASS**. |
| `SystemPage.actionPopup` | Preview / Copy on Open | ThemedComboBox. Hedef tercihini kaydeder. Kopyalama sonucu ayrı backend dönüşüdür. Klavye fixture **PASS**. |
| `SystemMonitorPage.killConfirmDialog` | SIGTERM ve nice onayı | ThemedDialog. Açılışta Cancel, kapanışta önceki odak veya süreç listesi. Kimlik ve Escape fixture **PASS**. |
| `MonitorPage.terminateProcessPopup` | GPU süreç onayı ve hata | ThemedDialog. İlk odak Cancel, doğrulanabilir kimlik olmadan End process kapalı. Sahte GPU kimlik reddi ve görünür hata fixture **PASS**. Fiziksel GPU **BLOCKED**. |
| `DriverPage.restartPopup` | Yeniden başlatma ve MOK yönlendirmesi | ThemedDialog ve mevcut içerik. Escape, focus, sayfa gizleme ve 640 × 460 sınır fixture **PASS**. |
| `DriverPage.currentDriverPopup` | Etkin sürücü ayrıntısı | Aynı dialog yaşam döngüsü fixture **PASS**. |
| `DriverPage.sourceSwitchBlockedPopup` | Kaynak geçişi engeli | Aynı dialog yaşam döngüsü fixture **PASS**. |
| `DriverPage.licensePopup` | Kaydırılabilir lisans ve açık kabul | Aynı dialog yaşam döngüsü fixture **PASS**. Lisans içeriği ve onay ayrı işlev. |
| `DriverPage.driverActionModalPopup` | Kurulum/kaldırma/güncelleme ve Secure Boot | Aynı dialog yaşam döngüsü fixture **PASS**. İşleme özgü onay ve kabul koşulları korunur. |
| `DriverPage.mokGuidePopup` | MOK yönergesi | Aynı dialog yaşam döngüsü fixture **PASS**. Çok adımlı metin ve kapatma eylemi korunur. |

Cooling sihirbazı ve Curve Studio, R2’nin 10 tanımının dışında iki ortak özel Popup. Adım akışı, grafik düzenleme ve kendi yaşam döngüsü vardır. Tüm popup’larda her dil, en uzun içerik, tema, DPI, dış tıklama ve hareket kombinasyonu **NOT TESTED**. [Görsel kabul](VISUAL-ACCEPTANCE.md#roc-ui-006-r3)
