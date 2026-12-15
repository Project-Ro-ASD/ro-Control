# Long-Running Stability Report

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Ölçüm sözleşmesinde daemon D-Bus üzerindeki sampleIntervalMs, GpuMonitor tarafından yayımlanan son örneklerin kaynak monotonic yakalama damgalarının farkıdır. İstemcinin yanıt aralığı ve kuyruğa teslim anı ayrı ölçümlerdir. Telemetri sorgusu son nesli döndürdüğü için atlanan bir neslin örnek aralığı geri alınamaz. StaleSamples işçi son teslim süresini aşan sonuçları sayar. LastValidSampleUtcMs önceki geçerli örneği gösterebilir.

## R3 ham makbuz doğrulaması

R3 koşusu **FAIL**. Ham kayıtlar build/roc-perf-001-r3/final altında. Eski fixture çalıştırıcısının soak girişinde ikili adı r2. Bu dizindeki r2 kopyası ve r3 kopyası aynı R3 Release SHA-256 değerine sahip. Gerçek R2 karşılaştırma ikilisi ayrı build/roc-perf-001-r2/final/r2 yolunda ve farklı SHA-256 değerinde.

| Olay | Ham kanıt | Durum |
| --- | --- | --- |
| Daemon 601 ms | Nesil 5.140, daemon istemcisi başlangıcından 1.285,198 s, timer 352 ms, sorgu 2 ms | FAIL |
| Daemon 918 ms | Nesil 5.492, daemon istemcisi başlangıcından 1.374,005 s, timer 662 ms, sorgu 7 ms | FAIL |
| Daemon 2.919 ms | Nesil 6.916, daemon istemcisi başlangıcından 1.732,577 s, timer 2.671 ms, sorgu 9 ms | FAIL |
| GUI 2.918,07 ms | Ana iş parçacığı 3,112 ms CPU, QTimer teslimi 2.918,001 ms duvar ve 2,801 ms CPU | BLOCKED |
| Sistem gözlemcisi | Ardışık monotonic kayıtları 4.074,276887 ve 4.077,203024 s, aralık 2,926137 s | PASS, ölçüm mevcut |

GUI probu süreç kökeni 2.344,612267652 s. En uzun GUI aralığı bu köken üzerinden yaklaşık 4.074,264619–4.077,182693 s. Gözlemci boşluğu GUI boşluğu ile 2,906 s örtüşüyor. Tarihsel daemon istemcisi yalnız göreli elapsed yazdığı için eski daemon bitişini ortak monotonic eksende kesin konumlandıracak kalibrasyon eksik. Yakın zamanlı çalışma bağlamı, 2.671 ms timer gecikmesi ve 9 ms sorgu ile birlikte ortak zamanlama etkisiyle uyumlu. Kesin neden **BLOCKED**.

Konuk PSI, olayın ardından CPU/bellek/I/O some avg10 için %16,38/%4,34/%4,34. GUI’de majör sayfa hatası yok. Ayrı 889,29 ms GUI boşluğu yaklaşık 0,33 ms ana iş parçacığı CPU’su içeriyor. Ayrı 157,21 ms boşluğun 124,60 ms’si GUI CPU süresi. Bir işçi tesliminde 25,16 ms duvar ve 5,80 ms CPU gözlendi. İzlenen Qt senkron IPC yolunda çağrı gözlenmedi ve daemon istemcisinde bir NoReply kaydedildi. Araç maliyeti R3’ün ek 330 s daha az enstrümantasyonlu koşusunda değişen yük ve sağlayıcı ile birlikte değişti. Maliyet kendi başına ölçülmedi. [R3 teknik raporu](../ROC-PERF-001-R3-RESULTS.md)

| Tarihsel ayrı kayıt | Durum | Kanıt |
| --- | --- | --- |
| 500 ms | FAIL | ROC-STAB-001 aşırı yük, yavaş sağlayıcı sorgusu ölçüldü. |
| 552 ms | FAIL | Paralel Debug yetkilendirme senaryosu. Kesin neden açık. |
| 603 ms | FAIL | UI R2 yetkilendirme senaryosu. Kesin neden açık. |
| 653,72 ms GUI | BLOCKED | R2 GUI, Control1 yeniden bağlantısından önce. Olay bazlı CPU/PSI eksik. |

## R2 karşılaştırma penceresi

R2 Release fixture 1.800 s, 7.200/7.200 nesil, eksik ve bayat örnek sıfır. Örnek aralığı medyan/p95/maksimum 250/257/362 ms. GUI 1.809,70 s, 60/60 rota/rapor ve maksimum timer aralığı 653,72 ms. R2 kontrollü daemon matrisi geçerli, o GUI olayının nedeni açık. R2’nin derlemeyle çakışan önceki Debug koşusunda 423 ms yetki ve 457 ms envanter ihlalleri vardı. [R2 teknik raporu](../ROC-PERF-001-R2-RESULTS.md)

