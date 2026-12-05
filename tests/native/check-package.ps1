#requires -Version 7.0
param([string]$Receipt = "$PSScriptRoot\..\..\build\native-package-receipt.json")
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath("$PSScriptRoot\..\..")
$package = Get-Content $Receipt -Raw | ConvertFrom-Json
if ($package.smoke_tests -ne $false) { throw 'Test-enabled package receipt.' }
if ((Get-FileHash $package.installer).Hash.ToLowerInvariant() -ne $package.installer_sha256 -or
    (Get-Item $package.installer).Length -ne $package.size) { throw 'Installer identity mismatch.' }
if ((Get-FileHash $package.portable).Hash.ToLowerInvariant() -ne $package.portable_sha256) { throw 'Portable archive identity mismatch.' }
$zip = [IO.Compression.ZipFile]::OpenRead($package.portable)
try {
    $entries = @($zip.Entries | Where-Object Name)
    if ($entries.Count -ne @(Get-ChildItem $package.stage -Recurse -File).Count) { throw 'ZIP/staging file count mismatch.' }
    foreach ($entry in $entries) {
        if ($entry.FullName -match '(?i)Qt[56]|qmake|windeployqt|AustNativeTests|debugger|profiler|designer|diagnostics|\.(pfx|pem|key|pdb|cpp|h|ps1|py|log)$|self-test|startup-error|secrets') {
            throw "Forbidden release entry: $($entry.FullName)"
        }
        $target = [IO.Path]::GetFullPath((Join-Path $package.stage $entry.FullName))
        if (!$target.StartsWith(([IO.Path]::GetFullPath($package.stage).TrimEnd('\') + '\'),[StringComparison]::OrdinalIgnoreCase)) { throw 'Archive entry escapes staging.' }
        $stream = $entry.Open()
        try { $hash = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($stream)) } finally { $stream.Dispose() }
        if ($hash -ne (Get-FileHash -LiteralPath $target).Hash) { throw "Payload mismatch: $($entry.FullName)" }
    }
} finally { $zip.Dispose() }
foreach ($pair in @(@('app.ico','icons/app.ico'),@('app-logo.png','android/assets/logo.png'),@('AUST-WIFI-LICENSE.txt','LICENSE'))) {
    if ((Get-FileHash (Join-Path $package.stage $pair[0])).Hash -ne (Get-FileHash (Join-Path $root $pair[1])).Hash) { throw "Release asset mismatch: $($pair[0])" }
}
$application = Join-Path $package.stage 'AUST_WIFI.exe'
if ((Get-FileHash $application).Hash.ToLowerInvariant() -ne $package.application_sha256) { throw 'Application identity mismatch.' }
if ([Diagnostics.FileVersionInfo]::GetVersionInfo($application).ProductVersion -ne $package.version) { throw 'Application version mismatch.' }
$bytes = [IO.File]::ReadAllBytes($application)
foreach ($encoding in @([Text.Encoding]::Unicode,[Text.Encoding]::ASCII)) {
    $binary = $encoding.GetString($bytes)
    foreach ($marker in @('--smoke-test','NativeSmokeTest','SmokeUpdateHttp','SmokeHttp')) {
        if ($binary.Contains($marker)) { throw "Embedded test code: $marker" }
    }
}
Write-Host "PASS package $($package.version): $($entries.Count) identical files, original logos, no test entry or forbidden files."
Write-Host "Installer publisher signature: $((Get-AuthenticodeSignature $package.installer).Status)"
