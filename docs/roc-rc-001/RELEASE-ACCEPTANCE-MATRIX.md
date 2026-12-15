# Final Release Acceptance Matrix

İncelenen ürün kaynağı `d0ebf74b38ac8eaa1f802d722bbf62bc90eb841d`. Gereksinim numaraları birleşik ROC-RC-001 görevini gösterir. Yerel ortam Fedora 45 AArch64 QEMU ve Qt 6.12.1. Fixture veya kaynak kanıtı ilgili satırda belirtilen kapsamı kapatır. Kurulu Fedora 44/45 ve fiziksel kombinasyonlar için devir koşulları ayrıca belirtilmiştir. Belirtilen Rev03 belgesinin bağımsız kopyası çalışma alanında bulunamadı. [Yol haritası](../SYSTEM-CONTROL-CENTER-ROADMAP.md) · [Kapanış raporu](../ROC-RC-001-RESULTS.md)

| Alan ve gereksinim | Kanıt ve ortam | Sonuç | Açık risk ve kapanış |
| --- | --- | --- | --- |
| 1. Temel mimari, §3–4 | Release ve ASan/UBSan CTest. Ayrı GUI, Control1 ve sistem/oturum servisi. | PASS | Üretim aktivasyon sınırı için madde 18. |
| 2. Donanım yönetimi, §8 ve §14 | Sahte GPU/sysfs, aygıt revizyonu ve yetki dönüşü. | BLOCKED | Fiziksel hotplug, eski hedef reddi ve geri okuma. |
| 3. Sistem teşhisi, §22 | Diagnostik fixture, sanal konuk raporu ve açılan rapor dialogu. | PASS | Fiziksel sensör ve üretim sağlayıcısı kapsamı madde 2 ve 18. |
| 4. Sürücü ve firmware, §11 ve §33 | DriverPage, fwupd ve paket sınırı fixture. | BLOCKED | Kurulu Ro-Store, akmods, imza ve yeniden başlatma sonrası kimlik. |
| 5. Güç yönetimi, §24 ve §35 | Profil/hold, yeniden bağlanma, sağlayıcı gecikmesi ve GameMode fixture. | BLOCKED | Canlı harici hold, AC/batarya ve platform sürücüsü. |
| 6. Güvenlik, §8–9 | Polkit, Control1 sahip devri, eski IPC reddi ve kısmi işlem fixture. | BLOCKED | PID ve fiziksel aygıt yeniden kullanımı, geri okuma, enforcing üretim. |
| 7. Bağımsız fiziksel termal koruma, §13 | Fiziksel stall ve SIGKILL için bağımsız RPM/sıcaklık kanıtı gerekli. | BLOCKED | P0. Kernel, EC veya firmware ile bağımsız korumayı model bazında kanıtla. |
| 8. Uzun süreli kararlılık, §5–10 | 30 dakika, 7.195 tam nesil. Son aday 451/480/780/1.088 ms. | FAIL | Eşik ihlalleri tekrarlandı. Host/QEMU ve fiziksel Linux korelasyonu açık. |
| 9. Global üst başlık, §16 | Qt pencere yakalaması ve `window.header` QML doğrulaması. | PASS | Plasma Wayland büyütme ve geri yükleme örneği geçti. |
| 10. Butonlar ve eylemler, §18–25 | Yerel servis retry, Power kapsamlarına göre iki açık ad, kompakt AI ve teşhis eylemleri. | PASS | Ürün geneli etkileşim kapsamı madde 11 ve 14. |
| 11. UI/UX görsel kabulü, §17 ve §30 | Önce/sonra Qt render, ana rotalar ve rapor dialogu. | BLOCKED | ASUS fixture görseli incelendi. Gerçek OEM, bütün dialoglar ve son kullanıcı görsel kabulü açık. |
| 12. Responsive davranış, §28 | 1024×768, 1280×800, dört ölçek, 1920×1080, 2561×1440, 4K ve ultrawide örnekleri. | PASS | Risk bazlı örnekleme. Wayland büyütme/geri yükleme örneği, fiziksel yüksek yenileme madde 11. |
| 13. Yerelleştirme, §29 | Ana adayda 1.752/1.752 QML anahtarı dört dilde. Almanca Ro-Store etiketi render. | BLOCKED | Ana dil redaksiyonu ve diğer dinamik sağlayıcı hata metinleri. |
| 14. Erişilebilirlik, §27 ve §29 | Klavye, sentetik RTL ve Reduced Motion örnekleri. | BLOCKED | Orca ve platform ekran okuyucu, gerçek yüksek DPI, tüm dialog odak dizileri. |
| 15. Uygulama performansı, §36 | R3 eşlenmiş offscreen referansı, son aday karşılaştırma raporu. | BLOCKED | Fiziksel GPU, soğuk önbellek ve süreklilik. |
| 16. Oyun performansı, §35 | GameMode fixture, gerçek oturumda servis sahibi bulunmadı. | BLOCKED | Steam/Proton, fiziksel GPU, sıcaklık ve enerji ölçümü. |
| 17. RPM üretimi, §11 | Fedora 44/45 AArch64 kaynak/ikili üretimleri, tam ve önizleme `%check` makbuzları. | PASS | Fedora 44/45 x86_64/AArch64 ve üretim imzalama ayrıca. |
| 18. Kurulu üretim paketi, §11 | Fedora 44/45 AArch64 konteynerlerinde kurulum, yükseltme, geri alma ve kaldırma geçti. | BLOCKED | Ro-ASD üretim imajı, x86_64, PID 1 systemd ve gerçek Polkit/SELinux/Secure Boot. |
| 19. Salt okunur önizleme, §12 | Ayrı RPM, temiz Fedora 44/45 AArch64 kurulum/yeniden kurulum/kaldırma, pozitif okuma ve negatif D-Bus/CLI. | BLOCKED | Ro-ASD üretim imajı, etkin eski birimlerin devri ve fiziksel Auto/default kabulü. |
| 20. Tam ürün, §12–14 | Tam aday derleme ve fixture kapsamı. | BLOCKED | P0 bağımsız termal koruma, güvenlik ve paket kabulü birlikte. |
| 21. Sentinel entegrasyonu, §34 | IPC 1.1 istemcisi fixture. | BLOCKED | Canlı eklenti, aynı UID çalışan daemon, inference ve teşhis aktarımı. |
| 22. RO-ASD uyumluluğu, §31–35 | Güncel GitHub API kaynak incelemesi ve canlı paketlerin ayrı kaydı. | BLOCKED | İmzalı registry snapshot ve kurulu çok uygulamalı kabul. |
| 23. Genel yayın, §41 | P0, kurulu hedef paket, süreklilik ve canlı entegrasyon kapıları açık. | BLOCKED | Handoff maddelerindeki kapanış makbuzları. |
