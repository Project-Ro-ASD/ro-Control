# ROC-AI-002 Upstream Ecosystem Coordination

This document records the verified cross-project boundaries discovered during **ROC-AI-002** across **Sentinel**, **Ro-Store**, and **Ro-Infrastructure**, and defines the exact minimal upstream tasks required to unlock end-to-end integration without duplicating ownership in `ro-Control`.

## 1. Sentinel (`sentinel-projects/sentinel`, verified at `ee2781e2`, IPC v1.1)

### Already Verified & Consumed by `ro-Control`
- Local Unix Domain Socket transport (`$HOME/.sentinel/run/daemon.sock`, `0700` directory, `SO_PEERCRED` UID verification, newline-delimited JSON, `262144` byte max frame).
- Handshake (`hello` v1.1), `daemon.status`, `model.list`, `model.current`, `model.select` (user-confirmed), `model.helper_state` (`ollamaPuller`), `model.helper_action` (`ollamaPuller`: `pull` / `cancel` / `removeModel`, user-confirmed), and read-only `desktop.settings_service` (`securitySettingsState` when attached).

### Small Upstream Tasks Requested from Sentinel
1. **Read-Only Hardware Capability Ingestion (`ro-control.ai-capabilities.v1`)**:
   - Add an optional IPC v1.2 command (e.g. `hardware.capabilities.update` or a read-only consumer of `ro-control.ai-capabilities.v1` v1.0 JSON) so Sentinel can consume `ro-Control`'s verified CPU/ISA, per-GPU dedicated vs. shared VRAM (`vramPooled: false`), driver, and runtime availability snapshot without re-probing hardware.
   - Contract remains strictly read-only (`readOnly: true`), contains no credentials, process lists, user files, or privileged hooks.
2. **Dedicated Read-Only Permissions Summary Command**:
   - Expose a lightweight read-only command (e.g. `permissions.summary`) returning `defaultPermissionState` (`PermissionPolicyService`) and `networkMode` (`NetworkPolicyService`) independently of `desktop.settings_service` so headless daemon sessions can report policy status cleanly.
3. **Optional Model Runtime Lifecycle & Size Metadata**:
   - Include `size_bytes` and `quantization` fields directly in `model.list` items where known by the provider, and optionally expose explicit model load/unload status if Sentinel adds daemon-level `model.start` / `model.stop` semantics.

## 2. Ro-Store (`Project-Ro-ASD/Ro-Store`)

### Current Verified State
- `ro-Control` preserves `launch_app_only` fallback via `RoStoreClient`. No automatic package installation is performed.

### Upstream Task Requested from Ro-Store
- Expose a versioned local deep-link or D-Bus/IPC contract (`openPackage(packageId, repoId)` / `openSearch(query, repoId)`) so `ro-Control`'s user-confirmed package handoff can navigate directly to AI runtime, driver, or kernel packages instead of launching the top-level Ro-Store window.

## 3. Ro-Infrastructure (`Project-Ro-ASD/Ro-Infrastructure`, verified at `main` `c121890`)

### Verified Responsibilities & Contracts Reused by `ro-Control`
- `Ro-Infrastructure` is RO-ASD's RPM/ISO build, offline GPG signing, Cloudflare R2 publishing, and Backblaze B2 backup pipeline (not an end-user desktop service).
- Verified `config/release.json` v1 contracts reused in `ro-Control` (`repometadata.cpp` & `EcosystemCenter`):
  - Target Fedora release: `44`; architectures: `x86_64`, `aarch64` (+ `noarch`).
  - Canonical R2 origins: `https://packages.ro-asd.org` (`dev`, `beta`, `stable`, `kernel-experimental`) and `https://test-packages.ro-asd.org` (`test`); legacy `repo.ro-asd.org` flagged as legacy.
  - Strict channel separation: `kernel-experimental` is isolated from application channels (`(registered["kind"] == "kernel") == (channel == "kernel-experimental")`).
  - Registered components: `ro-store`, `ro-assist`, `ro-theme`, `ro-control`, `ro-widgets`, `ro-installer`, `ro-asd-repos`.

### Upstream Tasks Requested from Ro-Infrastructure
1. **Register `sentinel` Component** in `config/release.json` once Sentinel's Fedora 44 RPM spec and CI release bundle are ready, enabling verified RO-Repo package recommendations in `ro-Control`.
2. **Register `ro-kernel` Component** (`kind: "kernel"`) for the existing `kernel-experimental` channel once kernel packaging/Secure Boot acceptance criteria in `PLAN.md` are met.
3. **Curated AI Runtime Packages (Optional)**: If RO-ASD ships curated local AI runtime packages (e.g. `llama.cpp` / `ollama` RPMs), register them in `config/release.json` so `ro-Control` can recommend verified RO-Repo packages alongside Fedora/RPM Fusion defaults.
