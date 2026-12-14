# ROC-PERF-001-R3 teknik sonuç raporu

## Kaynak ve kapsam

Başlangıçta dal ucu `7d936eb` ve indeks boştu. Çalışma ağacında 10 izlenen R3 pilot değişikliği vardı. Bu değişiklikler adayın başlangıç noktası olarak korundu. R2 Release ve sızıntı denetimli ASan/UBSan CTest günlükleri 32/32 sonucu gösteriyor. R2 ve PERF-001 ikilileri kaydedilmiş SHA-256 değerleriyle eşleşti. R4’ün önceki geçici ikilisi mevcut olmadığından `4296b66` kaynak arşivi Qt 6.12.1, Release/LTO ile yeniden derlendi. [R2 teknik raporu](ROC-PERF-001-R2-RESULTS.md)

## Hedefli değişiklikler

- Platform ve grafik dalları iki ayrı işçi olarak birlikte başlıyor. Linux’ta bu envanter havuzunun işçileri ve başlattıkları alt süreçler daha düşük zamanlayıcı ağırlığı alıyor. OEM, ekosistem ve NVIDIA sürücü keşfi ilk kareden sonra, pencere kare üretmezse 250 ms’lik yedek zamanlayıcıyla başlıyor. Statik platform hazırlığı yine her iki tamamlanmış sonucu bekliyor.
- R2 açılışında ilk CPU sayaç çifti, monitör durdurulduktan sonra 333 ms’lik yeniden başlatma gecikmesi ve periyodik zamanlayıcının ilk çalışmasını bekliyordu. Qt’nin çok kaba zamanlayıcısında ilk uyanışın zamanı yüzlerce milisaniye değişebiliyor. Aday başlangıç sayaçlarıyla ilk yenilemeyi en az 650 ms aralık sağlayacak şekilde planlıyor. CPU sıcaklığı ve ayrıntılı donanım için yardımcı alt süreçler ilk yenilemeye erteleniyor. Eksik, sıfırlanan veya ilerlemeyen sayaçlardan geçerli kullanım üretilmiyor. [Qt zamanlayıcı hassasiyeti](https://doc.qt.io/qt-6/qtimer.html#accuracy-and-timer-resolution)
- QML zaman serisi güncellemesinde aynı tick’teki ikinci bağlayıcı yenilemesi azaltıldı. İşaretçi ve klavye ile inceleme zamanları etkileşim sırasında sıralanıyor. Rapor görünümü, verinin hazırlanması bitince kartları oluşturuyor ve iki kart modeli sorgusunu paylaşıyor.

## Eşlenmiş yerel performans

Dört Release ikilisi Fedora 45 AArch64, Qt 6.12.1, 1280 × 800 offscreen yazılım çizimi ve CPU 2–3 üzerinde, sıcak dosya önbelleğinde sınandı. On turda sıra döndürüldü. Her GUI çalıştırması ayrı XDG dizinleriyle ve masaüstü servisleri olmadan başladı. Kararlılık fixture’ları aynı anda CPU 0–1’de çalıştı. Hücreler medyan / maksimum (n) ve aksi belirtilmedikçe ms. On örnekte en yakın sıra yöntemiyle p95 maksimuma eşit. Soğuk rota, süreçteki ilk ziyaret anlamında. Fiziksel GPU sunumu ve soğuk dosya önbelleği ölçülmedi.

| Ölçüm | R4 | PERF-001 | R2 | R3 |
| --- | ---: | ---: | ---: | ---: |
| İlk kullanılabilir kare | 416,71 / 496,34 (10) | 165,67 / 174,34 (10) | 255,82 / 312,13 (10) | 175,30 / 189,85 (10) |
| İlk Overview veri karesi | 416,73 / 496,37 (10) | 165,69 / 174,40 (10) | 255,84 / 312,15 (10) | 175,32 / 189,87 (10) |
| İlk geçerli CPU örneğini içeren kare | 2028,21 / 2163,47 (10) | 1512,72 / 1800,06 (10) | 1446,51 / 1858,36 (10) | 696,03 / 702,28 (10) |
| Tam statik envanter | 418,08 / 496,99 (10) | 422,42 / 457,79 (10) | 256,11 / 315,94 (10) | 192,78 / 286,87 (10) |
| QML ana modül yükleme | 163,33 / 203,35 (10) | 119,06 / 128,20 (10) | 209,87 / 264,34 (10) | 127,37 / 142,31 (10) |
| Hardware soğuk ilk kare | 101,56 / 129,53 (10) | 73,67 / 103,50 (10) | 63,08 / 89,85 (10) | 58,16 / 87,23 (10) |
| Drivers soğuk ilk kare | 169,57 / 199,20 (10) | 39,87 / 74,42 (10) | 40,05 / 70,64 (10) | 38,98 / 73,23 (10) |
| Drivers sıcak ilk kare | 10,57 / 25,27 (10) | 12,69 / 17,77 (10) | 9,04 / 46,68 (10) | 12,65 / 20,31 (10) |
| Telemetry soğuk ilk kare | 28,29 / 64,28 (10) | 24,71 / 40,05 (10) | 24,94 / 41,51 (10) | 26,07 / 40,65 (10) |
| Monitor soğuk ilk kare | 24,75 / 50,93 (10) | 26,90 / 49,06 (10) | 31,47 / 52,03 (10) | 25,44 / 50,12 (10) |
| Rapor açma komutu | 288,02 / 316,39 (10) | 1,45 / 7,96 (10) | 1,53 / 5,46 (10) | 1,39 / 5,20 (10) |
| Rapor ilk karesi | 298,16 / 326,66 (10) | 12,09 / 23,38 (10) | 15,60 / 22,32 (10) | 16,53 / 24,95 (10) |
| Rapor veri hazırlığı | 288,46 / 316,72 (10) | 296,60 / 314,19 (10) | 151,46 / 172,94 (10) | 133,91 / 182,79 (10) |
| Format menüsü ilk karesi | 8,04 / 11,67 (10) | 6,70 / 7,38 (10) | 6,53 / 7,63 (10) | 6,67 / 12,06 (10) |
| Reduced Motion Drivers soğuk ilk kare | 185,94 / 195,14 (2) | 70,15 / 71,56 (2) | 66,97 / 68,45 (2) | 69,26 / 72,49 (2) |
| GUI boşta CPU, % | 1,71 / 1,86 (3) | 1,57 / 1,57 (3) | 1,71 / 2,00 (3) | 1,43 / 1,57 (3) |
| GUI boşta RSS, MiB | 120,06 / 120,19 (3) | 120,60 / 121,54 (3) | 120,67 / 121,70 (3) | 121,51 / 122,06 (3) |

R2’ye göre ilk kullanılabilir kare %31,5, ilk geçerli CPU karesi %51,9, tam envanter %24,7 ve rapor veri hazırlığı %11,6 iyileşti. R3 ilk kare medyanı PERF-001’den 9,63 ms, en kötü örneği 15,51 ms daha yavaş. R2’ye göre sıcak Drivers medyanı 3,61 ms, rapor ilk karesi 0,93 ms ve boşta GUI RSS 0,84 MiB arttı. Sıcak Drivers maksimumu 46,68 → 20,31 ms düşerken soğuk Drivers maksimumu 70,64 → 73,23 ms ve rapor hazırlığı maksimumu 172,94 → 182,79 ms yükseldi. Bu ödünleşimler yerel kabul kararına açık olarak sunuluyor.

Üç ek başlangıç izinde R2 → R3 platform işçisi kuyruk medyanı 0,095 → 0,358 ms, grafik kuyruğu 0,230 → 0,124 ms. Grafik API sorgusu 134,47 → 117,47 ms ve envanter teslimi 45,28 → 0,02 ms. R3 teslim maksimumu 19,40 ms. İki dal ilk kare öncesinde çalışmayı sürdürürken ana QML modül yükleme medyanı 209,87 → 127,37 ms düştü. Bu iz, öncelik ve diğer başlangıç işlerinin ertelenmesini birlikte ölçüyor. Her değişikliğin tek başına katkısı ölçülmedi.

Boşta daemon, mutasyon yeteneği kapalı özel oturum D-Bus’ında her sürüm için bir 20 s pencere ve 10 kümülatif gözlemle ölçüldü. R4 / PERF-001 / R2 / R3 medyan CPU değerleri %0,24 / %0,25 / %0,25 / %0,68, RSS değerleri 44,87 / 44,93 / 44,93 / 45,56 MiB. R3’teki +0,43 yüzde puanı ve +0,63 MiB yerel kabul ödünleşimi. Tek pencere, CPU monitörünün yeni periyodik zamanlayıcı türünün katkısını ayrı ölçmüyor.

## 653,72 ms GUI aralığı

R2 izinde en uzun aralık, bir rapor hazır olduktan sonra ve 281,575 s civarındaki Control1 yeniden bağlantısı kaydından hemen önce görüldü. Aynı aralığa ait senkron D-Bus çağrısı kaydedilmedi. Bu sıra, yeniden bağlantının gecikmeye neden olduğunu kanıtlamıyor. R2 izinde olay bazlı GUI süresi, QML bağlayıcı süresi ve o ana ait kaynak baskısı kaydı yok. Tarihsel aralığın nedeni **AÇIK**.

R3 probu 20 ms GUI zamanlayıcısının uzun aralıklarını ana iş parçacığı CPU süresi ve süreç sayfa hatalarıyla kaydeder. Uzun Qt olay teslimlerinde alıcı sınıfı ve olay türü izlenir. Bu veriler bloklayan olayın kapsamını gösterir ve iç içe QML, model veya çizim maliyetlerini kendi başına ayrıştırmaz. Envanter sorgusu, kuyruk ve GUI’ye teslim ayrı işaretlenir. Özel Control1 fixture’ında 900 ms gecikmeli okumalar ile kopuş ve yeniden bağlanma denenir. Senkron IPC probu kapsadığı Qt D-Bus girişlerini ölçer. Sistem CPU, bellek ve I/O baskısı bir saniye çözünürlükle kayıt altına alınır.

| Yol | Ölçülen kanıt |
| --- | --- |
| GUI event loop | En büyük 2.918,07 ms GUI aralığında ana iş parçacığı 3,11 ms CPU kullandı. Aralıkta ölçülen `QTimer` olayı 2.918,00 ms duvar ve 2,80 ms CPU sürdü. 889,29 ms’lik ikinci aralıkta GUI CPU süresi 0,33 ms idi. Ayrı 157,21 ms aralıkta ise 124,60 ms GUI CPU ve 147,97 ms süren bir `Main` timer olayı vardı. |
| QML oluşturma | Aynı rota dizisinde birer profiler izinde oluşturma olaylarının en büyüğü R2’de 100,00 ms, R3’te 31,10 ms. İç içe geçen olaylar ve profiler maliyeti nedeniyle bu gözlem uçtan uca kare ölçümünün yerine geçmez. |
| Bağlayıcı ve model | QML profili rota seçimi ve sayfa yükleyici bağlayıcılarında R3’te 63,26 ms’ye, Hardware uyumluluk satırlarını besleyen bağlayıcıda 12,55 ms’ye kadar olaylar gösterdi. Tarihsel 653,72 ms aralığına aynı olayları atamak için iz yok. |
| İşçi teslimi | Başlangıç envanter tesliminin R3 maksimumu 19,40 ms. Uzun koşuda bir `QFutureWatcherBase` teslimi 25,16 ms duvar ve 5,80 ms GUI CPU süresi aldı. Teslim 889,29 ms aralığına denk gelmedi. |
| Sistem baskısı | En büyük aralıkta sistem baskısı gözlemcisinin bir saniyelik periyodu 2,93 s’ye çıktı. Konuk CPU, bellek ve I/O `some avg10` değerleri sonrasında %16,38 / %4,34 / %4,34 oldu. GUI’de majör sayfa hatası yoktu. 889,29 ms aralığında CPU PSI %0,09–0,11, bellek PSI %0,00 idi. Ayrı 202,62 ms aralıkta çalıştırılabilir kuyruk beklemesi 112,51 ms ölçüldü. Bu izler konuk veya ana makine düzeyinde tek bir kök neden belirlemiyor. |
| IPC | Uzun koşunun Control1 okumaları ve sahip kopuşları sırasında probun izlediği senkron Qt D-Bus çağrısı kaydedilmedi. Kararlılık aralığında daemon istemcisinin bir okuması `NoReply` verdi. GUI IPC’sinin gecikmelere neden olduğuna dair kanıt bulunmadı. |

## Otomatik doğrulama

| Doğrulama | Son kaynak |
| --- | --- |
| Release CTest | **PASS**, 32/32, 75,34 s. |
| Debug ASan/UBSan CTest | **PASS**, 32/32, 88,81 s. `detect_leaks=1:abort_on_error=1` ve `halt_on_error=1` etkin. |
| QML ve DriverPage | **PASS**, her iki derlemede 1×, 1,25×, 1,5× ve 2× için sırasıyla 59/59 ve 10/10. |
| CoolingDialogs | **PASS**, her iki derlemede 7/7. |
| Python paketleme | **PASS**, 16/16. |
| EN / TR / DE / ES | **PASS**, her katalogda 1.739 etkin QML anahtarının tamamı çevrili. |

İlk sandbox denemesinde yerel soket oluşturma engellendi ve LeakSanitizer süreç incelemesi başarısız oldu. Tablodaki sonuçlar özel D-Bus ile sandbox dışında tamamlanan doğrulamaya ait. Makbuzlar `build/roc-perf-001-r3/final/` altında. Release adayının SHA-256 değeri `cd943cff4369c2d8f2cfc81534f0936f15afe1ade11d628bb8ea6c238d16b29a`.

### Termal yük matrisi

Her hücre, bir koşunun boşta başlangıç, gecikmeli yetkilendirme, gecikmeli envanter ve 900 ms gecikmeli güç profili senaryolarındaki en büyük GPU örnek yayın aralıklarını sırasıyla ms cinsinden gösterir.

| Yük | Release | Debug ASan/UBSan |
| --- | ---: | ---: |
| Ek yük yok | 258 / 261 / 255 / 249 | 256 / 266 / 255 / 252 |
| İki CPU’da meşgul döngüler | 262 / 262 / 267 / 250 | 253 / 278 / 253 / 251 |
| 384 MiB resident bellek | 256 / 260 / 255 / 258 | 254 / 260 / 266 / 268 |
| CPU ve resident bellek | 274 / 262 / 264 / 253 | 252 / 267 / 260 / 249 |
| Aynı CPU’larda GUI telemetrisi | 259 / 257 / 256 / 252 | 260 / 269 / 261 / 266 |
| Sınırlı kullanıcı cgroup’unda CPU ve resident bellek | 262 / 262 / 252 / 253 | 252 / 263 / 262 / 254 |

12/12 koşu geçti. En büyük aralık 278 ms, sahte eşik enjeksiyonundan fixture PWM geri okumasına kadar geçen süre 252–258 ms. Sınırlı cgroup’da `MemoryHigh=450M`, `MemoryMax=800M`, `MemorySwapMax=512M` ile 156 high olayı ve sıfır OOM kaydedildi.

### 30 dakikalık kararlılık

- **GUI, 1.800,1 s.** Tamamlanabilen 59/59 Drivers geçişi ve rapor hazırlığı başarılı. 25 servis kopuşu, ilk bağlantı dahil 26 bağlı durum. 40 ms üzerindeki 90 aralıkta medyan / p95 / maksimum 49,18 / 219,57 / 2.918,07 ms. Son 30 / 60 / 300 s pencerelerinde 25 / 50 / 248 geçerli CPU kaydı görüldü. İlk iki dakikadan sonra RSS 151,03–153,57 MiB. Son toplam GUI CPU ortalaması %3,63. Süreç tamamlandı ve uzun gecikme kabulü **AÇIK**.
- **Daemon, 1.800,06 s.** Özel veri yolu, yalnız okuma Polkit fixture’ı ve sahte 54 °C sensör. 7.186 neslin 7.183’ü okundu. Okunan her nesilde son geçerli örnek işareti vardı. Üç nesil gözlenemedi, bir `NoReply` ve dört bayat örnek sayıldı. Sağlayıcı hatası, ertelenen tick ve atılan sonuç sayaçları sıfır. Örnek aralığı medyan / p95 / maksimum 250 / 257 / 2.919 ms. 375 ms sınırını aşan aralıklar 601, 918 ve 2.919 ms. Süreklilik kabulü **FAIL**.
- **Yakın zamanlı duraklamalar.** Yaklaşık 1.732,6 s’deki 2.919 ms daemon aralığında timer gecikmesi 2.671 ms, donanım fixture sorgusu 9 ms idi. GUI’de 2.918,07 ms ve baskı örnekleyicisinde 2,93 s aynı pencereye denk geldi. Diğer iki daemon taşmasında timer gecikmesi 352 ve 662 ms, sorgu 2 ve 7 ms idi. İzler, en uzun duraklamada ortak sistem zamanlaması veya kaynak baskısı etkisini destekliyor. R2’deki 653,72 ms aralığının ve bu koşudaki taşmaların kesin nedeni açık.

Yaklaşık 330 s süren ek GUI koşusunda iki ikili ayrı CPU’lara sabitlendi. Ayrıntılı olay probu ve Control1 sağlayıcısı kapalıydı. Aynı rota ve 300 s grafik penceresinde R2 / R3 toplam CPU ortalaması %1,29 / %1,23, RSS 154,38 / 151,93 MiB ve geçerli CPU kaydı 248 / 248. Ayrı koşu, R3’ün 30 dakikalık izindeki %3,63 CPU ortalamasını tekrar üretmedi. Olay probu, sağlayıcı ve yük farklarının ayrı katkıları ölçülmedi.

Çok saatli soak bu teslimde çalıştırılmadı. Yerel süreklilik koşusu için `soak-gui.log`, `soak-daemon.log`, `soak-provider.log` ve `soak-pressure.log` saklandı.

## RC değerlendirmesi

| Kapsam | Karar |
| --- | --- |
| Yerel yazılım performansı | **KABUL BEKLİYOR.** Açılış, ilk CPU örneği ve statik envanter kazanımları ölçüldü. Rota, daemon boşta kullanımı ve uzun koşu ödünleşimleri açık. 250 ms daemon hedefi ve 375 ms fixture sınırı geçerli. Yük matrisi geçti, 30 dakikalık süreklilik kabulü başarısız. |
| Fiziksel güvenlik | **P0 / BLOCKED.** Daemon stall/kill altında bağımsız koruma ve otomatik moda fiziksel dönüş kanıtı eksik. Manuel fan/PWM ve riskli donanım mutasyonlarını içeren üretim yayını kapalı. |
| Ekosistem entegrasyonu | **BLOCKED.** Canlı GameMode/PPD, Sentinel eklentisi, gerçek GPU/OEM, üretim yetkilendirme ve Plasma Wayland kabulü açık. |
| Genel RC ve yayın | **BLOCKED.** Tam sürüm fiziksel kabul ve uzun koşu kapanışını bekliyor. Salt okunur önizleme D-Bus/legacy, CLI, yardımcı program ve politika geri yükleme dahil mutasyon yolları paket düzeyinde kapatılıp doğrulandığında değerlendirilebilir. |

ROC-RC-001’e fiziksel kabul, salt okunur paket geçişi ve uzun koşu sapmaları devredildi. Kaynak değişiklikleri yerel çalışma ağacında. Push, merge, tag ve yayın yapılmadı. [RC Handoff Checklist](roc-perf-001/RC-HANDOFF-CHECKLIST.md)
