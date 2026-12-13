# Long-Running Stability Report

| Koşu | Sonuç | Kanıt |
| --- | --- | --- |
| 30 dakika görünür → gizli → görünür telemetri | **PASS** (ölçülen ikili) | 1.809,7 s, çıkış 0. Tarihçe en çok 300 satır. Son 30/60/300 s penceresinde 30/60/300 geçerli örnek. |
| Gizli görünüm | **PASS** | Gizlendiğinde 2.684 swap. Yeniden gösterilene kadar aynı sayıda kaldı. Dönüşten sonraki ilk kayıtta 1, sonraki kayıtta 10 geçerli CPU örneği. |
| RSS ve işçi sayısı | **PASS** (bu iz) | Görünür ölçümler 126,31–129,25 MiB. Son RSS 126,80 MiB. Gizli ve son görünür kesitlerde sürekli yükselme gözlenmedi. Son örnekte 8 süreç iş parçacığı. |
| Süreç CPU’su | Ölçüm **PASS** | Tüm koşu ortalaması %1,71. Görünür canlı telemetri, boşta CPU karşılaştırmasından ayrı bir iş yüküdür. |
| CPU rekabeti ve 512 MiB bellek yükü | **PASS** (375 ms fixture) | Release/Debug, her yükte termal süreklilik ve 900 ms güç sağlayıcı gecikmesi testleri geçti. Bellek yükü dokunulmuş resident tahsistir, cgroup reclaim garantisi yoktur. |
| Çok saatli soak, gerçek suspend ve model envanteri değişimi | **NOT TESTED** | Bu senaryolar için ayrı sonuç yok. |
| Son profil yazma kapısıyla yeniden 30 dakika | **NOT TESTED** | 30 dakikalık ikili, son uygulama profili ve donanım cache değişikliklerinden önce derlendi. |

İlk uzun süre denemesi komut oturumu sona erdiğinde yaklaşık 630 s’de kesildi. Geçerli 1.809,7 s koşu ayrı süreçte tamamlandı. Aday SHA-256 `637e706a9bdfa88fcaefddd546af1757d1a88c17d130cfc3d4f8cab4532b5e9e`. Ham iz `build/roc-perf-001/verified-soak/candidate-soak.log`. Basınç örnekleri `*-cpu-psi.log` ve `*-memory-psi.log`, termal maksimumlar `*-thermal.log` dosyalarında.
