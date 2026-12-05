# Native Release Preparation

Prepared on 2026-12-04. Current candidate: **5.0.0-rc.3**, not a stable promotion.
The earlier RC2 audit remains a historical record; the two software findings
(embedded smoke mode and the missing native publication workflow) are addressed.
Real-device acceptance and publisher signing remain open.

## Production and Test Separation

- Default native builds exclude the smoke argument, test profile, mock HTTP
  classes and test-mode controller/mutex identifiers at preprocessing time.
- `-EnableSmokeTests` explicitly builds a separate output/intermediate tree.
  Its synthetic settings never change the production startup entry.
- UI automation rejects a production binary before launch. The packager rejects
  a test binary and stale/inconsistent version labels; it always reads the
  production Release directory, never the smoke directory.
- The original icon and avatar are preserved. No Android code/version changes.

## Local Commands

Run from the repository directory in PowerShell 7:

```powershell
.\scripts\build-native.ps1 -Test
.\scripts\build-native.ps1 -EnableSmokeTests
.\tests\native\check-ui.ps1
.\scripts\prepare-native-release.ps1 -SkipBuild -AllowPrerelease -Notes 'Native Fluent UI release candidate.'
.\tests\native\check-package.ps1
$env:PYTHONDONTWRITEBYTECODE='1'
python tests/native/test-release.py
```

Preparation packages the installer and portable ZIP, checks their payload, signs
the manifest with the existing private key and verifies that it matches the
existing client public key. It also asks the native test client to validate the
new signed manifest. There is no unsigned fallback and no SSH/upload/install step.
The existing secret file stays outside the bundle and is never printed.

`build/native-package-receipt.json` records the exact staging directory and
installer/ZIP/application hashes. `build/native-release-receipt.json` identifies
the latest successfully prepared bundle under `installer/native/staged-*`.
Only use that receipt's bundle, not a wildcard over historical candidates.

The bundle contains the installer, signed `update.json`, candidate `release.json`
and a Windows-only deployment script. Android metadata is preserved; the real
repository website metadata and stable manifest are not edited during preparation.

## Deployment After Acceptance and Explicit Approval

Do not deploy this RC to the public stable channel. Once device acceptance passes,
change all native version surfaces to 5.0.0, remove the prerelease resource flag,
commit the reviewed source and repeat all builds, tests and package checks. Do not
use the Qt `release-windows.ps1` script; it explicitly rejects 5+ versions.

The server-side command has no version-specific constants and defaults to dry-run:

```sh
python3 deploy-native-release.py \
  --bundle /private/staging/verified-native-bundle \
  --trusted-header /private/trust/app_config.h \
  --updates-root /www/wwwroot/47_121_180_250/aust-wifi \
  --site-root /www/wwwroot/austlogin.meng-xun.top \
  --backup-root /www/backup/aust-wifi-native
```

The private paths above are illustrative, not directories created by this task.
Provision the trusted public-key header independently from the reviewed source,
outside website roots. Never accept the key supplied by an untrusted bundle and
never upload the private signing key. Keep bundle/backups outside public roots.

Only an explicitly approved stable deployment adds `--apply`. Prereleases are
rejected by default. The command verifies RSA-SHA256/PKCS#1 v1.5 using the trusted
client key, signed/legacy field consistency, installer URL/size/hash, Windows
website metadata, unchanged Android metadata and version ordering. It refuses
different installer bytes at an existing version URL.

Writes are limited to the versioned Windows installer, the historical Windows
download alias, the Windows update manifest and website `release.json`, in that
order. Per-file replacement is atomic. Existing files are backed up first;
ordinary deployment exceptions restore already touched files. `rollback.json`
records backup locations for manual recovery. Process termination or a failed
rollback itself still requires operator recovery; this is not a transactional
filesystem or a guarantee against disk/hardware failure. Nginx, Android artifacts,
site HTML/CSS/JS and unrelated files are not changed.

After an approved deployment, verify public HTTPS responses and full hashes,
old-client detection, website links, and an actual upgrade. Do not use the old
version-pinned `verify-published-release.cjs` as a 5.0 acceptance test unchanged.

## Verified and Pending

Local verification covers 55 native regression assertions, full separate-build
UI automation, production/test guard checks, exact ZIP/staging file equivalence,
original branding, and release validation/rollback tests in disposable directories.
The deployment tests include signature/installer/legacy-field tampering, website
mismatch, Android drift, prerelease permission, immutable version URLs, downgrade
prevention, default read-only behavior and partial-failure rollback.

The server-side script requires Python 3.9 or later. Website download metadata is
prepared, but final hero/fallback version text, desktop technology copy and native
screenshots still need a separately reviewed website update before 5.0 promotion.
Existing HTML/CSS/JS continue to describe the current stable 4.2.2 release.

## Current Artifact Identity

- Installer: `installer/native/AUST-WIFI-Setup-5.0.0-rc.3.exe`, 30543275 bytes.
- Installer SHA-256: `826b8e84d7776009eba009ed2b53e93f6fcbca232351ea8a76915c18a9ef8662`.
- Portable ZIP: `installer/native/AUST-WIFI-Portable-5.0.0-rc.3.zip`.
- ZIP SHA-256: `d01780e8e5445747e7c721c613304478daf678c71b68d95fd36f55cbbdbcb7eb`.
- Signed bundle: `installer/native/staged-5.0.0-rc.3-0f27380892ac440ba0c5573cc715efb4`.
- Payload: 289 ZIP files match staging, with the original icon/avatar and no
  compiled smoke entry, test executable, forbidden development files or private-key extensions.

Both native regression runs passed 55 assertions, including the newly signed
candidate manifest. All 12 deployment tests and the full isolated UI regression
passed. Production UI automation and the old Qt publication command were also
explicitly tested to reject unsafe usage before launching or building.

Still required: clean Windows 10/11 install/uninstall, actual 4.2.2 migration and
rollback under a disposable profile, real campus login, scaling/Narrator coverage,
and a complete final-version update/install test. The installer currently has no
Authenticode publisher signature; manifest signing does not replace it.

No live publication, existing application shutdown or real-account migration was
performed during this preparation. See NATIVE_V5_RELEASE_CHECKLIST.md.
