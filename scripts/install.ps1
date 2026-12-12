#Requires -Version 5.1
# Install a known package into an empty MO2 mod directory.
# Profile enablement remains under MO2 control.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory)][string]$Package,
    [string]$Root = $env:SPS_MO2_ROOT,
    [Parameter(Mandatory)][string]$Profile,
    [string]$LockId = $env:SPS_LEASE_ID,
    [switch]$AllowCandidate
)
$ErrorActionPreference = 'Stop'
if (!$Root) { throw 'Specify the MO2 instance with -Root or SPS_MO2_ROOT.' }
$Root = (Resolve-Path -LiteralPath $Root).ProviderPath
$mods = Join-Path $Root 'mods'
$target = Join-Path $mods 'SPS Controls - DevBench Input'
$lockTool = Join-Path $Root 'TOOLS\mo2-lock.ps1'
. "$PSScriptRoot\artifact.ps1"
if (![IO.Directory]::Exists($mods)) { throw 'MO2 mods directory missing.' }
Add-Type -AssemblyName System.IO.Compression,System.IO.Compression.FileSystem
$zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Package).ProviderPath)
try {
    $entries = @($zip.Entries | Where-Object { $_.FullName -ceq 'SKSE/Plugins/SPSControls.dll' })
    if ($entries.Count -ne 1 -or $entries[0].Length -gt 16MB) { throw 'Unexpected ZIP layout.' }
    $stream = $entries[0].Open()
    try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
    finally { $stream.Dispose() }
    $meta = Get-SpsArtifact $hash
    if (!$meta) { throw 'DLL hash does not match a recorded SPS Controls build.' }
    if (!$meta.GameTested.Count -and !$AllowCandidate) { throw 'Candidate build. Specify -AllowCandidate to install it for testing.' }
    $dll = Join-Path $target 'SKSE\Plugins\SPSControls.dll'
    if (Test-Path -LiteralPath $target) {
        if ([IO.File]::Exists($dll) -and (Get-FileHash -LiteralPath $dll).Hash -eq $hash) {
            Write-Output 'Matching plugin already installed. No change.'
            return
        }
        throw 'An existing mod is present. Review it in MO2 before replacing anything.'
    }
    if (!$PSCmdlet.ShouldProcess($target, "Install SPSControls.dll $($meta.Version) without editing profiles")) { return }
    if (!$LockId -or ![IO.File]::Exists($lockTool)) { throw 'Use the shared MO2 lease.' }
    $s = & $lockTool status | ConvertFrom-Json
    if ($LASTEXITCODE -ne 0 -or $s.exit -ne 0 -or !$s.locked -or $s.expired -or
        $s.lock.id -cne $LockId -or $s.lock.profile -cne $Profile) { throw 'No matching active lease.' }
    if (Get-Process -Name ModOrganizer,SkyrimSE,skse64_loader -ErrorAction SilentlyContinue) { throw 'Close MO2 and the game before installation.' }
    # Only copy the checked entry. No arbitrary paths from the archive are extracted.
    $stage = Join-Path $Root ('.sps-install-' + [Guid]::NewGuid().ToString('N'))
    [void][IO.Directory]::CreateDirectory("$stage\SKSE\Plugins")
    $file = "$stage\SKSE\Plugins\SPSControls.dll"
    [IO.Compression.ZipFileExtensions]::ExtractToFile($entries[0], $file, $false)
    if ((Get-FileHash -LiteralPath $file).Hash -ne $hash) { throw "Check staging directory $stage" }
    [IO.Directory]::Move($stage, $target)
    Write-Output $dll
} finally { $zip.Dispose() }
