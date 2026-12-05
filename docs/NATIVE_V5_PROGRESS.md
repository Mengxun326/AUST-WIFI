# Windows v5.0 Native Migration

## Implemented

- Independent C++/WinRT and WinUI 3 project with no Qt imports.
- Home, accounts, preferences, about/update views and native tray controls.
- System/light/dark themes; minimum-window responsive navigation and scrolling.
- Windows WLAN information, serial background authentication and bounded retries.
- Existing Dr.COM methods 0/1/9, callback ordering, carrier and teacher priority.
- DPAPI-compatible account import, plaintext migration and decryption-error handling.
- Signed-manifest compatibility, SHA256/size verification, cancellable downloads.
- Self-contained Windows App SDK installer definition, retaining the stable AppId.
- Separate regression binary and Windows UI Automation smoke checks.

## Status

Local verification on 2026-12-04:

- MSVC v143 Release build succeeded; current candidate is 5.0.0-rc.3.
- 55 native regression assertions passed, including the existing signed manifest,
  cancellation preserving automatic login and edit-pause/resume behavior.
- Windows UI Automation passed all four pages, compact layout, password controls,
  dark theme and clean shutdown. RC2 tested the filtered package payload; RC3
  tests a separate test-enabled build and independently audits the production payload.
- Inno Setup generated the preview installer; payload excludes Qt, test executables,
  designer/diagnostic/debugger/profiler binaries and PDB files.
- No live credential submission or Windows 10/11 clean-machine installation test
  was performed. The stable running client was not stopped or replaced.

## Preview 2 Navigation Fix

The medium-width NavigationView uses an overlay rather than an inline pane.
An opaque theme-aware pane background prevents the underlying page title from
showing through the logo and navigation labels. Selection, repeated item invocation
and adaptive mode changes close transient panes without closing wide inline panes.

The regression test explicitly opens the pane at 944 logical pixels, compares its
header pixels over two different pages, and verifies content separation after page
selection across 720/800/944/960/999/1000/1100 window widths. Before the fix, the
opaque-header test failed with 2453 differing pixels.

## Preview 3 ComboBox Fix

Both the theme picker and carrier selector now override the native
ComboBoxDropDownBackground with an opaque, theme-aware brush. Other control
states and native item selection behavior remain unchanged. The UI regression
suite checks expanded options and background pixels in light and dark themes.
An old-layout baseline fails the theme dropdown check with 72 nonuniform
background pixels; the fixed layout passes for both dropdowns in both themes.
Smoke instances have a separate mutex and controller identity so they do not
activate or alter an already running production instance.

## RC1 Interaction and Design Completion

The native candidate now uses a left-anchored page grid, system text styles,
consistent spacing, a bounded account form, optional teacher expander and fixed
save bar. Settings move to the navigation footer. At the user's request, the
original avatar/logo and application icon are retained across desktop surfaces;
the Android assets remain unchanged.

Account drafts have field errors and explicit save/discard/continue semantics.
Closing protects drafts; Ctrl+S saves and Escape retains native dropdown/dialog
behavior. Background login pauses only during actual edits. Cancelling a login
does not persist a preference change, and regular online polling does not flash
the status indicator. Update errors and cancellation have distinct outcomes;
installer re-verification runs off the UI thread.

Heading and live-region semantics are provided with native controls. The opaque
popup overrides have a high-contrast resource dictionary using system window
colors. Mica remains a base-layer enhancement, not a requirement for legibility.
See NATIVE_V5_RELEASE_CHECKLIST.md for pending real-device evidence.

## RC2 Theme and Status Fix

Light and Dark popup resources are defined separately, rather than sharing a
Default dictionary whose brush could retain a light color under a dark page.
HighContrast continues using system window colors. Dropdown tests now verify
theme brightness and at least 4.5:1 sampled text/background contrast in addition
to opacity; this check reproduced the RC1 dark-popup regression.

Network status uses the native InfoBar Message property for correct layout and
padding. A pure presentation helper separates title/details and tests normal
network availability, account guidance, authentication and credential recovery.
The original application logo/icon remains unchanged.

This work is a **release candidate**, not authorization to replace the stable release.
Stable version files, Android, website and server update manifests are unchanged.
See the native README release gates for device and installation checks that cannot
be inferred from a successful build. Never describe mock authentication tests as
real campus-network login tests.

## RC3 Release Preparation

Smoke-mode code and its strings are excluded from production at compile time.
Test-enabled builds have separate outputs and intermediate files, and cannot be
packaged. UI automation refuses to launch production profiles. The old Qt release
command rejects 5+ versions. The new local preparation signs and verifies a
native update bundle without uploading it; Windows-only deployment defaults to
dry-run and retains backups for rollback. All 12 deployment tests passed, including
tampering, metadata drift, immutable URLs, downgrade rejection and failure recovery.
See NATIVE_V5_RELEASE_PREPARATION.md for commands and remaining device checks.
