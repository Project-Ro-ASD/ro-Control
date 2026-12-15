# ROC-DIAG-001 — Sistem sağlığı, teşhis ve gözlemlenebilirlik

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

## Git ve ROC-SEC-001 kapanışı

| Denetim | Durum | Kanıt |
| --- | --- | --- |
| Başlangıç dalı ve HEAD | PASS | `feat/roc-sec-001-security-hardening`, `2a811dc`. Git indeksi boştu. 20 izlenen dosya değişmişti ve iki ROC-SEC-001 belgesi izlenmiyordu. Kapsam güvenlik teslimi ve fixture’larıyla eşleşti. |
| Önceki görevler | PASS | ROC-UI-005 `8e95486`, ROC-QA-001 `ebde096`, ROC-HW-001 `a57d2dd`, birleştirme kaydı `9183bb3`, donanım raporu `2a811dc`. [ROC-SEC-001 geçmişi](ROC-SEC-001-RESULTS.md) |
| Geçmiş test kanıtı | PASS | Saklı ROC-SEC-001 günlüklerinde Release ve Debug 29/29, dört ölçekte QML 39/39, Python 16/16, dört dilde 1.447 etkin QML iletisi. Sahte sağlayıcıyla daemon 247–253 ms, kontrollü yükte azami 289 ms raporlandı. Bu satır önceki teslimin kayıt doğrulamasıdır. Günlükler (`../build/roc-sec-001/logs/`) |
| Yerel güvenlik kapanışı | PASS | `0f10d56` commit’i 22 dosyayı ve iki teslim belgesini kapsar. Genel sürüm, kurulu RPM/Polkit ve fiziksel donanım ayrı kabul kalemleridir. [Güvenlik sınırı](ROC-SEC-001-SECURITY-ARCHITECTURE.md) |
| Bitiş | PASS | `feat/roc-diag-001-system-health-diagnostics`, HEAD `0f10d56`, indeks boş. ROC-DIAG-001 çalışma ağacında. Uzak depo ve sürüm referanslarına işlem yapılmadı. |

## Mevcut altyapı ve uygulama

| Bileşenler | İnceleme ve uygulama | Durum |
| --- | --- | --- |
| HealthGuard, FanController, PowerController | HealthGuard politikası ve mevcut termal kilit referans alınır. GUI telemetrisi, bildirilen kontrol desteği ve servisin etkin güvenlik durumu bağımsız alanlardır. Teşhis olaylarını gizlemek termal denetime etki etmez. | PASS |
| HardwareProbe, CPU/RAM/GPU/Disk/Network Monitor | Var olan ölçüm akışlarından besleme. CPU PSI, termal kısıtlama sayaçları ve eşlenmiş sensör sınırları ilgili mevcut kaynak okumasına eklendi. Disk ve ağ yalnız onları kullanan mevcut görünüm zamanlamasına dahil edildi. | PASS |
| ProviderRegistry, ProviderDescriptor | Çoklu GPU incelemesi mevcut envanter ve evidence sözleşmesini kullanır. Teknik gösterim ölçüm zamanı, nesil, kaynağın durumu ve cihaz kimliğini korur. | PASS |
| Driver Center, OEM Device Center, AI Runtime Center | Eldeki çekirdek, Secure Boot, imza ve modül snapshot’ları ile OEM ve Sentinel durumları tüketilir. Sistem Sağlığı kendi paket veya AI cihaz taramasını başlatmaz. | PASS |
| SystemdProvider, Logs | İki systemd kapsamı mevcut sağlayıcı üzerinden okunur. Kernel/OOM örneği isteğe bağlı ve sınırlıdır. Gözlenen iş sonucu ile servis kurulum/çalışma durumu ayrıdır. | PASS |
| ControlClient, SEC audit | Var olan Control1 okumasına daemon zamanlaması eklendi. Bağlantı ve isteğe bağlı yetkilendirmeli denetim özeti ayrı. Mevcut Polkit eylemleri kullanılır. | PASS |
| RO-ASD Ekosistemi | Sentinel, RO Store, RO-Kernel ve yerel RPM kanalları mevcut entegrasyon kanıtıyla gösterilir. Ro-Infrastructure yayın altyapısıdır. Gerçek paket/metadata imzası ve uçtan uca entegrasyon ROC-INT-001 kapsamında. [Entegrasyon planı](ROC-INT-001-RO-REPO.md) | PASS yerel değerlendirme / BLOCKED gerçek entegrasyon |

