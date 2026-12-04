$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$audit = Join-Path $repo 'scripts/audit-release.ps1'
$fixture = Join-Path $repo ('build/audit-fixtures/' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force -Path $fixture | Out-Null
[IO.File]::WriteAllBytes((Join-Path $fixture 'AUST_WIFI.exe'), [byte[]]@(77, 90))
& $audit -WindowsDirectory $fixture
[IO.File]::WriteAllBytes((Join-Path $fixture 'portal_tests.exe'), [byte[]]@(77, 90))
$rejected = $false
try { & $audit -WindowsDirectory $fixture } catch {
    if ($_.Exception.Message -notmatch 'Non-runtime file|Unexpected executable') { throw }
    $rejected = $true
}
if (-not $rejected) { throw 'Windows audit accepted a developer tool.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$apk = Join-Path $fixture 'fixture.apk'
$zip = [IO.Compression.ZipFile]::Open($apk, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($name in @('lib/arm64-v8a/libAUST_WIFI_ANDROID_arm64-v8a.so', 'lib/arm64-v8a/libssl_3.so', 'lib/arm64-v8a/libcrypto_3.so')) {
        $null = $zip.CreateEntry($name)
    }
} finally { $zip.Dispose() }
& $audit -ApkPath $apk
$zip = [IO.Compression.ZipFile]::Open($apk, [IO.Compression.ZipArchiveMode]::Update)
try { $null = $zip.CreateEntry('lib/arm64-v8a/libplugins_qmltooling_qmldbg_debugger_arm64-v8a.so') }
finally { $zip.Dispose() }
$rejected = $false
try { & $audit -ApkPath $apk } catch {
    if ($_.Exception.Message -notmatch 'Developer artifact') { throw }
    $rejected = $true
}
if (-not $rejected) { throw 'APK audit accepted a QML debugger.' }
Write-Output 'Release audit regression tests passed.'
