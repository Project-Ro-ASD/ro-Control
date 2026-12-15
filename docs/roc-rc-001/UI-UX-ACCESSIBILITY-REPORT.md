# Final UI/UX & Accessibility Report

| Kapsam | Kanıt ve ortam | Sonuç |
| --- | --- | --- |
| Ana/alt sayfalar, butonlar, popup, dialog ve bildirim | Önceki UI-006 R1–R4 hedefli görsel kanıtı ve mevcut CTest. [R4](../ROC-UI-006-R4-RESULTS.md) | PASS |
| QML, Drivers, Cooling | Release ve Debug, 1 / 1,25 / 1,5 / 2 Qt ölçeği, QML 59/59 ve DriverPage 10/10. CoolingDialogs 7/7 her iki CTest’te. | PASS |
| Hareket, tema, hata ve boş durum | Reduced Motion ve QML tema/fixture kapsamı, önceki koyu/açık ve adaptif görüntüler. [Görsel kabul](../roc-ui-006/VISUAL-ACCEPTANCE.md) | PASS |
| Sağ üst Control Service | Ayrı servis durumları ve Control1 sahip devri fixture. Gerçek sistem aktivasyonu paket kabulünde. [Servis durumu](../roc-ui-006/SERVICE-STATUS.md) | PASS |
| Küçük, 4K ve ultrawide | 1024×768 Türkçe Reduced Motion, 3840×2160 Almanca ve 3440×1440 İspanyolca sistem teması aday görüntüleri. Offscreen yazılım çizimi. | PASS |
| RTL ve uzun metin | Almanca 1280×800 zorlanmış RTL, dört rota. Sağdan sola dil ve bütün diyalogların redaksiyonu açık. | PASS |
| Ana dil redaksiyonu | Katalog kapsamı dil başına 1.739/1.739. Almanca Drivers ekranında Ro-Store durum ayrıntısı İngilizce kaldı, backend sabit mesajı QML katalog sayımına dahil değil. | NOT TESTED |
| Orca, klavye ve kontrast | Yerel odak testleri mevcut. Tüm rotaların gerçek Orca ve temalarla erişilebilirliği açık. | BLOCKED |
| Fiziksel Wayland/GPU ve yenileme | R3 performans makbuzu offscreen yazılım çizimi. | BLOCKED |

Plasma ve erişilebilirlik sorumluları kurulu paketi GPU hızlandırmalı Wayland oturumunda doğal 60 Hz ve en az bir yüksek yenileme hızında ölçer. Aynı rota/animasyon profili, 4K ve ultrawide, dört ölçek ve minimum pencere ile sunum kare zamanı, düşürülmüş kareler ve etkileşim gecikmesini kaydeder. Klavye ile bütün rotalar, diyalog odak dönüşü, Esc, görünür odak, ad/rol/durum anonsu ve tema durumlarında kontrast denetlenir. Uzun metin, sağdan sola yön, sistem tema değişimi ve servis durumları gerçek oturumda kontrol edilir. Ana dil gözden geçirmesi katalog sayımından ayrı kaydedilir.


## Adayın yerel örneklemesi

QML testleri grafik klavye gezinmesini, süreç onayı Escape/odak davranışını, rapor biçimi klavye seçimini ve RTL açılır menü odağını doğruladı. Erişilebilir adlar teşhis filtrelerinde ve telemetri kontrol fixture’larında gözlendi. Ana, ikincil ve vurgu üstü metin için açık tema kontrastı sırasıyla 16,23 / 6,19 / 6,78, koyu tema 14,16 / 7,14 / 7,04. Denetim kenarı ve kart yüzeyi 3,66 ve 4,27. Sabit tema renk çiftleri belirtilen metin ve grafik kontrast eşiklerinin üstünde. Sistem paleti, tüm durum kombinasyonları ve Orca **BLOCKED**. [WCAG metin kontrastı](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html) · [WCAG arayüz kontrastı](https://www.w3.org/WAI/WCAG22/Understanding/non-text-contrast.html)

İlk aday görüntü çalıştırmasında sandbox, QLocalServer soketini engelledi. Sandbox dışı ilk çalıştırmada eski R2 probu açık/koyu rota dizisini Power sayfasında kod 6 ile kesti. Güncel Power sayfası süreç izleme gerektiriyor. Probun beklentisi kaynak sözleşmesiyle eşlendi. İki çalıştırmanın günlükleri build/roc-rc-001/visual ve build/roc-rc-001/visual-escalated altında, güncel prob build/roc-rc-001/visual-updated-probe altında.

Güncel prob ile altı senaryo çıkış kodu 0. Açık ve koyu temada 15’er rota, küçük pencere, 4K ve RTL için dörder rota, sistem temalı ultrawide için üç rota, toplam 45 PNG. Yardımcı prob yalnız test çıktısı dizininde güncellendi. Fiziksel ekran ve FPS kabulü **BLOCKED**.

## Birleşik RC adayı d0ebf74

Üst Qt içerik başlığı ve bar yerleşim alanı kaldırıldı. Bağlantı durumu System Health ve Services’ta, Cooling’de bağlantıya ihtiyaç duyulan yerde gösteriliyor. Aksiyon aynı `ControlClient.probeConnection()` yoluna bağlı. Bekleyen bağlantıda retry devre dışı. QML fixture başsız kabuğu, yerel klavye aktivasyonunu ve hızlı rota geçişlerini ölçtü. Mevcut yerel tekrar deneme ve Control1 sahip devri regresyonları geçti.

System Health kartları 16 dp tema boşluğuna indi ve ilgili sayfaya geçiş düşük ağırlıklı eylem oldu. Ham hedef kimliği teknik ayrıntıda. Kritik/uyarı/bilgi/normal/bilinmiyor etiketleri ve filtreleri korunuyor. Cooling profil kartlarının altı seçeneği mevcut FanController sözleşmesine bağlı. Adaptif grid, tema ikonları, çok satırlı açıklama, focus, basılı ve uygulanabilirlik durumları kullanıyor. Aktif profil backend okumasından geliyor.

Power kartında GameMode ve güç sağlayıcısı sorguları farklı kapsama sahip. Bağlamlarında `Refresh GameMode` ve `Refresh power information` olarak adlandırıldı. Uzun D-Bus sağlayıcı kimliği detay açılımında. Aktif güç profili ortak seçili görünümde ve doğrulanmış geri okumaya bağlı. Local AI kompakt Refresh/Deep Probe kullanıyor. Son kontrol zamanı ayrı metadata. Mimari, fiziksel çekirdek ve mantıksal işlemci sayısı ayrı satır, bilinmeyen değerler çevrilebilir.

Dört ölçekte Release ve ASan/UBSan QML 59/59, DriverPage 10/10 ve CoolingDialogs 7/7. Varsayılan başlık kaldırmanın sağladığı 52 dp, örnek ekranlar, kompakt ölçüler ve eylem kapsamları ayrı belgelerde kaydedildi. Eşlenmiş görüntülerde Local AI’nin mevcut `DetailRow` uzun etiketleri dar sütunda sözcük içinde bölebiliyor. Wayland büyütme ve geri yükleme ile Cooling, MOK ve AI dialog örnekleri geçti. Kursörle tüm hover/pressed durumları, doğal RTL, fiziksel Orca ve son kullanıcı onayı açık. [Görsel karşılaştırma](UI-VISUAL-BEFORE-AFTER.md) · [Eylem envanteri](BUTTON-AND-ACTION-INVENTORY.md) · [Yerelleştirme](LOCALIZATION-QUALITY-REPORT.md)
