# ROC-SEC-001 — Güvenlik sertleştirmesi ve sistem güvenliği doğrulaması

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

## 1. Git durumu ve ROC-HW-001 kapanışı

| Denetim | Sonuç | Kanıt |
| --- | --- | --- |
| Başlangıç | PASS | Dal `feat/roc-sec-001-security-hardening`, HEAD `2a811dc`. İndeks boştu. Çalışma ağacında önceki güvenlik düzenlemeleri, regresyon fixture’ları ve izlenmeyen güvenlik mimarisi taslağı vardı. |
| Son bildirilen commit’ler | PASS | ROC-UI-005 `8e95486`, ROC-QA-001 `ebde096` ve ROC-HW-001 `a57d2dd`, yerel `main` geçmişinde. PR #71 birleşim kaydı `9183bb3`. Yerel `main` ve kayıtlı `origin/main` bu commit’teydi. |
| ROC-HW-001 raporu | PASS | Rapor değişiklikleri yalnızca `docs/ROC-HW-001-RESULTS.md` içeren `2a811dc` dokümantasyon commit’iyle kapanmıştı. Güvenlik dalı bu commit üzerinden zaten açılmıştı. [ROC-HW-001 sonuçları](ROC-HW-001-RESULTS.md) |
| Çalışma ağacındaki teslim | PASS | Dal ve HEAD başlangıçla aynı. Güvenlik kodu ve teslim belgeleri çalışma ağacında, indeks boş. Önceki değişiklikler korundu. Fiziksel donanım ve sürüm kabulü BLOCKED. |

Git doğrulaması yerel referanslar ve commit geçmişi üzerinden yapıldı. ROC-HW-001’in fiziksel güvenlik kabulü, dokümantasyon commit’inden bağımsız bir kabul kalemidir.

## 2. Mimari, güven sınırları ve yetki matrisi

GUI, hizmetin sistem veri yolu vekillerini oturum kullanıcısı olarak kullanır. Genel yerel telemetri ayrıcalıksızdır. `Control1` ve uyumluluk arayüzünün fan/güç yazmaları sistem hizmetinin işlem başına Polkit kontrolünden geçer. Oturum köprüsü aynı UID için durum okur. Driver Center ve sınırlı yönetim işlemleri sabit `pkexec` yardımcısını kullanır. systemd, UDisks2, logind ve OEM servisleri kendi kullanıcı/sistem kapsamlarında yetkilendirme uygular. D-Bus yöntem imzaları, mevcut Polkit eylem adları ve QML arayüzü korunmuştur. Bileşenlerin yetki, erişim ve hata envanteri ile bütün yöntemlerin eşlemesi ayrı belgede yer alır. [Güvenlik mimarisi ve yetkilendirme matrisi](ROC-SEC-001-SECURITY-ARCHITECTURE.md)

### Bulgular ve uygulanan düzeltmeler

