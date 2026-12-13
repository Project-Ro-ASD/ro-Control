# RC Handoff Checklist

R2 teslimi ve ölçüm kapsamı için [ROC-PERF-001-R2 teknik raporu](../ROC-PERF-001-R2-RESULTS.md).

| Kabul kapısı | Durum | Kanıt veya sonraki doğrulama |
| --- | --- | --- |
| R4, PERF-001 ve R2 kaynak zinciri | **PASS** | PERF-001 çalışma ağacı `28e5e88` ara commit’inde kayıtlı. |
| Yerel uygulama performansı | **FAIL** | Tam statik envanter hedefi geçti. İlk kullanılabilir kare ve ilk geçerli CPU karesi PERF-001’e göre geriledi. |
| Nihai otomatik regresyon | **PASS** | Release ve sızıntı denetimi açık ASan/UBSan CTest 32/32. QML ve DriverPage dört ölçekte geçti. |
| 30 dakikalık GUI ve daemon | **PASS** | Özel D-Bus, tekrar eden rotalar/raporlar, bağlantı kaybı ve sahte sensör sürekliliği. |
| 375 ms termal fixture matrisi | **PASS** | 12 ölçüm, en büyük yayın aralığı 285 ms. |
| Soğuk dosya önbelleği, çok saatli dayanıklılık | **NOT TESTED** | Ayrı koşullarda doğrulama. |
| Uygulama kimliği, tercih ve profil yaşam döngüsü | **PASS** | D-Bus ve pidfd fixture. Daemon sahip devri ve termal öncelik dahil. |
| Canlı GameMode, TuneD PPD ve otomatik profil uygulama | **BLOCKED** | Gerçek servis ve aynı kullanıcıya ait süreç. Fiziksel kabulden önce gözlem modu. Harici hold ve GameMode kayıtlarına dokunulmaması. |
| Gerçek NVIDIA, AMD, Intel ve OEM | **BLOCKED** | Her sağlayıcı ve donanım/firmware kombinasyonu için geri okuma ve tekrarlanabilir kontrol kabulü. |
| Fiziksel AC/batarya, Polkit/SELinux ve Secure Boot | **BLOCKED** | Kurulu üretim imajı ve politika ile ayrı kabul. |
| P0 bağımsız fiziksel termal koruma | **BLOCKED** | Daemon stall ve kill, firmware/EC/kernel kontrolü, otomatik moda geçiş, sıcaklık ve RPM. Manuel kontrol içeren üretim dağıtımını durdur. |
| Termal sensör, aygıt ve sağlayıcı yaşam döngüsü | **BLOCKED** | Fiziksel bayat/kayıp sensör, yanlış aygıt, harici sağlayıcı değişimi ve suspend/resume. |
| Canlı Sentinel runtime ve inference | **BLOCKED** | IPC 1.1 uyumluluğu fixture’da. Bağımsız uygulama ve kendi donanım keşfi geçerli mimari. RO-ASD eklenti API’si, metadata sözleşmesi ve canlı eklenti testi bekleniyor. SEN-MDL-002 yol haritasının sonunda. |
| Plasma Wayland, fiziksel GPU, KNotification ve erişilebilirlik | **BLOCKED** | En az iki yenileme hızı ve gerçek ekran okuyucu ile kaydet. |
| Native/Proton için GameMode açık/kapalı | **BLOCKED** | Aynı sürücü/oyun, sahne, çözünürlük, güç kaynağı ve ısınma. FPS ile kare zamanı, sıcaklık, yük ve ayrı güç sayaçları. |
| Genel RC ve ürün kabulü | **BLOCKED** | P0 kapanışı, fiziksel kabul ve tarihsel termal sapma riskinin çözümü. |

250 ms daemon çalışma hedefi, 375 ms fixture kabulü, 60 s D-Bus ve 30 s QML sınırları ayrı izlenir. ROC-STAB-001’deki 500 ms örneğinde yavaş sorgu izlendi. Tarihsel 552 ve 603 ms sapmalarının kesin nedenleri açık. Riskli fiziksel doğrulama uygun donanım, kullanıcı tarafından onaylanmış prosedür ve bağımsız güvenlik gözlemiyle yürütülür.
