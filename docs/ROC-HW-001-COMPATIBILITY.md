# ROC-HW-001 · Linux donanım uyumluluğu

## Doğrulama düzeyleri

| Durum | Anlam |
| --- | --- |
| IMPLEMENTED | Belirtilen veri veya kontrol yolu kaynak kodunda var. |
| FIXTURE VERIFIED | Test, kontrollü kaynak veya servis verisiyle geçti. |
| VM VERIFIED | Belirtilen yol gerçek çekirdek ve sanal aygıtla gözlendi. |
| PHYSICAL VERIFIED | İlgili işlev, kimliği bilinen fiziksel aygıtta gözlendi. |
| PARTIAL | Özellik, platform veya model kapsamı sınırlı. |
| UNSUPPORTED | Belirtilen ro-Control işlevi uygulanmamış veya açıkça kapsam dışı. |
| BLOCKED | Gerekli donanım, servis ya da izin erişilebilir değil. |
| NOT TESTED | Bu görev kapsamında ilgili yol çalıştırılmadı. |

## Kaynak kodu denetimi

| Alan | Mevcut uygulama, veri ve hata davranışı | Test |
| --- | --- | --- |
| CPU/topoloji | [CpuMonitor](../src/backend/monitor/cpumonitor.cpp) per-CPU ve toplam oranı `/proc/stat` farklarından çıkarır. İlk örnek ve sayaç gerilemesi oran üretmez. [Linux ölçümleri](../src/backend/system/linuxhardwaremetrics.cpp) sysfs topolojisi, cpufreq, ARM ve x86'da erişilebilir çekirdek ABI'ları ve modelden bağımsız Linux sayaçlarını okur. Güç için RAPL paket alanı gerekir. | [Advanced Metrics](../tests/test_advanced_metrics.cpp), [Monitor](../tests/test_monitor.cpp) |
| GPU | [GpuMonitor](../src/backend/monitor/gpumonitor.cpp), [HardwareProbe](../src/backend/system/hardwareprobe.cpp), [ProviderRegistry](../src/backend/system/providercontract.cpp). PCI ve DRM keşfi, NVIDIA SMI UUID/BDF, AMD ve Intel DRM/hwmon, genel DRM. Örnek alınamadığında ölçüm alanı eksik, askıda veya bayat olabilir. | [Advanced Metrics](../tests/test_advanced_metrics.cpp), [D-Bus Service](../tests/test_dbus_service.cpp) |
| Bellek | [RamMonitor](../src/backend/monitor/rammonitor.cpp), meminfo, swaps, zram, zswap, PSI. Kapasite ve oran için gerekli alanlar eksikse ölçüm geçersiz. | [Monitor](../tests/test_monitor.cpp), [Advanced Metrics](../tests/test_advanced_metrics.cpp) |
| Depolama | [DiskMonitor](../src/backend/monitor/diskmonitor.cpp), proc bağlama ve sayaç kayıtları, block sysfs major/minor, [Device Management](../src/backend/monitor/devicemanagement.cpp) için lsblk, udisksctl ve isteğe bağlı SMART. Aygıt ve bağlama durumu eylemden önce yeniden doğrulanır. | [Disk Monitor](../tests/test_diskmonitor.cpp), [System Integration](../tests/test_system_integration.cpp) |
| Ağ | [NetworkMonitor](../src/backend/monitor/networkmonitor.cpp), proc net/dev, net sysfs, arayüz kimliği ve bağlantı durumu. Sayaç sıfırlanması ve kaldırma hız örneklerini geçersiz kılar. Adreslerin görünürlüğü kullanıcı tercihidir. | [Network Monitor](../tests/test_networkmonitor.cpp), [QML monitoring](../tests/qml/tst_monitoring_experience.qml) |
| Batarya | [Linux ölçümleri](../src/backend/system/linuxhardwaremetrics.cpp) ve [Device Management](../src/backend/monitor/devicemanagement.cpp), power_supply ve masaüstü bilgileri. Sistem ve çevre birimi bataryaları ayrılır. Ölçüm doğrulanmadan süre üretilmez. İki okuma yolunun veri kapsamları farklıdır. | [Advanced Metrics](../tests/test_advanced_metrics.cpp), [System Integration](../tests/test_system_integration.cpp), [QML Power](../tests/qml/tst_resource_metrics.qml) |
| Güç profili | [Desktop Controls](../src/backend/monitor/desktopcontrols.cpp) ve [OEM Center](../src/backend/oem/oemcenter.cpp), mevcut power-profiles D-Bus sözleşmeleri ve ACPI platform profili kanıtı. Erişilmeyen servis işlem başarısı bildirmez. GPU güç limiti ayrı [PowerController](../src/backend/power/powercontroller.cpp) hedefidir. | [System Integration](../tests/test_system_integration.cpp), [Power Controller](../tests/test_power_controller.cpp), [OEM Providers](../tests/test_oem_providers.cpp) |
| Termal sensörler | CPU için hwmon/thermal ve platforma koşullu yardımcı araçlar, GPU için aygıta bağlı hwmon veya SMI. [HealthGuard](../src/backend/system/healthguard.cpp) süre ve geçerlilik kontrollerini kullanır. | [Monitor](../tests/test_monitor.cpp), [D-Bus Service](../tests/test_dbus_service.cpp), [Health Guard](../tests/test_health_guard.cpp) |
| Fan | [FanController](../src/backend/fan/fancontroller.cpp), doğrulanmış NVIDIA/hwmon hedefleri, ayrı termal kaynak ve otomatik geri dönüş. Hedef doğrulaması ve watchdog kontrol yolunun parçasıdır. | [Fan Controller](../tests/test_fan_controller.cpp), [Health Guard](../tests/test_health_guard.cpp), [D-Bus Service](../tests/test_dbus_service.cpp) |
| Anakart ve firmware | [HardwareProbe](../src/backend/system/hardwareprobe.cpp), DMI/SMBIOS sysfs, DeviceTree, EFI ve Secure Boot kanıtı. Eksik bilgiler bilinmiyor kalabilir. | [OEM Providers](../tests/test_oem_providers.cpp), [Kernel Ecosystem](../tests/test_kernel_ecosystem.cpp) |
| OEM | [OEM Center](../src/backend/oem/oemcenter.cpp) DMI ve aygıt kanıtı, ASUS sağlayıcısı, salt okunur ve harici araç durumları. Marka eşleşmesinden kontrol yetkisi türetilmez. | [OEM Providers](../tests/test_oem_providers.cpp), [QML OEM](../tests/qml/tst_vendor_device.qml) |
| Sürücü | [Driver Center](../src/backend/drivers/drivercenter.cpp), PCI, modül bağı ve paket/depo kanıtı. NVIDIA işlem motoru mimari ve dağıtım denetimine girer. | [Driver Center](../tests/test_driver_center.cpp), [Driver Transaction](../tests/test_driver_transaction.cpp), [Detector](../tests/test_detector.cpp) |
| Kernel | [HardwareProbe](../src/backend/system/hardwareprobe.cpp), aktif ve sonraki kernel, RPM, modinfo, kernel-devel ve imza/Secure Boot. Eksik kanıtla çalışan/sonraki kernel uyumluluğu kesinleşmez. | [Kernel Ecosystem](../tests/test_kernel_ecosystem.cpp) |
| Yerel AI | [AI Runtime Center](../src/backend/ai/airuntimecenter.cpp), CUDA, ROCm/KFD, Level Zero ve Vulkan araç/kütüphane kanıtı, [Sentinel IPC](../src/backend/ai/sentinelclient.cpp). Araç varlığı inference veya aygıt uyumluluğu kanıtı sağlayamaz. | [AI Runtime](../tests/test_ai_runtime.cpp), [Sentinel](../tests/test_sentinel_integration.cpp) |
| Servis ve IPC | [ControlClient](../src/backend/system/controlclient.cpp) D-Bus servis sahibini izler. [Control1 ve oturum köprüsü](../src/backend/system/dbusservice.cpp) ayrı çağrı politikaları uygular. [SystemdProvider](../src/backend/services/systemdprovider.cpp) sistem ve kullanıcı kapsamlarını ayırır. | [D-Bus Service](../tests/test_dbus_service.cpp), [Services](../tests/test_services.cpp), [Architecture](../tests/test_architecture.cpp) |
| Polkit | [PolkitAuthorizer](../src/backend/system/polkitauthorizer.cpp), eşzamansız CheckAuthorization, D-Bus göndereni ve işlem eylemi. [Politika deposu](../src/backend/system/policystore.cpp) ve servis hedef doğrulamaları ayrı denetimler uygular. İzin verilmediğinde mutasyon reddedilir. | [D-Bus Service](../tests/test_dbus_service.cpp), [System Integration](../tests/test_system_integration.cpp) |

