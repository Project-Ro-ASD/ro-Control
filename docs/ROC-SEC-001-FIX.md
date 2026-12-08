# ROC-SEC-001-FIX — Termal süreklilik ve GPU kimliği

## 1. Yönetici özeti

`SelectGpu`, Polkit kararı ve donanım envanteri beklenirken daemon olay döngüsünü serbest bırakıyor. GPU seçimi ve örnekleri NVIDIA UUID'sine bağlanıyor. Geçersiz veya önceki seçime ait sıcaklıklar fan denetimine ve HealthGuard'a iletilmiyor. Ayar kaydı başarılı olmadan çalışma zamanı seçimi değişmiyor.

Yalıtılmış ortamda 20 CTest hedefi geçti. 29 durum değiştirici giriş için 58 ret ve iptal çağrısı korundu. Servis ve oturum köprüsünün D-Bus introspection XML'leri referansla birebir eşleşti.

## 2. İncelenen Git revizyonu

- Temel revizyon `f7b9b03c5d930ccbf7e4589323c6bf3112562e75`, kaynak sürümü **1.3.5**.
- Başlangıç çalışma ağacında ROC-SEC-001-IMPL kapsamında 12 değiştirilmiş dosya vardı. Politika, paketleme, CI ve çağıran kimliği değişiklikleri korundu.
- Önceki bulguların **B1–B5** numaralandırması korunmuştur. İncelenen Git revizyonunda ve görev metninde özgün B1–B5 başlıklarının tek tek eşlemesi bulunmadığı için bu rapor numaralara yeni başlık veya bulgu atamıyor. Önceki güvenlik davranışı ret/iptal matrisi, çağıran kimliği ve üretim yetkilendiricisi testleriyle doğrulandı.

## 3. Birleştirme engelinin çözümü

`RoControlDBusAdaptor::SelectGpu` aynı `int → bool` sözleşmesini sunuyor. `RoControlDBusService::handleSelectGpu` çağıranı kaydediyor ve Qt'ye gecikmeli yanıt vereceğini bildiriyor. İlk envanter eşlemesi önbellekten alınır. Donanımdan taze envanter yalnızca Polkit onayından sonra sorgulanır. `applyGpuSelection` seçimi sonuçlandırır, `finishGpuSelection` isteği kapatır ve tek audit kaydıyla tek D-Bus sonucunu üretir.

