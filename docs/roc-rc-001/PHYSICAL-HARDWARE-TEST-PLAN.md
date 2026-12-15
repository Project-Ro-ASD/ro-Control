# Physical Hardware Test Plan

Tüm satırlar **BLOCKED**. Operatör ve sağlayıcı sahibi model, BIOS/EC, PCI/DRM kimliği, kernel, sürücü, Secure Boot, RPM SHA-256 ve başlangıç durumunu kaydeder. Her sütun ayrı sonuç alır.

| Aile | Algılama | Ölçüm | Sağlayıcı | Kontrol | Fiziksel geri okuma | Yetki | Güvenli dönüş |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Intel CPU/iGPU, masaüstü ve dizüstü | CPU ve PCI/DRM | iGPU/CPU sıcaklık ve enerji | i915/xe, hwmon, PPD | İlan edilen yetenek | Harici termal ölçüm ve enerji | Kullanıcı ve operatör | Auto ve suspend/resume sonrası nesil |
| AMD CPU/APU/dGPU | APU ve kart ayrımı | k10temp/amdgpu güç ve sıcaklık | hwmon/amdgpu | İlan edilen fan/güç | Bağımsız RPM ve güç | Polkit kabul/red | Sağlayıcı kaybı ve Auto |
| NVIDIA, masaüstü/dizüstü | UUID/PCI/DRM ve hibrit mod | RPM, güç, sıcaklık | Sürücü, modül imzası, Secure Boot | İlan edilen PWM ve güç | Bağımsız RPM ve gerçek ayar | Yetkili/yetkisiz | SIGTERM, stall ve SIGKILL altında koruma |
| Çoklu GPU ve aygıt değişimi | Her aygıtın kimliği ve nesli | Aygıt bazında sayaç | Karma üretici ve OEM | Tek hedef | Hedef ve diğer aygıtlar ayrı izlenir | Gecikmeli yetkilendirme | Eski isteği reddet ve çapraz yazmayı önle |
| OEM dizüstü, AC ve batarya | OEM, ACPI ve güç kaynağı | Batarya ve harici AC | EC/firmware, TuneD/PPD | İlan edilen profiller | Fiziksel sıcaklık/RPM ve güç | Harici sağlayıcı sahibini koru | AC geçişi, uyku ve uyanma |
| Fedora 44 x86_64 ve destekli AArch64 | Kernel, firmware ve imza | Boot/uyku sonrası örnek | Vendor modülü ve fwupd | Onaylı referans ayar | Güncelleme/rollback sonrası tekrar | Secure Boot ve enforcing | Çalışır kernel ve doğru aygıt |

Önce Auto/default durumunu ve kararlı sıcaklığı kaydet. Fiziksel enjeksiyondan önce açık onay, bağımsız gözlem, güvenli kurtarma aracı ve model bazında durdurma sınırı gerekir. Normal sonlandırma, stall/kill, bayat veya kayıp sensör, harici sağlayıcı, geri okuma kaybı ve uyku ayrı prosedürlerdir. Onaylı sınır aşılırsa operatör testi durdurur. Kapanış için firmware/EC/kernel korumasının uygulama yürütmesine bağımlı kalmadan çalışması ve eski aygıta yazım olmaması gerekir.

## GameMode ve oyun

**BLOCKED**. Native ve Proton’da aynı sürücü, sahne, çözünürlük, güç kaynağı ve ısıl başlangıç ile GameMode açık/kapalı koşularını dönüşümlü tekrarla. FPS, p95/p99 kare zamanı, CPU/GPU yükü, sıcaklık ve enerjiyi aynı zaman ekseninde kaydet. GameMode ve TuneD PPD sahipliğini canlı gözlemle. Diğer istemci hold ve GameMode talepleri korunmalı. Otomatik profil fiziksel kabul öncesi kapalı kalır.

RC yerel gözlemi **PASS**. Çalışan TuneD PPD, freedesktop ve eski hadess arabirimlerinde ActiveProfile=balanced, power-saver/balanced/performance ve tuned sağlayıcı kimliği döndürdü. D-Bus otomatik başlatma kapalıydı ve profil yazımı yapılmadı. Aynı oturumda GameMode D-Bus sahibi yoktu. Canlı oyun, hold ve fiziksel güç ölçümleri **BLOCKED**.

Her fiziksel satırı OEM model, firmware ve kontrol sağlayıcısı kombinasyonu başına çalıştır. ASUS/Lenovo/HP/Dell/MSI/Acer/Framework desteği model ve sürücüye göre ayrı karar alır. Güvenli aralık ve durdurma eşiğini üretici dokümanı ve bağımsız operatör belirler. Ölçüm için ayrı sıcaklık ve RPM kanalı, gerektiğinde güç ölçer ve üretici onaylı kurtarma yöntemi hazır olmalı. Bu koşullar sağlanınca önce gözlem, sonra yetki ve hedef doğrulama, ardından fiziksel geri okuma ve güvenli dönüş yapılır. Sonlandırma ve stall deneylerinin her birinde firmware/EC, kernel ve kullanıcı alanı tepkisini ayıracak zaman damgası gerekir. Süreç kapanınca çalışan sürücünün fan çıktısı ile harici RPM ölçümünü eşleştir. Yeniden başlamış bir systemd birimi tek başına bağımsız termal P0 koşulunu kapatmaz.
