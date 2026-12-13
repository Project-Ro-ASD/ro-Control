# ro-Control tasarım sistemi

Tasarım, mevcut Ro-Theme token'larını ve Qt Quick Controls stillerini temel alır. `Theme.qml` açık, koyu ve sistem paletini ortak renk rollerine dönüştürür. `ControlMetrics.qml` uygulamaya özgü tipografi, kontrol boyutu, grafik çizgisi ve kabuk eşiklerini yönetir. `RoTokens.qml` harici Ro-Theme girdisinden üretilir.

| Rol | Uygulama | Kabul |
| --- | --- | --- |
| Yüzey | Pencere, gezinti, kart ve yükseltilmiş yüzey ayrımı. Global servis şeridi gezinti yüzeyiyle eşleşir. | NOT TESTED |
| Semantik renk | Bağlantı durumu metin ve nötr/başarı/uyarı rengiyle birlikte ifade edilir. Termal kritik durumlar mevcut güvenlik göstergelerini kullanır. | NOT TESTED |
| Tipografi | Sistem fontu, sayfa başlığı 28, bölüm 17, tam boy eylem 15, gövde 13, açıklama 12, metrik 30. Değerler uygulama ölçeğine bağlanır. | NOT TESTED |
| İkon | Mevcut yerel gezinme varlıkları ve işlevsel kontrol adları korunur. | NOT TESTED |
| Yerleşim | 1120 ölçekli pikselin altında dar gezinme rayı. Overview iç alanı 960 ölçekli pikselin altında ana kartları iki sütuna, ana bölümleri bir sütuna geçirir. | PASS |
| Grafik | Ortak Sparkline çizgisi 1,5 mantıksal piksel. Geçersiz örnekler çizgide boşluk bırakır. | NOT TESTED |
| Tema | Palet değiştirme ve kontrast fixture'ları ile fiziksel Plasma tema kabulü ayrı izlenir. | NOT TESTED |
| Elevation | Yüzey ve kenar çizgisi. Yeni blur, shader veya katman efekti eklenmedi. | PASS |

[Bileşen referansı](COMPONENT-REFERENCE.md) · [Hareket](MOTION-DESIGN.md) · [Görsel kabul](VISUAL-ACCEPTANCE.md)

## ROC-UI-006-R2

R2, ortak çalışma alanı ve Overview içerik genişliği sınırlarını ControlMetrics üzerinden uygular. Services ve OEM eylemleri ortak ActionButton kullanır. ThemedDialog mevcut tema rollerine bağlıdır. [R2 sonuç raporu](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

Metin eylemleri ActionButton’ın mevcut semantic tone, hover, pressed ve focus davranışını paylaşıyor. İç boşluk kompakt ve varsayılan varyantlarda UI ölçeğiyle büyüyor. Seçili log filtreleri aynı paletle backend filtresini gösteriyor. Dinamik bekleme ve yetki, ilgili işlem durumuna bağlı. Zengin Hardware kartları içerik düzenini koruyor ve klavye odağını belirginleştiriyor. ThemedComboBox ok ve metin boşluğunu Qt `mirrored` durumuyla birlikte taşıyor. Palet ve focus fixture **PASS**, kontrol durumlarının tüm kombinasyonları **NOT TESTED**.
