# SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
# SPDX-License-Identifier: GPL-3.0-only

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $Root
$Sdk = "$env:USERPROFILE\.ufbt\current"
$Chain = "$env:USERPROFILE\.ufbt\toolchain\x86_64-windows"
$Python = "$Chain\python\python.exe"
$Scripts = "$env:LOCALAPPDATA\Packages\PythonSoftwareFoundation.Python.3.13_qbz5n2kfra8p0\LocalCache\local-packages\Python313\Scripts"
$Fap = "$Root\dist\lenix_nfc_writer.fap"
$env:PATH = "$Chain\bin;$Chain\python;$Scripts;$env:PATH"
$env:PYTHONDONTWRITEBYTECODE = '1'
function Check-Setup {
    $State = Get-Content -Raw "$Sdk\ufbt_state.json" | ConvertFrom-Json
    if ($State.version -ne '1.5.1' -or $State.hw_target -ne 'f7') { throw 'SDK 1.5.1 f7 erforderlich' }
    foreach ($File in @($Python,"$Chain\bin\arm-none-eabi-gcc.exe","$Scripts\ufbt.exe","$Sdk\scripts\ufbt\SConstruct","$Sdk\sdk_headers\f7_sdk\targets\f7\api_symbols.csv")) {
        if (!(Test-Path -LiteralPath $File)) { throw "Fehlt: $File" }
    }
    & $Python -B -c "import sys,SCons; print(sys.version, SCons.__version__); assert SCons.__version__=='4.7.0'"
    if ($LASTEXITCODE) { throw 'Toolchain oder SCons nicht verwendbar' }
    Write-Output "SDK $($State.version) f7 / PowerShell $($PSVersionTable.PSVersion)"
}
