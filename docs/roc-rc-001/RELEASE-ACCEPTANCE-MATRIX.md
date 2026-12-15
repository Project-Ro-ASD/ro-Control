# Final Release Acceptance Matrix

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

Önceki kabul makbuzlarının ürün kaynağı `d0ebf74b38ac8eaa1f802d722bbf62bc90eb841d`. Yerel kapanış, bu aday ve kabul belgeleri üzerine Ro-Store Navigation1 istemcisini ekler. Gereksinim numaraları birleşik ROC-RC-001 görevini gösterir. Yerel ortam Fedora 45 AArch64 QEMU ve Qt 6.12.1. Fixture veya kaynak kanıtı ilgili satırda belirtilen kapsamı kapatır. Kurulu Fedora 44/45 ve fiziksel kombinasyonlar için devir koşulları ayrıca belirtilmiştir. Orijinal RO-ASD Rev03 yol haritası çalışma alanında bulunamadı. Gereksinim eşlemesi, özgün kopya sağlanana kadar BLOCKED. [Depodaki System Control Center yol haritası](../SYSTEM-CONTROL-CENTER-ROADMAP.md) · [Kapanış raporu](../ROC-RC-001-RESULTS.md)

| Alan ve gereksinim | Kanıt ve ortam | Sonuç | Açık risk ve kapanış |
| --- | --- | --- | --- |
| 1. Temel mimari, §3–4 | Değişen kaynakta Release 33/33 ve ASan/UBSan 33/33 CTest. Ayrı GUI, Control1 ve sistem/oturum servisi. | PASS | Üretim aktivasyon sınırı için madde 18. |
| 2. Donanım yönetimi, §8 ve §14 | Sahte GPU/sysfs, aygıt revizyonu ve yetki dönüşü. | BLOCKED | Fiziksel hotplug, eski hedef reddi ve geri okuma. |
| 3. Sistem teşhisi, §22 | Diagnostik fixture, sanal konuk raporu ve açılan rapor dialogu. | PASS | Fiziksel sensör ve üretim sağlayıcısı kapsamı madde 2 ve 18. |
| 4. Sürücü ve firmware, §11 ve §33 | DriverPage, fwupd ve yerel Navigation1 D-Bus fixture. | BLOCKED | Kurulu Ro-Store, akmods, imza ve yeniden başlatma sonrası kimlik. |
| 5. Güç yönetimi, §24 ve §35 | Profil/hold, yeniden bağlanma, sağlayıcı gecikmesi ve GameMode fixture. | BLOCKED | Canlı harici hold, AC/batarya ve platform sürücüsü. |
| 6. Güvenlik, §8–9 | Polkit, Control1 sahip devri, eski IPC reddi ve kısmi işlem fixture. | BLOCKED | PID ve fiziksel aygıt yeniden kullanımı, geri okuma, enforcing üretim. |
| 7. Bağımsız fiziksel termal koruma, §13 | Fiziksel stall ve SIGKILL için bağımsız RPM/sıcaklık kanıtı gerekli. | BLOCKED | P0. Kernel, EC veya firmware ile bağımsız korumayı model bazında kanıtla. |
| 8. Uzun süreli kararlılık, §5–10 | 30 dakika, 7.195 tam nesil. Son aday 451/480/780/1.088 ms. | FAIL | Eşik ihlalleri tekrarlandı. Host/QEMU ve fiziksel Linux korelasyonu açık. |
| 9. Global üst başlık, §16 | Qt pencere yakalaması ve `window.header` QML doğrulaması. | PASS | Plasma Wayland büyütme ve geri yükleme örneği geçti. |
| 10. Butonlar ve eylemler, §18–25 | Yerel servis retry, Power kapsamlarına göre iki açık ad, kompakt AI ve teşhis eylemleri. | PASS | Ürün geneli etkileşim kapsamı madde 11 ve 14. |
| 11. UI/UX görsel kabulü, §17 ve §30 | Önce/sonra Qt render, ana rotalar, rapor dialogu ve yerel inceleme başlatıcısı. | BLOCKED | ASUS fixture görseli incelendi. Gerçek OEM, bütün dialoglar ve son kullanıcı görsel kabulü açık. |
| 12. Responsive davranış, §28 | 1024×768, 1280×800, dört ölçek, 1920×1080, 2561×1440, 4K ve ultrawide örnekleri. | PASS | Risk bazlı örnekleme. Wayland büyütme/geri yükleme örneği, fiziksel yüksek yenileme madde 11. |
| 13. Yerelleştirme, §29 | Ana adayda 1.752/1.752 QML anahtarı dört dilde. Almanca Ro-Store etiketi render. | BLOCKED | Ana dil redaksiyonu ve diğer dinamik sağlayıcı hata metinleri. |
| 14. Erişilebilirlik, §27 ve §29 | Klavye, sentetik RTL ve Reduced Motion örnekleri. | BLOCKED | Orca ve platform ekran okuyucu, gerçek yüksek DPI, tüm dialog odak dizileri. |
| 15. Uygulama performansı, §36 | R3 eşlenmiş offscreen referansı, son aday karşılaştırma raporu. | BLOCKED | Fiziksel GPU, soğuk önbellek ve süreklilik. |
| 16. Oyun performansı, §35 | GameMode fixture, gerçek oturumda servis sahibi bulunmadı. | BLOCKED | Steam/Proton, fiziksel GPU, sıcaklık ve enerji ölçümü. |
| 17. RPM üretimi, §11 | `d0ebf74` Fedora 44/45 AArch64 kaynak/ikili üretimleri, tam ve önizleme `%check` makbuzları. | PASS | Fedora 44/45 x86_64/AArch64 ve üretim imzalama ayrıca. |
| 18. Kurulu üretim paketi, §11 | Fedora 44/45 AArch64 konteynerlerinde kurulum, yükseltme, geri alma ve kaldırma geçti. | BLOCKED | Ro-ASD üretim imajı, x86_64, PID 1 systemd ve gerçek Polkit/SELinux/Secure Boot. |
| 19. Salt okunur önizleme, §12 | Ayrı RPM, temiz Fedora 44/45 AArch64 kurulum/yeniden kurulum/kaldırma, pozitif okuma ve negatif D-Bus/CLI. | BLOCKED | Ro-ASD üretim imajı, etkin eski birimlerin devri ve fiziksel Auto/default kabulü. |
| 20. Tam ürün, §12–14 | Tam aday derleme ve fixture kapsamı. | BLOCKED | P0 bağımsız termal koruma, güvenlik ve paket kabulü birlikte. |
| 21. Sentinel entegrasyonu, §34 | IPC 1.1 istemcisi fixture. | BLOCKED | Canlı eklenti, aynı UID çalışan daemon, inference ve teşhis aktarımı. |
| 22. RO-ASD uyumluluğu, §31–35 | Güncel GitHub kaynak incelemesi, Navigation1 yerel istemci fixture ve canlı paketlerin ayrı kaydı. | BLOCKED | İmzalı registry snapshot ve kurulu çok uygulamalı kabul. |
| 23. Genel yayın, §41 | P0, kurulu hedef paket, süreklilik ve canlı entegrasyon kapıları açık. | BLOCKED | Handoff maddelerindeki kapanış makbuzları. |

