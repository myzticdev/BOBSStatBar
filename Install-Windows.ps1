[CmdletBinding(SupportsShouldProcess)]
param([string]$ObsRoot = "$env:ProgramFiles\obs-studio", [switch]$Uninstall)
$ErrorActionPreference = 'Stop'
if (Get-Process -Name obs64 -ErrorAction SilentlyContinue) {
    throw 'Please fully close OBS before installing or removing the plugin.'
}
if (-not (Test-Path (Join-Path $ObsRoot 'bin\64bit\obs64.exe'))) {
    throw "OBS was not found at $ObsRoot. Provide the correct -ObsRoot (the folder containing bin and obs-plugins)."
}
$destination = Join-Path $ObsRoot 'obs-plugins\64bit\bobs-stat-bar.dll'
if ($Uninstall) {
    if (Test-Path $destination) {
        if ($PSCmdlet.ShouldProcess($destination, 'Remove BOBSStatBar')) {
            Remove-Item -LiteralPath $destination
        }
    }
    return
}
$source = Join-Path $PSScriptRoot 'obs-plugins\64bit\bobs-stat-bar.dll'
if (-not (Test-Path $source)) {
    throw 'No built DLL in this folder. Run Build-Windows.ps1 first and extract the generated Windows package.'
}
if ($PSCmdlet.ShouldProcess($destination, 'Install BOBSStatBar')) {
    Copy-Item -LiteralPath $source -Destination $destination -Force
    Write-Host 'Plugin installed. Start OBS and open Tools > BOBSStatBar Settings.'
}
