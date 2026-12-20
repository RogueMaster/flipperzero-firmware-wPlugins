# Host-side testing boundary

Seader keeps decision-making in small standard-C modules and leaves Flipper services in thin adapters. The host suite compiles the same production logic with munit, without emulating Furi, GUI, storage, threads, USB, NFC, or UART.

## Current boundary

The host suite compiles and exercises 36 app-owned production modules, plus the production loclass and tiny-crypto-c implementation files. These cover:

- plugin settings and runtime permission policy;
- UHF framing, routing, status, tag configuration, SNMP parsing, and release ordering;
- USB SAM reader and CCID policy;
- Wiegand format validation and field extraction;
- HF session, bridge, buffer, read, response-view, and release policy;
- UART framing, T=1, LRC, board lifecycle, allocation, worker-loop, UI-memory, and resource-metric policy;
- iCLASS diversification and DES through the production tiny-crypto-c configuration.

`wiegand_logic.c` is the model for new seams: fixed-width input, caller-owned output, no allocation, no global state, and no Flipper headers. `wiegand_interface_fal/wiegand.c` only translates that result into plugin and UI types.

## Safe next extractions

1. **USB CCID command engine.** Move the 10-byte header validation, slot and sequence checks, command dispatch decision, and response-status selection out of `usb_ccid_reader.c`. Keep endpoints, worker threads, synchronization, and USB writes in the adapter.
2. **SAM response reducer.** Move response classification and credential state transitions out of `sam_api.c`. Give it byte spans and current state, and return a bounded action/result structure. Keep UART exchange, scene changes, and notifications outside.
3. **Reader identity policy.** Move validation, normalization, and defaults out of `sam_reader.c`. Keep storage records and filesystem access in the Flipper layer.
4. **Scene transition policy.** Extract only stable event-to-action decisions. Keep view allocation, drawing, dispatcher calls, and plugin loading on-device.

These seams contain most remaining business decisions. The large files are not all portable: `seader.c`, `seader_worker.c`, `sam_api.c`, and `usb_ccid_reader.c` also own device lifecycle and concurrency. Splitting those mechanics host-side would create a second runtime and increase Flipper risk.

## Dependency rule

A host-testable core module may use C11, fixed-width types, and another core module. It must not include Furi or Flipper headers, allocate a `FuriString`, open records or storage, start threads, call a HAL, or invoke plugin-loader/UI functions. Adapters own those effects and convert them to bounded values before calling the core.

Run the boundary with:

```sh
make test-host
make test-asn1-integration
make test-runtime-integration
```
