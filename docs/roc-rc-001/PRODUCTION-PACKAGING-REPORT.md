# Production Packaging Report

| Kontrol | Kanıt | Durum |
| --- | --- | --- |
| Hedef | Ro-Infrastructure Fedora 44 üretim hattı. Geliştirme ve bu regresyon Fedora 45 AArch64. [Güncel ekosistem](ECOSYSTEM-COMPATIBILITY-MATRIX.md) | PASS |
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
