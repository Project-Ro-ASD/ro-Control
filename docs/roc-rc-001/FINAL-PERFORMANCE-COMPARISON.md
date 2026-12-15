# Final Performance Comparison

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Aday `d0ebf74` ve R3 `d26e575`. Fedora 45 AArch64 QEMU, Qt 6.12.1, sıcak dosya önbelleği, 1×, offscreen ve yazılım çizimi. İlk kullanılabilir kare, ilk geçerli CPU örneğini taşıyan kare, envanter, rota ve rapor süreleri birbirinden ayrı. Fiziksel GPU ve soğuk dosya önbelleği **NOT TESTED**. [ROC-PERF-001-R3 teknik raporu](../ROC-PERF-001-R3-RESULTS.md)

| R3 referans medyanı | Ölçüm |
| --- | ---: |
| İlk kullanılabilir kare | 175,30 ms |
| İlk geçerli CPU örneğini içeren kare | 696,03 ms |
| Tam statik envanter | 192,78 ms |
| Hardware ilk ziyaret | 58,16 ms |
| Drivers ilk ziyaret | 38,98 ms |
| Rapor açma komutu | 1,39 ms |
| Rapor veri hazırlığı | 133,91 ms |
| GUI boşta RSS | 121,51 MiB |
| Daemon boşta RSS | 45,56 MiB |

Yerel eşlemenin günlükleri `build/roc-rc-001/closure/performance` altında saklanır. Daemon 30 dakika zaman çizelgesi [uzun koşu raporunda](LONG-RUNNING-STABILITY-REPORT.md). Sıcak rota koşusu gerçek sunum gecikmesi ve fiziksel enerji/kare hızı sonucundan ayrıdır.

## Aynı oturumda R3 ve aday

On sıcak dosya önbelleği eşleşmesi, CPU 2–3 ve aynı render probu. Boşta GUI RSS üç eşleşme. İlk eşleşmelerde görsel yakalama işlemi de konukta çalışıyordu. O koşunun dağılımı saklandı. Yeni medyanların tarihsel tabana doğrudan nedensellik atfetmesi sınırlı.

| Ölçüm | Yeniden ölçülen R3 | Aday |
| --- | ---: | ---: |
| İlk kullanılabilir kare | 190,34 ms | 184,81 ms |
| İlk CPU örnekli kare | 695,78 ms | 699,04 ms |
| Hardware ilk rota karesi | 76,50 ms | 75,83 ms |
| Drivers ilk rota karesi | 55,17 ms | 60,02 ms |
| Rapor açma komutu | 2,75 ms | 2,76 ms |
| Rapor hazır | 181,30 ms | 150,30 ms |
| Boşta GUI RSS | 121,16 MiB | 120,17 MiB |

Drivers ilk kare medyanı aynı oturumda 4,85 ms uzadı, ölçülen p95 88,94 → 64,91 ms. Kaydedilen dondurulmuş referansa göre her iki ikilinin başlangıç ve ilk rota dağılımları farklı. Eşlenmiş dağılımlar (`../../build/roc-rc-001/closure/performance/summary.json`)

Statik envanter ve boşta daemon ölçümü kendi ek koşusunda değerlendirildi. 30 dakika fixture RSS’si farklı yük koşuluna ait. Uygulama performansının genel kapısı uzun süre ve fiziksel sunum nedeniyle açık.

Ek faz ölçümünde CPU 0–1’e sabitlenen üç startup eşleşmesinin Qt process saatine göre statik envanter teslim medyanı **205 → 186 ms**. Faz kaydı ayrı koşu olarak saklandı. Ayrı boşta daemon örneklemesinde 20. saniye RSS değerleri **44,93 → 45,00 MiB** ve thread sayısı her iki ikilide 6. Ham kayıtlar `build/roc-rc-001/closure/performance-phases/` ve `daemon-idle/` altında. Bu ek ölçümler Fedora 44 paket çözümleyicisi diğer CPU çifti üzerinde çalışırken alındı.
