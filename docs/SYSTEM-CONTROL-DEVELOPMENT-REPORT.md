# ro-Control sistem kontrol merkezi geliştirme raporu

**Plan temeli** · ro-Control 1.3.5, `3b67f55`, `codex/system-control-center`  
**Hedef ürün** · Ro-ASD sistem kontrol merkezi  
**Durum** · Uygulama planı. Aşağıdaki kabul ölçütleri geliştirme hedefidir.

## 1. Ürün hedefi

ro-Control, kullanıcının sistem durumunu görmesini, bir sorunun kaynağını incelemesini, yetkisi dahilinde müdahale etmesini ve müdahalenin sonucunu doğrulamasını sağlayacak. Örneğin yüksek CPU kullanımından ilgili sürece ve servise geçilebilecek, servis günlükleri açılabilecek, izinli bir yeniden başlatma yapılabilecek ve yeni durum aynı ekranda doğrulanabilecek.

İlk hedef Ro-ASD. Fedora 44/45 paket doğrulamasında deponun mevcut yayın kuralları esas alınacak. Donanıma veya kurulu servis sağlayıcısına bağlı özellikler cihazda algılanan kabiliyete göre sunulacak. Qt/QML arayüzü, C++ modülleri ve mevcut kullanıcı akışları aşamalı olarak geliştirilecek.

| Sürüm | Kullanıcıya açılan kapsam |
| --- | --- |
| Altyapı | Mevcut GPU, fan ve izleme işlevleri için doğrulanmış servis sahipliği ve işlem bazında yetki |
| İlk yönetim sürümü | Ana görünüm, kaynaklar, süreçler, servisler, günlükler, tanılama ve ilk yönetim işlemleri |
| Tam kontrol merkezi 1.0 | İlk yönetim sürümünün üstüne sistem güncellemeleri, depolama sağlığı ve temel disk işlemleri, ağ profilleri, donanım ve güç, platform güvenliği görünümü, temel masaüstü denetimleri |
| 1.0 sonrası | Bölümleme ve biçimlendirme, güvenlik duvarı kural düzenleyicisi, gelişmiş ses yönlendirme, desteklenen cihazlarda firmware uygulama ve uzaktan yönetim için ayrı tasarımlar |

## 2. Mevcut durum ve açığın kaynağı

| Alan | Mevcut yapı | Geliştirme ihtiyacı |
| --- | --- | --- |
| Kaynaklar ve süreçler | CPU, RAM, GPU, disk kullanımı ve ağ sayaçları. Süreç sıralama, sonlandırma ve öncelik değiştirme. | Süreç arama, örnek geçmişi, doğru hedefe işlem, servis bağlantısı ve tutarlı hata durumu. |
| Donanım | NVIDIA sürücü yönetimi, fan profilleri, termal koruma ve GPU güç kontrolleri. | Cihaz başına kabiliyet, politika sahipliği, profil doğrulama ve desteklenen donanım matrisi. |
| Arayüz | Sürücü, monitör, soğutma, sistem ve sistem monitörü sayfaları. | Görev temelli gezinme ve ekrandan ekrana bağlam aktarımı. |
| CLI ve IPC | JSON CLI, oturum D-Bus telemetrisi ve fan/güç çağrıları. | Ortak işlem sonuçları, API sürümü, olaylar, cihaz kabiliyetleri ve uyumluluk sınaması. |
| Çalışma modeli | GUI ve daemon kendi fan/güç denetleyicilerini oluşturuyor ve aynı oturum D-Bus adını kaydetmeye çalışıyor. Daemon kayıt sonucunu kontrol etmeden çalıştığını bildiriyor. | Donanım politikası için tek sahip ve servis sağlığının doğru raporlanması. |
| Yönetici yetkisi | Polkit yardımcısı program adlarını filtreliyor, komut argümanlarını aktarıyor. | İşlem ve hedef bazında doğrulama, test ve işlem kaydı. |
| İşletim sistemi yönetimi | Kaynak izleme, sistem bilgisi ve sürücüye özgü yönetim var. | Genel servis, günlük, ağ, güncelleme, depolama ve güvenlik modülleri. |

