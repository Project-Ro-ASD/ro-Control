# Production Packaging Report

> Evidence paths under `build/` refer to local run outputs absent from the tracked repository. The recorded results and original paths are retained below.

| Kontrol | Kanıt | Durum |
| --- | --- | --- |
| Hedef | Önceki Ro-Infrastructure Fedora 44 üretim hattı. Geliştirme ve önceki regresyon Fedora 45 AArch64. [Güncel ekosistem](ECOSYSTEM-COMPATIBILITY-MATRIX.md) | PASS |
| Spec çözümleme | Yerel rpmspec ro-control-1.3.5-1.fc45.aarch64. İlan edilen x86_64/aarch64, Qt6, KF6, Polkit, DNF, RPM ve systemd bağımlılıkları incelendi. | PASS |
| Tam paket dosyaları | CLI/GUI, helper, Polkit, systemd system/user, sistem D-Bus, desktop/AppStream, ikon, man ve tamamlamalar. | PASS |
| Aşamalı CMake kurulumu | DESTDIR ve desktop-file-validate kullanıldı. /usr/local ile yapılandırılmış build üzerinde kurulumda /usr prefix verilmesi systemd dosyalarının ve oluşturulmuş servis yollarının yapılandırma anındaki prefix’ini değiştirmiyor. RPM spec çözümlemesinde configure prefix /usr. Kurulu yolların doğrulaması açık. | PASS |
| Kaynak RPM | Fedora 45 AArch64 üzerinde yerel, imzasız SRPM oluşturuldu. Makbuz build/roc-rc-001/rpm/sha256.txt. | PASS |
| Yerel ikili RPM | Fedora 45 AArch64, ro-control-1.3.5-1.fc45.aarch64.rpm. Spec %check CTest 32/32 (70,27 s), Python 16/16 ve desktop doğrulaması. | PASS |
| Çıkarılan paket içeriği | RPM digest, desktop/AppStream doğrulaması ve CLI --version başarılı. systemd dosyaları /usr/lib/systemd altında, ExecStart /usr/bin/ro-control. D-Bus aktivasyonu systemd birimine işaret ediyor. | PASS |
| Python paketleme | 16/16, yerel bağımlılık/manifest/provenance fixture. | PASS |
| Kurulu RPM ve çalışma zamanı | Üretim Fedora 44 imajı, RPM ve gerçek aktivasyon ile tekrar gerekli. Yerelde /dev/kvm ve hazır test imajı yok. | BLOCKED |
| Preview paketi | Tasarım ve negatif kabul prosedürü hazır. Paket ve kurulu kanıt açık. | BLOCKED |

## Yerel makbuz

Kaynak d26e575719fca61bc69b318f1fcf159fb0acfa00. Yerel imzasız RPM SHA-256 683649310d5647ba5fc98c0de095d40185f81854fdae96a33039a79da23ecf4b. Çıkarılan ro-control ikilisi 81d623414ed7e8995a49f6fd2e77d5449f9fa92de34bcdb27383fbf684c3c3e4. Paket arşivi, dosyalar ve scriptlet kaydı build/roc-rc-001/rpm altında. Çıkarılan içerik yerel bir dizinde doğrulandı. Kurulu sistem işlemleri **BLOCKED**.

## Üretim imajında sorumlu ekip ve kabul

Paket ve imaj ekibi imzalı RPM’i ve eski sürümü referans Fedora 44 KDE imajında önce x86_64, destek kapsamına göre AArch64 üzerinde snapshot’larla sınar. Temiz kurulum, güncelleme, dağıtım yükseltme, kaldırma ve rollback globs yerine gerçek RPM dosya listesinden karşılaştırılır. Desktop/CLI yolları çalışır, kullanıcı ayarları korunur ve eski servis/Polkit kalıntısı bulunmaz. systemd system/user birimleri ve D-Bus policy/activation etkin adları ve doğru yürütülebilir dosyayı gösterir. Enforcing SELinux, Polkit izin/red ve desteklenen fiziksel makinede Secure Boot/modül zinciri ayrı kaydedilir. Tam sürüm için P0 koruma ve fiziksel güvenli geçiş şarttır. İmza, artefakt ve kaynak SHA aynı makbuzda saklanır. Belgelerdeki Fedora 44 eski paket kanıtı adayın kurulu kanıtı olarak kullanılmaz.

## Birleşik aday d0ebf74

