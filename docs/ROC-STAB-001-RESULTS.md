# ROC-STAB-001 — Termal güvenlik, IPC ve test kararlılığı

Ortam: Fedora 44 konteyneri (`podman`, bellek ve CPU sınırlı), 16 çekirdekli
Linux ana makine, 15 GB RAM. Release ve Debug ASan/UBSan derlemeleri. Geliştiricinin
`build/roc-ui-006-r2/` günlükleri bu ortamda yoktur. Kanıt bu görevin kendi
koşularından gelir.

## 1. Git durumu

| | Değer |
| --- | --- |
| Başlangıç | `origin/feat/roc-ui-006-consistency-service-cleanup` ucu `c47deef`. R2 değişiklikleri `08dc154` olarak commit edilmiş. Görevdeki `b90e350` bu dalın atasıdır. |
| Referans | `b90e350` (R1), ayrı worktree ve ayrı derleme dizinleri. |
| Aday | `fix/roc-stab-001`: `b6b75de`, `1148446` (uzak dala gönderildi, PR yok), `644f99c` ve rapor güncellemesi (yerel). Merge, tag, release yok. Geliştiricinin dalına yazılmadı. |

## 2. 603 ms sapmasının kök nedeni

**Durum: yeniden üretilemedi. Kök neden ölçümle kanıtlanamadı.**

Termal aralıklar 34 koşunun hiçbirinde 309 ms'yi aşmadı (bölüm 10 ve 11):
referans ve aday, Release ve ASan, seri ve paralel, kontrollü CPU yükü. Bellek
baskısı ve takas altında da (bölüm 10) en büyük aralık 302 ms kaldı.

**Yeni kanıt (bölüm 10):** CPU kapasitesinin üstünde yük (ASan, 6 CPU'ya 6 meşgul
döngü ve takas) altında aday bir koşuda **500 ms** ölçtü ve 375 ms bütçesini aştı.
Zaman çizelgesi:

```
2991 ms publish
3143 ms tick → submit → worker_start   (zamanlayıcı ve havuz beklemesi yok)
3392 ms tick → deferred                (sorgu sürüyor)
3471 ms worker_end                     (sorgu 327 ms sürdü; normalde 60–100 ms)
3491 ms publish                        → aralık 500 ms
```

Gecikme zamanlamadan ya da kuyruktan değil, sorgu komutunun kendisinin yük
altında yavaşlamasından gelir. Aralık yaklaşık `250 + sorgu süresi` olur.
603 ms, yaklaşık 350 ms süren bir sorguyla aritmetik olarak uyumludur. Bu,
geliştiricinin koşusunda sorgunun bu kadar yavaşladığını **kanıtlamaz**, ama
bütçenin hangi koşulda aşıldığını bu ortamda ilk kez gösterir.

Koddan belirlenen ve düzeltilen üç zamanlama zayıflığı:

1. Sorgu sürerken gelen timer turu yok sayılıyordu. Sorgu 250 ms'yi aşarsa aralık
   `500 ms + gecikme` olur.
2. GPU seçimi değişince yeni sorgu, önceki seçimin sorgusu bitip atılana kadar
   başlamıyordu. En kötü aralık `250 + 2F` ms (`F` sorgu süresi).
3. Termal sorgular Qt'nin genel iş havuzunu diğer izleyicilerle paylaşıyordu.

2. mekanizma yetkilendirme penceresinin sonuna (`SelectGpu` seçimi uygular) düşer.
`F ≈ 150–175 ms` olduğunda 552 ve 603 ms ile aritmetik olarak uyumludur. Bu
ortamda `F` 7–10 ms (Release) ölçüldü. 150 ms'lik sorgu süresini üreten koşul
(geliştiricinin makinesi, QEMU, takas veya başka yük) burada yeniden kurulamadı.
Bu yüzden 603 ms'nin bu mekanizmadan geldiği **kanıtlanmış değildir**.

