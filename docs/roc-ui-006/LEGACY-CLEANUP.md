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
