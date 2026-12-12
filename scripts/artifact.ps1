#Requires -Version 5.1
# A locally rebuilt DLL can have a different hash even from identical sources.
function Get-SpsArtifact([string]$Hash) {
    $docs = Join-Path $PSScriptRoot '..\docs'
    $legacy = Get-Content -LiteralPath "$docs\verified-v1.0.0.json" -Raw | ConvertFrom-Json
    if ($Hash -eq $legacy.plugin_sha256) {
        return [pscustomobject]@{ Version=$legacy.version; GameTested=@($legacy.runtime) }
    }
    $current = Get-Content -LiteralPath "$docs\build-v1.1.0.json" -Raw | ConvertFrom-Json
    if ($Hash -eq $current.plugin_sha256) {
        return [pscustomobject]@{ Version=$current.version; GameTested=@($current.game_tested_runtimes) }
    }
}
