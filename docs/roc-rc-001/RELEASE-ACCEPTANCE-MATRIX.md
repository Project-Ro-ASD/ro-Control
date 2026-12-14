# Final Release Acceptance Matrix

[Yol haritası](../SYSTEM-CONTROL-CENTER-ROADMAP.md), [nihai QA](../ROC-QA-001-FINAL-ACCEPTANCE.md) ve [RC Handoff Checklist](../roc-perf-001/RC-HANDOFF-CHECKLIST.md) karşılaştırıldı. Bağımsız RO-ASD Rev03 kopyası çalışma alanında bulunamadı. Orijinalle bire bir izlenebilirlik **BLOCKED**.

| Alan ve kaynak | Kanıt ve ortam | Sonuç | Açık risk ve kapanış |
| --- | --- | --- | --- |
| Mimari · [ADR](../ADR-001-SERVICE-OWNERSHIP.md) | Fedora 45 AArch64, CTest ve özel D-Bus sahip devri | PASS | Kurulu servis aktivasyonu ve UID sınırı üretim paketinde açık. |
| Donanım · [HW](../ROC-HW-001-RESULTS.md) | Sahte GPU/sysfs ve aygıt yaşam döngüsü | PASS | Fiziksel üretici ve aygıt nesli geri okuması gerekli. |
| Güvenlik · [SEC](../ROC-SEC-001-RESULTS.md) | Yetkilendirme, kimlik ve P0/P1 incelemesi | BLOCKED | Üretim yetkisi, kimlik yarışı ve fiziksel dönüş. |
| Termal · [STAB](../ROC-STAB-001-RESULTS.md) | Kısa yük 12/12, R3 uzun koşusunda üç, RC’de iki ihlal | FAIL | Süreklilik ve bağımsız donanım koruması ayrı kapanır. |
| Teşhis · [DIAG](../ROC-DIAG-001-RESULTS.md) | CTest ve yerel rapor fixture | PASS | Üretim imajında sensör/depolama ve rapor kapsamı açık. |
| Sürücü/firmware · [DRV](../ROC-DRV-001-RESULTS.md) | DriverPage ve sağlayıcı fixture | PASS | Canlı fwupd, akmods, imza ve reboot sonrası kimlik. |
| Güç · [PWR](../ROC-PWR-001-RESULTS.md) | Gecikmeli sağlayıcı, GameMode ve profil fixture | PASS | Canlı TuneD/PPD, AC/batarya ve harici istemci. |
| AI Runtime · [AI](../ROC-AI-001-RESULTS.md) | Sentinel IPC 1.1 CTest fixture | PASS | Kurulu daemon, gerçek inference, eklenti ve metadata. |
| Ekosistem · [INT](../ROC-INT-001-RESULTS.md) | GitHub API kaynak ve sözleşme incelemesi | BLOCKED | Kurulu uçtan uca entegrasyon gerekli. |
| UI/UX · [UI R4](../ROC-UI-006-R4-RESULTS.md) | Dört Qt ölçeği, QML, Drivers, Cooling, offscreen | PASS | Fiziksel Plasma ve ekran kabulü açık. |
| Performans · [R3](../ROC-PERF-001-R3-RESULTS.md) | Sıcak dosya önbelleği, 10 eşlenmiş örnek, yazılım çizimi | PASS | Ölçüm kapsamı yerel. Uzun koşu, soğuk dosya önbelleği ve fiziksel sunum açık. |
| Erişilebilirlik · [UI](../roc-ui-006/VISUAL-ACCEPTANCE.md) | Yerel odak ve Reduced Motion | BLOCKED | Orca, klavye, erişilebilir ad ve kontrast gerçek oturumda gerekli. |
| Yerelleştirme · [R3](../ROC-PERF-001-R3-RESULTS.md) | lupdate, EN/TR/DE/ES başına 1.739/1.739 | PASS | Ana dil redaksiyonu ve RTL açık. |
| RPM/dağıtım · [Fedora](../FEDORA-45.md) | Yerel Fedora 45 AArch64 RPM, %check 32/32, çıkarılan dosyalar | BLOCKED | İzole hedef Fedora 44’te kurulum/güncelleme gerekli. |
| Fiziksel · [HW](../ROC-HW-001-COMPATIBILITY.md) | AArch64 sanal geliştirme ortamı | BLOCKED | Fiziksel donanım planındaki ilgili kombinasyonları tamamla. |
