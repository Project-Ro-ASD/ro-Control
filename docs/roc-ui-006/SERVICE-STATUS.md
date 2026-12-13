# Servis durum matrisi

ControlClient GUI'de Control1 nesnesini asenkron introspection ile doğrular. Sistem bus aktivasyon kaydı aynı systemd birimine yönelir. Kullanıcı birimi uyumluluk köprüsüdür. Sistem biriminin `Type=dbus` ve mevcut BusName sözleşmesi, Polkit kararları ve daemon sıcaklık döngüsü korunur.

| Semantik | Kanıt ve etkisi | Kabul |
| --- | --- | --- |
| Connected | Control1 arayüzü ve FanCapabilities, FanStatus, PowerStatus yöntemleri gözlendi. Mevcut yetki/doğrulanmış hedef denetimleri ardından çalışır. | PASS |
| Connecting / Reconnecting | Asenkron doğrulama sürüyor. Retry yeni istek başlatamaz. | PASS |
| Disconnected | D-Bus sahibi kayboldu. Fan/güç politikaları sınırlı. Sahip tekrar geldiğinde doğrulama yinelenir. | PASS |
| Unavailable | Bus veya Control1 yanıtı erişilemiyor. Kök nedeni servis durumu ve günlükler belirler. | PASS |
| Unauthorized | D-Bus erişimi reddedildiyse bağlantı seviyesinde. Polkit reddi işlem sonucudur ve bağlantıyı düşürmez. | NOT TESTED |
| Incompatible | Uç nokta arayüzü veya beklenen yöntemler eksik. | PASS |
| Limited | Control1 kopuşu ve yeniden bağlantısı sırasında yerel CPU örnek akışı sürdü. | PASS |
| Not installed / Not running | İsteğe bağlı bileşenlerde paket/çalışma kanıtı Sentinel ve ekosistem sağlayıcılarına aittir. Control1 bus yokluğundan paket sonucu türetilmez. | NOT TESTED |
| Unsupported / Not applicable | Sağlayıcı yeteneği ve donanım envanteri. | NOT TESTED |
| Missing / Stale | Ölçüm geçerliliği ve yaşına bağlı. | NOT TESTED |
| Unknown | UI henüz bağlantı kanıtı almamış. | NOT TESTED |

Geçici CMake kurulumu dosya yerleşimi, kontrollü Control1 sahibi ve GUI kopuşu **PASS**. Üretim RPM aktivasyonu ve Polkit zinciri **BLOCKED**. Kaynak hedefinin varlığı üretim ana makinesindeki birim ve paket durumu için kanıt sayılmaz.

## ROC-UI-006-R2

R2, her systemd kapsamı için doğrulanmış envanter geçmişi ekler. Bus bağlantısı, sahiplik ve erişilebilir liste ayrı kanıtlardır. Control1 okuma imzaları bağlantı sırasında doğrulanır. [R2 sonuç raporu](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

Services fixture’ı System ve User kapsamı için başlangıç, destek/erişim kanıtı, kopuş, yeniden bağlanma, boş liste, hata ve klavye durumlarını kapsar. Control1 sahip devri ayrı iki süreç testinde çalışır. Firmware ve OEM desteği, journal yetkisi ve isteğe bağlı Sentinel/RO Store sözleşmeleri ayrı veri kaynaklarına bağlı. Tüm sağlayıcılarda her state’in görsel çapraz kapsamı **NOT TESTED**. Gerçek üretim aktivasyonu **BLOCKED**.