Mekanizmanın varlığı ise ölçüldü. Yeni test, 0,8 s süren sorgularla seçimi bir
sorgu sürerken yapar. Aday zaman çizelgesinde yeni nesil sorgu seçim anında
başlar, eski sonuç atılır. Örnek koşu: seçim 1575 ms'de, eski sorgu 2386 ms'de
atıldı, yeni örnek 2396 ms'de yayımlandı. Eski kodda yeni sorgu 2386 ms'de
başlayabilirdi.

Bir sonraki ihlalde kanıt kendiliğinden toplanır: bütçe aşılırsa test, monotonic
zaman çizelgesini (`tick`, `deferred`, `submit`, `worker_start`, `worker_end`,
`publish`, `discard`) yazdırır.

## 3. Tarihsel 552 ms ile ilişki

- İkisi de yetkilendirme penceresinde, yüklü koşuda, 375 ms bütçesiyle görüldü.
  Seri tekrarları 266 ve 269 ms.
- `d0bf3fe` (ROC-AI-001) ile `c47deef` (R2 ucu) arasında termal yolun dosyaları
  değişmedi: `gpumonitor`, `fancontroller`, `healthguard`, `polkit*`,
  `dbusservice`, `powercontroller`, `test_dbus_service.cpp`, `tests/CMakeLists.txt`.
- Sonuç: 603 ms bir R1/R2 kod gerilemesi değildir. Aynı, önceden var olan
  zamanlama sorunu olması olasıdır. Bu ölçümle doğrulanmadı.

## 4. Release başarısızlığı

Geliştiricideki tek başarısızlık 603 ms termal ihlaliydi. Burada referans ve aday
Release koşuları 6/6 geçti, ihlal görülmedi.

## 5. Debug D-Bus 60 s zaman aşımı

**Durum: yeniden üretildi, neden kanıtlandı, düzeltildi.**

| | Referans `b90e350` | Aday |
| --- | --- | --- |
| ASan seri (3) | 3/3 **Timeout** (60,04–60,06 s) | 3/3 geçti: 32,7–34,3 s + 31,6 s |
| ASan paralel `-j4` (3) | 3/3 **Timeout** (60,05–60,06 s) | 3/3 geçti: 34,6–36,2 s + 31,6 s |
| Release seri / paralel | 50,2–51,1 s | 20,5–21,2 s + 31,4–31,5 s |

Neden: `testGpuSelectionLifecycle`, üretimdeki 30 s seçim son tarihini doğrulamak
için Polkit yanıtını bilerek 30,8 s geciktirir ve yaklaşık 32 s bekler. ASan
altında diğer 21 senaryo 33–36 s sürer. Toplam her koşuda 60 s'yi aşar. Zaman
aşımı paralellikten bağımsızdır (seri koşuda da oluyor).

Düzeltme: bu senaryo ayrı CTest girdisi `test_dbus_service_deadline` olarak
koşar. İki girdinin de sınırı 60 s ve `RUN_SERIAL`. Hiçbir sınır artırılmadı.
Ancak D-Bus ikilisinin toplamı artık tek bir 60 s içinde ölçülmüyor. Bu planlama
değişikliği bakımcı onayı ister.

## 6. QML 30 s zaman aşımı

**Durum: yeniden üretilemedi.** `test_theme` tüm koşularda 1,9–4,9 s
(ASan `-j4` dahil). Kök neden açık.

Ek koşular (ASan):

| Koşul | `test_theme` | `test_driver_page` | `test_gui_instance` | Sonuç |
| --- | --- | --- | --- | --- |
| QML testleri, 6 meşgul döngü + takas baskısı, ×3 | 9,2–11,2 s | 6,2–6,3 s | 1,6–2,4 s | 3/3 geçti |
| Tüm paket `-j6` + takas baskısı, ×3 | 4,1–4,4 s | 2,0–2,1 s | 1,0–1,1 s | 32/32 ×3 |

En kötü koşulda bile 30 s sınırının üçte birinin altında.

## 7. Referans ve aday karşılaştırması