## Kontrollü RC ortamı

Yeni fixture çalıştırması Fedora 45 AArch64 QEMU, CPU 0–1, offscreen yazılım çizimi, özel oturum veri yolları, salt okunur yetki fixture’ı ve sahte 54 °C sensör kullanır. Konuk cgroup başlangıç örneğinde CPU kotası sınırsız, throttling sıfır. Bu örnek tarihsel R3 koşusunun cgroup durumunu belirlemiyor. Ana makine CPU kotası, QEMU vCPU thread affinity/çalıştırılabilir kuyruk, host bellek/I/O baskısı ve vCPU duraklamaları için veri yok. Nedensellik için VM sahibi aynı anda host scheduling/QEMU izini, guest CPU/cgroup zaman serisini, PSI’ı ve süreç çalışma/bekleme zamanını toplamalı. Tekrarlanabilir 30 dakika ve en az iki saatlik ek pencerede 375 ms üstü her aralık, eksik nesil ve bayat örnek saklanır. 250 ms daemon hedefi ve bağımsız fiziksel güvenlik kararı ayrı izlenir.

## RC ortak monotonic izinden olaylar

Yeni daemon istemcisi D-Bus gözlem anını monotonic olarak kaydediyor. Bu damga daemon içi yayın anından sonra. GUI probu süreç kökeni 6.336,753601031 s.

| Gözlem | Monotonic ve bağlam | Durum |
| --- | --- | --- |
| GUI 635,112 ms | Bitiş 7.312,331727 s. GUI CPU 156,022 ms ve çalıştırılabilir kuyruk beklemesi 394,490 ms. QTimer olayı 600,500 ms duvar ve 155,436 ms CPU. | BLOCKED |
| Daemon 422 ms | Nesil 3.915, gözlem 7.316,055729 s. Timer 168 ms, sorgu 6 ms. Yakındaki GUI boşluğu 227,444 ms, bitiş 7.316,050856 s, GUI CPU 11,302 ms. | FAIL |
| Gözlemci, daemon 422 ms çevresi | 7.314,713617 → 7.316,046456 s, 1,332839 s. Konuk CPU PSI some avg10 %12,50 → %15,49. Bellek ve I/O some avg10 %0. | PASS, ölçüm mevcut |
| Daemon 381 ms | Nesil 3.974, gözlem 7.330,773238 s. Timer 3 ms, sorgu 116 ms. Yakındaki GUI boşluğu 100,108 ms, CPU 0,086 ms. Sistem baskısı örnekleri yaklaşık 1 s aralıkla sürdü. | FAIL |

635,112 ms GUI aralığı ve 422 ms daemon olayı farklı zamanlarda. Gecikmeli ayrı GUI sağlayıcısı 7.310,911249–7.316,915738 s arasında kapalıydı. Bu aralıkta yeniden bağlanma gerçekleşmedi. 422 ms olayında GUI ve gözlemci de gecikti, 381 ms olayı daha uzun fixture sorgusu içerdi. Kayıtlar olay bazında farklı gecikme bileşenleri gösteriyor. Ortak kesin neden **BLOCKED**.

## 30 dakikalık RC sonucu

**FAIL**. Daemon 1.800,04 s tamamlandı. 7.198 neslin 7.194’ü istemcide gözlendi. Atlanan nesiller 2.206, 3.901, 4.354 ve 4.427. D-Bus okuma hatası sıfır, bayat örnek altı, ertelenen tick üç, discarded ve provider error sıfır. Ölçülen örnek aralığı medyan/p95/maksimum 250/259/422 ms. Kaydedilen eşik ihlalleri 422 ve 381 ms. Atlanan nesillerin aralığı son durum sorgusundan çıkarılamıyor.

GUI yaklaşık 1.810 s tamamlandı. 40 ms üstü 143 aralığın medyan/p95/maksimumu 53,88/158,57/635,11 ms. Son 30/60/300 s pencerelerinde 25/50/250 CPU kaydı, son RSS yaklaşık 154,33 MiB, son CPU ortalaması %2,38. 60/60 Drivers geçişi ve 60/60 rapor hazırlığı tamamlandı. Gecikmeli sağlayıcı 25 kez durduruldu ve yeniden başlatıldı. GUI 25 kopuş ve ilk bağlantı dahil 26 bağlantı kaydetti. Gözlemci maksimum aralığı 1,333 s. Süreç çıkış kodu 0, daemon zaman bütçesi kabulü **FAIL**.