Kod referansları · [Başlatma akışı](../src/main.cpp), [D-Bus arayüzü](../src/backend/system/dbusservice.h), [Polkit yardımcısı](../data/helpers/ro-control-helper.sh.in), [Sistem monitörü](../src/qml/pages/SystemMonitorPage.qml). Önceki süreç, disk ve ağ kapsamı [sistem monitörü yol haritasında](SYSTEM-CONTROL-CENTER-ROADMAP.md) kayıtlı.

## 3. Hedef mimari

| Katman | Sorumluluk |
| --- | --- |
| QML ve CLI | Durum gösterimi, kullanıcı girdisi, işlem önizlemesi, onay ve sonucu gösterme. |
| C++ kullanım senaryoları | Kaynak kimliği ve veri doğrulama, kabiliyet kontrolü, hata modeli, işlem takibi ve sağlayıcı seçimi. |
| Sistem servisi | Kalıcı donanım politikası ve sistem geneli işlemlerinin tek sahibi. Makine kapsamındaki API sistem D-Bus üzerinde, çağıran kimliği ve işlem yetkisi doğrulanarak sunulur. |
| Kullanıcı oturumu | Arayüz tercihleri, bildirimler ve masaüstü denetimleri. KDE veya oturum API’leri kullanıcı bağlamında kullanılır. |
| Sağlayıcılar | Linux telemetrisi, systemd, günlükler, ağ, disk, paket ve donanım için ayrı uyarlayıcılar. |

### 3.1 Veri ve işlem sözleşmesi

- Kaynak verisi kimlik, ölçüm zamanı, birim ve kullanılabilirlik taşır. Sıfır ölçüm, henüz örnek alınmamış olması, yetki eksikliği ve sağlayıcı kesintisi ayrı durumlardır.
- Değişiklik istekleri yapılandırılmış parametrelerle alınır. Hedefin mevcut durumu ve geçerliliği işlem anında denetlenir. Süreçlerde PID ile birlikte süreç kimliği veya başlangıç zamanı kontrol edilir.
- Uzun işlemler bir işlem kimliği ve durum döndürür. Başarı, kısmi tamamlanma, iptal, zaman aşımı ve son durumun bilinmemesi ayrı raporlanır. İptal yalnızca sağlayıcı güvenli biçimde desteklediğinde sunulur.
- Aynı hedef için çakışan değişiklikler sıralanır veya gerekçeli hata verir. Tekrar gönderilen bir istekte mevcut işlem ve gerçek sistem durumu kontrol edilir.
- Mevcut CLI komutları, JSON alanları ve kullanımdaki oturum D-Bus çağrıları için sözleşme testleri yazılır. Gerekirse oturum API’si, sistem servisine yönlendiren uyumluluk katmanı olarak geçiş süresince korunur.
- UI tercihleri kullanıcı yapılandırmasında tutulur. Makine politikaları servis sahipliğindeki ayrı depoda tutulur. Ayar geçişi sürümlenir ve eski yapılandırma ile yükseltme sınanır.

### 3.2 Yetkilendirme ve toparlanma

Her yazma işleminin hedefi, izinli eylemi, parametre sınırları ve Polkit politikası tanımlanır. Yerleşik sistem sağlayıcısı kendi yetki denetimini sunuyorsa o mekanizma kullanılır. ro-Control’a özgü yetkiler çağıranın gerçek D-Bus kimliği üzerinden değerlendirilir. Komut satırı köprülerinin kapsamı geçişte küçültülür ve yetkili işlemlerde serbest komut veya argüman aktarımı kaldırılır.

Yetki reddi, yanlış hedef, sağlayıcı kesintisi ve eski veri durumunda işlem güvenli biçimde sonuçlanır. Fan profilleri için servis yeniden başlatma ve donanım erişimi kaybında güvenli davranış gerçek cihazda doğrulanır. Paket, ağ ve depolama işlemlerinin geri dönüşü yalnızca ilgili sağlayıcının desteklediği durumlarda sunulur. İşlem kaydı hedef, zaman, çağıran ve sonuç bilgilerini içerir. Parolalar, anahtarlar ve ham kullanıcı günlükleri işlem kaydına alınmaz.

## 4. İş paketleri ve kabul ölçütleri

Her iş paketi bağlanabilir bir geliştirme bileti olarak kullanılabilir. Sorumlu sütunu ekip rolünü ifade eder. Kişiler ekip tarafından atanır.

