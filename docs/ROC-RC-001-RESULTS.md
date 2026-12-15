# ROC-RC-001 teknik sonuç raporu

**Genel yayın BLOCKED.** Fiziksel bağımsız termal koruma P0 açık. Üretim Ro-ASD imajı ve önceki tam üründen salt okunur önizlemeye fiziksel geçiş kabulü açık. 375 ms fixture sınırını aşan tarihsel uzun koşu başarısızlıkları açık.

## Birleşik kapanış adayı

Kaynak `d0ebf74b38ac8eaa1f802d722bbf62bc90eb841d`, ağaç `484d489b59b50fc60ecf85469fa0faa78d12d739`. Başlangıçta dal `feat/roc-rc-001-release-readiness` HEAD `46d826f` ve çalışma ağacı/indeks temizdi. Bu başlangıç commit’i yalnız RC belgeleri içeriyordu. 4296b66 → 28e5e88 → 7d936eb → d26e575 soy zinciri, ikili SHA-256 değerleri, R3 kaynak farkı ve önceki RPM `%check` makbuzları yerel artefaktlarla eşleşti. Önceki FAIL koşuları yeniden etiketlenmedi.

| Son aday kanıtı | Sonuç |
| --- | --- |
| Release CTest | **PASS**, 32/32, 72,96 s |
| Debug ASan/UBSan ve LeakSanitizer | **PASS**, 32/32, 87,77 s. `detect_leaks=1`, `abort_on_error=1`, `halt_on_error=1`. |
| QML / DriverPage / CoolingDialogs | **PASS**, dört ölçekte 59/59 ve 10/10, her yapılandırmada CoolingDialogs 7/7. |
| Control1 sahip devri, eski yanıt, kritik termal bildirim | **PASS**, yerel fixture kapsamı. |
| GameMode, uygulama profili, Sentinel IPC 1.1 | **PASS**, yerel fixture kapsamı. |
| Python paketleme | **PASS**, 16/16. |
| EN/TR/DE/ES QML katalogları | **PASS**, dil başına 1.752 etkin anahtar. |
| Kısa termal yük matrisi | **PASS**, 12/12. En yüksek 287 ms, sınırlı cgroup Debug envanter senaryosu. |
| Son aday 30 dakika | **FAIL**, 451/480/780/1.088 ms. Daemon izi 7.195/7.195, taşma 0. |
| Fedora 44/45 AArch64 RPM üretimi | **PASS**, tam `%check` iki hedefte 32/32 ve Python 16/16. Önizleme paketi snapshot ve negatif CLI kontrollerini geçti. |
| Fedora 44/45 AArch64 tam paket yaşam döngüsü | **PASS**, izole konteynerlerde kurulum, yükseltme, geri alma, kaldırma ve özel IPC. Ro-ASD üretim imajı **BLOCKED**. |
| Fedora 44/45 AArch64 salt okunur önizleme | **PASS**, temiz konteyner kurulumu, telemetri ve negatif Control1/legacy/CLI. Üretim imajı ve eski kontrol paketinden fiziksel geçiş **BLOCKED**. |
| P0 bağımsız fiziksel koruma | **BLOCKED**, fiziksel matris ve harici ölçüm gerekli. |
| Genel yayın | **BLOCKED**. |

| Aday ikili | SHA-256 |
| --- | --- |
| Release | `1d3e5ed227a1f87494fdae545939a1af339e481bbbe51e325bb8a4c71ce08701` |
| Debug ASan/UBSan | `1fc65e15752f866d1b1a539ee2ae06431ed5dcf8b492fc6ca3224966860e701e` |

Yeni günlükler ve SHA-256 manifestleri `build/roc-rc-001/closure/` altında. Önceki `run-01`, `soak-01` ve `rpm` ayrı duruyor. İlk korumalı derlemede sistem ccache yolu salt okunurdu. Yazılabilir geçici ccache ile derleme sürdü. Korumalı görsel denemede yerel Qt soketi engellendi. Özel veri dizinleriyle izinli gerçek Qt sürecinde eşlenmiş çekimler tamamlandı.

