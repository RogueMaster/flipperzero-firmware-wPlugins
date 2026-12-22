[CmdletBinding()]
param(
    [string]$Python = 'python',
    [ValidatePattern('^\d+\.\d+\.\d+$')]
    [string]$FirmwareVersion = '1.5.1'
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$venv = Join-Path $project '.tools\python'
if (-not (Test-Path -LiteralPath (Join-Path $venv 'Scripts\python.exe'))) {
    & $Python -m venv $venv
    if ($LASTEXITCODE -ne 0) { throw 'Python 3.10+ with venv is required. Pass -Python with its executable path.' }
}
$venvPython = Join-Path $venv 'Scripts\python.exe'
& $venvPython -m pip install ufbt==0.2.6
if ($LASTEXITCODE -ne 0) { throw 'uFBT installation failed.' }
& "$PSScriptRoot\build.ps1" -Python $venvPython -SdkHome (Join-Path $project ".tools\sdk-$FirmwareVersion") -FirmwareVersion $FirmwareVersion -UpdateSdk
