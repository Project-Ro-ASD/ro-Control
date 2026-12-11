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
