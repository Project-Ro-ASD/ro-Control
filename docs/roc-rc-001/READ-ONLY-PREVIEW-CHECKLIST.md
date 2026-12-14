# Read-Only Preview Acceptance Checklist

**BLOCKED**. Ayrı ro-control-preview RPM’i, ayrı masaüstü ve kullanıcı servis kimliği, ayrı XDG veri alanı ve ayrı GUI hedefi önerilir. Preview GUI’si yalnız keşif/okuma, rapor ve telemetri nesnelerini bağlar. İsteğe bağlı önizleme servisi ayrı D-Bus adı altında salt okunur sözleşme sunar ve ayrıcalıksız kullanıcı biriminde çalışır. Üretim Control1/legacy adları için aktivasyon kurulmaz. Telemetri sağlayıcılarını yazabilen denetleyicilerden ayrı derle, GUI/CLI ortak yazma eylemlerine bağlantıyı çıkar ve paket dosya listesine yardımcı ya da Polkit eylemi ekleme.

| Giriş | Mevcut tam paket incelemesi | Önizleme kapanış testi | Sonuç |
| --- | --- | --- | --- |
| Control1 | Fan modu/hızı/eğrisi, eşik, reset, güç limiti, preset, persistence, saat ofseti yazma yolları mevcut. | Kurulu paket introspection ve yetkili/yetkisiz negatif test. Üretim adının aktivasyonunu ve fixture yazmasını sıfır doğrula. Preview okumaları başarılı. | BLOCKED |
| Legacy D-Bus | Yazma slotları ve sistem aktivasyonu mevcut. | Legacy isim/path ve yöntemler yok, servis başlayamıyor. Sıfır fixture yazımı. | BLOCKED |
| CLI | Aynı yürütülebilir dosyada işlem ve daemon girişleri var. | Preview CLI yalnız okuma komutları sunar. Mutasyon ve daemon seçenekleri hatayla çıkar. | BLOCKED |
| Helper/Polkit | Tam RPM helper ve Polkit eylemleri kuruyor. | RPM dosya ve yetenek envanteri, ilgili action/PKExec yok, eski yardımcı çalıştırılmıyor. | BLOCKED |
| GUI doğrudan | QML fan, güç ve sürücü arka uçlarına erişebiliyor. | Nesne kaydı ve komut iziyle doğrudan ve klavye yollarından aygıt/servis/depolama/süreç/paket etkisi sıfır. | BLOCKED |
| Başlangıç | Tam servis kontrol nesnelerini kuruyor ve politika okuyor. | İzole XDG ve sağlayıcı fixture, başlatma/çıkış/restart boyunca mutasyon yok. | BLOCKED |
| Ayar/politika ve profiller | Önceki ayarlar, uygulama profili yaşam döngüsü ve zamanlanmış geri yükleme var. | Önceki tam paket durumu ayrı alanda kalır. Eski/manuel politika, yeniden başlatma, sahip devri, uyku ve tetikleme sıfır yazım. | BLOCKED |
| Eski paketler | Aktif eski servis, yerel kurulum, eski helper/Polkit/activation preview dışında kalabilir. | Tam paketle RPM çakışması. Geçişte üretim adlarını, systemd override ve çalışan süreçleri denetle. Kalıntı varsa geçiş kabulünü durdur. | BLOCKED |

Tam paketten geçiş öncesi fiziksel Auto/default durumu operatör tarafından doğrulanır. Preview geçişi kendi adına donanım reseti yapmaz. Temiz kurulum, eski paket geçişi, kaldırma ve geri dönüş testlerinde sysfs ve yardımcı çağrıları izlenir. GUI görünürlüğüyle birlikte paket içeriği, çalışan süreçler ve dışarı açılan IPC sözleşmesi sınanır.