| İş | Teslimat | Bağımlılık | Sorumlu | Kabul ölçütü |
| --- | --- | --- | --- | --- |
| A1 | Mevcut GUI, CLI, D-Bus, ayar ve donanım davranışının envanteri. Test ve kaynak tüketimi başlangıç ölçümü. | — | Backend, QA | Mevcut komutlar ve JSON örnekleri kayıtlı. Temiz yapılandırma ve oturum altyapısıyla test sonuçları tekrarlanabiliyor. |
| A2 | Tek sahipli sistem servisinin fan, güç ve termal politika üzerinden ilk uçtan uca uygulaması. | A1 | Backend, Linux entegrasyonu | İki istemciyle tek politika sahibi çalışıyor. İkinci sahip örneği engelleniyor. Servis kayıt hatasında başarısız çıkıyor. Yeniden başlatma ve erişim kaybı doğrulanıyor. |
| A3 | İşlem bazlı yetki, hedef doğrulama ve ortak hata/işlem sözleşmesi. | A1, A2 | Backend, güvenlik incelemesi | Yetki reddi, geçersiz parametre, eşzamanlı istek ve servis kopması testleri geçiyor. Mevcut fan/sürücü akışları doğrulanıyor. |
| B1 | Ana görünüm ve kaynak ekranı. Sistem bilgisi, uyarılar, veri geçmişi, süreç arama ve süreçten servise geçiş. | A1 | UI, Backend | Örnek geçmişi sınırlı bellekte tutuluyor. Eksik veri ve erişim reddi görünür. Sonlandırmadan önce doğru süreç kimliği tekrar doğrulanıyor. |
| B2 | Sistem ve kullanıcı servislerini listeleme ve detay. systemd üzerinden durum, alt durum, başlangıç ayarı ve son hata. | A1 | Linux entegrasyonu, UI | Servis kapsamı doğru görünüyor. Pasif, başarısız, bulunamayan ve erişilemeyen servis durumları ayrı gösteriliyor. |
| B3 | Sistem günlükleri. Servis, zaman dilimi, açılış oturumu ve öncelik filtreleri, sayfalama ve kontrollü dışa aktarma. | B2 | Linux entegrasyonu, UI | Servisten ilgili günlükler tek geçişte açılıyor. Sorgu arayüzü kilitlemiyor. Kullanıcının günlük okuma izinleri korunuyor. |
| B4 | Servis başlatma, durdurma, yeniden başlatma ve güvenli kapsamda açılış ayarı değişikliği. | A3, B2 | Backend, QA | İşlem öncesi hedef ve etki görünür. Son durum systemd üzerinden okunur. Yetki reddi ve sağlayıcı iş hatası ayrı gösterilir. |
| B5 | Tanılama raporu ve destek akışı. Sürüm, kabiliyet, servis durumu, seçilen günlük ve kaynak özeti. | B1, B3 | UI, QA | Kullanıcı paylaşım öncesi içeriği inceliyor. Kimlik bilgileri ve seçilmeyen günlükler dışa aktarılmıyor. |
| C1 | Genel sistem güncellemeleri. Listeleme, işlem önizlemesi, uygulama, sonuç ve yeniden başlatma durumu. | A3 | Paketleme, Backend | Paket kilidi, çevrimdışı durum, kesilen işlem ve yeniden başlatma ihtiyacı görünür. Gerçek kurulum/yükseltme testi geçer. |
| C2 | Depolama. Aygıt, bölüm, bağlama noktası, kapasite, desteklenen aygıtlarda sağlık ve çıkarılabilir disk bağlama/ayırma. | A3 | Linux entegrasyonu, QA | Disk ve bağlama noktası eşlemesi doğru. Meşgul disk, çıkarılan aygıt ve eksik sağlık verisi ayrı gösterilir. Kullanıcının etkin sistem bölümleri kapsam dışında bırakılır. |
| C3 | Ağ. Arayüz ve bağlantı durumu, Wi-Fi ve kayıtlı profil seçimi, bağlanma/ayrılma. | A3 | Linux entegrasyonu, UI | Kablolu, Wi-Fi, çevrimdışı ve sağlayıcı eksikliği sınanır. Başarısız bağlantı sonrası gerçek bağlantı durumu doğrulanır. Gizli bilgiler kayda girmez. |
| C4 | Donanım ve güç. Cihaz envanteri, güç profili ve batarya görünümü, GPU/fan kontrollerinin yeni sahiplik modeline taşınması. | A2, A3 | Donanım, QA | Desteklenmeyen cihazlarda kabiliyet durumu gösterilir. NVIDIA’lı ve NVIDIA’sız makinelerde açılış, askıdan dönüş ve profil geçişi doğrulanır. |
| C5 | Platform güvenliği ve bakım. Secure Boot, disk şifreleme, güvenlik duvarı, SELinux ve mevcutsa firmware güncelleme görünümü. | A1 | Linux entegrasyonu, QA | Durum, kaynağı ve okunamadığında nedeni görünür. Firmware desteği sağlayıcı ve cihaz tarafından doğrulanır. |
| C6 | Masaüstü denetimleri. Desteklenen oturumlarda parlaklık, ses düzeyi, ses çıkışı ve oturum bilgisi. | A1 | Masaüstü, UI | Kullanıcı yetkileriyle çalışır. Oturum veya aygıt değişimi görünür. Desteklenmeyen özellik için uygun durum gösterilir. |
| D1 | Paket, belgeler, erişilebilirlik, yerelleştirme ve hedef platform kalifikasyonu. | İlgili sürüm iş paketleri | Paketleme, QA | Sürüm kapıları sağlanır, paket yükseltmesi ve kaldırması doğrulanır, bilinen sınırlamalar sürüm notuna girer. |

