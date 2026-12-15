# ROC-HW-001 · Teknik sonuç raporu

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

**Yerel donanım keşfi ve otomatik regresyon kabulü PASS. Fiziksel donanım ve genel sürüm kabulü BLOCKED.**

## Git ve ROC-QA-001

| Kontrol | Sonuç | Kanıt |
| --- | --- | --- |
| Başlangıç | PASS | `qa/roc-qa-001-release-readiness`, HEAD `ebde0962911d7216fcd5452b2c0185623ead5e21`. Çalışma ağacı ve indeks temiz. Yerel takip referansı aynı commit'te. |
| QA kapanışı | PASS | QA değişiklikleri başlangıçta zaten `ebde096` commit'indeydi. Commit, `8e95486` üzerine 14 dosyada telemetri, batarya, ekosistem, yerelleştirme ve regresyon değişiklikleri içeriyor. Yeni QA commit'i gerekmedi. Bu karar kod ve otomatik test kapsamındadır. |
| Özellik dalı | PASS | Yerel `feat/roc-hw-001-universal-hardware` dalı `ebde096` üzerinden oluşturuldu. Özellik değişiklikleri sonraki Git durumunda `a57d2dd` commit’inde gözlendi. |
| Devam anı | PASS | Temiz `main`, HEAD `9183bb3`, yerel `origin/main` ile eşit. PR #71, `a57d2dd` ve `29ba326` dahil takip commit’lerini içeriyor. |
| Bitiş | PASS | `main`, HEAD `9183bb3`. Bu sonuç raporundaki doğrulama güncellemesi çalışma ağacında, indeks boş. |
| Fiziksel QA ve genel sürüm | BLOCKED | Fiziksel GPU/OEM/fan/batarya, Secure Boot, gerçek Sentinel ve Ro-Store ile uçtan uca kabul açık. |

Bu oturumda push, merge, force push, tag veya release işlemi yapılmadı. PR #71 entegrasyonu, göreve devam edildiğinde Git geçmişinde zaten vardı.

### Termal zamanlama

- **PASS · QA Release.** Mevcut derleme yeniden kontrol edildi, izole D-Bus CTest `-j 4` ile 29/29 geçti. Termal aralıklar 247/265/256 ms.
- **FAIL · İlk QA ASan/UBSan paketi.** CTest `-j 4` ile 28/29. `testGpuThermalContinuity` taban, yetkilendirme ve envanter sırasında 286/276/253 ms ile 375 ms sınırının altında kaldı. Aynı CTest hedefi daha sonra 60,10 s toplam süre sınırına çarptı. Son yazılan başarılı QtTest satırı politika deposu migrasyonuydu. Bu koşu, termal eşik ihlalini yeniden üretmedi.
- **PASS · Seri QA tekrarı.** ASan sızıntı denetimi ve UBSan hata kesmesiyle `-j 1 -V` altında 29/29. D-Bus hedefi 56,70 s sürdü. Termal aralıklar 277/267/257 ms.
- **NOT TESTED · Önceki ağır yükün birebir yeniden üretimi.** Kaydedilmiş eski koşuda yetkilendirme aralığı 552 ms, taban 248 ms ve envanter 266 ms idi. Test 250 ms periyotta yayınlanan örnekleri ölçüyor. Bir gecikme, zamanlayıcı, alt süreç, gerçek kaynak gecikmesi veya Qt olay döngüsü zamanlamasından gelebilir. CTest hedefi zaten `RUN_SERIAL`. Farklı CTest süreçlerinin ve derlemelerin çakışması bu özelliğin kapsamı dışında. Önceki 552 ms sapmasının kök nedeni doğrulanmadı.
- **PASS · Eşikler.** 375 ms örnekleme eşiği, 250 ms örnekleme periyodu, 60 s CTest sınırı, üretim yetkilendirme sınırı ve watchdog korundu. Sonradan entegre edilen `29ba326`, fan denetimi ile bir saniyelik envanter fixture’ının kesişimi için probu 200 ms erken başlatıyor. Bekleme sınırları test koordinasyonuna ait ve fan sayacının prob sürerken ilerlediği doğrulanıyor.

Yeni koşuların günlükleri ROC-HW-001 log dizininde (`../build/roc-hw-001/logs/`). Önceki 552 ms kaydı, yeni sonuçlardan ayrı olan [ROC-QA-001 kabul raporunda](ROC-QA-001-FINAL-ACCEPTANCE.md).

