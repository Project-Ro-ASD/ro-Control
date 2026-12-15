# Known Issues & Release Blockers

| Kapı | Durum | Ortam, sahip ve gereken kanıt |
| --- | --- | --- |
| Tam ürün ve genel yayın | BLOCKED | Fiziksel P0, uzun süreli daemon kararlılığı, üretim RPM ve ekosistem kabulünü birlikte kapat. |
| Preview | BLOCKED | Yerel ayrı RPM üretildi. Üretim imajı kabulü, eski servis/helper geçişi ve fiziksel Auto doğrulaması açık. |
| P0 bağımsız termal koruma | BLOCKED | OEM/GPU ve operatör, gerçek aygıt ve bağımsız sıcaklık/RPM ile stall, kill, sensör kaybı ve güvenli Auto dönüşünü doğrular. |
| RC ve R3 süreklilik | FAIL | VM ve daemon sahipleri, son aday 451/480/780/1.088 ms, önceki RC 422/381 ms ve R3 601/918/2.919 ms olayları ve GUI/gözlemci aralıkları için host ve guest izleriyle kabulü tekrar değerlendirir. |
| Sürücü, firmware, güç ve erişilebilirlik | BLOCKED | Fedora 44/45 imaj, imzalı kernel, fiziksel Plasma GPU/ekran, Orca ve gerçek güç sağlayıcıları. |
| Ro-Store Navigation1 ve Sentinel eklenti | BLOCKED | Yayınlanmış kurulu uçlar ve canlı protokol testleri. Navigation1 yerel istemci taşıyıcısı fixture kapsamındadır. Sentinel IPC 1.1 fixture kapsamı ayrı geçerli. |
| Soğuk önbellek ve ana dil redaksiyonu | NOT TESTED | İzole imajda her soğuk koşudan önce aynı disk/önbellek protokolü, sıcak için ayrı 10 eşlenmiş örnek. Dört dilde ana dil incelemesi. |
| Rev03 izlenebilirliği | BLOCKED | Orijinal Rev03 belgesi ile yerel yol haritası ve kabul maddelerinin bire bir eşleştirilmesi. |
| Ro-Store durum çevirisi | PASS | Almanca Drivers durum sızıntısı d0ebf74 ile düzeltildi. Diğer doğal dil redaksiyonu ayrı kayıt. |
| Local AI etiket yoğunluğu | NOT TESTED | Dar `DetailRow` sütunlarında uzun etiketler sözcük içinde bölünebiliyor. Dört dilde panel başına son kullanıcı incelemesi açık. |
