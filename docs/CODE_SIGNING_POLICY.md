# Code signing policy

Status: **application preparation; not approved or enrolled** (2026-12-04).
Current published/candidate installers must not be described as SignPath-signed.
This policy concerns the Windows native client; Android APK signing is separate.

## Project and Responsibilities

- Source: https://github.com/Mengxun326/AUST-WIFI
- Maintainer/author and proposed reviewer/approver: [Mengxun326](https://github.com/Mengxun326).
- Additional contributors and release approvers must be named before gaining
  signing access. A single maintainer is not independent multi-person review;
  final role separation is subject to SignPath approval.
- Maintainers must enable MFA for GitHub and SignPath before signing enrollment.
  MFA and branch-protection status have not been verified by this preparation.
- External contributions and build-script changes must be reviewed before merge.
  A maintainer must explicitly approve each signing request; no automatic approval
  is permitted solely because a workflow or tag exists.

## Scope and Provenance

Only the project's own Windows executable and installer are proposed for signing.
Do not re-sign Microsoft or other upstream DLLs using the project's subscription.
Upstream licenses and existing signatures must be preserved.
The self-contained Windows App SDK runtime is subject to its own redistribution
license; eligibility for the Foundation's dependency rules must be confirmed.

The `Native Windows unsigned build` workflow builds from source on GitHub-hosted
Windows runners, tests and audits the payload, then uploads unsigned artifacts.
It does not request signatures, create a GitHub Release, upload to the update
server or access private signing material. The reviewed public build including
the packaged MIT notice passed on 2026-12-05:
https://github.com/Mengxun326/AUST-WIFI/actions/runs/47492079795 .
It ran 53 core assertions and audited the production package. The two additional
local assertions use a historical signed-manifest fixture not present in CI.

After approval, SignPath integration must verify build origin, restrict repository
and release refs, and require manual approval. The intended signing order is:
own executable, package the signed executable, then installer. Generate installer
size/hash and the independently RSA-signed update manifest only after the final
Authenticode signature and timestamp have been verified. Re-run tamper checks.
Do not use a previously signed update manifest after changing installer bytes.

## Privacy and Attribution

See [Windows native privacy notice](PRIVACY_WINDOWS_NATIVE.md). Signing credentials
must never be committed or placed in installation payloads. Add any future API
token only through the approved repository/environment secret mechanism.

If approved and actually using the Foundation service, add the following
attribution to the project home page and download/release pages:

> Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

This is planned attribution, not a claim of current sponsorship. The Foundation,
not the project nickname, is the certificate subject/publisher for that service.
Signing does not imply a guarantee of software safety or absence of SmartScreen
warnings. See the [official terms](https://signpath.org/terms).