PCI envanteri mevcut pciutils ve sysfs yollarını kullanır. USB depolama taşıma türü lsblk ve udisks üzerinden görünür. Genel USB yetenek envanteri ve udev olay aboneliği uygulama kapsamına alınmadı. Batarya verisi power_supply üzerinden okunur. UPower ayrıca OEM klavye arka ışığı ve uyumlu PowerProfiles D-Bus uçları için kullanılır.

## OEM matrisi

Linux altyapısı aday veri kaynaklarını gösterir. Aynı markanın modelleri farklı ACPI yöntemleri, firmware ve sürücüler kullanabilir. Her kontrol için model, etkin sürücü, çekirdek ABI'sı, doğrulanmış hedef ve yetkilendirme gerekir.

| OEM | Linux altyapısı ve olası özellikler | ro-Control kapsamı | Fiziksel |
| --- | --- | --- | --- |
| ASUS | `asus-wmi`, `asus-nb-wmi`, platform profili ve desteklenen modellerde pil eşiği. ASUS Linux araçları ayrıca değerlendirilebilir. [Linux platform sürücüleri](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | IMPLEMENTED · FIXTURE VERIFIED. ASUS sağlayıcısı, model ve kaynak kanıtı bulunan yetenekler. | BLOCKED |
| Lenovo | `thinkpad_acpi` ve `ideapad_laptop`, model bazlı pil eşiği ve platform profili. [ThinkPad ACPI](https://docs.kernel.org/admin-guide/laptops/thinkpad-acpi.html) | PARTIAL. Kimlik/araç kataloğu ve genel Linux kaynakları. | BLOCKED |
| HP | `hp-wmi`, seçili modellerde platform profili. [Linux HP sürücüleri](https://github.com/torvalds/linux/blob/master/drivers/platform/x86/hp/hp-wmi.c) | PARTIAL. Kimlik ve genel Linux kaynakları. | BLOCKED |
| Dell | `dell-laptop`, Dell WMI ve desteklenen sistemlerde sınırlı hwmon. [Linux dell-smm-hwmon](https://docs.kernel.org/6.7/hwmon/dell-smm-hwmon.html) | PARTIAL. Kimlik ve genel Linux kaynakları. | BLOCKED |
| MSI | `msi-wmi-platform`, `msi-ec`, model ve firmware bağımlı özellikler. [Linux platform sürücüleri](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | PARTIAL. Kimlik/araç kataloğu ve genel Linux kaynakları. | BLOCKED |
| Acer | `acer-wmi`, model bazlı WMI ve profil kaynakları. [Linux platform sürücüleri](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | PARTIAL. Kimlik ve genel Linux kaynakları. | BLOCKED |
| Framework | Model ve firmware bazında `cros_ec`, `cros_charge_control` ve power_supply eşikleri. [Framework Linux model ve firmware örneği](https://community.frame.work/t/bios-battery-charging-limit-ignored/69610) | PARTIAL. Kimlik ve genel Linux kaynakları. | BLOCKED |
| Samsung | x86 ailesinde `samsung-laptop` ve model bağımlı firmware özellikleri. [Linux platform sürücüleri](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/84697bf5532923f70ac99ea9784fab325c560df0/drivers/platform/x86/Makefile) | PARTIAL. Genel Linux kaynakları, OEM kontrolü UNSUPPORTED. | BLOCKED |
| Microsoft Surface | Surface System Aggregator, model bazlı pil ve platform sürücüleri. [Linux Surface Aggregator](https://kernel.org/doc/html/v6.1/driver-api/surface_aggregator/overview.html) | PARTIAL. Genel Linux kaynakları, OEM kontrolü UNSUPPORTED. | BLOCKED |
| Apple | Intel ve Apple Silicon ayrı sürücü hatları. Apple Silicon için SoC/model bazında GPU, pil ve diğer işlevlerin durumu Asahi tarafından izlenir. [Asahi Linux](https://asahilinux.org/docs/platform/feature-support/m1/) | PARTIAL. Genel Linux kaynakları, OEM kontrolü UNSUPPORTED. | BLOCKED |
| Genel Linux | hwmon, thermal, DRM, power_supply, cpufreq ve platform profili. [Linux platform profili ABI](https://www.kernel.org/doc/html/next/userspace-api/sysfs-platform_profile.html) | IMPLEMENTED · PARTIAL. Her veri kaynağı aygıt ve sürücüye bağlı. | BLOCKED |

## Platform ve CPU matrisi

| Platform / özellik | Uygulama | Doğrulama ve sınır |
| --- | --- | --- |
| Intel x86-64 | IMPLEMENTED. proc, cpufreq, kernel topolojisi, hwmon ve RAPL üzerinden okuma. | FIXTURE VERIFIED genel okuma ve RAPL. Fiziksel, hibrit ve çok soketli Intel BLOCKED. |
| AMD x86-64 | IMPLEMENTED. Aynı genel Linux yolları ve varsa AMD RAPL. | FIXTURE VERIFIED genel sayaç ve topoloji. Fiziksel AMD ve AMD RAPL NOT TESTED. |
| ARM64 / AArch64 | IMPLEMENTED. Mimari normalizasyonu, CPU kapasitesi varsa çekirdek ABI'sı, DeviceTree ve PCI dışı DRM. | VM VERIFIED aarch64 QEMU/virtio gözlemi. Fiziksel ARM/SoC ve heterojen küme BLOCKED. |
| Hibrit CPU | PARTIAL. Mantıksal işlemci başına varsa kernel scheduler kapasitesi ve cpufreq. | FIXTURE VERIFIED kapasitenin bulunması ve eksik topoloji. Sayısal kapasite, P/E etiketi veya mimari sınıfı türetmez. Fiziksel hibrit CPU BLOCKED. |
| Çok soket ve SMT | IMPLEMENTED. Paket sayısı ve çekirdek sayısı bağımsız, çekirdek anahtarı paket/die/çekirdek bileşimi. | FIXTURE VERIFIED iki paket, tekrarlanan çekirdek numarası, eksik topoloji ve çevrimdışı CPU. Fiziksel NUMA/SMT birleşimi BLOCKED. |
| VM | IMPLEMENTED. Olumlu VM kanıtı ayrıca tutulur. Sanal GPU kimliği DRM/PCI kanıtıyla değerlendirilir. | VM VERIFIED QEMU ve virtio. Diğer hipervizörler NOT TESTED. |
| Container | IMPLEMENTED. Container türü ve gözlenen alttaki VM türü bağımsız alanlardır. | FIXTURE VERIFIED iç içe ortam, yalnız VM ve kanıtsız ortam. Gerçek container gözlemi `container-other` ve altta `qemu`. Namespaced host metrikleri PARTIAL. |
| Fiziksel ortamı otomatik doğrulama | PARTIAL. Olumlu VM/container kanıtı gelmezse durum `unknown`. | PHYSICAL VERIFIED düzeyi bu çalışmada verilmedi. DMI ve DeviceTree, fiziksel çalışma ortamını tek başına kanıtlamaz. |
| RISC-V | PARTIAL. Genel Linux kaynakları ve QSysInfo mimari metni genişletilebilir. | NOT TESTED derleme ve çalışma. Ro-ASD NVIDIA kurulum akışı bu mimari için UNSUPPORTED. |

## GPU sağlayıcı matrisi

| Sağlayıcı | Kimlik, sürücü ve sınıf | Kullanım, sıcaklık, bellek ve güç | Fan, kontrol ve compute | Doğrulama |
| --- | --- | --- | --- | --- |
| NVIDIA `nvidia.smi` | UUID, PCI adresi, ad. Eşleşen DRM kaydından kart adı ve varsa kernel modülü. | Kullanım, sıcaklık, framebuffer toplam/kullanılan, güç ve saat hızları ayrı alanlar. | SMI fan yüzdesi ve varsa bağlı hwmon RPM salt okunur. Mevcut fan ve güç kontrolcüleri ayrı hedefler kullanır. CUDA kanıtı AI Runtime Center'da değerlendirilir. | IMPLEMENTED · FIXTURE VERIFIED. Fiziksel GPU, NVML/SMI sürüm matrisi ve inference BLOCKED. |
| AMD `amd.amdgpu` | PCI/DRM, vendor/device ID, etkin sürücü ve modül. Model kanıtı sınıfı belirleyebilir. | busy %, hwmon edge/junction/VRAM, sürücü VRAM kapsamı, güç, saat. Geçersiz değer alan bazında elenir. | RPM salt okunur. AMD için yeni güç/fan kontrolü UNSUPPORTED. ROCm/KFD kanıtı ayrı. | IMPLEMENTED · FIXTURE VERIFIED. Fiziksel APU/dGPU ve ROCm BLOCKED. [AMDGPU sysfs ve hwmon](https://www.kernel.org/doc/html/v6.18/gpu/amdgpu/thermal.html) |
| Intel `intel.i915` | PCI/DRM ve sürücü/modül. Entegre veya harici sınıf kanıta bağlı. | Uygun GT frekansı ve hwmon. Enerji farkından güç elde edilebilir. Tüm motorların kullanım oranı ve ortak RAM kapasitesi sağlayıcı tarafından uydurulmaz. | hwmon RPM varsa salt okunur. Güç/fan yazma UNSUPPORTED. Level Zero ayrı değerlendirilir. | IMPLEMENTED · PARTIAL · FIXTURE VERIFIED. Fiziksel BLOCKED. |
| Intel `intel.xe` | PCI/DRM ve sürücü/modül. | GT0 RC6 farkından etkinlik ayrı bir ölçüm. Yerel bellek toplamı tüm bulunan tile değerleri geçerliyse hesaplanır. Birleşik motor kullanımı ve VRAM kullanımı PARTIAL. | Genel hwmon koşulları, yazma UNSUPPORTED. Per-GPU compute doğrulaması BLOCKED. | IMPLEMENTED · PARTIAL · FIXTURE VERIFIED. Fiziksel BLOCKED. |
| `linux.drm` / `linux.pci` | PCI adresi veya kanonik DRM aygıt yolu. `cardN` bilgilendirme alanı. PCI sınıfı üzerinden bağlanmamış görüntü kontrolcüsü tespiti. | Genel DRM yalnız sunulan alanları okur. PCI-only kayıt envanterdir. | Telemetri kontrol yetkisi üretmez. Vulkan aygıt eşlemesi PARTIAL. | IMPLEMENTED · FIXTURE VERIFIED. Tek virtio envanteri VM VERIFIED. PCI dışı gerçek GPU BLOCKED. |

Harici GPU fiziksel bağlantı türü ve cihaz seri kimliği bu sözleşmede doğrulanmaz. Aynı PCI yuvasında aynı modelin fiziksel değişimini saptamak için ayrı hotplug nesli gerekir. DRM kart numarası değişebilir. PCI adresi topoloji kimliği, NVIDIA UUID sağlayıcı kimliği, PCI dışı DRM kimliği çekirdek aygıt yoludur.

## Yetenek ve ölçüm semantiği

`ProviderDescriptor` aygıt, sağlayıcı ve erişim türünü yayımlar. Ek `evidence` alanı önceki JSON alanları korunarak eklenmiştir. Eski `supported` alanı GPU telemetrisi için değer sunulmuş olduğunu bildirir. Tüketiciler güncellik ve teknik durum için `evidence` alanını okumalıdır.

- `supportState=reported` ilgili ölçüm arayüzünün veya örneğin gözlendiğini belirtir. `unsupported` kaynağın açık yanıtıdır. `unknown` destek durumunu doğrulamak için kanıt bulunmadığını belirtir.
- `measurementState=valid` ölçüm geçerli ve taze, `stale` örnek yaş sınırını aşmış, `unavailable` geçerli örnek şu anda alınamamış veya GPU uykuda, `unauthorized` okuma erişimi reddedilmiş, `invalid` kaynak değeri ayrıştırılamamış veya sınır dışı, `unsupported` sağlayıcı açıkça desteklenmediğini bildirmiş, `unknown` ölçüm durumu saptanamamış.
- Sağlayıcı ölçüm kanıtında mümkün olduğunda kaynak, aygıt kimliği ve örnek zamanı korunur. Birim yeteneğin `unit` alanındadır. NVIDIA kartına eşleştirilen hwmon ölçümlerinin kaynağı ayrı tutulur. Bazı türetilmiş ve sensör dizi değerleri sağlayıcı düzeyinde kaynak taşır.
- GPU telemetri sağlayıcıları salt okunur. Fan ve güç kontrolü kendi descriptor alanına, hedef kimliğine ve işlem zamanı yetkilendirmesine sahiptir. `controlVerified` mevcut kontrolcünün destek denetimini yansıtır. Fiziksel kontrol kabulü ve kullanıcı yetkisi ayrı doğrulamalardır. OEM için harici araç gereksinimi mevcut OEM durum sözleşmesinde taşınır.
- AI runtime kanıtı, tespit edilen loader/paket ile ilgili aygıta bağlanmış compute aygıtının ayrımını korur. Envanterde bağımsız GPU compute doğrulaması yoksa yetenek `unknown` kalır.
