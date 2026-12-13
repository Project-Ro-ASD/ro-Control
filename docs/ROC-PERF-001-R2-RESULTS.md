# ROC-PERF-001-R2 teknik sonuç raporu

## 1. Git başlangıcı ve kaynak bütünlüğü

`feat/roc-perf-001-performance-gaming` başlangıçta `4296b66` ucundaydı. İndeks boştu. Çalışma ağacında PERF-001 kapsamına giren 30 izlenen değişiklik ve 19 yeni dosya vardı. Yerel `main` ve `origin/main` aynı `f17bc6c` ucunu gösteriyordu. Önceki kaynak, fixture, çeviri, ölçüm araçları ve teslim dosyaları `28e5e88` ara commit’inde kaydedildi. Bu commit, önceki genel kabul kararını değiştirmiyor. R2 kaynak ve raporu aynı dala ayrı bir yerel commit ile teslim edildi. Yerel `main` ve `origin/main` başlangıçtaki `f17bc6c` ucunda. Push, merge, force push, tag veya release yapılmadı.

## 2. Tam platform envanteri gerilemesi

- **R4, `4296b66`**. `SystemInfoProvider` kurucusu envanteri senkron dolduruyordu. Ölçüm probu ilk QML gözleminde `osName` doluysa hazırlığı işaretliyordu. Kurucu dönüşü o alandan sonra CPU, DMI, CUDA, Vulkan, sanallaştırma, kasa, PCI görüntü bağdaştırıcıları ve entegre GPU belleği sorgularının tamamlanmasını zaten garanti ediyordu.
- **PERF-001, `28e5e88`**. Overview kimlik alanları erken sağlanıyor. Prob `hardwareReady` bekliyor. Paket ve kernel uyumluluk önbelleklerinin önceden doldurulması da işçi sonucu ile GUI yayımı arasındaki hazır olma koşuluna girdi. R4’ün başlangıç koşulu bu ön ısıtmayı içermiyordu. PERF-001 CUDA/Vulkan ve platform/uyumluluk sorgularını aynı işçide ardışık yaptı. Genel Qt iş havuzuyla yarış ve GUI teslimi ölçümde ayrıca izlendi.
- **R2**. `hardwareReady` R4’teki statik alan setinin tamamlanmasını bekliyor. CUDA/Vulkan dalı platform dalıyla en fazla iki işçisi olan ayrı havuzda eşzamanlı çalışıyor. İki sonuç tek seferde, geçerli revizyonla GUI’ye veriliyor. Sürücü ve donanım uyumluluğu kendi sağlayıcılarında tam toplanıyor ve kendi sonuçları tamamlandığında gösteriliyor. Rapor için istenen rescan önce önbellekleri geçersizleştiriyor. Başlangıç tamamlanması, devam eden bir rescan isteğinin tamamlanmış sayılmasına yol açmıyor.
- `queryDmiInfo` ve `queryPlatformInfo` tekrarları ortak önbelleğe gider. Vulkan özeti aynı CUDA sonucunu kullanır. `queryKernelInfo` kendi `queryKernelCompatibilityProbe` çağrısını zaten yapar. R2, SystemInfoProvider alanlarını beslemeyen çekirdek/paket ve üretici ön ısıtmasını statik envanterden çıkarır. Hardware/Monitor ve Drivers halen uyumluluk, DMI üretici kimliği, çekirdek paketleri ve modül kanıtlarını toplar. Her alan kendi sağlayıcısının tamamlanmış sonucundan gösterilir. GPU telemetrisinin ilk geçerli örneği de bağımsızdır.

İlk R2 denemesi grafik sorgularını paralelleştirdi ve açılışı korudu, ancak ortak havuz ve uyumluluk ön ısıtması nedeniyle envanter medyanı 669,44 ms oldu. Eşlenmiş PERF-001 kontrolü 643,19 ms idi. Üç işlem izinde PERF-001 ve ilk aday, platform hazır işaretinden önce süreç başına 10 RPM bekleme parçası gözlemledi. Bunların tamamı işçi tarafındaydı. Komut başına birden çok bekleme parçası oluşabilir. Bunların bir bölümü Sürücüler ve ekosistem başlangıç işlerine ait. İlk R2 örneğinde Vulkan’ın yaklaşık 74 ms süren komut beklemesi süreç başladıktan yaklaşık 551 ms sonra başladı. Nihai düzeltme hem kuyruk paylaşımını hem de statik envanterin gereksiz uyumluluk beklemesini ele aldı.

