[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Run-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed (exit $LASTEXITCODE)" }
}
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitOperatingSystem) {
    throw 'This script requires 64-bit Windows.'
}
foreach ($cmd in @('git', 'cmake')) {
    if (-not (Get-Command $cmd -ErrorAction SilentlyContinue)) {
        throw "$cmd is missing. Install Git, CMake 3.30+, and Visual Studio 2022 C++ build tools."
    }
}
$root = $PSScriptRoot
$version = '32.2.2'
$templateCommit = '3e7d7ac3b5342cd7d9b88890b9c70b472d1520fc'
$project = Join-Path $root '.build\template'
$package = Join-Path $root 'dist\BOBSStatBar-Windows-x64'
New-Item -ItemType Directory -Force (Split-Path $project) | Out-Null
if (-not (Test-Path (Join-Path $project '.git'))) {
    Run-Checked git @('clone', 'https://github.com/obsproject/obs-plugintemplate.git', $project)
}
Run-Checked git @('-C', $project, 'checkout', '--detach', $templateCommit)
Copy-Item (Join-Path $root 'src\plugin-main.cpp') (Join-Path $project 'src\plugin-main.cpp') -Force
Copy-Item (Join-Path $root 'src\metrics.hpp') (Join-Path $project 'src\metrics.hpp') -Force

# Use OBS's exact 32.2.2 dependency versions and published dependency checksums.
$obsPresetsUrl = "https://raw.githubusercontent.com/obsproject/obs-studio/$version/CMakePresets.json"
$obsPresets = (Invoke-WebRequest -Uri $obsPresetsUrl).Content | ConvertFrom-Json
$obsDeps = ($obsPresets.configurePresets | Where-Object name -eq 'dependencies').vendor.'obsproject.com/obs-studio'.dependencies
$specPath = Join-Path $project 'buildspec.json'
$spec = Get-Content $specPath -Raw | ConvertFrom-Json
$spec.name = 'bobs-stat-bar'
$spec.displayName = 'BOBSStatBar'
$spec.version = '0.1.0'
$spec.author = 'BOBSStatBar contributors'
$spec.website = 'https://github.com/myzticdev/BOBSStatBar'
$spec.email = ''
$spec.platformConfig.macos.bundleId = 'dev.statusbarplus.obs'
$spec.dependencies.prebuilt = $obsDeps.prebuilt
$spec.dependencies.qt6 = $obsDeps.qt6
$spec.dependencies.'obs-studio'.version = $version
$deps = Join-Path $project '.deps'
New-Item -ItemType Directory -Force $deps | Out-Null
$sourceZip = Join-Path $deps "$version.zip"
if (-not (Test-Path $sourceZip)) {
    $tempZip = "$sourceZip.part"
    Invoke-WebRequest -Uri "https://github.com/obsproject/obs-studio/archive/refs/tags/$version.zip" -OutFile $tempZip
    Move-Item -LiteralPath $tempZip -Destination $sourceZip -Force
}
# The template requires the source archive hash. Compute it from the exact
# GitHub tag download; OBS dependency bundles retain upstream published hashes.
$spec.dependencies.'obs-studio'.hashes.'windows-x64' = (Get-FileHash -LiteralPath $sourceZip -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText($specPath, ($spec | ConvertTo-Json -Depth 20), [Text.UTF8Encoding]::new($false))

# Reset the upstream CMake file before editing so repeated builds stay safe.
Run-Checked git @('-C', $project, 'restore', 'CMakeLists.txt')
$cmakePath = Join-Path $project 'CMakeLists.txt'
$cmakeText = (Get-Content $cmakePath -Raw).Replace('src/plugin-main.c)', 'src/plugin-main.cpp src/metrics.hpp)')
$cmakeText = $cmakeText.Replace('add_library(${CMAKE_PROJECT_NAME} MODULE)', ('add_library(${CMAKE_PROJECT_NAME} MODULE)' + [Environment]::NewLine + 'target_compile_features(${CMAKE_PROJECT_NAME} PRIVATE cxx_std_17)'))
[IO.File]::WriteAllText($cmakePath, $cmakeText, [Text.UTF8Encoding]::new($false))

Push-Location $project
try {
    Run-Checked cmake @('--preset', 'windows-x64', '-DENABLE_FRONTEND_API=ON', '-DENABLE_QT=ON')
    Run-Checked cmake @('--build', '--preset', 'windows-x64', '--config', 'RelWithDebInfo')
    $dll = Get-ChildItem -Path 'build_x64' -Filter 'bobs-stat-bar.dll' -Recurse -File |
        Where-Object { $_.FullName -match 'RelWithDebInfo' } | Select-Object -First 1
    if (-not $dll) { throw 'Build finished but the plugin DLL was not found.' }
    $target = Join-Path $package 'obs-plugins\64bit'
    New-Item -ItemType Directory -Force $target | Out-Null
    Copy-Item -LiteralPath $dll.FullName -Destination $target -Force
    Copy-Item (Join-Path $root 'Install-Windows.ps1') $package -Force
    Copy-Item (Join-Path $root 'INSTALL.txt') $package -Force
    $archive = "$package.zip"
    Compress-Archive -Path (Join-Path $package '*') -DestinationPath $archive -Force
    Write-Host "Build complete: $archive" -ForegroundColor Green
} finally {
    Pop-Location
}
