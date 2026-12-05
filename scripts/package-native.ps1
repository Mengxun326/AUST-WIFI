#requires -Version 7.0
param([switch]$SkipBuild)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (!$SkipBuild) { & "$PSScriptRoot\build-native.ps1" -Configuration Release -Test }
$source = Join-Path $root 'build\native\Release'
if (!(Test-Path "$source\AUST_WIFI.exe")) { throw 'Build native Release first.' }
$version = [regex]::Match((Get-Content "$root\windows-native\core.h" -Raw), 'Version\[\] = L"([^"]+)"').Groups[1].Value
if (!$version) { throw 'Missing native version.' }
foreach ($relative in @('windows-native/app.rc','windows-native/MainWindow.xaml','windows-native/setup-native.iss')) {
    if (!(Get-Content (Join-Path $root $relative) -Raw).Contains($version)) { throw "Version mismatch: $relative" }
}
if ([Diagnostics.FileVersionInfo]::GetVersionInfo("$source\AUST_WIFI.exe").ProductVersion -ne $version) { throw 'Stale native executable version.' }
$bytes = [IO.File]::ReadAllBytes("$source\AUST_WIFI.exe")
foreach ($encoding in @([Text.Encoding]::Unicode, [Text.Encoding]::ASCII)) {
    $binary = $encoding.GetString($bytes)
    foreach ($marker in @('--smoke-test','NativeSmokeTest','SmokeUpdateHttp','AUST_ENABLE_SMOKE_TESTS')) {
        if ($binary.Contains($marker)) { throw "Test-enabled executable cannot be packaged: $marker" }
    }
}
$stage = Join-Path $root ("build\native-package-stage\" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage -Force | Out-Null
$exclude = '\.(pdb|lib|exp|ilk)$|^(self-test|startup-error)\.txt$|designer|diagnostics|debugger|profiler'
foreach ($file in Get-ChildItem $source -Recurse -File) {
    if ($file.Name -match $exclude) { continue }
    $relative = [IO.Path]::GetRelativePath($source, $file.FullName)
    $destination = Join-Path $stage $relative
    New-Item -ItemType Directory -Path (Split-Path $destination -Parent) -Force | Out-Null
    Copy-Item -LiteralPath $file.FullName -Destination $destination
}
$forbidden = Get-ChildItem $stage -Recurse -File | Where-Object { $_.Name -match '^(Qt[56]|qml|qmake|windeployqt|AustNativeTests)|debugger|profiler|designer|diagnostics|\.(pfx|pem|key|pdb)$' }
if ($forbidden) { throw "Forbidden release files: $($forbidden.Name -join ', ')" }
$iscc = @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", 'D:\Inno Setup 6\ISCC.exe') | Where-Object { Test-Path $_ } | Select-Object -First 1
if (!$iscc) { $iscc = (Get-Command ISCC.exe -ErrorAction SilentlyContinue).Source }
if (!$iscc) { throw 'Install Inno Setup 6 or put ISCC.exe on PATH.' }
& $iscc "/DNativeSource=$stage" "$root\windows-native\setup-native.iss"
if ($LASTEXITCODE) { throw "Inno Setup failed: $LASTEXITCODE" }
$installer = Join-Path $root "installer\native\AUST-WIFI-Setup-$version.exe"
$portable = Join-Path $root "installer\native\AUST-WIFI-Portable-$version.zip"
Compress-Archive -Path "$stage\*" -DestinationPath $portable -Force
$receipt = [ordered]@{
    version = $version
    stage = $stage
    installer = $installer
    installer_sha256 = (Get-FileHash $installer).Hash.ToLowerInvariant()
    size = (Get-Item $installer).Length
    portable = $portable
    portable_sha256 = (Get-FileHash $portable).Hash.ToLowerInvariant()
    application_sha256 = (Get-FileHash "$stage\AUST_WIFI.exe").Hash.ToLowerInvariant()
    smoke_tests = $false
}
$receipt | ConvertTo-Json | Set-Content "$root\build\native-package-receipt.json" -Encoding utf8NoBOM
& "$root\tests\native\check-package.ps1"
Get-FileHash $installer, $portable
Write-Host 'Candidate only. No server manifests or stable version files were changed.'
Write-Host "Audited portable directory: $stage"
