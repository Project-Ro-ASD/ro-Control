# ROC-QA-001 sürüm öncesi takip

## Kritik birleştirme engelleri

- Yerel Release ve ASan/UBSan CTest paketleri 29/29 geçti. Yerel testlerde kritik birleştirme engeli saptanmadı. Sentinel daemon, fiziksel donanım ve uçtan uca paket kabulü aşağıdaki sürüm maddelerine bağlıdır.

## Sürüm öncesi çözülmesi gereken hatalar

- Süreç önceliği değişikliğinde PID, son süreç başlangıç zamanı kontrolü ile PID tabanlı `setpriority()` arasında yeniden atanabilir. Mevcut kimlik kontrolleri risk penceresini azaltır. Mevcut arayüzle atomik hedefleme garantisi verilemez.
- Sentinel IPC v1.1 model kataloğu model ve sağlayıcı kimliği verebilir. Kurulum durumu ve model boyutu için gözlemlenebilir metadata gerekir. Sentinel `ee2781e2` üzerinde genel salt okunur izin özeti ve `securitySettingsState` doğrulanamadı. UI bu alanları doğrulanmamış olarak gösterir.

## Karşı proje bağımlılıkları

- Sentinel gerçek daemon ile aynı kullanıcı hesabında salt okunur durum ve model kataloğu kabulü. ro-Control donanım yetenekleri sözleşmesinin Sentinel tarafında tüketilmesi ve salt okunur izin özeti ayrı işlerdir.
- Ro-Store Navigation1 paket yönlendirme kabulü. Mevcut uygulama açma akışı `launch_app_only` olarak izlenir.
- RO-Repo OEM paketleri. Ro-Infrastructure Sentinel, kernel ve AI runtime bileşen kayıtları ile yayınlanan paketlerin mimari, depo ve imza eşleşmesi. Fedora 44 ve x86_64/aarch64 kabulü ROC-QA-002 kapsamındadır.

## Fiziksel donanım kabul testleri

- x86_64 sistemde RO-Kernel Stable ve Experimental açılışı, çalışan ve sonraki kernel ayrımı, kernel-devel eşleşmesi ve gerçek Secure Boot ile modül imzası.
- NVIDIA, AMD ve Intel üzerinde gerçek inference. Hibrit GPU kimliği, askıdan dönüş, bayat sensör verisi ve yüksek sıcaklıkta güvenli fan davranışı.
- Fiziksel OEM cihazlarda fan, güç profili ve OEM sağlayıcısının denetim yolları arasındaki etkileşim.

## Sonraki sürüme bırakılabilecek iyileştirmeler

- Vulkan enumerasyonunu kararlı PCI kimliğiyle eşleştirecek cihaz bazlı kanıt. Katalog boyutu ve çalışma belleği tahmini için model ve bağlam verisi.
- Aynı cihaz ve oturumda sürümler arası başlangıç, boşta kaynak tüketimi ve IPC sıklığı referansı.
