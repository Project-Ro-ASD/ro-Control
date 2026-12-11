# ROC-DRV-001 — Sürücü ve firmware yönetimi

## 1–2 · Git ve ROC-DIAG-001 kapanışı

Başlangıç ve teslim dalı `feat/roc-drv-001-driver-firmware-management`, HEAD `1f8e5d8`. Başlangıçta indeks boştu. CMake, Driver Center ve HardwareProbe düzenlemeleriyle birlikte iki yeni firmware sağlayıcı dosyası çalışma ağacındaydı. Çalışma aynı dal ve commit üzerinde, boş indeksle teslim edildi.

ROC-SEC-001 kapanışı `0f10d56`. ROC-DIAG-001 uygulaması `83e5826`, biçimlendirmesi `2d476ac` ve mevcut birleştirme kaydı `1f8e5d8` ile Git geçmişinde doğrulandı. Örnek Markdown içindeki gömülü JSON ile bağımsız JSON yapısal olarak eşleşti. Aynı snapshot 29 kontrol içeriyor. Teşhis kataloğu kanıt kaynaklarının kapsamını açıklıyor. Önceki rapordaki Release ve ASan/UBSan 30/30, QML 42/42 dört ölçekte, Python 16/16, QtTest teşhis 19/19 ve sırasıyla 1.580/1.583 mesaj değerleri tarihsel teslim kayıtlarıdır. 330 ms ilk kare, %0,71 CPU, 113,81 MiB RSS ve 248–254 ms daemon aralığı da o oturuma aittir. [ROC-DIAG-001 raporu](ROC-DIAG-001-RESULTS.md) · [Teşhis kataloğu](ROC-DIAG-001-CATALOG.md)

## 3–5 · Mimari, eksikler ve uygulama

| Bileşen | Veri, sınır ve hata davranışı | Yerel test |
| --- | --- | --- |
| Driver Center | PCI/DRM kimliği, sürücü bağı, sysfs modülü, RPM ve yerel aday cache’i. Aygıt, bağ, modül, paket, sürüm ve sahada doğrulama ayrı alanlar. Aday eksikliği ve bayatlık ayrı durum. | `test_driver_center`, `test_driver_page` |
| Driver Transaction | Mevcut NVIDIA işlem motoru, hedef, yetki, ön inceleme, işlem ve son durum. Paket ve donanım mutasyonları mevcut sistem geneli sınırlarına tabidir. İptal, yetki reddi ve kısmi sonuç korunur. Merkezde oturum içi sınırlı işlem geçmişi. | `test_driver_transaction`, `test_driver_page` |
| HardwareProbe ve GPU sağlayıcıları | PCI, DRM, sysfs sınıf ve platform kayıtları, modül dosyası ve `modinfo`. NVIDIA, AMD, Intel ve genel sağlayıcıların telemetri sözleşmesi korunuyor. Eksik aygıt/araç için kısıtlı kanıt. | `test_detector`, `test_monitor`, `test_advanced_metrics` |
| ProviderRegistry | Destek, kontrol kabiliyeti, ölçüm ve fiziksel kanıt alanları. Genel ve VM sağlayıcılarında gözlemlenen kapsamla sınırlı. | `test_architecture`, `test_driver_center` |
| Kernel Ecosystem | Çalışan kernel ile kurulu sonraki kernel, Fedora/RO-Kernel, headers ve modül imza kanıtı. Aygıt uyumu ve kimlik ayrı. | `test_kernel_ecosystem` |
| OEM Device Center | DMI kimliği, model profili, gözlemlenen modül ve araçlar, özellik bazında kontrol durumu. Eksik araç ve destek verisi görünür. | `test_oem_providers` |
| AI Runtime Center | Sentinel IPC, cihaz düğümü ve opsiyonel kullanıcı alanı paket kanıtları. Eksik Sentinel/runtime sonucu açık kalır. | `test_ai_runtime`, `test_sentinel_integration` |
| ControlClient, Polkit ve yardımcı | Control1 bağlantısı, yetki, termal koruma ve sabit kapsamlı yardımcı işlemler. Kopuş, deny ve gecikme senaryoları mevcut. | `test_dbus_service`, `test_health_guard`, `test_system_integration` |
| RO Store / RPM | Öneriden izinli paket ve repo kimliğiyle gezinme. Şema ve sürüm uyuşmazlığı, bağlantı kaybı ve manuel arama yolu. DNF aday sorgusu, RPM kurulum kanıtı ve yerel repo ayarı ayrı. | `test_driver_center`, `test_kernel_ecosystem`, paketleme testleri |
| DiagnosticsCenter | Mevcut kanıt, geçerlilik, önem ve şema sözleşmesi. Yerel sürücü sayıları ve fwupd özetleriyle genişletildi. | `test_diagnostics`, QML testleri |

