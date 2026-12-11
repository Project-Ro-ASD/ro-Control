# ROC-DIAG-001 — Teşhis kataloğu

## Veri sözleşmesi

`DiagnosticsCenter` mevcut sağlayıcıların yayımladığı salt okunur snapshot’ları alır. Yerel satır anahtarı kural kodu ve kaynak içindeki hedef kimliğinden oluşur. İlk ve son gözlem zamanı, ölçüm zamanı, varsa sağlayıcı nesli, önem, geçerlilik, doğrulama düzeyi ve kontrol kanıtı ayrı alanlardır. Ölçüm alanları adlarında birim taşır. Yayımlanmayan nesiller sıfırla temsil edilir. Okuma ve gecikme denetimleri UTC ile, GPU güvenlik son kullanımı ve GPU zamanlama aralıkları mevcut monotonik saatle değerlendirilir.

| Durum | Anlam |
| --- | --- |
| `normal` | İlgili, geçerli kontrol kendi sınırları içinde. |
| `informational` | Geçerli gözlem veya beklenen bir sağlayıcı durumu. |
| `warning` | Açık bir gözlem, politika ya da cihaz sınırı inceleme gerektiriyor. |
| `critical` | Sensörün kritik sınırı, HealthGuard kritik politikası, etkin fan güvenlik müdahalesi veya SMART başarısızlığı. |
| `unknown` | Ölçüm veya kanıt kesin bir değerlendirmeye ulaşmaya yetmiyor. |

`missing`, `invalid`, `stale`, `unsupported`, `suspended`, `disconnected`, `access_denied`, `error`, `unavailable` ve `valid` geçerlilik/durum kodlarıdır. Nitelik için sağlayıcıya özgü destek ve gözlem ayrı tutulur. Sıfır yalnızca ölçüm alanı gerçekten yayımlandığında görüntülenir. Bayat değer güncel tabloya taşınmaz. Geçmiş olay kaydı son geçerli örneğin kanıtını korur.

## Donanım ve kaynak kuralları

