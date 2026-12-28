# Install only FlipperPass Desktop for the current Windows user.
# No administrator rights, no changes to firmware or the vault.
param([switch]$InstallPython, [switch]$NoPath)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$sourceDir = $PSScriptRoot
$baseDir = Join-Path $env:LOCALAPPDATA 'FlipperPass'
$dataDir = Join-Path $baseDir 'Desktop'
$binDir = Join-Path $baseDir 'bin'
$launcher = Join-Path $binDir 'flipperpass.cmd'
$marker = 'REM FlipperPass Desktop managed launcher v1'

function Find-Python {
    $choices = @()
    $py = Get-Command py.exe -ErrorAction SilentlyContinue
    if ($py) { $choices += @{Exe=$py.Source; Prefix=@('-3')} }
    $python = Get-Command python.exe -ErrorAction SilentlyContinue
    if ($python) { $choices += @{Exe=$python.Source; Prefix=@()} }
    foreach ($version in @('314','313','312','311','310')) {
        $path = Join-Path $env:LOCALAPPDATA "Programs\Python\Python$version\python.exe"
        if (Test-Path -LiteralPath $path -PathType Leaf) { $choices += @{Exe=$path; Prefix=@()} }
    }
    foreach ($candidate in $choices) {
        try {
            $exe = $candidate.Exe
            $prefix = @($candidate.Prefix)
            & $exe @prefix -c 'import sys, tkinter, venv; assert sys.version_info >= (3, 10)' 2>$null
            if ($LASTEXITCODE -eq 0) { return $candidate }
        } catch { }
    }
    return $null
}

if (Test-Path -LiteralPath $launcher) {
    $existingItem = Get-Item -LiteralPath $launcher
    if (($existingItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        $existingItem.PSIsContainer -or
        -not (Select-String -LiteralPath $launcher -SimpleMatch -Pattern $marker -Quiet)) {
        throw "Refusing to overwrite an unrelated command: $launcher"
    }
}
$existingCommand = Get-Command flipperpass -ErrorAction SilentlyContinue
if ($existingCommand -and $existingCommand.Source -ne $launcher) {
    throw 'Another flipperpass command already exists. Remove the conflict before installing.'
}
$guiSource = Join-Path $sourceDir 'tools\flipperpass_gui.py'
$cliSource = Join-Path $sourceDir 'tools\flipperpass_usb_input.py'
if (-not (Test-Path -LiteralPath $guiSource -PathType Leaf) -or
    -not (Test-Path -LiteralPath $cliSource -PathType Leaf)) {
    throw 'Run this script from the extracted FlipperPass project.'
}

$runtime = Find-Python
if (-not $runtime -and $InstallPython) {
    $winget = Get-Command winget.exe -ErrorAction SilentlyContinue
    if (-not $winget) { throw 'WinGet is unavailable. Install Python from python.org with Tcl/Tk enabled.' }
    Write-Host 'Installing Python 3.14 for the current user through WinGet...'
    & $winget.Source install --id Python.Python.3.14 --exact --scope user --accept-package-agreements --accept-source-agreements
    if ($LASTEXITCODE -ne 0) { throw 'WinGet Python installation failed. Retry after installing Python manually.' }
    $runtime = Find-Python
}
if (-not $runtime) {
    throw 'Python 3.10+ with Tcl/Tk and venv is required. Rerun with -InstallPython or install Python from python.org.'
}

New-Item -ItemType Directory -Force -Path $dataDir, $binDir | Out-Null
$exe = $runtime.Exe
$prefix = @($runtime.Prefix)
$venv = Join-Path $dataDir 'venv'
& $exe @prefix -m venv $venv
if ($LASTEXITCODE -ne 0) { throw 'Could not create the virtual environment.' }
$venvPython = Join-Path $venv 'Scripts\python.exe'
& $venvPython -m pip install --disable-pip-version-check 'pyserial>=3.5,<4' 'cryptography>=42'
if ($LASTEXITCODE -ne 0) { throw 'Dependency installation failed.' }
& $venvPython -E -s -c 'import tkinter, serial, cryptography'
if ($LASTEXITCODE -ne 0) { throw 'Dependency verification failed.' }
Copy-Item -LiteralPath $guiSource -Destination (Join-Path $dataDir 'flipperpass_gui.py') -Force
Copy-Item -LiteralPath $cliSource -Destination (Join-Path $dataDir 'flipperpass_usb_input.py') -Force

# The relative path handles spaces and avoids embedding user-specific paths into CMD.
$launcherText = @'
@echo off
REM FlipperPass Desktop managed launcher v1
setlocal
set "base=%~dp0..\Desktop"
"%base%\venv\Scripts\python.exe" -E -s "%base%\flipperpass_gui.py" %*
exit /b %errorlevel%
'@
$tempLauncher = Join-Path $binDir ('.flipperpass-' + [Guid]::NewGuid().ToString('N') + '.cmd')
try {
    [IO.File]::WriteAllText($tempLauncher, $launcherText + [Environment]::NewLine, [Text.Encoding]::ASCII)
    if (Test-Path -LiteralPath $launcher) {
        [IO.File]::Replace($tempLauncher, $launcher, $null)
    } else {
        [IO.File]::Move($tempLauncher, $launcher)
    }
} finally {
    if (Test-Path -LiteralPath $tempLauncher) { Remove-Item -LiteralPath $tempLauncher -Force }
}

if (-not $NoPath) {
    # Append only; preserve existing user and machine PATH values.
    $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    if (-not $userPath) { $userPath = '' }
    $parts = @($userPath -split ';' | Where-Object { $_ })
    if ($parts -notcontains $binDir) {
        $newPath = if ($userPath.TrimEnd(';')) { $userPath.TrimEnd(';') + ';' + $binDir } else { $binDir }
        [Environment]::SetEnvironmentVariable('Path', $newPath, 'User')
    }
    if (@($env:Path -split ';') -notcontains $binDir) { $env:Path += ';' + $binDir }
}
Write-Host "Installed FlipperPass Desktop to $dataDir"
Write-Host 'Open a new terminal and run: flipperpass'
Write-Host 'CLI: flipperpass --cli --record'
Write-Host "Direct launcher (if PATH is unavailable): & '$launcher'"