### Sağlayıcı seçimi

Servisler için systemd D-Bus, ağ için NetworkManager, depolama için UDisks2 ilk entegrasyon adayları. Günlük katmanı için yapılandırılmış sorgu, iptal ve sayfalama gereksinimlerini `libsystemd` veya sınırlandırılmış `journalctl` uyarlayıcısıyla karşılaştırın. Güncelleme sağlayıcısını seçmeden önce Ro-ASD'nin kullandığı paket yöneticisi, depo kanalı ve çevrimdışı güncelleme davranışını hedef imajda doğrulayın. Masaüstü ve güç API’lerini hedef Plasma oturumu ve donanım üzerinde doğrulayın. Bu seçimleri kısa birer mimari karar kaydı ve çalışan bir prototiple kapatın.

## 5. Arayüz ve CLI kapsamı

- Ana görünümde mevcut sağlık uyarıları, kaynak kullanımı ve son işlem sonuçları gösterilir. Her öğe ilgili modülün detayını açar.
- Gezinme bölümleri Genel Bakış, Kaynaklar ve Süreçler, Servisler, Günlükler, Güncellemeler, Ağ, Depolama, Donanım ve Güç, Güvenlik ve Oturum olarak düzenlenir. İlk yönetim sürümünde tamamlanan bölümler yayınlanır.
- Her modülde yükleniyor, boş, güncel olmayan, yetkisiz ve sağlayıcı erişilemiyor durumları belirgin olur. Yıkıcı veya bağlantı kesici işlemlerde hedef ve etki onay öncesi gösterilir.
- CLI adayları `services list`, `services status`, `services restart`, `logs`, `updates status`, `storage health` ve `network connections`. Komutlar sürüm kapsamına göre açılır. Otomasyon için JSON ve belgelenmiş çıkış kodları sunulur. Etkileşim gerektiren bir yetki istemi JSON akışından ayrılır.
- Klavye gezinmesi, görünür odak, ekran okuyucu adları ve desteklenen çeviriler her yeni modülün işine dahil edilir.

## 6. Yürütme sırası

