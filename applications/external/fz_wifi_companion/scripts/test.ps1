[CmdletBinding()]
param(
    [string]$Compiler,
    [string]$FirmwareRoot,
    [switch]$SkipFirmwareIntegration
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
if (-not $FirmwareRoot) { $FirmwareRoot = Join-Path $project '..\fz-wifi' }
if (-not $Compiler) { $Compiler = Join-Path $FirmwareRoot '.tools\zig-x86_64-windows-0.14.1\zig.exe' }
if (-not (Test-Path -LiteralPath $Compiler)) { throw 'Pass -Compiler with Zig 0.14.1 zig.exe, or run fz-wifi/scripts/setup-tests.ps1.' }
$Compiler = (Resolve-Path -LiteralPath $Compiler).Path
$build = Join-Path $project '.tools\tests'
New-Item -ItemType Directory -Force -Path $build | Out-Null
$env:ZIG_GLOBAL_CACHE_DIR = Join-Path $project '.tools\zig-global-cache'
$env:ZIG_LOCAL_CACHE_DIR = Join-Path $project '.tools\zig-local-cache'
$flags = @('cc', '-std=c17', '-Wall', '-Wextra', '-Werror', '-pedantic', '-g', '-O0', '-Isrc')
Push-Location -LiteralPath $project
try {
    $automation = Join-Path $build 'automation-tests.exe'
    $autoSources = @('src/batch.c', 'src/batch_view.c', 'src/automation.c', 'src/auto_view.c', 'src/discovery.c', 'src/menu.c', 'src/menu_status.c', 'src/traffic.c', 'src/traffic_view.c', 'src/recorder.c', 'src/eapol.c', 'src/validation.c', 'src/pcap_join.c', 'src/protocol.c')
    & $Compiler @flags @autoSources tests/test_automation.c -o $automation
    if ($LASTEXITCODE -ne 0) { throw 'Automation test compilation failed.' }
    & $automation
    if ($LASTEXITCODE -ne 0) { throw 'Automation tests failed.' }
    $batch = Join-Path $build 'batch-tests.exe'
    & $Compiler @flags @autoSources tests/test_batch.c -o $batch
    if ($LASTEXITCODE -ne 0) { throw 'Batch test compilation failed.' }
    & $batch
    if ($LASTEXITCODE -ne 0) { throw 'Batch tests failed.' }
    $menus = Join-Path $build 'menu-tests.exe'
    & $Compiler @flags @autoSources tests/test_menu.c -o $menus
    if ($LASTEXITCODE -ne 0) { throw 'Menu action test compilation failed.' }
    & $menus
    if ($LASTEXITCODE -ne 0) { throw 'Menu action tests failed.' }
    $usbCallbacks = Join-Path $build 'usb-callback-tests.exe'
    & $Compiler @flags -Itests/usb_include src/usb_callback_guard.c tests/test_usb_callback_guard.c -o $usbCallbacks
    if ($LASTEXITCODE -ne 0) { throw 'USB callback test compilation failed.' }
    & $usbCallbacks
    if ($LASTEXITCODE -ne 0) { throw 'USB callback tests failed.' }
    $scroll = Join-Path $build 'scroll-text-tests.exe'
    & $Compiler @flags -Itests/include src/scroll_text.c tests/test_scroll_text.c -o $scroll
    if ($LASTEXITCODE -ne 0) { throw 'Scrolling test compilation failed.' }
    & $scroll
    if ($LASTEXITCODE -ne 0) { throw 'Scrolling tests failed.' }
    $about = Join-Path $build 'about-tests.exe'
    & $Compiler @flags -Itests/include src/about.c src/footer.c tests/test_about.c -o $about
    if ($LASTEXITCODE -ne 0) { throw 'About rendering test compilation failed.' }
    & $about
    if ($LASTEXITCODE -ne 0) { throw 'About rendering tests failed.' }
    $info = Join-Path $build 'board-info-tests.exe'
    & $Compiler @flags -DFW_BUILD_METADATA -Itests/include src/board_info.c src/about_info.c src/protocol.c tests/test_board_info.c -o $info
    if ($LASTEXITCODE -ne 0) { throw 'Build information test compilation failed.' }
    & $info
    if ($LASTEXITCODE -ne 0) { throw 'Build information tests failed.' }
    $footer = Join-Path $build 'footer-tests.exe'
    & $Compiler @flags -Itests/include @autoSources src/footer.c tests/test_footer.c -o $footer
    if ($LASTEXITCODE -ne 0) { throw 'Footer rendering test compilation failed.' }
    & $footer
    if ($LASTEXITCODE -ne 0) { throw 'Footer rendering tests failed.' }
    $names = Join-Path $build 'capture-name-tests.exe'
    & $Compiler @flags src/protocol.c src/capture_name.c tests/test_capture_name.c -o $names
    if ($LASTEXITCODE -ne 0) { throw 'Capture naming test compilation failed.' }
    & $names
    if ($LASTEXITCODE -ne 0) { throw 'Capture naming tests failed.' }
    $validation = Join-Path $build 'validation-tests.exe'
    & $Compiler @flags src/protocol.c src/validation.c src/pcap_join.c tests/test_validation.c -o $validation
    if ($LASTEXITCODE -ne 0) { throw 'Validation/join compilation failed.' }
    & $validation
    if ($LASTEXITCODE -ne 0) { throw 'Validation/join tests failed.' }
    $eapol = Join-Path $build 'eapol-tests.exe'
    & $Compiler @flags src/protocol.c src/recorder.c src/eapol.c src/validation.c src/pcap_join.c src/traffic.c src/traffic_view.c src/menu.c src/discovery.c tests/test_eapol.c -o $eapol
    if ($LASTEXITCODE -ne 0) { throw 'EAPOL/display test compilation failed.' }
    & $eapol
    if ($LASTEXITCODE -ne 0) { throw 'EAPOL/display tests failed.' }
    $discovery = Join-Path $build 'discovery-tests.exe'
    & $Compiler @flags src/protocol.c src/discovery.c src/menu.c src/line_reader.c tests/test_discovery.c -o $discovery
    if ($LASTEXITCODE -ne 0) { throw 'Discovery test compilation failed.' }
    & $discovery
    if ($LASTEXITCODE -ne 0) { throw 'Discovery tests failed.' }
    $core = Join-Path $build 'core-tests.exe'
    & $Compiler @flags src/protocol.c src/recorder.c src/line_reader.c tests/test_core.c -o $core
    if ($LASTEXITCODE -ne 0) { throw 'Core test compilation failed.' }
    & $core
    if ($LASTEXITCODE -ne 0) { throw 'Core tests failed.' }
    $ng = Join-Path $build 'pcapng-tests.exe'
    & $Compiler @flags src/pcapng.c tests/test_pcapng.c -o $ng
    if ($LASTEXITCODE -ne 0) { throw 'PCAPNG test compilation failed.' }
    & $ng
    if ($LASTEXITCODE -ne 0) { throw 'PCAPNG tests failed.' }
    $store = Join-Path $build 'store-tests.exe'
    & $Compiler @flags -Itests/include @autoSources src/capture_name.c src/pcapng.c src/sd_store.c src/auto_report.c src/batch_report.c tests/test_store.c -o $store
    if ($LASTEXITCODE -ne 0) { throw 'SD test compilation failed.' }
    & $store
    if ($LASTEXITCODE -ne 0) { throw 'SD tests failed.' }
    $reportRows = @(Get-Content -LiteralPath (Join-Path $build 'auto-report-fixture.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    $maxReport = Get-Content -LiteralPath (Join-Path $build 'auto-report-max.jsonl') -Raw | ConvertFrom-Json
    if ($reportRows.Count -ne 2 -or $reportRows[0].final -or -not $reportRows[1].final -or
        $reportRows[1].status -ne 'success' -or $reportRows[1].clients[0].indicator_mask -ne 15 -or
        $reportRows[1].clients[0].validation -ne 'structural_only' -or
        $maxReport.ssid -ne ('"' * 32) -or $maxReport.reason -ne ('\' * 63) -or
        $maxReport.clients.Count -ne 32 -or
        @($maxReport.clients | Where-Object { $_.reason -ne ('"' * 63) }).Count -ne 0) {
        throw 'Independent JSONL report validation failed.'
    }
    Write-Host 'Auto report JSONL independently parsed and validated.'
    $batchRows = @(Get-Content -LiteralPath (Join-Path $build 'batch-report-fixture.jsonl') | ForEach-Object { $_ | ConvertFrom-Json })
    if ($batchRows.Count -ne 2 -or $batchRows[0].final -or -not $batchRows[1].final -or
        $batchRows[1].kind -ne 'batch' -or $batchRows[1].status -ne 'stopped' -or
        $batchRows[1].completed -ne 2 -or $batchRows[1].aps.Count -ne 32 -or
        $batchRows[1].reason -ne ('\' * 63) -or
        @($batchRows[1].aps | Where-Object { $_.ssid -ne ('"' * 32) }).Count -ne 0 -or
        @($batchRows[1].aps | Where-Object { $_.outcome -eq 'not_run' }).Count -ne 30) {
        throw 'Independent batch JSONL validation failed.'
    }
    Write-Host 'Batch report JSONL independently parsed and validated.'

    if (-not $SkipFirmwareIntegration) {
        if (-not (Test-Path -LiteralPath (Join-Path $FirmwareRoot 'main\wifi_service.c'))) { throw 'Supply -FirmwareRoot with fz-wifi or use -SkipFirmwareIntegration for standalone core/storage tests.' }
        $firmware = (Resolve-Path -LiteralPath $FirmwareRoot).Path
        $board = Join-Path $build 'board-tests.exe'
        $includes = @('tests\host\include', 'tests\host', 'main') | ForEach-Object { '-I' + (Join-Path $firmware $_) }
        $sources = @('main\commands.c', 'main\wifi_service.c', 'main\wifi_frames.c', 'main\wifi_clients.c', 'main\capture.c', 'main\deauth.c', 'tests\host\fake_radio.c') | ForEach-Object { Join-Path $firmware $_ }
        $version = Join-Path $build 'board-version-integration.exe'
        & $Compiler @flags @includes src/board_info.c src/protocol.c src/line_reader.c tests/test_board_info_board.c @sources -o $version
        if ($LASTEXITCODE -ne 0) { throw 'Board version integration compilation failed.' }
        & $version
        if ($LASTEXITCODE -ne 0) { throw 'Board version integration failed.' }
        $traffic = Join-Path $build 'traffic-tests.exe'
        & $Compiler @flags @includes src/protocol.c src/recorder.c src/line_reader.c src/eapol.c src/validation.c src/pcap_join.c src/traffic.c src/discovery.c src/automation.c src/batch.c tests/test_traffic.c @sources -o $traffic
        if ($LASTEXITCODE -ne 0) { throw 'Traffic firmware integration compilation failed.' }
        & $traffic
        if ($LASTEXITCODE -ne 0) { throw 'Traffic firmware integration tests failed.' }
        $discoveryBoard = Join-Path $build 'discovery-board-tests.exe'
        & $Compiler @flags @includes src/protocol.c src/discovery.c src/line_reader.c tests/test_discovery_board.c @sources -o $discoveryBoard
        if ($LASTEXITCODE -ne 0) { throw 'Discovery firmware integration compilation failed.' }
        & $discoveryBoard
        if ($LASTEXITCODE -ne 0) { throw 'Discovery firmware integration tests failed.' }
        & $Compiler @flags @includes src/protocol.c src/recorder.c src/line_reader.c tests/test_board.c @sources -o $board
        if ($LASTEXITCODE -ne 0) { throw 'Firmware integration test compilation failed.' }
        & $board (Join-Path $build 'board-fixture.pcap')
        if ($LASTEXITCODE -ne 0) { throw 'Firmware integration tests failed.' }
    }
} finally { Pop-Location }
