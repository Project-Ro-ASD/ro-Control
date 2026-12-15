# Final Release Handoff Checklist

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Başlangıç adayı `d0ebf74`, dal `feat/roc-rc-001-release-readiness`. Güncel kabul kararı [matriste](RELEASE-ACCEPTANCE-MATRIX.md). Önceki başarısız güvenlik ve zamanlama günlükleri ilgili tarihsel dizinlerde saklanır.

| Sorumlu | Gerekli ortam ve işlem | Başarı kanıtı ve risk |
| --- | --- | --- |
| Donanım, firmware/EC ve kernel sahipleri | Fiziksel plandaki Intel/AMD/NVIDIA/hibrit ve OEM model kombinasyonları. Bağımsız sıcaklık/RPM, üretici sınırları ve onaylı operatör. | Stall ve beklenmeyen kapanışta bağımsız koruma. P0 açıkken tam ürün BLOCKED. |
| Sistem sağlayıcısı ve güvenlik | Fiziksel GPU/hwmon/PCI, disk, boot edilmiş imaj ve düzenlenmiş yetki. Süreç ve aygıt kimliğini yetki dönüşü ve gözlenen mutasyonla eşleştir. | Yanlış hedefe sıfır etki. Tekrarlanan hedefler, kısmi uygulama ve kalıcılık hatası için doğrulanmış güvenli sonuç. |
| VM sahibi ve daemon | Host/QEMU lifecycle, scheduler ve guest monotonic ölçümlerini birlikte al. Gerekli durumda fiziksel Linux koşusu. | Tam nesil izi ve 375 ms sınırı. 451, 480, 780 ve 1.088 ms ihlalleri FAIL. Tam iz saklanıyor. Ana makine korelasyonu veya fiziksel Linux ortamı gerekli. |
| Ro-Infrastructure ve üretim QA | Fedora 44/45 x86_64/AArch64 izole hedef, enforcing, imzalı repo ve paket. Tam ürün temiz kurulum, güncelleme, geri alma, kaldırma. | Her işlemin gerçek RPM/doğrulama kaydı, doğru birimler, RPM ve paket imzaları, Polkit ve aktivasyon. |
| Preview paket sahibi | Ayrı Fedora 44/45 hedefi ve önceki tam paketli imaj. Önce temiz kurulum ve sıfır mutasyon. Geçiş deneyi yalnız doğrulanmış fiziksel Auto ve kapalı eski hizmetlerle. | Stale helper, eski D-Bus, yanlış paket ve eski politika için sıfır etki. Geçiş fiziksel geri dönüşü kanıtlanana kadar BLOCKED. |
| Plasma, yerelleştirme ve ürün sahibi | Normal ve yüksek yenilemeli Wayland, erişilebilirlik/Orca, EN/TR/DE/ES, OEM ve dialog matrisi. | Ad, rol, odak, modal dönüş, taşma ve gerçek tema. Kullanıcının görsel kabulü ayrıca kaydedilir. |
| Ro-Store, Sentinel ve dağıtım | Aynı kullanıcı altında yayımlanan uygulamalar, gerçek Navigation1, eklenti, metadata ve repo snapshot. | Yalnız gezinme, CLI/IPC hata ve fallback, canlı inference ve yetkilendirilmemiş sistem değişikliği olmaması. |
| RO-ASD yol haritası sahibi | Özgün Rev03 belgesini paylaş. | Gereksinimleri kaynak belgeyle satır bazında karşılaştır. Belge sağlanana kadar BLOCKED. |
| Oyun ve güç sağlayıcısı | Steam/Proton ve fiziksel GPU, GameMode, TuneD PPD ve harici hold. | Aynı sahne ve güç koşulunda kare süresi/enerji makbuzu. Termal öncelik ve harici sahip korunur. |

Önceki yerel Navigation1 istemci makbuzu, 33/33 Release CTest, 33/33 ASan/UBSan CTest ve 16/16 paketleme testi tamamlandı. Kurulu Ro-Store ile kabul için yayımlanmış RPM, sıcak ve soğuk oturum, depo eşleşmesi ve gezinme öncesi/sonrası paket veritabanı kayıtları gerekli. Yerel istemci testi (`../../build/roc-rc-001/local-integration/navigation-targeted.log`) · [Regresyon makbuzları](RELEASE-ACCEPTANCE-MATRIX.md#yerel-yazılım-kapanışı)

Yayın kapıları tam ürün ve önizleme için ayrıdır. Genel yayın, hedef kullanıcıların erişebileceği artefaktlar ve ilgili kabul makbuzlarıyla değerlendirilebilir.

Yerel inceleme için tam aday [Bubblewrap başlatıcısıyla](../../scripts/review-rc-ui.sh) açılır. Başlatıcı geçici bir kullanıcı dizini, yazılım çizimi, yalıtılmış süreç/ağ alanları ve özel D-Bus adresleri kullanır. Wayland oturumundan `./scripts/review-rc-ui.sh` çalıştır. [Görsel karşılaştırmalar](UI-VISUAL-BEFORE-AFTER.md)

Güncel System Tray ve v1.4.0-rc.1 sonuçları [kapanış kaydında](TRAY-AND-RELEASE-CLOSURE.md).
