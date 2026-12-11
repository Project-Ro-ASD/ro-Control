# Diğer RO uygulamalarına entegrasyon gereksinimleri

- **Mevcut kanıt**. ro-ScreenShot `2cd225af5dd130b413ec33c2db304926949ef7ff`, 1.0.0, `org.ro_asd.ro_screenshot.desktop`, `ro-screenshot` ve yerleşik galeri masaüstü eylemi. Bu eylem ekran yakalama uygulamasının kendi sözleşmesidir. Bağımsız RO Gallery’ye eşdeğerliği doğrulanmadı.
- **Açık kaynak bağımlılığı**. RO Dolphin, Launcher, Gallery, Terminal, Mobile, Calculator ve Music ekipleri, entegrasyon ihtiyacı varsa doğrulanabilir kaynak commit’i, masaüstü/AppStream kimliği, paket ve mimarileri, standart aktivasyon biçimi ve gerekiyorsa dar salt okunur yetenekleri bildirsin. Mevcut durumda zorunlu depend veya ortak IPC gereksinimi doğrulanmadı.
- **Kabul ve sınır**. Normal kullanıcı oturumunda uygulama var/yok, etkinleştirme başarısızlığı, desteklenmeyen yönlendirme ve çevrimdışı çalışmayı test edin. İzin sınırı çağıran ve çağrılan uygulamada korunur. Mobile bu kapsamda ağ kontrolü veya ayrıcalıklı sistem işlemi almaz.
