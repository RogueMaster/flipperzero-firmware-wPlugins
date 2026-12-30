# SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
# SPDX-License-Identifier: GPL-3.0-only

. "$PSScriptRoot/common.ps1"
New-Item -ItemType Directory -Force logs,dist | Out-Null
Start-Transcript -Path "logs\build-$(Get-Date -Format yyyyMMdd-HHmmss).log" | Out-Null
try {
    Check-Setup
    $env:FBT_TOOLCHAIN_PATH = "$env:USERPROFILE\.ufbt"
    $env:UFBT_STATE_DIR = "$Root\.build"
    $env:UFBT_SCRIPT_DIR = "$Scripts\..\site-packages\ufbt"
    $LocalSdk = "$Root\.build\current"
    New-Item -ItemType Directory -Force $LocalSdk | Out-Null
    foreach ($Name in 'scripts','sdk_headers','lib','components.json','ufbt_state.json','firmware.elf','full.bin') {
        Copy-Item "$Sdk\$Name" $LocalSdk -Recurse -Force
    }
    $env:Path = "$Chain\bin;$Chain\python;$Chain\python\Scripts;$env:Path"
    $env:TEMP = "$Root\.build"
    $env:TMP = $env:TEMP
    & $Python -B -m SCons -Q -C "$LocalSdk\scripts\ufbt" "UFBT_APP_DIR=$Root"
    if ($LASTEXITCODE -or !(Test-Path $Fap)) { throw "FAP-Build fehlgeschlagen ($LASTEXITCODE)" }
    Get-FileHash $Fap
} finally {
    Stop-Transcript | Out-Null
}