## Yerel yazılım kapanışı

- **Navigation1 PASS.** Oturum veri yolunda yetenek keşfi, paket ve arama gezinmesi, depo ipucu, yanıt son tarihi, servis sahibi denetimi ve yeni sahip üzerinden yeniden keşif. Kontrollü soğuk aktivasyon ve sahip değişirken eski yanıtın reddi doğrulandı. Manuel arama yolu korunuyor. Kaynak ve XML makbuzu (`../../build/roc-rc-001/local-integration/source.txt`) · İstemci testi (`../../build/roc-rc-001/local-integration/navigation-targeted.log`)
- **Tam yerel regresyon PASS.** Release 33/33, ASan/UBSan 33/33 ve paketleme testleri 16/16. Theme ve DriverPage, iki yapılandırmada %100, %125, %150 ve %200 ölçeklerde geçti. Release CTest (`../../build/roc-rc-001/local-integration/release-ctest.log`) · ASan/UBSan CTest (`../../build/roc-rc-001/local-integration/debug-ctest.log`) · Paketleme testleri (`../../build/roc-rc-001/local-integration/packaging.log`)
- **İnceleme yapılandırması PASS.** Global üst başlığın kaldırıldığı arayüz için yalıtılmış Wayland başlatıcısı açılış denetiminde çalıştı. Kullanıcı görsel kabulü madde 11’de açık. [Görseller ve başlatıcı](UI-VISUAL-BEFORE-AFTER.md)

## Açık kabul kapsamı

- **Fiziksel Linux ve ana makine korelasyonu.** 451, 480, 780 ve 1.088 ms ihlalleri FAIL. 375 ms test sınırı korunuyor. 7.195 neslin tam daemon izinin SHA-256 kaydı doğrulandı. Bu kapanışta uzun koşu tekrarlanmadı. Bağımsız fiziksel termal koruma P0 BLOCKED. [Uzun koşu raporu](LONG-RUNNING-STABILITY-REPORT.md) · Tam daemon izi (`../../build/roc-rc-001/closure/soak-1800/soak-daemon.log`)
- **Üretim ve harici ekipler.** Kurulu Ro-Store, Sentinel eklentisi, imzalı depo/üretim imajı, fiziksel cihaz güvenliği ve son kullanıcı görsel kabulü açık. [Devir listesi](FINAL-RELEASE-HANDOFF-CHECKLIST.md)

## System Tray ve sürüm hazırlığı

Güncel tray, sürüm kimliği ve yayın kapıları [kapanış kaydında](TRAY-AND-RELEASE-CLOSURE.md). Önceki yerel entegrasyon ve paket makbuzları kendi kaynak adaylarına aittir.
