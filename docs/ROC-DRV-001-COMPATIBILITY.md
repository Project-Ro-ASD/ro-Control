# ROC-DRV-001 — Sürücü ve firmware uyumluluk matrisi

PASS sütunu belirtilen fixture veya VM gözlemini kapsar. Fiziksel kabul için aygıt ve alt sistem kimliği, dağıtım/mimari, çalışan ve hedef kernel, modül ve kullanıcı alanı sürümü, Secure Boot durumu ve uygulamalı doğrulama birlikte kaydedilmelidir.

| Aygıt veya katman | İncelenen kanıt | Yerel doğrulama kapsamı | Fiziksel / kurulu RPM |
| --- | --- | --- | --- |
| NVIDIA, Nouveau | PCI/DRM aygıt kimliği, sysfs sürücü bağı ve modül | PASS · `test_driver_center`, `test_detector` | BLOCKED |
| NVIDIA, açık modüller | Turing ve sonraki aileler için üretici kapsamı, yerelde modül türü ve paket adayları | PASS · RTX 4070 fixture. Ürün, dal ve dağıtım kombinasyonu sahada doğrulanmalı. | BLOCKED |
| NVIDIA, kapalı modüller | Etkin bağ, modül sürümü, RPM ve kullanıcı alanı karşılaştırması | PASS · Sürüm ve işlem fixture’ları. Eski dal ve yeni çekirdek kombinasyonları NOT TESTED. | BLOCKED |
| CUDA | AI Runtime/Sentinel, paket mevcudiyeti, aygıt düğümleri ve sürücü bağının ayrı kanıtları | PASS · Yerel model ve Sentinel fixture. CUDA iş yükü NOT TESTED. | BLOCKED |
| AMD GPU/APU | `amdgpu`, legacy `radeon`, modül ve bağ kanıtı | PASS · Radeon fixture. APU ve legacy donanım NOT TESTED. | BLOCKED |
| AMD grafik kullanıcı alanı | Mesa ve Vulkan RPM/EVR adayları ile Linux firmware paketi mevcudiyeti | PASS · Mesa aday ve TTL fixture. Vulkan grafik çalıştırma NOT TESTED. | BLOCKED |
| AMD ROCm/HIP | Runtime ve `/dev/kfd` kanıtı, üreticinin GPU/OS/kernel sürüm matrisi | PASS · Model düzeyi ayrım. ROCm iş yükü NOT TESTED. | BLOCKED |
| Intel iGPU / Arc | `i915` ve `xe` sysfs bağı, modül, Mesa/Vulkan ve firmware RPM | PASS · Ayrı i915 ve xe/Arc fixture. | BLOCKED |
| Intel compute | Level Zero, oneAPI ve runtime kanıtı, sürümün platform şartları | PASS · Model düzeyi ayrım. Level Zero/oneAPI iş yükü NOT TESTED. | BLOCKED |
| Genel DRM/PCI ve sanal donanım | Sınıf, PCI adresi, DRM eşlemesi ve sürücü bağı | PASS · QEMU envanter sunumu ve çoklu GPU fixture. | BLOCKED |
| ARM64, USB, ağ, Bluetooth, ses, NVMe/SATA | PCI/platform/USB kayıtları ve sınıf aygıtlarının sysfs bağı. Firmware yükleme sürümü aygıta özgü ek kanıt gerektirir. | PASS · QEMU AArch64 ve mevcut envanter fixture’ları. Tüm çevre birimi sınıfları NOT TESTED. | BLOCKED |
| ASUS, Lenovo, HP, Dell, MSI, Acer, Framework ve genel OEM | DMI, sağlayıcı durumu, platform modülü, harici araç, kontrol kabiliyeti ve sahada doğrulama | PASS · `test_oem_providers`. Üretici ve model başına fiilî kontrol NOT TESTED. | BLOCKED |
| Fedora kernel / RO-Kernel | Çalışan sürüm, kurulu sürümler, kernel-devel, modül bağımlılıkları ve vermagic | PASS · Kernel ve yerel paket fixture. Hedef kernel boot sonucu NOT TESTED. | BLOCKED |
| Secure Boot | Açık/kapalı/bilinmiyor, imza okuma, yüklü modül ve güven zinciri ayrı kanıt alanları | PASS · Yerel preflight. Anahtar zinciri ve fiziksel yeniden yükleme NOT TESTED. | BLOCKED |
| fwupd / LVFS | Daemon durum ve sürümü, aygıt, mevcut sürüm, aday ve remote, AC/batarya, hazırlanan güncellemenin yeniden başlatma durumu | PASS · Güç koşulu, eksik aday verisi, daemon yokluğu ve yeniden başlatma fixture. İzole D-Bus yanıtı fixture ile doğrulandı. Gerçek fwupd/LVFS keşfi NOT TESTED. | BLOCKED |

Üretici kapsamları fiziksel kabul matrisinde ilgili sürümle birlikte kaydedilir. [NVIDIA açık kernel modülleri](https://github.com/NVIDIA/open-gpu-kernel-modules/) · [AMD ROCm sistem gereksinimleri](https://rocm.docs.amd.com/projects/install-on-linux/en/latest/reference/system-requirements.html) · [Intel Compute Runtime](https://github.com/intel/compute-runtime) · [fwupd D-Bus 1.9.31](https://github.com/fwupd/fwupd/blob/1.9.31/src/org.freedesktop.fwupd.xml) · [fwupd güncel D-Bus tanımı](https://github.com/fwupd/fwupd/blob/main/src/org.freedesktop.fwupd.xml)
