param(
    [string]$WindowsDirectory,
    [string]$ApkPath,
    [string]$Aapt2Path,
    [string[]]$ForbiddenText = @('--login-real', 'portal_tests', '复制诊断信息', 'AUST WiFi 诊断报告')
)

$ErrorActionPreference = "Stop"
$forbiddenName = '(?i)(^|/)(tests?|secrets|\.git|qmltooling)(/|$)|portal_tests|qmldbg_|DebugProbesKt|signing-private|id_ed25519|id_rsa|\.(pdb|obj|o|cpp|h|ps1|py|bat|sh|gradle|java|kt|pro|jks|keystore|pem|key)$'

function Assert-PublicBinary {
    param([byte[]]$Bytes, [string]$Name)
    foreach ($value in $ForbiddenText) {
        if ([string]::IsNullOrEmpty($value)) { continue }
        foreach ($encoding in @([Text.Encoding]::UTF8, [Text.Encoding]::Unicode)) {
            if ($encoding.GetString($Bytes).Contains($value)) {
                throw "Private text detected in release file: $Name"
            }
        }
    }
}

if (-not $WindowsDirectory -and -not $ApkPath) { throw "Specify a release target." }
if ($WindowsDirectory) {
    $root = (Resolve-Path -LiteralPath $WindowsDirectory).Path.TrimEnd('\')
    $files = Get-ChildItem -LiteralPath $root -Recurse -File
    if (-not (Test-Path -LiteralPath (Join-Path $root 'AUST_WIFI.exe'))) { throw "Missing application executable." }
    foreach ($file in $files) {
        $name = $file.FullName.Substring($root.Length + 1).Replace('\', '/')
        if ($name -match $forbiddenName -or $file.Extension -notin @('.exe', '.dll', '.qm')) {
            throw "Non-runtime file in Windows release: $name"
        }
        if ($file.Extension -eq '.exe' -and $file.Name -ne 'AUST_WIFI.exe') {
            throw "Unexpected executable in Windows release: $name"
        }
    }
    Assert-PublicBinary ([IO.File]::ReadAllBytes((Join-Path $root 'AUST_WIFI.exe'))) 'AUST_WIFI.exe'
    Write-Output "Windows release audit passed ($($files.Count) runtime files)."
}

if ($ApkPath) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $ApkPath).Path)
    try {
        $hasApplication = $false
        foreach ($entry in $zip.Entries) {
            if ($entry.FullName -match $forbiddenName) { throw "Developer artifact in APK: $($entry.FullName)" }
            if ($entry.FullName -match '/libAUST_WIFI_ANDROID_[^/]+\.so$') {
                $hasApplication = $true
                $stream = $entry.Open()
                $memory = New-Object IO.MemoryStream
                try {
                    $stream.CopyTo($memory)
                    Assert-PublicBinary $memory.ToArray() $entry.FullName
                } finally { $memory.Dispose(); $stream.Dispose() }
            }
        }
        if (-not $hasApplication) { throw "Missing Android application library." }
        foreach ($library in @('lib/arm64-v8a/libssl_3.so', 'lib/arm64-v8a/libcrypto_3.so')) {
            if (-not $zip.GetEntry($library)) { throw "Missing HTTPS library: $library" }
        }
    } finally { $zip.Dispose() }
    if ($Aapt2Path) {
        $manifest = (& $Aapt2Path dump xmltree $ApkPath --file AndroidManifest.xml) -join "`n"
        if ($LASTEXITCODE -ne 0) { throw "Cannot inspect APK manifest." }
        if ($manifest -match '(debuggable|testOnly|allowBackup)[^\r\n]*=true') {
            throw "APK enables debugging, testing, or backup."
        }
    }
    Write-Output 'Android release audit passed (no developer artifacts).'
}