Global başlık ve 52 dp kabuk yüksekliği kaldırıldı. Yerel bağlantı kontrolleri taşıma ve kritik bildirim sözleşmelerine dokunmadan ilgili rotalara yerleşti. System Health kartları yoğunlaştırıldı, Cooling profil seçimi düzenlendi, Power sorguları kapsamına göre adlandırıldı, Local AI donanım alanları ve toolbar ayrıldı. Almanca Ro-Store durum metni kontrollü durum kodundan yerelleştirildi. Ürün ikilisi `build/ro-control`, önizleme `build/roc-rc-001/preview/src/preview/ro-control-preview`.

- [Final Performance Comparison](roc-rc-001/FINAL-PERFORMANCE-COMPARISON.md)
- [UI Visual Before/After Comparison](roc-rc-001/UI-VISUAL-BEFORE-AFTER.md)
- [Button & Action Layout Inventory](roc-rc-001/BUTTON-AND-ACTION-INVENTORY.md)
- [Localization Quality Report](roc-rc-001/LOCALIZATION-QUALITY-REPORT.md)
- [Final Release Handoff Checklist](roc-rc-001/FINAL-RELEASE-HANDOFF-CHECKLIST.md)

## Önceki RC makbuzları

## Kaynak ve ikili bütünlüğü

Yerel RC dalı feat/roc-rc-001-release-readiness. Teslim alındığında HEAD d26e575719fca61bc69b318f1fcf159fb0acfa00, indeks ve çalışma ağacı temizdi. R3 Antigravity oturumunda bu commit ile kaydedilmişti. Zincir 4296b66 → 28e5e88 → 7d936eb → d26e575. R3’ün çalışma ağacından kaydedilen src fark özeti ile R2–R3 commit farkının src SHA-256 değeri aynı. Aşağıdaki aday regresyonları d26e575 kaynak ağacı 29f22f33ae6ee9b42589f7f9f2898d0b03191dc9 üzerinde çalıştı. Bu teslimde uygulama kaynağı değişmedi.

| Kaynak / ikili | SHA-256 |
| --- | --- |
| R4, kaynaktan yeniden derlenen yerel Release | 533b820b43c08e3520265cb7aeada71268271b6627de2310f237970e0d7e0df5 |
| PERF-001 Release | a5d6edfc912135857ff412d940a4a30c10d86ea01ac0007d8652cb65ab71f955 |
| R2 Release | 7e7da9cb78a5665e076a4bfbeab809da0fd67f361cb8c1db0962b453582ce66b |
| R3 src farkı | 57224e4e1e8a3aaf3aacb64ccecd3657178c9c228f2fa7a7c5a7da7461197ee4 |
| d26e575 Release | cd943cff4369c2d8f2cfc81534f0936f15afe1ade11d628bb8ea6c238d16b29a |
| d26e575 Debug ASan/UBSan | a6ccf64d656ae1fa7dd3074680f3617c2ac318d21558aaacb7f4176179bf1d90 |

R3 geçmiş makbuzları build/roc-perf-001-r3/final ve R2 geçmiş makbuzları build/roc-perf-001-r2/final altında. RC makbuzları build/roc-rc-001/run-01 altında, source.txt ve binaries.sha256 test kaynak ve ikili kimliğini bağlar. İlk sandbox denemesi özel soket bağlamayı engelledi. Regresyonlar onaylı özel D-Bus ve ayrı XDG dizinleriyle tamamlandı.

## RC regresyonları