| Aşama | Yapılacak iş | Çıkış koşulu |
| --- | --- | --- |
| Başlangıç | A1. Envanter, temiz test ortamı ve servis sahipliği kararı. B2 ve B3 için salt okunur sağlayıcı denemesi paralel ilerleyebilir. | Geliştiriciler aynı başlangıç sonuçlarını alabiliyor ve ilk uçtan uca akış seçilmiş. |
| Altyapı | A2 ve A3. Önce fan politikasını uçtan uca taşı, sonra güç ve diğer kalıcı politikaları taşı. | Tek sahip, yetkilendirme, mevcut komut uyumluluğu ve servis yeniden başlatma sonuçları doğrulanmış. |
| İlk yönetim sürümü | B1–B5 ve D1. Önce kaynak, servis ve günlük gezinmesi. Sonra yetkili servis işlemleri. | Gerçek Ro-ASD oturumunda süreçten servise ve günlüğe geçiş ile yeniden başlatma senaryosu çalışıyor. |
| Tam kontrol merkezi 1.0 | C1–C6 ve D1. A3 sonrası modüller birbirinden bağımsız geliştirilebilir. Depolama ve ağ yazma işlemleri salt okunur entegrasyonları geçtikten sonra açılır. | Kapsam tablosundaki bütün modüller destek matrisine göre tamamlanmış ve paket yükseltme senaryoları geçmiş. |

Takvim için önce A1 ve A2’nin prototipini tamamlayıp bir iş paketinin gerçek eforunu ölçün. Sonra kapasiteye göre hedef tarih verin. Kritik yol A1 → A2 → A3 → B4 → ilk yönetim sürümü. İlk gün açılacak işler A1, servis sahipliği karar kaydı ve salt okunur servis/günlük prototipi.

## 7. Doğrulama ve sürüm kapıları

- **Birim:** Ayrıştırma, donanım kabiliyeti, argüman/hedef doğrulama, eski yapılandırma, zaman aşımı ve hata dönüşü. Testler geçici yapılandırma ve çalışma alanı kullanır.
- **Entegrasyon:** Yalıtılmış D-Bus ve sağlayıcı benzetimleriyle yetki, servis yeniden başlatma, bağlantı kaybı, iki istemci ve çakışan işlemler. QML ve CLI aynı sistem sonucunu gösterir.
- **Hedef cihaz:** Gerçek Ro-ASD oturumu, yönetici ve standart kullanıcı, NVIDIA olan ve olmayan konfigürasyonlar, desteklenen mimariler, Secure Boot, askıdan dönüş ve donanım erişimi kaybı. Sanal makine sonuçları donanım testlerine ek olarak tutulur.
- **Paket:** Temiz kurulum, önceki sürümden yükseltme, paket kaldırma, servis birimleri, Polkit kuralları ve eski kullanıcı ayarlarının geçişi. Fedora 44/45 doğrulaması için mevcut [platform](FEDORA-45.md) ve [yayın](RELEASE-V2.md) kılavuzları esas alınır.
- **Performans:** Boşta CPU ve RSS, ekran açılışı, örnekleme gecikmesi ve büyük süreç listesinin etkisi A1’de cihaz ve örnek aralığıyla kaydedilir. İlk yönetim sürümü adayı aynı koşullarda ölçülür. Kabul edilecek sayısal bütçeler bu başlangıç ölçümünün ardından belirlenir.
- **Yayın:** İş paketi kabul ölçütleri tamamlanmış, testler yeşil, desteklenen yapılandırmalar belgelenmiş ve veri kaybı, yetkisiz işlem veya termal politika kaybına yol açan açık hata kalmamış olmalı.

İnceleme kaydı · 1.3.5 derlendi. İlk CTest çalıştırmasında 18 testten 15’i geçti. Fan ve tercih kalıcılığı testleri geçici `XDG_CONFIG_HOME` ile tekrar çalıştırıldığında geçti. Tek GUI örneği testi kısıtlı ortamda yerel soket açamadı ve sonucu hedef oturumda doğrulanmalı. Bu ölçüm, hedef platform kalifikasyonu yerine geçmez.

## 8. Riskler ve kararlar

| Risk | Alınacak önlem | Kapanış kanıtı |
| --- | --- | --- |
| GUI ve daemon aynı donanım durumuna müdahale ediyor. | Yazma sahipliğini servise taşı, GUI ve CLI erişimini istemciye dönüştür. | İki istemci, servis çökmesi ve yeniden başlatma senaryoları. |
| Yönetici işlemlerinin kapsamı genişliyor. | Hedef başına doğrulama, işlem bazlı yetki ve olumsuz testler. | Reddedilen çağrılarda yan etki oluşmadığı gösterilir. |
| Ağ veya paket işlemi yarım kalıyor. | Sağlayıcı işlem durumunu takip et, tekrar bağlandığında gerçek durumu sorgula. | Kesinti, yeniden bağlanma ve işlem tekrar senaryoları. |
| Donanım veya oturum API’si bulunmuyor. | Kabiliyet algılama ve modüle özel erişilebilirlik durumu. | Sistem sağlayıcısı veya aygıt yokken ilgili modül kararlı çalışır. |
| Yeni modüller eski kullanıcı akışlarını bozuyor. | CLI sözleşme, QML gezinme ve eski ayarlarla yükseltme testleri. | Eski davranış karşılaştırması ve gerçek paket yükseltme sonucu. |