Nihai üç başlangıç izinde platform ve grafik dalı kuyruk medyanı sırasıyla 0,54 ve 0,59 ms, maksimumları 2,60 ve 2,78 ms. Tüm alanlar tamamlandıktan sonra worker sonucunun GUI’ye teslimi 3,12 ms medyan ve 39,03 ms maksimum. R4 ve PERF-001 ikililerinde süreç bekleme parçaları aynı probla ölçüldü. R2’deki bölüm içi saat işaretleri eski ikililerde bulunmadığı için onların DMI alt kırılımları **NOT TESTED**.

| R2 statik sorgusu, n=3 | Çalışma medyanı / maksimumu, µs | Gönderimden başlangıca medyan / maksimum, ms |
| --- | ---: | ---: |
| OS ve platform/sanallaştırma | 79958 / 92076 | 0.6 / 2.7 |
| CPU modeli | 48952 / 51801 | 80.6 / 94.0 |
| DMI anakart | 0 / 1 | 129.6 / 145.8 |
| DMI BIOS | 3 / 4 | 129.6 / 145.8 |
| Kasa sınıfı | 0 / 0 | 129.6 / 145.8 |
| PCI görüntü bağdaştırıcıları | 73323 / 101833 | 129.2 / 145.9 |
| DRM bellek | 0 / 0 | 192.6 / 247.8 |
| CUDA keşfi | 38 / 58 | 0.6 / 2.7 |
| Grafik API/Vulkan | 194872 / 284704 | 0.0 / 2.1 |

Gönderimden başlangıca süre dal kuyruğunu ve önceki bağımlı sorguları içeriyor, zaman çözünürlüğü yaklaşık 1 ms. Sorgu içindeki I/O ve kilit beklemeleri çalışma süresinde. Yerel NVIDIA aracı olmadığı için CUDA satırı araç araması ve mevcut yerel dosya fallback’ini ölçüyor. Grafik işinin en yavaş örneği 284,70 ms. Bu işin daha erken başlaması envanteri hızlandırdı ve ilk karenin hazırlandığı sırada aynı iki çekirdek üzerindeki rekabeti artırdı.

## 3. Uygulanan performans düzeltmeleri

- Donanım envanteri, diğer sağlayıcıların ortak Qt havuzundaki kuyruklardan etkilenmemesi için kendi iki işçili havuzuna dağıtıldı. Başlangıçta GUI’ye erken verilen kimlik alanları ve tek tam sonuç yayımı korundu. DiagnosticsCenter gecikmeli platform sonucunu alıyor.
- Hardware ve GPU ayrıntıları ekranında önbellek yenilemesi, modül imza okuması, PCI/DRM ve oturum keşfi işçide yapılıyor. GUI yalnız eldeki sağlayıcı tanımlarını kopyalıyor. Tek uçuş, aygıt listesi, yenileme revizyonu ve iki donanım sürüm sayacı güncelliği denetliyor. CLI ve diğer senkron çağıranlar mevcut değerlendirmeyi kullanıyor.
- GUI Control1 başlangıcı senkron `NameHasOwner` ön kontrolünü atlıyor ve mevcut asenkron introspection yolunu kullanıyor. Eski istemci girişleri, mutasyon davranışı, sahip devri, zaman aşımı ve eski yanıt kuralları korunuyor.
- Raporun bekleyen durumu, GPU yenileme kuyruğu, tek görüntüden üretilen üç biçim ve kapatılmış/terk edilmiş dialog davranışı korundu. Rapor hazırlanırken geçerli olmayan alanlar hazır veri olarak sayılmıyor.

## 4. R4, PERF-001 ve R2 karşılaştırması

R4, `4296b66` arşivinden derlenmiş önceki Release ikilisi. PERF-001, `28e5e88` ara commit’inde kaydedilen kaynaklara karşılık gelen son yerel Release ikilisi. İlki `121a8a28…`, ikincisi `a5d6edfc…`. Yeni ikilinin SHA-256 değeri ve tam karşılaştırma kaydı `build/roc-perf-001-r2/final/comparison/binaries.sha256` ve `build/roc-perf-001-r2/final/comparison.json` içinde.

