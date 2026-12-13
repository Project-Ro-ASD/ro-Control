# Performans doğrulaması

Fedora 45 aarch64, Qt 6.11.2, offscreen yazılım çizimi. Önceki ROC-AI-001 Release ikilisi çalışmanın başında saklandı ve SHA-256 ile doğrulandı. Uygulama başlangıç ölçümü süreçteki Qt başlangıç çağrısından ilk `frameSwapped` olayına kadar. Boşta CPU ölçümü 3 s ısınma ardından 7 s işlem sayacı farkı. RSS aynı pencerenin sonundaki statm örneği. Varsayılan pencere 1280 × 800 mantıksal piksel ve %100 ölçek.

| Ölçüm alanı | Kabul |
| --- | --- |
| İlk kare, boşta CPU/RSS, eş örnekli karşılaştırma | PASS |
| 36 rota değişiminde ilk kare ve kare aralığı | PASS |
| Reduced Motion kare ölçümü ve yeniden boyutlandırma | PASS |
| Canlı CPU çiziminde kısa çalışma | PASS |
| Fiziksel GPU, doğal yenileme hızı, Wayland ve uzun süreli enerji | BLOCKED |
| Kurulu daemon CPU, RSS, GPU maliyeti | BLOCKED |

Ayrıcalıklı termal fixture, GUI çizim performansından bağımsızdır. 250 ms hedef, 375 ms fixture eşiği ve 60 s D-Bus CTest sınırı korunur.


| Boşta karşılaştırma (üç dönüşümlü çift) | ROC-AI-001 | ROC-UI-006 |
| --- | ---: | ---: |
| İlk kare medyanı (aralık) | 311 ms (251–379) | 289 ms (258–429) |
| Boşta CPU medyanı | %0,57 | %0,71 |
| Boşta RSS medyanı | 113,54 MiB | 114,76 MiB |

RSS farkı yaklaşık 1,22 MiB. CPU farkı bu ölçümün yaklaşık bir sayaç adımı. İlk kare aralıkları örtüşüyor. Üç koşu, istatistiksel performans iyileşmesi kararı için yetersiz. Testler aynı oturumda dönüşümlü yapıldı.

## Rota ve çizim

Her ikili aynı 12 rotayı üç kez dolaştı. Geçişler arasında 300 ms var. Her altıncı seçimde genişlik 1024 ile 1280 arasında değişti. İlk kare, rota isteği ile swap arasındaki süredir. Kare aralığı yalnız seçimin ardından gelen 240 ms içinde gözlenen ardışık swap olaylarını içerir. İlk swap ayrı tutulur. Yüzdelikler en yakın üst sıra yöntemiyle hesaplandı.

| Ölçüm | ROC-AI-001 | ROC-UI-006 |
| --- | ---: | ---: |
| Rota ilk kare, n | 36 | 36 |
| Rota ilk kare ortalama / p95 / p99 | 19,77 / 103,16 / 162,80 ms | 22,14 / 92,26 / 191,93 ms |
| Ardışık swap aralığı, n | 182 | 538 |
| Ardışık swap ortalama / p95 / p99 | 11,71 / 33,78 / 183,92 ms | 12,05 / 19,66 / 25,71 ms |
| 16,7 ms üzerindeki aralık | 15 | 120 |
| 33,3 ms üzerindeki aralık | 10 | 0 |
| En uzun ardışık aralık | 192,69 ms | 29,63 ms |

Hareket eklenen ikili daha fazla kare üretti. Değişen kare sayısı dağılımları doğrudan GPU süreleri gibi yorumlamayı engeller. İlk Drivers açılışı 162,80 ms'den 191,93 ms'ye çıktı. Hardware medyanı 12,70 ms'den 28,23 ms'ye çıktı ve her Hardware seçimi yeniden boyutlandırmayla aynı adımda. Bu farklar sahne grafiği izine kadar ayrıştırılmadı. Rota ve yeniden boyutlandırmayı ayrı örneklerle incelemek ROC-PERF-001 kapsamındadır.

| Canlı CPU grafiği (birer yaklaşık 20 s koşu) | ROC-AI-001 | ROC-UI-006 |
| --- | ---: | ---: |
| Geçerli CPU örneği | 19/20 | 19/20 |
| Gözlenen kare | 82 | 102 |
| Ortalama CPU | %0,70 | %0,86 |
| Son RSS | 119,86 MiB | 121,41 MiB |

