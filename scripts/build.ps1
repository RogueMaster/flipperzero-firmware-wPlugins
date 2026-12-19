[CmdletBinding()]
param(
    [string]$Python,
    [string]$SdkHome,
    [ValidatePattern('^\d+\.\d+\.\d+$')]
    [string]$FirmwareVersion = '1.5.1',
    [switch]$UpdateSdk
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$versionHeader = Get-Content -LiteralPath (Join-Path $project 'src\version.h') -Raw
$manifest = Get-Content -LiteralPath (Join-Path $project 'application.fam') -Raw
if ($versionHeader -notmatch '#define FW_VERSION_MAJOR (\d+)') { throw 'Missing app major version.' }
$major = $Matches[1]
if ($versionHeader -notmatch '#define FW_VERSION_MINOR (\d+)') { throw 'Missing app minor version.' }
$minor = $Matches[1]
if ($manifest -notmatch "fap_version=\($major, $minor\)") { throw 'Manifest and app version disagree.' }
if (-not $Python) {
    $local = Join-Path $project '.tools\python\Scripts\python.exe'
    $shared = Join-Path $project '..\fz-wifi\.tools\flipper-python\Scripts\python.exe'
    $Python = if (Test-Path -LiteralPath $local) { $local } else { $shared }
}
if (-not (Test-Path -LiteralPath $Python)) { throw 'Run scripts/setup.ps1 or pass -Python pointing to a Python environment with ufbt installed.' }
if (-not $SdkHome) {
    $local = Join-Path $project ".tools\sdk-$FirmwareVersion"
    $shared = Join-Path $project "..\fz-wifi\.tools\flipper-sdk-$FirmwareVersion"
    $cached = Join-Path $project '..\fz-wifi\.tools\flipper-sdk'
    $cachedState = Join-Path $cached 'current\ufbt_state.json'
    $SdkHome = if (Test-Path -LiteralPath $local) { $local }
              elseif (Test-Path -LiteralPath $shared) { $shared }
              elseif ((Test-Path -LiteralPath $cachedState) -and
                      ((Get-Content -LiteralPath $cachedState -Raw | ConvertFrom-Json).version -eq $FirmwareVersion)) { $cached }
              else { $local }
}
$Python = (Resolve-Path -LiteralPath $Python).Path
$savedHome = $env:UFBT_HOME
$savedToolchain = $env:FBT_TOOLCHAIN_PATH
$env:UFBT_HOME = [IO.Path]::GetFullPath($SdkHome)
# Reuse this installation's toolchain when available; standalone builds download their own.
$sharedTools = Join-Path $project '..\fz-wifi\.tools\flipper-sdk'
if (-not $env:FBT_TOOLCHAIN_PATH -and (Test-Path -LiteralPath (Join-Path $sharedTools 'toolchain\current'))) {
    $env:FBT_TOOLCHAIN_PATH = (Resolve-Path -LiteralPath $sharedTools).Path
}
Push-Location -LiteralPath $project
try {
    $statePath = Join-Path $env:UFBT_HOME 'current\ufbt_state.json'
    if ($UpdateSdk -or -not (Test-Path -LiteralPath $statePath)) {
        & $Python -m ufbt update --branch $FirmwareVersion
        if ($LASTEXITCODE -ne 0) { throw 'SDK download failed.' }
    }
    $state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    if ($state.version -ne $FirmwareVersion) {
        throw "SDK $($state.version) does not match requested firmware $FirmwareVersion. Use a separate -SdkHome, -UpdateSdk, or the matching -FirmwareVersion."
    }
    & $Python -m ufbt
    if ($LASTEXITCODE -ne 0) { throw 'Flipper application build failed.' }
    Write-Host "Built $(Join-Path $project 'dist\fz_wifi_companion.fap') for firmware $FirmwareVersion"
} finally {
    Pop-Location
    $env:UFBT_HOME = $savedHome
    $env:FBT_TOOLCHAIN_PATH = $savedToolchain
}
