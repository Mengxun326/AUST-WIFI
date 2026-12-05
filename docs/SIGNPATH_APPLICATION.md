# SignPath Free Signing Application Preparation

Status: **not submitted, not approved, no certificate issued**.
Prepared 2026-12-04 after the maintainer confirmed MIT license alignment.
Public source preparation continued on 2026-12-05.
The provider's current form and review, not this document, determine eligibility.

## Maintainer Checklist

- [x] Existing root MIT copyright retained; installer `LICENSE.txt` aligned to MIT.
- [x] Conflicting custom-license claims removed from the README.
- [x] Draft signing policy and Windows privacy notice prepared.
- [x] Unsigned GitHub-hosted Windows build workflow authored with pinned actions,
      read-only repository permission, artifact provenance and no private secrets.
- [x] Review and commit/push the native sources, workflow and application documents.
- [x] Run the workflow on GitHub and retain a successful public run/artifact link.
- [ ] Enable/confirm GitHub MFA and suitable protected-branch/release controls.
- [ ] Confirm ownership/redistribution rights for all included artwork and dependencies.
- [ ] Ask SignPath about the self-contained Windows App SDK runtime's eligibility.
- [ ] Confirm maintainer/reviewer/approver roles; do not invent a multi-person team.
- [ ] Supply a working maintainer email directly in the official form.
- [ ] Submit the application and respond to review. Approval is not guaranteed.

The native sources, MIT alignment and unsigned workflow have been published to
the public repository. Older locally built RC3 installers retain their original
license notice; source edits do not modify those files. Use a new reviewed CI
build, not a hand-uploaded historical installer, for enrollment. Native packaging
must include `AUST-WIFI-LICENSE.txt` matching the root MIT license.

## Official Links

- Application: https://signpath.org/apply
- Terms: https://signpath.org/terms
- GitHub build-origin integration: https://docs.signpath.io/trusted-build-systems/github

The free service uses a certificate issued to SignPath Foundation, not a personal
certificate issued to the project nickname. It is not a downloadable private PFX.
Do not send private signing keys, campus credentials or identity documents here.

## Project Fields

These are project reference values. For verified form-field labels and individual
entries, see [the Chinese form guide](SIGNPATH_FORM_ZH.md), read from the official
form on 2026-12-05 without submitting personal information or accepting terms.

| Item | Value |
| --- | --- |
| Project | AUST WiFi |
| Repository | https://github.com/Mengxun326/AUST-WIFI |
| Project/download site | https://austlogin.meng-xun.top/ |
| Maintainer | Mengxun326 |
| License | MIT for project-owned code; dependencies retain their own licenses |
| Target | Windows 10 2004+ / Windows 11 x64 native desktop client |
| Build workflow | https://github.com/Mengxun326/AUST-WIFI/actions/workflows/native-build.yml |
| Signing policy | https://github.com/Mengxun326/AUST-WIFI/blob/main/docs/CODE_SIGNING_POLICY.md |
| Privacy notice | https://github.com/Mengxun326/AUST-WIFI/blob/main/docs/PRIVACY_WINDOWS_NATIVE.md |
| Email | Enter your own monitored email in the official application |

## English Description

AUST WiFi is a free campus-network authentication helper for Anhui University of
Science and Technology. The Windows native client uses C++/WinRT and WinUI 3. It
lets users authenticate with their own student or teacher accounts and reconnect
after network interruptions. It uses the school's normal authentication portal;
it does not bypass authentication, scan for vulnerabilities or exploit network
services. Passwords are stored locally using Windows DPAPI and are not sent to
the project's update server.

We would like to apply for SignPath Foundation's free open-source code signing
program for the Windows executable and installer. Project-owned code uses MIT;
the installer license notice has been aligned with the root license. Third-party
dependencies retain their own licenses and signatures. The self-contained Windows
package includes the Microsoft Windows App SDK runtime. Please confirm whether
this redistribution is acceptable under your dependency/system-library rules.

Our GitHub-hosted Windows build workflow uploads unsigned artifacts with source/run
provenance, and its first public run has passed. Signing integration and manual release approval will be
configured according to your review requirements; we do not currently claim that
the project is enrolled or that existing installers have a Foundation signature.

## Public Project History

The repository has been public since 2025-07-23 and has historical Windows
installer releases, including V2.0, V3.0 and v4.2.2. This is maintenance/release
history, not proof of any particular number of active users or a guarantee that
the Foundation's reputation requirement is satisfied.

- Releases: https://github.com/Mengxun326/AUST-WIFI/releases
- Current stable release: https://github.com/Mengxun326/AUST-WIFI/releases/tag/v4.2.2
- Reviewed native build: https://github.com/Mengxun326/AUST-WIFI/actions/runs/47492079795
  (successful, source commit `099746fe53d1ecdcad1d008fc2125ba876dd0d91`,
  53 core assertions, packaged project MIT file and successful unsigned artifact upload).
- The two extra local assertions use an ignored historical signed-manifest fixture;
  do not report them as GitHub CI results.

Before form submission, confirm MFA and branch protection yourself. The initial
API check found `main` unprotected and did not expose a confirmable MFA status.
Public unsigned build artifacts expire after 14 days; retain the run URL, and
produce a new reviewed build if signing enrollment needs a fresh artifact.

## After Approval

Use the actual organization/project/policy identifiers supplied by SignPath.
Configure only the required scoped submission secret and manual approvers.
Install the official GitHub integration with the least required repository access.
Do not create fake identifiers or commit a token. First test the approved signing
configuration, then verify the executable/installer signatures and timestamps.
Only afterward regenerate the final update hashes and signed manifest.

For download/release pages, link the signing policy and privacy notice and add the
provider attribution only when approval and actual signing are in place.
