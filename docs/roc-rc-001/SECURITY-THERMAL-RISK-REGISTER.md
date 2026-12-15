# Security & Thermal Safety Risk Register

250 ms daemon hedefi, 375 ms fixture kabulü, 60 s D-Bus ve 30 s QML sınırı geçerli. HealthGuard geçersiz ve bayat örneği ayırt eder. İşçi havuzu örnekleme yolunu yetkilendirme ve sağlayıcı beklemelerinden ayırır. FanController ve PowerController kimlik ve geri okuma sözleşmelerine bağlıdır. Bu yürütme yolları işletim sistemi zamanlamasına bağlıdır. [SEC](../ROC-SEC-001-RESULTS.md) · [PWR](../ROC-PWR-001-RESULTS.md) · [STAB](../ROC-STAB-001-RESULTS.md)

| Kimlik | Risk ve yazılım kanıtı | Durum | Sorumlu ve kapanış |
| --- | --- | --- | --- |
| P0-01 | Stall, SIGKILL ve beklenmeyen çıkışta kullanıcı alanındaki otomatik dönüş kesilebilir. | BLOCKED | Sağlayıcı/EC/firmware, bağımsız sıcaklık ve RPM ile her desteklenen kombinasyonda güvenli koruma. |
| P0-02 | Fan Auto geri okuması fixture’da, fiziksel RPM ve harici sağlayıcı değişimi açık. | BLOCKED | OEM/GPU ve FanController, bağımsız RPM, Auto ve sağlayıcı devri, yazma ve geri okuma kaybı. |
| P1-01 | pidfd doğrudan sinyali süreç nesnesine bağlar. Sayısal PID ile nice ve ayrıcalıklı helper çağrısında kontrol ile etki arasında yarış kalır. | BLOCKED | Süreç sağlayıcısı/helper, aynı nesneye bağlanan arabirim veya riskli yolun kapatılması. |
| P1-02 | PCI/DRM/GPU/hwmon/depolama yeniden kullanımı. Fixture aygıt neslini ve gecikmeli yetki dönüşünü sınar. | BLOCKED | Daemon ve sağlayıcı, fiziksel sıcak takma/uyku sonrasında değişen hedefi reddet ve yanlış aygıta sıfır etkiyi gözle. |
| P1-03 | Ayar uygulanıp politika kaydı başarısız olabilir. Profil fixture’ı etkin değeri, persistence hatasını ve doğrulanmamış rollback’i ayrı bildirir. | PASS | Yazılım hata bildirimi. Fiziksel dönüş P0-02 ve P1-04 kapsamında. |
| P1-04 | Fiziksel geri okuma kaybı, harici kontrol değişimi, yanlış nesil veya sağlayıcı kaybı. | BLOCKED | Fan/güç sağlayıcısı, yanlış başarı ve eski politikadan yazma olmadan güvenli duruma dön. |
| P1-05 | Bayat/geçersiz örnek, geciken envanter ve yetkilendirme fixture’ı. | PASS | HealthGuard. Gerçek sensör kaybında P0-01 uygulanır. |
| P1-06 | SIGTERM ve suspend/resume davranışı sağlayıcı ve yetki durumuna bağlı. | BLOCKED | Daemon/systemd ve fiziksel donanım, sonlandırma ve uykudan sonra gerçek Auto durumu ve örnek nesli. |
| P1-07 | Servis devri ve eski IPC yanıtları, özel D-Bus testi. | PASS | ControlClient/daemon. Kurulu systemd geçişi paket kabulünde açık. |
| P1-08 | Uzun koşuda 375 ms aşıldı. | FAIL | Daemon ve VM operatörü, ortak zaman çizelgesi ve karşılaştırılabilir 30/120 dakikalık koşular. |
| P1-09 | Üretim Polkit, SELinux, Secure Boot. | BLOCKED | Paket/imaj, izole Fedora 44 enforcing ve imza zinciri kabulü. |


SIGTERM, self-pipe ve Qt bildirimcisi üzerinden normal çıkışı başlatır. Daemon kapanışında bekleyen istekler iptal edilir. FanController kendi manuel yazma girişimi varsa Auto dönüşünü dener. Fiziksel geri okuma ve bağımsız RPM P0-02 kapsamında. logind uyku sinyali kontrol hedefi revizyonunu ilerletir ve güç profili ile uyanış GPU önbelleğini geçersiz kılar. Fiziksel uyku geçişi P1-06 kapsamında.

## Son aday kararı

Önizleme için donanım ve ayrıcalık kapısı yapı düzeyindedir. Ayrı hedef, Control1 ve legacy D-Bus, Polkit, helper, sistem hizmeti, profile ve otomatik geri yükleme kodunu derleme/payload dışında bırakır. Tam ürünün P1 riskleri kendi kabulünde açık. D-Bus testleri 60 s, ilgili QML testleri 30 s ve fixture termal örnekleme sınırı 375 ms ile yürütüldü. 250 ms daemon hedefinde sabit kapasiteli kayıt, üretim kontrol akışındaki yetki veya cihaz sözleşmesini değiştirmiyor.

Sayısal PID ile öncelik değişimi ve ayrıcalıklı fallback işlemleri P1 olarak açık kalır. Pidfd destekli doğrudan sinyal yolu kendi kapsamındadır. GPU/PCI/DRM/hwmon ve depolama için fiziksel kimlik kanıtı gerektiren kontrol aynı şekilde açık. Geçerli fixture sonucundan fiziksel geri okuma veya bağımsız güvenli durum çıkarılamaz. [Fiziksel protokol](PHYSICAL-HARDWARE-TEST-PLAN.md) · [Önizleme](READ-ONLY-PREVIEW-CHECKLIST.md)

Son adayın 12 kısa koşusunda yapay sıcaklık eşiği enjeksiyonundan doğrulanmış fixture PWM sonucuna kadar **204–262 ms** ölçüldü. Tüm örnek aralıklarının en yükseği **287 ms**. Makbuzlar `build/roc-rc-001/closure/regression/thermal-*.log` altında. P0 fiziksel kapısında bağımsız ölçüm geçerlidir.
