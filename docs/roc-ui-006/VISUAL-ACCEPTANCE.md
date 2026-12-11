# Görsel kabul

Fedora 45 aarch64, Qt 6.11.2, offscreen yazılım çizimi. Kaynak GUI normal kullanıcıyla, geçici XDG profili ve kapalı sistem veri yolu altında çalıştırıldı. Ekrandaki canlı sayılar çekim anına ait. Görsel PASS, incelenen görüntünün koşullarına aittir.

| Ekran ve koşul | Başlangıç kapsamı | Kabul |
| --- | --- | --- |
| Overview, Diagnostics, Hardware, System Monitor, Live Telemetry | 1280 × 800 açık ve koyu. Üst şerit, navigasyon, grafik ve kart yerleşimi incelendi. | PASS |
| Drivers/Firmware, Cooling ve Power | 1280 × 800 açık ve koyu. Görünür bölümler ve Cooling bağlantı açıklaması incelendi. | PASS |
| Local AI, Services, Logs, Ecosystem ve Settings | 1280 × 800 açık ve koyu. Sentinel paket yokluğu, servis ve günlük boş durumları, tema yüzeyleri incelendi. | PASS |
| Monitor depolama ve ağ, telemetri alt görünümleri, teşhis olayları | Açık ve koyu temada boş durumlar, eksenler, seçili sekmeler ve liste yerleşimi incelendi. | PASS |
| Local AI modeller, runtimes, izinler ve teşhis önizlemesi | Açık ve koyu tema. Önizleme klavyeyle açıldı ve kapatma eylemi görünür. | PASS |
| Türkçe dar, Almanca geniş | 1024 × 768 TR ve 1920 × 1080 DE. Overview’da iki/dört metrik sütunu, dar Cooling ve global servis metni incelendi. | PASS |
| Sentetik RTL | Qt aynalamasında kabuk ve sayfa okunabilir. Düzeltme sonrası Now etiketi en yeni Canvas örneğiyle aynı uçta. | PASS |
| 960 × 600 Almanca ve %200 | Uzun konu adları, servis şeridi ve iki metrik sütunu incelendi. %200 çekim 1920 × 1200 fiziksel piksel. | PASS |
| Firmware sağlayıcı durumu | Firmware bölümü kaydırılarak gösterildi ve ölçülen yatay taşma 0. Sağlayıcı bus yolu erişilemedi. | PASS |
| OEM | Sağlayıcı rotayı gerçek oturumda açmadı. Qt fixture ayrı. | BLOCKED |
| 1366 × 768 ve 2560 × 1080 | Overview karşılaştırmalı yerleşim incelemesi. Yerleşim sığdı. | PASS |
| 3840 × 2160 içerik yoğunluğu | Başlangıç ve sonuç Overview metrik ve bilgi kartları aşırı geniş. Ekranın alt yarısı ölçüm alanı olarak kullanılmıyor. | FAIL |
| Canlı Services ve Logs | ro-control sistem birimi ve journal hostta mevcut değil. | BLOCKED |
| Services ilk bağlantı metni | Boş bus koşulunda eski systemd banner'ı "connection was lost" gösteriyor. Önceden başarılı bağlantıya ilişkin kanıt yok. | FAIL |
| Fiziksel DPI, KDE Wayland, Orca | Fiziksel oturum kanıtı yok. | BLOCKED |

İlk çekimde OEM hedefi rotadan reddedildi. Sağlayıcıya bağlı hedef matristen çıkarıldı ve erişilebilir rotalarla aynı koşullarda başlangıç yeniden alındı.

## Başlangıç ve sonuç

[Tüm ana görünümler, açık](screens/main-light.webp) · [Tüm ana görünümler, koyu](screens/main-dark.webp) · [Alt görünümler, açık](screens/details-light.webp) · [Alt görünümler, koyu](screens/details-dark.webp) · [Uyarlama ve RTL](screens/adaptive.webp)

74 başlangıç ve 80 sonuç PNG karesi alındı. Tam çözünürlükte yerel kareler `build/roc-ui-006/before/` ve `build/roc-ui-006/after/` altında. Canlı ölçüm değerleri, tazelik ve günlük satırları yakalama anına göre değişir.
