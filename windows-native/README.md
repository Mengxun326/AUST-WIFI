# Windows v5.0 Native Release Candidate

This is the Windows-only, Qt-free successor to the stable desktop client.
The current version is **5.0.0-rc.3**, pending the real-device release gates below.
Android is unchanged. The legacy Qt release script refuses native 5+ versions.

## Build and Test

Requirements: Visual Studio 2022 C++ desktop tools (v143), Windows SDK
10.0.19041.0, NuGet access, and Inno Setup 6 for the optional installer.
Windows App SDK, C++/WinRT and nlohmann/json versions are pinned in the project.

```powershell
.\scripts\build-native.ps1 -Test
.\scripts\build-native.ps1 -EnableSmokeTests
.\tests\native\check-ui.ps1
.\scripts\package-native.ps1 -SkipBuild
.\tests\native\check-package.ps1
```

Executable: `build/native/Release/AUST_WIFI.exe`.
Installer: `installer/native/AUST-WIFI-Setup-5.0.0-rc.3.exe`.
The executable requires its complete output directory, including Windows App SDK
runtime binaries, PRI resources, XAML and images. Do not distribute the EXE alone.
The installer excludes designer, diagnostic and debug artifacts.
Test executables are built separately under `build/native-tests`, never packaged.
UI test builds use `build/native-smoke/Release` and their own intermediate files.
The production binary does not compile the smoke switch, profile or synthetic
transports. UI automation refuses production executables before starting them;
packaging rejects test-enabled binaries.

For local signed release preparation, use
`scripts/prepare-native-release.ps1 -AllowPrerelease` for this candidate. It does
not upload anything. See `docs/NATIVE_V5_RELEASE_PREPARATION.md` for the local
bundle, trusted-key deployment, verification and remaining acceptance gates.

## Architecture

- `main.cpp`: native WinUI shell, view-state projection, tray and lifecycle.
- `MainWindow.xaml`: four responsive pages using actual WinUI controls.
- `engine.*`: serial background state machine; worker-to-UI immutable snapshots.
- `core.*`: WinHTTP cancellation and deadlines, WLAN discovery, settings and DPAPI.
- `portal.cpp`: Qt-free port of the stable Dr.COM discovery/authentication protocol.
- `update.cpp`: CNG RSA-SHA256 validation and verified installer downloads.

`Http::get` is virtual so protocol tests use deterministic, synthetic responses
without submitting credentials. Production never exposes complete HTTP response
bodies, query URLs, account names or passwords in error messages.

## Compatibility

Settings remain in `HKCU\Software\AUST_WIFI\Config`, including `student` and
`teacher` subkeys. DPAPI keeps the stable `dpapi:` Base64 format and UTF-8 entropy
`AUST-WIFI credential v1:<scope>`. Successful import rewrites plaintext credentials
as DPAPI; failed decryption does not overwrite ciphertext. Clearing imported
accounts is remembered so the old single-account configuration is not resurrected.

The installer retains the stable AppId and install directory. Do not install this
preview over a working installation until the upgrade checks below have passed.
`--show` opens the window; startup otherwise remains background-first for configured
users. `--background` is used by the per-user startup entry. Closing the window
obeys the tray setting. Windows 10 2004+ and Windows 11 x64 are the target platforms.

The stable manifest endpoint and RSA public key remain unchanged. Preview builds
do not upload artifacts or alter the stable server manifest. A 5.0.0 stable release
sorts above this preview; the existing 4.2.2 release does not trigger a downgrade.
No privileged service, browser engine, telemetry or Android changes are introduced.

## Release Gates

Automated protocol tests and local UI smoke tests do not establish production
readiness. Before promoting 5.0.0, complete and record:

- Real campus login for all three student carriers and teacher accounts.
- Custom router SSID, unavailable SSID, disconnection, network switch and resume.
- Native client unattended reconnection and retry/cooldown behavior on hardware.
- Clean Windows 10/11 installs without development tools or a preinstalled runtime.
- Actual 4.2.2-to-5.0 upgrade, old DPAPI secrets, startup entry and uninstall behavior.
- 100%, 150% and 200% display scales, keyboard navigation and screen-reader use.
- Verified update download, cancellation, disk/write failure, tampering and rollback.

Only the separately enabled UI test build uses `--smoke-test` with an isolated synthetic profile and fake
network/update transports. It never submits credentials to a real portal or
changes the running production instance. Native core tests also cover cancellation
and resuming authentication using injected HTTP transports.

## Interaction and Accessibility

Account edits are drafts. Background login pauses only while a draft differs from
saved settings. Save, discard, navigation and closing have explicit outcomes;
failed field validation keeps focus and the draft. Preference switches apply
immediately and changing theme does not restart authentication. Ctrl+S saves an
account draft, F5 refreshes the home page and Esc cancels the current login without
changing the persistent automatic-login preference.

Page headings, input headers, password semantics and polite live-region status
announcements use native UI Automation. Popup backgrounds have a dedicated
high-contrast resource dictionary. Content stays left anchored; account forms have
a bounded width, the optional teacher section expands, and the save bar remains
outside scrolling content. These measures are not a Microsoft certification or
a substitute for Narrator and real display/accessibility-setting acceptance tests.
