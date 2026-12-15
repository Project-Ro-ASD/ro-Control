# Sentinel IPC Contract

Source reference Sentinel `ee2781e2b73a6ae4de276fd5eb24e1050a01e795`, `1.0.0-rc.8`. Contract source `protocol/ipc-v1.json`, application source `apps/sentinel-daemon/service/DaemonIpcServer.cpp`. [Sabit source tree](https://github.com/sentinel-projects/sentinel/tree/ee2781e2b73a6ae4de276fd5eb24e1050a01e795)

| Home | IPC 1.1 | ro-Control behaviour |
| --- | --- | --- |
| `hello` | Major, minor, daemon version, talent list and generation | Major 1 and non-responsive minor is accepted. The list is the announcement of Sentinel. |
| `daemon.status` | Working status, version, uptime, active run count and number of sessions | Endpoint is not transferred. With Hello, the generation of numbness makes the snapshot invalid. |
| `model.current` | Selected provider and model ID | A choice inference or GPU start proof is not counted. |
| `model.list` | Provider, model ID, health, catalog status and two summary areas | The current blank array is different cases of unaccessible response and invalid inventory. Provider and model ID are addressed together. |
| `model.select` | `model-selection` posting and open user operation | The current check flow is protected from selected model and permission limits. |
| `model.helper_state` | `ollamaPuller` status and progress view | Case reading is not used as action ability proclaimer. |
| `model.helper_action` | Sentinel aid actions, specific to the component | Available approved client entries are protected. For download, cancellation and removal interface, Sentinel is available. |
| Independent model start/stop, backend startup and inference evidence, and ro-Control diagnostic ingestion | These general-purpose operations have not been verified | Backend is shown as unknown. Diagnostics remain a local preview. |

The requests are sorted in the Unix socket session individually verified. The ownership, index access, spouse UID and 262144 bytes frame limit is maintained. The request ID and response name matches. Different ID responses from the pass and unsynchronous events do not complete the RPC. The selection of over time and transport failure with inventory is invalid. The server error response may remain unknown when received. Manual renewing observes with new session. The view shows the last observation time. The socket has not been added continuously inquiry when there is no.

## Shared Data

The `ro-control.ai-capabilities.v1` contract carries CPU architecture, core and thread observation, ISA, RAM, GPU ID/Class and driver proof, matching runtime and GPU IDs, measurement time, validity and execution environment. Physical verification remains unverified. We do not determine the process allocation of visible memory model within the container. VRAM of separate GPUs is not combined. Sharing memory is kept separately information.

The model name and the `(provider_id, model_id)` key are separate. IPC 1.1 does not guarantee that returned identifiers remain stable across catalog versions. Model version, architecture, parameter count, format, license, source, context, integrity, and CPU/RAM/VRAM/storage requirements remain **BLOCKED** over IPC 1.1. A positive `size_bytes` supplied by the endpoint describes the model size in bytes. The client uses an explicit quantization label when available. A label parsed from the name is only a hint, and these fields may be absent in the source daemon.

## Contract draft to the Sentinel team

The existing IPC 1.1 is protected. Additional field or method is used only when the new talent flag is announced. These are draft requirements until they are decided with the version and the semantic Sentinel team.

- The stable ID connected to the provider’s name to the model records can be added to the name, distribution version, architecture, parameter number, file format, quantization, license, source, installation and verified integrity fields. Bayt and token units should be written open. Unknown value should be null.
- The required proof model default context should separate the selected context, KV cache and engine additional cost, offload layout and storage requirement. Each area has to carry the source, predictive level and measurement time.
- Runtime evidence should report the provider, engine and version, compute backend, device match, startup result, resource use, and controlled inference separately. Each response should bind the generation and observation time.
- Diagnostic analysis starts with one local snapshot whose scope is visible in advance and which requires explicit user consent. The capability must stay within read-only analysis, without invoking actions, tools, or network requests. Test revocation, denial, lifetime, and deletion on exit with both fixtures and a real daemon.
- Actions supported for model auxiliary operations, status and cancellation semantics are not released. The same model switch should be used for compare of catalog ID, board model and selection status.