| Koşu | Referans | Aday |
| --- | --- | --- |
| Release seri ×3 | 30/30 ×3 | 31/31 ×3 |
| Release `-j6` ×3 | 30/30 ×3 | 31/31 ×3 |
| ASan/UBSan seri ×3 | 29/30 ×3 (D-Bus Timeout) | 31/31 ×3 |
| ASan/UBSan `-j4` ×3 | 29/30 ×3 (D-Bus Timeout) | 31/31 ×3 |
| Termal aralık, en büyük (taban/yetki/envanter/profil) | 276 ms | 275 ms |
| CPU yükü (12 meşgul döngü, 6 CPU) ×10 | 10/10, en büyük 309 ms | 10/10, en büyük 301 ms |

Aday sayısı 31: yeni `test_dbus_service_deadline` girdisi.

## 8. Uygulanan düzeltmeler

| Dosya | Değişiklik |
| --- | --- |
| `src/backend/monitor/gpumonitor.{h,cpp}` | Sorgu sürerken gelen tur bekletilir, sorgu yayımlanınca sonraki hemen başlar. Seçim, resume ve senkron yenileme eski sorgunun yuvasını bırakır. Eski sonuç yayımlanmaz, sayılır. Termal sorgular iki işçili ayrı havuzda. 128 kayıtlık monotonic zaman çizelgesi. `deferredTicks` ve `discardedSamples` sayaçları. |
| `src/backend/system/diagnosticscenter.cpp` | Yeni sayaçlar tanılama kanıtına okunur. |
| `src/backend/system/controlclient.cpp` | Engelleyici çağrıda servis sahibi çağrıdan önce ve sonra karşılaştırılır; değiştiyse sonuç `ServiceUnavailable`. Denetim özeti isteğine sahip nesli denetimi. |
| `tests/test_control_owner_handover.cpp` | Yeni. Özel bir D-Bus üzerinde gerçek sahip süreçleriyle devir testi (bölüm 9). |
| `tests/test_dbus_service.cpp` | `testGpuSamplingDoesNotWaitForSupersededQuery` (olay sırası, yükten bağımsız). Bütçe aşımında zaman çizelgesi. `main`/`deadline` grupları. `testGpuTelemetryIdentity` seçimden hemen sonra 0 yerine "0 ya da yeni GPU'nun 62'si, asla eski GPU'nun 97'si" doğrular. |
| `tests/CMakeLists.txt` | İki D-Bus girdisi, ikisi de 60 s ve `RUN_SERIAL`. |
| `tools/roc-stab-matrix.sh` | Bellek/CPU sınırlı konteynerde derleme, CTest, CPU yükü ve bellek baskısı (`memstress`); her koşu için tam günlük, 1 s kaynak izi ve konteynerin bellek PSI izi. |

**`644f99c` ile düzeltilen gerileme:** `b6b75de`'deki ilk sürüm, sahibi
`reply.service()` ile karşılaştırıyordu. Qt engelleyici yanıtta göndereni
bildirmez (alan boş gelir; ayrı bir deneyle doğrulandı). Bu yüzden bağlantıyı
yöneten istemcide **her** engelleyici çağrı reddediliyordu. Uygulama açılışta
`probeConnection()` çağırdığı için (`src/main.cpp:325`) fan, güç ve denetim
kaydı işlemlerinin tümü "Control1 owner changed" hatası verirdi. Mevcut testler
bunu yakalamadı, çünkü D-Bus testleri istemci bağlantısını yönetmiyor. Yeni devir
testi hatayı yakaladı ve düzeltme sonrası geçti. `b6b75de` ve `1148446` uzak dala
gönderilmişti; `644f99c` henüz gönderilmedi.

`testGpuTelemetryIdentity` değişikliğinin gerekçesi: eski kodda yeni seçimin
sorgusu eski 0,9 s'lik sorguyu beklediği için değer hep 0'dı. Yeni kodda doğru
değer daha erken gelebilir. ASan'da bu yarış her seferinde öyle sonuçlandı (6/6).
Testin güvenlik amacı, eski GPU örneğinin hiç yayımlanmaması, korunur ve sonraki
satırlarda (`samples.size() == 1`, değer 62) doğrulanır.