Aynı Fedora 45 AArch64 ortamı, Release/LTO, Qt 6.12.1, aynı iki CPU, 1280 × 800 ve offscreen yazılım çizimi kullanıldı. Üçlü sıra döndürüldü. Soğuk/sıcak rota aynı süreç içindeki ilk ve ikinci ziyaret. İşletim sistemi dosya önbelleği sıcak. Gerçek soğuk dosya önbelleği **NOT TESTED**. Fiziksel GPU ve compositor sunum kabulü **BLOCKED**.

Her hücre medyan / p95 / maksimum (örnek sayısı). Birim belirtilmediyse değerler ms. p95 en yakın sıra ile hesaplandı. On örnekte p95 ve maksimum aynı sıraya düşer.

| Ölçüm | R4 | PERF-001 | R2 |
| --- | ---: | ---: | ---: |
| İlk kullanılabilir kare | 414.01 / 530.53 / 530.53 (10) | 171.61 / 261.14 / 261.14 (10) | 233.47 / 294.58 / 294.58 (10) |
| İlk Overview veri karesi | 414.04 / 530.56 / 530.56 (10) | 171.63 / 261.21 / 261.21 (10) | 233.49 / 294.61 / 294.61 (10) |
| Tam platform envanteri | 414.48 / 531.04 / 531.04 (10) | 654.02 / 864.66 / 864.66 (10) | 239.35 / 294.91 / 294.91 (10) |
| İlk geçerli CPU kullanım karesi | 1859.12 / 2628.31 / 2628.31 (10) | 1339.70 / 2036.19 / 2036.19 (10) | 1509.61 / 1966.11 / 1966.11 (10) |
| Hardware soğuk ilk kare | 146.76 / 200.44 / 200.44 (10) | 67.40 / 81.34 / 81.34 (10) | 52.33 / 81.35 / 81.35 (10) |
| Drivers soğuk ilk kare | 264.35 / 668.94 / 668.94 (10) | 38.19 / 62.01 / 62.01 (10) | 35.70 / 71.42 / 71.42 (10) |
| Drivers sıcak ilk kare | 9.72 / 37.92 / 37.92 (10) | 9.60 / 18.78 / 18.78 (10) | 9.14 / 16.35 / 16.35 (10) |
| Rapor açma komutu | 484.29 / 747.55 / 747.55 (10) | 1.65 / 7.16 / 7.16 (10) | 1.69 / 6.29 / 6.29 (10) |
| Rapor ilk kare | 497.31 / 767.76 / 767.76 (10) | 12.33 / 54.67 / 54.67 (10) | 11.87 / 20.68 / 20.68 (10) |
| Rapor verisi | 484.66 / 753.47 / 753.47 (10) | 454.27 / 832.94 / 832.94 (10) | 147.22 / 180.86 / 180.86 (10) |
| Format popup ilk kare | 7.27 / 12.87 / 12.87 (10) | 7.55 / 13.57 / 13.57 (10) | 6.96 / 9.84 / 9.84 (10) |
| Reduced Motion Drivers ilk kare | 256.46 / 257.78 / 257.78 (2) | 41.55 / 46.31 / 46.31 (2) | 34.93 / 35.22 / 35.22 (2) |
| Reduced Motion Hardware sayfa opaklığı | 142.67 / 145.65 / 145.65 (2) | 72.92 / 78.82 / 78.82 (2) | 55.45 / 60.52 / 60.52 (2) |
| GUI boşta, CPU % | 0.57 / 0.57 / 0.57 (3) | 0.57 / 0.71 / 0.71 (3) | 0.57 / 0.71 / 0.71 (3) |
| GUI boşta, RSS MiB | 120.10 / 120.27 / 120.27 (3) | 120.44 / 121.42 / 121.42 (3) | 120.97 / 121.04 / 121.04 (3) |

Tam statik envanter medyanı PERF-001’e göre %63,4, R4’e göre %42,3 azaldı. İlk kullanılabilir kare R4’ten %43,6 hızlı kaldı ve PERF-001’den %36,0 yavaşladı. Geçerli ilk CPU karesinde de R4 kazanımının bir kısmı korundu. Rapor verisi 454,27 → 147,22 ms. Raporun ilk karesi, Drivers ve format popup medyanlarında PERF-001 kazanımı korundu. Soğuk Drivers p95’i 62,01 → 71,42 ms.

