# Hardware-in-the-loop (HIL) bench testing

This guide defines the project’s optional ISO/IEC/IEEE 29119-style bench
testing process and hardware-in-the-loop (HIL) suite. It is separate from the
automated [release workflow](releases.md): GitHub Actions CI does not require
operator input, private review records or physical device evidence to publish
a release. The project references [test processes](https://www.iso.org/standard/79428.html),
[test documentation](https://www.iso.org/standard/79429.html) and
[test design techniques](https://www.iso.org/standard/79430.html). This document
makes no claim of certification.

## Test plan and responsibilities

The change author identifies affected functions, failure modes and regression
IDs in the PR. The tester selects the exact release merge commit, checks the
fixture, runs the cases below and retains the private evidence. The release
maintainer reviews the results, incidents and regression coverage, then
approves the completion record before creating the tag. A change to the
candidate or test plan requires a fresh run.

All cases are critical. Require **100% passed**, zero crashes, zero deadlocks,
zero unexpected restarts and zero unexplained data corruption. The automated
minimums apply once per candidate.

| ID | Procedure | Pass criteria |
| --- | --- | --- |
| HOST-01 | Run [host CI](../.github/workflows/ci.yaml) on the candidate. Exercise menu state transitions, parser boundaries, storage failures, file formats, release checks and sanitizers. | All host checks, security checks and the pinned SDK build pass. |
| UART-01 | Launch the app through the Flipper loader. Check the welcome text, version, board status and prompt. | Expected app commit and version, consistent board firmware version, revision, profile, source state and reported build identifiers, idle radio, no startup error or manual CR. |
| USB-01 | Read fixed-length probes and health packets, edit a command, split CRLF, and send 63, 64, 65, 127 and 128 byte input lines. | Complete 63, 64, 65 and 128 byte replies without another write. Accept through 127 bytes, reject 128 and produce one prompt per command. |
| REC-01 | Drop DTR mid-command, reconnect and read status. | A fresh prompt, idle SD and idle radio, with no stale input. |
| SD-01 | Check SD space. While logging, try all four HIL commands and log a different number of idle replies per round. Close the log, send health and exit in one write, then read the file through the normal CLI. | Reject all four commands while logging. Require the full health packet and Back acknowledgement after close. Compare size and every byte including the final line. Record SHA-256 for each distinct file. |
| ROUND-01 | Run UART-01, USB-01, REC-01 and SD-01 on a fresh launch each time. | **Three consecutive** complete hardware rounds on the same setup. |
| STRESS-01 | Alternate idle and health queries on one uninterrupted USB connection. | **10,000 consecutive** correct replies, each within one second. Record duration and worst latency. |
| LIFE-01 | Launch, check app identity and idle state, request Back and check the returned CLI and loader. | **100 complete launch/exit cycles**, separate from the three rounds. |
| SOAK-01 | During the final cycle poll SD and device tick/heap about once per second and periodically query board status. | **One continuous hour** (3,600 seconds) with no reconnect, invalid reply, tick discontinuity or heartbeat gap above five seconds. Record elapsed time, sample count, largest gap and heap range. |

Log creation and final sync each allow five seconds for SD access. The
one-second stress limit still applies to every status and health reply.
The five-second heartbeat bound detects a paused host or stalled link. The bench
uses monotonic time and checks for device tick wrap. It never stitches short
sessions together. Review latency, throughput and heap measurements against
the previous release and investigate unexplained changes.

## Running the physical tests

Use native Windows, a Flipper Zero f7 with the firmware pinned in
[`release.json`](../release.json), the matching idle Wi-Fi Developer Board V1,
a test SD card with free space and a USB data cable. Close qFlipper and other
serial clients. Leave the Flipper unlocked at the main screen. Finish all
board jobs and save any pending work before starting. Normal app exit releases
board jobs. Disable host sleep and leave the device undisturbed.

1. Check out the exact merged commit in a clean worktree. Build and install
   [the candidate](../README.md#build-on-windows) or install its CI FAP.
   The build must report this revision and a clean source tree. Older releases
   without the HIL launch mode cannot qualify.
2. From the repository root, use Python 3.10+ and pySerial. Pick a private
   directory outside all repositories and the correct COM port. Each report
   needs a new filename.

   ```powershell
   python -m pip install pyserial==3.5
   python -m serial.tools.list_ports -v
   $evidence = Join-Path $HOME 'companion-evidence'
   New-Item -ItemType Directory -Force -Path $evidence | Out-Null
   $report = Join-Path $evidence "test-$(git rev-parse --short=12 HEAD).json"
   python scripts/hil.py --port COM5 --report $report
   if ($LASTEXITCODE -ne 0) { throw "Hardware acceptance incomplete" }
   ```

   For development, append `--smoke` and use a separate report. That checks
   one round, 100 commands, two cycles and a five-second soak. It can never
   qualify a release. Use `--app /ext/test.fap` to select a temporary build.
3. [The runner](../scripts/hil.py) starts the specified app (default
   `/ext/apps/GPIO/fz_wifi_companion.fap`) with the explicit `--hil` loader
   argument. Only that launch enables `sd hil` (64-byte health reply),
   `sd hil 63` and `sd hil 65` (fixed-length probes) and `sd hil exit`
   (a short Back at idle Home). All four commands require idle Home with a
   board prompt and no open log or pending button input. Missing build metadata
   produces a 64-byte error reply and fails the health check. Normal launches
   retain the original terminal.
4. The runner creates one small synthetic session log per round on the SD
   card. It leaves them for inspection. It never installs or removes files,
   starts a radio job or reads existing recordings. Radio status alone cannot
   establish over-the-air behavior.

## Optional operator checks

When running a full bench review, execute these checks on the same candidate
build using normal launches. Keep real operational data, log contents and
evidence files private.

| ID | Setup and procedure | Expected result and evidence |
| --- | --- | --- |
| MENU-01 | Follow [menu navigation](testing.md#menu-navigation), including Back, blank actions, pending About refresh, notice dismissal and cancellation. Try `sd hil exit` on a normal launch. | Labels match enabled actions, previous selection returns, notices fit, cancellation completes once and the HIL command cannot exit. Record the paths and observations. |
| USB-02 | With the board disconnected, run the [Windows CDC boundary check](testing.md#windows-usb-cdc-packet-boundaries). | The production 62, 64 and 128 byte replies arrive independently within the timeout. Record byte counts and timings. |
| SD-02 | On isolated test media run the [filename limit case](testing.md#sd-directory-listing-at-the-filename-limit). Include adjacent 63 and 65 byte names. | List allowed names exactly once at the correct size. Exclude longer names, sidecars and partials even after removing the finals. Retain the expected and observed inventories. |
| UART-02 | Run [startup and rejected requests](testing.md#startup-and-rejected-sd-requests) on a board with no selected target. | One prompt, no premature recording, no leaked guidance and no output files. Record the observed order. |
| FAULT-01 | Use a spare test setup. Exercise board absence and app recovery after reconnect. Exercise interrupted writes and unavailable storage using the host storage fault fixtures. | Bounded failure, responsive Back, successful fresh launch, no false success or silent overwrite. Keep the observations and host test reference. |
| DATA-01 | Compare the three independent log checksums and verify the host PCAP and PCAPNG fixtures, timestamps, lengths and final metadata. Review the soak and stress measurements. | Three distinct matching readbacks and consistent fixture data. Record the comparison and any investigation. |
| COMPAT-01 | Check the supported device, firmware, SDK/API and board build against the [compatibility list](../README.md#hardware-and-compatibility). Repeat the suite on each additional supported configuration. | Record the tested matrix and corresponding results. Review any dirty or unknown board build explicitly. Any missing supported configuration blocks approval. |
| REG-01 | Review the defect register below and changes since the previous tag. Map every fixed bug to a permanent test and its passing result. | No missing regression or open critical defect. Include the reviewed IDs and evidence references. |

## Defect register

Add a permanent test in the same change as each bug fix. Use boundary values,
state transitions and fault injection to reproduce the original failure.

| Fix | Regression coverage |
| --- | --- |
| `8411e88` Back and history | MENU-01, [menu tests](../tests/test_menu.c) |
| `17e64e0` missing CDC terminator | USB-01 and USB-02 |
| `6870721` launch and preflight output | UART-01, UART-02, [startup and preflight tests](../tests/test_core.c) |
| `8d45969` stale controls and clipped notices | MENU-01, [menu tests](../tests/test_menu.c), [footer tests](../tests/test_footer.c) |
| `f48a538` truncated directory entries | SD-02, [directory name tests](../tests/test_core.c) |
| Queued HIL exit lost its acknowledgement | SD-01, [USB transport tests](../tests/ci/test_acceptance.py) |
| First launch after boot dropped the Windows serial handle | UART-01, [first USB launch](testing.md#first-usb-launch-after-reboot), [USB handoff tests](../tests/test_usb_callback_guard.c) |
| Cancellation during a silent board check lost its result | MENU-01, [cancellation tests](../tests/test_discovery.c) |
| Failed log creation retained an open handle | FAULT-01, [storage tests](../tests/test_store.c) |
| Slow log allocation on reused media | SD-01, [log name tests](../tests/test_store.c), [SD timeout tests](../tests/ci/test_acceptance.py) |
| Invalid build metadata changed the health packet length | USB-01, [packet tests](../tests/test_core.c) |
| HIL probes remained available while busy | SD-01, [busy control and readback tests](../tests/ci/test_acceptance.py) |
| Signed tag message parsing and board identity checks | HOST-01, [acceptance tests](../tests/ci/test_acceptance.py) |
| A terminal request trapped the user on a cleared result | MENU-01, [cleared_result](../tests/test_menu.c) |
| A queued key could trigger a footer action before it appeared | MENU-01, [shown_controls](../tests/test_menu.c) |
| An expired timer hid a fresh activity report | MENU-01, [terminal_status](../tests/test_menu.c) |
| Cancelling the settings picker lost the previous list row | MENU-01, [picker_return_paths](../tests/test_menu.c) |
| Wide names lost characters on detail pages | MENU-01, [menus](../tests/test_discovery.c) |
| Terminal/SD hid the end of long filenames | MENU-01, [scroll_timing](../tests/test_menu.c), [64-byte filename](../tests/test_scroll_text.c) |
| About shortened valid build identifiers | MENU-01, [board information tests](../tests/test_board_info.c) |
| Ignored keys restarted scrolling | MENU-01, [scroll_timing](../tests/test_menu.c) |

## Incident handling and release decision

Use `passed`, `failed`, `blocked` or `untested`. Stop on any failure or lost
prerequisite. Check the device before retrying and exit manually with Back if
necessary. Preserve incomplete results separately, record the case, expected
and actual behavior, build and disposition, then fix or resolve the blocker.
Restart the entire run with a new report. Never substitute simulated results
for physical evidence or combine passing portions of different runs.

In the private JSON report, complete only `review`, `incidents` and
`approved_by`. For each review ID record `status`, the observed `actual`
result and a retrievable private `evidence` reference. Set each incident count
to the observed integer, including explicit zeros. The maintainer enters
their name in `approved_by` after reviewing the evidence. Keep this completion
record with the private test material.

If you choose to validate a private bench report or generate an optional
summary annotation, run `python scripts/acceptance.py --report <path>`. Only
the allowlisted summary, measurements and digests are included in the
generated annotation. Automated releases in
[`.github/workflows/release.yaml`](../.github/workflows/release.yaml) do not
require this annotation.
