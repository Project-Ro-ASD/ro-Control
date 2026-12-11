# ROC-INT-001 Ekosistem entegrasyonu ve dağıtım kabulü

## 1–2. Git ve ROC-PWR-001

Başlangıç dalı feat/roc-pwr-001-power-thermal-management, HEAD 9dcad6aa28ea8ed620c5f0b6a2ba74d3564e2a16. İndeks ve çalışma ağacı temizdi. Bildirimdeki 3d9b25e, mevcut PWR commit’inin ebeveyni. 0f10d56 ve 83e5826 geçmişte doğrulandı. **PASS**. ROC-PWR-001 kaynak ve teslim belgeleri mevcut ayrı commit’te kapanmıştı. İlave kapanış commit’i gerekmedi. Teslim feat/roc-int-001-ecosystem-integration, aynı HEAD, boş indeks ve aşağıda belirtilen çalışma ağacı değişiklikleri. Uzak Git sorguları ve geçici kaynak kopyaları salt okunurdu. [PWR sonuçları](ROC-PWR-001-RESULTS.md) · [Mimarisi](ROC-PWR-001-ARCHITECTURE.md) · [Sağlayıcı matrisi](ROC-PWR-001-COMPATIBILITY.md)

## 3. Kaynak envanteri

| Bileşen | İncelenen kaynak | Sürüm, kimlik ve sözleşme | Kanıt |
| --- | --- | --- | --- |
| ro-Control | Yerel PWR → INT, 9dcad6a | 1.3.5, ro-control RPM, io.github.projectroasd.rocontrol.desktop, Control1, sistem/kullanıcı birimleri | **PASS** kaynak, derleme ve GUI. Yerel RPM bulunmadı. |
| Ro-Store | [main, aee3db841bc3d](https://github.com/Project-Ro-ASD/Ro-Store/tree/aee3db841bc3d8e5ef50fbf227643fae48e6a297), komşu 12beb601c7cb | 1.2.3 ve 1.2.2. org.projectro.RoStore.desktop, ro-store RPM ve Exec. Kendi DNF arka ucu, spec ve AppStream. | **PASS** kaynak. Navigation1 aktivasyonu ve yerel kurulum **BLOCKED**. |
| Ro-Infrastructure | [main, 292658fd2bf4](https://github.com/Project-Ro-ASD/Ro-Infrastructure/tree/292658fd2bf48964236fd1de9249ab63d46578e8), komşu c1218901dfce | ro-release 0.1.0, release.json V1, üretici hazırlığı, imzalama, R2 kanal ve VM kabul araçları | **PASS** kaynak ve canlı metadata. Dağıtım yaşam döngüsü **BLOCKED**. |
| Ro-Repo | [main, 35f3bd83aecb](https://github.com/Project-Ro-ASD/Ro-Repo/tree/35f3bd83aecb20538ef818077ad7d6fcc119f61e), ayrıca 9fb1deb363ab | Dondurulmuş V2 kaynak hattı, producer bundle manifest ve V2 ön kontrol | **PASS** tarihsel pin ve geçiş kaydı. |
| Ro-ASD-release | [main, 972508b51987](https://github.com/Project-Ro-ASD/Ro-ASD-release/tree/972508b51987f42de74b99d7bb304ed3e3a420e7) | ro-asd-repos 0.1.6, R2 mirrorlist ve güven yapılandırması | **PASS** kaynak. Yerel RPM ve kanal tanımı bulunmadı. |
| Sentinel | [main, ee2781e2b73a](https://github.com/sentinel-projects/sentinel/tree/ee2781e2b73a6ae4de276fd5eb24e1050a01e795), uzak uç ve checkout aynı | 1.0.0-rc.8, dev.sentinel.Sentinel.desktop, sentinel-desktop, kullanıcı servisi ve IPC schema 1.1 | **PASS** kaynak, fixture ve mevcut daemon ikilisi. İkilinin commit provenance’ı ve kurulu RPM **BLOCKED**. |
| RO Plasma Setup | [main, 4ca5bf1a71c5](https://github.com/Project-Ro-ASD/RO-Plasma-Setup/tree/4ca5bf1a71c54f0cbd9637383d687b1103246c25) | 6.8.4-1.ro2, plasma-setup ve ro-plasma-setup-pages. KDE ilk açılış servisi, KPackage ve seed v1. | **PASS** kaynak. Gerçek ilk açılış entegrasyonu **BLOCKED**. |
| ro-ScreenShot | [main, 2cd225af5dd1](https://github.com/Project-Ro-ASD/ro-ScreenShot/tree/2cd225af5dd130b413ec33c2db304926949ef7ff), komşu checkout | 1.0.0, org.ro_asd.ro_screenshot.desktop, ro-screenshot ve masaüstü eylemleri | **PASS** kaynak. Yayın ve yerel aktivasyon **NOT TESTED**. |
| RO-Kernel Stable | [main, 1e9fcec3da55](https://github.com/Project-Ro-ASD/Ro-Kernel-Stable/tree/1e9fcec3da55c18dac4448d97a9b0e3658647681) | ro-kernel-stable 6.19.13-105, x86_64, core/modules/devel ve ayrı kernel release etiketi | **PASS** kaynak ve spec. İmza, gerçek boot ve dağıtım makbuzu **BLOCKED**. |
| RO-Kernel Experimental | [main, acbe0fffb977](https://github.com/Project-Ro-ASD/Ro-Kernel-Experimental/tree/acbe0fffb97739cac2e6c9fd72769d68b57bfdce) | ro-kernel-experimental 7.0-106, x86_64, core/modules/devel ve ayrı kernel release etiketi | **PASS** kaynak ve spec. İmza, gerçek boot ve dağıtım makbuzu **BLOCKED**. |
| RO Dolphin | [Sorgulanan adres](https://github.com/Project-Ro-ASD/RO-Dolphin) Git üzerinden bulunamadı | Commit, paket, manifest, sürüm ve servis alanları açık | **BLOCKED** kaynak erişimi |
| Launcher, Gallery, Terminal, Mobile, Calculator, Music | Doğrulanabilir checkout veya kaynak eşleşmesi bulunmadı | Sürüm, desktop, paket, IPC, aktivasyon ve gereksinim açık | **BLOCKED** kaynak. Çalışma zamanı **NOT TESTED**. |
| ro-Assist, Ro-Theme, ro-widgets, ro-Installer, Ro-image-compose | Ro-Infrastructure bileşen ve ISO kaydı | Kayıt, rol ve spec yolu | **PASS** kayıt düzeyi. Kendi kaynak ve çalışma kabulü **NOT TESTED**. |

## 4–7. Mimari, istemci davranışı, Store ve yayın geçişi

C++/Qt/QML, ProviderRegistry, ControlClient, Driver Center ve OEM kaynakları mevcut arka plan snapshot’ını besler. SystemPage ve DiagnosticsCenter bu gözlemleri kullanır. PowerController ve HealthGuard termal ve ayrıcalıklı işlemlerin mevcut sınırında çalışır. [Mimari](ARCHITECTURE.md) · [Güvenlik](ROC-SEC-001-SECURITY-ARCHITECTURE.md) · [Donanım](ROC-HW-001-COMPATIBILITY.md) · [Sürücü ve firmware](ROC-DRV-001-COMPATIBILITY.md)

- **PASS**. ro-Control kartı kendi GUI işlemini RPM kurulumundan ayırır. Ro-Infrastructure kartı yerel kanal yapılandırması, dağıtım doğrulaması ve gözlem zamanını gösterir. Snapshot ve teşhis kimliği ro-repo korunuyor.
- **PASS**. Store masaüstü başlatılabilirliği, Navigation1 yanıtı, uyum, kabiliyet ve açma sonucu ayrı. Fixture NotFound ve InvalidArgument yanıtlarını başarısız işlem ve manuel arama bilgisiyle döndürür. Depo ipucu ilan edilen repository_hint gerektirir. Zaman aşımı başarılı gezinme üretmez. Gerçek veya etkin root kimliğiyle Store başlatma engellenir. Üretim taşıyıcısı için Navigation1 sunucusu eksik. [Store sözleşmesi ve ekip teslimi](ROC-INT-001-RO-STORE.md)
- **PASS**. Sentinel’in güncel RPM, desktop ve user unit kimlikleri tanınır. Etkin unit yerel çalışma gözlemidir. IPC anlaşması AI Runtime Center’da mevcut soket ve yetenek keşif yolu üzerinden raporlanır.
- **PASS**. RO-Repo kaynak hattı dondurulmuş ve R2 hattı mevcut. Sabitlenmiş V2 ön kontrol referansı alınabildi. Ro-Infrastructure ro-release prepare ile RPM/SRPM doğrulaması ve kayıt üretimi sağlıyor. İş akışındaki iki çağrı için girdi, çıktı ve politika paritesi **BLOCKED**. Mevcut pin korundu. [Geçiş ayrıntıları](ROC-INT-001-RO-REPO.md)

## 8–9. Paket ve OEM matrisi

Fedora 44 dev, beta ve stable için x86_64 ve AArch64 HTTPS mirrorlist, repomd.xml ve ayrık imza alındı. Altı imza üretim metadata anahtarı 1715DDA529B9ADB46D47CB389A62B8F9026E75E5 ile doğrulandı. Altı primary XML özeti imzalı repomd SHA-256 değeriyle eşleşti. Yerel UI çevrimiçi imza testi yürütmediği için dağıtım gözlemi yerelde doğrulanmamış kalır.

| Fedora 44 kanalı | ro-asd-repos | ro-control | ro-store | Metadata |
| --- | --- | --- | --- | --- |
| ro-asd-dev | 0.1.6-1.fc44 noarch | 1.3.5-1.fc44 iki mimari | 1.2.3-1.fc44 iki mimari | **PASS** |
| ro-asd-beta | 0.1.5-1.fc44 noarch | 1.3.5-1.fc44 iki mimari | 1.2.2-1.fc44 iki mimari | **PASS** |
| ro-asd-stable | 0.1.4-1.fc44 noarch | Listede bulunmadı | Listede bulunmadı | **PASS** |
| ro-asd-beta-legacy | Tarihsel yerel tanım | Güncel kanal karşılığı doğrulanmadı | Güncel kanal karşılığı doğrulanmadı | **BLOCKED** |

**PASS**. Dev kanalındaki dört RPM dosyası indirilip primary SHA-256 ile karşılaştırıldı. İzole RPM veritabanına Ro-Infrastructure üretim RPM anahtarı aktarıldı. Dört RPM’de OpenPGP başlık imzası, SHA-256 başlık ve payload özeti doğrulandı. RPM başlıklarından her iki mimaride bağımlılıklar okundu. ro-Control için Qt 6, DNF, RPM, Polkit, pkexec ve Plasma stili, Store için Qt 6, dnf5, dnf5daemon-server ve Polkit paketi gözlendi. Bağımlılık çözümleme ve kurulum kabulü **BLOCKED**. Ağ günlükleri, snapshot URL/NEVRA listesi ve RPM bağımlılık dökümü yerel build/roc-int-001 dizininde.

Yerel test ortamı Fedora 45 aarch64, container-other ve çalışan kernel 7.3.8-300.fc45.aarch64. Fedora 44 için kurulum, yükseltme, kaldırma veya rollback VM kanıtı **BLOCKED**. Fedora 45 dağıtım hedefi **BLOCKED**. Sentinel, Setup ve RO-Kernel incelenen altı primary listesinde görülmedi. Ayrı kernel-experimental hattı **NOT TESTED**. [Kanal tanımı](https://github.com/Project-Ro-ASD/Ro-ASD-release/blob/972508b51987f42de74b99d7bb304ed3e3a420e7/packages/ro-asd-repos/ro-asd.repo) · [Beta giriş noktası](https://packages.ro-asd.org/channels/fedora/44/beta/x86_64.txt)

OEM lisansı, RPM adı, GUI/CLI/daemon, derleme, modül, Secure Boot, desktop/AppStream ve fiziksel gereksinimler araç bazında matriste. asusctl ve GUI paketi için upstream Fedora kılavuzu Terra’yı gösteriyor. supergfxctl upstream arşivli. LenovoLegionLinux, MControlCenter, Framework ve ectool upstream kaynakları erişilebilir. Güncel RO-ASD RPM kabulü, güvenlik bakım kapsamı, fiziksel modeller ve kesin AppStream eşleşmesi **BLOCKED**. Yeni katalog kimliği veya donanım yazma eylemi eklenmedi. [OEM matrisi](ROC-INT-001-RO-REPO.md#araç-gereksinimleri) · [ASUS Fedora kılavuzu](https://github.com/OpenGamingCollective/asusctl/blob/main/docs/distributions/fedora.md) · [supergfxctl arşivi](https://gitlab.com/asus-linux/supergfxctl)

## 10–15. Bileşenler, API sözleşmesi ve bağımlılıklar

| Yüzey | Kaynak ve çalışma sınırı | Sonuç |
| --- | --- | --- |
| RO-Kernel | Mevcut yerel RPM, kernel release, modül/devel ve boot girdisi gözlemleri | **PASS** sentetik RO-Kernel var ve yerel standart kernel. Her iki kernel hattının kaynak/spec denetimi **PASS**. İmza/Secure Boot, yayın manifesti ve fiziksel boot **BLOCKED**. [Kernel teslimi](roc-int-001/kernel.md) |
| Sentinel | Aynı UID Unix IPC 1.1, hello, durum, aktif model ve envanter okuması | **PASS** gerçek daemon’da bağlanma, durdurma ve yeniden bağlantı. RPM entegrasyonu **BLOCKED**. [Sentinel teslimi](roc-int-001/sentinel.md) |
| Plasma Setup | Linux/KDE salt okunur bilgi ve tercihler. Asgari DTO doğrulanan veri boşluğuna ve ekip onayına bağlı. | **PASS** kaynak. Gerçek ilk açılış testi **BLOCKED**. [Setup teslimi](roc-int-001/plasma-setup.md) |
| Diğer RO uygulamaları | Standart masaüstü aktivasyonu ve mevcut eylemler. Opsiyonel bağımlılıklar. | Kesin kaynak ve kimlik gereksinimi **BLOCKED**. [Uygulama teslimi](roc-int-001/apps.md) |
| Ro-Infrastructure | Üretici ön kontrol geçişi CI’a ait. Yerel kanal yapılandırması bağımsız okunur. | **PASS** canlı metadata. Yeni üretici CI geçişi ve dağıtım kabulü **BLOCKED**. [Infrastructure teslimi](roc-int-001/infrastructure.md) |

Bileşen kimliği, uygulama ve sözleşme sürümü, kabiliyet, kaynak ve gözlem zamanı mevcut DTO’larda korunuyor. Dağıtım kanıtı RPM NEVRA, mimari, kanal, manifest ve kabul makbuzuyla eşlenir. Kaynak varlığı, üretim, yayın, kurulum, süreç, servis, IPC yanıtı, uyum ve kabiliyet bağımsız gözlemlerdir. İstek kabulü, gezinme ve uçtan uca davranış ayrı sonuçlardır. Snapshot schemaVersion 1. Store oturum D-Bus yüzeyi, Control1 System Bus ve Sentinel aynı UID soketi ayrı yetki sınırlarında. Ortak repository veya SDK gereksinimi doğrulanmadı.

## 16–19. Teşhis, güvenlik ve test matrisi

DiagnosticsCenter ecosystem.ro-repo satırını kanal konfigürasyonu ve dağıtım doğrulamasıyla, ecosystem.ro-store satırını gezinme bağlantısıyla raporlar. İsteğe bağlı bileşen eksikliği bilgi düzeyindedir. JSON ve Markdown aynı snapshot’ı kullanır. Paket yönlendirme yalnız doğrulanmış aktif önerinin paket ve uygun depo kimliğini aktarabilir. NVIDIA Transaction ve mevcut fiziksel yetki sınırları korunuyor. Dış telemetri eklenmedi. [Teşhis kataloğu](ROC-DIAG-001-CATALOG.md)

| Senaryo | Durum |
| --- | --- |
| Store yok, kurulu/servissiz, uyumlu ve uyumsuz API, yetenek veya depo ipucu eksik | **PASS** yerel ve adaptör fixture. Gerçek Store Navigation1 **BLOCKED**. |
| Geçerli/geçersiz paket, yanlış depo, servis gecikmesi, manuel arama | **PASS** fixture. Gerçek Store soğuk/sıcak gezinme **BLOCKED**. |
| Sentinel major, izin, kopuş ve tekrar bağlantı | **PASS** fixture ve mevcut gerçek daemon. IPC 1.1, kabiliyet keşfi, boş model listesi. Kurulu paket **BLOCKED**. |
| RO-Kernel var/yok, eksik/çakışan RPM tanımı ve metadata bayatlığı | **PASS** mevcut fixture’lar ve Fedora yerel gözlemi. RO-Kernel boot **BLOCKED**. |
| Kanal yayını ve geçiş | **PASS** HTTPS ve imzalı metadata. Gerçek paket yaşam döngüsü **BLOCKED**. |
| Fedora bağımsız kullanım, UI ve teşhis | **PASS** izole yerel oturum ve fixture. Sistem düzeyinde ağ kapalı uçtan uca deney **NOT TESTED**. |
| Kurulu RPM, Polkit/SELinux ve fiziksel donanım | **BLOCKED**. |

## 20. Performans ve termal süreklilik

Fedora 45 aarch64, Qt 6.11.2, 1280 × 800, offscreen yazılım çizimi, izole sistem/oturum D-Bus. PWR referansı, bu değişikliklerden önce yerel build’den kopyalanan çalıştırılabilir dosya. Açılış ve boşta üç dönüşümlü koşu, sayfa ve telemetri birer koşu. GUI karşılaştırması son RPM etiketi düzeltmesinden önceki INT adayıyla yapıldı. Teslim adayı ayrıca EN/TR ekosistem sayfası ölçümünde çalıştırıldı.

| Ölçüm | PWR referansı | INT adayı | Durum |
| --- | ---: | ---: | --- |
| İlk kare medyanı | 268 ms | 266 ms | **PASS** gözlem |
| Boşta CPU medyanı | %1,86 | %1,71 | **PASS** gözlem |
| Boşta RSS medyanı | 114,04 MiB | 113,50 MiB | **PASS** gözlem |
| Ekosistem ilk karesi | 123 ms | 118 ms, teslim EN/TR 102–104 ms | **PASS** |
| Canlı CPU örnekleri ve kare | 19/20 geçerli, 81 kare | 20/21 geçerli, 87 kare | **PASS** |
| 250 ms daemon fixture aralığı | 246,5–252,4 ms | 247,0–254,3 ms | **PASS** |
| Teslim termal tepe, normal/yetki/envanter | Aynı koşuda NOT TESTED | Release 260/269/254 ms, Debug 257/284/255 ms | **PASS**, 375 ms eşiğinin altında |
| 900 ms profil sağlayıcı gecikmesi | Aynı koşuda NOT TESTED | Release 254 ms, Debug 252 ms | **PASS** |
| Driver Center yerel envanter sorgusu | 257 ms | 248 ms | **PASS**, aynı oturum, birer gözlem |
| Sentinel soket hazırlığı ve ilk keşif | NOT TESTED | Soğuk 80 + 220 ms. Yeniden başlatma 22 + 128 ms | **PASS**, izole mevcut daemon |
| Sentinel sıcak salt okunur keşif | NOT TESTED | Medyan 1,39 ms, n=8, aralık 1,12–8,75 ms | **PASS** |

PWR raporundaki 258 ms, %1,86 ve 114,54 MiB farklı oturumun tarihsel ölçümleridir. Bu tablo yeni koşuları kullanır. Gerçek fiziksel yük, askı ve fan güvenliği **BLOCKED**.

## 21–24. Regresyon, yerelleştirme, dosyalar ve teslimler

- **PASS**. Son kesintisiz Release CTest 30/30 (60,42 s) ve Debug ASan/UBSan CTest 30/30 (73,93 s). İlk teslim koşusunda eski kanal özeti beklentisi tek QML hatasına yol açtı. Fixture güncellemesinden sonra iki tam koşu geçti. D-Bus CTest 46,27 ve 52,97 saniye, 60 saniye sınırının altında.
- **PASS**. %100, %125, %150 ve %200 QML 43/43, ek DriverPage QtTest her ölçekte 3/3. Driver Center 15/15, Diagnostics 20/20, Python paketleme 16/16. Mevcut sentetik RTL, uzun metin, Tab odağı ve erişilebilir ad regresyonları matrisin parçası. Ekran okuyucu ve fiziksel DPI **NOT TESTED**.
- **PASS**. lupdate ile 1.609 etkin QML kaynak iletisi. EN/TR/DE/ES kataloglarında kapsam doğrulandı. Teknik kimlikler, çevrilen etiketlerden ayrı. Ana dil redaksiyonu **NOT TESTED**.
- Kod değişiklikleri ecosystemcenter.cpp, rostoreclient.h/.cpp, diagnosticscenter.cpp ve SystemPage.qml. Fixture değişiklikleri test_driver_center.cpp, test_kernel_ecosystem.cpp ve tst_resource_metrics.qml. Dört i18n kataloğu ve ilgili entegrasyon belgeleri güncellendi.
- Temsilî ekranlar, kaynak ikilisinden 1280 × 800 ve izole yerel ortam. [İngilizce ekran](roc-int-001/ecosystem-fedora45.png) · [Türkçe ekran](roc-int-001/ecosystem-fedora45-tr.png)
- Takım teslimleri bağımsız belgelerde. [Ro-Store](ROC-INT-001-RO-STORE.md#ro-store-ekibine-geliştirme-görevi) · [Ro-Infrastructure](roc-int-001/infrastructure.md) · [RO-Kernel](roc-int-001/kernel.md) · [Sentinel](roc-int-001/sentinel.md) · [Plasma Setup](roc-int-001/plasma-setup.md) · [Diğer RO uygulamaları](roc-int-001/apps.md)

## 25. Açık riskler

| Öncelik | Durum | Risk |
| --- | --- | --- |
| P0 | **NOT TESTED** | Kritik fiziksel termal arıza ve güç kaybı. Bu oturumda doğrulanmış P0 gözlemi yok. |
| P1 | **BLOCKED** | PID ve aygıt kimliği tekrar kullanımı, GPU/PCI/DRM/hwmon/depolama hedefi yarışı, fiziksel mutasyon ve geri okuma. |
| P1 | **BLOCKED** | Fiziksel fan, daemon kill/stall, bağımsız termal koruma ve tarihsel 552 ms sapmasının kök nedeni. |
| P1 | **BLOCKED** | Kurulu RPM/Polkit/SELinux ve gerçek ayrıcalıklı üretim yolu. |
| P2 | **BLOCKED** | Store Navigation1 yayını, dağıtım ön kontrol geçişi, Setup ve RO-Kernel gerçek entegrasyonu, OEM fiziksel kabulü. |
| P3 | **NOT TESTED** | Ekran okuyucu, gerçek DPI, IPC gecikme dağılımı ve uzun dönem enerji. |

## 26. Kabul kararı

| Kapsam | Sonuç |
| --- | --- |
| ro-Control istemci hazırlığı | **PASS** yerel derleme, fixture ve Fedora 45 yazılım kabulü |
| Gerçek ekosistem entegrasyonu | **BLOCKED** genel. İzole Sentinel daemon bağlantısı **PASS**, Store Navigation1, Setup ve RO-Kernel açık. |
| Dağıtım kabulü | **BLOCKED**. Fedora 44 imzalı kanal metadata kanıtı ve dört dev RPM imzası **PASS**. Kurulum, yükseltme, kaldırma, rollback ve Fedora 45 yayın kararı açık. |
| Genel sürüm | **BLOCKED**. Fiziksel ve kurulu güvenlik kabulü açık. |

## 27. ROC-AI-001 teknik gereksinimleri

Sentinel ekibiyle 1.x yetenek müzakeresi, model kimliği ve yerel kurulum kanıtı, runtime/backend durumu, model gereksinimi için birim ve kaynak, boş envanter ve bağlantı/generation fixture’ını sabitleyin. IPC 1.1 için istemci ve daemon sürümlerini aynı kabul makbuzuna yazın. Model indirme, inference ve sistem analizi kararlarını bu aşamada değerlendirin. Varsayılan teşhis paylaşımı yapılmaz. Ayrıcalıklar mevcut Sentinel kullanıcı sınırı ve ro-Control sistem sınırında kalır.
