# ROC-AI-001 Sentinel sistem zekâsı ve yerel AI kabulü

## Git ve ROC-INT-001 kapanışı

Başlangıç **PASS**. `feat/roc-int-001-ecosystem-integration` dalı, `8e851e32c989de18a46d4f4250ccc67fb67b448c`, temiz çalışma ağacı ve boş indeks. Bildirilen `9dcad6a` PWR commit’i bunun doğrudan ebeveyni. Mevcut INT commit’inde ekosistem istemcisi, Store adaptörü, DiagnosticsCenter, SystemPage, testler, çeviriler, sonuç belgesi ve ekip teslimleri incelendi. İstemci kapanışı mevcut ayrı commit’te bulundu. Dal `feat/roc-ai-001-sentinel-system-intelligence` bu commit’ten açıldı. Bu teslim AI değişiklikleri çalışma ağacında ve indeks boş. Push, merge, tag ve release yapılmadı.

| Açık INT teslimi | Durum |
| --- | --- |
| RO Store üretim Navigation1, gerçek kurulum ve aktivasyon | **BLOCKED**. Manuel arama alternatifi korunuyor. [Store teslimi](ROC-INT-001-RO-STORE.md) |
| Ro-Infrastructure CI ön kontrol geçişi, RPM kurulum/yükseltme/kaldırma ve rollback, Fedora 45 yayın kararı | **BLOCKED**. [Infrastructure teslimi](roc-int-001/infrastructure.md) |
| Stable ve Experimental RO-Kernel imzası, boot, Secure Boot | **BLOCKED**. [Kernel teslimi](roc-int-001/kernel.md) |
| RO Plasma Setup ilk açılış ve diğer bileşen kimlikleri | **BLOCKED**. [Setup teslimi](roc-int-001/plasma-setup.md) · [Uygulamalar](roc-int-001/apps.md) |
| Fiziksel donanım ve ayrıcalıklı kurulu güvenlik yolu | **BLOCKED**. [INT risk listesi](ROC-INT-001-RESULTS.md#25-açık-riskler) |

## Sentinel kaynak, paket ve servis

Komşu checkout `main`, temiz, `ee2781e2b73a6ae4de276fd5eb24e1050a01e795`. Kaynakta CMake sürümü `1.0.0-rc.8`, desktop ID `dev.sentinel.Sentinel.desktop` ve RPM adı `sentinel-desktop` **PASS**. `sentinel-desktop.service` kullanıcı birimi `/usr/bin/sentinel-daemon` çağırıyor. Kaynakta `NoNewPrivileges`, `PrivateDevices`, `ProtectSystem` ve sınırlı address family tanımı var. Birim korumaları altında doğrudan GPU erişimi gerektiren bir engine için ayrı kabul gerekiyor. Yerel RPM sorgusunda Sentinel, ro-Control ve Ro Store kurulu değildi. Yerel oturum servis yöneticisine bu ortamda erişilemedi. Kurulu RPM, paket aktivasyonu ve kullanıcı birimi **BLOCKED**. Kaynak, var olan komşu ikili, yeni kaynak arşivi ikilisi ve çalışan pilot süreç birbirinden bağımsız kanıtlardır. [Kaynak](https://github.com/sentinel-projects/sentinel/tree/ee2781e2b73a6ae4de276fd5eb24e1050a01e795)

Kaynak denetimi `DaemonIpcServer`, `ipc-v1.json`, `ProviderRegistry`, `ModelService`, `ModelLibrary`, `ModelOperationService`, `LocalInference`, `OllamaRuntime`, kullanıcı birimi, RPM spec, güvenlik ve ağ politikasını kapsadı. Daemon kullanıcı oturumunun IPC uç noktasıdır. ModelService keşfedilen sağlayıcı/model kimliğini, ModelLibrary kaynak ve kurulum kayıtlarını, ModelOperationService model işlemlerini yönetir. LocalInference sağlayıcı isteğini uygun protokole ve ağ politikasına bağlar. Ollama, llama.cpp server ve LM Studio üzerinden engine sorumluluğu Sentinel/sağlayıcı tarafındadır. Yerel engine seçiminin kendisi çevrimdışı inference kanıtı sayılmaz.

## İstemci mimarisi ve uygulama

`AiRuntimeCenter`, HardwareProbe ve mevcut donanım sağlayıcılarından gelen kayıtları runtime gözlemleriyle birleştirir. SentinelClient aynı UID IPC için ayrı adaptördür. ModelCompatibilityEvaluator taze kaynak kanıtına ve model boyutuna bağlı koşullu değerlendirme yapar. Eksik fiziksel CPU topolojisi mantıksal iş parçacığı sayısından türetilmez. Geçersiz veya eksik MemAvailable gözlemi bilinen sıfır RAM’e dönüşmez. Container görünürlüğü tahsis kanıtı sayılmaz. GPU VRAM’i aygıt bazında değerlendirilir. [Donanım, runtime ve Fedora matrisi](ROC-AI-001-RUNTIME-MATRIX.md)

IPC nesil değişimi, bağlantı hatası ve eksik/geçersiz envanter farklı sonuç verir. `model.current` bir seçimi, `daemon.status` süreç etkinliğini gösterir. Model ID ve backend bilgisi ayrı tutulur. Sentinel’in gerçek IPC’sinde engine başlatma ve model gereksinimleri bulunmuyorsa sonuç bilinmeyendir. Mevcut model yönetimi yöntemleri ve kullanıcı onayı korunur. Daemon yokken sayfa isteğe bağlı sorgu yapar. [IPC ve metadata matrisi, yaşam döngüsü ve Sentinel ekip planı](ROC-AI-001-SENTINEL-CONTRACT.md)

QML ana tasarım bileşenleri korundu. Model envanterinde boş, geçersiz ve erişilemeyen durumlar görünür. Yerel veri önizlemesi izinler sekmesinde açılır. DiagnosticsCenter mevcut schemaVersion 1 verisinin kaynak, geçerlilik ve doğrulama bilgisini kullanır. Önizleme belirli kategorileri, anonim konu kimliklerini ve izinli ölçümleri içerir. Ham günlük, audit, kişisel kimlik ve modelden gelen serbest metin paylaşımı yok. Kullanıcıya model analizi veya gerçek sistem işlemi açan bir yol eklenmedi. ControlClient, Driver Center, PowerController ve HealthGuard’ın mevcut yetki ve örnekleme sınırları korunuyor. [Kapsam, gizlilik ve L0–L3 politikası](ROC-AI-001-ACCESS-POLICY.md)

## Yeni doğrulama

### Gerçek daemon kabul makbuzu

| Kanıt | Bu oturumdaki sonuç |
| --- | --- |
| Sentinel kaynak ve derleme | **PASS**. Git arşivi SHA-256 `6274a3d29ed7ca87de2b1c3c44852dc39774716a8fee3234a8e9e74a20676e69`. Ayrı Release derlemesindeki daemon SHA-256 `2d10daa7a33a9daf2a3dc1d986f536cb85b56066a8c67c253562ed6564dfd354`. `--version` ve IPC hello aynı `1.0.0-rc.8` bildirdi. |
| ro-Control kaynağı ve ikili | **PASS**. `8e851e32c989de18a46d4f4250ccc67fb67b448c` tabanı ve ROC-AI-001 çalışma ağacı. `git diff -- src tests i18n` SHA-256 `57b8532ae7b3f877a9667979eca7a2907eb3cd408c9bfc295730c6831618264b`. Test edilen Release `1.3.5` ikilisinin SHA-256 değeri `e1785d73717d043dc020a32418cff1f29cac36831c5c6222f2928abf0ca9a08e`. |
| Gerçek süreç bağlantısı | **PASS**. İki süreç nesli (`108f81b6…` ve `ef74189f…`). IPC 1.1, hello ve durum nesli aynı. Salt okunur durum, seçili model, boş envanter ve yardımcı ilerleme gözlemleri. Her iki kontrollü duruş sonrası `installed_not_running / unavailable`; ikinci açılışta `capabilities_available / empty`. |
| Kurulu RPM ve etkin kullanıcı birimi | **BLOCKED**. Entegrasyon, kaynaktan derlenmiş daemon ve izole profil üzerinde çalıştırıldı. |
| CPU ve GPU inference | **BLOCKED**. Standart yerel model alanlarında lisansı ve kaynağı doğrulanabilecek model bulunmadı. Fiziksel GPU aygıt düğümü mevcut değildi. Vulkan loader kurulu, compute aygıtı ve backend başlatma kanıtı yok. İnference yükü, offline inference ve yük altında fiziksel termal sonuç alınmadı. |

Makbuz ve iki ham istemci snapshot’ı `build/roc-ai-001/final-daemon-run.log` ve `client-*.json` dosyalarında. Yerel araç shell’i Fedora 45 aarch64 ve `container-other` gözledi. İzinli test sürecindeki HardwareProbe `virtual_machine`, Virtio PCI ve dört mantıksal iş parçacığı raporladı. Bu iki gözlem bağlama bağlıdır. Fiziksel topoloji ve tahsis kabulü **BLOCKED**.

### Gerçek IPC ve soğuk yeniden başlangıç süreleri

| Ölçüm | İlk başlatma | Yeniden başlatma |
| --- | ---: | ---: |
| Soket hazır olana kadar | 34 ms | 24 ms |
| Unix connect medyanı | 0,008 ms | 0,006 ms |
| Hello medyanı | 0,160 ms | 0,156 ms |
| Durum medyanı | 0,163 ms | 0,174 ms |
| Seçim medyanı | 0,129 ms | 0,145 ms |
| Envanter medyanı | 0,129 ms | 0,133 ms |
| İndirme durumu medyanı | 0,143 ms | 0,149 ms |

Her nesilde 10 bağımsız salt okunur IPC oturumu ölçüldü. Hello tepe gecikmesi soğuk başlangıç koşusunda 148,126 ms, yeniden başlatmada 97,754 ms. Medyanlar soğuk uç değerlerini içerir. CPU ve GPU çıkarım performansı için sonuç yok.

### Regresyon, GUI ve örnekleme

| Yeni test | Sonuç |
| --- | --- |
| Release CTest | **PASS** 30/30, 60,80 s. D-Bus 46,42 s. |
| Debug ASan/UBSan CTest | **PASS** 30/30, 76,48 s. D-Bus 53,49 s. Her iki D-Bus koşusu 60 s sınırı içinde. |
| Sentinel IPC fixture ve AI Runtime | **PASS** 11/11 ve 12/12 her iki derlemede. Kurulu/yok/çalışmayan servis, uyumsuz major, izin reddi, boyutu aşan/bozuk çerçeve, boş/geçersiz envanter, nesil, timeout, kopuş ve yeniden bağlantı. |
| Model kaynak fixture’ları | **PASS**. Eksik model gereksinimi, yetersiz RAM/VRAM, birden fazla GPU, paylaşımlı bellek/iGPU, CPU-only ve container kaynak belirsizliği. Runtime paketinin varlığından inference kanıtı üretilmedi ve Intel doğrudan backend kabulü verilmedi. |
| Driver Center ve DiagnosticsCenter | **PASS** 15/15 ve 20/20 her iki derlemede. Yeni test teşhis önizlemesinde schemaVersion ve hassas alan filtrelerini denetliyor. |
| Onay ve güvenlik | **PASS** mevcut açık onay ve hatalı/uyumsuz oturum fixture’ları. Yerel önizlemenin aktarım veya sistem işlemi çağrısı yok. Uçtan uca kapsam onayı ve izin iptali Sentinel alım API’si bekliyor ve **BLOCKED**. |
| %100, %125, %150, %200 | **PASS** her ölçekte QML 43/43 ve DriverPage QtTest 3/3. |
| Yerelleştirme | **PASS** lupdate ile 1.619 etkin QML kaynak iletisi, EN/TR/DE/ES eksik ileti 0. Ana dil redaksiyonu ve ekran okuyucu **NOT TESTED**. |
| Python paketleme ve helper | **PASS** 16/16. |
| Termal süreklilik | **PASS** 250 ms hedefli daemon fixture aralığı INT 239,2–254,7 ms, AI 246,1–253,7 ms. Release termal tepe aralıkları normal/izin/envanter 255/257/264 ms, Debug 248/266/254 ms. 900 ms profil gecikmesinde 251 ve 251 ms. 375 ms eşik korunuyor. |

Her iki CTest’te gerçek sistem D-Bus’a gereksinim duyan senaryoların kendi skip sonuçları korunuyor. Ham kabul çıktıları `build/roc-ai-001/localized-*-ctest.log` ve ölçek günlüklerinde. Geçmiş test sonuçları yeni doğrulamada kullanılmadı.

### Performans karşılaştırması

Sıcak salt okunur Sentinel istemci probe’u kaynakları ayrı derlenerek aynı daemon ve profil üzerinde dönüşümlü çalıştırıldı. Her iki istemci için n=10. INT medyanı 1,133 ms (0,954–2,711 ms), AI medyanı 1,166 ms (0,925–5,854 ms). İki istemcide de beş RPC, kimlik ve çerçeve kontrolleri var. Bu ölçüm daemon çıkarım süresini içermez.

| Aynı oturumdaki GUI ölçümü | INT referansı | ROC-AI-001 |
| --- | ---: | ---: |
| İlk kare medyanı | 500 ms | 724 ms |
| Boşta CPU medyanı | %1,57 | %0,57 |
| Boşta RSS medyanı | 113,36 MiB | 113,41 MiB |
| AI Runtime Center ilk kare | 15 ms | 19 ms |
| Canlı CPU telemetrisi | 19/20 hazır, 82 kare | 19/20 hazır, 82 kare |

Fedora 45 aarch64, offscreen yazılım çizimi ve izole oturum. İlk kare, boşta CPU ve RSS için üç dönüşümlü koşu. Sayfa için birer koşu ve canlı telemetri için yaklaşık 20 saniyelik birer koşu. GUI referansı çalışma başında korunmuş yerel INT ikilisi (`ab060aceb5b45cbea5df776262559f9e4dff84b3f59d2e3fa86ce382fbfadac9`). Bu ikili için ayrıca temiz kaynak derlemesiyle doğrulanmış provenance makbuzu bulunmuyor. IPC karşılaştırmasında her iki istemci kaynaklarından derlendi. İlk GUI ölçüm denemesinde geçici Unix soket yolu fazla uzundu. Kısa geçici dizinle testler yinelendi. İlk kare aralığı INT 283–763 ms ve AI 554–864 ms. Geniş dağılım ve üç örnek nedeniyle ilk kare farkının nedeni **NOT TESTED**. Fiziksel performans ve model çıkarım metriği **BLOCKED**.

### Temsilî ekranlar

- **PASS**. Gerçek daemon IPC 1.1 ile boş model envanteri. [Ekran](roc-ai-001/models-daemon.png)
- **PASS**. Sentinel bulunmadığında AI Runtime Center ve ayrı bağlantı durumu. [Genel görünüm](roc-ai-001/overview.png) · [Bağlantısız model görünümü](roc-ai-001/models-unavailable.png)
- **PASS**. Türkçe teşhis önizlemesi ve çevrilmiş kapatma düğmesi. Klavye ile açılış %100, %125, %150 ve %200 ölçeklerde doğrulandı. [Türkçe önizleme](roc-ai-001/diagnostic-preview-tr.png)

## Açık riskler ve kabul

| Öncelik | Durum | Açık konu |
| --- | --- | --- |
| P0 | **NOT TESTED** | Fiziksel kritik sıcaklık ve güç kaybı testleri. |
| P1 | **BLOCKED** | PID ve aygıt kimliği yeniden kullanımı. GPU/PCI/DRM/hwmon/depolama hedefi yarışı ve fiziksel mutasyon geri okuması. |
| P1 | **BLOCKED** | Fiziksel fan, daemon kill/stall, bağımsız termal koruma, tarihsel 552 ms sapması ve ayrıcalıklı RPM/Polkit/SELinux üretim yolu. |
| P2 | **BLOCKED** | Model gereksinimleri ve backend kanıtı, lisanslı gerçek inference, güvenli teşhis onay/iptal sözleşmesi, Store ve dağıtım kabulü. |
| P3 | **NOT TESTED** | Ekran okuyucu, fiziksel DPI, çeviri redaksiyonu ve uzun süreli enerji profili. |

| Kabul alanı | Karar |
| --- | --- |
| ro-Control istemci yazılımı | **PASS**. Yeniden derlenen Release ve Debug regresyonları, model uyumluluk fixture’ları, teşhis önizleme filtresi ve yerel istemci davranışı. |
| Gerçek Sentinel daemon bağlantısı | **PASS**. Aynı commit’ten derleme, izolasyon, IPC 1.1, boş envanter, durdurma ve yeniden bağlanma. |
| Teşhis gönderimi ve AI sistem analizi | **BLOCKED**. Güvenli kapsam/izin sözleşmesi Sentinel tarafında açık. Yerel önizleme uygulanmıştır. |
| Model inference | **BLOCKED**. Kaynağı ve lisansı doğrulanmış kurulu model yok. |
| Fiziksel donanım | **BLOCKED**. Fiziksel GPU ve ilgili P1 üretim yolu açık. |
| Genel ROC-AI-001 yayın kabulü | **BLOCKED**. Kurulu RPM ve kullanıcı birimi, dağıtım, model inference ve fiziksel kabul açık. |

ROC-PERF-001, Control1 fixture örnekleme aralıklarını fiziksel donanımda modellere özgü yüklerle yeniden ölçmeli. Aktif model profili, context, worker ve offload düzeni sabitlenerek istemci RSS, model süreç RSS ve VRAM ayrı izlenmeli. Aynı run içinde termal basınç, ilk token, durdurma gecikmesi ve daemon yeniden bağlantısı event zamanlarıyla eşlenmeli. Kaynak yönetimi ve otomatik profil kararı bu teslimin kapsamı dışındadır.

## Değişen dosyalar

- `src/backend/ai/` içinde ai runtime snapshot’ı, Sentinel adaptörü ve model uyumluluğu.
- `src/backend/system/diagnosticscenter.{h,cpp}`, `src/qml/Main.qml`, `src/qml/pages/AiRuntimePage.qml`.
- `tests/test_sentinel_integration.cpp`, `tests/test_diagnostics.cpp`, dört `i18n/ro-control_*.ts` kataloğu.
- Bu rapor, Sentinel sözleşmesi, runtime matrisi, erişim politikası ve temsilî ekranlar.
