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

## ROC-UI-006-R2

Karşılaştırma referansı `b90e350` ilk tur Release GUI ikilisi. Fedora 45, Qt 6.11.2, offscreen software render. 90 başlangıç ve 96 aday tam çözünürlüklü PNG dosyası `build/roc-ui-006-r2/before/` ve `build/roc-ui-006-r2/after-final/` altında. Ölçek belirtilmeyen çözünürlüklerde pencere boyutu ve görüntü boyutu aynı. %125, %150 ve %200 dosyaları 1280 × 800 mantıksal pencerenin sırasıyla 1600 × 1000, 1920 × 1200 ve 2560 × 1600 fiziksel piksellerini içerir.

| Koşul | İncelenen görünüm | Karar |
| --- | --- | --- |
| 1024 × 768, 1280 × 800, 1366 × 768 | Overview sütun kırılımı, Services ve navigasyon. Türkçe dar pencere, açık ve koyu tema örnekleri. | PASS |
| 1920 × 1080, 2560 × 1440, 2560 × 1080 | Overview dört metrik sütunu, okunabilir veri kartları, geniş grafik ve ultrawide örneği. Almanca uzun etiketler 1920 × 1080. | PASS |
| 3840 × 2160 mantıksal | Overview üst içerik sınırı ve dört dengeli kart. Çalışma alanı, kartların ve ölçüm satırlarının 4K boyunca uzamasını sınırlar. | PASS |
| %100, %125, %150 ve %200 | Overview ve Services görsel örnekleri. Tam sayfa ve kontrol çapraz matrisi açık. | NOT TESTED |
| Sentetik RTL | Overview, Cooling, Drivers, Local AI ve Settings. Doğal dil ve ekran okuyucu kabulü açık. | NOT TESTED |
| Durum, dialog ve OEM | Services fixture durumları, Local AI önizlemesi ve OEM fixture'ları. Her dialog, bildirim ve hover/pressed/disabled görsel kombinasyonu açık. | NOT TESTED |
| Fiziksel GPU, OEM, Wayland ve doğal yenileme hızı | Yazılım çizimi çalışma alanı. Fiziksel ekran, Orca ve 60 FPS kanıtı eksik. | BLOCKED |

### Önce ve sonra

- [4K](r2-screens/overview-4k.webp), [ultrawide](r2-screens/overview-ultrawide.webp), [2560 × 1440](r2-screens/overview-2560.webp) ve [1920 × 1080 Almanca](r2-screens/overview-de-large.webp)
- [1366 × 768](r2-screens/overview-1366.webp), [1280 × 800](r2-screens/overview-dark.webp) ve [1024 × 768 Türkçe](r2-screens/overview-tr-small.webp)
- [%125](r2-screens/overview-scale-1.25.webp), [%150](r2-screens/overview-scale-1.5.webp) ve [%200](r2-screens/overview-scale-2.webp)
- [Açık tema başlangıç 1](r2-screens/before-light-1.webp), [başlangıç 2](r2-screens/before-light-2.webp), [aday 1](r2-screens/after-light-1.webp) ve [aday 2](r2-screens/after-light-2.webp)
- [Koyu tema başlangıç 1](r2-screens/before-dark-1.webp), [başlangıç 2](r2-screens/before-dark-2.webp), [aday 1](r2-screens/after-dark-1.webp) ve [aday 2](r2-screens/after-dark-2.webp)
- [4K başlangıç 1](r2-screens/before-4k-1.webp), [başlangıç 2](r2-screens/before-4k-2.webp), [aday 1](r2-screens/after-4k-1.webp) ve [aday 2](r2-screens/after-4k-2.webp)
- [Firmware, Diagnostics dialog ve Overview alt bölümü](r2-screens/details-after.webp)
- [RTL ve durumlar başlangıç](r2-screens/states-before.webp) ve [aday](r2-screens/states-after.webp)
- [Services](r2-screens/services-fixtures.webp) ve [OEM](r2-screens/oem-fixtures.webp) test verisi

