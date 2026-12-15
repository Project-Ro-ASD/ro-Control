# Button & Action Layout Inventory

Kaynak `d0ebf74`. Aşağıdaki envanter sayfa dosyası ve eylemin bağlı olduğu işlevi gösterir. Repeater içindeki bir denetim, veri başına bir örnek üretir. İkon eylemlerinin görünen kısa metin yerine erişilebilir adı ve tooltip’i ortak bileşenden gelir.

| Rota ve dosya | Eylemler ve backend bağı | RC düzeni |
| --- | --- | --- |
| Kabuk · Main.qml / SidebarMenu.qml | Sayfaya geçiş, sidebar genişliği ve tercihi. | Control1 durum, retry ve System Health kısayolu kabuktan kalktı. Marka ve navigasyon yerinde. |
| Overview · OverviewPage.qml | Teşhis, servis, güç, sürücü, sistem bilgisi ve ekosistem navigasyonu. Grafikte kaynak ve zaman aralığı. | Fonksiyonlar bağlamsal, sistem yazma yolu yok. |
| System Health · DiagnosticsPage.qml | DiagnosticsCenter refresh ve reportPreview. Olay görünürlük/okundu durumu, teknik ayrıntı ve ilgili rotaya geçiş. Audit için mevcut yetki. | Daha yoğun kartlar, satır ayrıntısı ve düşük ağırlıklı ilgili rota. Retry yalnız servis durumu içinde. |
| Hardware · SystemPage.qml | Envanter yenileme, teknik açılım, rapor veya Firmware/Drivers navigasyonu. | Envanter ve servis eylemleri veri kapsamına bağlı. |
| System Monitor · SystemMonitorPage.qml | Süreç yenileme ve filtre, doğrulanmış süreç işlemleri, depolama/bağlama, ağ, GameMode. | Onay gerektiren işlemler mevcut dialogu kullanır. Tehlikeli eylem fixture ile sınırlı test edildi. |
| Live Telemetry · MonitorPage.qml | CPU/bellek/GPU/depolama/ağ alt görünümü, grafik aralığı, paylaşılan buffer ve ilgili sağlayıcı yenileme. | Mevcut grafik kontrolleri ve bilgi açılımları korunur. |
| Drivers · DriverPage.qml | Envanter ve paket durumu, fwupd sorguları, Ro-Store handoff, etkinlik konsolu. | Paket açma ve manuel Ro-Store fallback eylemleri mevcut koşullarına bağlı. Eski İngilizce durum çevirisi düzeltildi. |
| Cooling · FanPage.qml | Telemetri refresh, setup wizard, FanController profilleri, düzenleyici ve Curve Studio. | Adaptif kart seçimi, yerel servis retry, bağlı ve doğrulanmış profilden seçili durum. |
| Power · SystemPage.qml | `refreshPower` ve SystemInfo refresh, `GameModeStatus::refresh`, doğrulanmış profil ayarı ve uygulama hold. | İki Refresh ayrı adlandırıldı. GameMode ölçümü kendi satırında. D-Bus adı disclosure içinde. |
| Local AI · AiRuntimePage.qml | `refreshAsync(true, false)` hızlı yenileme ve `refreshAsync(true, true)` derin sorgu. Sentinel açılışı, paket önerisi ve teşhis önizlemesi. | Kompakt toolbar, son kontrol zamanı metadata, derin sorgu tooltip’i. |
| Services · ServicesPage.qml | Systemd sistem/oturum kapsamı, filtre, envanter yenileme, servis ayrıntısı, loglara geçiş. | Control1 retry servis bağlantısına, systemd retry envanter paneline bağlı. |
| Logs · LogsPage.qml | LogManager kapsamı, takip, filtre, yenileme, kopyalama ve dışa aktarma. | Kapsama bağlı eylemler yerinde. Boş durumda servis navigasyonu gösterilir. |
| RO-ASD Ecosystem · SystemPage.qml | EcosystemCenter yeniden sorgu, bileşen ayrıntıları, Sentinel ve Store handoff. | Ayrıntı açılımı teknik bilgi, dış uygulama açılışı ilgili kartta. |
| Settings · SettingsPage.qml | Dil, tema, görünüm sıfırlama, Reduced Motion ve örnekleme tercihleri. | Seçici/toggle rolü korunur. |
| OEM · VendorDevicePage.qml | OEM sağlayıcısı, doğrulanmış aygıt yeteneği ve ilgili teknik detay. | Koşullu gerçek sağlayıcı bu VM’de görünmüyor. Ayrı ASUS fixture’ı iki sekmede gerçek Qt render’ıyla denetlendi. |

`ActionButton` kompakt denetimde 36 mantıksal ölçekli taban yükseklik ve içerik tabanlı genişlik kullanır. Normal eylemler için mevcut daha geniş ölçü korunur. Teşhis kartında iç kenar boşluğu tema `spaceMd` değerine, başlık aralığı `spaceSm` değerine çekildi. Cooling profil kartlarının simgeleri tema `iconSize` ile ölçeklenir. Odak halkası, hover ve pressed durumları ortak tokenları kullanır. Doğrulanmış profil seçimi Qt erişilebilirlik seçili durumunu da iletir. [Görsel kanıt](UI-VISUAL-BEFORE-AFTER.md)