Canlı örnekleme kabulü **PASS**. Uzun süreli çalışma ve ayrı animasyon CPU/GPU maliyeti **NOT TESTED**. Sistem bus sahibi değiştiğinde yerel CPU örnekleri korundu. Daemon fixture maksimumları 375 ms sınırının altında. [Regresyon özeti](../ROC-UI-006-RESULTS.md#otomatik-regresyon)

Ham günlükler `build/roc-ui-006/*-frames.log`, `*-live.log` ve `same-*-idle-*.log` altındadır.


Reduced Motion koşusunda 36 rota ilk karesi gözlendi. İlk kare ortalama 21,45 ms, p95 125,95 ms ve p99 194,01 ms. Ardışık swap sayısı 179, ortalama 11,52 ms, p95 41,70 ms ve p99 190,65 ms. 33,3 ms üzeri dokuz aralık var. Hareketli koşudaki 538 aralığa karşı ölçülen 179 aralık, geçişler sırasında daha az ara kare üretildiğini gösterir. Sabit yenileme hızı veya ekran kaydına yönelik kabul açık.

Sayısal performans koşuları, yalnız RTL zaman etiketi yerleşimini düzelten son değişiklikten önceki LTR GUI ikilisiyle yapıldı. Son RTL düzeltmesi için ayrı görsel ve otomatik doğrulama yürütüldü.

## ROC-UI-006-R2

Referans `b90e350` Release ikilisi, aday ikinci tur Release ikilisi. Fedora 45 aarch64, Qt 6.11.2, offscreen yazılım çizimi ve %100 ölçek. İlk kare ölçümü Qt başlangıç çağrısından ilk gözlenen `frameSwapped` olayına kadar. Kullanılabilir ilk kare, görünür pencere ile yerleşmiş ve boyutu sıfırdan büyük etkin sayfa öğesini taşıyan ilk swap. Bu ölçüt canlı telemetri bekleme süresini içermez. Rota hazır olma ölçümü seçimden etkin öğenin aynı koşulları sağlamasına kadar. İlk swap öncesinde de gözlenebilir.

| Beş dönüşümlü eş örnek | İlk tur referansı | R2 |
| --- | ---: | ---: |
| İlk swap medyanı ve aralık | 263 ms, 261–438 ms | 273 ms, 259–305 ms |
| İlk kullanılabilir swap medyanı | 263 ms | 273 ms |
| Boşta CPU medyanı, 3 s ısınma ve 7 s pencere | %1,43 | %2,00 |
| Boşta RSS medyanı | 114,38 MiB | 114,63 MiB |

Rota koşusunda 1280 × 800 sabit pencere ile 12 rota beş kez seçildi. Yeniden boyutlandırma koşusunda Overview açıkken 1024 ve 1280 arasında 60 geçiş yapıldı. Her olaydan sonraki 240 ms içindeki swap olayları toplandı. İlk swap ayrı, yüzdelikler en yakın üst sıra yöntemiyle hesaplandı.

| İş yükü | Hazır olma medyanı | İlk swap medyan / p95 | Ardışık swap n | Ardışık swap p95 / p99 |
| --- | ---: | ---: | ---: | ---: |
| Referans, hareketli rota | 7,59 ms | 29,12 / 49,56 ms | 803 | 19,41 / 27,17 ms |
| R2, hareketli rota | 7,57 ms | 27,72 / 51,03 ms | 799 | 19,95 / 26,22 ms |
| R2, Reduced Motion rota | 7,60 ms | 25,54 / 58,02 ms | 251 | 60,37 / 181,54 ms |
| R2, hareketli boyut değişimi | 0,24 ms | 20,37 / 29,28 ms | 920 | 21,11 / 75,66 ms |
| R2, Reduced Motion boyut değişimi | 0,24 ms | 22,86 / 29,60 ms | 160 | 113,09 / 173,40 ms |

| Rota ölçümü | Referans | R2 |
| --- | ---: | ---: |
| Drivers soğuk ilk swap | 185,51 ms | 183,99 ms |
| Drivers sıcak ilk swap medyanı (dört seçim) | 20,07 ms | 18,58 ms |
| Hardware soğuk ilk swap | 123,14 ms | 137,31 ms |
| Hardware sıcak ilk swap medyanı (dört seçim) | 47,86 ms | 48,45 ms |

İlk turdaki 162,80 → 191,93 ms Drivers ve 12,70 → 28,23 ms Hardware sayıları farklı iş yüklerine ait. R2 sabit boyutlu eş iş yükünde Drivers soğuk açılışı benzer ölçüldü. Hardware için tek soğuk örnekte 14,17 ms fark kaldı. Sıcak örnekler yakın. Drivers soğuk R2 seçim çağrısı 177,26 ms ve ilk swap 183,99 ms sürdü. Hardware için 129,56 ms ve 137,31 ms ölçüldü. Bu koşuda gecikmenin çoğu çizimden önceki senkron rota seçimi ve sayfa hazırlığında. Bir soğuk örnek ve dört sıcak tekrar kesin gerileme veya iyileşme kararı için yetersiz.

Reduced Motion'da ilk rota ve resize swap medyanları hareket açık koşuluna yakınken ardışık swap örnek sayısı belirgin düştü. Bazı sonraki swap olayları 195,00 ms aralıkla geldi. Benzer uzun aralıkların yalnız pencere boyutlandırmada da görünmesi, eski bulgunun yalnız sayfa yaratımıyla açıklanamayacağını gösteriyor. Azalan ara kare sayısı nedeniyle bu aralıklar render süresi olarak yorumlanamaz. Offscreen yazılım çalışmasında `QSG_RENDER_TIMING=1` ayrıntılı scene graph faz zamanları üretmedi. QML Profiler izi ve GUI/render thread atfı **NOT TESTED**. Fiziksel GPU, doğal yenileme hızı ve 60 FPS **BLOCKED**.

Sidebar genişliği ve dialog opaklığı dokuz örnekle kaydedildi. Bunlar yaklaşık 42 ms aralıklı offscreen örneklemeler. [Sidebar](r2-screens/motion-sidebar.webp), [dialog açılışı](r2-screens/motion-dialog-open.webp) ve [dialog kapanışı](r2-screens/motion-dialog-close.webp)

Ham çıktı `build/roc-ui-006-r2/perf-final`, `performance-summary.log` ve `motion-fixture.log` altında. [R2 kabul raporu](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

Referans, ROC-STAB-001’i içeren doğrulanmış `origin/main` ağacından (`2765d7e`) yerel Release olarak yeniden derlendi. Tarihsel STAB ikilisi bu çalışma ağacında mevcut değildi. Referans SHA-256 `aec1ac6e6aac1f772df42e61d6102d4d8597781e6109c5270a3f9700c65b7fd4`, R3 SHA-256 `5121b5aadebc44b1096be5a362f22248fe7d0fa43b4c0c0d27adca0191410875`. Qt 6.12.1, yazılım çizimi, CPU 2–3, ayrı XDG dizinleri. Başlangıç üçer örnek, boşta yedi saniye örnek penceresi. Referans ve son aday farklı zaman dilimlerinde ölçüldü. Zamanlayıcı ve ana makine yükü için eşlenmiş tekrar yok, dolayısıyla farkın kaynağı ayrıştırılamadı.

| Ölçüm | Referans | R3 | Karar |
| --- | ---: | ---: | --- |
| İlk kare ve ilk kullanılabilir kare, medyan | 375 / 375 ms | 428 / 428 ms | PASS (ölçüm) |
| Boşta CPU / RSS, medyan | %1,29 / 120,41 MiB | %2,00 / 120,98 MiB | PASS (ölçüm) |
| 60 rota geçişi, komut / ilk swap medyan | 1,36 / 9,32 ms | 5,34 / 16,66 ms | PASS (ölçüm) |
| 60 Reduced Motion rota geçişi, komut / ilk swap | 1,29 / 8,76 ms | 6,82 / 18,97 ms | PASS (ölçüm) |
| 60 pencere boyutlandırması, ilk swap | 4,74 ms | 14,10 ms | PASS (ölçüm) |
| 60 Reduced Motion boyutlandırması, ilk swap | 4,91 ms | 15,95 ms | PASS (ölçüm) |
| Canlı CPU telemetrisi, yaklaşık 20 s | 19 geçerli örnek, %0,61 CPU | 20 geçerli örnek, %1,95 CPU | PASS (örnek akışı ve ölçüm) |
| Belirli dialog/popup kare süreleri ve GUI thread atfı | OEM örnek kareleri ve QML durum zamanları | OEM açılma/kapanma klipleri | NOT TESTED (eşlenmiş izleme) |
| Fiziksel 60 FPS | Yazılımsal swap örnekleri | Yazılımsal swap örnekleri | BLOCKED |

Rota komutu ölçümü `requestedPageId` ayarının senkron bölümüdür. İlk kullanılabilir rota görünümü, yüklenmiş ve pozitif boyutlu aktif öğeyi doğrular. Telemetri örneklemesi ve fiziksel akıcılığın ayrı ölçütleri vardır.

| Rota | Referans ilk komut / ilk swap | R3 ilk komut / ilk swap | Sıcak ilk swap medyanı, referans → R3 |
| --- | ---: | ---: | ---: |
| Hardware | 132,78 / 138,43 ms | 157,80 / 163,56 ms | 14,46 → 24,48 ms |
| Drivers | 249,37 / ölçüm penceresini aştı | 258,25 / ölçüm penceresini aştı | 9,18 → 13,22 ms |
| Live Telemetry | 26,66 / 32,58 ms | 22,79 / 28,23 ms | 9,63 → 16,83 ms |

Hardware ilk swap süresinin büyük bölümü rota ayarının senkron kısmına denk geliyor. Drivers ilk komut her iki ikilide 240 ms swap örnek penceresini aşıyor. ROC-PERF-001 girdisi olarak `src/backend/system/controlclient.cpp` içindeki `m_bus.call(..., QDBus::Block, timeoutMs)` ve ilk rota yükleme zincirindeki senkron QML/sağlayıcı çalışması izlenebilir. Bu ölçüm çağrı başına GUI thread blok süresini ayırmadı. Farkın R3 kaynaklarına nedensel atfı **NOT TESTED**. Ham ölçümler `build/roc-ui-006-r3/perf/` altında.
