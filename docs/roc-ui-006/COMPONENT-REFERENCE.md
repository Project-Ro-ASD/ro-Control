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

## ROC-UI-006-R3

| Bileşen | R3 kullanımı | Kanıt |
| --- | --- | --- |
| ActionButton | Ortak erişilebilir metin, ölçeğe bağlı iç boşluk ve mevcut klavye halkası. Sürücü mini ve dialog varyantları aynı bileşeni kullanır. | **PASS** (Space, focus, disabled, ortak palet fixture) |
| NavigationItem / ViewSelector | Hardware raporunda Overview Cards ve Code / Export. | **PASS** (seçim ve klavye fixture) |
| RefreshToolButton / VendorAction | İkonlu yenileme ve OEM doğrulanmış yetenek sunumu. | **PASS** (OEM/Services fixture kapsamı). Route-wide tooltip **NOT TESTED**. |
| ThemedComboBox | Format/hedef ve mevcut Settings/Telemetry seçicileri. RTL indicator ve iç boşluk. | **PASS** (RTL, Escape, klavye ile seçim ve rapor formatı fixture) |
| ThemedDialog | Sekiz modal yüzey mevcut Motion ve tema sözleşmesine geçti. İçerik ve yetki yolu sayfaya ait. | **PASS** (altı DriverPage dialogu ve CPU süreç onayı davranış fixture). GPU süreç hata durumu açık tema fixture’da **PASS**. |

[Button ve Popup denetimi](BUTTON-POPUP-AUDIT.md)
