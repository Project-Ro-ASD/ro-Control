# ROC-PWR-001 Sağlayıcı uyumluluk matrisi

Durumlar ro-Control kapsamını ifade eder. PASS otomatik fixture veya yazılım kanıtı, BLOCKED gerekli donanım veya kurulum ortamının yokluğu, NOT TESTED çalışma zamanı senaryosunun henüz ölçülmemesi anlamına gelir. OEM marka ve sürücü listeleri envanter eşleşmesi için adaydır. Kontrol kabiliyeti hedef ve özellik başına ayrıca ölçülür.

## Dağıtım ve Linux arayüzleri

| Kaynak | Sürüm ve kabiliyet kapısı | ro-Control yolu ve yetki | Kabul |
| --- | --- | --- | --- |
| power-profiles-daemon | 0.20 ile modern `org.freedesktop.UPower.PowerProfiles` eklendi. Eski `net.hadess.PowerProfiles` uyumluluk adı olarak kullanılır. Gerekli tel sözleşmesi `Properties.GetAll`, `ActiveProfile:s` ve `Profiles:aa{sv}`. Opsiyonel `PerformanceDegraded`. | Aynı sahibin ilan ettiği profile Set, sonra aynı sahibin geri okuması. Masaüstünde sağlayıcının yetkisi, Control1’de ayrıca `manage-power`. [Upstream sürüm notları](https://sources.debian.org/src/power-profiles-daemon/0.30-1.1/NEWS) · [Güncel API](https://upower.pages.freedesktop.org/power-profiles-daemon/gdbus-org.freedesktop.UPower.PowerProfiles.html) | Modern fixture PASS, eski canlı servis NOT TESTED. |
| TuneD ve tuned-ppd | Fedora 41 Workstation/KDE geçişi PPD uyumluluk köprüsünü kullanır. Dağıtım eşlemeleri `ppd.conf` ile değişebilir. | Köprünün bildirdiği API kullanılır. Doğrudan `tuned-adm` yazımı ve tahmine dayalı profil eşlemeleri profil yolundan çıkarıldı. [Fedora değişikliği](https://fedoraproject.org/wiki/Changes/TunedAsTheDefaultPowerProfileManagementDaemon) · [Fedora test sözleşmesi](https://fedoraproject.org/wiki/QA%3ATestcase_tuned) | API fixture PASS, kurulu TuneD/tuned-ppd BLOCKED. |
| UPower | Çalışan D-Bus servisinde cihaz tipi, sistem beslemesi, enerji, durum ve süre özellikleri. Opsiyonel şarj eşiği aygıt desteğine bağlı. | SistemInfoProvider gözlemi ve sysfs kaynakları. UPower cihaz özellikleri, PowerProfiles politikasından ayrı. [UPower Device API](https://upower.freedesktop.org/docs/Device.html) | sysfs fixture PASS, canlı UPower matris testi NOT TESTED. |
| KDE PowerDevil | KDE masaüstü gücüne ve tercihlerine ait servis. Fedora KDE aynı PPD uyumlu sağlayıcıyı kullanabilir. | PowerDevil seçimleri ve ro-Control seçimleri aynı aktif profile yansıyabilir. Harici otomasyon profil değiştirirse sonuç yeni gözlemle belirlenir. [KDE PowerDevil kılavuzu](https://docs.kde.org/stable_kf6/en/powerdevil/kcontrol/powerdevil/powerdevil.pdf) · [Fedora KDE sağlayıcı seçimi](https://fedoraproject.org/wiki/Changes/TunedAsTheDefaultPowerProfileManagementDaemon) | Gerçek PowerDevil eşzamanlılığı NOT TESTED. |
| systemd-logind | `PrepareForSleep(bool)` uyku ve hibernate yaşam döngüsü. API bulunurluğu çalışma zamanında belirlenir. | D-Bus sinyali, nesil değişimi ve `handleSystemResume()`. Desktop Controls mevcut parlaklık yetkisini kullanır. [logind API](https://www.freedesktop.org/software/systemd/man/latest/org.freedesktop.login1.html) | Uyanış fixture PASS, fiziksel uyku/hibernate BLOCKED. |
| ACPI/platform_profile | Sistem ve sürücüye özgü profil seçenekleri. Birden çok platform handler’ında ortak profil listesi donanıma bağlı. | Kernel ve OEM gözlemi. PPD/TuneD ve OEM aynı fonksiyonu yönetebildiğinde tek otorite seçimi dış sağlayıcıda kalır. [Kernel platform profili](https://docs.kernel.org/userspace-api/sysfs-platform_profile.html) | Envanter PASS, gerçek çatışma ve fiziksel uygulama BLOCKED. |
| CPUFreq, Intel P-state, AMD P-state | `policy*`, ilgili CPU’lar, frekans/kısıt, sürücü, governor ve destek varsa EPP. ARM64’te platformun sürücüsü kullanılır. AMD veri alanları sürüm ve aktif/pasif moda göre değişir. | CPU gözlemi. Frekans, politika, paket enerjisi ve throttling ayrı. [CPUFreq](https://www.kernel.org/doc/html/latest/admin-guide/pm/cpufreq.html) · [Intel P-state](https://www.kernel.org/doc/html/latest/admin-guide/pm/intel_pstate.html) · [AMD P-state 6.5](https://www.kernel.org/doc/html/v6.5/admin-guide/pm/amd-pstate.html) | CPU fixture PASS, Intel/AMD/ARM64 fiziksel çeşitlilik BLOCKED. |
| Linux power_supply | `capacity`, `energy_*`, `charge_*`, `power_now`, `cycle_count`, `online` ve `scope` opsiyonel. Enerji ve elektrik yükü farklı birimler. | Sistem bataryası ve adaptör gözlemi. Çevre birimi dışarıda, bilinmeyen alanlar boş. [Power supply sınıfı](https://docs.kernel.org/power/power_supply_class.html) | Çoklu batarya ve adaptör fixture PASS, fiziksel AC geçişi BLOCKED. |
| hwmon ve thermal | Sürücü bazında termal alan ve kanal. RPM, PWM, sıcaklık ve trip point farklı anlamlar taşır. | Okuma ve mevcut hedefe kısıtlı FanController yetkisi. [hwmon ABI](https://www.kernel.org/doc/html/latest/hwmon/sysfs-interface.html) · [Thermal sysfs](https://docs.kernel.org/driver-api/thermal/sysfs-api.html) | Geçerlilik ve fan fixture PASS, fiziksel müdahale BLOCKED. |

## Mantıksal profiller

| Profil | Uygulanabilirlik |
| --- | --- |
| System Default | Mevcut sistem yetkilisinin politikasını gözlemleme hali. ResetToDefault kullanıcısı için mevcut GPU limit sıfırlaması ayrı eylem. PPD üzerinde evrensel default/reset komutu açılmadı. |
| Power Saver | Sağlayıcı listesinde `power-saver`; Control1 takma adı `eco`. |
| Balanced | Sağlayıcı listesinde `balanced`. |
| Performance | Sağlayıcı listesinde `performance`. Degraded kanıtı sağlayıcıdan gelir. |
| Quiet | Yalnız Power görünümünde sağlayıcı gerçekten `quiet` sunarsa seçilebilir. Standart PPD üçlüsünden veya fan eğrisinden türetilmez. |
| Custom | Mevcut ro-Control yerel seçim kaydı. Başka bir sistem profiline, CPU veya GPU sınırına çevrilmez. |

## GPU sağlayıcıları

| Kaynak | Gözlem ve hedef | Kontrol ve doğrulama |
| --- | --- | --- |
| NVIDIA | UUID, PCI, sağlayıcı erişimi, güç, geçerli ve bildirilen limit alanları. Askı, yokluk ve hatalı kapasite ayrı. | Explicit mevcut kontrol yolu ve mevcut `manage-power`. NVML/nvidia-smi ve indeks/kimlik eşleşmesi fiziksel kabul için BLOCKED. |
| AMD | amdgpu/DRM ve PCI/hwmon, platforma göre güç ve sıcaklık. | Salt okunur telemetri. AMD güç limiti veya voltaj kontrolü açılmadı. Fiziksel BLOCKED. |
| Intel | i915/xe, DRM ve PCI/hwmon, entegre ve harici kaynak kanıtı. | Salt okunur telemetri. Fiziksel BLOCKED. |
| Genel ve sanal | DRM ayrımı, birden çok aygıt ve gerekirse bilinmeyen kimlik. Askıda GPU eksik ölçüm döndürebilir. | Genel veya sanal GPU envanterinden yazma yetkisi çıkmaz. Fixture PASS, genel fiziksel kabul BLOCKED. |

## OEM hedefleri

| OEM ve model koşulu | Kernel ve isteğe bağlı araç | Profil / fan / şarj eşiği | Yetkilendirme ve fiziksel |
| --- | --- | --- | --- |
| ASUS, eşleşen DMI model ve sağlayıcı | `asus-wmi`, `asus-nb-wmi`. Mevcut asusd/asusctl kabiliyeti çalışma zamanında ölçülür. | Mevcut model ve özellik kanıtı olan profil, fan ve şarj eşiği yolları. Eksik alan kullanılamaz. | Mevcut sağlayıcı D-Bus ve açık onay. Fixture PASS, fiziksel BLOCKED. |
| Lenovo, ThinkPad/IdeaPad modeline bağlı | `thinkpad_acpi`, `ideapad_laptop`. Araç katalog bilgisi. | Kernel profil veya eşik alanı aday. OEM fan ve eşik yazma yolu açılmadı. | Genel PowerProfiles yetkisi kendi sınırında. OEM fiziksel BLOCKED. [ThinkPad ACPI](https://docs.kernel.org/admin-guide/laptops/thinkpad-acpi.html) |
| HP, eşleşen model | `hp-wmi`, harici araçlar yalnız keşif. | Seçili modelde platform profili. Fan ve eşik için yeni yazma yok. | Fiziksel BLOCKED. |
| Dell, eşleşen model | `dell-laptop`, Dell WMI, bazı modellerde SMM hwmon. | Model bazında RPM gözlemi ve dış profil. OEM fan ve eşik yazma yolu açılmadı. | Fiziksel BLOCKED. [Dell hwmon](https://docs.kernel.org/6.7/hwmon/dell-smm-hwmon.html) |
| MSI, eşleşen model | `msi-wmi-platform`, `msi-ec`; araçlar kanıt gerektirir. | Firmware bazlı gözlem. Yeni OEM profil, fan ve eşik yazma yok. | Fiziksel BLOCKED. |
| Acer, eşleşen model | `acer-wmi`; araçlar kanıt gerektirir. | Profil ve platform ölçümü model bazlı. Yeni fan veya şarj yazma yok. | Fiziksel BLOCKED. |
| Framework, anakart ve firmware kimliği | `cros_ec`, `cros_charge_control` model desteği. | Kernel eşik/profil alanı gözlemlenebilir. Yeni OEM fan ve eşik yazımı yok. | Fiziksel BLOCKED. |
| Genel Linux | Sürücüye bağlı hwmon, thermal, ACPI, cpufreq ve power_supply. | Profil sistem sağlayıcısına bağlı. Fan ve şarj kabiliyeti model ve ABI kanıtı ister. | Genel telemetri fixture PASS. Fiziksel BLOCKED. |

Ayrıntılı ürün ve modül kanıtı, [ROC-HW-001 uyumluluğu](ROC-HW-001-COMPATIBILITY.md) ve [ROC-DRV-001 matrisi](ROC-DRV-001-COMPATIBILITY.md) üzerinden izlenir.