Ekip başlangıçta üç kararı kayda geçirir. Linux entegrasyonu sistem servisi ile kullanıcı oturumu arasındaki görev sınırını belirler. Paketleme ekibi hedef Ro-ASD imajı ve güncelleme sağlayıcısını doğrular. Ürün ve QA ekipleri desteklenen donanım matrisini ve ilk yönetim sürümünün kabul senaryolarını sabitler.

## 9. İlk yönetim sürümü doğrulama kaydı

Servisler ve Günlükler ekranları, süreçten servise geçiş, çalışma zamanı işlemleri, açılış ayarları ve günlük ekranından tanılama önizlemesi yerel çalışma kopyasında uygulanmış durumda.

- Geçici bir kullanıcı servisiyle yeniden başlatma sonrası PID değişikliği ve durdurma doğrulandı.
- Kurulabilir geçici bir kullanıcı birimiyle `disabled → enabled → disabled` geçişi doğrulandı. Birim işlem boyunca pasif kaldı ve test sonunda kaldırıldı.
- Tanılama önizlemesi varsayılan olarak günlük mesajlarını içermez. Kullanıcı mesaj eklemeyi seçerse mevcut filtrelerden yüklenen en yeni 200 kayda kadar rapora alınır. Önizlemedeki metin panoya kopyalanabilir veya yerel bir JSON dosyasına kaydedilebilir.
- Hedef cihazda etkileşimli Polkit onayı ve reddi, fiziksel NVIDIA ve hwmon, askıdan dönüş ve önceki RPM sürümünden yükseltme sürüm kabulünde ayrıca doğrulanmalı.

## 10. Tam kontrol merkezi için ilk salt okunur genişleme

| Alan | Yeni teslimat | Sonraki iş |
| --- | --- | --- |
| Güncellemeler | Sistem ekranında ve `updates status --json` komutunda DNF5 yerel önbelleğinden aday listesi. Eksik önbellek ve kısmi sonuç ayrı durumlar. | Ro-ASD depo sözleşmesi, çevrimiçi önizleme ve işlem sonucu takibi. |
| Depolama | Bağlama ve kapasite durumu, bölüm bazında I/O, üst aygıt ve doğrudan dm-crypt/LUKS eşlemesi. | UDisks2 aygıt envanteri, SMART, çıkarılabilir disk bağlama ve ayırma. |
| Ağ | Arayüz bağlantı durumu, MTU, IP önekleri ve arayüz yeniden oluştuğunda temiz hız örneklemesi. | NetworkManager profilleri, Wi-Fi ağı seçimi ve bağlantı işlemleri. |
| Platform güvenliği | Sistem sayfasında ve sistem tanılama raporunda mevcut SELinux modu. Okunamayan duruma ayrı gösterim. | Güvenlik duvarı, firmware ve çok katmanlı disk şifreleme görünümü. |

## 11. Çevrimiçi güncelleme ve kaynak paketi kontrolü