| Kararlı kural | Kaynak ve sınır | Yorum ve sonraki inceleme |
| --- | --- | --- |
| `cpu.temperature` | CpuMonitor CPU sınıflı hwmon, thermal zone veya mevcut dış sensör geri dönüşü. 15 s. Aynı hwmon kanalında yayımlanan `_max` ve `_crit` öncelikle yerel politikaya daha erken sınır koyabilir. CPU/GPU politika uyarısı için 4 °C çıkış histerezisi kullanılır. | Sensör okuması ve HealthGuard politikası. Fiziksel fan eylemi gözlemlenmiş sayılmaz. Ölçümü ve soğutma durumunu incele. |
| `cpu.usage`, `cpu.topology` | `/proc/stat` ve CPU sysfs. Kullanım için 3 örnekleme aralığı, topoloji için 15 s. Kullanım %95 veya üstünde 30 s görülürse bilgi alanı eklenir. %85 altında çıkar. | Kullanım tek başına arıza değildir. Frekans ve topoloji görülebilen mantıksal işlemcileri anlatır. |
| `cpu.pressure`, `cpu.throttle` | `/proc/pressure/cpu` some avg10/60/300 ve mevcut CPU sysfs toplamasında `core_throttle_count`. Yalnız aynı anahtar kümesi, artan örnek zamanı ve sıfırlanmamış sayaçlar karşılaştırılır. | Baskı ve özelleşmiş sayaç artışı kanıttır. Sayaç çekirdek başına çoğaltılabileceğinden işlemci olayları toplanmaz. Frekans düşüşünden termal neden çıkarılmaz. |
| `memory.usage`, `memory.pressure` | RamMonitor `/proc/meminfo`, swap, zram, zswap ve `/proc/pressure/memory`. 3 örnekleme aralığı. Bellek kullanımı için %95/%85 ve 30 s yalnız bilgi. PSI full avg60 %10 veya üstünde 30 s uyarı, %5 altında çıkış. | Eşik bellek kapasitesi/arıza puanı değildir. PSI süre oranıdır. OOM kaydı bağımsız incelenir. |
| `gpu.inventory`, `gpu.telemetry` | GpuMonitor mevcut UUID/DRM kimliği, ProviderRegistry ve ölçüm evidence’ı. 1,5 örnekleme aralığı ve provider deadline. NVIDIA SMI, AMD amdgpu, Intel i915/xe ve genel DRM. Sıcaklık, VRAM, bellek oranı, fan ve güç ölçümü yalnız destek/geçerlilik kanıtıyla işlenir. Uygun hwmon kanalının `_max` ve `_crit` sınırları aynı kanaldan okunur. | VRAM oranı ölçülen kullanılan ve toplam kapasiteye dayanır. Sürücü tarafından paylaşılan bellek ayrı kapsamda gösterilir. Fan telemetrisi kontrol yeteneği anlamına gelmez. Askı, kayıp sağlayıcı veya bayat örnek arıza sonucu üretmez. |
| `gpu.policy`, `gpu.safety` | Seçili GPU’nun mevcut çekirdek örneği ve HealthGuard ayarı. Fan güvenlik müdahalesi için başarılı Control1 durum yanıtı veya servis bildirimi. | Yerel politika ve servis bildirimi ayrı gözlemlerdir. Gerçek fiziksel kumanda yeteneği doğrulanmamış kalır. Kullanıcı olay gizlese dahi fan kilidi ve HealthGuard bildirim kuralı çalışır. |
| `storage.inventory`, `storage.filesystem` | DiskMonitor `/proc/diskstats`, mevcut mount kaydı ve `statvfs`. 3 örnekleme aralığı. %95 dolulukta uyarı, %90 altında çıkış. Yalnız gözlemde salt okunura geçiş uyarıdır. | İlk örnekte salt okunur bağlanmış dosya sistemi bilgi olarak kalır. Kasıtlı yeniden bağlama ile dosya sistemi arızası buradan ayırt edilemez. |
| `storage.smart` | Mevcut Storage Devices arayüzündeki açık SMART okuması. DeviceManagement sabit `smartctl --json --all` çağrısı ve son SMART kanıtı, 5 dk. Doğrulanmış `smart_status.passed=false` kritik. NVMe `critical_warning` bitleri sıfır dışıysa uyarı. Medya hatası ve dayanıklılık değerleri bilgi. | Araç/izin eksikliği, geçersiz kimlik veya okunamayan disk bilinmeyen kapsamdır. Özel SATA/SAS alanlarından genel puan çıkarılmaz. Yedek ve sürücü ayrıntılarını incele. |
| `battery.inventory`, `battery.capacity` | CpuMonitor’un mevcut `power_supply` snapshot’ı. Ayrı batarya kimlikleri, AC, şarj durumu, döngü, güç ve aynı enerji/şarj türündeki tam ve tasarım kapasitesinin oranı. 15 s. | Oran yaşlanma gözlemidir. Evrensel batarya eşikleri yoktur. Batarya yokluğu, erişilemeyen kaynak ve eksik alan ayrı gözlemlerdir. Güç/OEM ekranlarında ilgili sağlayıcı politikası görülebilir. |
| `network.inventory`, `network.link` | Mevcut NetworkMonitor `/proc/net/dev` ve sysfs. 3 örnekleme aralığı. Yerel sayaçlar birikimli, hız yalnız geçerli delta varsa görüntülenir. Yerel hedef anahtarı arayüz adı ve biliniyorsa ifindex içerir. | Link down ve kümülatif paket kayıpları tek başına hizmet arızası değildir. Özel adres, MAC ve bağlantı profili teşhis raporuna girmez. Aktif ağ trafiği üretilmez. |

## Sistem, servis ve platform kuralları