## Mimari ve iyileştirmeler

Mevcut sağlayıcı tanımları, telemetri modeli, Linux arayüzleri, OEM ve yetkilendirme kodu incelendi. Bileşen başına kaynak, hata davranışı, test dosyası ve platform matrisi [uyumluluk dokümanında](ROC-HW-001-COMPATIBILITY.md).

| Bulgu | Uygulama | Sonuç |
| --- | --- | --- |
| Container, VM ve kanıtsız sistem aynı sanallaştırma yolunda değerlendirilebiliyordu. Arayüz kanıtsız durumda fiziksel donanım etiketi veriyordu. | Önbellekli platform incelemesi `systemd-detect-virt --container` ve `--vm` kanıtını ayrı tutar. Çalışma ortamı için en yakın doğrulanmış katman gösterilir. Tür saptanamazsa `unknown`. | PASS, platform fixture'ı ve QML. |
| PCI sürücüye bağlanmadan GPU keşfi pciutils'a bağlıydı. DRM kart adı sağlayıcılar üzerinden her zaman korunmuyordu. | Standart PCI sysfs sınıfından salt okunur envanter yedeği eklendi. Geçerli PCI/DRM kimlikleri ve NVIDIA UUID eşleşmesi ayrı kanıt taşır. Çelişkili PCI/DRM birleştirmesinde DRM aygıt kaydı korunur. `cardN` arayüzde teknik ayrıntı, kalıcı kimlik PCI adresi veya kanonik yoldur. | PASS, PCI-only ve çoklu GPU fixture'ları. |
| Tek `supported` ve örnek durumu birçok bağımsız metriği birbirine bağlıyordu. Bellek kullanımındaki hata toplamı da kaldırabiliyordu. | Mevcut sağlayıcı sözleşmesine alan başına `evidence` eklendi. Ölçüm durumu, kaynak, aygıt ve zaman taşınır. Kapasite ve kullanım ayrı okunur. Fan/güç yazma doğrulaması kendi sağlayıcısında kalır. Canlı Telemetri kartları bilinmeyen, desteklenmeyen ve geçersiz ölçümleri kanıta göre sunar. | PASS, geçerli/eksik/geçersiz/bayat örnekler ve NVIDIA sağlayıcı yanıtı fixture ile sınanır. |
| Bilinen işlemci paket sayısı, bir çekirdek kimliği eksik olduğunda kayboluyordu. | Paket ve çekirdek sayıları bağımsız değerlendirilir. Kernel sunarsa işlemci başına scheduler kapasitesi korunur. | PASS, çok paketli ve eksik topoloji fixture'ı. |
| Power sayfası erişilemeyen power_supply ile gerçekten boş envanteri ayıramıyordu. | Batarya envanteri okuma durumu aynı Power snapshot'ına eklendi ve mevcut yerelleştirilmiş metin kullanıldı. Gelişmiş telemetri hesaplanan süre için pozitif tam kapasite ve kapasite sınırında okuma ister. | PASS, eksik kaynak, okunabilir boş dizin ve dolu kapasiteyi aşan örnek fixture'ları. |
| OEM özelliklerinin doğrulama düzeyi markadan anlaşılamıyor. | ASUS sağlayıcısı korunarak kernel sürücüsü, model ve fiziksel kabul ayrımı matrise eklendi. | PASS, belge ve ASUS fixture. Fiziksel OEM BLOCKED. |

İşletim sistemine ait yeni arka plan zamanlayıcısı eklenmedi. PCI yedek sorgusu mevcut envanter yolunda kullanılır. Donanım yazma çağrıları, IPC yöntemleri, Polkit doğrulaması ve termal kontrol sınırları bu değişikliklerin kapsamı dışındadır.

## Yaşam döngüsü

