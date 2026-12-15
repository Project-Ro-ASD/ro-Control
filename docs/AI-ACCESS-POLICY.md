# AI Access Policy

| Level | User-approved scope | Acceptance status |
| --- | --- | --- |
| L0 | System data transfer to AI is disabled. | **PASS**. This release contains no IPC call that transfers diagnostics. |
| L1 | Allowlisted, basic read-only system information. | **BLOCKED** on the Sentinel ingestion and scope contract. Local hardware observations do not grant access. |
| L2 | A one-time diagnostic snapshot whose scope the user can review. | Local preview **PASS**. Ingestion, consent, denial, and revocation protocol **BLOCKED**. |
| L3 | Action proposal with a user preview. | Authorization boundary remains a draft. Receipt and display of Sentinel proposals are **BLOCKED**. |

DiagnosticsCenter schema version 1 uses allowlisted numeric and boolean measurements with source, validity, verification level, time, and alias. The sharing preview follows its own read-only path and leaves the full report export state intact. It excludes raw journal and audit entries, endpoints, file paths, machine or account identifiers, hardware serial numbers, and free-form text. Nothing is transferred automatically. Closing the preview removes its contents from view.

Same-UID Sentinel daemon IPC, Sentinel’s tool and approval policies, and ro-Control’s Polkit permissions remain independent boundaries. Sentinel defines a permission matrix and a tool execution gate. IPC 1.1 does not give ro-Control a verified summary of read-only policy or offline mode. Selecting a local provider does not establish that networking is disabled. Offline inference acceptance requires a verified installed model and a controlled run without network access.

AI output, user files, logs, and provider text are untrusted data. Recommendations must show deterministic diagnostic findings, their sources, and uncertainty separately. The result stays unknown when evidence is insufficient. Model output grants no shell, root, or Polkit authority and cannot cause daemon work orders, automatic repairs, or fan, power, or thermal changes. HealthGuard and existing thermal protections retain authority. Sentinel downloads and manages model files through its existing explicit approval flow.

Future consent must name the target Sentinel profile and the scope of a single snapshot. Denial must take effect before any data transfer. Revocation must block new transfers and be able to cancel unfinished analysis. Choosing a local or online destination requires separate consent, a retention policy, and visible approval. [Sentinel security model](https://github.com/sentinel-projects/sentinel/blob/ee2781e2b73a6ae4de276fd5eb24e1050a01e795/docs/security/SECURITY_MODEL.md) · [ro-Control security architecture](AUTHORIZATION.md)
