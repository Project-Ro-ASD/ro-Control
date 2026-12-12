# ROC-UI-006 sonuç raporu

## Başlangıç ve ROC-AI-001 kapanışı

Başlangıç dalı `feat/roc-ai-001-sentinel-system-intelligence`, HEAD `8e851e32c989de18a46d4f4250ccc67fb67b448c`. İndeks boştu. Çalışma ağacında 16 izlenen dosya değişikliği, dört ROC-AI-001 belge ve dört ekran görüntüsü vardı. Dosya kapsamı ve sonuç raporu uyumluydu. Kaynak farkının ve Release GUI ikilisinin SHA-256 değerleri sırasıyla `57b8532ae7b3f877a9667979eca7a2907eb3cd408c9bfc295730c6831618264b` ve `e1785d73717d043dc020a32418cff1f29cac36831c5c6222f2928abf0ca9a08e` olarak doğrulandı. Sentinel arşiv ve daemon hash'leri raporla eşleşti. Önceki Release ve ASan/UBSan günlüklerinin ikisi de 30/30 gösterdi. Bu rakamlar ROC-AI-001 kapanış kanıtıdır. [ROC-AI-001 sonuçları](ROC-AI-001-RESULTS.md)

Yerel yazılım kapanışı **PASS**. Doğrulanan kapsam `5979921` commit'ine alındı ve temiz noktadan `feat/roc-ui-006-consistency-service-cleanup` açıldı. ROC-AI-001 üretim yayını ve engellenmiş fiziksel kabul **BLOCKED**. Git yazımı salt okunur `.git` alanı için verilen izinle yapıldı. Push, merge, force push, tag veya release yapılmadı.

Görev sırasında HEAD, dışarıdan eklenen biçimlendirme commit’i `d0bf3fe401b8c9eddde923584c3fcd56003dc942` değerine ilerledi. Fark incelendi ve korundu. Görsel başlangıç ikilisi `5979921` tabanındaki doğrulanmış ROC-AI-001 artefaktıdır.

## Control1 kök nedeni

| Yürütme yolu | Kanıt | Karar |
| --- | --- | --- |
| Bu ortamda kaynak derlemesi | `rpm -q ro-control` paket yok döndürdü. Sistem ve kullanıcı yöneticileri `LoadState=not-found`, `ActiveState=inactive`, boş `FragmentPath` döndürdü. Sistem servisi journal'ı boş, standart aktivasyon dosyası eksik. | PASS |
| Önceki GUI ve paket sözleşmesi | Başlangıçta bus adı kaydına bakılıyor. RPM sistem ve kullanıcı birimini ve sistem bus politikasını taşıyordu. Kurulu ve çalışmayan daemon için paket aktivasyon bildirimi yoktu. Bus adı sahipliği arayüz sözleşmesini doğrulamıyordu. | PASS |
| Bildirimin görüldüğü kurulu üretim sistemi | Kurulu bir RPM ve ilgili günlükler bu ortamda yok. Paket durumu, başlatma hatası ve politika reddi canlı ana makinede ayrı doğrulama gerektiriyor. | BLOCKED |

Sistem paketi `io.github.ProjectRoASD.rocontrol.service` aktivasyon kaydını kuruyor. Kayıt mevcut sertleştirilmiş `ro-control.service` birimine yönlendiriliyor. Systemd dışı doğrudan yürütme yolu `/bin/false` ile kapalı. `ControlClient` GUI açılışında ve kullanıcı yeniden denediğinde asenkron Control1 introspection çalıştırıyor. Sahip değişiminde önbellek geçersizleşiyor ve arayüz yeniden doğrulanıyor. Uyumsuz arayüz, D-Bus erişim reddi ve ulaşılamayan uç nokta farklı durum kodları alıyor. Mevcut Polkit denetimi işlem bazında çalışıyor. Fiziksel fan/güç doğrulaması ve okuma sözleşmeleri korunuyor.

## Uygulama ve kabul özeti