| Senaryo | Sonuç ve kapsam |
| --- | --- |
| Başlangıç, servis yokken Linux metrikleri, gecikmiş servis ve yeniden bağlantı | PASS, izole GUI/daemon. Bağlantı açık → kapalı → açık. CPU örnek sayısı 2 → 5 → 7. İlk çalıştırmada uzun Unix soket yolu açılışı engelledi. Kısa geçici dizinle tekrar geçti. Sonuç günlüğü (`../build/roc-hw-001/logs/hw-disconnect-retry.log`). |
| Aygıt kaldırma ve kart numarası değişmesi | PASS, C++ fixture'da PCI-only kaldırma, DRM yeniden numaralandırma ve NVIDIA sağlayıcı kaybı/geri dönüşü. Fiziksel eGPU, aynı PCI yuvasında fiziksel değişim ve USB hotplug BLOCKED. |
| Askıdan dönüş | PASS, `handleSystemResume` fixture'ı, yeni nesle geçiş ve bayat metrik geçersizleştirme. Uygulamanın örnek zaman farkı üzerinden dönüş sezgisi var. logind `PrepareForSleep` entegrasyonu ve fiziksel uyku/uyanma BLOCKED. |
| Batarya yok, tekli ve çoklu batarya | PASS, C++ ve QML fixture'ları. Fiziksel paket ve adaptör değişimi BLOCKED. |
| Sensör kaybı, sürücü yok, sayaç sıfırlanması | PASS, C++ GPU/CPU/ağ/disk fixture'ları. Fiziksel sensör sökülmesi ve belirsiz okuma izinlerinin model matrisi BLOCKED. |
| Geçersiz ve bayat örnek, hızlı sayfa geçişi | PASS, C++ sözleşme ve QML tampon fixture’ları. Release Qt Quick oturumunda 32 geçiş, 250 ms aralık. Fiziksel GPU yükü NOT TESTED. Geçiş günlüğü (`../build/roc-hw-001/logs/hw-navigation.log`). |

## Açık riskler ve ROC-SEC-001

- **BLOCKED · Fiziksel kabul.** Intel/AMD x86-64, fiziksel AArch64, harici ve hibrit GPU, fiziksel fan sensörü, tam OEM model ve firmware matrisi, Secure Boot, sürücü imzası ve gerçek compute inference için donanım gerek.
- **NOT TESTED · Ortam görünürlüğü.** Container'daki proc/sysfs, misafirin tamamını veya üst katmanın seçilmiş alanlarını gösterebilir. Bu metrikleri container kotası ve tahsis edilmiş kapasite olarak yorumlamamak gerekir. Yeni bir cgroup kaynak sözleşmesi bu değişiklikte ele alınmadı.
- **BLOCKED · GPU kimlik ömrü.** PCI BDF topoloji kimliği. Aynı BDF ve aynı modelin değiştirilmesi ya da aynı hwmon dizininin yeniden kullanılması için udev nesli veya daha güçlü OS aygıt kimliği gerekir. ROC-SEC-001'de hotplug, askı ve eşzamanlı mutasyonla hedef sabitlemeyi sınamak uygun.
- **NOT TESTED · Provider sözleşmesi.** Eski tüketiciler `supportedFeatures` listesini örnek kullanılabilirliği için okuyabilir. Yeni tüketiciler `evidence` ve zaman sınırlarını kullanmalı. Scope, masaüstü/daemon rolleri ve IPC sürüm uyumluluğu ROC-SEC-001'de ayrı sözleşme testiyle denetlenebilir.
- **NOT TESTED · Süreç kimliği ve güvenlik.** PID tabanlı öncelik işleminin son kimlik doğrulaması ile `setpriority()` arasındaki yarış ve işlem sonuçlarının denetim kapsamı ROC-SEC-001 için açık.
- **NOT TESTED · Tam erişilebilirlik.** Bu görevde Qt Quick ölçek testleri çalıştırıldı. Fiziksel Wayland hızlandırma, Orca ses çıktısı ve tüm sayfaların manuel klavye turu tekrar edilmedi.
- **BLOCKED · Dağıtım kabulü.** Gerçek Sentinel daemon, Ro-Store Navigation1, RO-Repo imzalı kanallar ve fiziksel RO-Kernel başlatma önceki kabul açıklarıdır.

## Değiştirilen dosyalar

- Backend: `src/backend/monitor/{devicemanagement,gpumonitor}.cpp`, `src/backend/system/hardwareprobe.{cpp,h}`, `linuxhardwaremetrics.cpp`, `providercontract.{cpp,h}`, `systeminfoprovider.{cpp,h}`.
- Arayüz: `src/qml/pages/{MonitorPage,SystemPage}.qml` ve `i18n/ro-control_{de,en,es,tr}.ts`.
- Regresyon: `tests/test_advanced_metrics.cpp`, `tests/test_system_integration.cpp`, `tests/qml/{tst_monitoring_experience,tst_resource_metrics}.qml`.
- Belgeler: bu rapor ve [donanım uyumluluk matrisi](ROC-HW-001-COMPATIBILITY.md).