- [`RoControlDBusAdaptor::SelectGpu`, dbusservice.cpp:442](../src/backend/system/dbusservice.cpp#L442)
- [`RoControlDBusService::handleSelectGpu`, dbusservice.cpp:711](../src/backend/system/dbusservice.cpp#L711)
- [`RoControlDBusService::applyGpuSelection` ve `finishGpuSelection`, dbusservice.cpp:825](../src/backend/system/dbusservice.cpp#L825)

## 4. Uygulanan asenkron mimari

- `PolkitAuthorizer::authorizeAsync`, D-Bus UID sorgusunu ve `CheckAuthorization` çağrısını `QDBusPendingCallWatcher` ile izler. Diğer çağıranlar aynı Polkit istek ve yanıt doğrulamasını mevcut senkron yoldan kullanır. [polkitauthorizer.cpp:96](../src/backend/system/polkitauthorizer.cpp#L96), [polkitauthorizer.cpp:116](../src/backend/system/polkitauthorizer.cpp#L116)
- Bir seçim isteği beklerken sonraki seçimler `busy` olarak tamamlanır. Envanter sorgusu kendi Qt iş parçacığı havuzunu kullanır. Bu sayede genel havuzda tek işçi olsa bile seçim sorgusu termal örnekleme işçisini tutmaz. [dbusservice.cpp:711](../src/backend/system/dbusservice.cpp#L711), [dbusservice.cpp:780](../src/backend/system/dbusservice.cpp#L780)
- 30 saniyelik monoton süre sınırı tüm isteğe uygulanır. Gönderenin benzersiz adı izlenir ve commit öncesi `NameHasOwner` ile yeniden denetlenir. Kapanışta Polkit'e iptal kimliği iletilir veya envanter işçisine iptal işareti verilir. Tamamlama yolları etkin istek ve süre kontrolünden geçer. [dbusservice.cpp:599](../src/backend/system/dbusservice.cpp#L599), [dbusservice.cpp:774](../src/backend/system/dbusservice.cpp#L774), [dbusservice.cpp:799](../src/backend/system/dbusservice.cpp#L799), [dbusservice.cpp:848](../src/backend/system/dbusservice.cpp#L848)
- D-Bus ve monitör nesneleri kendi iş parçacıklarında kalır. İşçi, sağlayıcı sorgusunu ve ayrıştırmayı yürütür. Qt watcher sonucu sahibi olan iş parçacığına teslim eder. [dbusservice.cpp:780](../src/backend/system/dbusservice.cpp#L780), [gpumonitor.cpp:548](../src/backend/monitor/gpumonitor.cpp#L548)

## 5. GPU kimliği ve telemetri modeli

- İndeks arayüz girişidir. Yetkilendirme öncesindeki indeks–UUID eşleşmesi taze envanterle karşılaştırılır. Ayrıştırıcı biçimsiz UUID'yi ve tekrarlanan UUID, indeks veya PCI adresini reddeder. [`parseInventory`, gpumonitor.cpp:252](../src/backend/monitor/gpumonitor.cpp#L252), [`GpuMonitor::selectPresentGpu`, gpumonitor.cpp:413](../src/backend/monitor/gpumonitor.cpp#L413)
- NVIDIA örneğinde kimlik ve ölçümler aynı sağlayıcı satırından gelir. Aynı UUID başka indekse taşındığında görünen indeks güncellenir. GPU kaybolduğunda başka GPU'ya sessiz geçiş yapılmaz. Seçim nesli değişmişse bekleyen örnek ve süreç listesi atılır. [`GpuMonitor::fetchSample`, gpumonitor.cpp:461](../src/backend/monitor/gpumonitor.cpp#L461), [`GpuMonitor::refreshAsync` ve `publishSample`, gpumonitor.cpp:548](../src/backend/monitor/gpumonitor.cpp#L548), [`GpuMonitor::queryGpuProcesses`, gpumonitor.cpp:918](../src/backend/monitor/gpumonitor.cpp#L918)
- Geçerli çekirdek sıcaklığı yoksa termal örnek sinyali üretilmez. Fan ve HealthGuard son geçerli girdilerini tutar. Önceden kullanılan anonim sensör sıcaklıkları, UUID'yle bağlı NVIDIA örneğine eklenmez. Tek ve belirlenebilir DRM aygıtı için sysfs yolu korunur. NVIDIA yardımcı sıcaklıkları, sağlayıcı satırının PCI aygıtına ait hwmon girdilerinden okunur. [`GpuMonitor::processRefreshResult`, gpumonitor.cpp:608](../src/backend/monitor/gpumonitor.cpp#L608), [`main`, main.cpp:1164](../src/main.cpp#L1164)
- QML aynı `selectedGpuIndex` özelliğini ve yerel monitörü kullanır. GPU envanterinde indeks, ad, UUID ve PCI adresi alanları korunur. [gpumonitor.h](../src/backend/monitor/gpumonitor.h), [MonitorPage.qml](../src/qml/pages/MonitorPage.qml#L451)

## 6. Kalıcı ayar ve audit değişiklikleri

`GpuMonitor::saveSelection`, mevcut QSettings konumunun yanında bir `.gpu-selection` dosyasına indeks ve UUID yazar. `QSaveFile` doğrudan yazma geri dönüşü kapalı olarak kullanılır. Başarısız yazımda veya atomik değiştirmede önceden commit edilmiş kayıt korunur. Belirsiz veya okunamayan mevcut seçim kaydı sıcaklık yayımını engeller ve hata günlüğüne alınır. Eski `gpu/selectedIndex` değeri ilk geçişte mevcut envantere karşı çözülen bir başlangıç ipucudur. Kaydedilmiş seçim sonraki başlangıçta UUID üzerinden çözülür. CLI de kayıt hatasında başarısız çıkış kodu verir.

Audit, doğrulanmış hedef olduğunda UUID kullanır. Başarısız sonuçlar yetki, hedef, meşguliyet, süre veya sağlayıcı hatasını ayırt eder. Ayrıntılar sabit hata metinleridir. `AuditEvent` erişim politikası iletilen eski sözleşmeyle aynıdır.

- [`GpuMonitor::GpuMonitor`, gpumonitor.cpp:297](../src/backend/monitor/gpumonitor.cpp#L297)
- [`GpuMonitor::saveSelection`, gpumonitor.cpp:440](../src/backend/monitor/gpumonitor.cpp#L440)
- [`RoControlDBusService::finishGpuSelection`, dbusservice.cpp:848](../src/backend/system/dbusservice.cpp#L848)
- [`executeCliCommand`, main.cpp:709](../src/main.cpp#L709)

## 7. Üretim/test ayrımı

`CustomChecker`, ayarlayıcısı ve servisin yetkilendirici örneğine değiştirilebilir erişimi kaldırıldı. Test hedefi açık olan derleme de gerçek D-Bus yetkilendirme yolunu kullanır. Sahte Polkit otoritesi yalnızca `test_dbus_service` alt sürecinde, testin özel sistem veriyolunda yayınlanır. Üretim yolu `RO_CONTROL_POLKIT_MOCK` değerine tepki vermez. [polkitauthorizer.h](../src/backend/system/polkitauthorizer.h), [`testProductionAuthorizer`, test_dbus_service.cpp:1209](../tests/test_dbus_service.cpp#L1209)

## 8. Değiştirilen dosyalar

| Dosyalar | Değişiklik |
| --- | --- |
| [dbusservice.cpp](../src/backend/system/dbusservice.cpp), [dbusservice.h](../src/backend/system/dbusservice.h) | Gecikmeli yanıt, süre sınırı, tek istek ve gönderen yaşam döngüsü |
| [polkitauthorizer.cpp](../src/backend/system/polkitauthorizer.cpp), [polkitauthorizer.h](../src/backend/system/polkitauthorizer.h) | Asenkron Polkit yolu ve test enjeksiyonunun kaldırılması |
| [gpumonitor.cpp](../src/backend/monitor/gpumonitor.cpp), [gpumonitor.h](../src/backend/monitor/gpumonitor.h) | Sağlayıcı kimliği, örnek nesli, atomik kayıt ve doğrulanmış sıcaklık sinyali |
| [main.cpp](../src/main.cpp) | Daemon termal girişi ve CLI kayıt hata sonucu |
| [test_dbus_service.cpp](../tests/test_dbus_service.cpp), [test_monitor.cpp](../tests/test_monitor.cpp), [tests/CMakeLists.txt](../tests/CMakeLists.txt) | Yalıtılmış sağlayıcılar, regresyon testleri ve tek başına termal zamanlama çalıştırması |
| [ADR-001-SERVICE-OWNERSHIP.md](ADR-001-SERVICE-OWNERSHIP.md) | Servis mimarisi ve GPU seçim davranışı |

Başlangıçtan gelen CI, Polkit politika şablonu, paketleme ve derleme dokümanı farkları devam ediyor. Tablo, bu düzeltmede düzenlenen kaynakları gösterir.

## 9. Önemli mimari kararlar

- Qt D-Bus gecikmeli yanıtı, aynı API üzerinde Polkit beklemesini olay döngüsünden çıkarır. Envanter işçisine yalnızca sağlayıcı girdileri ve iptal durumu geçer.
- Telemetriyi indeks yerine sağlayıcının UUID'sine bağlamak, envanter sorgusu ile sonraki termal örnek arasındaki indeks değişimlerinin yanlış aygıt verisi üretmesini önler.
- Atomik dosya commit'i ve çalışma zamanı yayımı servis iş parçacığında ardışık yürütülür. Böylece iki seçim veya geç bir iptal callback'i bu iki adımın arasına girmez. Başarı audit'i yayım sonrası yazılır.
- Ortak GPU hedefinin fan ve HealthGuard ile ilişkisi korunur. Termal eşikler, histerezis ve fan zamanlayıcısının politikası aynı kalır.

## 10. Yeni ve güncellenen testler

| Test | Doğrulanan senaryo |
| --- | --- |
| [`testMutationDenialsAcrossInterfaces`, test_dbus_service.cpp:640](../tests/test_dbus_service.cpp#L640) | Control1, legacy ve köprü üzerinden 29 giriş için 58 çağrı. Audit göndereni, QSettings, makine politikası, fan/güç durumu, sağlayıcı çağrıları ve sahte PWM yazımları denetleniyor. |
| [`testGpuSelection`, test_dbus_service.cpp:814](../tests/test_dbus_service.cpp#L814) | Yetki sırasında hedefin değiştirilmesi, geçersiz indeks, başarısız ve başarılı kayıt, audit hedefi, yeniden başlatma |
| [`testGpuTelemetryIdentity`, test_dbus_service.cpp:886](../tests/test_dbus_service.cpp#L886) | İki GPU, gecikmiş eski örnek, commit edilmiş kaydı koruyan yazım hatası, sonradan yeniden eşleme, yeniden başlatma, tekrarlanan UUID, GPU kaybı ve geçersiz sıcaklık |
| [`testGpuThermalContinuity`, test_dbus_service.cpp:983](../tests/test_dbus_service.cpp#L983) | Geciken Polkit ve envanter çağrıları sırasında GPU örnekleri ve fan RPM okumaları. Kritik uyarı, termal güvenlik modu ve sahte PWM üzerinde %100 soğutma. |
| [`testGpuSelectionLifecycle`, test_dbus_service.cpp:1098](../tests/test_dbus_service.cpp#L1098) | Eşzamanlı isteğin meşgul sonucu, istemci kopuşu, Polkit iptal çağrısı, süre aşımı ve geç olumlu yanıt sonrası tek audit |
| [`testGpuIntrospection`, test_dbus_service.cpp:1163](../tests/test_dbus_service.cpp#L1163) | Legacy `SelectGpu` argüman türleri ve Control1 varlığı |
| [Monitör testleri, test_monitor.cpp:92](../tests/test_monitor.cpp#L92) | Tek GPU ve eksik ikincil metrikler, güç/saat verileri, tek DRM aygıtı için sysfs sıcaklığı, başka bir DRM aygıtına geçişin önlenmesi |

CLI ayrıca sahte sağlayıcıyla çalıştırıldı. Başarılı seçim kalıcı UUID kaydı oluşturdu. Dizin yazma izni kaldırıldığında CLI hata verdi ve ilk kayıt aynı kaldı.

## 11. Ölçülen termal örnekleme gecikmeleri

Aşağıdaki değerler son seri CTest çalıştırmasında doğrulanmış iki ardışık sıcaklık örneği arasındaki en büyük aralıklardır. Test, GPU monitörünün desteklediği 250 ms aralığı ve fan denetleyicisinin 2 saniyelik normal aralığını kullandı.

| Aşama | En büyük örnek aralığı | Kabul sınırı |
| --- | ---: | ---: |
| İstek öncesi | 247 ms | < 375 ms |
| Polkit kararı beklenirken, 2.700 ms sahte gecikme | 266 ms | < 375 ms |
| Yeniden envanter sorgusu sırasında, 1.000 ms sahte gecikme | 257 ms | < 375 ms |

375 ms sınırı bir 250 ms zamanlayıcı aralığına, Qt kaba zamanlayıcı payına ve yalıtılmış alt süreç zamanlaması için sınırlı paya izin verir. Bir tam örnekleme aralığı kaybı bu sınırı aşar. Test, her iki bekleme sırasında normal fan zamanlayıcısının değişen RPM'yi okuduğunu ve kritik uyarının Polkit yanıtından önce güvenli fan davranışını uyguladığını doğruladı. HealthGuard GPU örnekleri gelirken uyarıları değerlendirir. Paralel CTest denemesinde istek öncesi aralık 380 ms ölçüldü. Testin eşiği korunarak CTest hedefi diğer test süreçlerinden ayrı çalıştırıldı.

## 12. Derleme ve test sonuçları

| Kontrol | Sonuç |
| --- | --- |
| `git diff --check` | PASS |
| `clang-format --dry-run --Werror`, tüm `src` ve `tests` C++ dosyaları | PASS |
| CMake Release, C++20, Qt 6.11.2, aarch64, `BUILD_TESTS=ON` | PASS |
| Tam proje derlemesi | PASS |
| D-Bus, GPU monitörü, fan ve HealthGuard hedefleri | PASS |
| Termal süreklilik, kimlik, yetkilendirme ve yaşam döngüsü regresyonları | PASS |
| Tam CTest paketi | **20/20 PASS**, yeni CTest hedefi eklenmedi |
| Son kaynak farkı incelemesi | PASS |

Önceki altı QtTest atlamasından ikisi ek koşuda doğrulandı. `powerProfilesVerifyWritesOnIsolatedBus` ve `desktopBrightnessVerifiesWritesOnIsolatedBus`, depodaki sahte PowerProfiles ve login1 süreçleriyle **PASS** oldu. `testPolkitHelperAvailability` ve `testNvidiaSmiOptionalProbe` **NOT VERIFIED**. İzole koşuda ayrıcalıklı yardımcı çalıştırılmadı ve fiziksel NVIDIA sağlayıcısı yoktu. `liveSystemdDBusSmokeTest` ve `liveProcessToServiceToLogsChain` **NOT VERIFIED**. Üretim systemd ve journald hizmetleri doğrulama ortamına bağlanmadı.

İlk entegrasyon denemesinde varsayılan özel oturum veriyolundaki systemd etkinleştirme girişimi başarısız oldu. Son çalıştırmada servis etkinleştirme dizinleri olmayan bir D-Bus yapılandırması kullanıldı. Üretim ro-Control servisi başlatılmadı ve fan yazımları yalnızca geçici sysfs dosyalarında yapıldı.

## 13. D-Bus uyumluluk kontrolü

Referans ve güncel ikililer, donanım denetleyicisi içermeyen test nesneleriyle yalıtılmış veriyolunda ayrı ayrı yayınlandı. `gdbus introspect --xml` çıktıları birebir eşleşti.

| Nesne | Sonuç | Her iki XML için SHA-256 |
| --- | --- | --- |
| Sistem servisi biçimi, legacy ve Control1 | PASS | `8d328a4d1d06adeef6f5276928d1db8bd0e7be6d1d786b043f93400aee9e3b0d` |
| Oturum köprüsü | PASS | `4de735a14aade26fa651c33163fa945bdf215133ab5a3b627cd569b4315dd9fa` |

## 14. Kabul kriterleri

| Kriter | Sonuç |
| --- | --- |
| `SelectGpu` Polkit ve donanım beklemeleri termal olay döngüsünü bloke etmiyor | PASS |
| Yetkilendirme ve envanter sorgusu sırasında termal kontrol devam ediyor | PASS |
| Eski GPU örneği yeni GPU adına işlenmiyor | PASS |
| Seçim ve telemetri boyunca GPU kimliği tutarlı | PASS |
| Yetkisiz, iptal edilen, süresi dolan veya başarısız istekler seçim uygulamıyor | PASS |
| Başarısız ayar kaydında önceki çalışma zamanı ve disk kaydı korunuyor | PASS |
| Üretim/test yetkilendirme ayrımı korunuyor | PASS |
| Mevcut termal güvenlik mekanizmaları yalıtılmış düzenekte çalışıyor | PASS |
| Önceki güvenlik testleri geçiyor | PASS |
| Yeni regresyon testleri geçiyor | PASS |
| D-Bus API sözleşmeleri korunuyor | PASS |
| Derleme ve format kontrolleri başarılı | PASS |
| Fiziksel GPU, gerçek Polkit ajanı ve kurulu üretim servisiyle uçtan uca doğrulama | NOT VERIFIED |
| Yavaş veya yanıt vermeyen dosya sisteminde commit sırasında termal gecikme | NOT VERIFIED |

## 15. Kalan riskler

- Yerel atomik dosya commit'i servis iş parçacığında çalışır. Depolamanın bloke olduğu durumlar için süre garantisi ölçülmedi. Polkit ve donanım bekleme süreleri bu kısımda yer almaz.
- Donanım son envanter doğrulamasından hemen sonra kaybolabilir. Sonraki örnek UUID kontrolüyle reddedilir. Aygıt tamamen erişilemez kaldığında fan ve HealthGuard son doğrulanmış girdiyi korur.
- Yalnızca eski indeksin mevcut olduğu ilk geçişte önceki donanımın tarihsel UUID'si bilinemez. Başarılı geçişten sonra yeniden eşleme UUID üzerinden yapılır.
- Fiziksel GPU sürücü çeşitleri ve yalnızca kimliği doğrulanamayan sensörlerden sıcaklık sağlayan kurulumlar test edilmedi. Ortak donanım hedefi ve oturum köprüsünün yetkilendirme kapsamı ADR'deki mevcut sınırlara tabidir.

## 16. Git diff --stat ve git status

Yerel izlenen farkın `git diff --stat` çıktısı. Yeni rapor izlenmeyen dosya olduğu için bu toplama dahil değildir.

```text
 .github/workflows/ci.yml                           |    2 +
 .../io.github.ProjectRoASD.rocontrol.policy.in     |    8 +-
 docs/ADR-001-SERVICE-OWNERSHIP.md                  |   16 +-
 docs/BUILD.md                                      |    4 +-
 packaging/rpm/ro-control.spec                      |    1 +
 src/backend/monitor/gpumonitor.cpp                 |  975 +++++++----------
 src/backend/monitor/gpumonitor.h                   |   23 +-
 src/backend/system/dbusservice.cpp                 |  531 +++++++---
 src/backend/system/dbusservice.h                   |  114 +-
 src/backend/system/polkitauthorizer.cpp            |  180 ++--
 src/backend/system/polkitauthorizer.h              |   50 +-
 src/main.cpp                                       |   45 +-
 tests/CMakeLists.txt                               |    3 +
 tests/test_dbus_service.cpp                        | 1104 +++++++++++++++++++-
 tests/test_monitor.cpp                             |   75 +-
 15 files changed, 2155 insertions(+), 976 deletions(-)
```

`git status --short`

```text
 M .github/workflows/ci.yml
 M data/polkit/io.github.ProjectRoASD.rocontrol.policy.in
 M docs/ADR-001-SERVICE-OWNERSHIP.md
 M docs/BUILD.md
 M packaging/rpm/ro-control.spec
 M src/backend/monitor/gpumonitor.cpp
 M src/backend/monitor/gpumonitor.h
 M src/backend/system/dbusservice.cpp
 M src/backend/system/dbusservice.h
 M src/backend/system/polkitauthorizer.cpp
 M src/backend/system/polkitauthorizer.h
 M src/main.cpp
 M tests/CMakeLists.txt
 M tests/test_dbus_service.cpp
 M tests/test_monitor.cpp
?? docs/ROC-SEC-001-FIX.md
```

## 17. Birleştirmeye hazırlık değerlendirmesi

Bildirilen Polkit ve envanter kaynaklı birleştirme engeli kaldırıldı. Yalıtılmış test paketi, kaynak kontrolleri ve D-Bus sözleşme karşılaştırması geçti. Değişiklikler incelemeye hazır ve commit edilmemiş durumda. Fiziksel donanım ve kurulu üretim servisi doğrulaması açık kalıyor.
