## v0.35

- Add Flipper Apps Catalog screenshots captured from Flipper Zero hardware.
- Add an optional --no-usb launch argument to keep Flipper USB RPC available for screen capture while normal launches retain the USB terminal bridge.

## v0.34

- Prepare repository metadata and documentation for the Flipper Apps Catalog.
- Add clear links and step-by-step installation instructions for [fz-wifi firmware](https://github.com/securecodelabs/fz-wifi).
- Document ease-of-use highlights and hardware limitations, including 2.4 GHz-only ESP32-S2 support.

## v0.33

- Fix menu dismissal so cleared results stay dismissible, bind queued button presses to the currently drawn footer, and expire stale activity before applying fresh status.
- Restore list selection cleanly and preserve full filenames, wide names, and build IDs while scrolling.
- Update repository links to canonical names.

## v0.32

- Fix USB/UART concurrency races, recorder restart detection, batch/auto drain handling, and stale path cleanup.

## v0.31

- Streamline automated release builds and fix USB handoff and board-check cancellation edge cases.

## v0.30

- Reject truncated SD directory entries at the filename length limit.

## v0.29

- Keep About controls synchronized with board version requests and wrap long menu notices cleanly.

## v0.28

- Terminate full USB CDC replies with a zero-length packet, isolate UART startup probes, and defer SD file creation until preflight passes.

## v0.27

- Initial public release with AP/client discovery menus, single and batch automation, M1-M4 indicators, direct SD PCAPNG recording, and USB terminal bridge.