Telemetri probu her ikili için bir süreç çalıştırdı. Son 30 s penceresinde R4 ve PERF-001’de 28 geçerli CPU kaydı, R2’nin 20,5 s süren gözleminde 19 geçerli CPU kaydı vardı. Son ölçümde CPU ortalaması %0,88 / %0,94 / %1,03 ve RSS 126,08 / 127,34 / 126,38 MiB. Farklı bitiş örnekleri nedeniyle kare toplamlarından fiziksel sunum ya da FPS sonucu çıkarılmadı.

Boşta, özel oturum veri yolunda gerçek daemon süreci üç ikilide ayrı çalıştırıldı. Her birinde iki saniye arayla on gözlem. Donanım yazma yeteneği kapalıydı. Hücreler medyan / p95 / maksimum (n).

| Ölçüm | R4 | PERF-001 | R2 |
| --- | ---: | ---: | ---: |
| Daemon CPU % | 0,94 / 1,00 / 1,00 (10) | 0,90 / 1,00 / 1,00 (10) | 0,84 / 0,90 / 0,90 (10) |
| Daemon RSS MiB | 44,77 / 44,77 / 44,77 (10) | 44,92 / 44,93 / 44,93 (10) | 44,93 / 44,93 / 44,93 (10) |

## 5. GUI ve IPC denetimi

| Yol | İş parçacığı ve kalan çalışma |
| --- | --- |
| ControlClient | GUI başlangıcındaki kayıt sorgusu kaldırıldı. Salt okunur yetenek, fan, güç ve audit özeti asenkron. Senkron uyumluluk okumaları, fan/güç mutasyonları ve bloklayan çağrı öncesi/sonrası sahip sorguları hâlâ var. Eski oturum köprüsü ayrı süreçte çalışır. |
| SystemInfoProvider | Başlangıç envanteri ve QML’nin rapor/rescan girişi işçide. Anlık güç kaynağı ve SELinux sysfs okumaları GUI’de. Açık sistem ve firmware yeniden başlatma eylemlerinin ayrıcalıklı komut beklemesi mevcut. |
| DriverTransaction | Sürücü sayfasının kullandığı persisted-state uzlaştırması işçide. İşlem revizyonu, hedef ve beklenen durum yayımdan önce karşılaştırılır. |
| GameModeStatus | Benzersiz servise asenkron sorgu, 2 s zaman aşımı ve sahip nesli. Süreç bağlamında pidfd ve başlangıç zamanı kontrolü. |
| SystemdProvider | Liste, özellik ve iş sonuçları pending watcher ile alınır. Başlatma sırasında D-Bus bağlantı ve watcher kaydı ile GUI model güncellemeleri kalır. |
| Hardware / Monitor QML | Önceki adayın Hardware rotasına dönüş izinde en büyük GUI aralığı 494,62 ms. Çekirdek, paket ve modül doğrulamaları önbellek değeri dolduğunda getter’dan çağrılabiliyordu. R2 iki görünümün raporunu aynı işçiden alır. |
| Sentinel / Ecosystem | Sentinel soket oturumu kendi içinde senkron bekler. AI Runtime ve Ecosystem sayfa girişlerinde yapılan sorgular mevcut QtConcurrent işçilerini kullanır. GUI’ye anlık bağlı sağlayıcı verisi kopyalanır ve bitmiş sonuç uygulanır. |

Özel D-Bus koşusunda her sürüm ve sağlayıcı durumuna üç süreç. İlk kare gecikmesinde medyan / p95 / maksimum ms. Gecikmeli sağlayıcı fan ve güç okumalarını 900 ms bekletiyor.

| Sağlayıcı | R4 ilk kullanılabilir kare | PERF-001 ilk kullanılabilir kare | R2 ilk kullanılabilir kare | R2 20 ms GUI timer aralığı, maksimum |
| --- | ---: | ---: | ---: | ---: |
| Servis adı yok | 453,60 / 486,43 / 486,43 | 193,12 / 197,82 / 197,82 | 275,30 / 288,48 / 288,48 | 66,44 ms |
| Bağlı | 560,22 / 612,95 / 612,95 | 232,88 / 290,82 / 290,82 | 352,50 / 352,99 / 352,99 | 61,53 ms |
| Bağlı, 900 ms yanıt gecikmesi | 404,92 / 524,57 / 524,57 | 200,03 / 202,45 / 202,45 | 300,41 / 336,87 / 336,87 | 91,06 ms |