[Güncel kabul matrisi](../ROC-UI-006-R2-RESULTS.md)

## ROC-UI-006-R3

Fedora aarch64 sanal makine, Qt Quick offscreen ve software backend. Ana galeri 1280 × 800 açık ve koyu, küçük 1024 × 768 TR, DE 1600 × 900, sentetik RTL, 3840 × 2160 ve 2560 × 1080. 1, 1.25, 1.5 ve 2 ölçekleri yakalandı. Ana rota kareleri ilk R3 derlemesinden, açılır menü palet ve RTL kareleri son adaydandır. Bir ekranın yakalanması tek başına bileşenin kabulü sayılmadı.

| İncelenen görünüm | Karar | Kanıt |
| --- | --- | --- |
| Overview içerik genişliği, dar kabuk, 4K, ultrawide ve dört ölçek | PASS | [Yerleşim kareleri](r3-screens/adaptive.webp) |
| Temel rota ve alt görünümlerde açık/koyu yerleşim | PASS (gösterilen temel ekranlar). Gizli, bekleyen ve dinamik eylemler **NOT TESTED**. | [Açık](r3-screens/routes-light.webp) · [Koyu](r3-screens/routes-dark.webp) |
| Hardware raporu Cards ve Code/Export, TR/DE, %200 ve açılır menü | PASS (gösterilen varyantlar). Koyu tema seçili satırı ve sentetik RTL’de kapalı/açık metin hizası son adayda incelendi. | [Rapor kontrolleri](r3-screens/report-controls.webp) |
| Sürücü modal yerleşimleri | PASS (restart, current driver, source switch, license ve MOK koyu örnekleri). İçi doldurulmuş driver action transaction, tüm dil ve tema varyantları **NOT TESTED**. | [Driver dialogları](r3-screens/driver-dialogs.webp) |
| Firmware ayrıntı alt görünümü | PASS (sahte fwupd aygıtı, LVFS adayı ve batarya engeli). Sağlayıcının teknik durum kodlarının yerelleştirilmiş kullanıcı metnine dönüşümü **FAIL**. | [Firmware fixture](r3-screens/firmware-fixture.webp) |
| GPU süreç iptal/odak ve hata, CPU öncelik onayı | PASS (açık tema fixture). Tüm boyut/tema kombinasyonları **NOT TESTED**. | [Süreç dialogları](r3-screens/process-dialogs.webp) |
| Services ilk bağlantı, kopuş, yeniden bağlanma, erişim reddi, boşluk ve klavye; OEM salt okunur, kontrol yokluğu, araç eksikliği, hatalı sağlayıcı ve onay | PASS (gösterilen fixture durumları) | [Services ve OEM](r3-screens/services-oem.webp) |
| Logs seçili filtre, klavye focus, sayfalama beklerken disabled, yükleniyor, boş, yetki reddi ve hata | PASS (gösterilen fixture durumları). Native kaydet dialogu ve bütün çip etkileşimleri **NOT TESTED**. | [Log durumları](r3-screens/logs-states.webp) |
| OEM dialog açılışı, kapanışı ve sidebar | PASS (gözlenen durum geçişleri). Örnek kare dizileri, gerçek zamanlı video ve fiziksel kare hızı ölçümünden farklıdır. | [Açılış](r3-screens/dialog-open.webm) · [Kapanış](r3-screens/dialog-close.webm) · [Sidebar](r3-screens/sidebar.webm) |
| Cooling donanım sihirbazı ve Curve Studio, tüm bildirim varyantları, hover/pressed matrisi, her alt rota × dil × ölçek × tema | NOT TESTED | [Bileşen denetimi](BUTTON-POPUP-AUDIT.md) |
| Orca, gerçek GPU / 60 FPS ve fiziksel DPI | BLOCKED | [Performans](PERFORMANCE.md#roc-ui-006-r3) |

Ham kareler `build/roc-ui-006-r3/screens/`, fixture kareleri `service-fixtures/`, `oem/`, `process-fixtures/` ve `log-fixtures/` dizinlerinde.
