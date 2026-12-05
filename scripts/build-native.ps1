param([ValidateSet('Debug','Release')][string]$Configuration = 'Release', [switch]$Test, [switch]$EnableSmokeTests,
    [ValidatePattern('^10\.0\.\d+\.0$')][string]$WindowsSdkVersion)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$msbuild = & $vswhere -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe | Select-Object -First 1
if (!$msbuild) { throw 'Install Visual Studio C++ desktop tools and Windows SDK 10.0.19041.0.' }
$smoke = $EnableSmokeTests.IsPresent.ToString().ToLowerInvariant()
$sdkArguments = @()
if ($WindowsSdkVersion) { $sdkArguments += "/p:WindowsTargetPlatformVersion=$WindowsSdkVersion" }
& $msbuild "$root\windows-native\AustWiFi.vcxproj" /restore /m /verbosity:minimal /p:Configuration=$Configuration /p:Platform=x64 /p:EnableSmokeTests=$smoke @sdkArguments
if ($LASTEXITCODE) { throw "Native build failed: $LASTEXITCODE" }
if ($Test) {
    & $msbuild "$root\tests\native\NativeTests.vcxproj" /restore /m /verbosity:minimal /p:Configuration=Release /p:Platform=x64 @sdkArguments
    if ($LASTEXITCODE) { throw 'Native test build failed.' }
    $arguments = @()
    if (Test-Path "$root\installer\update.json") { $arguments += "$root\installer\update.json" }
    & "$root\build\native-tests\AustNativeTests.exe" @arguments
    if ($LASTEXITCODE) { throw 'Native tests failed.' }
}
$flavor = if ($EnableSmokeTests) { 'native-smoke' } else { 'native' }
Write-Host "Native output: $root\build\$flavor\$Configuration\AUST_WIFI.exe"
