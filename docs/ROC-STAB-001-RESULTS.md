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
| Aday | `fix/roc-stab-001`, yerel commit'ler. Push, merge, tag, release yok. Geliştiricinin dalına yazılmadı. |

## 2. 603 ms sapmasının kök nedeni

**Durum: yeniden üretilemedi. Kök neden ölçümle kanıtlanamadı.**

Termal aralıklar 34 koşunun hiçbirinde 309 ms'yi aşmadı (bölüm 10 ve 11):
referans ve aday, Release ve ASan, seri ve paralel, kontrollü CPU yükü.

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
| `src/backend/system/controlclient.cpp` | Engelleyici çağrıda yanıtı gönderen, o anki servis sahibi değilse sonuç `ServiceUnavailable`. Denetim özeti isteğine sahip nesli denetimi. |
| `tests/test_dbus_service.cpp` | `testGpuSamplingDoesNotWaitForSupersededQuery` (olay sırası, yükten bağımsız). Bütçe aşımında zaman çizelgesi. `main`/`deadline` grupları. `testGpuTelemetryIdentity` seçimden hemen sonra 0 yerine "0 ya da yeni GPU'nun 62'si, asla eski GPU'nun 97'si" doğrular. |
| `tests/CMakeLists.txt` | İki D-Bus girdisi, ikisi de 60 s ve `RUN_SERIAL`. |
| `tools/roc-stab-matrix.sh` | Bellek/CPU sınırlı konteynerde derleme, CTest ve CPU yükü; her koşu için tam günlük ve 1 s kaynak izi. |

`testGpuTelemetryIdentity` değişikliğinin gerekçesi: eski kodda yeni seçimin
sorgusu eski 0,9 s'lik sorguyu beklediği için değer hep 0'dı. Yeni kodda doğru
değer daha erken gelebilir. ASan'da bu yarış her seferinde öyle sonuçlandı (6/6).
Testin güvenlik amacı, eski GPU örneğinin hiç yayımlanmaması, korunur ve sonraki
satırlarda (`samples.size() == 1`, değer 62) doğrulanır.

## 9. IPC ve servis eşzamanlılığı

| Senaryo | Durum |
| --- | --- |
| Eski sahibin gecikmiş yanıtı, asenkron okuma | Mevcut nesil denetimi. Regresyon testleri geçti. |
| Eski sahibin gecikmiş yanıtı, engelleyici çağrı ve denetim özeti | Düzeltildi. İki süreçli devir testi yazılmadı: **NOT TESTED**. |
| Eşzamanlı istemciler, Retry, introspection reddi, uyumsuz imza, geç başlangıç, kopuş ve yeniden bağlantı, systemd kapsamları | Mevcut testler 24/24 koşuda geçti. Yeni senaryo eklenmedi. |

## 10. Termal stres ölçümleri

Sadece termal iki senaryo, 6 CPU'ya 12 meşgul döngü, 10'ar tekrar:
referans 10/10 (en büyük 309 ms), aday 10/10 (en büyük 301 ms). Bellek baskısı
ve takas altında stres **NOT TESTED**.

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

Üç başarılı tekrar, tüm zamanlama hatalarının ortadan kalktığını göstermez.

## 12. Arayüz kazanımları

QML, i18n ve arayüz dosyalarına dokunulmadı. `git diff c47deef` yalnız bölüm 8'deki
dosyaları gösterir. Arayüz testleri (`test_theme` ve QML senaryoları) tüm
koşularda geçti.

## 13. Değiştirilen dosyalar

Bölüm 8. Yeni: `tools/roc-stab-matrix.sh`, bu rapor.

## 14. Açık riskler

| Öncelik | Risk |
| --- | --- |
| P0 | Yok. Yeni donanım yazma yolu eklenmedi. |
| P1 | 603/552 ms yeniden üretilemedi; kök nedeni kanıtlanmadı. |
| P1 | Fiziksel termal koruma, daemon stall/kill, sensör ve GPU kaybı, bayat ölçüm, fan otomatik moda dönüş, fiziksel geri okuma: **BLOCKED** (fiziksel ortam yok). |
| P1 | Seçim değişiminde yeni GPU'nun ilk örneği en kötü `250 + F` ms sonra gelir. `F` 125 ms'yi aşarsa bütçe yine aşılabilir; zaman çizelgesi bunu gösterir. |
| P2 | QML 30 s zaman aşımı yeniden üretilmedi. |
| P2 | D-Bus testinin bölünmesi bakımcı onayı ister. |
| P2 | Engelleyici çağrıda sahip devri için iki süreçli test yok. |
| P3 | Engelleyici `ControlClient` çağrıları GUI iş parçacığında; sahip denetimi bir `GetNameOwner` gidiş-dönüşü ekler. |

## 15. ROC-STAB-001 kabul kararı

| Alan | Karar |
| --- | --- |
| Debug D-Bus zaman aşımı | **PASS** (referansta 6/6 Timeout, adayda 6/6 geçti) |
| Release ve ASan/UBSan regresyonu (aday) | **PASS** (12/12) |
| Termal kabul (603 ms) | **FAIL değil, PASS değil: BLOCKED**. Sapma yeniden üretilemedi, nedeni kanıtlanmadı. |
| QML 30 s | **NOT TESTED** (yeniden üretilemedi) |
| IPC sahip devri, engelleyici yol | **NOT TESTED** |
| Fiziksel güvenlik ve üretim kabulü | **BLOCKED** |
| Genel | **BLOCKED** |

## 16. ROC-UI-006-R3'e geçiş

**Koşullu.** Yazılım tabanı bu ortamda kararlı: aday 12/12 koşuyu geçti ve
D-Bus zaman aşımı kalktı. Termal 603 ms nedeni açık olduğu için termal kabul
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
tools/roc-stab-matrix.sh summary
```

`ROC_MEMORY` (varsayılan 4 GiB) ve `ROC_CPUS` konteyneri sınırlar. Betik, boş
bellek sınır + 1 GiB'den azsa başlamaz.
