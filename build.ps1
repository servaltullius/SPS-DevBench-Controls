#Requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateRange(1,64)][int]$Jobs = 6,
    [string]$SdkVersion,
    [string]$VsPath,
    [string]$AddressLibrary,
    [switch]$Rebuild
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ($AddressLibrary) { $AddressLibrary = (Resolve-Path -LiteralPath $AddressLibrary).ProviderPath }
Push-Location $PSScriptRoot
$envNames = 'PATH','INCLUDE','LIB','CL','LINK','WindowsSdkDir','WindowsSDKVersion',
    'UCRTVersion','UniversalCRTSdkDir','SkyrimPluginTargets','XMAKE_COLORTERM','COMMONLIB_PREBUILT','GITHUB_ACTIONS'
$before = @{}
foreach ($key in $envNames) { $before[$key] = [Environment]::GetEnvironmentVariable($key,'Process') }
try {
    if ($env:OS -ne 'Windows_NT') { throw 'Build in Windows PowerShell or pwsh on Windows.' }
    $lib = 'lib/commonlibsse-ng'
    if (!(Test-Path "$lib/.git") -or !(Test-Path "$lib/extern/openvr/.git")) {
        & git submodule update --init --depth 1 --recursive -- $lib
        if ($LASTEXITCODE) { throw 'Cannot initialize dependencies. Check Git access to GitHub.' }
    }
    foreach ($dir in $lib,"$lib/extern/openvr") {
        $expected = if ($dir -eq $lib) { & git rev-parse ':lib/commonlibsse-ng' } else { & git -C $lib rev-parse 'HEAD:extern/openvr' }
        $actual = & git -C $dir rev-parse HEAD
        if ($LASTEXITCODE -or !$expected -or $actual -ne $expected) { throw "Unexpected dependency revision at $dir. Check git submodule status." }
    }
    if (Test-Path "$lib/lib/commonlibsse-ng.lib") { throw 'Unexpected prebuilt library. Use a clean source checkout.' }
    $outputRoot = if (Test-Path 'G:\skyrim-build' -PathType Container) { 'G:\skyrim-build\SPS-DevBench-Controls' } else { $PSScriptRoot }
    $toolDir = Join-Path $outputRoot '.tools'
    $make = Join-Path $toolDir '3.1.3\xmake\xmake.exe'
    if (!(Test-Path -LiteralPath $make -PathType Leaf)) {
        $zip = Join-Path $toolDir 'xmake-v3.1.3.win64.zip'
        [void][IO.Directory]::CreateDirectory($toolDir)
        if (!(Test-Path -LiteralPath $zip)) {
            Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/xmake-io/xmake/releases/download/v3.1.3/xmake-v3.1.3.win64.zip' -OutFile $zip
        }
        if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne '8f16f3753b4df38b2f5dc45c106d7ff853dbd8cffc406b6c70c7eda909e5eb3f') {
            throw "Unexpected xmake digest. Check $zip"
        }
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($zip, (Join-Path $toolDir '3.1.3'))
    }

    if (!$VsPath) {
        $find = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        $VsPath = & $find -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if (!$VsPath -or !(Test-Path "$VsPath\VC\Tools\MSVC")) { throw 'Install Visual Studio C++ x64 build tools.' }
    $kits = (Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows Kits\Installed Roots' -Name KitsRoot10).KitsRoot10.TrimEnd('\')
    $versions = @(Get-ChildItem -Directory -LiteralPath "$kits\Include" | Where-Object {
        (Test-Path "$kits\bin\$($_.Name)\x64\rc.exe") -and
        (Test-Path "$kits\Lib\$($_.Name)\um\x64\user32.lib") -and
        (Test-Path "$kits\Lib\$($_.Name)\ucrt\x64\ucrt.lib") -and
        (Test-Path "$($_.FullName)\um\Windows.h")
    } | Sort-Object { [version]$_.Name } -Descending | ForEach-Object Name)
    if (!$versions.Count) { throw 'Install a Windows SDK with x64 libraries and tools.' }
    if (!$SdkVersion) { $SdkVersion = $versions[0] }
    if ($SdkVersion -notin $versions) { throw "Missing Windows SDK $SdkVersion" }
    $cmake = "$VsPath\Common7\IDE\CommonExtensions\Microsoft\CMake"
    $env:PATH = "$(Split-Path $make);$kits\bin\$SdkVersion\x64;$cmake\CMake\bin;$cmake\Ninja;$env:PATH"
    $env:SkyrimPluginTargets = $null
    $env:COMMONLIB_PREBUILT = $null
    $env:GITHUB_ACTIONS = $null
    $env:XMAKE_COLORTERM = 'nocolor'
    $inc = @('ucrt','shared','um','winrt','cppwinrt' | ForEach-Object { "$kits\Include\$SdkVersion\$_" } | Where-Object { Test-Path $_ })
    $libs = @("$kits\Lib\$SdkVersion\um\x64","$kits\Lib\$SdkVersion\ucrt\x64")
    $env:INCLUDE = $inc -join ';'
    $env:LIB = $libs -join ';'
    $env:WindowsSdkDir = "$kits\"
    $env:WindowsSDKVersion = "$SdkVersion\"
    $env:UCRTVersion = $SdkVersion
    $env:UniversalCRTSdkDir = "$kits\"
    $env:CL = ($inc | ForEach-Object { '/I"'+$_+'"' }) -join ' '
    # Keep the checkout path out of CommonLib diagnostics, including paths with spaces.
    $env:CL += ' /d1trimfile:"' + $PSScriptRoot + '"'
    $env:LINK = ($libs | ForEach-Object { '/LIBPATH:"'+$_+'"' }) -join ' '
    $fs = New-Object -ComObject Scripting.FileSystemObject
    $flags = ($inc | ForEach-Object {
        $short = $fs.GetFolder($_).ShortPath
        if ($short.Contains(' ')) { '-I"'+$short+'"' } else { '-I'+$short }
    }) -join ' '
    Write-Host "SDK $SdkVersion, xmake 3.1.3, CommonLib source build"
    & $make f -y -m releasedbg -a x64 "--builddir=$outputRoot\build" "--mrcflags=$flags"
    if ($LASTEXITCODE) { throw 'Configuration failed' }
    $buildArgs = @('-y','-j',$Jobs)
    if ($Rebuild) { $buildArgs += '-r' }
    & $make build @buildArgs SPSControls
    if ($LASTEXITCODE) { throw 'Plugin build failed' }
    & $make build -y -j $Jobs controls-tests
    if ($LASTEXITCODE) { throw 'Test build failed' }
    & $make run controls-tests
    if ($LASTEXITCODE) { throw 'Plan checks failed' }
    & $make build -y -j $Jobs runtime-tests
    if ($LASTEXITCODE) { throw 'Runtime test build failed' }
    $testArgs = @()
    if ($AddressLibrary) { $testArgs += $AddressLibrary }
    & "$outputRoot\build\windows\x64\releasedbg\runtime-tests.exe" @testArgs
    if ($LASTEXITCODE) { throw 'Runtime checks failed' }
    Get-FileHash -LiteralPath "$outputRoot\build\windows\x64\releasedbg\SPSControls.dll"
} finally {
    foreach($key in $envNames) { [Environment]::SetEnvironmentVariable($key,$before[$key],'Process') }
    Pop-Location
}
