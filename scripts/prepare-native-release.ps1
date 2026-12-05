#requires -Version 7.0
param(
    [string]$Notes = 'Native Windows Fluent UI update.',
    [string]$SigningKeyPath = 'secrets/update-signing-private.xml',
    [switch]$SkipBuild,
    [switch]$AllowPrerelease
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot\package-native.ps1" -SkipBuild:$SkipBuild
$receipt = Get-Content "$root\build\native-package-receipt.json" -Raw | ConvertFrom-Json
$version = $receipt.version
if ($version -notmatch '^\d+\.\d+\.\d+(?:-[A-Za-z0-9.-]+)?$') { throw 'Invalid native version.' }
if ($version.Contains('-') -and !$AllowPrerelease) { throw 'Candidate preparation requires -AllowPrerelease. No stable publication is permitted.' }
$keyPath = if ([IO.Path]::IsPathRooted($SigningKeyPath)) { $SigningKeyPath } else { Join-Path $root $SigningKeyPath }
if (!(Test-Path -LiteralPath $keyPath)) { throw 'Update signing key is missing. No unsigned manifest will be generated.' }
$rsa = [Security.Cryptography.RSA]::Create()
try {
    $rsa.FromXmlString([IO.File]::ReadAllText($keyPath))
    $public = $rsa.ExportParameters($false)
    $header = Get-Content "$root\app_config.h" -Raw
    foreach ($pair in @(@('MODULUS',$public.Modulus),@('EXPONENT',$public.Exponent))) {
        $expected = [regex]::Match($header, ('APP_UPDATE_SIGNATURE_' + $pair[0] + ' "([^\"]+)"')).Groups[1].Value
        if ([Convert]::ToBase64String($pair[1]) -cne $expected) { throw 'Signing key does not match the existing client trust key.' }
    }
    $payload = [ordered]@{
        latest = $version
        min_supported = '3.0.0'
        url = "https://www.meng-xun.top/aust-wifi/releases/AUST-WIFI-Setup-$version.exe"
        sha256 = $receipt.installer_sha256
        size = $receipt.size
        published_at = [TimeZoneInfo]::ConvertTimeBySystemTimeZoneId([DateTimeOffset]::UtcNow, 'China Standard Time').ToString('yyyy-MM-dd')
        notes = $Notes
        force = $false
    }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($payload | ConvertTo-Json -Compress))
    $signature = $rsa.SignData($bytes, [Security.Cryptography.HashAlgorithmName]::SHA256, [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    if (!$rsa.VerifyData($bytes,$signature,[Security.Cryptography.HashAlgorithmName]::SHA256,[Security.Cryptography.RSASignaturePadding]::Pkcs1)) { throw 'Manifest self-verification failed.' }
} finally { $rsa.Dispose() }
$manifest = [ordered]@{}
foreach ($key in $payload.Keys) { $manifest[$key] = $payload[$key] }
$manifest.manifest_version = 2
$manifest.signature_algorithm = 'rsa-sha256-pkcs1-v1_5'
$manifest.payload = [Convert]::ToBase64String($bytes)
$manifest.signature = [Convert]::ToBase64String($signature)
$bundle = Join-Path $root ("installer\native\staged-$version-" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $bundle | Out-Null
Copy-Item -LiteralPath $receipt.installer -Destination $bundle
$manifest | ConvertTo-Json | Set-Content "$bundle\update.json" -Encoding utf8NoBOM
$metadata = Get-Content "$root\website\release.json" -Raw | ConvertFrom-Json
$metadata.published_at = $payload.published_at
$metadata.windows = [ordered]@{ version=$version; size=$receipt.size; url=$payload.url; requirements='Windows 10 2004+ / Windows 11 x64' }
$metadata | ConvertTo-Json -Depth 8 | Set-Content "$bundle\release.json" -Encoding utf8NoBOM
Copy-Item -LiteralPath "$PSScriptRoot\deploy-native-release.py" -Destination $bundle
& "$root\build\native-tests\AustNativeTests.exe" "$bundle\update.json"
if ($LASTEXITCODE) { throw 'Native client rejected staged manifest.' }
[ordered]@{ version=$version; bundle=$bundle; installer_sha256=$receipt.installer_sha256 } | ConvertTo-Json | Set-Content "$root\build\native-release-receipt.json" -Encoding utf8NoBOM
Write-Host "Verified local bundle: $bundle"
Write-Host 'No upload, installation, stable manifest or website change was performed.'
Write-Host 'Deployment defaults to dry-run and requires a separately trusted app_config.h.'
