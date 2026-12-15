# ROC-RC-001 · System Tray ve v1.4.0-rc.1 kapanışı

## Kaynak ve masaüstü sözleşmesi

| Kabul | Durum | Kanıt |
| --- | --- | --- |
| Başlangıç Git envanteri | PASS | `feat/roc-rc-001-release-readiness` · HEAD `b514fd9` · upstream `46d826f` · iki yerel commit, 24 değiştirilmiş ve iki izlenmeyen dosya, staged değişiklik yok. Uzak `main` `f17bc6c`, başlangıçta 4 uzak / 6 RC commit farkı. |
| Uzak sürümler ve dal koruması | PASS | Son yayımlanan sürüm `v1.3.5`. Uzak etiketler `v1.0.0`, `v1.1.0`, `v1.2.0`, `v1.3.0`, `v1.3.1`, `v1.3.2`, `v1.3.4`, `v1.3.5`. `main` PR ve güncel dal üzerinde iki zorunlu CI kontrolü gerektiriyor. |
| Tray mimarisi | PASS | [main.cpp](../../src/main.cpp) Qt Widgets `QSystemTrayIcon`, `QMenu` ve `QAction` kullanıyor. Fedora 45 AArch64, KDE Plasma 6.8.4/Wayland ve Qt 6.12.1 oturumunda `StatusNotifierWatcher`, `StatusNotifierItem` ve `com.canonical.dbusmenu` gözlendi. |
| Menü ve ikon kaynakları | PASS | Temadan `ro-control-symbolic` ve monokrom sembolik eylem ikonları (`window-restore`, `speedometer-symbolic`, `view-process-all`, `office-chart-line`, `weather-clear-wind-symbolic`, `system-shutdown`, `configure`, `application-exit`) seçiliyor. Kurulu renkli ro-Control ikonu ile gömülü logoya geri dönüş var. Open ro-Control, System Health, System Monitor, Live Telemetry, Cooling, Power, Settings ve Quit. Menü grupları ayırıcı kullanıyor. Tipografi ve genişliği masaüstü belirliyor. |
| Menü kapsamı | PASS | Cooling ve Power sayfaları, eski fan modu ve güç önayarı alt menülerinin yerini aldı. Kimlik tooltip ve tray başlığında yer alıyor. Local AI, diğer bakım ve yönetim sayfaları ana navigasyondan erişilebilir. |
| Tek örnek ve öne getirme | PASS | [GuiInstance](../../src/backend/system/guiinstance.cpp) kullanıcı çalışma dizinindeki `QLockFile` ve `QLocalServer` kullanıyor. İkinci GUI çağrısı tray oluşturulmadan dönüyor. Tray ikonu, Open, rota menüsü, bildirim eylemi ve ikinci örnek aynı pencere aktivasyonuna gidiyor. Restore minimize bayrağını temizliyor, büyütülmüş durumu koruyor. |
| Kapanış ve arka plan sözleşmesi | PASS | Minimize GUI'yi çalışır bırakır. Genel Qt ABI `QEvent::Close` olay filtresi (`WindowCloseQuitFilter`) ve Quit eylemi GUI'yi temiz biçimde sonlandırır (`Qt_*_PRIVATE_API` sembolü üretmez). GUI kapanış yolu sistem daemon'unu durdurma komutu göndermez. |
| GUI startup tercihleri | PASS | Kaynakta Start at login, Start minimized, Close to Tray veya tray görünürlük ayarı bulunmuyor. Mevcut `QSettings` tercihleri, systemd `--session-bridge` ve sistem `--daemon --system` girişleri korunuyor. |
| Telemetri ve servis durumu | PASS | Tray yönetilen `ControlClient.connectionStateChanged` sinyalini dinler. Doğrulanmış bağlantı, sahip kaybı, yeniden bağlanma, ulaşılamama ve bilinmeyen durum ayrı metinlerle gösterilir. Eski GPU sıcaklığı, fan RPM ve güç sayıları kaldırıldı. Tray ek polling ve IPC çağrısı başlatmıyor. Daemon örnekleme sıklığı aynı. |
| Termal bildirim kaynak yolu | PASS | `ThermalAlertDetailed` ve HealthGuard, [DesktopNotifier](../../src/notifications/desktopnotifier.cpp) aracılığıyla KNotification'a gider. Kaynak ve şiddet başına açık olay güncellenir. Kritik olay kalıcıdır. Tray kayıt durumu bu bağlantıların koşulu değildir. |
| Kritik bildirim teslimi | PASS | Özel sistem ve oturum veriyolunda, tray sağlayıcısı olmadan art arda iki `ThermalAlertDetailed` olayı gönderildi. Sahte masaüstü bildirim alıcısı aynı kaynak için tek `Notify` aldı. Urgency 2 ve süre 0 ile kalıcılık doğrulandı. |
| Bildirimin görsel/işitsel masaüstü kabulü | NOT TESTED | Gerçek panelde ses ve uyarı görseli açılmadı. |
| Oturum sonlandırma | NOT TESTED | Var olan Plasma oturumu açık bırakıldı. |
| Yerelleştirme kaynakları | PASS | EN/TR/DE/ES tray menüsü, tooltip, sıcaklık ve eşik metni ile notifyrc olay etiketleri. |
| Panel klavye odağı | PASS | Plasma menüsü açıldı, Aşağı tuşu Open ro-Control satırına odaklandı. Escape ile kapatıldı. |
| Ekran okuyucu | NOT TESTED | Menü adları D-Bus üzerinden okundu. Orca ve tam klavye akışı doğrulanmadı. |
| Yol haritası karşılaştırması | BLOCKED | [Rev03 kabul kaydı](ROADMAP-ACCEPTANCE.md). |

