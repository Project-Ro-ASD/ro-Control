# AI Runtime Compatibility Matrix

The Runtime package is independent evidence of the driver, compute device, device match, Sentinel provider, backend startup and real inference. Sentinel accesses providers such as Ollama, llama.cpp server and LM Studio in this commit. The running device or accelerator is the own decision of the provider/engine. The IPC 1.1 is this decision ro-Controlllama.cpp offers SYCL and OpenVINO for example in its assembly options. This does not verify that these backends are active in the engine pair used. [llama.cpp compilation options](https://github.com/ggml-org/llama.cpp/blob/master/docs/build.md)

| Runtime | Package and driver front review | Device and Sentinel observation | Launch / real inference |
| --- | --- | --- | --- |
| NVIDIA CUDA | Verify the build’s CUDA series, driver, and GPU compute capability together. NVIDIA’s minor compatibility table lists driver families 580 for 13.x, 525 for 12.x, and 450 for 11.x. Check the release notes for architecture and feature exceptions. | PCI ID, accessible device nodes, and NVIDIA probe evidence. Sentinel may provide indirect engine access. | **BLOCKED** for physical GPU, engine startup, and inference evidence. |
| AMD ROCm/HIP | GPU family/gfx, ROCm version, operating system, kernel and user area are verified together. The Fedora package view is independent of the special support table to the version of AMD. | KFD and rendering access, trophy and PCI mapping. Indirect motor probability with Sentinel. | **BLOCKED** physical GPU and real inference. |
| Vulkan | Loader, ICD, physical devices, compute queues and specifications required by the engine. | The software does not carry out a physical accelerator evidence of ICD. The possibility of indirect engine with Sentinel. | **BLOCKED** physical GPU and real inference. |
| Intel Level Zero / SYCL / OpenCL | Loader is controlled separately from Intel compute driver/ICD, render permit and available Intel GPU. | Sentinel IPC 1.1 or provider registry does not directly announce this backend integration. | **BLOCKED** physical and engine proof. |
| OpenVINO | The supported platform and device need a GPU drive with the plugin. | Direct integration was verified in the existing Sentinel source and IPC. | **BLOCKED** engine acceptance. |
| x86_64 and ARM64 CPU | The actual engine assembly needs ISA and model format. The user area is RAM observation and allocation separately. | Local provider can choose back end CPU operation. Isolated Fedora 45 ARM64 client test provides resource for support control. | **BLOCKED** license and source verified local model and real inference. |

[NVIDIA compatibility table](https://docs.nvidia.com/deploy/cuda-compatibility/latest/595/minor-version-compatibility.html) · [NVIDIA release notes](https://docs.nvidia.com/cuda/cuda-toolkit-release-notes/index.html) · [AMD system requirements](https://rocm.docs.amd.com/projects/install-on-linux/en/latest/reference/system-requirements.html) · [Vulkan specification](https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html) · [Intel oneAPI requirements](https://www.intel.com/content/www/us/en/developer/articles/release-notes/oneapi-toolkit/2026.html) · [OpenVINO requirements](https://docs.openvino.ai/nightly/about-openvino/release-notes-openvino/system-requirements.html)

## Fedora and Store

| Preliminary review | Fedora 44 | Fedora 45 |
| --- | --- | --- |
| Fedora `rocm-hip` stable catalog entry | 7.1.1-5.fc44 | 7.2.2-4.fc45 |
| Fedora `oneapi-level-zero` stable loader entry | 1.33.1-3.fc44 | 1.34.0-2.fc45 |
| Fedora `intel-level-zero` stable device runtime record | 26.40.40196.17-1.fc44 | 26.40.40196.15-4.fc45 |
| Fedora `vulkan-loader` stable catalog entry | 1.4.341.0-1.fc44 | 1.4.363.0-1.fc45 |
| DNF dependency resolution, architecture/food, board runtime | **BLOCKED** | **BLOCKED** |
| RO-ASD signature runtime distribution, update and rollback | **BLOCKED** | **BLOCKED** |

The source can be used in the existing Store routing called verified package. It takes manual search if there is no navigation1. RO Store system packages are the owner of Sentinel model files, Ro-Infrastructure production/imza/distribution. The package was not executed. [Fedora ROCm](https://packages.fedoraproject.org/pkgs/rocclr/rocm-hip/) · [Fedora Level Zero](https://packages.fedoraproject.org/pkgs/oneapi-level-zero/oneapi-level-zero/) · [Fedora Intel runtime](https://packages.fedoraproject.org/pkgs/intel-compute-runtime/intel-level-zero/) · [Fedora Vulkan loader](https://packages.fedoraproject.org/pkgs/vulkan-loader/vulkan-loader/) · [Navigation1 teslimi](STORE-NAVIGATION-IPC.md)

## Model memory rating

If the current file size is rolled up to MiB. File size for working memory `max(512 MiB, %25)` This sezgi does not express the measured consumption of KV cache or engine. The 1024 MiB policy share for operating system in the RAM account is divided into. The GPU is assessed via the single device and fresh empty discrete VRAM that runtime is matched. iGPU is not a separate VRAM pool. The conditional fit in the container measurements remains unknown without even being produced. For exact support or unmatchedness, the model requirement is real context and KV budget, offload plan, disk space and the common evidence of the Hetime. `conditional`Incomplete evidence `unknown`. Real token/s and context limit**NOT TESTED**.
