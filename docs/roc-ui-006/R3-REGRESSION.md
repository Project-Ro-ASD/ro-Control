# ROC-UI-006-R3 otomatik regresyon

Derlemeler Fedora 45 aarch64, Qt 6.12.1 üzerinde. `KF6Notifications` geliştirme RPM’i geçici dizine açıldı ve CMake o SDK’yı kullandı. Ana sisteme RPM kurulumu yapılmadı. D-Bus koşuları ayrı oturumda, geçici XDG dizinleri ve fiziksel mutasyon yapılmadan çalıştı.

| Koşul | Kanıt | Karar |
| --- | --- | --- |
| Release CTest | 32/32, 69,66 s. D-Bus main 17,74 s ve deadline 31,33 s. | PASS |
| Debug ASan/UBSan CTest | 32/32, 82,58 s. D-Bus main 23,10 s ve deadline 31,39 s. `detect_leaks=1`, `abort_on_error=1`, `halt_on_error=1`. | PASS |
| Control1 iki süreçli sahip devri | Release ve Debug tam koşularında geçti. | PASS |
| 250 ms termal hedef | Release baseline/auth/inventory 254/259/258 ms. Debug 257/270/268 ms. Profil Set sırasındaki en büyük aralıklar 251 ve 265 ms. 375 ms fixture eşiği altında. | PASS (fixture) |
| CTest sınırları | D-Bus main/deadline 60 s, QML 30 s. | PASS |
| Dört ekran ölçeği | 1, 1.25, 1.5 ve 2’de QML 49/49, DriverPage 10/10. | PASS |
| Yeni QML fixture’ları | Ortak RTL dropdown odak/Escape, Hardware dışa aktarma klavye akışı, CPU süreç dialogu iptal ve odak dönüşü. | PASS |
| DriverPage popup’ları | Altı dialogun odak, Escape, sayfa gizleme ve küçük pencere sınır kontrolü. Test fikstürünün geçici asset dizininde eski refresh ikon uyarısı var. | PASS |
| Python paketleme | 16/16. | PASS |
| Dil kataloğu | 1.617 etkin QML anahtarı. EN/TR/DE/ES içinde her katalogda 0 eksik. | PASS |
| Services/OEM fixture | Services 4/4, OEM/rota 11/11, dialog kesintisi 3/3. | PASS |
| Tarihsel 552/603 ms kök nedeni | Bu regresyonlar kök nedeni çözmez. Fiziksel termal güvenlik ve üretim kabulü açık. | BLOCKED |

Ham kayıtlar `build/roc-ui-006-r3/` altında. QML ve CTest sınırları, monotonic ölçüm ve backend fixture kaynakları upstream ile aynı.

## ROC-STAB-001 yük koşusu

Release ve Debug’da üçer seri koşu. İki meşgul döngü, testler ve özel D-Bus oturumu CPU 0–1 ile sınırlandı. Her koşuda Control1 sahip devri ve D-Bus main tamamlandı. Kayıtlı en büyük Release aralığı 263 ms, Debug aralığı 289 ms. 375 ms ihlali gözlenmedi. CPU baskısı **PASS**. ROC-STAB-001’in konteynerli bellek baskısı matrisi bu R3 koşusunda **NOT TESTED**.

## Son aday UI doğrulaması

Son ComboBox palet/RTL değişikliği ve GPU işlem reddi testi sonrasında Release ve Debug hedefli CTest **2/2 PASS**. Dört ölçekte QML **50/50**, DriverPage **10/10**. Günlükler `*-final-ctest.log`, `qml-final-*.log` ve `driver-final-*.log`.

| Son aday ek fixture | Kanıt | Karar |
| --- | --- | --- |
| Özel oturumda Control1 GUI kopuş ve geri dönüş | İlk daemon ile CPU geçmişi 2, kopuşta 5, ikinci daemon ile 7 satıra ulaştı. | PASS |
| Firmware alt görünümü | Sahte fwupd, tek USB aygıt ve LVFS adayı. Düşük batarya eşiği güncellemeyi engelledi. | PASS |
| Logs ve süreç görsel fixture’ları | Bekleme, boş, yetki reddi ve hata; GPU kimlik reddi ve CPU öncelik onayı. | PASS |

Son aday tam tekrarında iki seri CTest süreci ayrı CPU kümelerinde çalıştı. Release **32/32 PASS** (69,69 s), Debug ASan/UBSan **32/32 PASS** (79,65 s). Main/deadline Release 17,32/31,34 s ve Debug 22,90/31,41 s. Monotonik termal maksimum Release 258 ms, Debug 268 ms. `release-final-full.log` ve `debug-final-full.log`.

Geçici `DESTDIR` kurulumunda D-Bus aktivasyon kaydı, Polkit politikası, sistem ve kullanıcı birimleri ve KDE bildirim kaydı doğrulandı. **PASS** (CMake kurulum içeriği). Kurulu RPM ve üretim aktivasyonu **BLOCKED**.