## Son masaüstü ve regresyon kanıtı

| Kabul | Durum | Kanıt |
| --- | --- | --- |
| Plasma yaşam döngüsü | PASS | İlk açılış, tek SNI kaydı, ikondan açma, System Monitor seçimi, minimize, restore, büyütülmüş durumun korunması, ikinci başlatma, Quit ve tray sağlayıcısız kapatma. |
| Control1 sahip değişimi | PASS | `ControlClient::connectionStateChanged` üzerinden özel veriyolunda sahipsiz başlangıç (`Control1 connection lost`), servis sahibi gelişi (`Control1 connected`), ayrılması (`Control1 connection lost`), dönüşü (`Control1 connected`) ve veriyolu yokluğunda `Control1 unavailable` / `Control1 nicht verfügbar` doğrulandı; Plasma panel tooltip kanıtları da alındı. |
| Release CTest | PASS | 33/33. |
| Debug ASan/UBSan ve leak detection | PASS | Son seri koşu 33/33. Önceki koşuda termal fixture başlangıç aralığı 391 ms ile **FAIL**. İlk AppStream ve büyütülmüş pencere testleri de düzeltme öncesi FAIL aldı. Koşu kayıtları korunuyor. |
| Dört ekran ölçeği, Theme, CoolingDialogs ve DriverPage | PASS | 1, 1.25, 1.5 ve 2. Release ve Debug'da her ölçek 59 Theme ve 10 DriverPage testi. CoolingDialogs, Theme içinde çalıştı. |
| Navigation1, Sentinel IPC 1.1 ve GameMode | PASS | Yerel CTest fixture'ları. Navigation1 paket ve arama, repository hint, gecikme, sahip devri, eski yanıt ve manuel arama yolları kapsandı. |
| Python paketleme | PASS | 16/16. |
| Termal kısa yük matrisi | PASS | `3b400c9` üzerinde Idle, CPU, bellek, birleşik ve GUI senaryolarında Release ve Debug 10 koşu (en büyük örnek aralığı 291 ms <= 375 ms); önceki `765b9f1` adayında cgroup dahil 12 koşu (en büyük aralık 274 ms <= 375 ms). |
| Uzun süreli termal zamanlama | FAIL | Tarihsel 30 dakikalık 1.088 ms ihlali. Kısa fixture bu kapıyı kapatmıyor. |
| Fiziksel bağımsız koruma | BLOCKED | Fiziksel donanım ve bağımsız sensör kabulü açık. |
| Preview paket sınırı | PASS | Fedora 45 AArch64 preview payload ve CLI negatifleri. Paket dört dosya girdisi içeriyor. GUI ve snapshot harici mutasyon, helper, servis ve Polkit girdisi bulunmadı. |
| Dil ve masaüstü meta verileri | PASS | EN, TR, DE ve ES katalogları, AppStream doğrulaması ve RPM sıralaması. |

