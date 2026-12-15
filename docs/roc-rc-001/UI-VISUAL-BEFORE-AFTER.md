# UI Visual Before/After Comparison

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Önce `d26e575` Release SHA-256 `cd943cff4369c2d8f2cfc81534f0936f15afe1ade11d628bb8ea6c238d16b29a`. Sonra `d0ebf74` Release SHA-256 `1d3e5ed227a1f87494fdae545939a1af339e481bbbe51e325bb8a4c71ce08701`. Her eşleşmede aynı Qt yakalama probu, tema, mantıksal pencere, ölçek ve sanal donanım kullanıldı. Telemetri ve saat canlı olduğundan örnekler değişebilir. Özel D-Bus adresleri gerçek servis kontrolünü devre dışı bırakır. Ekran görüntüleri Qt’nin çalışan pencere render’ından alınmıştır.

| Senaryo | Mantıksal boyut ve ölçek | Yaklaşık çıktı | Tema, dil ve rotalar |
| --- | --- | --- | --- |
| Dark | 1280×800, %100 | 1280×800 | EN, tüm ana rotalar, GPU ve üç Local AI alt görünümü, rapor dialogu. |
| Light | 1280×800, %100 | 1280×800 | DE, aynı rota seti. |
| Small | 1024×768, %100 | 1024×768 | TR, Reduced Motion, Overview/Drivers/Cooling/Power/AI/System Health. |
| 1080 | 1536×864, %125 | 1920×1080 | DE, Overview/Drivers/Cooling/Power/AI/Services. |
| 1440 | 1707×960, %150 | 2561×1440 | ES, Overview/AI/System Health/Settings. |
| 4K | 1920×1080, %200 | 3840×2160 | DE, Overview/Hardware/Telemetry/Cooling/AI/Settings. |
| Ultrawide | 3440×1440, %100 | 3440×1440 | ES, sistem teması, Overview/Drivers/Power/Ecosystem/Settings. |
| RTL | 1280×800, %100 | 1280×800 | DE, sentetik RTL, Overview/Drivers/Cooling/Settings. |

Makbuzlar ve tam boy PNG’ler `build/roc-rc-001/closure/visual/` altında. Sekiz eşlenmiş senaryoda görüntü başına aynı viewport ve rota kullanıldı. Scroll denetimi setinde panel mümkün olduğunda dibe kaydırıldı. Sayfa başlıklarının konumu için üst konum seti ayrıdır.

- Koyu tema genel görünüm (`../../build/roc-rc-001/closure/visual/comparisons/all-dark.png`)
- Responsive örnekler (`../../build/roc-rc-001/closure/visual/comparisons/responsive.png`)
- System Health önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/diagnostics.png`)
- Cooling önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/cooling.png`)
- Local AI donanım kartı önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/local-ai.png`)

1280×800 koyu tema ve %100 ölçekte Overview, Cooling ve Power içerik viewport’u **700 → 752** mantıksal piksel. System Health eklediği yerel bağlantı satırıyla liste viewport’u **485 → 489**. Aynı senaryoda yoğunlaştırılmış System Health listesinin ölçülen içeriği 5.274 → 4.614 mantıksal piksel. Ölçümler gerçek pencere üzerinde alınan viewport sonuçlarıdır. Kesin kart içeriği sağlayıcı durumuna bağlıdır.

Yerel kontrol porta ayrılan alanı, uzun çeviri ve gerçek cihaz bilgisiyle tekrar izle. Bu set restore/maximize geçişini, gerçek OEM kartlarını, her popup durumunu ve fiziksel pencere dekorasyonlarını kapsamaz. Rapora açma görünümü yakalandı. Curve Studio ve Cooling Wizard otomatik fixture kapsamındadır. Onaylanmış cihaz üstündeki görünümü ve son kullanıcı görsel kabulü açıktır.

Plasma Wayland üzerinde Qt yazılım çizimiyle ek sekiz kare alındı. 1.470×849 büyütülmüş ve 1.280×800 geri yüklenen pencere, System Health, Cooling Wizard, Curve Studio, MOK kılavuzu, tema menüsü ve Local AI teşhis önizlemesi incelendi. Curve Studio’da salt okunur fan fixture’ı kullanıldı. Önizleme, klavyeyle açıldı. İlk prob denemelerinin alt görünüm ayrıştırma hataları saklandı, düzeltilen prob sekiz kareyi çıkış kodu 0 ile tamamladı. Fiziksel ekran, yüksek yenileme ve Orca hâlâ açık.

- Wayland karşılaştırma sayfası (`../../build/roc-rc-001/closure/visual/comparisons/wayland.png`)
- Almanca Drivers durumu önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/drivers-top-de.png`)
- Power ve GameMode önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/power-top-de.png`)
- Local AI toolbar önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/local-ai-top-de.png`)

Koşullu OEM rotası aynı 1280×800 açık Almanca koşulda salt okunur ASUS fixture’ıyla ayrıca açıldı. Device and controls ile Capabilities and tools sekmelerinin önce/sonra görüntüleri incelendi. İngilizce fixture sağlayıcı metinleri işaretli test girdisidir. Fiziksel OEM kabulü ayrı. OEM önce/sonra (`../../build/roc-rc-001/closure/visual/comparisons/oem.png`)

## Yerel inceleme

`./scripts/review-rc-ui.sh` güncel `build/ro-control` ikilisini Wayland altında yalıtılmış inceleme ortamında açar. Mevcut önce/sonra seti, üst başlığın kaldırıldığı `d0ebf74` adayını gösterir. Navigation1 kapanışında ilgili değişiklikler Ro-Store eylemlerinin bekleme ve sonuç geri bildirimindedir. [Yerel inceleme başlatıcısı](../../scripts/review-rc-ui.sh)

Son yerel aday, aynı koyu tema ve 1280×800 pencerede sayfaların üst konumunda yeniden yakalandı. Karşılaştırmada eski global durum çubuğu solda görülüyor. Sağda System Overview ve Drivers sayfa başlıkları pencerenin üstünde başlıyor. Telemetri değerleri canlı örneklerden geliyor.

- Son adayın önce/sonra karşılaştırması (`../../build/roc-rc-001/local-integration/visual/before-after.png`)
- System Overview önce (`../../build/roc-rc-001/closure/visual/top-before/dark/overview-dark.png`) · System Overview sonra (`../../build/roc-rc-001/local-integration/visual/overview-final.png`)
- Drivers önce (`../../build/roc-rc-001/closure/visual/top-before/dark/drivers-dark.png`) · Drivers sonra (`../../build/roc-rc-001/local-integration/visual/drivers-final.png`)
- RO-ASD Ecosystem (`../../build/roc-rc-001/local-integration/visual/ecosystem-final.png`) · Local AI (`../../build/roc-rc-001/local-integration/visual/local-ai-final.png`)
