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