| Alan | Değişiklik ve doğrulama | Kabul |
| --- | --- | --- |
| UI/UX denetimi | Navigasyon ağacı, alt görünümler, ortak bileşenler, sağlayıcı sınırları ve ilk sorun listesi. Ayrıntılı kapsam matriste. | PASS |
| Global servis | Ortak durum metinleri, kalıcı kabuk göstergesi, koşullu Retry ve System Health kısayolu, DiagnosticsCenter bağlantı kanıtı, Cooling ve Ecosystem uyumu. | PASS |
| Design System 2.0 | Var olan Theme/RoTokens ve ControlMetrics üzerinde eşikler, tipografi ve grafik çizgisi. Tam ürün genelinde token dönüşümü açık. | NOT TESTED |
| Buton ve mikro etkileşim | ActionButton ve NavigationItem hover/pressed renkleri, checked görünümü ve odak. Retry devam eden istek boyunca devre dışı. Bütün işlemler için genel denetim açık. | PASS |
| Hareket | Paylaşılan hızlı/geçiş süresi, sidebar genişliği, sayfa geçişi ve Reduced Motion. Kritik sayfalarda tam opaklık anlık. Dialog ve bildirim hareketi yeniden tasarlanmadı. | NOT TESTED |
| Navigasyon | Rota kimlikleri korunuyor. Hardware/Power/Ecosystem paylaşılan sayfa seçimi ve kaydırma konumunu hatırlıyor. Hızlı rota kesintisi fixture'da geçti. Paylaşılan sayfa kaydırma geri yüklemesinin bütün rotalarda manuel kabulü açık. | PASS |
| Responsive, tipografi ve ikonografi | Dar gezinme rayı ve Overview uyarlaması. Ortak tipografi ve mevcut ikon ailesi. Ayrıntılı fiziksel ölçek kabulü açık. | NOT TESTED |
| Kartlar, yükleme ve boş durum | Overview başlığı sadeleşti. Cooling eksik örnek ve kontrol bağlantısı ayrı. Diğer kart, dialog ve bildirimlerin kapsamlı denetimi açık. | NOT TESTED |
| Grafik ve telemetri | Ortak çizgi genişliği token'ı, RTL zaman ekseni ve kısa CPU örnekleme doğrulaması. Fiziksel sağlayıcı ve uzun süreli kabul açık. | PASS |
| Tema ve erişilebilirlik | Açık/koyu/sistem tema sözleşmesi, Qt odak davranışı, yeni durum metni ve RTL aynalama. Sentetik RTL’de zaman etiketleri Canvas ve klavye ile ortak yönü izliyor. Orca/KDE Wayland kabulü açık. | NOT TESTED |
| Yerelleştirme | lupdate 1.621 etkin QML mesajı buldu. EN/TR/DE/ES kataloglarında eksik mesaj yok. Ana dil redaksiyonu ayrı. | PASS |
| Eski bileşenler | Yinelenen Overview ve Cooling durum gösterimleri kaldırıldı. C++ IPC, ayar ve RPM kimlikleri korunuyor. | PASS |
| Backend kanıtı ve ekosistem | Control1 bağlantısı, işlem yetkisi, donanım desteği ve ölçüm geçerliliği ayrı. Store, Sentinel, Infrastructure ve diğer üretim kabul kapıları açık. | BLOCKED |
| Güvenlik ve fiziksel kabul | Güvenlik/termal eşikler ve yetkilendirme kapsamı korunuyor. Fiziksel mutasyon yapılmadı. Gerçek RPM, SELinux, termal arıza ve donanım geri okuması açık. | BLOCKED |

[Denetim matrisi](roc-ui-006/UI-UX-AUDIT.md) · [Servis matrisi](roc-ui-006/SERVICE-STATUS.md) · [Tasarım sistemi](roc-ui-006/DESIGN-SYSTEM.md) · [Hareket](roc-ui-006/MOTION-DESIGN.md) · [Bileşen referansı](roc-ui-006/COMPONENT-REFERENCE.md) · [Eski kod](roc-ui-006/LEGACY-CLEANUP.md) · [Görsel kabul](roc-ui-006/VISUAL-ACCEPTANCE.md) · [Performans](roc-ui-006/PERFORMANCE.md)

