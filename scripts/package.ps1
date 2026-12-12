#Requires -Version 5.1
[CmdletBinding()]
param([string]$Dll, [switch]$Verified)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Dll) { $Dll = Join-Path $root 'build\windows\x64\releasedbg\SPSControls.dll' }
$dllPath = (Resolve-Path -LiteralPath $Dll).ProviderPath
$release = Get-Content -LiteralPath "$root\docs\verified-v1.0.0.json" -Raw | ConvertFrom-Json
$hash = (Get-FileHash -LiteralPath $dllPath).Hash
if ($Verified -and $hash -ne $release.plugin_sha256) { throw 'DLL differs from the game-tested v1.0.0 artifact.' }
$version = [Diagnostics.FileVersionInfo]::GetVersionInfo($dllPath)
$semver = '{0}.{1}.{2}' -f $version.FileMajorPart,$version.FileMinorPart,$version.FileBuildPart
if ($version.ProductName -ne 'SPSControls' -or $semver -eq '0.0.0') { throw 'Check the plugin build and version metadata.' }
$kind = if ($hash -eq $release.plugin_sha256) { 'verified' } else { $hash.Substring(0,12) }
$dist = [IO.Directory]::CreateDirectory("$root\dist").FullName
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
foreach ($path in $files.Values) { if (![IO.File]::Exists($path)) { throw "Missing $path" } }
Add-Type -AssemblyName System.IO.Compression.FileSystem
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
