# RC Handoff Checklist

R2 kaynak tabanı `7d936eb`, PERF-001 `28e5e88`, R4 `4296b66`. [R3 teknik raporu](../ROC-PERF-001-R3-RESULTS.md) · [R2 test makbuzları](../ROC-PERF-001-R2-RESULTS.md)

| Kabul kapısı | Durum | Kanıt veya sonraki doğrulama |
| --- | --- | --- |
| R4, PERF-001 ve R2 kaynak zinciri | **PASS** | R4 kaynak arşivinden yeniden derlendi. PERF-001 ve R2 ikili özetleri önceki makbuzlarla eşleşti. R3 çalışma ağacı ve son ikili özeti raporda kayıtlı. |
| Yerel uygulama performansı | **KABUL BEKLİYOR** | On eşlenmiş turda ilk kare, CPU ve tam envanter R2’ye göre iyileşti. İlk kare PERF-001’den 9,63 ms yavaş. Bazı rota ve rapor gecikmeleri, boşta RSS ve daemon CPU arttı. Ölçülebilir ödünleşimler R3 raporunda. |
| Nihai otomatik regresyon | **PASS** | R3 Release ve sızıntı denetimi açık ASan/UBSan CTest 32/32. QML ve DriverPage dört ölçekte, CoolingDialogs 7/7, Python 16/16. EN/TR/DE/ES kataloglarında 1.739/1.739. |
| 30 dakikalık GUI kararlılığı | **AÇIK** | R3’te 1.800,1 s, 59/59 tamamlanmış rota ve rapor. Maksimum GUI aralığı 2.918,07 ms. Tarihsel 653,72 ms aralığının kök nedeni açık. |
| 30 dakikalık daemon sürekliliği | **FAIL** | R3’te 1.800,06 s, 7.183/7.186 nesil gözlendi. 601 / 918 / 2.919 ms örnek aralıkları 375 ms kabul sınırını aştı. Daemon ve GUI’nin birlikte duraklaması ROC-RC-001’e devredildi. |
| 375 ms termal fixture matrisi | **PASS** | R3 Release ve ASan/UBSan 12/12 koşu, en büyük yayın aralığı 278 ms. |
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
| Genel RC ve ürün kabulü | **BLOCKED** | P0 fiziksel kabul, uzun koşu sapmaları, canlı ekosistem entegrasyonu ve yerel performans ödünleşimlerinin kabulü açık. |

250 ms daemon çalışma hedefi, 375 ms fixture kabulü, 60 s D-Bus ve 30 s QML sınırları ayrı izlenir. ROC-STAB-001’deki 500 ms örneğinde yavaş sorgu izlendi. Tarihsel 552 ve 603 ms sapmalarının kesin nedenleri açık. Riskli fiziksel doğrulama uygun donanım, kullanıcı tarafından onaylanmış prosedür ve bağımsız güvenlik gözlemiyle yürütülür.

## ROC-RC-001 dağıtım kapıları

| Strateji | Karar | Kapanış kanıtı |
| --- | --- | --- |
| Fiziksel kontrol kabulü tamamlanmış tam sürüm | **BLOCKED** | P0 bağımsız termal koruma. Daemon stall/kill ve suspend/resume sırasında firmware/EC/kernel koruması, sensör kaybı ve yanlış aygıt, otomatik moda dönüş, bağımsız sıcaklık ve RPM ölçümü. Her desteklenen aygıt, sürücü ve firmware kombinasyonu için fiziksel geri okuma ve operatör gözetiminde kurtarma. Üretim Polkit/SELinux/Secure Boot ile doğrulama. |
| Salt okunur önizleme | **BLOCKED** | Ayrı paket ve servis konfigürasyonu. Control1 ve legacy D-Bus, CLI, daemon başlangıcı ve GUI doğrudan çağrılarında mutasyon girişlerini kapat. Yardımcı programın mutasyon eylemlerini ve ilgili Polkit izinlerini paketten çıkar. Kalıcı/legacy politikanın, profillerin ve zamanlanmış işlemlerin cihaz yazması üretmesini önle. |

Önizleme doğrulamasında kurulu paketi ve yükseltme yolunu kullan. Yetkili ve yetkisiz çağıranlarla fan/PWM, eğri, güç limiti, saat ofseti, güç profili ve sürücü/firmware gibi ayrıcalıklı eylemleri tüm girişlerden dene. Eski manuel ayar ve yeniden başlatma testlerinde sysfs ve yardımcı komut çağrılarını fixture’da izle. Geçişten sonra eski daemon, legacy servis ve helper kalıntılarını denetle. Manuel modda kalmış bir cihaz için otomatik moda dönüşü ROC-RC-001 fiziksel kabulünde aygıt kimliği ve gerçek RPM ile doğrula. Salt okunur keşif ve telemetri için pozitif test çalıştır. GUI görünürlüğü tek başına kabul kanıtı değildir.

## ROC-RC-001 takip kaydı

Kaynak R3 yerel d26e575 commit’inde ve aktif RC dalında. [ROC-RC-001 sonuç raporu](../ROC-RC-001-RESULTS.md) güncel regresyon makbuzlarını ve kararları içerir. [Nihai matris](../roc-rc-001/RELEASE-ACCEPTANCE-MATRIX.md) · [Açık yayın engelleri](../roc-rc-001/KNOWN-ISSUES-AND-RELEASE-BLOCKERS.md)