Makbuz build/roc-rc-001/soak-01, kaynak d26e575 ve Release SHA-256 cd943cff4369c2d8f2cfc81534f0936f15afe1ade11d628bb8ea6c238d16b29a. İki saatlik ek koşu **NOT TESTED**. Bu VM’de 30 dakikada eşik yeniden aşıldı. Daha uzun sonuç, gözlenmeyen örnekleri kapsayacak bir yayın izi ve host/QEMU korelasyonuyla ayrı değerlendirilir. Fiziksel bağımsız koruma **BLOCKED**.

## Son adayın daemon kaydı

`RO_CONTROL_TEST_THERMAL_RECEIPT=1`, daemon kurulumundan başlayarak her yayın denemesi için örnek neslini kaydeder. Tek bir kayıt gönderim, işçi başlangıcı, worker yakalama, ana döngü teslimi, termal işleme dönüşü ve yayın dönüşü için monotonic milisaniye damgaları taşır. Query ve timer süreleri, ertelenen tick ve atılan sonuç sayaçları, termal geçerlilik ve stale bayrağı ayrıdır. Termal işleme damgası FanController ve HealthGuard çağrılarının dönüşünü ölçer. Fiziksel RPM veya aygıt tepkisi bu ölçümün dışında kalır. Ayrı `GetFanStatus` sorguları IPC gözlem zamanını verir.

Maksimum kayıt sayısı 32.768. Tamamen dolduğunda yeni kayıtlar için overflow sayacı artar. Ara örnek yazma I/O'su yok. Çıktı test daemon’u normal SIGTERM ile kapandığında alınır. SIGKILL, yarım çıktı, eksik nesil ve taşma tam kabulü engeller. Analiz aracı başlangıç ve bitiş monotonic milisaniyelerini alır ve 375 ms sınırını uygular. [Analiz aracı](../../tools/roc-perf/summarize-thermal-receipt.py)

### VM sahibi tarafından zaman korelasyonu

1. Host üzerinde doğru libvirt domain, QEMU PID, VM yapılandırması ve gerçek vCPU affinity kaydedilir. Deney için ana makine iş yükü ve diğer VM’ler kayda alınır. Koşu boyunca manuel VM durdurma, snapshot, pause veya reboot yapılmaz.
2. Host ve guest içinde koşunun başlangıç ve bitişinde UTC, monotonik saat, boottime ve boot kimliğini yaz. Host ve guest monotonic sıfırlarını doğrudan eşitleme. Saat eşlemesi için guest ölçüm mesajının host gönderim/alım damgalarını al ve olayı ölçülen gecikme aralığına yerleştir.

   ```sh
   python3 -c 'import time; print(time.time_ns(), time.monotonic_ns(), time.clock_gettime_ns(time.CLOCK_BOOTTIME))'
   cat /proc/sys/kernel/random/boot_id
   ```

3. Host’ta ayrı okuyucuda domain lifecycle ve görev yerleşimini izle. `QEMU_PID` doğru domain’in QEMU süreç kimliğidir. Komutların çıktılarını deney dizinine kaydet.

   ```sh
   virsh event --domain "$VM" --event lifecycle --loop --timestamp
   virsh vcpupin "$VM"
   ps -T -p "$QEMU_PID" -o pid,tid,psr,stat,comm
   cat "/proc/$QEMU_PID/cgroup"
   cat /proc/pressure/{cpu,memory,io}
   ```

4. Host’ta CPU cgroup `cpu.max`, `cpu.stat`, `cpuset.cpus.effective`, `memory.events`, `io.stat` ile vCPU thread `schedstat` farklarını olay çevresinde 1 s aralıkla kaydet. Yetkili host operatörü etkilenen vCPU TID’lere göre sınırlı scheduler izini toplar. Ham host izleri, guest GUI, daemon ve gözlemci izleriyle UTC ankrajlarını kullanarak karşılaştırılır.
5. Suspend sırasında boottime ve monotonic farkına, guest reboot için boot kimliğine, QEMU pause için lifecycle olayına, host scheduling için vCPU beklemesi ve throttling farkına bak. Kullanıcının önceki VM kapat/aç bildirimi için kesin UTC veya lifecycle kaydı elde bulunmuyor. Yaklaşık 2,92 s R3 olayına olası açıklama olarak kalır. 422 ms ve 381 ms RC olaylarına aynı neden atanmaz.
6. 30 dakikalık makbuzun her nesli, sıfır taşma ve kendi kapsamındaki örnek geçerliliği ile incelenir. Tarihsel FAIL kayıtları korunur. Host kanıtı olmadan tekrar aynı sapma görülürse sonraki deney fiziksel Linux ve bağımsız sensör planına geçer.

### R3 konuk günlükleriyle ek korelasyon