## 9. IPC ve servis eşzamanlılığı

| Senaryo | Durum |
| --- | --- |
| Eski sahibin gecikmiş yanıtı, asenkron okuma | Mevcut nesil denetimi. Regresyon testleri geçti. |
| Eski sahibin gecikmiş yanıtı, engelleyici çağrı ve denetim özeti | **PASS.** `test_control_owner_handover` (aşağıda). |
| Eski sahibin gecikmiş yanıtı, önbellekli asenkron okuma | **PASS.** Aynı test. |
| Eşzamanlı istemciler, Retry, introspection reddi, uyumsuz imza, geç başlangıç, kopuş ve yeniden bağlantı, systemd kapsamları | Mevcut testler 24/24 koşuda geçti. Yeni senaryo eklenmedi. |

`test_control_owner_handover`: özel bir `dbus-daemon` üzerinde sahip A adı
tutar, sahip B ad kuyruğunda bekler. A ilk isteği alınca adı bırakır, B'nin adı
aldığını görünce yanıt verir. Böylece istemci yanıtı her zaman sahip değiştikten
sonra alır. Üç senaryo: engelleyici çağrı, önbellekli asenkron okuma, denetim
özeti. Her birinde A'nın geç yanıtı reddedilmeli, sonraki istek B'ye ulaşmalı.

| Yapı | Sonuç |
| --- | --- |
| Aday, Release ×20 | 20/20 |
| Aday, ASan/UBSan ×10 | 10/10 |
| Referans `b90e350`, Release ×5 | 5/5 **FAIL**: engelleyici çağrı ve denetim özeti A'nın bayat yanıtını `ok` döndürür. Önbellekli okuma zaten korumalıydı. |
| `b6b75de` ilk koruma | **FAIL**: bayat yanıtı reddeder ama B'ye giden normal çağrıyı da reddeder (yukarıdaki gerileme). |

## 10. Termal stres ölçümleri

Sadece termal iki senaryo, 6 CPU'ya 12 meşgul döngü, 10'ar tekrar:
referans 10/10 (en büyük 309 ms), aday 10/10 (en büyük 301 ms).

Bellek baskısı: konteynerin içinde sıkıştırılamaz veri tutan ve sayfalarını
sürekli dokunan bir süreç, konteynerin RAM sınırının üstünde çalışır; fazlası
takasa (zram) düşer. Takassız sınırda baskı oluşmadı: programların kod sayfaları
konteynere yazılmıyor. Bu yüzden takaslı yapılandırma kullanıldı. Ana makinede
boş bellek hiçbir koşuda 7,2 GB'ın altına inmedi.

| Koşul | Yapı | Referans | Aday |
| --- | --- | --- | --- |
| 1 GB RAM + 2 GB takas, 2000 MiB tutucu, ×5 (konteyner PSI %31–55) | Release | 5/5, en büyük 264 ms | 5/5, en büyük 265 ms |
| Aynısı + 6 meşgul döngü, ×3 | Release | 3/3, en büyük 302 ms | 3/3, en büyük 283 ms |
| 2 GB RAM + 2 GB takas, 2500 MiB tutucu + 6 meşgul döngü, 6 CPU, ×3 | ASan | — | **0/3**: ana D-Bus grubu 3/3 60 s **Timeout**; bir koşuda **500 ms** termal ihlal |
| Yalnız 6 meşgul döngü, ×2 | ASan | — | 1/2 (aşağıdaki fan ret hatası), en büyük 305 ms |
| Yalnız takas baskısı, ×2 | ASan | — | 0/2 (aynı fan ret hatası), en büyük 291 ms |

Ağır yük altındaki ikinci hata: `testDefensiveInputValidationAuditCoverageAndResumeLifecycle`,
`SetFanMode` için `ProviderError` yerine `ServiceUnavailable` alır. Mesaj:
"GPU temperature unavailable for the fan control target." Her örnek gönderildiği
andan itibaren 375 ms (1,5 × 250 ms) geçerlidir. Yayın aralığı bunu aşınca fan
denetimi sıcaklığı yok sayar ve güvenlik gereği isteği reddeder. Yani bu ayrı bir
kusur değil, aynı 375 ms aşımının belirtisidir. Adaya özgü değildir:

