# ROC-AI-001 Sentinel entegrasyon sözleşmesi

Kaynak referansı Sentinel `ee2781e2b73a6ae4de276fd5eb24e1050a01e795`, `1.0.0-rc.8`. Sözleşme kaynağı `protocol/ipc-v1.json`, uygulama kaynağı `apps/sentinel-daemon/service/DaemonIpcServer.cpp`. [Sabit kaynak ağacı](https://github.com/sentinel-projects/sentinel/tree/ee2781e2b73a6ae4de276fd5eb24e1050a01e795)

| İşlem | IPC 1.1 | ro-Control davranışı |
| --- | --- | --- |
| `hello` | Major, minor, daemon sürümü, kabiliyet listesi ve nesil | Major 1 ve negatif olmayan minor kabul edilir. Liste Sentinel’in ilanıdır. |
| `daemon.status` | Çalışma durumu, sürüm, uptime, aktif run sayısı ve oturum sayısı | Endpoint aktarılmaz. Hello ile nesil uyuşmazlığı snapshot’ı geçersiz kılar. |
| `model.current` | Seçili sağlayıcı ve model kimliği | Seçim bir inference veya GPU başlatma kanıtı sayılmaz. |
| `model.list` | Sağlayıcı, model kimliği, sağlık, katalog durumu ve iki özet alanı | Geçerli boş dizi, erişilemeyen yanıt ve geçersiz envanter farklı durumlardır. Sağlayıcı ve model kimliği birlikte ele alınır. |
| `model.select` | `model-selection` ilanı ve açık kullanıcı işlemi | Mevcut onay akışı, seçili model ve izin sınırları korunur. |
| `model.helper_state` | `ollamaPuller` durum ve ilerleme görünümü | Durum okuması, eylem kabiliyeti ilanı olarak kullanılmaz. |
| `model.helper_action` | Sentinel yardımcı eylemleri, bileşene özgü | Mevcut onaylı istemci girişleri korunur. İndirme, iptal ve kaldırma arayüzü için Sentinel’e gidilir. |
| Ayrı model başlat/durdur, backend başlatma/inference makbuzu, ro-Control teşhis alımı | Genel amaçlı bu işlemler doğrulanmadı | Backend bilinmeyen olarak gösterilir. Teşhis yalnız yerel önizlemedir. |

İstekler tek doğrulanmış Unix soket oturumunda sıralıdır. Sahiplik, dizin erişimi, eş UID ve 262144 bayt çerçeve sınırı korunur. İstek kimliği ve yanıt adı eşleşir. Geç gelen farklı kimlikli yanıtlar ve eşzamansız event’ler RPC’yi tamamlamaz. Zaman aşımı ve taşıma hatası envanter ile seçimi geçersiz kılar. Sunucu hata yanıtı alındığında ilgili alan bilinmeyen kalabilir. Manuel yenileme yeni oturumla gözlem yapar. Görünüm son gözlem zamanını gösterir. Soket yokken sürekli sorgulama eklenmedi.

## Ortak veri

`ro-control.ai-capabilities.v1` sözleşmesi CPU mimarisi, çekirdek ve iş parçacığı gözlemi, ISA, RAM, GPU kimliği/sınıfı ve sürücü kanıtı, eşleşen runtime ve GPU kimlikleri, ölçüm zamanı, geçerlilik ve yürütme ortamı taşır. Fiziksel doğrulama unverified olarak kalır. Container içindeki görünür bellek model süreç tahsisini belirlemez. Ayrı GPU’ların VRAM’i birleştirilmez. Paylaşımlı bellek ayrı bilgi olarak tutulur.

Model adı ile `(provider_id, model_id)` anahtarı ayrıdır. IPC 1.1 dönen kimliğin katalog sürümleri boyunca değişmezliğini garanti etmez. Model sürümü, mimari, parametre sayısı, format, lisans, kaynak, context, bütünlük ve CPU/RAM/VRAM/depolama gereksinimleri IPC 1.1 üzerinden **BLOCKED**. İstemci, uç nokta gerçekten ilettiğinde pozitif `size_bytes` değerini bayt cinsinden model açıklaması olarak değerlendirebilir. Quantization etiketi mevcutsa kullanılır, mevcut isim ayrıştırması yalnız bir ad ipucudur. Bu alanların kaynak daemon’da bulunmadığı dikkate alınır.

## Sentinel ekibine sözleşme taslağı

Mevcut IPC 1.1 korunur. Ek alan veya metot ancak yeni yetenek bayrağı ilan edilince kullanılır. Sürüm ve semantik Sentinel ekibiyle kararlaştırılana kadar bunlar taslak gereksinimlerdir.

- Model kayıtlarına sağlayıcı adına bağlı kararlı ID, insan tarafından okunur ad, dağıtım sürümü, mimari, parametre sayısı, dosya biçimi, quantization, lisans, kaynak, kurulum ve doğrulanmış bütünlük alanları eklenebilir. Bayt ve token birimleri açık yazılmalı. Bilinmeyen değer null olmalı.
- Gereksinim kanıtı model varsayılan context’i, seçili context, KV cache ve engine ek maliyeti, offload düzeni ve depolama gereksinimini ayrı vermeli. Her alan kaynak, tahmin düzeyi ve ölçüm zamanını taşımalı.
- Runtime kanıtı sağlayıcı, engine/sürüm, compute backend, cihaz eşleşmesi, başlatma sonucu, kaynak kullanımı ve kontrollü inference makbuzunu ayrı bildirmeli. Nesil ve observation zamanı her yanıtı bağlamalı.
- Teşhis analizi için ilk adım salt yerel, kapsamı önceden görülen ve açık kullanıcı onayına bağlı tek snapshot. Salt okuma ve analiz dışında işlem, araç veya ağ çağrısı açmayan yetenek gerekir. İzin iptali, reddetme, yaşam süresi ve çıkışta veri silme fixture ve gerçek daemon ile test edilmeli.
- Model yardımcı işlemleri için desteklenen eylemler, durum ve iptal semantiği sürümlenmeli. Katalog kimliği, kurulu model ve seçim durumunun karşılaştırılabilirliği için aynı model anahtarı kullanılmalı.
