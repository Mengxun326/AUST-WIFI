# Windows v5.0 Pre-release Audit

Date: 2026-12-04 (Asia/Shanghai).
Candidate: **5.0.0-rc.2**, Windows x64.
Decision: **hold stable promotion; suitable for continued release-candidate testing**.

Follow-up: RC3 addresses the embedded smoke mode and native publication workflow
findings below. See NATIVE_V5_RELEASE_PREPARATION.md for current artifacts and
verification. This report preserves the original RC2 audit evidence.

This audit did not publish files, change either update channel, run an installer,
use real campus credentials, or modify the production account profile.

## Release Findings

### P1: The existing publication workflow does not release the native application

`scripts/release-windows.ps1:163` resolves qmake and builds the Qt application;
passing a 5.0 version to that script would not release the WinUI implementation.
`scripts/deploy-staged-release.py:21` asserts Windows 4.2.2, and its installer
names and deployment paths are specific to the previous release. Its existing
Nginx marker check also deliberately rejects repeating the previous deployment.
`scripts/package-native.ps1` packages a native candidate only: it does not create
and sign a new update manifest or synchronize website release metadata.

Before stable promotion, provide an explicit native release workflow which binds
the final version, audited installer hash/size, RSA-signed manifest and website
metadata. Upload the installer first, manifest second and website last, retaining
a verified rollback. Do not repurpose the old Qt command by changing its version.

### P2: Test mode is still compiled into the shipping candidate

`windows-native/main.cpp:37` defines synthetic HTTP implementations, and the
`--smoke-test` switch selects the test profile and those implementations. The
actual staged executable contains both `--smoke-test` and `NativeSmokeTest`.
The profile is isolated and does not expose real credentials, but this does not
meet the requested release boundary of excluding developer/test facilities.

Use a dedicated test build or a compile-time feature flag disabled in release
packages. Repeat UI tests against a separately enabled test build and run normal
startup checks against the production binary. Test executables and debug symbols
are already excluded as separate files; embedded test code is a distinct issue.

### P2: Candidate identity and reproducibility are not final

The core version, resources, XAML version label and Inno version still identify
5.0.0-rc.2. Native sources, scripts and tests are currently untracked in Git, so
there is not yet a committed release revision/tag corresponding to this payload.
Promote all version surfaces together only after acceptance, commit the intended
sources without secrets/build output, rebuild, and repeat the package audit.
Do not merely rename the RC installer to 5.0.0.

### Distribution Risk: Installer publisher identity is not signed

`Get-AuthenticodeSignature` reports **NotSigned** for the candidate installer.
The working RSA update-manifest signature protects the update metadata; it does
not provide an Authenticode publisher identity or guarantee SmartScreen behavior.
Publisher signing is recommended. If distributing unsigned, explicitly accept
and test that distribution experience instead of describing the installer as
publisher-signed.

## Checks Passed

### Build and Core Logic

Command: `pwsh -File scripts/build-native.ps1 -Test`.
Release application and test executable built successfully; **55 assertions passed**.
Coverage includes protocol variants, callback order, encryption compatibility,
teacher priority, synthetic registry migration/DPAPI scope, invalid manifest and
signature rejection, login cancellation and editing pause/resume.
These are deterministic synthetic tests, not live student/teacher authentication.

### UI Regression

Command: `pwsh -File tests/native/check-ui.ps1 -Executable <staged AUST_WIFI.exe>`.
The complete suite passed against the filtered RC2 payload, including both
dropdowns in light/dark/system themes, sampled contrast, keyboard Escape,
field validation/focus, Ctrl+S, save/discard/continue and close protection,
update cancellation, protected password controls and clean shutdown.
Navigation and InfoBar layout checks passed at widths
720/800/944/960/999/1000/1100. Screenshots are under `build/native-ui/`.
The dark dropdown and wide home screenshots were also visually inspected.

This uses an isolated smoke profile with fake HTTP and is not a complete
accessibility, scaling or real-authentication acceptance test.

### Package Payload and Branding

The portable ZIP has **289 file entries**. Every entry's SHA-256 and relative
path matches the filtered installer staging directory, and file counts agree.
The staged application matches the current Release build. The staged ICO/PNG
match `icons/app.ico` and `android/assets/logo.png`, retaining the original logo.
No forbidden developer/test executable, Qt library, source/script/log file,
debug-symbol file, or private-key extension was found in this payload audit.
This is a file-name and payload-equivalence audit, not a guarantee that arbitrary
binary contents can contain no sensitive data; embedded smoke code is noted above.

The installer SHA-256 was recorded, but its Inno archive was not independently
extracted: installed 7-Zip could not read this installer format. Payload evidence
therefore comes from the staging directory/ZIP and packaging rules, not an actual
clean installation or an independent extraction of the installer.

### Existing Public Update Channel

Command: `node tests/verify-published-release.cjs --remote`.
Passed Windows RSA signature, signed/legacy field consistency, full Windows and
Android artifact downloads and SHA-256, and comparison with local website metadata.
The public versions are still Windows **4.2.2** and Android **1.1.2 (19)**.
This script is version-pinned and must be adapted for a future native promotion.
It does not prove the live website's rendered links have changed or been audited.

Added an opt-in native integration test:
`build/native-tests/AustNativeTests.exe --remote-check build/native-preflight`.
It uses the application's actual WinHTTP/checkUpdate/hash implementations, with
normal TLS validation, to read the signed online manifest and download the
installer into the workspace. **Both size and SHA-256 checks passed** for 4.2.2.
It did not invoke the installer or change the user's update cache.
This verifies transport and existing signing-key compatibility, not a future
5.0 manifest, end-to-end installation, cancellation or rollback.

## Artifact Identity

Staging directory: `build/native-package-stage/4ac34a44e3604853bf24375dbc2465de`.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| AUST-WIFI-Setup-5.0.0-rc.2.exe | 30540026 | F8015159015ADB0D8D9AF25ABE14EB9E36F3857CB156239EDE2396E17E9773E0 |
| AUST-WIFI-Portable-5.0.0-rc.2.zip | 43917359 | 726E546319BDD8530935AC4E65D0BD10E9DF171FFEA38FA443DC4585D2353F7C |

## Acceptance Still Required

- Clean Windows 10 build 19041+ and Windows 11 x64 install/launch/uninstall,
  without Visual Studio or a preinstalled Windows App SDK runtime. This host is
  build 26200 and has developer tooling; local startup is not clean-OS proof.
- Actual 4.2.2 upgrade under a backed-up disposable Windows user profile:
  old DPAPI credentials, startup entry, tray, shortcuts, Qt cleanup, uninstall,
  configuration retention and rollback. Matching AppIds and synthetic registry
  tests are useful but do not replace this test.
- Real campus authentication, all student carrier exits and teacher priority,
  custom router SSID, missing SSID, disconnect/reconnect and sleep/resume.
- 100/150/200 percent display scaling, text enlargement, multiple monitors,
  actual contrast themes, Narrator and complete keyboard-only operation.
- Final signed 5.0 manifest and package: old-client upgrade detection, real
  download cancellation, disk/access failure, tampered installer rejection,
  successful install and interrupted-install recovery.

See `NATIVE_V5_RELEASE_CHECKLIST.md` for the promotion gate. None of these pending
items was marked passed based solely on source review or mock-based testing.