| Yalnız bu test, ASan | Referans | Aday |
| --- | --- | --- |
| 6 CPU, 6 meşgul döngü, ×12 | 12/12 | 12/12 |
| 4 CPU, 6 meşgul döngü (CPU kapasitesinin üstünde), ×10 | 0/10 | 0/10 |

## 11. Tam regresyon koşuları

Aday (son hali), 12 koşu, 12/12 başarılı:

| Koşu | Sonuç | Termal en büyük |
| --- | --- | --- |
| Release seri ×3 | 31/31 ×3 | 265 ms |
| Release `-j6` ×3 | 31/31 ×3 | 268 ms |
| ASan/UBSan seri ×3 | 31/31 ×3 | 269 ms |
| ASan/UBSan `-j4` ×3 | 31/31 ×3 | 275 ms |

Kaynak izi: aday koşularında en düşük boş bellek 6,0 GB, bellek PSI en çok
%1,8. Bellek baskısı oluşmadı.

Bu kapsamda koşulan CTest girdileri arasında QML (`test_theme`), DriverPage,
servisler ve mimari testleri vardır. Dört ekran ölçeğinde ayrı QML koşusu, Python
paketleme testleri (`run-packaging-tests.py`) ve yerelleştirme kapsamı ayrıca
koşulmadı: **NOT TESTED**. Bu görev QML ve i18n dosyalarını değiştirmedi.

Sahip denetimi düzeltmesinden (`644f99c`) sonra yeniden koşulan matris, 32 CTest
girdisi (yeni `test_control_owner_handover` dahil), 12/12 başarılı:

| Koşu | Sonuç | Termal en büyük |
| --- | --- | --- |
| Release seri ×3 | 32/32 ×3 | 257 ms |
| Release `-j6` ×3 | 32/32 ×3 | 265 ms |
| ASan/UBSan seri ×3 | 32/32 ×3 | 281 ms |
| ASan/UBSan `-j6` + takas baskısı ×3 | 32/32 ×3 | 276 ms |

Üç başarılı tekrar, tüm zamanlama hatalarının ortadan kalktığını göstermez.

## 12. Arayüz kazanımları

QML, i18n ve arayüz dosyalarına dokunulmadı. `git diff c47deef` yalnız bölüm 8'deki
dosyaları gösterir. Arayüz testleri (`test_theme` ve QML senaryoları) tüm
koşularda geçti.

## 13. Değiştirilen dosyalar

Bölüm 8. Yeni: `tests/test_control_owner_handover.cpp`, `tools/roc-stab-matrix.sh`, bu rapor.

## 14. Açık riskler