14 Aralık guest boot kimliği `473f64c26497454ea7cc3356f06d8f75`. R3 GUI boşluğu 4.074,264619–4.077,182693 s. Gözlemci 4.077,203024 s’de döndü. Guest journal’da SPICE agent ilk ilgili kaydı **4.077,223951 s**, Virtual-1 aygıt bilgisi **4.077,247681 s**, PowerDevil DRM değişimi **4.077,305831 s**. İlk SPICE kaydı gözlemci dönüşünden yaklaşık **21 ms** sonra. Bu zamanlama kullanıcı tarafından bildirilen sanal ekran/VM müdahalesiyle uyumludur. Aynı boot’ta bu aralık için kernel suspend/resume veya yeni guest boot kaydı bulunmadı. Chrony ileri saat sıçramalarını farklı monotonic zamanlarda, 1.499,431 ve 3.750,811 s’de bildirdi. Konuk ekran istemcisinin yeniden bağlanması, host scheduling ve QEMU pause/continue olaylarını ayırmak için host tarafı lifecycle kaydı gerekli. Sonraki RC’deki 422 ve 381 ms olayları için bu korelasyon geçerli sayılmaz. Makbuz (`../../build/roc-rc-001/closure/r3-vm-guest-correlation.log`)

### Nihai 30 dakika · FAIL

`d0ebf74`, Fedora 45 AArch64 QEMU, CPU 0–1, özel D-Bus ve taklit sensör. **1.800,08 s** daemon ölçümü. Son kayıt **7.195/7.195 nesil**, taşma **0**. Ölçüm penceresinde 7.194 nesil var. D-Bus istemcisi 7.194 nesil gördü ve 5.709’u okumalar arasında kaçırdı. Daemon kaydı bu nesli içeriyor. Örnek aralığı medyan **250 ms**, en yüksek **1.088 ms**. Yayınlanan bütün kayıtlar elde edildi. Geçersiz yayın sayısı 0, örnekler arasındaki sona erme sayacı 4.

| Nesil | Aralık / timer / sorgu | Diğer gözlemler |
| --- | --- | --- |
| 5.600 | 1.088 / 823 / 13 ms | Worker kuyruk 6 ms. GUI boşluğu 920,649 ms, GUI CPU 0,196 ms ve çalıştırılabilir kuyruk 3,773 ms. |
| 5.696 | 480 / 221 / 14 ms | GUI 256,208 ms. Gözlemci yaklaşık 1 s aralıklarını sürdürdü. |
| 5.710 | 780 / 531 / 2 ms | GUI 727,255 ms, gözlemci 1,472 s. |
| 5.771 | 451 / 0 / 208 ms | Queries maksimumu 208 ms. Worker teslimi aynı monotonic milisaniyede. Yakındaki GUI 212,100 ms. |

İlk üç olay timer ağırlıklı, son olay sağlayıcı sorgusu ağırlıklı. Tüm koşu maksimumları worker kuyruğu 12 ms, sonuçtan ana döngüye 10 ms, teslimden yayın dönüşüne 2 ms ve sonuçtan termal handler dönüşüne 10 ms. GUI 1.809,5 s, 60/60 Drivers ve 60/60 rapor hazırlığı. Gecikmeli sağlayıcı 25 kez durduruldu ve yeniden bağlandı. GUI son RSS 153,21 MiB, 9 thread, CPU ortalaması %2,16. Konuk başlangıç cgroup kotası `max`, CPU throttle sayacı 0. Ortak host scheduler ve QEMU izi mevcut değil. Daha uzun 2 saatlik tekrar **NOT TESTED**. Aynı VM’de eşik tekrar aşıldığı için devir, host korelasyonu veya fiziksel Linux üzerinde yapılır.

- Daemon kayıt analizi (`../../build/roc-rc-001/closure/soak-1800/receipt-summary.json`)
- GUI, istemci ve sistem gözlemci analizi (`../../build/roc-rc-001/closure/soak-1800/client-and-gui-summary.txt`)

Konuk gözlemcisinde örneklenen cgroup throttle sayacı koşu boyunca 0. GUI RSS ilk örnekte 124,79 MiB, medyan 151,20, en yüksek 153,21 MiB. GUI 8–10 thread aralığında kaldı. Daemon RSS 47,06–47,79 MiB, thread sayısı 6. `/proc/<pid>/schedstat` ana iş parçacığı birikimli çalışma/bekleme farkları GUI için yaklaşık 34,995/16,683 s, daemon için 9,304/9,378 s. Bunlar konuk içi sayaçlar. İki büyük GUI boşluğunun çok düşük CPU ve gözlenen sıra beklemesiyle birlikte oluşması host vCPU izinin rolünü açık bırakıyor.