## Otomatik regresyon

| Doğrulama | Kanıt | Kabul |
| --- | --- | --- |
| Release CTest | 30/30, 62,12 s. D-Bus 47,03 s. | PASS |
| Debug ASan/UBSan CTest | 30/30, 77,25 s. D-Bus 54,20 s. | PASS |
| Control1 başlangıç ve tekrar bağlantı | Her iki derlemede eksik ad, geç sahip, uyumsuz arayüz, başlangıçta mevcut sahip, kopuş ve yeniden bağlantı fixture'ı. | PASS |
| Polkit, fan ve güç | Mevcut yetki/mutasyon reddi ve termal fixture'lar geçti. Baseline/izin/envanter termal maksimumları Release 254/257/256 ms, Debug 259/270/263 ms. 900 ms güç profili gecikmesi Release 252 ms, Debug 251 ms. | PASS |
| DiagnosticsCenter, Driver Center, Sentinel ve ekosistem | Her iki CTest matrisinde geçti. Gerçek bus gerektiren mevcut skip kalemleri korunuyor. | PASS |
| Python paketleme ve helper | 16/16. | PASS |
| %100, %125, %150 ve %200 mantıksal ölçek | Son RTL düzeltmesiyle her ölçekte QML 45/45. DriverPage önceki aynı oturumda her ölçekte 9/9. | PASS |
| Geçici CMake kurulumu | Aktivasyon kaydı, sistem politikası ve sistem/user birim dosyaları hedef dizinlere yazıldı. Üretim RPM kurulumu yapılmadı. | PASS |
| Özel bus üzerinde GUI ve gerçek ro-control daemon | İki süreç açılışı, kopuş ve yeniden bağlantı. CPU geçmişi kopuşta 1'den 4'e, ikinci süreçle 6 örneğe ulaştı. | PASS |

İlk RTL görselinde grafik verisi ile zaman etiketleri ters yönleri izliyordu. Çizim, fare ve klavye koordinatları soldan sağa kaldı. Zaman etiketlerinin miras aldığı aynalama kapatıldı ve ayrı QML fixture eklendi.

Ham test günlükleri `build/roc-ui-006/{release,debug}-ctest.log`. Uçtan uca gerçek RPM, PowerProfiles/login1 host yolu, nvidia-smi ve canlı systemd/journal zinciri fixture sonuçlarından bağımsızdır.

## Görsel ve performans kanıtı

154 tam çözünürlüklü kare ve beş karşılaştırma levhası. Açık/koyu ana ve alt görünümler, dar TR, uzun DE, %200, sentetik RTL ve 4K örnekleri dahil. Firmware bölümü kaydırılarak ve AI önizlemesi klavyeyle açılarak denetlendi. OEM ve gerçek donanım ekranlarının görsel kabulü engelli. [Görsel kabul](roc-ui-006/VISUAL-ACCEPTANCE.md)

Aynı oturumda üç dönüşümlü ilk kare/boşta ölçümü ve ikili başına 36 rota seçimi. Boşta RSS 113,54 MiB'den 114,76 MiB'ye çıktı. İlk kare medyanı 311 ms ve 289 ms. Aralıklar örtüşüyor. Adayda yazılım çizimi swap aralığı p95 19,66 ms, p99 25,71 ms. Eski ve yeni çizim aynı sayıda kare üretmedi. Gerçek GPU performansı ve 60 FPS kabulü **BLOCKED**. [Ölçüm ve hareket kanıtı](roc-ui-006/PERFORMANCE.md)

## Güvenlik ve açık riskler

