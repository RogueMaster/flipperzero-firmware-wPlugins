# Seader USB test mode

`SEADER_USB_TEST_MODE=1 ufbt` builds a diagnostic Seader FAP and UHF plugin. A normal `ufbt` build omits the bridge and uses the physical UARTs directly. Do not mix a diagnostic Seader FAP with a normal UHF plugin; both are produced by the same build.

The diagnostic app switches the Flipper to dual USB CDC and waits up to 60 seconds for the host to open both ports and send a mode handshake. It restores the previous USB mode when it exits. CDC0 carries Seader's virtual SAM and UHF traffic and control events. CDC1 carries requests and responses for the attached physical SAM and UHF UARTs. Both use the length-delimited, CRC-16 framed protocol in `usb_test_protocol.h`.

After launching the diagnostic app, identify its two CDC ports, then run the standard-library-only host broker:

```sh
python3 tools/seader_usb_test.py live --app-port /dev/cu.usbmodem...1 --hardware-port /dev/cu.usbmodem...2 --trace /private/tmp/uhf-read.jsonl --command sio
```

The broker polls Seader's status until the SAM UHF configuration probe finishes, then starts the existing Read SIO scene. `--command` also accepts `epc`, `tid`, and `relock`. `--probe` completes SAM startup without starting a read. Omit both options to drive the on-device menu manually. The trace includes every raw SAM and UHF byte, USB direction, device tick, host monotonic timestamp, and result event. The trace file is created with mode `0600` and is never overwritten implicitly. With `--command`, the broker exits with code `0` for success, `1` for read failure, or `2` when the public state is unconfirmed. Code `2` leaves Seader open for an immediate relock retry. Without `--command`, stop the broker with Ctrl-C after using the on-device menu. When switching between normal and diagnostic modes, run `ufbt -c` before each build; otherwise ufbt may reuse a plugin compiled for the other mode, leaving some UART traffic outside the trace.

To replay the same trace through Seader without sending any command to the physical UARTs:

```sh
python3 tools/seader_usb_test.py replay --app-port /dev/cu.usbmodem...1 --hardware-port /dev/cu.usbmodem...2 --trace /private/tmp/uhf-read.jsonl
```

Replay checks each Seader TX frame against the capture, supplies recorded RX and control frames, and compares the final result event. `--speed 0` removes recorded waits; the default preserves them. A mismatch or timeout fails the run. The second CDC port still needs to be open for startup. Replay mode leaves the physical UARTs closed and does not power the external board.

`SEADER_USB_TEST_TRACE_UART=1 SEADER_USB_TEST_MODE=1 ufbt` adds UART and T=1 checkpoints to the diagnostic build. Leave this option off for live credential reads because its extra events share the bounded USB transmit queue.

Status events include free heap and largest contiguous block as two little-endian 32-bit values
after the original 11 status bytes. `--probe` prints these measurements when the SAM setup
completes. `--memory-interval 1` also samples during manual navigation and prints the values;
use the captured status events to compare before and after feature exit.
Memory fields are present only in a `SEADER_RESOURCE_TRANSITION_LOG=1` diagnostic build.
The interval must be at least one second. The broker pauses status requests while Read UHF is
active and resumes after its result event; use manual mode to observe memory after leaving the
result screen. If a read is aborted before a result event, restart the broker after leaving the
read scene to collect the post-exit sample.

In live mode, a USB disconnect or bridge error switches routing directly between Seader and the bridge-owned physical UARTs. This is a best effort relock recovery path: an exchange already in flight can time out, and a stalled host may not be detected. An incomplete capture must not be treated as a passing test. If relock cannot be confirmed, Seader must notify the user and allow a later relock attempt.

Run `make test-host-coverage` and `make test-python` for protocol and replay
checks. Validate the diagnostic FAP on-device before relying on a physical
credential result. A build and host tests alone do not establish that USB
timing, SAM initialization, and relocking work on hardware.

Current device validation: a live automated UHF SIO read completed with public
state confirmed. Full replay of that capture matched Seader's transmitted
frames and final result without forwarding to hardware. An earlier two-tag EPC
read reached the multiple-tag decision. These observations do not replace a
repeated physical read and relock trial.