14 Aralık Ro-Infrastructure main `887e664501da` altında registry v1, hedef Fedora 44, x86_64/AArch64 ve test/dev/beta/stable ile ayrı kernel-experimental kanalı görüldü. O tarihte #54 açıktı. 15 Aralık `f14bb2eeee44` commit’i ile #54 birleşti ve registry **Fedora 44 ve 45** hedeflerini içeriyor. Konuk Fedora 45 AArch64. Fedora 44 konteyner deseni arm64 manifestine çözüldü. Genel dağıtım kararı Ro-ASD üretim imajı, imzalı repo ve etkin SELinux üzerinde verilmeli. [Upstream makbuzu](ECOSYSTEM-COMPATIBILITY-MATRIX.md)

Tam RPM’de Qt 6/KF6, Polkit, DNF ve RPM bağımlılıkları, desktop/AppStream/ikon/çeviri kaynakları, KDE bildirim dosyası ve CLI tamamı incelendi. CLI ile aynı yürütülebilir sistem Control1/legacy daemon’u ve kullanıcı session bridge’i barındırıyor. Helper root sahipliğinde çalıştırılabilir payload, Polkit eylemleri ve sistem D-Bus aktivasyonu paketleniyor. systemd birimleri kendi kapsamlarında aynı hizmet dosya adını kullanıyor. Fedora 45 konuğunda SELinux devre dışı. Dosya izinleri ve birim izolasyonu statik inceleme kanıtıdır. Enforcing, Secure Boot ve yetkilendirme ajanı kurulu üretim imajında doğrulanmalıdır.

Önizleme bağımsız `ro-control-preview.spec` ile derlenir. AArch64 Fedora 45 SRPM ve RPM üretimi ile `%check` geçti. `rpm -qpl` çıktısında yalnız `/usr/bin/ro-control-preview`, ayrı desktop kaydı ve LICENSE var. Scriptlet yok. `Conflicts: ro-control` mevcut. RPM ve test günlükleri `build/roc-rc-001/closure/rpm/` içinde. Yayın imzası, AppStream/çok dilli önizleme metadatası ve sistem kurulumu için hedef kabul açık.

| Fedora 45 AArch64 önizleme | SHA-256 |
| --- | --- |
| `ro-control-preview-1.3.5-1.fc45.aarch64.rpm` | `6e0915ae79a0dd1b04343f50ca3904e724326786097d0cfd528f15d9d04afc39` |
| `ro-control-preview-1.3.5-1.fc45.src.rpm` | `77199d084c5ac2e714db04fe578a52ac4f764e078f78b00caf47ff8108685bad` |

Tam üretim geçişinde mevcut [kurulu RPM smoke scripti](../../packaging/scripts/smoke-rpm.sh) kullanılmalı. Temiz işlem ve imzayı, normal güncelleme/downgrade ve kaldırmayı, sistem ile kullanıcı birimlerini, gerçek Control1 aktivasyonunu ve SELinux AVC’leri ayrı kaydet. Önizleme, mevcut tam ürünü otomatik silme veya fiziksel cihazı resetleme işlemi sağlamaz. Yanlış geçişin sonucu risk kaydındaki fiziksel P0 ile birlikte değerlendirilir. [Önizleme kabulü](READ-ONLY-PREVIEW-CHECKLIST.md)

Aynı kaynak arşivinden Fedora 45 tam SRPM ve ikili RPM üretildi. İlk tam üretim 143 ile kesildi, temiz tekrar tamamlandı. Tam spec `%check` 32/32 ve Python 16/16. Çıkarılan tam ürün CLI sürümü, desktop ve AppStream doğrulandı. Her iki RPM’in paket özeti doğrulandı ve ikisi yerel imzasız artefakt olarak saklandı. İmza denetiminde yerel önizleme için beklenen imza yokluğu ayrı makbuzda. Korumalı boş rpm köküne doğrudan kurulum girişimi chroot yetkisinde durdu.

| Fedora 45 AArch64 tam aday | SHA-256 |
| --- | --- |
| `ro-control-1.3.5-1.fc45.aarch64.rpm` | `adff41c6591f1be1e38e4c5c2472e73836a535c44d467686e89a1ed064d4a154` |
| RPM’den çıkarılan `/usr/bin/ro-control` | `f9afffa71da3f4a1668a9122d504b0cbd7a6e74f9d435531d4bd94bd05c35615` |
| RPM’den çıkarılan `/usr/bin/ro-control-preview` | `b1c32fd76e2e98ed2b0a6d0ac5a36bdd375bdf187ac18df97d164019797689b0` |

Payload makbuzu (`../../build/roc-rc-001/closure/rpm/fc45-payload-check.log`) · Tam RPM derleme günlüğü (`../../build/roc-rc-001/closure/rpm/full-retry.log`)

### Fedora 44 AArch64 önizleme