## Gerçek ve sentetik kanıt

| Ortam | Sonuç | Gözlem |
| --- | --- | --- |
| Gerçek Linux sysfs/proc, AArch64 yürütme ortamı | PASS | Fedora 45, Linux `7.3.8-300.fc45.aarch64`. Container kanıtı `container-other`, alttaki VM kanıtı `qemu`. Dört görünür CPU. `power_supply` erişilebilir ve boş. |
| Gerçek QEMU/virtio donanım görünümü | PASS | Salt okunur `gpus --json`, `pci:0000:00:02.0`, `card0`, `0x1af4:0x1050`, `virtio-pci` / `virtio_pci`, sınıf `virtual`. Ölçüm geçerliliği false, örnek üretilemedi. |
| Fixture | PASS | Veri kaynağı bulunan ve eksik sistemler, NVIDIA/AMD/i915/xe/genel DRM, geçerli sıfır, PCI-only unbound aygıt, çoklu batarya, çok soketli topoloji, servis/Polkit fixture'ları. Bu sonuçlar kontrollü girdi ve sahte aygıtlarla elde edildi. |
| Gerçek fiziksel donanım | BLOCKED | Fiziksel CPU/GPU/OEM/batarya/fan, harici GPU değişimi, fiziksel güç profili ve inference için erişilebilir donanım yok. |

Salt okunur Linux çıktısı (`../build/roc-hw-001/logs/linux-readonly.log`) · GPU envanteri ve platform JSON (`../build/roc-hw-001/logs/readonly-gpus.json`) · pciutils devre dışıyken aynı PCI/DRM kimliği (`../build/roc-hw-001/logs/readonly-gpus-no-pciutils.json`).

## Otomatik doğrulama

| Paket | Özellik derlemesi `a57d2dd` | Kanıt |
| --- | --- | --- |
| Release CTest | **PASS · 29/29**, 59,80 s | D-Bus 44,94 s. GPU örnek aralıkları 246/256/261 ms. Günlük (`../build/roc-hw-001/logs/hw-release.log`) |
| Debug ASan/UBSan CTest | **PASS · 29/29**, 72,27 s | D-Bus 50,82 s. GPU örnek aralıkları 266/266/289 ms. ASan sızıntı denetimi ve UBSan hata kesmesi etkin. Günlük (`../build/roc-hw-001/logs/hw-debug.log`) |
| İzole güç profili ve parlaklık | **PASS**, iki yapılandırmada | Özel D-Bus ve dosya fixture’ları. Release (`../build/roc-hw-001/logs/hw-release-power-fixtures.log`) · Debug (`../build/roc-hw-001/logs/hw-debug-power-fixtures.log`) |
| QML %100 / %125 / %150 / %200 | **PASS · 39/39** her ölçekte | Qt Quick yazılım işleyicisi. Günlükler (`../build/roc-hw-001/logs/`) |
| Python | **PASS · 16/16** | Manifest ve yardımcı program testleri. Günlük (`../build/roc-hw-001/logs/python.log`) |
| QML yerelleştirme | **PASS · 1.447/1.447** her katalogda | EN/TR/DE/ES kaynak çıkarımı ve tamamlanmış çeviri karşılaştırması. Günlük (`../build/roc-hw-001/logs/catalog-audit.log`) |

Fiziksel NVIDIA sorgusu ve gerçek systemd servis zinciri izole CTest koşusunda atlandı. Güç profili ve parlaklık için gereken sahte servisler ayrı koşuda sağlandı. Sürücü sayfasının geçici QML fixture’ı bazı ikon dosyalarını içermediği için uyarı verdi. Dört ölçek QML koşusunda uyarı gözlenmedi.

Entegre `main` (`9183bb3`) yeniden derlendi ve bağımsız olarak sınandı. `a57d2dd` ile entegre HEAD arasında uygulama kaynakları, çeviriler ve QML test girdileri aynı. Takip commit’leri C++ fixture’ları, CI ve paket araçlarını güncelliyor.

