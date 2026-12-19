# Testing and validation

For every release follow the [mandatory ISO 29119 and hardware-in-the-loop
test plan](acceptance.md). It defines the critical cases, private results,
incident handling and approval required before tagging.

## Standalone host tests

Run these commands from the repository root in PowerShell. The first command
downloads Zig 0.14.1 for Windows and checks its SHA-256 digest before extraction.
Skip it if you already have the compiler and adjust `-Compiler` accordingly.

```powershell
python scripts/ci_zig.py
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\test.ps1 -Compiler .tools\zig-x86_64-windows-0.14.1\zig.exe -SkipFirmwareIntegration
python -m unittest discover -s tests/ci -v
```

The PowerShell runner builds and runs the C tests with synthetic fixtures and
checks the generated reports. The Python tests check release packaging,
the HIL runner with simulated inputs and the release acceptance rules. Neither
suite opens a serial port or requires a Flipper.

For optional board integration, replace `-SkipFirmwareIntegration` with
`-FirmwareRoot ..\fz-wifi-public` or the path to a reviewed public firmware
checkout. These tests use a simulated radio. Keep real logs, captures and
private fixtures outside Git.

The [CI workflow](../.github/workflows/ci.yaml) runs the
[portable test definitions](../.github/host-tests.json) through
[ci_host.py](../scripts/ci_host.py). It also checks all three version files
and runs the Linux suite under AddressSanitizer and UndefinedBehaviorSanitizer.
On Windows, prefer WSL Containers (`wslc.exe`) for local Linux testing.

## Device checks

Use the [build under test](../README.md#build-on-windows) and record its
commit, the Flipper firmware and the board firmware. A published binary may
predate fixes on `main`. Host checks cannot establish USB timing, radio
behavior or SD durability under interruption and power loss.

### Menu navigation

1. At Home, move to About. Check that the selection stops at the last item.
   Open About and press **Right** for Details. While the version request is
   pending, both the Refresh button and the OK hint should be absent. Check
   that Refresh returns on either board page after a reply or timeout.
2. Visit all four pages, then press **Back** one page at a time. Verify that
   the artwork reappears and the next Back returns to Home with About selected.
3. Open Terminal/SD status while idle. The footer should be blank. Check that
   Left, OK and Right leave the screen unchanged, then go Back to Home.
4. With the board disconnected, check that a request requiring a board prompt
   opens a readable notice. Dismiss it with OK or Back and verify that the
   previous screen and selection are restored.
5. On a fresh launch with an idle board, open the first Home item and leave
   Passive selected. Hold the board in reset throughout this check to keep
   the radio inactive. Press OK and immediately Back during `Checking board...`.
   Expect `Cancelling...` and a blank footer. Press Back again while waiting.
   At the original three-second deadline expect one `Cancelled. No board reply.`
   notice. Release RESET, dismiss the notice and verify the selection returns.

### First USB launch after reboot

Reboot the Flipper with the idle board attached. Once the regular CLI is
available, use one open Windows COM handle with DTR asserted to launch the
candidate and read the welcome and automatic prompt. Confirm `sd status`
returns idle. Exit with Back and check that the CLI returns on the same
handle. Repeat without rebooting. A port error, a reopen or a second launch
to obtain the first prompt fails the check. The HIL runner also exercises
this handoff if it is the first application launched after reboot.

### Windows USB CDC packet boundaries

Start Companion with the Wi-Fi board disconnected. Open its COM port with DTR
asserted, drain the welcome text, and keep the port open. Use a one-second read
timeout and wait for each complete reply before writing again.

1. Send `sd status\r` and verify the 62-byte idle reply.
2. Send `sd capture 0\r`. Zero seconds is invalid, so this cannot start a
   recording. With no board prompt the reply must arrive on its own, including
   the final space, as these 64 bytes with escaped line endings.

   `\r\nerror: wait for board prompt or stop its current job first\r\n> `

3. Send `sd capture 0\rsd capture 0\r` in one write. Verify two copies of the
   reply (128 bytes) and then repeat the idle check. A reply that only appears
   after the next command indicates a missing USB transfer terminator.

### SD directory listing at the filename limit

Use synthetic files in an isolated test directory with the recorder idle.
Create a 64-byte filename from 57 copies of `n` followed by `.pcapng`. Create
a second name from 59 copies of `p` followed by `.pcap`. For each name, add
the file itself and two longer files with `.partial` and `.json` appended.
Give each file a different size.

Run `sd ls` and check that each original name appears once with its own size.
Remove only the two original test files and list again. Neither name should
appear while only the longer files remain.

### Startup and rejected SD requests

Use an idle test board with no selected AP and a valid Flipper clock.
Start Companion and connect to its USB serial port with DTR enabled.

1. Check that the board prompt appears without a manual carriage return.
   A stale `error: invalid or too long command` immediately followed by the
   initial prompt should be suppressed. Later errors should remain visible.
2. Confirm `target show` returns `TARGET none` and wait for its prompt.
   Stop this test if a target is selected.
3. Send `sd capture 2 no_target_test.pcapng` once. Expect one
   `SD state=failed file=none` status line, then
   `error: select an AP before sd capture` and a single `> ` prompt.
   There should be no recording announcement or fragments of `Next: help`.
4. Exit the app and check that neither the named file nor a new `.partial`
   file appeared in the captures directory.

[test_core.c](../tests/test_core.c) covers the startup filter, split UART
replies, missing prompts and the order of the SD open callback. See the
[recording sequence](architecture.md#recording-protocol) for the expected order.
