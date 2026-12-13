# Eski bileşenler ve uyumluluk

| Aday | Karar ve dayanak | Kabul |
| --- | --- | --- |
| Overview bağlantı rozeti ve ikili yardımcı özellik | Global kabuk ControlClient durumunu doğrudan gösterdiği için kaldırıldı. CMake, QML ve test aramasında ayrı özellik tüketicisi bulunmadı. | PASS |
| Cooling'deki yinelenen bağlantı ve başlangıç talimatı | Tek açıklama bölümü ve ortak durum etiketi kullanılıyor. Termal uyarı ve işlem sonucu önceliği korunuyor. | PASS |
| Ortak QML bileşenleri | Statik çağrılar, `qmldir`, Qt kaynak kaydı ve fixture referansları kontrol edildi. Başka bileşen dosyası kaldırılmadı. | PASS |
| Uygulama sayfaları ve dinamik yükleme | Route ID'leri ve `RetainedPage` bağları korunuyor. Hardware, Power ve Ecosystem tek yükleyici kullanmaya devam ediyor. | PASS |
| IPC ve yerel depo tanımları | Legacy D-Bus bridge, Control1, mevcut RPM kimliği, tema ve ayar kalıcılığı korunuyor. | PASS |
| Kapsamlı C++, SVG, JS, çeviri ve polling temizliği | Silme için bütün dinamik ve paket bağımlılıklarının kanıtı açık. | NOT TESTED |

## ROC-UI-006-R2

R2, Services durum çiplerinin ve Open Logs kontrolünün özel stillerini ve StatusBanner içindeki kullanılmayan fallback temayı kaldırdı. Qt QML kaydı ve test yükleyicileri ortak dialog tipini kullanır. Geniş kapsamlı kaynak ve polling silme incelemesi açık. [R2 sonuç raporu](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

- **PASS**. İki tanılama seçicisinin özel MouseArea, popup, delegate ve boya kodu ortak ComboBox ve ViewSelector’a taşındı. Sistem raporu format/hedef tercihleri mevcut API’de.
- **PASS**. Sekiz kopya modal yüzey ve DriverPage’in iki özel button boyaması mevcut ThemedDialog ve ActionButton’a taşındı. Lisans, firmware ve sürücü işlem koşulları içerikte.
- **PASS**. Cooling’de readonly false sıralama bayrağı, erişilemeyen tamamla/iki ok kontrolü ve sabit sıralamayı tekrar hesaplayan ölü callback kaldırıldı. CPU → GPU → diğer donanım sırası aynen uygulanıyor.
- **PASS**. Değişen bileşenler mevcut QML kaynak ve CMake kayıtlarıyla derleniyor. C++ backend, JS, kaynak listeleri, IPC, CTest süreleri ve paketleme tanımları HEAD ile eşleşiyor.
- **NOT TESTED**. Ürün genelindeki tüm dinamik yükleme, eski çeviri silme uygunluğu ve ayar migrasyonu kombinasyonları. Kullanımdan kalktığı kanıtlanan QML kodu dışında uyumluluk temizliği açık.
