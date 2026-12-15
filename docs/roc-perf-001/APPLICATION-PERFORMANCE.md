# Application Performance Report

## Karşılaştırma

Referans `4296b66f597bfb85de956c3875b9a12e3ba26d0b` ağacından `git archive` ile çıkarılıp ayrı dizinde derlendi. Bu commit R4 kaynak commit’i `345b880` ve ayrı görsel teslimi içerir. Rapor değişiklikleri ikilinin kaynak koduna girmez. Referans ile çalışma ağacı adayı aynı Fedora 45 AArch64, GCC, Qt 6.12.1, Release ve LTO yapılandırmasını kullanır. Son Release adayı SHA-256 `a5d6edfc912135857ff412d940a4a30c10d86ea01ac0007d8652cb65ab71f955`. Referans SHA-256 `121a8a28a5e21e8e3e2771ab505961d5c2a03ccb45176feb0a9aca1813a6c7ff`. Derleme ve koşu kayıtları `build/roc-perf-001/` altında.

Ölçüm 1280 × 800 rota penceresi, Qt ölçeği 1, Basic kontroller, offscreen yazılım çizimi, CPU 2–3 ve yalıtılmış XDG dizinleriyle yürütülür. Sistem ve oturum bus adresleri kasıtlı olarak erişilemez. Ana rota çiftleri dosya sayfa önbelleği ısındıktan sonra dönüşümlü çalıştırılır. Soğuk rota ilk Loader kullanımını, sıcak rota aynı süreçte ikinci ziyareti ifade eder. Kontrollü soğuk **dosya** önbelleği **NOT TESTED**. Bağlı ve gecikmeli D-Bus altında eşlenmiş GUI ölçümü **NOT TESTED**.

`qt-startup-hook-process` Python’daki monoton zaman ile Qt’nin uygulama başlangıç kancası arasındadır. Alt süreç ve `taskset` başlatma maliyetini içerir. İlk swap, görünür ve boyutlandırılmış sayfanın swap’ı ve platform bilgisi ayrı olaylardır. İlk kullanılabilir kare ölçütü mevcut görünür kök sayfasına dayanır. Adayda platform hazır sinyali `hardwareReady` ile, referansta başlangıç tamamlandığında hazır olan platform özelliği ile ayrıca izlenir ve erken kabuk görünümünden tam sağlayıcı hazırlığı sonucu çıkarılmaz. Rota hazır ölçüsü aktif sayfa ve yerleşimdir. Ağır sürücü envanteri hazır olma koşulu ayrıca ölçülmedi. `arrival-complete` ilk tam opaklık swap’ıdır ve sayfa geliş animasyonunu izler. Sistem raporu için komut, sonraki swap ve çıktı metninin hazır olması ayrı kaydedilir. Önceki ilk swap ve rapor sonucu görülmeden format popup açılmaz.