`DiagnosticsCenter` mevcut C++ izleyicilerini Qt sinyalleriyle bağlayan GUI yaşam döngüsünde oluşturulan tek modeldir. Genel Bakış ve Sistem Sağlığı aynı modelin durumunu kullanır. Genel Bakış yalnız toplu önem sayıları veya termal durum değiştiğinde yeniden değerlendirilir. Ayrıntı satırları Sistem Sağlığı görünürken arayüze alınır. Önem, ölçüm geçerliliği, doğrulama ve kontrol desteği ayrı alanlardır. Model kaynak grubu başına 128 satır ve oturum başına 200 olay saklar. Kernel journal erişimi eşzamansız ve isteğe bağlıdır. Mevcut zamanlayıcıların dışında sürekli arka plan servisi veya donanım taraması eklenmedi. Ölçümlerin kaynakları, nedenleri, eşikleri ve kapsamı bağımsız belgede yer alır. [Teşhis kataloğu](ROC-DIAG-001-CATALOG.md)

## Kabul kalemleri

| İstenen doğrulama | Durum | Kanıt ve sınır |
| --- | --- | --- |
| Ortak model ve deterministik kurallar | PASS | Kararlı yerel kural/hedef, önem, geçerlilik, ölçüm zamanı, nesil, birim ve doğrulama. Geçerli sıfır, eksik, geçersiz ve bayat örnek fixture kapsamındadır. |
| CPU ve bellek | PASS | CPU sıcaklık, topoloji, frekans, PSI, görünür sysfs termal sayaçları, swap/zram/zswap ve uzun kullanım. Kernel OOM sayımı erişilebilen journal örneği üzerinden. Fiziksel termal baskı ve çalışan OOM arıza enjeksiyonu **NOT TESTED**. |
| GPU ve soğutma | PASS | GPU sağlayıcı/sensör fixture’ları ve termal D-Bus sınamaları. Canlı QEMU DRM envanteri salt okunur. Fiziksel NVIDIA/AMD/Intel çoklu GPU, gerçek fan ve güç kumandası **BLOCKED**. |
| Depolama | PASS | Kapasite, mount durum geçişi ve son açık SMART sonucu. SATA/SAS ve NVMe gerçek aygıt, SMART izinleri ve hotplug **BLOCKED**. |
| Batarya, güç ve OEM | PASS | Çoklu batarya fixture’ı ve `power_supply` verisi. UPower katkısı mevcut güç profili altyapısıyla sınırlı. Fiziksel bataryalar, kısmi sysfs erişiminde UPower batarya verisi ve platforma özgü batarya arıza eşikleri **NOT TESTED**. |
| Sistem, sürücü ve kernel | PASS | Kullanıcı/sistem birimleri, başarısız ve yeniden başlatılan birimler, kernel ve imza preflight. Sonraki çekirdeği çalıştırarak doğrulama **NOT TESTED**. |
| Ağ | PASS | Yerel link durumu, geçerli trafik hızı, hata ve kayıp sayaçları. Kullanıcının özel ağ bilgileri rapor dışında. Fiziksel arayüz değiştirme ve uzun süreli gerçek paket kaybı **NOT TESTED**. |
| İç gözlemlenebilirlik | PASS | Sağlayıcı sorgusu, örnek aralığı ve zamanlayıcı gecikmesi bağımsız. Sayaçlar süreç kapsamındadır. Tarihsel 552 ms sapmasının nedeni **BLOCKED**. |
| Olay modeli ve bildirimler | PASS | Tekrarlanan uyarılar, yokluğun çözülmeden ayrılması, doğrulanmış çözülme, önem filtresi, görüldü/gizli durumu ve ilgili görünüme geçiş. 1.200 olay döngüsü fixture’ında tampon 200. OS bildirim sunucusu okundu bilgisi **NOT TESTED**. |
| Dışa aktarım ve gizlilik | PASS | Yerel önizleme, JSON ve Markdown, rapora özgü takma ad, atomik dosya ve sahip erişimi. Erişim belirteci, kullanıcı yolları ve özel ağ değerlerinin dışa taşınmadığı fixture ile denetlendi. |
| RO-ASD yerel durumlar | PASS | İsteğe bağlı uygulama yokluğu bilgi. Yerel RPM kanalı yapılandırması ayrı. Gerçek imza, yayın ve servis entegrasyonu **BLOCKED**. |
| Arayüz, lokalizasyon, erişilebilirlik | PASS | Ortak bileşenler, metinsel önem durumu, dar alanda satır kaydırma, dört ölçek, QML klavye odağı, erişilebilir filtre adı ve sentetik RTL/uzun metin. Üretim RTL kataloğu ve gerçek ekran okuyucu oturumu **NOT TESTED**. |
| Güvenlik, kurulu paket zinciri ve genel sürüm | BLOCKED | Yerel regresyon ve fixture kabulü ayrı. Fiziksel laboratuvar, kurulu RPM/Polkit, gerçek kullanıcı ajanı, SELinux ve dağıtım onayı gerekiyor. [ROC-SEC-001 riskleri](ROC-SEC-001-RESULTS.md#8-açık-riskler-ve-fiziksel-doğrulama) |

## Testler, performans ve teslim kanıtları

Fedora 45/AArch64, Qt 6.11.2, QEMU. Otomatik donanım ve yetki fixture’ları özel veri yollarında ve ayrı XDG dizinlerinde koştu. Yerel QEMU gözlemi fiziksel donanım doğrulamasından ayrıdır.

| Koşu | Durum | Kanıt |
| --- | --- | --- |
| Release CTest | PASS | 30/30, 61,82 s. D-Bus 45,78 s. Taban/yetki/envanter termal örnek aralıkları 255/278/260 ms. Günlük (`../build/roc-diag-001/logs/release-delivery-ctest.log`) |
| Debug ASan/UBSan CTest | PASS | 30/30, 78,53 s. D-Bus 53,88 s. Taban/yetki/envanter termal örnek aralıkları 256/269/258 ms. ASan sızıntı ve UBSan hata kesmesi etkin. Günlük (`../build/roc-diag-001/logs/debug-delivery-ctest.log`) |
| QML %100, %125, %150, %200 | PASS | Her ölçekte 42/42. Yeni workspace testi filtre, geçmiş, erişilebilir ad, klavye, sentetik RTL ve rapor önizlemesini içerir. 100 (`../build/roc-diag-001/logs/qml-final-1.log`) · 125 (`../build/roc-diag-001/logs/qml-final-1.25.log`) · 150 (`../build/roc-diag-001/logs/qml-final-1.5.log`) · 200 (`../build/roc-diag-001/logs/qml-final-2.log`) |
| Python | PASS | 16/16. Paketleme ve yardımcı testleri (`../build/roc-diag-001/logs/python.log`) |
| EN/TR/DE/ES | PASS | Dil başına 1.580 etkin QML iletisi ve C++ raporuyla 1.583 etkin ileti. QML (`../build/roc-diag-001/logs/catalog-qml.log`) · Rapor dahil (`../build/roc-diag-001/logs/catalog-with-report.log`) |
| Yeni teşhis fixture’ları | PASS | QtTest 19/19, kurulum ve temizlik dahil. Normal, eksik, geçersiz, sıfır, bayat, donanım yokluğu, çoklu aygıt, VM/container, bağlantı kaybı, sıralı zaman damgaları, değişiklik odaklı özet bildirimi, olay birleştirme ve çözülme, tampon, gizlilik ve iki biçim. Release günlüğü (`../build/roc-diag-001/logs/release-delivery-ctest.log`) |
| Daemon örneklemesi ve kapanış | PASS | İzole daemon ve sahte sağlayıcı 248–254 ms. SIGTERM çıkışı 0. Günlük (`../build/roc-diag-001/logs/daemon-cadence.log`) |
| Kontrollü yük, donanım ve yetkilendirme | PASS | İki CPU işçisiyle taban/yetki/envanter 254/258/274 ms. 600 ms yetki yanıtı sırasında olay döngüsü 15 kez ilerledi ve en uzun aralık 50 ms oldu. Pasif termal süreklilik, yetkilendirme gecikmesi, kopuş ve politika hatası fixture’ları. Günlük (`../build/roc-diag-001/logs/thermal-under-load.log`) |
| Servis yeniden bağlantısı, özel güç profili ve backlight | PASS | D-Bus çevrimdışı/yeniden bağlantı sırasında CPU örnekleri sürdü. Ayrı özel veri yolu ve geçici backlight ile güç/parlaklık 4/4 iki yapılandırmada. Bağlantı (`../build/roc-diag-001/logs/disconnect.log`) · Release (`../build/roc-diag-001/logs/release-power-fixtures.log`) · ASan/UBSan (`../build/roc-diag-001/logs/debug-power-fixtures.log`) |

Standart CTest koşusu canlı NVIDIA SMI ve iki canlı systemd zincirini çevre koşulu nedeniyle atladı. Güç profili ve parlaklık için standart koşuda atlanan iki test yukarıdaki özel fixture koşusunda çalıştırıldı. Sıcaklık sınırları 250 ms hedef, 375 ms test eşiği ve 60 s D-Bus hedef süresi olarak korundu. Saklı ROC-SEC-001 performans kayıtları tarihsel karşılaştırmadır.

### Performans

SEC kapanışındaki Release ikilisi ve ROC-DIAG-001 aynı oturumda, dönüşümlü üç tekrar, 1280 × 800, Qt Quick yazılım çizimi ve yalıtılmış IPC ile ölçüldü. Boşta CPU örneği 3 s ısınmadan sonra 7 s, yüzde bir mantıksal CPU’ya göredir. Canlı çalışma yaklaşık 20 s CPU telemetrisi. Tarihsel SEC ölçümleri ayrı referanstır. Fiziksel donanım hızlandırması **NOT TESTED**.

| Ölçüm | ROC-SEC-001 aynı oturum | ROC-DIAG-001 |
| --- | ---: | ---: |
| İlk kare medyanı ve aralığı | 327 ms (302–364) | 330 ms (300–348) |
| Boşta CPU medyanı | %0,71 | %0,71 |
| Boşta RSS medyanı | 113,15 MiB | 113,81 MiB |
| Canlı CPU örnekleri | 19/20 geçerli (20,1 s) | 19/20 geçerli (19,9 s) |
| Canlı telemetri CPU ortalaması | %0,85 | %1,06 |
| Canlı telemetri son RSS | 120,79 MiB | 119,91 MiB |
| Canlı telemetride sunulan kare | 81 | 82 |

Aynı oturum referansı görev başlangıcında kopyalanan ROC-SEC-001 Release ikilisidir. Tarihsel SEC medyanı 310 ms, boşta CPU %0,57 ve RSS 113,39 MiB olarak kaydedilmişti. İlk teşhis adayında aynı yöntemle boşta CPU medyanı %2,29, eşleştirilen SEC ikilisinde %0,57 idi. Bu gözlem üzerine özet değişikliği bildirimi ayrıntı bildiriminden ayrıldı. Son tablo değişiklik sonrası ölçümleri gösterir. Üç tekrarlı QEMU ölçümü farkın nedenini tek başına ayrıştırmaya yetmez. İlk karşılaştırma (`../build/roc-diag-001/logs/before-summary-optimization/`) · İkili özetleri (`../build/roc-diag-001/logs/performance-binary-digests.log`) SEC 1 (`../build/roc-diag-001/logs/sec-idle-1.log`) · SEC 2 (`../build/roc-diag-001/logs/sec-idle-2.log`) · SEC 3 (`../build/roc-diag-001/logs/sec-idle-3.log`) · DIAG 1 (`../build/roc-diag-001/logs/diag-idle-1.log`) · DIAG 2 (`../build/roc-diag-001/logs/diag-idle-2.log`) · DIAG 3 (`../build/roc-diag-001/logs/diag-idle-3.log`) · SEC canlı (`../build/roc-diag-001/logs/sec-live.log`) · DIAG canlı (`../build/roc-diag-001/logs/diag-live.log`)

### Değiştirilen dosyalar

- Ortak teşhis ve uygulama bağlantıları. `src/backend/system/diagnosticscenter.{h,cpp}`, `src/main.cpp`.
- Mevcut kaynaklar. `src/backend/monitor/cpumonitor.{h,cpp}`, `gpumonitor.{h,cpp}`, `rammonitor.cpp`, `linuxmetrics.h`, `devicemanagement.cpp`, `src/backend/system/linuxhardwaremetrics.cpp`.
- IPC, servis ve journal. `src/backend/system/controlclient.{h,cpp}`, `dbusservice.cpp`, `src/backend/services/servicemanager.{h,cpp}`, `src/backend/logs/journalprovider.{h,cpp}`.
- QML ve yerelleştirme. `src/qml/Main.qml`, `src/qml/pages/{DiagnosticsPage,OverviewPage}.qml`, `src/qml/pages/qmldir`, `i18n/ro-control_{en,tr,de,es}.ts`.
- Derleme ve fixture’lar. `CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/test_diagnostics.cpp`, `tests/qml/tst_diagnostics.qml`.
- Teslim belgeleri. `docs/ROC-DIAG-001-{CATALOG,RESULTS}.md` ve `docs/roc-diag-001/`.

### Görsel kanıt ve örnek rapor

Ekran görüntüleri QEMU üzerinde Qt Quick yazılım çizimi ve yalıtılmış IPC ile alındı. Örnekler uygulamadaki aynı önizlemeden kaydedildi. Kimliklerin takma adları ve dışa aktarım dosya kipleri, Python doğrulamasıyla kontrol edildi. Eser denetimi (`../build/roc-diag-001/logs/artifact-audit.log`)

- [Sistem Sağlığı, Türkçe ve açık tema](roc-diag-001/diagnostics-light-tr.png)
- [System Health, İngilizce ve koyu tema](roc-diag-001/diagnostics-dark-en.png)
- [Genel Bakış özeti](roc-diag-001/overview-dark-en.png)
- [Teşhis raporu önizlemesi](roc-diag-001/diagnostics-report-dark-en.png)
- [Anonimleştirilmiş örnek JSON](roc-diag-001/example-report.json)
- [Anonimleştirilmiş örnek Markdown](roc-diag-001/example-report.md)

## ROC-DIAG-001 kabul kararı

**PASS · Yerel yazılım, izole fixture ve QEMU’da salt okunur teşhis akışı.** **BLOCKED · Fiziksel donanım, kurulu RPM/Polkit, canlı ekosistem bağlantıları ve genel sürüm kabulü.**

## Açık riskler ve ROC-DRV-001

| Öncelik | Durum | Açık kalem |
| --- | --- | --- |
| P0 | NOT TESTED | Saha arıza enjeksiyonu yapılmadı. Yerel çalışmada P0 bulgu gözlenmedi. |
| P1 | BLOCKED | Sayısal PID ile kimlik doğrulaması ve işlem arasındaki yarış. Aynı PCI BDF, GPU indeksi, hwmon veya disk düğümü tekrar kullanımında kimlik ve fiziksel ayarın işlem güvenliği. |
| P1 | BLOCKED | Fiziksel fan güvenliği, askı/uyanma, daemon kill/stall, aygıt kaybı ve geri dönüş. Kurulu RPM, gerçek Polkit ajanı, SELinux ve systemd izolasyonu. 552 ms tarihsel sapma için kök neden ve olay döngüsünden bağımsız watchdog kanıtı açık. |
| P2 | BLOCKED | Politika uygulamasıyla kalıcılık hatasının ayrı sonucu sürüyor. Gerçek RPM/imza/metadata ve yükseltme zinciri ROC-INT-001 ve fiziksel kabulü bekliyor. |
| P2 | NOT TESTED | Fiziksel sıcaklık, SMART, batarya ve sürücü matrisi. Kernel journal kapsamı izin ve saklama penceresiyle sınırlı. Container kaynak kotası ve görünen Linux kaynaklarının bire bir eşlenmesi doğrulanmadı. |
| P3 | NOT TESTED | Uzun süreli canlı journal ve donanım hızlandırmalı performans, gerçek ekran okuyucu oturumu. |

ROC-DRV-001 için yüklenmiş modül, sürüm, imza ve hedef çekirdek kanıtlarını ayrı tut. Bekleyen çekirdekte modülün yüklenebilirliğini önce preflight, sonra laboratuvarda fiilî boot ile doğrula. Aynı PCI adresinin tekrar kullanılmasını ve D-Bus yeniden bağlantısını donanım kimliği fixture’larına ekle. Fiziksel doğrulama sonuçlarını sürücüye özel raporla ve işlemleri mevcut yetkilendirme sınırında tut.
