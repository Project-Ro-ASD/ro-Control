# Read-Only Preview Acceptance Checklist

**Yayın BLOCKED.** `d0ebf74` ayrı `BUILD_READ_ONLY_PREVIEW` CMake dalı, yürütülebilir dosya ve RPM içeriyor. Bu derleme tam ürünün Qt/QML ve backend hedeflerini kurmadan sonlanır. Önizleme, sabit proc/sys yollarından CPU baskısı, bellek ve DRM envanteri okur, çekirdek/OS/mimari bilgisi gösterir. QML yalnız bu snapshot’ı sunar. Bir CLI JSON çıktı seçeneği ve bağımsız bir masaüstü kimliği vardır. Tam ürünle RPM `Conflicts` bildirir. Önizlemede Control1 veya legacy eylemler için placeholder sunulmaz.

| Giriş | Son adayın yerel kanıtı | Durum |
| --- | --- | --- |
| Keşif ve telemetri | Derlenen ve RPM staging içindeki `--snapshot` JSON alanları. Offscreen Qt önizleme açılışı. | PASS |
| Control1 ve legacy D-Bus | Tam ürün adaptörleri, bus policy ve aktivasyon birimleri pakete dahil edilmedi. Temiz Fedora 44/45 konteynerlerinde iki özel D-Bus mutasyon çağrısı ServiceUnknown döndürdü. | PASS, temiz kurulu konteyner ve RPM içeriği |
| CLI | Daemon, session bridge, driver, fan ve güç komutları bilinmeyen seçenek olarak 2 ile çıkar. `--snapshot` sonuna mutasyon seçeneği eklemek de reddedilir. | PASS, paket `%check` |
| GUI doğrudan | QML bağlamında yalnız snapshot var. Yürütülebilir dosya yazabilen backend ve komut çalıştırıcıya bağlanmıyor. | PASS, kaynak ve yerel GUI |
| Helper ve Polkit | RPM içerisinde yalnız bin, .desktop ve LICENSE. Helper, policy, yetenek ve scriptlet girişi yok. | PASS, içerik |
| Başlangıç, ayarlar, kalıcı ve zamanlanmış işlemler | Başlatma sabit yolları okur. Ayrı kimlikli uygulama tam ürün ayar veya politika depolarını açmaz. Periyodik timer snapshot okur. | PASS, kaynak |
| Temiz hedef kurulum ve kaldırma | Fedora 44/45 AArch64 konteynerlerinde DNF transaction, kurulum, dosya doğrulama, derleme ve çalışma zamanı negatifleri, yeniden kurulum ve kaldırma. | PASS, konteyner. Genel Ro-ASD imaj kabulü BLOCKED. |
| Önceki tam sürümden geçiş | RPM çatışma bildirimi var. `--allowerasing`, elle kurulan birimler ve sürmekte olan süreçlerin fiziksel etkisi açık kabul kaydı. | BLOCKED |
| Bağımsız otomatik termal durum | Preview donanım ayarı veya reset çalıştırmaz. Önceki PWM politikasından güvenli dönüş fiziksel ölçüm ister. | BLOCKED |
| Kullanıcı arayüzü kapsamı | Yerel temel telemetri, basit envanter ve CPU baskısı. Tam teşhis kataloğu, geçmiş ve EN dışı önizleme katalogları bu uygulama kapsamında yok. | BLOCKED, dağıtım kabul kapsamı |

Temiz kurulum ile eski tam sürümden geçiş ayrı kapılardır. Geçişte operatör önce mevcut aygıtın fiziksel Auto/default modunu doğrular. Hedef imajda eski sistem ve kullanıcı servisleri, override’lar, servis sahipliği, legacy helper, Polkit ve D-Bus kayıtlarının etkisi yoklanır. Üretim imajında ilgili mutasyon fixture’ları sıfır etki göstermeli ve salt okunur telemetri korunmalıdır.