Üç saniyelik Plasma gözlemi, yazılım çizimi ve özel D-Bus fixture ile alındı.
`GetLayout` tek örnekte 19,15 ms. SNI Activate çağrısından görünür pencere
gözlemine yaklaşık 152 ms. İlk ölçümde test probe'u da çalıştı ve süreler
panelin uçtan uca etkileşim bütçesini temsil etmiyor. Periyodik telemetri
çağrıları çalışma zamanı bazında sayılmadı (**NOT TESTED**).

| Pencere | CPU | RSS, KiB | Thread | Sunulan kare |
| --- | ---: | ---: | ---: | ---: |
| Açık | %2,00 | 147.060 | 15 | 22 |
| Gizli | %0,33 | 145.472 | 15 | 0 |
| Minimize | %0,67 | 150.120 | 16 | 1 |

Native Plasma panel kanıtları (`765b9f1` oturum yakalaması) [koyu menü](tray-evidence/plasma-menu-dark.png),
[klavye odağı](tray-evidence/plasma-keyboard-focus.png),
[ulaşılamıyor tooltip'i](tray-evidence/plasma-tooltip.png) ve
[bağlantı kaybı](tray-evidence/plasma-tooltip-loss.png).
Son `3b400c9` kaynağında KDE Breeze + `KIconLoader` ve monokrom `speedometer-symbolic` ikonuyla yenilenen QWidget menü karşılaştırmaları [önce kök menü](tray-evidence/menu-before-light.png),
[sonra açık](tray-evidence/menu-after-light.png),
[sonra koyu](tray-evidence/menu-after-dark.png) ve
[Almanca](tray-evidence/menu-german-light.png).
Uygulama yüzeyi [ilk açma](tray-evidence/window-opened.png) ve
[minimize sonrası restore](tray-evidence/window-restored.png).
Açık Plasma tema ve minimize hâlinin ayrı ekran görüntüsü **NOT TESTED**.
Canlı panelde son kullanıcı kabulü **BLOCKED**.

## Paket ve dağıtım kimliği

- Uygulama, CLI ve AppStream `1.4.0-rc.1`. CMake sayısal proje sürümü
  `1.4.0`, son ek `-rc.1`.
- Tam ve preview RPM'leri `1.4.0-0.1.rc1%{?dist}` kullanır. RPM karşılaştırması
  `1.3.5-1 < 1.4.0-0.1.rc1 < 1.4.0-1`.
- Mevcut [Release iş akışı](../../.github/workflows/release.yml) `v*` push
  olaylarında çalışır. RC, RPM derleme işlerine girer. Açık repository’de
  tam ürün RPM yüklemesi, buna bağlı release smoke, Ro-Repo manifesti ve
  yayın işleri kararlı sürüme ayrılmıştır. Zorunlu Fedora 44 CI RPM
  derleme ve aynı işte kurulum kontrolü RC için de çalışır.
- Ro-Infrastructure `f14bb2e` kaynak denetiminde otomatik dev keşfi GitHub
  prerelease girdilerini dışlar. Beta ve stable terfileri ayrıca ekip onayına
  bağlıdır. Doğrudan operatör çözümlemesi imzalı ve doğrulanmış manifest ister.
  [Keşif kaynağı](https://github.com/Project-Ro-ASD/Ro-Infrastructure/blob/f14bb2eeee446498fdc62a65f705990a62201ef0/src/ro_release/autobeta.py)
- [README](../../README.md), [CHANGELOG](../../CHANGELOG.md) ve
  [GitHub Release Notes taslağı](RELEASE-NOTES-v1.4.0-rc.1.md) yerel kabul
  kapsamını ve bilinen engelleri kaydeder.

## Açık üretim kapıları

| Kabul | Durum |
| --- | --- |
| Bağımsız fiziksel termal koruma | BLOCKED |
| Önceki 30 dakikalık daemon koşusu · 375 ms sınırına karşı 1.088 ms | FAIL |
| Gerçek OEM/GPU, Ro-Store Navigation1 ve Sentinel IPC 1.1 kurulu servisleri | BLOCKED |
| İmzalı kurulu üretim imajı, tam ürün–preview geçişi | BLOCKED |
| Son kullanıcı görsel kabulü | BLOCKED |
| RC ve kararlı dağıtım | BLOCKED |

[Tarihsel termal makbuz](LONG-RUNNING-STABILITY-REPORT.md) ·
[Önizleme kabulü](READ-ONLY-PREVIEW-CHECKLIST.md) ·
[Genel kabul matrisi](RELEASE-ACCEPTANCE-MATRIX.md)

## Kaynak makbuzu ve Git hedefi

Son yerel Release/Debug yürütülebilirleri ve Fedora 45 AArch64 tam + önizleme RPM arşivleri
`3b400c98435a0f6ddf31f6d78f4f7b31e09ad795` kaynak commit'i ve
`9c75b5ca7490eeeba418ef30de151eb25cfd11f8` kaynak ağacı üzerinden üretilip doğrulandı.
Her iki ikili RPM'de de yasaklı `Qt_*_PRIVATE_API` bağımlılığı bulunmadığı (`rpm -qpR`) ve
paketten çıkarılan `/usr/bin/ro-control --version` çıktısının `1.4.0-rc.1` olduğu kanıtlandı.
Üstteki yalnızca belge/görsel kapanış commit'i derleme veya RPM payload girdilerini değiştirmez.

| Artefakt (`3b400c9`) | SHA-256 |
| --- | --- |
| Release yürütülebilir (`build/ro-control`) | `3151fd443d51495186287a3aab164dd1ff7c7ceeb3de6f3248a1b3cd1528477d` |
| Debug ASan/UBSan yürütülebilir (`build/roc-r3-asan/ro-control`) | `438019fe60795bab5c91a1f668d90d2033bdb838a135cd0b6df284b56349771f` |
| `ro-control-1.4.0.tar.gz` kaynak arşivi | `14c28372a77677609549bcb034b9d5a31f5eec4c0a5078eed7b505d8b0b6f5f4` |
| `ro-control-preview-1.4.0.tar.gz` kaynak arşivi | `5d0fa2a0fd62c804e168463ecd3dbef8d716b70e5b245b6e57ef715e604ec93b` |
| `ro-control-1.4.0-0.1.rc1.fc45.aarch64.rpm` | `223213847ebc67775745ab3915336bc8b41a10bc74978e45493c60af48e60723` |
| `ro-control-1.4.0-0.1.rc1.fc45.src.rpm` | `62f5b9f5113052a3c4e32c14fed0a6816dbe69a4e8639ab459b800ff4117bb7c` |
| Tam RPM içindeki `/usr/bin/ro-control` | `5e38710dbc619c56928b02bffc33376e6f4460d41e519e31e35ad8d7b5eb5b09` |
| `ro-control-preview-1.4.0-0.1.rc1.fc45.aarch64.rpm` | `04161a17a64f2ea1e3a0d4f6ccecda882e9e53775ae0e47e339ed2539a7bf4d5` |
| `ro-control-preview-1.4.0-0.1.rc1.fc45.src.rpm` | `3456aaedbe6b4b64464133e67efe8514e4c938521645c62fc46ceed1d78bd69c` |
| Preview RPM içindeki `/usr/bin/ro-control-preview` | `29ba0f9b90001162ec9278a0eccacccac4431b8b1f4c3488c8366ff444bdbe20` |

Yerel ham makbuzlar `build/roc-rc-001/tray-final/closure-3b400c9/` ve tarihsel koşular
`build/roc-rc-001/tray-final/` altında korunmaktadır. Bu rapor ve
seçilen ekran görüntüleri Git kapsamındadır. Yerel sır ve artefakt taraması
**PASS**. `origin/main` `f17bc6c` RC dalına birleştirildi. Kural seti
`Build & Test` ve `RPM Build Check (Fedora 44)` kontrollerini gerektiriyor.

Önerilen etiket `v1.4.0-rc.1`. Nihai hedef, kabul kapıları ve zorunlu
kontroller tamamlandıktan sonra korumalı `main` üzerindeki doğrulanmış PR
sonucu olacaktır. Kullanıcı değerlendirmesi ve kapılar tamamlanana kadar
etiket ve yayın **BLOCKED**.
