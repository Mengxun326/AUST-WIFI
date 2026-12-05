# Windows v5.0 RC3 Release Acceptance

The candidate implements the Windows/Fluent design direction. It is not a Microsoft
certification. Do not publish it to the stable manifest until the pending device
and upgrade checks have real evidence.

## Implemented and Locally Tested

- Native WinUI navigation, theme resources and left-anchored content.
- Bounded account form, optional teacher expander and non-scrolling save bar.
- Draft detection, save/discard/continue confirmation, closing protection.
- Field-level validation, focus on the missing field, Ctrl+S and native Escape.
- Configuration action in the empty home state; distinct network/verification states.
- Login cancellation preserves the automatic-login preference.
- Editing pauses requests; saving or discarding resumes them.
- Network, manifest, hash/storage and user-cancellation feedback are separated.
- Native headings, input labels, password semantics and live-region announcements.
- Opaque dropdown/navigation surfaces in light/dark themes; dedicated high-contrast
  colors use system window colors rather than fixed RGB values.
- Original application logo/icon, self-contained SDK payload, no Qt or developer tools.
- 55 native regression assertions, including signature compatibility and engine
  cancellation/edit-pause/resume using synthetic transports.

The UI automation uses a separate synthetic profile and fake HTTP transports.
It does not submit test credentials or stop the running production client.
For RC2, the same UI suite passed against the filtered installer payload. RC3
uses a separate test-enabled build; the production payload is independently
checked for version, hash, forbidden files and absence of test entry points. The portable
archive passed the developer-file audit (289 entries). Candidate installer Authenticode
status is currently NotSigned; manifest-signature verification is unaffected.

## Required Before Stable Promotion

- [x] Exclude the embedded smoke-test switch and synthetic transports from the
      production build, retaining a separate test-enabled build for UI automation.
- [x] Add a native-aware local signing/preparation and Windows-only deployment
      workflow, with trusted-key verification, dry-run default and rollback tests.
      The old Qt script now rejects 5+ versions. Live deployment is not performed.
- [ ] Finalize native version surfaces and a committed release revision; rebuild
      and audit the final artifact rather than renaming a release candidate.
- [ ] Refresh final website hero/version fallback copy, desktop technology copy
      and screenshots for 5.0. The new deployment workflow updates download metadata,
      not the existing HTML/CSS/JS; current stable website sources remain 4.2.2.
- [ ] Clean Windows 10 and Windows 11 x64 installation without developer tools or
      a preinstalled Windows App SDK runtime; install, launch, uninstall.
- [ ] Actual 4.2.2-to-5.0 upgrade using a backed-up test profile: account and DPAPI
      migration, startup entry, tray, shortcuts, uninstall and rollback.
- [ ] Real campus authentication for student carriers and teacher priority,
      custom router SSID, unavailable SSID, disconnection and sleep/resume.
- [ ] Display scale 100%, 150%, 200%, independent text enlargement and moving the
      window across monitors; no clipped labels or inaccessible commands.
- [ ] Actual contrast themes, transparency/animation preferences and Narrator:
      heading navigation, field names, concise status announcements and dialogs.
- [ ] Keyboard-only workflow: navigation, account entry, errors, teacher expander,
      save/discard/continue, update, tray and closing.
- [ ] Real signed update download, cancellation, disk/permission failure, modified
      installer rejection and installation recovery.

Keep configuration backups under the same Windows account and outside public
release folders. Never upload account backups, logs containing credentials,
private signing material or the synthetic test profile with release artifacts.

The 2026-12-04 preflight reran all 55 core assertions and the complete staged
payload UI suite, compared all 289 ZIP files with staging, and verified a real
WinHTTP/TLS download of the existing signed 4.2.2 release. This is partial update
transport evidence, not completion of the end-to-end 5.0 upgrade gate above.
See NATIVE_V5_PREFLIGHT_2026-12-04.md for evidence, hashes and remaining findings.

## Promotion Procedure

After the checks pass, change the native version to 5.0.0, rebuild and repeat the
core/UI/package audits. Retain the installer AppId and update-signature public key.
Upload the verified installer before the signed manifest; update the download
site last and retain the prior stable manifest and installer for rollback.
Authenticode publisher signing is separate from manifest signing; verify publisher
identity and SmartScreen behavior explicitly rather than claiming that a signed
update manifest signs the executable.
