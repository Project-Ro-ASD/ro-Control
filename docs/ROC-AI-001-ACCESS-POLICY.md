# ROC-AI-001 AI erişim politikası

| Seviye | Kullanıcıya açılan kapsam | Mevcut kabul |
| --- | --- | --- |
| L0 | AI’ya sistem verisi aktarımı kapalı | **PASS**. Bu teslimde teşhis aktarımı yapan IPC çağrısı yok. |
| L1 | İzin listeli temel salt okunur sistem bilgileri | **BLOCKED** Sentinel alım ve kapsam sözleşmesi. Yerel donanım gözlemi erişim izni sayılmaz. |
| L2 | Kullanıcının kapsamını gördüğü, tek seferlik teşhis snapshot’ı | Yerel önizleme **PASS**. Alım, izin verme, reddetme ve iptal protokolü **BLOCKED**. |
| L3 | İşlem önerisi ve kullanıcı önizlemesi | Yetki sınırı taslağı. **BLOCKED** Sentinel öneri alımı ve gösterimi. |

DiagnosticsCenter schemaVersion 1, kaynak, geçerlilik, doğrulama seviyesi, zaman, alias ve izin listeli sayısal/boolean ölçümleri kullanır. Paylaşım önizlemesi ayrı bir salt okunur yol izler. Tam teşhis raporu için hazırlanmış export durumuna dokunmaz. Ham journal ve audit girdileri, uç nokta, dosya yolu, makine veya hesap kimliği, donanım seri numarası ve serbest metin hariç tutulur. Hiçbir otomatik aktarım yoktur. Önizlemeyi kapatmak içeriği görünümden siler.

Sentinel’in aynı UID daemon IPC taşıması, Sentinel’in kendi araç ve approval politikaları ve ro-Control’un Polkit yetkisi bağımsız sınırlar olarak kalır. Sentinel kaynaklarında izin matrisi ve araç yürütme kapısı bulunur. IPC 1.1 istemcisi ro-Control’a doğrulanmış salt okunur politika/çevrimdışı modu özeti sağlamaz. Yerel sağlayıcı seçimi tek başına ağın kapalı olduğunu kanıtlamaz. Çevrimdışı inference kabulü, doğrulanmış kurulmuş model ve kontrollü ağsız koşu bekler.

AI çıktısı, kullanıcı dosyaları, günlükler ve sağlayıcı metni güvenilmeyen veridir. Öneriler için deterministik teşhis bulguları, kaynak ve belirsizlik ayrı gösterilmelidir. Yetersiz gözlemde sonuç bilinmeyen kalır. Model çıktısından shell, root, Polkit yetkisi, daemon iş emri, otomatik onarım veya fan/güç/termal ayarı türetilmez. Mevcut HealthGuard ve termal korumalar yetkilidir. Model dosya indirimi ve yönetimi Sentinel’dedir ve mevcut açık kullanıcı onayı akışına tabidir.

Gelecekte izin, hedef Sentinel profili ve tek snapshot kapsamı için açık olmalı. Kullanıcı reddi veri aktarımından önce kesin sonuç üretmeli. İzin iptali yeni aktarımı engellemeli ve tamamlanmamış analizi iptal edebilmelidir. Yerel/çevrimiçi hedef seçimi ayrı izin, saklama politikası ve görünür onay gerektirir. [Sentinel güvenlik modeli](https://github.com/sentinel-projects/sentinel/blob/ee2781e2b73a6ae4de276fd5eb24e1050a01e795/docs/security/SECURITY_MODEL.md) · [ro-Control güvenlik mimarisi](ROC-SEC-001-SECURITY-ARCHITECTURE.md)