| Kararlı kural | Kaynak ve yorum |
| --- | --- |
| `system.environment` | HardwareProbe ve SystemInfoProvider ortam sınıfı. VM veya container gözlemi bilgi. `/proc` ve sysfs kaynak görünürlüğü cgroup kotası anlamına gelmez. Fiziksel sistem kanıtı eksikse ortam bilinmeyen kalabilir. |
| `service.inventory`, `service.unit` | Mevcut SystemdProvider listesi. Kullanıcı ve sistem istekleri ayrı. Başarısız birim uyarı, `auto-restart` durumları bilgi. `loadState`, `activeState`, `subState` ve `unitFileState` yerel olarak görülür. 60 s geçerlilik penceresi. Listeye erişim kaybının arıza şiddeti yoktur. |
| `service.restart` | Uygulamanın zaten yürüttüğü systemd yeniden başlatma işinin sağlayıcı sonucu. Teşhis merkezi yeni iş başlatmaz. |
| `kernel.compatibility`, `driver.module` | Driver Center güncel snapshot’ı. Çalışan/sonraki çekirdek, Secure Boot, modül mevcudiyeti ve imza sayaçları. Pasif Secure Boot veya eksik doğrulama tek başına arıza değildir. Sonraki çekirdek için yalnız ön inceleme kanıtı. |
| `kernel.journal` | JournalProvider yerel sistem journal’ı, mevcut boot, 24 saat ve öncelik 0–4 içinde en fazla 200 kayıt. Öncelik 0–3 sayısı ve çekirdeğin OOM sonlandırma satırı sayılır. Erişim, örneklemin tamamlığı ve tarihsel OOM ayrı değerlendirilir. 5 dk örnek geçerliliği. Çıktı ham mesaj içermez. |
| `ecosystem.sentinel`, `ecosystem.ro-store`, `ecosystem.ro-kernel`, `ecosystem.ro-repo`, `ecosystem.oem` | EcosystemCenter, AiRuntimeCenter ve OEM snapshot’ları. Kurulum, çalışma, erişilebilirlik ve sağlayıcı durumu ayrı ve bilgi amaçlıdır. RO-Repo kaynak deposunun arşivlenme planı yerel RPM depo kimliklerinden bağımsızdır. Ro-Infrastructure yayın altyapısıdır. Ro-Infrastructure gözlemi kanal yapılandırması ve doğrulanmamış dağıtım durumunu, Ro-Store ise gezinme bağlantısını ayrı ölçüm alanlarında taşır. Yerel ayar veya IPC, imza/yayın güveni kanıtı vermez. |

## İç zamanlama ve denetim

- `control.sampling` mevcut GPU zamanlayıcısını kullanır. Sağlayıcı işçisinin sorgu süresi, tamamlanan işlerin monotonik örnek aralığı ve Qt zamanlayıcısının beklenen uyanmaya göre gecikmesi ayrı ölçümlerdir. Yayımlanan nesil, son geçerli çekirdek GPU termal örneğinin UTC zamanı, gözlenen örnek son kullanımları ve NVIDIA sağlayıcı hata sayısı ayrıdır. GUI ve daemon kanıtı ayrı satırlardadır. Daemon değeri mevcut `GetFanStatus` yanıtına eklenen salt okunur bir haritadan gelir. Sayaçlar ilgili sürece aittir.
- `control.connection` mevcut ControlClient bağlantısı üzerinden kopuş ve yeniden bağlantı sayar. İlk çevrimdışı durum bilinmeyen, gözlenen bağlantıdan sonraki kopuş uyarıdır.
- `control.results` mevcut istemci mutasyon sonuçlarının sabit sonuç kodlarını sayar. `control.audit`, açık kullanıcı isteği ve mevcut `read-audit` yetkisiyle en fazla 200 kayıt üzerinden yetki reddi, sağlayıcı hatası ve politika kalıcılık hatasını toplar. Ham audit değeri rapora girmez. Servis kopup yeniden bağlanabilir. İstemci gözlem sayaçları daemon kayıt penceresiyle özdeş değildir.
- Daemon hedefi 250 ms, termal fixture eşiği 375 ms ve D-Bus CTest süresi 60 s olarak korunur. Tarihsel 552 ms olayının kök nedeni açık kalır.

## Olaylar ve dışa aktarım

Aynı kural/hedef için uyarı ve kritik örnekler tek olayda birleşir. Geçerli normal veya bilgi örneği olayı çözer. Eksik kanıt olayı doğrulanmamış duruma geçirir. Tam envanterde hedefin ayrılması ayrı durumdur. Seviye kritiğe yükselirse kullanıcı arayüzünde tekrar görülür. Görülme ve gizlenme bilgileri yerel oturum tercihidir. Sistem bildirim sunucusunun mesajı okutup okutmadığı gözlenmez.

Geçmiş oturum başına 200 olay, kaynak grubu başına 128 satır ile sınırlıdır. Dışa aktarım önizlemesi bir snapshot hazırlar. JSON ve Markdown aynı snapshot’tan yerel, atomik ve kullanıcıya ait izinlerle yazılır. Ürün ve çekirdek sürümü için dar biçimli değerler kullanılır. Gerçek hedefler rapora özgü takma adlarla değiştirilir. Yerel teknik ayrıntılar, aygıt yolları, ham journal, audit ayrıntıları, kullanıcı/host kimlikleri, UUID, seri numarası ve özel adresler dosyaya taşınmaz.