| Entegre HEAD | Sonuç | Kanıt |
| --- | --- | --- |
| Release CTest | **PASS · 29/29**, 62,37 s | D-Bus 45,28 s. Termal aralıklar 258/257/257 ms. Günlük (`../build/roc-hw-001/logs/main-release.log`) |
| Debug ASan/UBSan CTest | **PASS · 29/29**, 75,27 s | D-Bus 51,54 s. Termal aralıklar 258/265/256 ms. Günlük (`../build/roc-hw-001/logs/main-debug.log`) |
| Güç profili ve parlaklık | **PASS**, Release ve Debug | Özel D-Bus fixture’ları. Release (`../build/roc-hw-001/logs/main-release-power-fixtures.log`) · Debug (`../build/roc-hw-001/logs/main-debug-power-fixtures.log`) |
| Python | **PASS · 16/16** | Günlük (`../build/roc-hw-001/logs/main-python.log`) |
| Kurulu RPM çalışma zamanı ve gerçek sistem D-Bus | **NOT TESTED** | Yerel yapı ve izole D-Bus kullanıldı. Kurulu paket kabulü ayrı çalışma gerektiriyor. |

## Temsilî ekran görüntüleri

- QEMU AArch64 ortamında Donanım sayfası. PNG (`../build/roc-hw-001/screenshots/hardware-roc-hw-001-tr.png`)
- Virtio GPU, PCI ve DRM kimliği, sürücü/modül ve ayrı kontrol hedefleri. PNG (`../build/roc-hw-001/screenshots/telemetry-gpu-roc-hw-001-tr.png`)
- QEMU’da okunabilir ve boş batarya envanteri. PNG (`../build/roc-hw-001/screenshots/power-roc-hw-001-tr.png`)
- İki sistem bataryalı ve test verisi bandı taşıyan fixture. PNG (`../build/roc-hw-001/screenshots/power-roc-hw-001-fixture.png`)

## Performans karşılaştırması

Aynı QEMU/AArch64 VM’de aynı 1280 × 800 Release başlangıç görünümü ve Qt Quick yazılım çizimi kullanıldı. QA `ebde096` ve ROC-HW-001 Release ikilileri üç kez dönüşümlü çalıştırıldı. İlk kare, Qt uygulama başlangıç kancasından ilk `frameSwapped` sinyaline kadar. CPU ve RSS, 3 s ısınma ve 7 s ölçüm aralığından. CPU yüzdesi bir mantıksal işlemciye göre işlem zamanını ifade eder.

| Ölçüm | QA | ROC-HW-001 | Fark |
| --- | ---: | ---: | ---: |
| İlk kare medyanı | 449 ms | 469 ms | +20 ms |
| İlk kare aralığı | 288–761 ms | 299–485 ms | Aralıklar örtüşüyor |
| Boşta CPU medyanı | %0,57 | %0,71 | +0,14 yüzde puan |
| RSS medyanı | 113,12 MiB | 112,62 MiB | −0,50 MiB |
| Canlı CPU örneği, 19,8 s | 19 geçerli / 20 kayıt | 19 geçerli / 20 kayıt | Aynı sayıda |
| Canlı telemetri ortalama CPU | %2,52 | %2,52 | Ölçüm çözünürlüğünde aynı |
| Canlı telemetri son RSS | 119,48 MiB | 119,04 MiB | −0,44 MiB |
| Canlı telemetri sunulan kare | 79 | 82 | +3 |

**PASS · Karşılaştırma ölçümü.** Ayrı zamanlarda yapılan ilk boşta ölçümde QA/HW medyanı %0,71/%2,14 idi. Dönüşümlü koşuda fark +0,14 yüzde puan olarak ölçüldü. Üç örnekle ilk farkın nedeni veya kalıcı performans değişikliği doğrulanamaz. Canlı CPU grafiği her sürümde tek kısa koşuyla karşılaştırıldı. Fiziksel GPU örnekleme maliyeti ve uzun süreli yeni GPU yükü BLOCKED.

Dönüşümlü QA ve HW günlükleri (`../build/roc-hw-001/logs/`) · Canlı QA (`../build/roc-hw-001/logs/baseline-telemetry.log`) · Canlı HW (`../build/roc-hw-001/logs/hw-telemetry.log`).
