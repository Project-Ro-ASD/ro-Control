# Application Profile Lifecycle

Uygulama kimliği ve profil amacı tercihleri yerel arayüzde kullanılabilir. **BLOCKED** olan kapı canlı geçici güç talebi ve otomasyondur. Üretim gözlem modunda sağlayıcıya hold gönderilmez. Hold uygulaması ve otomatik akış yalnız izole fixture kurulumunda etkin. GameMode sorgusu gözlem düzeyindedir. Fedora konuğundaki TuneD PPD 0.23, `HoldProfile`, `ReleaseProfile` ve `ProfileReleased` arayüzlerini yayınlıyor. Kurulu uygulama cookie sahibini denetliyor ve güç tasarrufuna öncelik veriyor. Yetki, fiziksel güvenlik, güvenli süreç hedefi ve canlı geri dönüş davranışı henüz kabul edilmedi.

| Tasarım koşulu | Gerekli sözleşme |
| --- | --- |
| Kimlik ve onay | Kullanıcının seçtiği masaüstü kimliği, Flatpak kimliği veya Steam App ID kalıcı tercih olur. Çalışan örnek ayrı doğrulanır. PID yeniden kullanımına karşı sağlayıcıyla uyumlu süreç kimliği gerekir. |
| Amaç ve eşleme | System Default, Balanced, Gaming, Performance, Development, Power Saver, AI Workload ve Custom uygulama amaçlarıdır. Eşleme yalnız sağlayıcının ilan ettiği profil ve doğrulanmış platform yeteneğine yapılır. |
| Başlatma | Varsayılan kapalı. Açık kullanıcı onayı, güncel AC/batarya ve termal durum, desteklenen sağlayıcı profili ve benzersiz servis sahibi gerekir. Başarı sağlayıcı yanıtıyla doğrulanır. |
| Sahiplik | Geçici talep uygulama örneği, sağlayıcının benzersiz adı, bağlantı nesli ve sağlayıcı makbuzuyla ilişkilendirilir. Aynı talebin tekrarları birleştirilir. Başka istemcinin GameMode kaydı veya PPD cookie’si ro-Control sahipliği sayılmaz. |
| Eşzamanlılık | Sağlayıcı çakışma kuralı uygulanır. Upstream PPD’de güç tasarrufu hold’u performans hold’una önceliklidir. TuneD PPD, PPD’nin bu davranışıyla canlı testten geçirilmelidir. |
| Sonlanma | Doğrulanmış normal veya beklenmeyen kapanıştan sonra yalnız ilgili sahip olunan makbuz bırakılır. Eski sistem profiline yazmak yerine sağlayıcının geri dönüşü ve geri okuması izlenir. |
| Manuel değiştirme | Dışarıdan kullanıcı değiştirmesi ve `ProfileReleased` talebi geçersiz kılar. Sonradan gelen eski bekleme yanıtı başarı olarak yayınlanamaz. |
| Bağlantı ve platform | Sahip kaybı, suspend/resume ve AC değişiminde mevcut snapshot geçersizleşir. Yeniden keşif ve destek doğrulaması yapılır. Önceki sahip veya hedef için kayıtlı değerle otomatik yazma yapılmaz. |
| Termal koruma | HealthGuard ve daemon koruması profil politikasından bağımsızdır. Termal güvenlik belirsizliğinde otomasyon kapısı kapalı kalır. |

Fixture talep, iptal, çoklu uygulama, manuel değişiklik, suspend, süreç kapanışı ve termal önceliği doğrular. Canlı sağlayıcıda geri dönüş ve fiziksel güvenlik **BLOCKED**. [PPD HoldProfile ve ReleaseProfile sözleşmesi](https://upower.pages.freedesktop.org/power-profiles-daemon/gdbus-org.freedesktop.UPower.PowerProfiles.html)
