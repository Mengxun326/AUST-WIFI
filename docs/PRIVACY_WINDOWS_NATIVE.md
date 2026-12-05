# Windows Native Privacy Notice

Scope: current Windows native source, candidate 5.0.0-rc.3, reviewed 2026-12-04.
This does not describe every older Qt or Android release. Historical installers
retain the notices packaged at the time of their release.

## Local Data

Student/teacher account identifiers, carrier selection and preferences are stored
under the current Windows user's `HKCU\Software\AUST_WIFI\Config` registry key.
Passwords use Windows DPAPI bound to that user, with separate credential scopes.
Windows WLAN APIs provide connection/SSID information for status display. Legacy
plaintext credentials, if present, are migrated after successful loading/saving.
The application is not a password vault and cannot prevent a compromised Windows
account or computer from accessing information available to that user.

Startup registration and tray behavior follow the user's settings. Uninstallation
offers to remove the current user's saved configuration; retaining configuration
also retains those saved credentials/settings. Separate downloaded installers can
remain in the user's local application-data update cache.

## Network Requests

- Campus recognition and authentication use the configured school gateway
  `10.255.0.19`, including its portal endpoints. Credentials are sent there for
  login. The gateway uses HTTP; page-specific encodings are not a substitute for
  TLS. Only use this function on an authorized campus network.
- Background detection can request Microsoft's
  `http://www.msftconnecttest.com/connecttest.txt` to check connectivity.
- Update checking starts automatically after launch. The app requests
  `https://www.meng-xun.top/aust-wifi/update.json`; user-triggered downloads use
  allowed HTTPS installer URLs. Campus account identifiers and passwords are not
  included in update requests.
- Remote services can observe ordinary connection metadata such as IP address,
  request time and user agent. This notice does not promise that those services
  keep no access logs. See [Microsoft's privacy statement](https://privacy.microsoft.com/privacystatement)
  for Microsoft's services; school gateway handling is governed by the operator.
- Project/download-site links open externally at the user's request and are
  governed by those sites' own privacy practices.

The native source does not implement analytics uploads, advertising, a user-log
upload feature, vulnerability scanning or credential transmission to the update
server. Automatic login can be disabled in settings. There is currently no
separate preference to disable the launch-time update check; do not describe all
network requests as requiring an individual click.

## Signing Infrastructure

If SignPath approval is obtained, the build/signing process will send public build
artifacts and provenance information to GitHub/SignPath. It must not send user
configuration, campus credentials or private update-manifest keys. Installing the
application does not require users to have a SignPath account.

Questions: https://github.com/Mengxun326/AUST-WIFI/issues . Do not post passwords,
registry exports, tokens or other private information in public issue reports.