Önceden başlatılmış backend çalışması ortak sürücü değerlendirmesini, platform envanterini, işlem planlarını ve fwupd sağlayıcısını içeriyordu. Tamamlama sırasında firmware sorgusu envanter ve paket sorgularından ayrıldı. Firmware sorgusu sayfadaki açık eylemle işçi üzerinde çalışıyor. İki sorgunun tamamlanma sırası sonuç kaybına yol açmıyor. D-Bus `aa{sv}` verisi Qt’nin tipli çözümlemesine geçirildi. Power ve aday verileri eksik olduğunda uygunluk belirsiz. PCI kimlik kontrolü, OEM modül yükü ile aygıt bağının ayrımı ve firmware güç koşulları fixture’a eklendi. Sürücü sürümü doğrulanmadığında kart bunu açıkça gösteriyor.

## 6–9 · GPU, OEM ve genel Linux kapsamı

NVIDIA için Nouveau ile NVIDIA bağı, modül yükü, paket EVR’si, kullanıcı alanı ve kernel bileşeni, imza, yeniden başlatma ve CUDA ayrı kanıtlardır. Açık modül aile çıkarımı tanınan model aileleriyle sınırlandırıldı. Dağıtım ve sürücü dalı ürün kimliğiyle ayrıca doğrulanmalı. AMD için `amdgpu`/legacy, Mesa, Vulkan, firmware RPM ve ROCm/HIP kanıtları ayrı. Intel için `i915`/`xe`, iGPU/Arc ve Level Zero/oneAPI ayrı. OEM marka/model, beklenen modül, araç ve kontrol kabiliyeti görülebilir. Ağ, Bluetooth, ses, depolama, USB, ARM64 ve sanal aygıtlar salt okunur envanter kapsamındadır. [Bağımsız GPU, OEM ve firmware matrisi](ROC-DRV-001-COMPATIBILITY.md)

## 10–11 · Kernel, Secure Boot ve firmware

Bekleyen kernel için modül dosyası, vermagic, bağımlılıklar ve kernel-devel ayrı kanıtlardır. Yerel preflight sınırlı bir incelemedir. İmzalı dosya ve fiilen yüklenmiş modül birbirinden bağımsız ölçülür. Diskteki dosyanın o anda çalışan modülün bire bir karşılığı olduğu doğrulanamadığında anahtar güven zinciri belirsiz kalır. Yerel gözlemde firmware ve driver yeniden başlatma durumları ayrı bölümlerde gösterilir.