Fedora 44 arm64 baz imajı manifest özeti `sha256:c96e0cfbbc8d1b1b6822c593382f870d9f76abc98c88d60d16a5a7ec1af7658e`. İlk bind-mount izin hatası sonrası kaynak arşivi stdin üzerinden rootless Podman’a aktarıldı. Qt 6.11.3 ile SRPM/RPM, `%check`, temiz DNF işlem testi, kurulum, `rpm -V`, JSON ve negatif CLI, offscreen pencere, yeniden kurulum ve kaldırma **PASS**. Önceki tam sürümden geçiş, fiziksel Auto/default ve Ro-ASD imajı kabulü ayrı. Konteyner makbuzu (`../../build/roc-rc-001/closure/rpm/f44-preview/retry.log`)

| Aday hedef paketi | SHA-256 |
| --- | --- |
| Fedora 44 AArch64 preview RPM | `85003e3131ec86b640a369c463a6581a573bfeb72c045a74627ccc9fc92876f7` |
| Fedora 44 AArch64 preview SRPM | `1d2d4552eedc0c32e753a4981b7d6f9cbb733247b093041ec84a1c2fe2766e80` |
| Tam Fedora 45 AArch64 SRPM | `dc6803da29a34da73a42174b11c5ca62225e2d688b2f876d0872d65c6f85dadc` |
| Her iki ürünün aday tar.gz kaynağı | `6563b2854b06a8bab9e96291075d2e665bede9f2e96433ad259d1b985cd1b75d` |

Derleme araçları bulunmayan ikinci Fedora 44 konteynerinde önizleme RPM’i tekrar temiz DNF işlemiyle kuruldu, `rpm -V` ve pencere açılışı geçti. Ayrı test araçları sonradan eklendi. Özel veri yolunda Control1 ve legacy mutasyon çağrıları ikisi de `ServiceUnknown` döndürdü. CLI snapshot ve negatif seçenekler, yeniden kurulum ve kaldırma **PASS**. Temiz runtime makbuzu (`../../build/roc-rc-001/closure/rpm/f44-preview/clean-runtime.log`)

### Fedora 44 AArch64 tam paket

Qt 6.11.3 tabanlı hedef konteynerinde kaynak ve ikili RPM üretildi. Paket `%check` **32/32**, Python **16/16**. İlk kurulu test başlangıcı aynı dizinde iki RPM saydı. Yalnız tam RPM ile tekrar **PASS**. DNF ön işlem, kurulum ve yeniden kurulum, yayımlanmış 1.3.1’den 1.3.5’e güncelleme, kurulu CLI/helper/policy, özel D-Bus Control1/legacy ve session bridge, GUI eşzamanlı açılış ve süreç kaybı sonrası toparlanma, 1.3.1’e geri alma ve kaldırma tamamlandı. Native systemd PID 1 aktivasyonu, enforcing, Secure Boot, x86_64 ve Ro-ASD dağıtım imajı ayrı kapılar.

| Fedora 44 AArch64 tam paket | SHA-256 |
| --- | --- |
| İkili RPM | `6fd4fed9c19790dc4b1e23d0d1c2b47da60a9959f7287178c98239c7c7f00a5c` |
| SRPM | `fc4361824dc67f6bac293939020f2ecd4225fb371897bb3ab60e716617fe215f` |

Fedora 44 derleme makbuzu (`../../build/roc-rc-001/closure/rpm/f44-full/run.log`) · Kurulu paket makbuzu (`../../build/roc-rc-001/closure/rpm/f44-full/smoke-retry/run.log`)

### Fedora 45 AArch64 kurulu tam paket

Temiz Fedora 45 arm64 konteyner manifesti `sha256:dc4565da9a995282fb0de7fbb78f1d7b6d1c7c50289019a3e4a1a7dc6c8145a0`. Derleme bağımlılıkları olmadan DNF işlem testi, tam paket kurulum ve yeniden kurulum geçti. Fedora 44 yapısından Fedora 45 yapısına paket değişimi, `rpm -V`, CLI/helper ve özel veri yolunda iki arayüz, GUI tek örnek ve süreç kaybı toparlanması, Fedora 44 RPM’ine geri alma ve son kaldırma tamamlandı. Bu işlem aynı Fedora 45 konteynerindeki RPM değişimidir. Boot edilen Ro-ASD 44→45 işletim sistemi geçişi ayrı kabul. Kurulu paket makbuzu (`../../build/roc-rc-001/closure/rpm/f45-runtime/run.log`)

Fedora 45 AArch64 tabanında ayrı önizleme konteyneri de temiz RPM kurulumu, `rpm -V`, offscreen GUI, snapshot, negatif CLI ve özel Control1/legacy mutasyon çağrılarının ServiceUnknown ile reddi, yeniden kurulum ve kaldırmayı geçti. Kurulu önizleme makbuzu (`../../build/roc-rc-001/closure/rpm/f45-preview/clean-runtime.log`)