| Öncelik | Risk |
| --- | --- |
| P0 | Yok. Yeni donanım yazma yolu eklenmedi. |
| P1 | 603/552 ms aynen yeniden üretilemedi. CPU kapasitesinin üstünde yük altında 500 ms ölçüldü; neden sorgu komutunun yavaşlaması (bölüm 2). Geliştiricinin koşusundaki nedenin aynı olduğu kanıtlanmadı. |
| P1 | Gerçek `nvidia-smi` sorgusu, sahte betikten çok daha yavaş olabilir (sürücüye ve GPU'nun güç durumuna bağlı). Sorgu ~125 ms'den uzun sürerse aralık 375 ms'yi aşar ve fan denetimi sıcaklığı geçici olarak "yok" sayar. Fiziksel donanımda ölçülmedi: **BLOCKED**. |
| P2 | CPU kapasitesinin üstünde ASan yükünde ana D-Bus grubu 60 s'yi aşar ve fan reddi testi başarısız olur. Referansta da aynı (bölüm 10). Test ortamının sınırıdır; sınırlar artırılmadı. |
| P1 | Fiziksel termal koruma, daemon stall/kill, sensör ve GPU kaybı, bayat ölçüm, fan otomatik moda dönüş, fiziksel geri okuma: **BLOCKED** (fiziksel ortam yok). |
| P1 | Seçim değişiminde yeni GPU'nun ilk örneği en kötü `250 + F` ms sonra gelir. `F` 125 ms'yi aşarsa bütçe yine aşılabilir; zaman çizelgesi bunu gösterir. |
| P2 | QML 30 s zaman aşımı, ağır yük ve takas altında da yeniden üretilmedi (en kötü 11,2 s). |
| P2 | D-Bus testinin bölünmesi bakımcı onayı ister. |
| P3 | Engelleyici `ControlClient` çağrıları GUI iş parçacığında; sahip denetimi iki `GetNameOwner` gidiş-dönüşü ekler (yalnız değiştirme işlemlerinde). |

## 15. ROC-STAB-001 kabul kararı

| Alan | Karar |
| --- | --- |
| Debug D-Bus zaman aşımı | **PASS** (referansta 6/6 Timeout, adayda 6/6 geçti) |
| Release ve ASan/UBSan regresyonu (aday) | **PASS** (12/12, `644f99c` sonrası yeniden) |
| Termal kabul (603 ms) | **BLOCKED**. 603 ms aynen üretilemedi. Bütçe yalnızca CPU kapasitesinin üstünde yük altında aşıldı (500 ms, referansla aynı davranış). Gerçek `nvidia-smi` süresi ölçülmeden kabul verilmez. |
| QML 30 s | **PASS bu ortamda** (ağır yük ve takas dahil; en kötü 11,2 s). Geliştiricideki hata yeniden üretilemedi. |
| IPC sahip devri | **PASS** (iki süreçli test; referans FAIL). |
| Bellek baskısı altında termal | **PASS** (Release; ASan'da CPU aşırı yükü ile birlikte FAIL, referansla aynı) |
| Fiziksel güvenlik ve üretim kabulü | **BLOCKED** |
| Genel | **BLOCKED** |

## 16. ROC-UI-006-R3'e geçiş

**Koşullu.** Yazılım tabanı bu ortamda kararlı: aday 12/12 koşuyu geçti,
D-Bus zaman aşımı kalktı ve sahip devri iki süreçli testle doğrulandı. `644f99c`
gönderilmeden dal uygulamada kullanılmamalı (bölüm 8'deki gerileme). Termal 603 ms nedeni açık olduğu için termal kabul
verilmez. R3 arayüz işi, termal kod yoluna dokunmadan ilerleyebilir. Geliştirici
makinesinde aynı matrisin koşulması önerilir: ihlal tekrar olursa zaman
çizelgesi kök nedeni gösterecektir.

## Koşu komutları

```sh
tools/roc-stab-matrix.sh build release 2
tools/roc-stab-matrix.sh build asan 2
tools/roc-stab-matrix.sh ctest release 3 1
tools/roc-stab-matrix.sh ctest release 3 6
tools/roc-stab-matrix.sh ctest asan 3 1
tools/roc-stab-matrix.sh ctest asan 3 4
ROC_MEMORY=1g ROC_MEMORY_SWAP=3g tools/roc-stab-matrix.sh memstress release 5 2000 '^test_dbus_service$'
ROC_BUSY=6 ROC_MEMORY=2g ROC_MEMORY_SWAP=4g tools/roc-stab-matrix.sh memstress asan 3 2500 '^test_dbus_service'
ROC_JOBS=6 ROC_MEMORY=4g ROC_MEMORY_SWAP=6g tools/roc-stab-matrix.sh memstress asan 3 1500
tools/roc-stab-matrix.sh summary
```

`ROC_MEMORY` (varsayılan 4 GiB), `ROC_MEMORY_SWAP` (varsayılan takassız) ve
`ROC_CPUS` konteyneri sınırlar. `memstress` için `ROC_BUSY` meşgul döngü,
`ROC_JOBS` CTest paralelliği ekler. Betik, boş
bellek sınır + 1 GiB'den azsa başlamaz.
