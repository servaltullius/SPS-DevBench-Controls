#Requires -Version 5.1
[CmdletBinding()]
param([string]$Dll, [switch]$Verified)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$outputRoot = if (Test-Path 'G:\skyrim-build' -PathType Container) { 'G:\skyrim-build\SPS-DevBench-Controls' } else { $root }
if (!$Dll) { $Dll = Join-Path $outputRoot 'build\windows\x64\releasedbg\SPSControls.dll' }
$dllPath = (Resolve-Path -LiteralPath $Dll).ProviderPath
. "$PSScriptRoot\artifact.ps1"
$hash = (Get-FileHash -LiteralPath $dllPath).Hash
$release = Get-SpsArtifact $hash
$tested = $release -and $release.GameTested.Count -gt 0
if ($Verified -and !$tested) { throw 'DLL hash does not match a game-tested artifact.' }
$version = [Diagnostics.FileVersionInfo]::GetVersionInfo($dllPath)
$semver = '{0}.{1}.{2}' -f $version.FileMajorPart,$version.FileMinorPart,$version.FileBuildPart
if ($version.ProductName -ne 'SPSControls' -or $semver -eq '0.0.0') { throw 'Check the plugin build and version metadata.' }
if ($release -and $release.Version -ne $semver) { throw 'DLL and build record disagree.' }
$kind = if ($tested) { 'verified' } elseif ($release) { 'candidate' } else { $hash.Substring(0,12) }
$dist = [IO.Directory]::CreateDirectory("$outputRoot\dist").FullName
$zipPath = Join-Path $dist "SPSControls-$semver-$kind.zip"
$files = [ordered]@{
    'SKSE/Plugins/SPSControls.dll' = $dllPath
    'docs/SPSControls/LICENSE' = "$root\LICENSE"
    'docs/SPSControls/DevBenchAPI.LICENSE.txt' = "$root\src\DevBenchAPI.LICENSE.txt"
    'docs/SPSControls/NOTICE.md' = "$root\NOTICE.md"
    'docs/SPSControls/CommonLib-EXCEPTIONS.md' = "$root\lib\commonlibsse-ng\EXCEPTIONS.md"
    'docs/SPSControls/LICENSE-hde64.txt' = "$root\lib\commonlibsse-ng\licenses\LICENSE-hde64.txt"
    'docs/SPSControls/LICENSE-MIT.txt' = "$root\lib\commonlibsse-ng\licenses\LICENSE-MIT.txt"
}
if ($release -and $semver -eq '1.1.0') {
    $files['docs/SPSControls/build-v1.1.0.json'] = "$root\docs\build-v1.1.0.json"
}
foreach ($path in $files.Values) { if (![IO.File]::Exists($path)) { throw "Missing $path" } }
Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
if (Test-Path -LiteralPath $zipPath) { throw "Existing package preserved. Move it before packaging again: $zipPath" }
$zip = [IO.Compression.ZipFile]::Open($zipPath, [IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($item in $files.GetEnumerator()) {
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $item.Value, $item.Key)
    }
} finally { $zip.Dispose() }
$zip = [IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    foreach ($item in $files.GetEnumerator()) {
        $entry = $zip.GetEntry($item.Key).Open()
        try {
            if ((Get-FileHash -InputStream $entry).Hash -ne (Get-FileHash -LiteralPath $item.Value).Hash) {
                throw "Package verification failed for $($item.Key)"
            }
        } finally { $entry.Dispose() }
    }
} finally { $zip.Dispose() }
Write-Output $zipPath