fwupd sağlayıcısı `org.freedesktop.fwupd` üzerindeki `GetDevices`, `GetRemotes`, `GetUpgrades` ve Properties `GetAll` okumalarını kullanır. Bunların tel imzaları 1.9.31 ve güncel upstream tanımlarından denetlendi. Opsiyonel özellikler sürüme göre eksik olabilir. Sorgu, alınan aday ile güç ve engel kanıtını kaydeder. Sürüm düşürme imkânı aygıta özel ve doğrulanana kadar belirsiz. Canlı LVFS metadata tazeliği ve gerçek donanım uygunluğu BLOCKED. [fwupd 1.9.31 D-Bus](https://github.com/fwupd/fwupd/blob/1.9.31/src/org.freedesktop.fwupd.xml) · [Güncel D-Bus tanımı](https://github.com/fwupd/fwupd/blob/main/src/org.freedesktop.fwupd.xml) · [Bayraklar ve güvenlik koşulları](https://github.com/fwupd/fwupd/blob/1.9.31/libfwupd/fwupd-enums.h)

## 12–15 · İşlem sözleşmesi, altyapı, teşhis ve güvenlik

- İşlem planı aygıtı, sürümü, kaynağı, mimariyi, kernel ve Secure Boot koşulunu, ön incelemeyi ve geri dönüş kısıtını taşır. Repo eşleşmesi ayrı bir preflight durumu. RO Store `Navigation1` gezinme sınırı korunur. Gerçek dağıtım, bağımlılık çözücüsü ve repository’ler arası kabul ROC-INT-001’de BLOCKED. [RO Store sözleşmesi](ROC-INT-001-RO-STORE.md)
- Ro-Infrastructure derleme, imzalama ve yayın altyapısıdır. RO-Repo kaynak arşivleme planı ve mevcut RPM kanal kimlikleri geçerlidir. Sentinel, RO-Kernel, OEM araçları ve AI runtime paketlerinin dağıtım durumu, paket imzaları ve metadata doğrulaması ROC-INT-001 açık kalemidir. [RPM ve yayın sözleşmesi](ROC-INT-001-RO-REPO.md)
- DiagnosticsCenter mevcut `schemaVersion` ile `driver.inventory` ve `firmware.provider` kurallarını kullanır. Sürücü bağı ve sürüm eksikleri, bayat veri, işlem hatası ve reboot sonrası doğrulama için toplu kanıt eklenir. Firmware hatası durum olarak yansır. Kimlik, firmware servis hata metni ve ham aygıt özellikleri bu özetlerden dışa aktarılmaz. Genel kernel journal örneği hata sayısını verir. Aygıta özgü modül yükleme hatası için işlem kaydı veya ayrıntılı journal incelemesi gerekir.
- Ayrıcalıklı sürücü zinciri mevcut Driver Transaction ve Polkit üzerinde kalır. Yerel fixture ve VM oturumları salt okunur. Fiziksel paket, kernel ve firmware değişikliği yürütülmedi. Aynı PCI BDF’nin tekrar kullanımı ve yetki ile eylem arasındaki kimlik yarışı P1 kapsamındadır.

## 16–18 · Regresyon, performans ve yerelleştirme

| Doğrulama | Durum | Bu oturumun kanıtı |
| --- | --- | --- |
| Release CTest | PASS | 30/30, 61,37 s. |
| Debug ASan/UBSan CTest | PASS | 30/30, 73,12 s. AddressSanitizer ve UndefinedBehaviorSanitizer etkin. |
| Driver Center / Diagnostics QtTest | PASS | 15/15 ve 19/19, kurulum ve temizlik dahil. |
| QML ölçekleri | PASS | %100, %125, %150, %200 için 42/42. DriverPage firmware düğmesi ve eylem bağlantısı her ölçekte 3/3. |
| Paketleme Python | PASS | 16/16. |
| Kontrollü sistem entegrasyonu | PASS | Güç profili ve backlight fixture’ı Release ve Debug 4/4. D-Bus kopuşunda CPU örnekleri sürdü ve bağlantı geri geldi. |
| Gerçek NVIDIA SMI ve canlı systemd zinciri | NOT TESTED | CTest alt senaryoları, yalıtılmış ortamda sağlayıcı olmadığından atlandı. |
| Gerçek fwupd/LVFS, fiziksel donanım ve kurulu RPM | BLOCKED | İzole D-Bus fixture’ı ölçüldü. Fiziksel kontrol ve dağıtım zinciri için laboratuvar gerekli. |

| İstenen senaryo | Durum ve kanıt |
| --- | --- |
| Paket var, modül etkin değil, aygıt bağlı değil | PASS. NVIDIA fixture’ında paket ve modül dosyası mevcut, modül yükü ve aygıt bağı yok. |
| Çoklu GPU, DRM sırası ve PCI kimliği değişimi | PASS. Intel/AMD eşzamanlı envanter, aynı PCI adresinde değişen aygıt kimliği ve DRM yeniden numaralandırma fixture’ları. |
| Çalışan/bekleyen kernel, eksik kernel-devel, belirsiz Secure Boot ve imza | PASS. Kernel Ecosystem ve Driver Center fixture. Bekleyen kernel’i gerçekten başlatma NOT TESTED. |
| Paket kaynağı ve güncelleme tazeliği | PASS. Snapshot yenilenirken yerel cache TTL, mimari filtresi ve eksik repo eşleşmesi. Gerçek metadata tazelik ve paket imzası BLOCKED. |
| Yetkilendirme reddi, iptal ve başarısız işlem | PASS. Mevcut işlem motoru fixture’ları. Gerçek Polkit ajanı BLOCKED. |
| RO Store bağlantı kaybı | PASS. İstemci sözleşmesinde sahte sağlam, uyumsuz ve kullanılamayan sağlayıcı. Gerçek uygulama bağlantısı BLOCKED. |
| Firmware sağlayıcısı yokluğu ve güç engeli | PASS. Sağlayıcı yokluğu, ayrı işçi, AC/batarya engeli, bilinmeyen güç, aday verisi kaybı ve yeniden başlatma modeli. D-Bus fixture’ında `aa{sv}` üzerinden sürüm, kaynak ve düşük batarya engeli doğrulandı. |

Dört dilin her birinde **1.600 QML kaynak iletisi**, eksik çeviri sıfır. Ortak açılır ayrıntı düğmeleri, metinsel durumlar ve satır kaydırma korundu. Firmware eyleminin görünen adı, Tab odağına katılımı ve sinyal bağlantısı DriverPage fixture’ında doğrulandı. Mevcut QML paketi sentetik uzun metin ve RTL kontrolleri içeriyor. Gerçek ekran okuyucu ve fiziksel ekran ayarları NOT TESTED.

### Performans

Taban ikilisi `1f8e5d8` Git arşivinden bu oturumda Release olarak derlendi. AArch64 QEMU, Qt 6.11.2, 1280 × 800, yazılım çizimi ve yalıtılmış IPC kullanıldı. Boşta ölçümler 3 s ısınma, 7 s gözlem ve dönüşümlü üç tekrar. Sayfa ve sorgu süreleri tek örnektir. Fiziksel hızlandırma ve gerçek fwupd/LVFS gecikmesi NOT TESTED.

| Ölçüm | ROC-DIAG-001 | ROC-DRV-001 |
| --- | ---: | ---: |
| İlk kare medyanı ve aralığı | 300 ms (288–577) | 292 ms (285–311) |
| Boşta CPU medyanı | %0,57 | %0,71 |
| Boşta RSS medyanı | 113,16 MiB | 113,88 MiB |
| Canlı CPU örnekleri | 19/20 geçerli (19,9 s) | 19/20 geçerli (19,9 s) |
| Canlı telemetride CPU ve RSS | %0,80 · 120,85 MiB | %0,75 · 120,72 MiB |
| Canlı telemetride sunulan kare | 82 | 82 |
| Drivers sayfasında ilk kare | 173 ms | 175 ms |
| Sürücü envanteri işçisi | NOT TESTED | 220 ms (izole VM) |
| Firmware sağlayıcı sorgusu | NOT TESTED | 1 ms (D-Bus fixture), 0 ms (veri yolu yok) |

Son CTest koşusunda GPU örnekleme tepe aralıkları Release için 255/267/266 ms, ASan/UBSan için 257/260/259 ms olarak ölçüldü. Kontrollü yükte GPU örnekleme tepe aralıkları taban/yetki/envanter için **252/262/256 ms**. 600 ms yetkilendirme beklemesinde 15 olay döngüsü ilerlemesi ve en uzun aralık 50 ms. Ayrı daemon fixture ölçümü **244–256 ms**, SIGTERM çıkışı 0. 250 ms hedef ve 375 ms termal fixture eşiği korundu. Günlükler `build/roc-drv-001/logs/` altında.

## 19–20 · Değişen dosyalar ve temsilî ekranlar

- Derleme ve sürücü modeli. `CMakeLists.txt`, `src/backend/drivers/{drivercenter,firmwareprovider}.{h,cpp}`, `src/backend/system/hardwareprobe.{h,cpp}`.
- Teşhis bağlantısı. `src/main.cpp`, `src/backend/system/diagnosticscenter.{h,cpp}`, `src/qml/pages/DiagnosticsPage.qml`.
- Drivers görünümü ve çeviri. `src/qml/pages/DriverPage.qml`, `i18n/ro-control_{en,tr,de,es}.ts`.
- Fixture ve teslim. `tests/test_driver_center.cpp`, bu rapor, uyumluluk matrisi ve `docs/roc-drv-001/`.

- [Türkçe açık tema, izole VM ve firmware sağlayıcısı yokluğu](roc-drv-001/drivers-firmware-light-tr.png)
- [İngilizce koyu tema, sahte USB firmware adayı ve düşük batarya engeli](roc-drv-001/drivers-firmware-fixture-en.png)

## 21–24 · Fiziksel kabul, riskler ve karar

| Öncelik | Durum | Açık kalem |
| --- | --- | --- |
| P0 | NOT TESTED | Fiziksel firmware/termal arıza enjeksiyonu ve güç kaybı davranışı. |
| P1 | BLOCKED | Sayısal PID yeniden kullanımı, PCI BDF/hwmon/DRM/depolama tekrar kullanımı ve işlem sırasında kimlik değişimi. |
| P1 | BLOCKED | Fiziksel soğutma, askı/uyanma, daemon kill/stall, fiziksel ayarların geri dönüşü, kurulu RPM/Polkit/SELinux ve tarihsel 552 ms sapmasının sebebi. |
| P2 | BLOCKED | Donanım, dağıtım, kernel ve sürücü dalı başına grafik/compute iş yükü, Secure Boot altında yeniden başlatma, gerçek GPU ve fwupd/LVFS. ROC-INT-001 paket kimlikleri, kanal, imza ve gerçek navigasyon. |
| P3 | NOT TESTED | Fiziksel hızlandırmalı çizim, gerçek ekran okuyucu, üretim RTL kataloğu ve uzun süreli oturum. |

Fiziksel kabul için ayrı laboratuvarda ürün/alt sistem kimliği, kernel ve Secure Boot, kurulu RPM ve etkin sürücü sürümü, soğuk açılış ve yeniden başlatma sonrası bağ, grafik/compute iş yükleri, OEM durumları ve gerçek Polkit sınırı kaydedilmeli. Paket, metadata veya firmware değişikliği ayrı kabul kapsamındadır.

**PASS · Yerel yazılım, fixture ve QEMU’da salt okunur keşif, kanıt sunumu ve işlem planlama.** **BLOCKED · Fiziksel sürücü/firmware kabulü, kurulu RPM/Polkit ve ROC-INT-001 uçtan uca entegrasyonu.**

ROC-PWR-001 için termal örnekleme ve kullanıcı güç eylemlerinin işçilerini ayrı tut. AC/batarya kanıtında gözlem yaşı, çoklu batarya, askı/uyanma ve güç kaynağı hotplug geçişlerini fixture ile doğrula. Profilin talep edilmesi, uygulanması ve geri okunmasını ayrı olaylar olarak kaydet. Fiziksel güvenlik ve 375 ms eşiği için daemon zamanlamasını aynı ölçüm yöntemiyle karşılaştır.
