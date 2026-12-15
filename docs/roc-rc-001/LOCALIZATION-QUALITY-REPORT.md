# Localization Quality Report

`d0ebf74` kaynak adayının `src/qml` dizini Qt Linguist ile yeniden tarandı. EN, TR, DE ve ES kataloglarında **1.752/1.752** etkin QML anahtarı tamamlandı. Önceki adayda 1.739 etkin anahtar ölçülmüştü. Otomatik makbuz `build/roc-rc-001/closure/catalogs.log` altında.

Drivers sayfasında QML, Ro-Store sağlayıcısının insan dilindeki İngilizce `reason` alanını bir çevrilebilir kalıba yerleştiriyordu. Kalıp çevrilirken iç metin İngilizce kalıyordu. Sayfa artık `not_installed`, `launch_app_only`, `temporarily_unavailable`, `failed`, `incompatible_contract` ve `package_handoff_supported` durum kodlarını kendi katalog mesajına eşliyor. Yeni kodlar için çevrilebilir Unknown uygulanır. D-Bus/CLI ve sağlayıcının ham kanıt alanları olduğu biçimde kalır.

| Kapsam | Yerel kanıt | Karar |
| --- | --- | --- |
| İngilizce | Ana rota seti, açık/koyu örnekleri ve rapor dialogu. | PASS, örnekleme |
| Almanca | Drivers durumu, Cooling, Power, AI ve sentetik RTL. | PASS, hedefli düzeltme |
| Türkçe | 1024×768, Reduced Motion ve uzun Cooling/Power etiketleri. | PASS, örnekleme |
| İspanyolca | Sistem teması ultrawide ve %150 ölçek örnekleri. | PASS, örnekleme |
| Çevrilmemiş sağlayıcı ayrıntıları | Kaynak etiketleri, sayısal durumlar ve bazı ayrıntı hata metinleri backend’den gelir. | BLOCKED, doğal dil ve hata matrisi |
| Tarih ve sayı | AI işlemci sayıları Qt locale ile formatlanır. Son kontrol zamanı backend’in görüntü metnini kullanır. | NOT TESTED, tüm yerel ayar ve saat dilimleri |
| Ayrı önizleme | Preview QML kaynak dizini tam ürün katalog taramasından ayrıdır. Önizlemenin EN dışında Qt katalogları kurulmuyor. | BLOCKED, çok dilli dağıtım kabulü |

Ana dil okuyucusu, uzun çeviri, gerçek sağdan sola dil, hata/tooltip/bildirim, menü ve uygulama açıkken dil değişikliği örneklerini kurulu pakette kontrol eder. Catalog taraması kullanıcı dil kalitesini tek başına doğrulamaz.