R4 ve PERF-001’de kısa senkron `NameHasOwner` görüldü. Medyanlar koşula göre 0,18–0,22 ms, en büyük 0,27 ms. R2’nin dokuz GUI sürecinde probun izlediği senkron D-Bus çağrısı görülmedi. İlk kare ile GUI timer ölçümü, Qt ve ana süreç zamanlamasını da içerir. Basit rota ve okuma fixture’ı, mutasyon eylemleri veya Qt’nin tüm iç bağlantı maliyetlerini kapsamaz.

Senkron `GetAuditLog` sahibi değişirken 11,41 ms, yeni sahipte 0,40 ms tuttu. Çevresindeki `GetNameOwner` çağrılarının en büyüğü 0,23 ms. Eski yanıt reddedildi. İlk ek prob denemesi headless test yardımcısına GUI başlangıç kodu çalıştırdı. Prob düzeltildikten sonra sahip devri ve ölçüm başarılı oldu. Son uygulama ikilisi iki denemede aynıydı. Üretim yetkilendirmeli fan/güç mutasyonlarının GUI bloklama süresi **NOT TESTED**. Canlı Sentinel, GameMode ve üretim servisleriyle uçtan uca IPC gecikmesi **BLOCKED**.

## 6. Termal çalışma hedefi ve güvenlik

250 ms daemon zamanlayıcı hedefidir. 375 ms fixture sınırı örnekler arasında gözlenen aralığa uygulanır. D-Bus gruplarında 60 s ve QML’de 30 s zaman aşımı korundu. Termal eşikler, bayat örnek sözleşmesi ve fan yazmaları değişmedi.

ROC-STAB-001 zaman çizelgesinde zamanlayıcı sapması `tick.value`, kuyruk `submit → worker_start`, sorgu `worker_start → worker_end` olarak ayrı okunur. `worker_end → publish` uygulama içi örnek yaşıdır. Tedarikçinin fiziksel sensörü daha önce örneklemiş olabileceği için bu ölçüm sensör donanımının yaşını kapsamaz. Fixture sıcaklık değişiminden PWM dosyasının doğrulanmasına kadar geçen süre ayrı ölçülür ve test döngüsünün gözlem maliyetini içerir.

Hücrelerde sırasıyla boşta başlangıç, 2,7 s yetkilendirme, 1 s envanter gecikmesi ve 900 ms güç profili gecikmesindeki en büyük GPU yayın aralığı, ms. Her hücre bir koşu. Bayat/kayıp sensör, başka aygıt seçimi, yanlış neslin ayıklanması ve geciken sorgunun telafisi her koşuya dahil.

| Yük | Release | Debug ASan/UBSan | <375 ms fixture |
| --- | ---: | ---: | --- |
| Ayrı yük eklenmedi | 256 / 265 / 275 / 252 | 257 / 279 / 266 / 257 | **PASS** |
| Aynı iki CPU’da iki meşgul döngü | 262 / 267 / 253 / 249 | 253 / 255 / 252 / 252 | **PASS** |
| 384 MiB resident bellek | 257 / 273 / 276 / 253 | 254 / 265 / 265 / 265 | **PASS** |
| CPU ve resident bellek | 262 / 264 / 253 / 252 | 254 / 256 / 262 / 250 | **PASS** |
| Aynı CPU’larda GUI telemetrisi | 257 / 258 / 255 / 257 | 257 / 285 / 266 / 268 | **PASS** |
| CPU ve resident bellek, sınırlı kullanıcı cgroup | 252 / 262 / 252 / 252 | 252 / 262 / 261 / 251 | **PASS** |

Geçici bellek sınırlı cgroup’da `MemoryHigh=450M`, `MemoryMax=800M`, `MemorySwapMax=512M` kullanıldı. `memory.events` 144 adet high olayı, sıfır OOM bildirdi. Release ve Debug toplam 12 koşuda en yüksek örnek yayın aralığı 285 ms. Normal süreklilik ve gecikmeli güç profili izlerinde en büyük timer sapması 12 ms, işçi kuyruğu 3 ms, sorgu 39 ms ve sonucu işleme yaşı 16 ms. Fixture sıcaklık enjeksiyonundan doğrulanmış PWM değerine tepki 206–308 ms. Ayrı nihai CTest Release ve Debug koşularında süreklilik maksimumları 264 ve 260 ms, 900 ms güç profili gecikmesinde 252 ve 273 ms. Kapsam, ölçülen yazılım koşullarındaki 375 ms sınırıdır. Fiziksel sensör yaşı **BLOCKED**.

