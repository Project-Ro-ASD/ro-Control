# ROC-INT-001 Ro-Store yönlendirme sözleşmesi

## Doğrulanan durum

GitHub `main` ucu ve yerel kaynak incelemesi aynı commit’i gösterdi (`12beb601c7cbb4552827225fa1ad2bb91a01c3ef`, `v1.2.2`). Masaüstü kimliği `org.projectro.RoStore.desktop` ve giriş noktası `Exec=ro-store`. Uygulama girişinde paket açma CLI seçeneği, dışarıya kayıtlı gezinme D-Bus nesnesi veya URI işleyicisi yok. DNF5 D-Bus kullanımı Ro-Store’un kendi paket arka ucuna ait. [İncelenen Ro-Store kaynağı](https://github.com/Project-Ro-ASD/Ro-Store/tree/12beb601c7cbb4552827225fa1ad2bb91a01c3ef)

`RoStoreClient` üretimde masaüstü kimliğiyle başlatmayı, ardından gerekirse argümansız `ro-store` çalıştırmayı kullanır. Başlatma sonucu işletim sisteminin süreci kabul ettiğini bildirir. Paket adı ro-Control ekranında manuel arama için gösterilir. Kullanıcı isteği, aktif öneri üyeliği ve paket adı doğrulaması gerekir. Paket kimliği süreç argümanlarına eklenmez. İstemci adaptörünün keşif ve gezinme geri çağrıları üretimde boş bırakılır.

## Önerilen oturum D-Bus sözleşmesi

Mevcut masaüstü aktivasyonu geriye uyumlu başlatma sağlar. Yeni CLI bayraklarında çalışan pencereye istek iletmek ve sonucu çağırana döndürmek için ayrıca süreçler arası koordinasyon gerekir. URI işleyicisi tarayıcı dahil daha geniş bir çağıran yüzeyi açar ve yapılandırılmış keşif veya sonuç sağlamaz. Qt D-Bus oturum servisi soğuk başlangıçta aktivasyon, çalışan pencerede aynı gezinme yolu ve zaman aşımıyla sınırlı yapılandırılmış yanıt sağlar.

Önerilen servis `org.projectro.RoStore`, nesne `/org/projectro/RoStore/Navigation`, arayüz `org.projectro.RoStore.Navigation1`.

| Metot | D-Bus imzası | Sonuç |
| --- | --- | --- |
| `GetCapabilities()` | `() → (u, as)` | Ana sözleşme sürümü `1` ve desteklenen yetenekler |
| `OpenPackage(s packageId, s repositoryId)` | `(ss) → ()` | Tam paket kimliğine ait ayrıntı görünümü açıldığında başarı |
| `OpenSearch(s packageId, s repositoryId)` | `(ss) → ()` | Paket adı aramaya yerleştirildiğinde ve arama görünümü açıldığında başarı |

Yetenekler `open_package`, `open_search` ve `repository_hint`. İsteğe bağlı depo kimliği için boş dize kullanılır. Boş olmayan ipucu yalnızca `repository_hint` duyurulduğunda gönderilir ve farklı depoya sessizce geçilmez. Paket kimliğinin ilk karakteri ASCII harf veya rakam olmalıdır. Kalan karakterler için ASCII harf, rakam, nokta, alt çizgi, artı ve tire kabul edilir. Uzunluk 1–128 karakterdir. `..` dizisi ve `unknown` değeri reddedilir. Depo kimliği aynı uzunlukta ASCII harf, rakam, nokta, alt çizgi, iki nokta ve tire kabul eder, ilk karakter ve `..` kuralları aynıdır. Sunucu kimlikleri tekrar doğrular. Paket meta verisi Ro-Store tarafından yerel kurallarıyla çözülür.

Arayüz hatalarının ön eki `org.projectro.RoStore.Navigation1.Error.`. Son ekler `InvalidArgument`, `NotFound`, `Unsupported`, `TemporarilyUnavailable` ve `Failed`. Oturum bağlantısı kesilmesi veya yanıt zaman aşımı `temporarily_unavailable` olarak gösterilir. Desteklenmeyen sözleşme sürümü `incompatible_contract` verir. Aktif çağrı başarısızlığında istemci hata döndürür. Gezinti desteği bulunmayan uygulamada istemci manuel arama yolunu sunar. Eşleşme için izinli öneriden yalnızca paket ve gerekirse depo kimliği aktarılır. Donanım kimliği, sürümler ve makine envanteri yerelde kalır.

## Ro-Store ekibine geliştirme görevi

**Qt oturum D-Bus üzerinden sürüm 1 paket gezinmesini ekle.**

1. Yukarıdaki nesneyi kaydet ve bir oturum aktivasyon dosyası paketle. İlk açılış ve zaten çalışan pencere aynı gezinme işleyicisini kullansın.
2. `GetCapabilities` ile yalnızca uygulanmış özellikleri duyur. Paket ayrıntısı ve paket araması için mevcut katalog gezinmesini kullan. Başarıyı görünüm açıldıktan sonra dön.
3. Boş ve geçersiz kimlik, bilinmeyen paket, depo uyuşmazlığı ve katalog hazırlanırken gelen istek için yapılandırılmış hata dön. Kurulum veya güncelleme başlatan işlem ekleme.
4. Soğuk ve sıcak başlangıcı, geçersiz girdiyi, yanlış depoyu, zaman aşımını ve paket işlemi başlatılmadığını özel test oturumunda doğrula. Ardından ro-Control adaptörünü asenkron oturum D-Bus çağrılarına bağlayıp yayımlanan sürümle test et.

ro-Control testleri sahte sağlayıcıyla sürüm, yetenek, yük ve sonuç eşlemelerini sınar. Üretim D-Bus taşıyıcısının ve gerçek iki uygulamalı testin ön koşulu Ro-Store tarafının sözleşmeyi yayımlamasıdır.
