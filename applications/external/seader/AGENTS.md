# Development workflow

## Repository map

- `application.fam` defines the resident app and embedded loadable plugins. Keep
  HF, UHF, USB CCID, loclass, and Wiegand code in their separate plugin lifecycles;
  shared business rules belong in small host-testable C modules at the root.
- `lib/host_tests/` holds munit tests. Its `vectors/` directory contains only
  HF, UHF, and SAM conversations consumed by those tests. `tools/fixtures/`
  holds bench captures used by the Python recovery tools.
- `hardware_exerciser/` is the direct hardware test app. `tools/` contains its
  host helper, the Seader USB broker, and test gates.
- Engineering guides live in `docs/engineering/`. Start with `HOST_TESTING.md`
  for test boundaries, `MEMORY_OPTIMIZATION.md` for measured RAM budgets,
  `RESOURCE_INSTRUMENTATION.md` for crash and memory probes,
  `USB_TEST_MODE.md` for replay, `UHF_QT_POWER.md` for tag recovery, and
  `BOARD_BRINGUP.md` for each board's power, straps, slots, and start-up states.
  Keep implemented plans out of the repository. Keep the root for the project
  overview and this development entry point.

## Build and test

1. Initialize dependencies with `git submodule update --init --recursive`.
2. Run `make test-host-coverage` for munit, every tracked conversation vector,
   and the line and branch coverage gates. Run `make test-python` for USB replay,
   hardware-helper, and Monza recovery tests. Run `make test-asn1-integration
   test-runtime-integration` for the remaining host integration suites.
3. Run `make test-host-sanitize` after changing parsing, framing, or buffer
   ownership. No munit test may be skipped to pass a gate.
4. Run `ufbt format`, then `ufbt` and `python3 tools/check_fap_ram.py normal`.
   Run `ufbt lint` before committing. For the diagnostic build, run
   `SEADER_USB_TEST_MODE=1 SEADER_RESOURCE_TRANSITION_LOG=1 ufbt`, then
   `python3 tools/check_fap_ram.py diagnostic`. Build modes share ufbt output;
   build them sequentially and restore a normal build for normal device use.

## Exercise hardware and Seader

- Use the Flipper CLI, not qFlipper. Launch the direct test app with
  `ufbt launch APPID=hardware_exerciser`. Find its CDC ports with
  `ls /dev/cu.usbmodem*`. Probe CDC0 with
  `python3 tools/hardware_exerciser_capture.py PORT status` or replace `status`
  with `board-snapshot` or `uhf-probe`. See `hardware_exerciser/README.md` for
  opcodes and the CDC1 raw UHF UART bridge.
- To test the full app, build diagnostic Seader and launch it with
  `ufbt launch APPID=seader FLIP_PORT=PORT`. It reenumerates as two CDC ports.
  Run `python3 tools/seader_usb_test.py live --app-port CDC0 --hardware-port
  CDC1 --trace /private/tmp/seader-read.jsonl --command sio` to capture a
  physical read. Use `--command epc`, `tid`, or `relock` for those paths.
  Run the command with `replay` instead of `live` to feed the saved trace
  back through Seader without forwarding to the physical UARTs. The trace
  determines which action is replayed. See
  `docs/engineering/USB_TEST_MODE.md` for result codes and memory sampling.
- Start from captured hardware vectors, then write a munit regression before
  changing business logic. Record complete SAM and UHF exchanges and the
  tag's starting and final public/private state. Use the authorized test tag
  for raw captures; do not add another credential's diversified password
  without authorization. Keep a customer tag in the field until relock is
  confirmed, and preserve the warning and retry path when it is not.
- Curate captures into tests. Do not commit raw experiments or notes that no
  test uses. Distinguish host tests, device replay, and physical reads when
  reporting results.

## Design and review rules

- Keep the USB broker compile-gated out of normal builds. Reuse bounded buffers
  when ownership and lifetimes permit it. Pass buffer, offset, and length as in
  Java Card code; avoid copying whole objects through layers.
- Load a plugin only for its feature and unload it before a nonoverlapping
  feature. Treat RAM, stack, and loaded FAP sections as design constraints.
  Prefer tiny-crypto-c functions over new cryptographic implementations.
- Before every commit, run `ufbt format`, relevant munit and build checks,
  audit duplicate logic and reusable buffers, and obtain an adversarial review
  of the diff. Resolve its findings before committing.
- Pull requests must disclose AI use and name the model used. State tests
  actually run, separating host replay, device replay, and physical hardware.

When interacting with Cloudflare, use the cf CLI unless the project has a Wrangler configuration file.

Do not prefix branches, tags, commits, pull requests, or identifiers with `agent` or `codex`.