## 7. Tarihsel 500, 552 ve 603 ms sapmaları

ROC-STAB-001’in 500 ms izi, bir sorgunun aşırı yük altında 327 ms sürdüğünü, aradaki çalıştırmanın ertelendiğini ve toplamın yayın aralığına yansıdığını kanıtladı. 552 ve 603 ms örneklerine ait birebir çalışma izleri mevcut değil. Gecikmiş sorgu ve önceki seçim neslinin tamamlanmasını bekleme olası mekanizmalardır. Bu iki tarihsel sapmanın kesin nedeni açık **P1** kaydıdır. R2’nin önceki adayının derlemeyle eşzamanlı Debug koşusunda 423 ms yetki ve 457 ms envanter aralıkları ayrıca görüldü. O izde 188–208 ms’ye ulaşan sorgular ve ayrı bir örnekte 110 ms worker bitişi/yayım aralığı var. Nihai seri CTest ve yük matrisi 375 ms kabul sınırının altında kaldı. Önceki ihlal günlüğü `build/roc-perf-001-r2/debug-ctest-under-concurrent-build.log` altında korundu. [ROC-STAB-001 sonuçları](ROC-STAB-001-RESULTS.md)

## 8. Uzun süreli kararlılık

**PASS**, GUI 1809,70 s. Drivers geçişi 60/60, rapor hazır ve dialog görünür doğrulaması 60/60. 900 ms okuma gecikmeli Control1 fixture’ı 25 kez koptu ve ilk bağlantı dahil 26 kez bağlı görüldü. Son 30 / 60 / 300 s pencerelerinde 25 / 50 / 250 geçerli CPU kaydı vardı. İlk iki dakikadan sonra RSS 144,21–153,96 MiB, son RSS 146,23 MiB. Son toplam GUI CPU ortalaması %1,84. Gözlenen süreç thread sayısı 9–10. Bu iz sürekli RSS ya da thread büyümesi göstermedi. 40 ms’yi aşan 92 GUI timer aralığında medyan / p95 / maksimum 51,40 / 131,15 / 653,72 ms. Uzun aralıklar, GUI yanıt süresi açısından açık bir risktir. Bu izde bunlara karşılık gelen senkron D-Bus çağrısı görülmedi.

**PASS**, daemon yaklaşık 1.800 s. İzole sistem D-Bus ve yalnız okuma yetkili Polkit fixture’ı, sahte NVIDIA sensörünü takip etti. Üretilen sıcaklık 54 °C ve fiziksel kontrol kapalıydı. 7200 neslin 7200 tanesi geçerli örnek kanıtı verdi. 0 nesil atlandı, 0 okuma hatası görüldü. Kümülatif ertelenen tick / atılan örnek / sağlayıcı hatası / bayat örnek sayıları 0 / 0 / 0 / 0. Örnek aralığı medyan / p95 / maksimum 250,00 / 257,00 / 362,00 ms ve ≥375 ms aralık sayısı 0. Sorgu çalışması 1,00 / 7,00 / 102,00 ms. Zamanlayıcı sapması 0,00 / 3,00 / 86,00 ms. Uzun koşudaki sayaçlar fixture termal davranışını kapsar. Fiziksel güvenlik **BLOCKED**.

GUI ve daemon koşuları örtüştü. GUI koşusu bağımsız başlayıp önce bitti, daemon kendi 30 dakikasını tamamladı. Çok saatli soak **NOT TESTED**. Ham izler `soak-gui.log`, `soak-provider.log` ve `soak-daemon-authorized.log`.

## 9. GameMode ve uygulama profilleri

İzole fixture’da GameMode genel gözlemi, işlem kimliği ve pidfd, farklı sahipten gelen yanıtın ayıklanması ve sahip kopuşu **PASS**. Uygulama profili tercihleri, birden fazla uygulama, dış hold, sahip kaybı, süreç çıkışı, suspend/resume olayı ve termal öncelik doğrulaması **PASS**. Masaüstü girişinde `HoldMode::Observe` kullanılır. Otomatik profili uygulayan hold yolu fixture modunda kalır.