ELF üzerindeki Qt giriş noktaları ayrı bir başlangıç aracıyla ölçülür. QApplication kuruluşu, backend hazırlık aralığı, QML engine kuruluşu, bağlam hazırlığı ve QML modül yüklemesi ayrı sürelerdir. Backend aralığı başlatılan işçilerin sonlanmasını kapsamaz. QML Profiler ilk aday ve referans için loopback üzerinden ayrıca iz aldı. İzler iç içe olaylar içerir ve bağımsız süreler gibi toplanmadı. Soğuk disk maliyeti, gerçek input-to-present ve fiziksel GPU süresi **NOT TESTED**. Swap aralıkları GPU çizim süresi veya oyun FPS ölçütü olarak kullanılmaz. Geçmiş R3/R4 sayıları yeni kabul hesabına girmez. [R4 performans devri](../ROC-UI-006-R4-RESULTS.md#11-roc-perf-001-performans-devri) · [Qt QML Profiler](https://doc.qt.io/qt-6/qtquick-profiling.html) · [QQuickWindow frameSwapped](https://doc.qt.io/qt-6/qquickwindow.html#frameSwapped)

## Tekrar çalıştırma

```bash
mkdir -p build/roc-perf-001
g++ -shared -fPIC -O2 tools/roc-perf/probe.cpp tools/roc-perf/qt-phases.cpp $(pkg-config --cflags --libs Qt6Quick Qt6Qml Qt6Gui Qt6Core) -ldl -o build/roc-perf-001/probe.so
python3 tools/roc-perf/run.py /path/to/reference build/ro-control build/roc-perf-001/probe.so build/roc-perf-001/paired-final
python3 tools/roc-perf/summarize.py build/roc-perf-001/paired-final
```

Her uygulama örneği yerel tek örnek soketi açabildiği bir ortamda çalıştırılmalıdır. Fiziksel D-Bus ve sağlayıcı etkileşimi bu ölçümde devre dışıdır. Dağılım özetinde örnek sayısı, aritmetik ortalama, medyan, en yakın sıra p95/p99, maksimum ve sıralı örnekler bulunur. Küçük örneklemde p95/p99 çoğu zaman maksimuma denk gelir.

## Yeni eşlenmiş ölçüm

Süreler ms cinsindendir. Hücre sırası medyan / ortalama / p95 / p99 / maksimum (n).

| Aşama | R4 referans | Aday |
| --- | ---: | ---: |
| Python alt süreç işaretinden QApplication çağrısına | 32,21 / 33,54 / 44,53 / 44,53 / 44,53 (10) | 32,57 / 33,08 / 35,43 / 35,43 / 35,43 (10) |
| QApplication kurulumu | 0,96 / 1,01 / 1,40 / 1,40 / 1,40 (10) | 0,95 / 1,01 / 1,27 / 1,27 / 1,27 (10) |
| Qt sonrası backend hazırlığı | 215,74 / 226,24 / 336,35 / 336,35 / 336,35 (10) | 3,26 / 3,32 / 4,07 / 4,07 / 4,07 (10) |
| QML engine kuruluşu | 1,26 / 1,26 / 1,40 / 1,40 / 1,40 (10) | 1,34 / 1,40 / 1,87 / 1,87 / 1,87 (10) |
| QML bağlam hazırlığı | 0,36 / 0,69 / 1,77 / 1,77 / 1,77 (10) | 0,30 / 0,30 / 0,39 / 0,39 / 0,39 (10) |
| QML modül yükleme | 153,35 / 161,99 / 237,98 / 237,98 / 237,98 (10) | 117,41 / 132,15 / 200,52 / 200,52 / 200,52 (10) |
| İlk swap | 414,26 / 432,29 / 542,38 / 542,38 / 542,38 (10) | 161,52 / 177,06 / 247,39 / 247,39 / 247,39 (10) |
| İlk kullanılabilir kabuk | 414,29 / 432,31 / 542,40 / 542,40 / 542,40 (10) | 161,53 / 177,07 / 247,41 / 247,41 / 247,41 (10) |
| İlk Overview kimliği ve temel CPU/RAM sağlayıcıları | 414,31 / 432,34 / 542,43 / 542,43 / 542,43 (10) | 161,56 / 177,10 / 247,43 / 247,43 / 247,43 (10) |
| İlk CPU kullanım verisini izleyen swap | 2028,01 / 1969,39 / 2258,95 / 2258,95 / 2258,95 (10) | 1405,91 / 1431,92 / 1691,96 / 1691,96 / 1691,96 (10) |
| Tam platform envanteri | 414,79 / 432,80 / 542,91 / 542,91 / 542,91 (10) | 627,18 / 630,09 / 694,92 / 694,92 / 694,92 (10) |
| Drivers soğuk komut | 258,87 / 258,57 / 267,88 / 267,88 / 267,88 (10) | 45,32 / 42,18 / 53,81 / 53,81 / 53,81 (10) |
| Drivers soğuk ilk swap | 263,72 / 263,35 / 272,51 / 272,51 / 272,51 (10) | 50,77 / 47,92 / 59,44 / 59,44 / 59,44 (10) |
| Drivers sıcak ilk swap | 11,72 / 11,55 / 14,47 / 14,47 / 14,47 (10) | 10,77 / 11,86 / 19,59 / 19,59 / 19,59 (10) |
| Hardware soğuk ilk swap | 158,92 / 154,76 / 170,81 / 170,81 / 170,81 (10) | 74,53 / 74,98 / 88,88 / 88,88 / 88,88 (10) |
| Live Telemetry sıcak ilk swap | 15,23 / 16,74 / 24,78 / 24,78 / 24,78 (10) | 18,37 / 18,94 / 28,57 / 28,57 / 28,57 (10) |
| Rapor açma komutu | 488,12 / 488,41 / 517,37 / 517,37 / 517,37 (10) | 2,77 / 3,92 / 8,03 / 8,03 / 8,03 (10) |
| Rapor ilk görünür swap | 500,35 / 501,08 / 537,59 / 537,59 / 537,59 (10) | 15,30 / 15,52 / 20,48 / 20,48 / 20,48 (10) |
| Rapor verisi hazır | 488,46 / 488,75 / 517,82 / 517,82 / 517,82 (10) | 432,75 / 433,81 / 447,56 / 447,56 / 447,56 (10) |
| Biçim popup ilk swap | 10,52 / 9,60 / 12,25 / 12,25 / 12,25 (10) | 7,20 / 7,22 / 7,51 / 7,51 / 7,51 (10) |

### Rota ve animasyon

Hücreler referans → aday medyanı ve ms cinsinden. Soğuk durum ilk rota ziyareti. Ecosystem, Hardware ile ortak Loader kullanır.

| Rota | Soğuk ilk swap | Sıcak ilk swap | Soğuk geliş animasyonu |
| --- | ---: | ---: | ---: |
| hardware | 158,92 → 74,53 | 14,79 → 36,21 | 354,68 → 270,08 |
| drivers | 263,72 → 50,77 | 11,72 → 10,77 | 463,41 → 251,35 |
| telemetry | 40,58 → 27,50 | 15,23 → 18,37 | 241,14 → 192,68 |
| cooling | 51,60 → 52,82 | 9,70 → 10,87 | 51,60 → 52,82 |
| monitor | 31,03 → 35,93 | 16,51 → 16,73 | 225,45 → 232,81 |
| diagnostics | 33,20 → 23,50 | 19,26 → 18,87 | 33,20 → 23,50 |
| local-ai | 27,45 → 23,15 | 15,69 → 12,81 | 192,73 → 192,84 |
| ecosystem | 25,37 → 33,56 | 31,48 → 28,16 | 192,36 → 198,51 |

| Toplu swap serisi | R4 referans | Aday |
| --- | ---: | ---: |
| Sıcak ilk swap | 14,60 / 17,50 / 34,60 / 38,78 / 38,78 (90) | 19,00 / 22,15 / 53,30 / 62,97 / 62,97 (90) |
| Reduced Motion sıcak ilk swap | 11,29 / 12,51 / 22,84 / 22,84 / 22,84 (18) | 13,30 / 15,75 / 33,79 / 33,79 / 33,79 (18) |
| Rota swap aralıkları | 15,86 / 14,56 / 19,54 / 24,95 / 193,88 (1974) | 15,79 / 14,68 / 19,46 / 36,47 / 161,17 (2238) |

Swap aralıkları birden çok rotanın birleştirilmiş gözlemleridir. Aynı süreçten gelen kareler bağımsız gözlem kabul edilmez. Reduced Motion iki süreç çiftiyle ölçüldü.

### Süreç CPU ve RSS

| Ölçü | R4 referans | Aday |
| --- | ---: | ---: |
| Boşta CPU, % | 0,43 / 0,48 / 0,57 / 0,57 / 0,57 (3) | 0,57 / 0,57 / 0,57 / 0,57 / 0,57 (3) |
| Boşta RSS, MiB | 119,86 / 119,89 / 120,03 / 120,03 / 120,03 (3) | 120,71 / 120,50 / 120,81 / 120,81 / 120,81 (3) |

Canlı CPU telemetrisi tek eşlenmiş koşu. Referans 29,60 s, %0,78 CPU, 127,45 MiB RSS ve son 30 saniyede 28 geçerli örnek. Aday 29,80 s, %0,74 CPU, 127,53 MiB RSS ve son 30 saniyede 28 geçerli örnek.

Ham loglar, ikili SHA-256’ları ve sıralı dağılımlar `build/roc-perf-001/resume-pairs/` altında.
