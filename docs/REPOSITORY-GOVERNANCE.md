# Repository governance

## Security reporting and support

On 15 December 2026 the repository API reported Private Vulnerability Reporting
enabled. Discussions was enabled with General and Q&A categories. These settings
changed after the ROC-GOV-001 audit. The issue chooser routes usage questions to
Discussions and vulnerabilities to the private reporting form.

A repository administrator can restore private reporting via **Settings →
Advanced Security → Private vulnerability reporting → Enable**. Verify that
[Security Advisories](https://github.com/Project-Ro-ASD/ro-Control/security/advisories)
shows **Report a vulnerability** for a signed-in user. Confirm security
notification coverage with repository administrators and organization security
managers without submitting an advisory.
[GitHub configuration procedure](https://docs.github.com/en/code-security/how-tos/report-and-fix-vulnerabilities/configure-vulnerability-reporting/configure-for-a-repository)

If support policy changes, a repository administrator can enable **Settings →
General → Features → Discussions** or coordinate a verified replacement for
the issue chooser's support link.

## Maintainer decisions

- Review the existing main ruleset **22657352**. Consider requiring one
  approving review and conversation resolution. Require CODEOWNER approval
  after a repository administrator designates a visible team with write access.
  No code owner is configured yet.
  Retain the required **Build & Test** and **RPM Build Check (Fedora 44)** jobs.
- Consider full-length SHA enforcement after checking reusable workflows and
  organization policy. Keep current release permissions and channel rules.
- Coordinate dependency version updates, CodeQL and dependency review with
  Ro-Infrastructure. Secret scanning, push protection, and Dependabot security
  updates are enabled. Fedora container tags and DNF versions can drift.
- Coordinate an SBOM, dependency and container digests, and evaluation
  provenance attestations with the existing central signing and attestation
  process. Record long-lived corresponding-source custody independently of
  temporary workflow artifact retention.
- Track physical thermal protection [#84](https://github.com/Project-Ro-ASD/ro-Control/issues/84),
  preview safety [#85](https://github.com/Project-Ro-ASD/ro-Control/issues/85),
  daemon timing [#86](https://github.com/Project-Ro-ASD/ro-Control/issues/86),
  production security [#88](https://github.com/Project-Ro-ASD/ro-Control/issues/88),
  production packaging [#89](https://github.com/Project-Ro-ASD/ro-Control/issues/89),
  and Rev03 roadmap evidence [#97](https://github.com/Project-Ro-ASD/ro-Control/issues/97)
  in their existing records.