Canlı kullanıcı D-Bus listesinde GameMode sahibi görünmedi ve paket kurulu değildi. TuneD ve TuneD PPD 2.29.0 kurulu. `net.hadess.PowerProfiles` ve `org.freedesktop.UPower.PowerProfiles` canlı sistemde aynı `tuned-ppd` sahibine çözülüyor. Önceki gözlem API 0.23 ve balanced etkin profilini kaydetti. Bu koşuda canlı bir hold oluşturulmadı veya bırakılmadı. Birlikte çalışma, native ve Proton oyunları ve enerji/FPS kabulü **BLOCKED**. [Oyun uyumluluğu](roc-perf-001/GAMING-COMPATIBILITY.md) · [Profil yaşam döngüsü](roc-perf-001/APPLICATION-PROFILE-LIFECYCLE.md)

## 10. Sentinel entegrasyon bağımlılıkları

Sentinel bağımsız uygulama olarak kendi donanım algılamasını tamamlar. RO-ASD entegrasyonu sonradan eklenti üzerinden yapılacak. SEN-MDL-002 yol haritasının sonunda. Mevcut Unix soketi ve IPC 1.1 istemcisi korunuyor. Fixture protokol, kimlik, kapasite ve komut yollarını çalıştırır. Yerel canlı daemon soketi bulunmadı. Gerçek çalışma ve inference **BLOCKED**. RC devri için yayımlanmış eklenti API’si, kimlik/yetenek metadata sözleşmesi, sürüm ve hata semantiği ile canlı uçtan uca doğrulama bekleniyor.

## 11. Nihai otomatik regresyon

| Doğrulama | Nihai aday |
| --- | --- |
| Release CTest | **PASS**, 32/32, 72,11 s. |
| Debug ASan/UBSan CTest | **PASS**, 32/32, 89,34 s. `detect_leaks=1`, `abort_on_error=1` ve `halt_on_error=1` ile çalıştırıldı. |
| QML 1× / 1,25× / 1,5× / 2× | **PASS**, Release ve Debug’da her ölçekte 59/59. |
| DriverPage 1× / 1,25× / 1,5× / 2× | **PASS**, Release ve Debug’da her ölçekte 10/10. |
| CoolingDialogs | **PASS**, Release ve Debug’da 7/7. |
| Python paketleme | **PASS**, 16/16. |
| EN / TR / DE / ES | **PASS**, 1.739 etkin QML anahtarı ve katalog başına sıfır eksik çeviri. |
| Control1 sahip devri, GameMode, profil yaşam döngüsü ve kritik bildirim | **PASS**, iki derlemede ilgili fixture testleri geçti. Control1 senkron/asenkron eski yanıt reddi ve kritik/legacy bildirim uyumluluğu dahil. |
| SystemdProvider ve Sentinel IPC 1.1 | **PASS**, servis kopuşu ve eski yanıt; Sentinel el sıkışma, salt okunur keşif ve yeniden bağlanma fixture’ları dahil. |

Nihai test çıktıları `build/roc-perf-001-r2/final/`, koşu komutları ve fixture betikleri aynı dizindeki `reproduction/` altında. Nihai Release uygulamasının SHA-256 değeri `7e7da9cb78a5665e076a4bfbeab809da0fd67f361cb8c1db0962b453582ce66b`. GUI kararlılık koşusundaki ikili, son derleme sonrası SHA-256 ile doğrulandı. Ön adayın derlemeyle eşzamanlı Debug koşusunda termal test başarısız oldu. Bu kayıt ayrı saklandı.

## 12. Fiziksel test gereksinimleri ve üretim kapısı

| Senaryo | Mevcut yazılım kanıtı | Fiziksel kabul |
| --- | --- | --- |
| Daemon orderly shutdown, stall veya kill | SIGTERM normal Qt kapanışını başlatır. Donanım sahibi FanController, manuel yazma denemesi varsa destructor’da otomatik moda dönüş ister. systemd hata sonrası 3 s gecikmeyle yeniden başlatır. Stall ve zorla sonlandırma sırasında bağımsız korumanın devreye girdiğine dair fiziksel kanıt eksik. | **BLOCKED** |
| Otomatik moda dönüş ve geri okuma | Geçerli/başarısız PWM geri okuması ve auto dönüş yolu fixture’da izlenir. HWMon PWM mod niteliği sürücü arayüzünün parçasıdır. | **BLOCKED** |
| Bayat/kayıp sensör ve aygıt kimliği değişimi | Geçersiz ve yanlış nesil sıcaklık verisi reddedilir. Fixture seçili aygıta bağlı modu, sensör kaybını ve kritik korumanın korunmasını denetler. | **BLOCKED** |
| Harici sağlayıcı değişimi ve suspend/resume | D-Bus sahip devri, seçim nesli ve profil yaşam döngüsü fixture’ları var. Güç profili sağlayıcısı kapatılınca etkin sağlayıcı durumu temizlenir. | **BLOCKED** |

