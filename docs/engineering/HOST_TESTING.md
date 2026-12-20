# Host-side testing boundary

Seader keeps decision-making in small standard-C modules and leaves Flipper services in thin adapters. The host suite compiles the same production logic with munit, without emulating Furi, GUI, storage, threads, USB, NFC, or UART.

## Current boundary

The host suite compiles and exercises app-owned production modules, plus the production loclass and tiny-crypto-c implementation files. These cover:

- plugin settings and runtime permission policy;
- UHF framing, routing, status, tag configuration, SNMP parsing, and release ordering;
- USB SAM reader, CCID framing, and command dispatch policy;
- Wiegand format validation and field extraction;
- HF session, bridge, buffer, read, response-view, and release policy;
- UART framing, T=1 including RESYNCH, LRC, board lifecycle, allocation, worker-loop, UI-memory, and resource-metric policy;
- SAM response state reduction and USB reader identity validation;
- standard and Elite iCLASS diversification, split and complete MAC APIs, and DES through the production tiny-crypto-c configuration.

`wiegand_logic.c` is the model for new seams: fixed-width input, caller-owned output, no allocation, no global state, and no Flipper headers. `wiegand_interface_fal/wiegand.c` only translates that result into plugin and UI types.

## Completed seams

1. `usb_ccid_command_logic.c` owns message length validation and command classification. Endpoints, worker threads, synchronization, callbacks, and USB writes remain in the plugin.
2. `sam_response_policy.c` owns state and intent decisions. `sam_codec.c` and `sam_decode.c` own bounded SAM wire encoding and parsing. UART exchange, scene changes, and notifications remain in the app adapter. The UHF plugin owns its routed parser and four response encodings.
3. `reader_identity.c` owns defaults, bounded names, and PID validation. Flipper Format and storage records remain in `sam_reader.c`.
4. `wiegand_logic.c` owns format validation and field extraction. The plugin only translates results to UI types.

The remaining unhosted code owns device lifecycle, concurrency, storage serialization, plugin loading, or UI dispatch. Splitting those mechanics would require a second runtime and would increase Flipper-side risk without testing additional business rules.

## Coverage snapshot

The host suite runs 296 munit cases with no skips. The local coverage gate
measured 91.55% of lines and 71.78% of branches in its allowlisted C modules.
It requires at least 85% lines and 65% branches overall,
and at least 75% lines and 50% branches in each file that has branches. The
gate also checks that every tracked HF, UHF, and SAM conversation vector is
referenced by a linked munit test. These figures exclude the test harness,
vendored crypto code, and device-only plugin entrypoints. Normal and diagnostic
`ufbt` builds check those entrypoints compile and meet section budgets. The
separate SAM codec test compares outgoing bytes and captured incoming HF, UHF,
and startup payloads against the legacy asn1c reference. Sanitizer tests
exercise the hand codecs and borrowed views with leak detection enabled where
the toolchain supports it.

## Dependency rule

A host-testable core module may use C11, fixed-width types, and another core module. It must not include Furi or Flipper headers, allocate a `FuriString`, open records or storage, start threads, call a HAL, or invoke plugin-loader/UI functions. Adapters own those effects and convert them to bounded values before calling the core.

Run the boundary with:

```sh
make test-host
make test-host-sanitize
make test-host-coverage
make test-python
make test-asn1-integration
make test-runtime-integration
```
