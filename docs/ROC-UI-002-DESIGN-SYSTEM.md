# ro-Control Design System

ROC-UI-001 incelemesi `be58a9b` sürümünü temel alır. Kullanıcının onayladığı Modern Native yaklaşımı uygulama kabuğunu, form kontrollerini ve içerik hiyerarşisini belirler. Technical Command Center yaklaşımı canlı grafiklerde, kaynak metriklerinde ve donanım ayrıntılarında kullanılır. KDE pencere çerçevesi, sistem yazı tipi ve klavye alışkanlıkları korunur. [ROC-UI-001 denetimi](ROC-UI-001-UI-UX-AUDIT.md)

## Tema ve bileşenler

`Theme.qml` tek renk giriş noktasıdır. Sabitlenmiş Ro-Theme paleti marka, durum, etkileşim ve hareket rollerini sağlar. `ControlMetrics.qml` uygulamaya özgü yüzey, seçim, telemetri ve ölçü rollerini ekler. System modunda Qt pencere, metin, yüzey ve vurgu paleti kullanılır. Light ve Dark için ürün paleti uygulanır. RO Navy `#213966` ve RO Ink `#2B2D2F` üst kaynakta korunur. [Tema](../src/qml/style/Theme.qml) · [Ro-Theme entegrasyonu](RO-THEME.md)

| Rol | Dark | Light |
| --- | --- | --- |
| Pencere | `#111418` | `#F4F6F9` |
| Kenar çubuğu | `#171B21` | `#E9EDF3` |
| Yüzey | `#1E242C` | `#FFFFFF` |
| Kenarlık | `#303844` | `#DCE1E8` |
| Vurgu | `#80A6EA` | `#3059A5` |
| Seçim | `#283A54` | `#D8E3F7` |
| Birincil metin | `#F1F4F8` | `#18212D` |
| İkincil metin | `#A7B0BE` | `#566273` |
| CPU / GPU / bellek | `#6199E8` / `#48B99A` / `#A28AE5` | `#3468AB` / `#16785F` / `#7156AE` |
| Depolama / ağ | `#D9A454` / `#50B5D0` | `#906011` / `#15758C` |

Başlık, bölüm, gövde, açıklama ve metrik başlangıç boyutları sırasıyla 28, 17, 13, 12 ve 30 mantıksal pikseldir. Boşluk ölçeği 4, 8, 12, 16, 24 ve 32 adımdan oluşur. Sayfa kenarı 24, kart içi 16, kart yarıçapı 12, kompakt kontrol yarıçapı 8 ve kontrol yüksekliği 36 mantıksal pikselden başlar. Qt HiDPI dönüşümü ve uygulamanın yazı tipi katsayısı uygulanır. Odak halkası, metinle verilen durumlar ve sembol erişilebilir adları ortak bileşenlerde tanımlıdır. Animasyon süresi Plasma tercihini izler ve Reduce motion seçeneğiyle sıfırlanabilir. Yerel sembol yedekleri proje için çizilmiştir ve GPL-3.0-or-later lisanslıdır.

## Navigasyon ve ölçüm

Kenar çubuğu, 224 veya 64 mantıksal pikselden başlayan iki genişlik kullanır. Kullanıcı tercihi QSettings’te saklanır ve dar yerleşim geçici olarak kompakt görünümü seçer. Sayfalar kimlikle açılır. Gerekli OEM sağlayıcısı kaybolursa Overview açılır. Hardware, Power ve Ecosystem, aynı System bileşeninin ayrı bölümlerini kullanır. Canlı Telemetri ve Sistem İzleyici, ölçüm ve süreç yönetimi için ayrı hedeflerdir.

Overview ve Canlı Telemetri, `TelemetryBuffer` üzerinden var olan sağlayıcı sinyallerini paylaşır. Saklama penceresi 5 dakika ve metrik başına üst sınır 1.202 örnektir. Zaman damgaları yatay ekseni oluşturur. Overview çekirdek GPU örneğini, Canlı Telemetri ise izlemek için seçilen GPU örneğini okur. Örneklenen GPU değiştiğinde GPU geçmişi yeni aygıt için başlar. Geçersiz örnekler ve örneklemenin durduğu aralıklar çizgiyi keser. Sıfır geçerli bir örnektir. Eksik, eski ve desteklenmeyen veriler için ayrı etiketler kullanılır. Görünür sayfa kimliği, istemcide hangi kaynakların örnekleneceğini belirler.

## ROC-UI-002 kapanış ölçümleri

Release ölçümleri yalıtılmış offscreen oturumunda, Qt Quick yazılım çizimiyle, 1280 × 800 mantıksal pikselde ve %100 ölçekte üçer kez alındı. İlk kare Qt başlangıç kancasından itibaren, CPU kullanımı 3–10. saniyelerde ve RSS 10. saniyede ölçüldü.

| Ölçüm | ROC-QA-001 medyanı | ROC-UI-002 medyanı |
| --- | ---: | ---: |
| İlk kare | 882 ms | 785 ms |
| Boşta CPU | %0,86 | %1,86 |
| RSS | 143,6 MiB | 150,9 MiB |

Boşta CPU ve RSS artışları ROC-UI-003 için açık performans bulgularıdır.