Üretim stratejisi, kontrol sağlayıcısının bağımsız fiziksel koruması ve geri okuması doğrulanana kadar manuel fan/PWM ve eşdeğer mutasyon yeteneğini sunan dağıtımı durdurmaktır. Salt okunur önizlemeyi ayrı bir paket olarak doğrulamak gerekir. Bu pakette değişiklik yapan D-Bus yöntemleri, yardımcı program ve CLI yolları ile kurulumda kalıcı manuel modu yeniden uygulayan girişler kapalı olmalıdır. Kontrol açık bir kurulumdan geçiş ayrı doğrulanır ve otomatik moda dönüş, aygıt kimliği ve gerçek fan devri ölçümle kontrol edilir. Bu görev böyle bir paket yayımlamadı. Fiziksel doğrulama, aygıt/firmware/sürücü başına üretici güvenlik sınırları, bağımsız sıcaklık ve RPM ölçümü, operatör gözetimi, acil geri dönüş ve açık kullanıcı onayıyla yürütülür. Yeni watchdog veya donanım yazma mekanizması eklenmedi. [Linux çekirdeği HWMon arayüzü](https://docs.kernel.org/hwmon/sysfs-interface.html#pwm)

## 13. Açık P0/P1/P2/P3 riskleri

| Öncelik | Durum | Açık kayıt |
| --- | --- | --- |
| P0 | **BLOCKED** | Fiziksel bağımsız termal koruma, daemon stall/kill, otomatik mod ve güvenli geri dönüş. |
| P1 | **BLOCKED** | Tarihsel 552/603 ms kök nedeni, fiziki sensör yaşının ölçümü ve fiziksel yükte termal süreklilik. |
| P1 | **BLOCKED** | Canlı GameMode, PPD ile birlikte çalışma, gerçek NVIDIA/AMD/Intel ve OEM denetim aileleri, AC/batarya, üretim Polkit/SELinux/Secure Boot. |
| P1 | **FAIL** | İlk kullanılabilir kare ve ilk geçerli CPU karesi için PERF-001 kazanımlarının tamamı korunamadı. |
| P2 | **NOT TESTED** | 30 dakikalık izdeki seyrek uzun GUI timer aralıklarının bağımsız nedeni ve fiziksel etkisi. |
| P2 | **NOT TESTED** | Soğuk dosya önbelleği ve çok saatli kararlılık. |
| P2 | **BLOCKED** | Sentinel’in canlı çalışma durumu, IPC eklenti ve metadata bağımlılıkları. |
| P3 | **BLOCKED** | Gerçek Plasma Wayland sunumu, ekran okuyucu ve KDE bildirim sunumu. |

## 14. Kabul kararı

| Kapsam | Durum | Gerekçe |
| --- | --- | --- |
| Tam statik envanter ve hedefli rota düzeltmeleri | **PASS** | Eksiksiz statik alanlar R4 ve PERF-001’den erken yayımlandı. Hardware ilk karesi ve rapor hazırlığı hızlandı. |
| ROC-PERF-001 yerel uygulama performans kabulü | **FAIL** | R2’de ilk kullanılabilir kare ve ilk geçerli CPU karesi PERF-001’e göre geriledi. R4’e göre kazanımların bir bölümü korundu. |
| Sistem performansı ve oyun yönetimi | **BLOCKED** | Sağlayıcı yaşam döngüsü fixture’da başarılı. Canlı GameMode, oyun, fiziksel donanım ve enerji kabulü eksik. |
| Fiziksel güvenlik | **BLOCKED** | Daemon stall/kill altında bağımsız fiziksel koruma P0. |
| Genel yayın ve ROC-RC-001 | **BLOCKED** | Yerel açılış gerilemesi, P0 ve fiziksel kabul açık. |

## 15. RC Handoff Checklist

[RC Handoff Checklist](roc-perf-001/RC-HANDOFF-CHECKLIST.md)
