# Resource & Energy Management Architecture

- Uygulama CPU/RSS ölçümü ro-Control sürecini kapsar. Sentinel ve varsa model sürecinin CPU/RSS ve VRAM ölçümü bağımsızdır. Canlı SEN-RT-001/SEN-MDL-002 sözleşmesi ve inference iş yükü **BLOCKED**.
- Mevcut Monitor ve Live Telemetry görünümleri CPU, GPU, RAM, disk ve ağ kaynaklarının giriş noktasıdır. Kaynak sağlayıcıları ve örnek geçerliliği mevcut backend’de tutulur. HealthGuard örnek aralığı ve ayrı termal havuz korunur.
- Power, ROC-PWR-001 `DeviceManagement` geri okumasını, AC/batarya kanıtını ve GameMode gözlemini bir arada sunar. PPD ve TuneD uyumluluk yüzeyi tek etkin sağlayıcı üzerinden değerlendirilir. GameMode ve PPD’nin aynı aygıtta hangi ayarları değiştirdiği gerçek oturumda **BLOCKED**.
- Batarya sayaçları, aygıt güç örnekleri ve tahmini enerji ayrı kanıt türleridir. CPU ve GPU güç değerlerinin toplamından sistem gücü çıkarılmaz. Batarya ömrü ve enerji tasarrufu için karşılaştırmalı fiziksel ölçüm **BLOCKED**.
- DiagnosticsCenter mevcut güç profili, telemetri ve termal kanıtlarını kullanır. GameMode ve uygulama profili sağlayıcı durumları mevcut teşhis şemasına bağlandı. Kaynak baskısı tanı kuralları ve fiziksel enerji atfı **NOT TESTED**. Yüksek kullanım tek başına arıza kanıtı olarak kullanılmaz.
- OEM, NVIDIA, AMD ve Intel aygıt yolları ayrı capability sonuçları verir. Yeni clock, voltaj, EC, MSR veya sysfs yazma yolu eklenmedi. Test ortamında ölçüm ve kontrol uyumluluğu aygıt ailesi başına **BLOCKED**.

[ROC-PWR-001 mimarisi](../ROC-PWR-001-ARCHITECTURE.md) · [ROC-PWR-001 uyumluluğu](../ROC-PWR-001-COMPATIBILITY.md) · [ROC-STAB-001 sonuçları](../ROC-STAB-001-RESULTS.md)