- Güncellemeler ekranındaki depo yenileme eylemi ve `updates status --refresh --json` aynı DNF5 sorgusunu kullanır. Varsayılan sorgu önbellekten çalışır. JSON çıktısı seçilen veri kaynağını bildirir.
- `updates preview [--refresh] [--json]` ve işlem önizlemesi DNF5 bağımlılık çözümünü çalıştırır ve onayı otomatik reddeder. Çıktı çözücü uyarılarını ve DNF5 çıkış kodunu korur. Güncellemeyi uygulama ve yeniden başlatma durumunu izleme C1 kapsamında açık.
- Kaynak arşivinde journald uygulama dosyalarının bulunması için Git yoksayma kuralı düzeltildi. RPM dosya listesine sistem D-Bus politikası eklendi.
- Fedora 45 aarch64 üzerinde temiz kaynak arşivinden RPM üretildi. RPM derlemesinde 20 CTest ve 8 paket testi geçti. Paketten çıkarılan ikiliyle CLI, D-Bus, grafik arayüzü başlangıcı ve tek örnekten çökme sonrası toparlanma doğrulandı.
- Yalıtılmış kurulum ve kaldırma denemesinde RPM işlem kilidi açılamadı. Önceki sürümden yükseltme ve sistem servislerinin paket betikleriyle doğrulanması, uygun bir hedef oturumda açık.
- Fedora 45 donanım kanıt toplayıcısı bu makinede sürüm kabulü vermedi. Fiziksel NVIDIA, fan donanımı ve askıdan dönüş için desteklenen hedef cihaz gerekiyor.

## 12. Depolama ve ağ yönetimi

- Sistem Monitörü içindeki Depolamayı Yönet ekranı bağlı ve bağlanmamış blok aygıtlarını listeler. SMART sonucu desteklenen ve mevcut kullanıcının okuyabildiği fiziksel aygıtlarda gösterilir. Çıkarılabilir dosya sistemlerinin bağlama ve ayırma işlemleri UDisks üzerinden, kullanıcı oturumu yetkileriyle yürütülür. İşlemden önce aygıt ve izin verilen bağlama noktası doğrulanır, ardından gerçek bağlama durumu tekrar okunur.
- Ağı Yönet ekranı NetworkManager profillerini etkin arayüzle listeler. Kayıtlı profiller bağlanabilir veya ayrılabilir. Wi-Fi taraması yakın ağları gösterir. Açık ağlara tarama listesinden bağlanılır. Güvenli ağlarda önceden kaydedilmiş profil kullanılabilir.
- Parola veya kurumsal kimlik bilgileriyle yeni Wi-Fi profili oluşturma ve fiziksel USB/SMART donanımı üzerinde kabul doğrulaması açık. Yönetim araçları yoksa arayüz sağlayıcı hatası gösterir.

## 13. Depolama, donanım ve güç yönetimi

- Depolamayı Yönet ekranı disk, bölüm ve eşleme hiyerarşisini, model, taşıma türü, salt okunur durum ve algılanan üst LUKS veya dm-crypt katmanını gösterir. SMART önizlemesinde sağlayıcı sunuyorsa sıcaklık, çalışma saati, NVMe dayanım kullanımı ve ortam hata sayısı bulunur.
- Güvenli Çıkar işlemi, kullanılmayan çıkarılabilir USB diskleri UDisks üzerinden kapatır. Bağlı bir dosya sistemi veya etkin eşleme varken işlem engellenir. Başarı, diskin aygıt listesinden kaybolmasıyla doğrulanır.
- Sistem sayfasındaki Donanım ve Güç ekranı, modern ve eski PowerProfiles D-Bus sağlayıcılarından sunulan sistem profillerini okur. Profil değişiklikleri sağlayıcının yetkileriyle yürütülür ve etkin profil tekrar okunur. Batarya şarjı, kapasite sağlığı, döngü sayısı ve güç sensörleri desteklendiğinde gösterilir. GPU ve fan politikaları mevcut ro-Control sistem servisinde kalır.
- Fiziksel USB, farklı SMART aygıtları, gerçek batarya ve fan, NVIDIA, askıdan dönüş ve etkileşimli yetki doğrulaması hedef donanımda açık. Bölümleme ve biçimlendirme ürün planında 1.0 sonrası kapsamda.

## 14. Masaüstü denetimleri

- Sistem sayfasındaki Masaüstü Denetimleri, kullanıcı oturumunun ses çıkışlarını listeler. Varsayılan çıkış seçimi, ses düzeyi ve sessize alma işlemleri ses sunucusunun kullanıcı oturumu üzerinden yürütülür. Her değişiklikten sonra çıkış durumu yeniden okunur.
- Sistem tarafından sunulan donanım arka ışıkları listelenir. Parlaklık değişikliği logind üzerinden yerel oturum yetkisiyle gönderilir, ardından aygıtın sonucu doğrulanır. Harici DDC/CI monitörleri bu sağlayıcının kapsamı dışında.
