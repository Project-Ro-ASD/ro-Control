# ROC-AI-001 AI runtime uyumluluk matrisi

Runtime paketi, sürücü, compute aygıtı, aygıt eşleşmesi, Sentinel sağlayıcısı, backend başlatma ve gerçek inference bağımsız kanıtlardır. Sentinel bu commit’te Ollama, llama.cpp server ve LM Studio gibi sağlayıcılara erişir. Çalıştırılan cihaz veya hızlandırıcı, sağlayıcının/engine’in kendi kararıdır. IPC 1.1 bu kararı ro-Control’a vermez. Örneğin llama.cpp kendi derleme seçeneklerinde SYCL ve OpenVINO sunar. Bu, kullanılan engine ikilisinde bu backend’lerin etkin olduğunu doğrulamaz. [llama.cpp derleme seçenekleri](https://github.com/ggml-org/llama.cpp/blob/master/docs/build.md)

| Runtime | Paket ve sürücü ön incelemesi | Aygıt ve Sentinel gözlemi | Başlatma / gerçek inference |
| --- | --- | --- | --- |
| NVIDIA CUDA | Gerçek build’in CUDA serisi, sürücü ve GPU compute capability birlikte sınanır. NVIDIA minor uyumluluk tablosu 13.x için 580, 12.x için 525 ve 11.x için 450 sürücü aileleri gösterir. Mimari ve özellik istisnaları için ilgili release notu gerekir. | PCI kimliği, erişilebilir aygıt düğümleri ve NVIDIA probe kanıtı. Sentinel ile dolaylı engine olasılığı. | **BLOCKED** fiziksel GPU, engine başlatma ve inference makbuzu. |
| AMD ROCm/HIP | GPU ailesi/gfx, ROCm sürümü, işletim sistemi, kernel ve kullanıcı alanı birlikte doğrulanır. Fedora paket görünümü AMD’nin sürüme özel destek tablosundan bağımsızdır. | KFD ve render erişimi, agents ve PCI eşlemesi. Sentinel ile dolaylı engine olasılığı. | **BLOCKED** fiziksel GPU ve gerçek inference. |
| Vulkan | Loader, ICD, fiziksel aygıt, compute queue ve engine’in istediği özellikler gerekir. | Yazılım ICD fiziksel hızlandırıcı kanıtı taşımaz. Sentinel ile dolaylı engine olasılığı. | **BLOCKED** fiziksel GPU ve gerçek inference. |
| Intel Level Zero / SYCL / OpenCL | Loader, uygun Intel compute sürücüsü/ICD, render izni ve kullanılabilir Intel GPU ayrı kontrol edilir. | Sentinel IPC 1.1 veya provider registry doğrudan bu backend entegrasyonunu ilan etmiyor. | **BLOCKED** fiziksel ve engine kanıtı. |
| OpenVINO | Desteklenen platform ve aygıtın plugin’i ile GPU sürücüsü gerekir. | Mevcut Sentinel kaynak ve IPC’sinde doğrudan entegrasyon doğrulanmadı. | **BLOCKED** engine kabulü. |
| x86_64 ve ARM64 CPU | Gerçek engine derlemesi, ISA ve model formatı gerekir. Kullanıcı alanı RAM gözlemi ve tahsis ayrı. | Yerel sağlayıcı arka ucu CPU çalışmasını seçebilir. İzole Fedora 45 ARM64 istemci testi destek kontrolü için kaynak sağlar. | **BLOCKED** lisans ve kaynağı doğrulanmış yerel model ve gerçek inference. |

[NVIDIA uyumluluk tablosu](https://docs.nvidia.com/deploy/cuda-compatibility/latest/595/minor-version-compatibility.html) · [NVIDIA release notları](https://docs.nvidia.com/cuda/cuda-toolkit-release-notes/index.html) · [AMD sistem gereksinimleri](https://rocm.docs.amd.com/projects/install-on-linux/en/latest/reference/system-requirements.html) · [Vulkan spesifikasyonu](https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html) · [Intel oneAPI gereksinimleri](https://www.intel.com/content/www/us/en/developer/articles/release-notes/oneapi-toolkit/2026.html) · [OpenVINO gereksinimleri](https://docs.openvino.ai/nightly/about-openvino/release-notes-openvino/system-requirements.html)

## Fedora ve Store

| Ön inceleme | Fedora 44 | Fedora 45 |
| --- | --- | --- |
| Fedora `rocm-hip` stable katalog kaydı | 7.1.1-5.fc44 | 7.2.2-4.fc45 |
| Fedora `oneapi-level-zero` stable loader kaydı | 1.33.1-3.fc44 | 1.34.0-2.fc45 |
| Fedora `intel-level-zero` stable aygıt runtime kaydı | 26.40.40196.17-1.fc44 | 26.40.40196.15-4.fc45 |
| Fedora `vulkan-loader` stable katalog kaydı | 1.4.341.0-1.fc44 | 1.4.363.0-1.fc45 |
| DNF bağımlılık çözümleme, mimari/aygıt, kurulu runtime | **BLOCKED** | **BLOCKED** |
| RO-ASD imzalı runtime dağıtımı, güncelleme ve rollback | **BLOCKED** | **BLOCKED** |

Kaynağı doğrulanmış paket adıyla mevcut Store yönlendirmesi kullanılabilir. Navigation1 yoksa manuel arama sürer. RO Store sistem paketlerinin, Sentinel model dosyalarının, Ro-Infrastructure üretim/imza/dağıtımın sahibidir. Paket kurulumu yürütülmedi. [Fedora ROCm](https://packages.fedoraproject.org/pkgs/rocclr/rocm-hip/) · [Fedora Level Zero](https://packages.fedoraproject.org/pkgs/oneapi-level-zero/oneapi-level-zero/) · [Fedora Intel runtime](https://packages.fedoraproject.org/pkgs/intel-compute-runtime/intel-level-zero/) · [Fedora Vulkan loader](https://packages.fedoraproject.org/pkgs/vulkan-loader/vulkan-loader/) · [Navigation1 teslimi](ROC-INT-001-RO-STORE.md)

## Model bellek değerlendirmesi

Geçerli dosya boyutu varsa MiB’ye yukarı yuvarlanır. Çalışma belleği için dosya boyutuna `max(512 MiB, %25)` eklenir. Bu sezgi, KV cache veya engine’in ölçülmüş tüketimini ifade etmez. RAM hesabında işletim sistemi için 1024 MiB politika payı ayrılır. GPU, runtime’ın eşlediği tekil aygıt ve taze boş ayrık VRAM üzerinden değerlendirilir. iGPU’nun paylaşımlı bellek limiti ayrı bir VRAM havuzu değildir. Container ölçümlerinde koşullu fit dahi üretilmeden kaynak tahsisi bilinmeyen kalır. Kesin destek veya uyumsuzluk için model gereksinimi, gerçek context ve KV bütçesi, offload planı, disk alanı ve runtime kanıtı gerekir. Heuristik sonuçların ortak durumu `conditional`, eksik kanıtta `unknown`. Gerçek token/s ve context sınırı **NOT TESTED**.
