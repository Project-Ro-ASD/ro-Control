# Hareket yönergeleri

`Style.Motion`, Ro-Theme sürelerini uygulamanın mevcut Plasma çarpanı ve Reduced Motion ayarıyla uygular. Etkileşim süresi 120 ms, sayfa/gezinti süresi 185 ms ve eğri OutCubic. Çarpan sıfırken sayfa hareketi başlatılmaz ve bekleyen sayfa geçişi durdurulur.

| Etkileşim | Davranış | Kabul |
| --- | --- | --- |
| Sayfa değişimi | Rota hemen seçilir. Uygun sayfalarda yeni içerik %88 opaklıktan tam opaklığa çıkar. Yeni seçim önceki animasyonu durdurur. Overview, Cooling ve Diagnostics derhal tam opak görünür. | PASS |
| Sidebar | Tercih değişiminde genişlik ortak süreyle hedefe gider. Pencere daralma eşiği geçildiğinde kompakt ray doğrudan uygulanır. | PASS |
| Sekme ve buton | Dolgu rengi hızlı token ile hareket eder. Klavye odağı ve seçim fixture ile kontrol edildi. Bütün varyantların hareketli görsel kabulü açık. | NOT TESTED |
| Telemetri | Ham örnek ve boşluklar korunur. Görünmeyen Sparkline yeniden çizim istemez. | NOT TESTED |
| Dialog, tooltip, bildirim | Mevcut Qt davranışları. Yeni hareket tasarımı kabulü açık. | NOT TESTED |
| Kare hızı | Yazılım çizimi ölçümleri Performans Raporu'nda. GPU hızlandırmalı fiziksel kabul ayrı. | BLOCKED |

İşlem sonucu, yetki durumu, geçerli telemetri ve kritik uyarı animasyon bitişine bağlı değildir.

Reduced Motion koşusunun 36 rota ve 179 ardışık swap gözlemi [performans raporunda](PERFORMANCE.md#rota-ve-çizim). Sidebar ve sayfa geçişi için otomatik durum geçişi, fiziksel animasyon kabulünden ayrıdır.

## ROC-UI-006-R2

R2 ThemedDialog, açılış ve kapanışı Motion hızlı süresi ve ortak easing ile uygular. Reduced Motion fixture’ı Escape, rota değişimi, yeniden açılma ve onay davranışını denetler. Inline kritik uyarı metni anlık görünür. [R2 sonuç raporu](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

DriverPage mini ve modal eylemlerindeki yerel ölçek animasyonları ActionButton’ın kısa dolgu hareketine taşındı. Sekiz modal mevcut ThemedDialog geçişine bağlandı. Qt ComboBox yerel açılma ve klavye davranışını kullanıyor. Sayfa gizlenmesi dialogu kapatır. Reduced Motion süresi, Escape ve hızlı dialog kesintisi fixture’ı **PASS**. Tooltip, progress, tüm kart ve bildirim geçişlerinin ayrı görsel kapsamı **NOT TESTED**. Fiziksel GPU ve 60 FPS **BLOCKED**.
