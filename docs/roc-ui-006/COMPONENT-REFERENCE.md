# Bileşen referansı

| Bileşen | Kullanım ve durumlar | Kabul |
| --- | --- | --- |
| ActionButton | Primary, neutral, tertiary, danger, warning ve success tonları. Hover, pressed, checked ve disabled görünümü. Anlık klavye odak halkası ve metin sarma. Devam eden işlemin enabled bağını çağıran sayfa yönetir. | PASS |
| NavigationItem ve ViewSelector | Sidebar ve alt görünüm seçicisi. Klavye ile tıklanabilen Button, görünür seçim ve kompakt açıklama. | PASS |
| StatusIndicator | Rolü StaticText. Global Control1 durumu metin ve renk kullanır. İşlem sonucu kendi sayfasında görünür. | PASS |
| MetricCard, SurfaceCard, SectionPanel | Mevcut kart ailesi. Birim, değer, kaynak ve ayrıntı işlevleri korunur. Kart ailesinin kapsamlı revizyonu açık. | NOT TESTED |
| StatusBanner, EmptyState, ThemedProgressBar | Uyarı, eksik örnek ve gerçek ilerleme. Fan örnek yokluğu için bağlantı ve donanım kanıtı ayrı. | NOT TESTED |
| TelemetryChart ve TelemetrySparkline | Grafik, birim, erişilebilir örnek açıklaması ve klavye örnek seçimi. Eksik örnek sıfır çizilmez. | NOT TESTED |
| Dialog, icon-only, toggle ve bildirim | Mevcut bileşenler ve yerel kontroller. Ürün genelinde tam etkileşim matrisi açık. | NOT TESTED |

## ROC-UI-006-R2

R2, ThemedDialog, Services ve OEM eylemleri ile tam saran StatusBanner için kaynak değişiklikleri içerir. Rota bazındaki kontrol kaynağı envanteri bağımsız raporda yer alır. [R2 sonuç raporu](../ROC-UI-006-R2-RESULTS.md)
