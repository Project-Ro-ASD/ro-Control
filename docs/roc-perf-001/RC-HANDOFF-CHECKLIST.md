# RC Handoff Checklist

| Kabul kapısı | Sonuç |
| --- | --- |
| Yerel başlangıç zinciri ve R4 teslim kanıtları | PASS |
| Uygulama performans hedefleri | FAIL. Tam envanter ve fiziksel performans kapıları açık. |
| Profil amaçları ve kalıcı tercih | PASS. Yerel ve fixture. |
| Geçici sağlayıcı talepleri | PASS fixture, BLOCKED fiziksel ve üretim. |
| Yerel GameMode ve uygulama kimliği | PASS. D-Bus ve pidfd fixture. |
| Gerçek NVIDIA, AMD ve Intel GPU ve OEM | BLOCKED |
| Fiziksel AC/batarya, üretim Polkit/SELinux, Secure Boot | BLOCKED |
| Daemon stall/kill ve bağımsız fiziksel termal koruma | BLOCKED |
| Canlı Sentinel runtime ve inference oturumu | BLOCKED |
| Plasma Wayland, gerçek KNotification ve ekran okuyucu | BLOCKED |
| Yerel ve Proton oyunları için GameMode açık/kapalı | BLOCKED |
| Genel RC ve ürün kabulü | BLOCKED |

Fiziksel kabul, NVIDIA/AMD/Intel ve entegre/harici GPU kombinasyonları üzerinde ayrı çalıştırılır. Eşlemede aynı sürücü ve oyun sürümü, aynı sahne, grafik ayarı, çözünürlük, güç kaynağı, ısınma süresi ve tekrarlanan sıra kullanılır. Plasma Wayland’da en az iki yenileme hızı, AC/batarya, native/Proton ve kullanıcı onaylı GameMode açık/kapalı kombinasyonları izlenir. Ortalama FPS, kare zamanı dağılımı, düşük yüzdelik FPS, CPU/GPU yükü, sıcaklık ve ayrı güç sayaçları birlikte kaydedilir. Sistem değişiklikleri ancak doğrulanmış sağlayıcı ve kullanıcı onayıyla fiziksel kabul ortamında yapılır.

Güvenlik kapısı 250 ms daemon çalışma hedefini, 375 ms fixture kabulünü, 60 s D-Bus ve 30 s QML sınırlarını ayrı izler. Tarihsel 500, 552 ve 603 ms sapmalarının nedenleri ve fiziksel termal kapı açıkken ROC-RC-001’e geçiş **BLOCKED**.