| Bulgu | Düzeltme |
| --- | --- |
| Yardımcının ikinci kategori sorgusu eksik süreç kimliğinde yalnızca PID kullanabiliyordu. Önceki yol, çağıranın üst sürecini seçebiliyordu. | `pkexec`i çalıştıran doğrudan üst süreç kullanılır. PID, başlangıç zamanı ve `PKEXEC_UID` doğrulanmadan `pkcheck` çağrılmaz. Her alt komut mevcut kategori ve argüman izin listesinde kalır. [Polkit pkexec kaynak kodu](https://github.com/polkit-org/polkit/blob/main/src/programs/pkexec.c) |
| Gecikmeli Polkit yanıtı boyunca GPU hedefi veya sistem durumu değişebiliyordu. | Bilinen GPU envanteri, GPU seçimi, fan hedefi ve uyku durumu değişimleri bekleyen fan/güç isteklerinin hedef doğrulamasını geçersiz kılar. D-Bus fixture’ı, yetkilendirme başladıktan sonra gelen uyanma bildiriminin isteği `InvalidTarget` ile durdurduğunu sınar. |
| Eksik sınır denetimi, geçersiz ön ayar ve salt okunur fan hedeflerinde yanlış başarı riski yaratıyordu. | Fan eğrisi UTF-8 üst sınırı 16 KiB. Noktalar ve ön ayarlar doğrulanır. Salt okunur hedeflerde eğri sıfırlama, yumuşatma ve eşik değişikliği reddedilir. `NaN` ve sonsuz güç değeri reddedilir. HealthGuard CPU/GPU uyarı ve kritik eşik sırasını korur. |
| Makine politikası yolu, okuma ve yazma arasında farklı denetleniyordu. Sürücü kilidi mevcut dosya türünü doğrulamıyordu. | Fan, güç, HealthGuard ve D-Bus ortak politika yolunu çözümler. Politika deposu sembolik bağları, özel dosyaları ve 1 MiB üzerindeki dosyaları reddeder. Geçersiz dosyadan ayar yüklenmez. Yardımcı kilit yolu sahibini ve dosya türünü denetler. |
| Sayısal PID üzerinden doğrudan işlem ve fixture’dan gerçek hedefe geçiş riski vardı. | Doğrudan sinyal pidfd üzerinden gider. Eski öncelik çağrısı doğrulamalı yola yönelir. Simüle `/proc` yazma kapısını kapatır. PID 1, uygulamanın kendi PID’si ve geçersiz sinyaller reddedilir. Ayrıcalıklı geri dönüş yalnız izin hatasında değerlendirilir. |
| Daemon, GPU örneklemesinde ortak monitörün 1000 ms varsayılanıyla başlıyordu. Termal fixture 250 ms’yi ayrıca ayarlıyordu. | Daemon başlangıcı GPU monitörünü doğrudan 250 ms kesin zamanlayıcıya alır. GUI ve genel monitör varsayılanları kendi kapsamlarında korunur. |
| Olağan `SIGTERM` süreç sonlandırması C++ kapanış yoluna uğramıyordu. | Daemon sinyali güvenli bir boru üzerinden Qt olay döngüsüne iletir. Böylece bekleyen IPC işlemlerinin iptali ve fan denetleyicisinin otomatik moda geri dönüş girişimi çalışabilir. Ani güç kesintisi ve zorunlu sonlandırma için fiziksel doğrulama gerekir. |

## 3. Donanım denetimi ve sistem yaşam döngüsü

| Alan | Sonuç ve kanıt kapsamı |
| --- | --- |
| GPU fan ve güç | **PASS fixture.** Fixture’larda birincil hedef, salt okunur yetenek, bayat sıcaklık, termal kilit, sağlayıcı ve politika yazma hataları sınanır. Geçerli ölçümü olan cihazın kontrol yeteneği sağlayıcıdan ayrıca doğrulanır. Fiziksel NV-CONTROL, hwmon, PCI aygıt değişimi ve GPU güç yazması BLOCKED. |
| GPU kimliği | **PASS fixture.** Fixture’lar envanter değişimini, seçili UUID’nin kaybolmasını, geç gelen sonucu ve uyanma neslini kapsar. PCI BDF veya sayısal GPU indeksi aynı kalırken aygıt değişiminin her sağlayıcıda kesin ayırt edilmesi BLOCKED. |
| OEM, batarya, güç profili ve parlaklık | **PASS fixture.** Batarya telemetrisi, şarj sınırı onayı ve OEM sağlayıcı fixture’ları mevcut. Güç profili ve parlaklık için ayrı özel D-Bus ve sahte backlight dosyası kullanılır. Gerçek model matrisi, AC değişimi ve OEM hizmeti BLOCKED. |
| Depolama | **PASS fixture.** Kontrollü `lsblk`, SMART ve `udisksctl` fixture’ları güncel kimlik ile bağlama/çıkarma ve işlem sonrası durumu sınar. Kimlik yol, major/minor, UUID ve seri bilgisine dayanır. Cihaz düğümünün sağlayıcı isteği sırasında yeniden eşlenmesi ve fiziksel çıkarma BLOCKED. |
| GUI ve servis | **PASS fixture.** Bağlantı fixture’ları servis adı kaybını ve yeniden bağlantıyı, oturum köprüsünün yerel reddini ve GUI’nin telemetri toplamaya devam etmesini sınar. Kurulu systemd servisi, zorunlu kapatma ve fiziksel fanın kapanış sonrası modu BLOCKED. |
| Askı ve uyanma | **PASS fixture.** Yerel `handleSystemResume` kapsamına logind `PrepareForSleep` için özel veri yolu fixture’ı eklendi. Uyanma eski örnek neslini geçersiz kılar. Gerçek logind sinyali, suspend/hibernate, aygıt uyanışı ve servis izinleri BLOCKED. |
| Kullanıcı yetkisinin işlem sırasında değişmesi | **PASS fixture.** Polkit izin/red yanıtları, zaman aşımı ve bekleyen istemcinin kopması fixture kapsamındadır. Gerçek oturum değişimi, yetkinin canlı olarak geri alınması ve sağlayıcıya gönderilmiş işin sonucu BLOCKED. |

## 4. Termal zamanlama ve watchdog

- **FAIL · Eski sapma.** ROC-QA-001 paralel ASan/UBSan koşusunda yetkilendirme penceresinde 552 ms örnek aralığı kaydedildi. Test eşiği 375 ms. Tarihsel tek sapmanın kök nedeni doğrulanamadı. Qt olay döngüsü, VM zamanlaması ve sağlayıcı gecikmesi ayrıştırılamadı. [ROC-QA-001 kabul kaydı](ROC-QA-001-FINAL-ACCEPTANCE.md)
- **FAIL · Ayrı toplam zaman aşımı.** Sonraki ROC-HW-001 sürecindeki QA tabanı ASan/UBSan koşusunda D-Bus CTest hedefi 60,10 s’de kesildi. O koşunun örnek aralıkları 286/276/253 ms ile eşik içindeydi. Son başarılı satır politika göçü testiydi. Seri tekrar 56,70 s’de tamamlandı. Toplam süre olayı 552 ms sapmasını yeniden üretmedi. [ROC-HW-001 zamanlama kaydı](ROC-HW-001-RESULTS.md)
- Termal test periyodu 250 ms, ölçüm eşiği 375 ms ve D-Bus hedefinin toplam sınırı 60 s olarak korundu. Polkit ve GPU örnek toplama eşzamansızdır. Fan/HealthGuard servis içinde GUI, Sentinel ve AI sürecinden bağımsız çalışır. Birimde bağımsız bir systemd `WatchdogSec` denetimi yoktur. Aynı servis olay döngüsünün veya donanım sağlayıcısının uzun süre durması yazılımsal korumayı geciktirebilir. Geçersiz ölçüm etkin kritik kilidi kendiliğinden kaldırmaz. Son daemon derlemesinde uygulanan 250 ms hedefi, bağımsız bir sahte sağlayıcıyla gerçek daemon başlatılarak ayrıca ölçüldü.

## 5. Süreçler, servisler, paketleme ve gizlilik

- Normal süreç işlemleri oturum kullanıcısının çekirdek yetkileriyle yürütülür. Geçerli bir pidfd doğrudan sinyali aynı süreç nesnesine bağlar. `setpriority(PRIO_PROCESS, pid, ...)` ve ayrıcalıklı kabuk yardımcısı sayısal PID kullanır. Başlangıç zamanı kontrolü ile bu çağrılar arasında dar bir yarış penceresi kalır. Kontrollü çocuk süreç ve fixture ile bir önceki kimlik, çıkmış süreç, izin reddi, sinyal ve nice sonucu sınanır. [Linux setpriority sözleşmesi](https://man7.org/linux/man-pages/man2/setpriority.2.html)
- SystemdProvider sistem ve kullanıcı birimlerini ayrı veri yollarında tutar. Birim adı ve işlem türü doğrulanır, ayrıcalıklı işlem systemd’nin kendi Polkit kontrolüne gider. Servisin kabul ettiği iş ve tamamlanma sonucu ayrıdır. Canlı sistemde PCI, logind, kritik sistem birimi veya gerçek kullanıcı süreci değişikliği yapılmadı.
- Makine servisi GPU seçimini politika dizininde saklar. Önceki kurulumlarda farklı bir Qt ayar yolundaki seçimin yeni dizine aktarılması ve kurulu servis yükseltmesi BLOCKED.
- **PASS · Paket statik denetimi.** Spec genişletildi, CMake kurulumu `DESTDIR` altında yapıldı. İkili ve yardımcı 0755, Polkit/D-Bus dosyaları 0644. Sistem veri yolu sahipliği root, politika dizini `0700`, servis `UMask=0077`. Sistem birimi `NoNewPrivileges`, `PrivateTmp`, `ProtectHome`, `RestrictSUIDSGID`, `LockPersonality`, `ProtectControlGroups` ve `ProtectKernelLogs` kullanır. Canlı RPM kurulum zinciri, SELinux ve gerçek sağlayıcı uyumluluğu BLOCKED. Donanım veri yollarını tümden kapatan bir aygıt izolasyonu eklenmedi. Paket denetimi (`../build/roc-sec-001/logs/resume-package-static.log`)
- **PASS · Denetim fixture’ı.** Bellekteki 200 kaydın her biri UTC zaman, işlem, güvenli hedef etiketi, D-Bus benzersiz istemci adı ve sonuç taşır. `read-audit` olmadan kayıtlar okunamaz. Kamuya açık audit yayını yoktur. Geçersiz hedefte ham kimlik ve kalıcılık hatasında dosya yolu kayda yazılmaz. Kurulu servis ve üçüncü taraf journal içeriğinin canlı gizlilik incelemesi BLOCKED.
- Sentinel soketinde UID, sahiplik, dizin izni ve çerçeve boyutu doğrulanır. Yanıt serbest metni sistem komutu olarak yürütülmez. Gelecek işlem önerileri kullanıcı onayına, bağımsız hedef doğrulamasına ve ilgili işlem için Polkit kararına bağlıdır. Bu teslimde AI işlem yetkisi uygulanmadı.
- RO-Repo kaynak deposunun arşivlenme planı ile yerel RPM kanal kimlikleri ayrı belge konularıdır. Ro-Infrastructure üretim ve yayın kapsamındadır. Yerel ayrıştırıcı TLS, `gpgcheck` ve `repo_gpgcheck` yapılandırmasını bildirir. Paket ve metadata imza doğrulaması RO Store/DNF sınırındadır. Gerçek imza ve yayın zinciri ROC-INT-001 kapsamındadır. [Entegrasyon planı](ROC-INT-001-RO-REPO.md)

## 6. Otomatik doğrulama ve ilk başarısızlıklar

CTest hedef sayısı hedef içindeki QtTest atlamalarını içerir. Fedora 45/AArch64 üzerinde Qt 6.11.2 kullanıldı. Testler geçici XDG dizinleri, özel D-Bus ve gerektiğinde sahte sağlayıcılar kullandı. NVIDIA sorgusu ve iki canlı systemd zinciri koşullu atlanır. CTest içindeki özel güç profili ve parlaklık atlamaları ayrı fixture çalıştırmasında değerlendirilir.

| Koşu | Sonuç |
| --- | --- |
| ROC-SEC-001 başlangıç Release ve Debug | İlk koşular FAIL 28/29. DNF sürüm sorgusu başarısızdı. Önceki çalışma sırasında seri tekrarlar iki yapılandırmada PASS 29/29. Başlangıç QML dört ölçekte 39/39, Python 16/16 ve çeviri 1.447/1.447. Başlangıç günlükleri (`../build/roc-sec-001/logs/`) |
| Devralınan güvenlik ara koşuları | İlk CTest çifti FAIL 28/29. İkincil hedef fixture’ı `Unsupported` yerine `InvalidTarget` aldı. İkinci çift FAIL 28/29. Politika sembolik bağ testinin fan işlemi kalıcılık adımından önce uygunluk hatası aldı. İlk Python koşusunda kategori fixture’ı dört yanlış çıkış ve eksik günlük dosyası hatası verdi. Devralınan son seri koşular CTest 29/29 ve Python 16/16 kaydediyordu. Ara koşu günlükleri (`../build/roc-sec-001/logs/`) |
| Devam çalışmasının ilk Release derlemesi | FAIL. Korumalı ortamda ccache yazma yolu salt okunurdu. Salt okunur ccache ve yazılabilir geçici dizinle yeniden derleme tamamlandı. İlk derleme (`../build/roc-sec-001/logs/resume-build-release.log`) |
| Devam çalışmasının ilk CTest başlatması | BLOCKED. Korumalı ortam özel D-Bus Unix soketi açılmasına izin vermedi. Testler özel veri yoluna izin verilen çalıştırmada yeniden başlatıldı. İlk başlatma (`../build/roc-sec-001/logs/resumed-summary.log`) |
| Release CTest | **PASS · 29/29**, 59,66 s. D-Bus hedefi 45,34 s. GPU örnek aralıkları taban/yetki/envanter için 259/256/254 ms. Günlük (`../build/roc-sec-001/logs/completed-release-ctest.log`) |
| Debug ASan/UBSan CTest | **PASS · 29/29**, 76,33 s. D-Bus hedefi 53,40 s. GPU örnek aralıkları taban/yetki/envanter için 266/258/255 ms. ASan sızıntı denetimi ve UBSan hata kesmesi etkin. Günlük (`../build/roc-sec-001/logs/completed-debug-ctest.log`) |
| Polkit, donanım ve süreç regresyonları | **PASS** iki yapılandırmada. İzin/red, zaman aşımı, IPC kopuşu, hatalı hedef, bayat örnek, politika hatası, fan/güç/HealthGuard ve kontrollü çocuk süreç. |
| QML %100 / %125 / %150 / %200 | **PASS · 39/39** her ölçekte. QML günlükleri (`../build/roc-sec-001/logs/`) |
| Python | **PASS · 16/16**. Manifest ve yardımcı araç testleri. Python günlüğü (`../build/roc-sec-001/logs/completed-python.log`) |
| Çeviri katalogları | **PASS · 1.447/1.447** EN/TR/DE/ES etkin QML iletisi. Katalog denetimi (`../build/roc-sec-001/logs/completed-catalog-audit.log`) |
| Salt okunur yerel GPU envanteri | **PASS**. Yerel CLI bir virtio-pci aygıtını `linux.drm` sağlayıcısıyla gördü. CLI kaydı (`../build/roc-sec-001/logs/resumed-readonly-gpus.json`) |
| Staging daemon periyodu ve kapanışı | **PASS**. Özel veri yolunda sağlayıcı sorgu aralıkları 247–253 ms. Daemon `SIGTERM` sonrası 0 koduyla çıktı. Daemon fixture günlüğü (`../build/roc-sec-001/logs/completed-daemon-cadence.log`) |
| Güç profili ve parlaklık | **PASS** Release ve ASan/UBSan. İki yöntem özel veri yolunda ve geçici backlight dosyasıyla doğrulandı. Release (`../build/roc-sec-001/logs/completed-release-power-fixtures.log`) · Debug (`../build/roc-sec-001/logs/completed-debug-power-fixtures.log`) |

## 7. Performans

ROC-HW-001 ile aynı Qt Quick yazılım çizimi ve 1280 × 800 başlangıç görünümü. İlk kare süreleri Qt başlangıç kancasından `frameSwapped` sinyaline, CPU/RSS 3 s ısınma ve 7 s ölçüm penceresinden. Yüzde bir mantıksal CPU’ya göre. Geçmiş HW referansı üç dönüşümlü ölçümden, yeni SEC ölçümü ayrı zaman dilimindeki üç tekrardan alınır. Bu örneklem değişimin sebebini veya fiziksel GPU maliyetini belirlemez. [ROC-HW-001 performans tablosu](ROC-HW-001-RESULTS.md#performans-karşılaştırması)

| Ölçüm | ROC-HW-001 | ROC-SEC-001 | Fark |
| --- | ---: | ---: | ---: |
| İlk kare medyanı | 469 ms | 310 ms | -159 ms |
| İlk kare aralığı | 299–485 ms | 278–330 ms | Üç tekrar |
| Boşta CPU medyanı | %0,71 | %0,57 | -0,14 yüzde puan |
| Boşta RSS medyanı | 112,62 MiB | 113,39 MiB | +0,77 MiB |
| Canlı CPU örneği | 19 geçerli / 20 kayıt | 19 geçerli / 20 kayıt (19,8 s) | Kısa telemetri koşusu |
| Canlı telemetri ortalama CPU | %2,52 | %0,66 | -1,86 yüzde puan |
| Canlı telemetri son RSS | 119,04 MiB | 119,60 MiB | +0,56 MiB |
| Canlı telemetri sunulan kare | 82 | 81 | -1 |

- **PASS · Kontrollü CPU yükü.** İki SHA-256 işçisi sırasında GPU aralıkları taban/yetki/envanter için 273/289/260 ms ve 375 ms eşiği içinde. 600 ms sahte yetkilendirme gecikmesinde 40 ms zamanlayıcı 15 kez çalıştı. En uzun olay döngüsü aralığı 43 ms. Gerçek Polkit ajanının kullanıcı bekleme süresi NOT TESTED. Kontrollü yük günlüğü (`../build/roc-sec-001/logs/completed-thermal-under-load.log`)
- **PASS · Bağlantı sürekliliği.** Özel oturum veri yolunda servis durdu, çevrimdışı durum algılandı ve servis yeniden başladığında istemci bağlandı. GUI CPU geçmişi bu sırada örnek almaya devam etti. Yeniden bağlantı günlüğü (`../build/roc-sec-001/logs/completed-disconnect.log`)
- **PASS · GUI ölçümleri.** Üç başlangıç ölçümü ve yaklaşık 20 s telemetri koşusu tamamlandı. Performans 1 (`../build/roc-sec-001/logs/completed-perf-1.log`) · Performans 2 (`../build/roc-sec-001/logs/completed-perf-2.log`) · Performans 3 (`../build/roc-sec-001/logs/completed-perf-3.log`) · Telemetri (`../build/roc-sec-001/logs/completed-telemetry.log`)

## 8. Açık riskler ve fiziksel doğrulama

| Öncelik | Durum | Açık kalem |
| --- | --- | --- |
| P0 | NOT TESTED | Elde doğrulanmış P0 bulgu yok. Saha arıza enjeksiyonu yapılmadı. |
| P1 | BLOCKED | Sayısal PID alan ayrıcalıklı sinyal/renice ve `setpriority` için kimlik kontrolü ile uygulama arasındaki yarış. Kontrollü yeniden kullanım testi ve uygun bir kimliğe bağlı sağlayıcı yolu gerektirir. |
| P1 | BLOCKED | Aynı PCI BDF/hwmon yolu veya GPU indeksinde aygıt değişimi. Güç ve saat işlemlerindeki indeks tabanlı sağlayıcı yolu, depolama düğümünün yetki diyaloğu sırasında değişmesi ve gerçek hotplug matrisi için daha güçlü kimlik gerekir. Bir hedef kaybolduğunda daha önce fiziksel olarak uygulanmış güç/saat ayarlarının geri dönüşü de doğrulanmalıdır. |
| P1 | BLOCKED | Fiziksel soğutma, uyanma, daemon kill ve stall, aygıt yokluğu ile güvenli geri dönüş. Kurulu RPM, SELinux, gerçek Polkit ajanı ve servis izolasyonunun NV-CONTROL/OEM uyumu doğrulanmalı. Tarihsel 552 ms sapmasının kök nedeni de açık. |
| P2 | BLOCKED | Politika yazması başarısız olduğunda sonuç `ProviderError`. Uygulanmış donanım davranışı kalıcılık hatasıyla otomatik geri alınmaz. Uzun sağlayıcı çağrılarıyla aynı olay döngüsündeki termal gecikme ve toplam 60 s hedefinin marjı izlenmeli. |
| P2 | BLOCKED | Gerçek RPM imza/metadata ve yükseltme zinciri, RO Store, Sentinel daemon ve dağıtım ortamı ROC-INT-001 veya fiziksel sürüm testini bekliyor. |
| P3 | NOT TESTED | Uzun süreli journal saklama ve gürültü ölçümü, donanım hızlandırmalı başlangıç ve gerçek termal yük performansı. |

## 9. Değiştirilen dosyalar

- Servis ve paket güvenliği. `data/helpers/ro-control-helper.sh.in`, `data/systemd/ro-control.service.in`, `data/systemd/ro-control-user.service.in`, `src/main.cpp`.
- Fan, enerji ve telemetri. `src/backend/fan/fancontroller.{cpp,h}`, `src/backend/power/powercontroller.cpp`, `src/backend/monitor/gpumonitor.cpp`, `src/backend/monitor/processmonitor.cpp`.
- IPC ve politika. `src/backend/system/dbusservice.{cpp,h}`, `src/backend/system/policystore.{cpp,h}`, `src/backend/system/healthguard.cpp`.
- Regresyon. `tests/test_dbus_service.cpp`, `tests/test_health_guard.cpp`, `tests/test_processmonitor.cpp`, `packaging/tests/test_helper.py`.
- Belgeler. `docs/ARCHITECTURE.md`, `docs/ROC-INT-001-RO-REPO.md`, `docs/ROC-SEC-001-SECURITY-ARCHITECTURE.md`, `docs/ROC-SEC-001-RESULTS.md`.

## 10. Kabul kararı ve ROC-DIAG-001

**PASS · Yerel yazılım ve izole fixture kabulü.** Release ve ASan/UBSan regresyonları, QML, Python, yetki ayrımı ve kontrollü servis yaşam döngüsü doğrulandı.

**BLOCKED · Fiziksel sistem ve genel sürüm kabulü.** Açık P1 kimlik ve donanım yaşam döngüsü kalemleri ile kurulu RPM/Polkit zinciri için saha kanıtı gerekir.

ROC-DIAG-001 için sağlayıcı gecikmesini, olay döngüsü sapmasını ve ölçüm neslini ayrı sayaçlarla gözlemle. Her işlemin yetki, hedef yenileme, sağlayıcı ve kalıcılık sonuçlarını hassas girdi olmadan ilişkilendir. Fiziksel kabul tablosunda aygıt kimliği değişimi, uyanma, sensör kaybı ve daemon kapanışı için aynı zaman ekseninde ölçüm kaydı tut.
