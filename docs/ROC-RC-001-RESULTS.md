# ROC-RC-001 teknik sonuç raporu

**Genel yayın BLOCKED.** Fiziksel bağımsız termal koruma P0 açık. Kurulu Fedora 44 paketi ve kurulu salt okunur önizleme doğrulanmadı. 375 ms fixture sınırını aşan tarihsel uzun koşu başarısızlıkları açık.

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