- **BLOCKED**. Fiziksel fan, daemon stall/kill, bağımsız termal koruma, 552 ms tarihsel sapma ve üretim RPM/Polkit/SELinux yolu. `250 ms` daemon hedefi, `375 ms` termal fixture eşiği ve `60 s` D-Bus CTest sınırı kaynakta korunuyor.
- **BLOCKED**. PID ve aygıt kimliği yeniden kullanımı, GPU/PCI/DRM/hwmon/depolama hedef yarışı ve fiziksel mutasyon geri okuması.
- **BLOCKED**. RO Store Navigation1 üretim aktivasyonu, Ro-Infrastructure dağıtımı/rollback, RO-Kernel imza/boot/Secure Boot ve RO Plasma Setup ilk açılış denetimi. [ROC-INT-001](ROC-INT-001-RESULTS.md)
- **BLOCKED**. Sentinel kurulu RPM, kullanıcı birimi, lisanslı inference, GPU ve güvenli teşhis kapsam onayı/iptali. [ROC-AI-001](ROC-AI-001-RESULTS.md)
- **NOT TESTED**. Fiziksel kritik sıcaklık/güç kaybı, Orca, doğal yenileme hızı, fiziksel DPI, uzun süreli enerji ve çeviri redaksiyonu.

## Yerel ürün kabulü ve bitiş durumu

Yerel servis iyileştirmeleri ve otomatik regresyon **PASS**. AAA ürün kabulü **FAIL**. 4K Overview kartları gereğinden genişliyor ve ekranın alt yarısı boş kalıyor. Services ilk bağlantı yokluğunu eski kopuş metniyle gösteriyor. Tüm dialog, bildirim, kart ve buton çeşitlerinin ürün genelindeki yeniden tasarımı ve manuel doğrulaması **NOT TESTED**. Üretim sürümü kabulü **BLOCKED**. Kurulu RPM yolu, fiziksel GPU performansı, gerçek Orca/KDE Wayland, donanım ve ROC-INT-001/ROC-AI-001 üretim kabulleri açık.

Son Release GUI ikilisinin SHA-256 değeri `98e16ca2367f214107d1942851ed7c5a50de38385ae06b325ff996ea85220ff4`.

Doğrulama sonundaki dal `feat/roc-ui-006-consistency-service-cleanup`, taban `d0bf3fe401b8c9eddde923584c3fcd56003dc942`. Doğrulama sırasında indeks boştu. Bu rapor, kaynak, test ve ekran kanıtlarıyla birlikte ROC-UI-006 teslim commit’ine dahil edildi.

## Dosya kapsamı

- Yapılandırma ve paketleme. `CMakeLists.txt`, `data/dbus/io.github.ProjectRoASD.rocontrol.service.in`, RPM spec ve installed-runtime smoke.
- Backend. `ControlClient`, `DiagnosticsCenter`, GUI başlangıcındaki `main.cpp` bağlantıları.
- QML. `Main.qml`, ActionButton, NavigationItem, SidebarMenu, TelemetrySparkline, TelemetryChart, DiagnosticsPage, FanPage, OverviewPage, SystemPage, ControlMetrics, Motion ve StatusText.
- Testler. `test_architecture.cpp`, `tst_theme.qml`, `tst_vendor_device.qml`, `tst_monitoring_experience.qml`, dört çeviri kataloğu.
- Belgeler. Bu rapor, sekiz bağımsız kabul ve referans belgesi, karşılaştırmalı ekran kanıtı. Dosya silinmedi.

## ROC-PERF-001 önerileri

Aynı etkileşim dizisini fiziksel Plasma Wayland oturumunda yazılım ve hızlandırılmış çizimle ölç. D-Bus aktivasyonu, ilk kullanılabilir kare, page-ready, GUI/render thread süreleri ve termal örnekleme zaman damgalarını ayrı kaydet. Uzun karelerin kaynağını QML Profiler ve sahne grafiği zamanlayıcısıyla ilişkilendir. Yerel telemetri, daemon ve gerçek inference yükünü bağımsız ve birleşik düzenlerde ölç. GPU sağlayıcıları, ekran ölçeği, yenileme hızı ve örneklem sayısını her kayda ekle.

## ROC-UI-006-R2

İkinci turdaki düzeltmeler, yeni ölçümler ve açık ürün kabulü bağımsız raporda yer alır. [ROC-UI-006-R2 sonuçları](ROC-UI-006-R2-RESULTS.md)