| Test | Sonuç |
| --- | --- |
| Release CTest | **PASS** 32/32, 73,07 s |
| Debug ASan/UBSan ve leak detection | **PASS** 32/32, 89,57 s. detect_leaks=1, abort_on_error=1, halt_on_error=1. |
| QML ve DriverPage | **PASS**. Her yapı ve 1×, 1,25×, 1,5×, 2× için 59/59 ve 10/10. |
| CoolingDialogs | **PASS**. Her yapıda 7/7. |
| Control1 sahip devri, eski IPC, uygulama profili ve GameMode | **PASS**, özel D-Bus fixture. |
| Canlı güç sağlayıcısı okuması | **PASS**, TuneD PPD iki D-Bus arabiriminde balanced. GameMode oturum servis sahibi yok, canlı oyun kabulü **BLOCKED**. |
| Sentinel | **PASS**, IPC 1.1 fixture. Canlı eklenti ve inference **BLOCKED**. |
| Python ve kataloglar | **PASS** 16/16, EN/TR/DE/ES katalog başına 1.739/1.739. |
| Termal yük | **PASS** 12/12, maksimum 285 ms. 375 ms sınırı, 250 ms hedef, D-Bus 60 s ve QML 30 s korunuyor. |
| RC 30 dakika | **FAIL**, daemon 422 ve 381 ms. GUI 635,11 ms, dört daemon nesli istemcide gözlenmedi, altı bayat örnek. |
| Tarihsel 30 dakika R3 | **FAIL**, GUI 2.918,07 ms ve daemon 601/918/2.919 ms. |
| Fedora 45 AArch64 kaynak ve ikili RPM | **PASS**. Spec %check 32/32, Python 16/16. Çıkarılan RPM digest, CLI, desktop ve AppStream doğrulandı. Kurulu Fedora 44 üretim RPM’i **BLOCKED**. |

| Yük | Release ms | Debug ms |
| --- | --- | --- |
| Boşta | 250 / 270 / 257 / 285 | 258 / 261 / 269 / 269 |
| CPU | 262 / 263 / 254 / 250 | 252 / 259 / 254 / 252 |
| Resident bellek | 254 / 262 / 256 / 256 | 256 / 267 / 267 / 268 |
| CPU + resident bellek | 263 / 255 / 253 / 253 | 256 / 272 / 263 / 253 |
| GUI telemetri yükü | 274 / 268 / 277 / 251 | 268 / 280 / 271 / 263 |
| Sınırlı kullanıcı cgroup’u | 253 / 266 / 259 / 252 | 253 / 263 / 254 / 251 |

Her dörtlü boşta, gecikmeli yetkilendirme, gecikmeli envanter ve 900 ms gecikmeli profil sağlayıcısı maksimumlarını gösterir.

## Performans ve yayın kararları

R3’ün Fedora 45 AArch64 offscreen yazılım çizimi ve sıcak dosya önbelleğinde on eşlenmiş örneği [R3 teknik raporunda](ROC-PERF-001-R3-RESULTS.md) kayıtlı. İlk kullanılabilir kare 175,30 ms, ilk geçerli CPU karesi 696,03 ms, statik envanter 192,78 ms, ilk Hardware ve Drivers ziyaretleri 58,16/38,98 ms, rapor komutu ve hazırlığı 1,39/133,91 ms. Boşta GUI RSS 121,51 MiB. Soğuk dosya önbelleği **NOT TESTED**. PERF-001’e göre R3 ilk kare kaybı ve R2’ye göre bazı rota, rapor ve RSS artışları yerel ölçüm kapsamındadır.

| Kabul | Durum |
| --- | --- |
| Yerel otomatik yazılım regresyonu | PASS |
| Uzun süreli süreklilik kabulü | FAIL, RC’de 422 ve 381 ms ile tekrarlandı |
| Salt okunur önizleme | BLOCKED |
| Tam ürün | BLOCKED |
| Bağımsız fiziksel güvenlik | BLOCKED |
| Genel yayın | BLOCKED |

## Teslim belgeleri

- [Final Release Acceptance Matrix](roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md)
- [Security & Thermal Safety Risk Register](roc-rc-001/SECURITY-THERMAL-RISK-REGISTER.md)
- [Physical Hardware Test Plan](roc-rc-001/PHYSICAL-HARDWARE-TEST-PLAN.md)
- [Production Packaging Report](roc-rc-001/PRODUCTION-PACKAGING-REPORT.md)
- [Read-Only Preview Acceptance Checklist](roc-rc-001/READ-ONLY-PREVIEW-CHECKLIST.md)
- [Final UI/UX & Accessibility Report](roc-rc-001/UI-UX-ACCESSIBILITY-REPORT.md)
- [Long-Running Stability Report](roc-rc-001/LONG-RUNNING-STABILITY-REPORT.md)
- [Updated RO-ASD Ecosystem Compatibility Matrix](roc-rc-001/ECOSYSTEM-COMPATIBILITY-MATRIX.md)
- [Known Issues & Release Blockers](roc-rc-001/KNOWN-ISSUES-AND-RELEASE-BLOCKERS.md)
