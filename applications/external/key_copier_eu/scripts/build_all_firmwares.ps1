param(
    [string]$UfbtPath = "..\.venv\Scripts\ufbt.exe",
    [string]$OutDir = "builds"
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
Set-Location $RepoRoot

if (-not (Test-Path $UfbtPath)) {
    $cmd = Get-Command ufbt -ErrorAction SilentlyContinue
    if ($cmd) {
        $UfbtPath = $cmd.Source
    } else {
        throw "ufbt not found at $UfbtPath and not in PATH."
    }
}

$Targets = @(
    @{ Name = "official-release";  Index = "https://update.flipperzero.one/firmware/directory.json"; Channel = "release" },
    @{ Name = "official-dev";      Index = "https://update.flipperzero.one/firmware/directory.json"; Channel = "dev" },
    @{ Name = "unleashed-release"; Index = "https://up.unleashedflip.com/directory.json";            Channel = "release" },
    @{ Name = "unleashed-dev";     Index = "https://up.unleashedflip.com/directory.json";            Channel = "dev" },
    @{ Name = "momentum-release";  Index = "https://up.momentum-fw.dev/firmware/directory.json";     Channel = "release" },
    @{ Name = "momentum-dev";      Index = "https://up.momentum-fw.dev/firmware/directory.json";     Channel = "dev" }
)

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$Results = @()

foreach ($t in $Targets) {
    Write-Host "`n=== Building $($t.Name) ($($t.Channel)) ===" -ForegroundColor Cyan
    & $UfbtPath update --index-url=$($t.Index) --channel=$($t.Channel)
    if ($LASTEXITCODE -ne 0) { throw "ufbt update failed for $($t.Name)" }

    & $UfbtPath -c
    if ($LASTEXITCODE -ne 0) { throw "ufbt clean failed for $($t.Name)" }

    $buildOut = & $UfbtPath 2>&1
    $buildOut | ForEach-Object { Write-Host $_ }
    if ($LASTEXITCODE -ne 0) { throw "ufbt build failed for $($t.Name)" }

    $apiLine = ($buildOut | Select-String -Pattern "Target:.*API:").ToString().Trim()
    $targetDir = Join-Path $OutDir $t.Name
    New-Item -ItemType Directory -Force -Path $targetDir | Out-Null
    $destFap = Join-Path $targetDir "key_copier_eu.fap"
    Copy-Item -Force "dist\key_copier_eu.fap" $destFap
    $size = (Get-Item $destFap).Length

    $Results += [PSCustomObject]@{
        Firmware = $t.Name
        Channel  = $t.Channel
        API      = $apiLine
        Bytes    = $size
        Path     = $destFap
    }
}

Write-Host "`n=== Build Summary ===" -ForegroundColor Green
$Results | Format-Table -AutoSize
