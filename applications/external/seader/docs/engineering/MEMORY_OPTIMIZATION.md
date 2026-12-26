# Memory budget and next measurements

## Reproduce the current section budget

Build with `ufbt`, then run `python3 tools/check_fap_ram.py normal`. The gate sums
`.text`, `.rodata`, `.data`, and `.bss` from each debug ELF. It measures loaded
sections, not peak heap or the size of the packaged FAP. For the diagnostic build,
run `SEADER_USB_TEST_MODE=1 SEADER_RESOURCE_TRANSITION_LOG=1 ufbt` followed by
`python3 tools/check_fap_ram.py diagnostic`. CI runs both gates.

On the local release SDK with the transient UHF settings menu, the normal
core uses about **52 KiB** and the diagnostic core about **62 KiB** of loaded
sections. Their largest sections require about **46 KiB** and **52 KiB**
contiguous free blocks, including the loader's 1 KiB headroom.
The UHF parser and four response encoders reside in the transient UHF plugin,
which uses about **10 KiB** while loaded. The UHF settings menu and persistence
live in a separate plugin of about **1.6 KiB**. They are never loaded together.
The SNMP startup probe and credential save formats have separate transient
plugins. CI caps total sections and the
largest core section, and rejects any linked asn1c runtime or descriptor.
These numbers depend on the SDK and build options;
rerun the commands after changing code or dependencies. The gate reports the
largest section as well as the loaded-section sum. It does not measure runtime
heap, stack, or ELF relocation tables used while loading.

## Runtime evidence and limits

In a December 2026 retail-build HF detection run, the menu had about **39 KiB
free** and a **38 KiB largest block**. During detection, free heap settled near
**21 KiB**, the largest block near **14 KiB**, and the firmware's minimum
free-heap counter reached about **6 KiB**. Three repeated detection and exit
cycles recovered to about **39 KiB free** at the menu. An earlier
attempt on the same device rebooted with **out of memory** during HF detection.
The new smaller build entered HF detection without crashing in a subsequent
trial, but a successful card read and a low-memory soak are still needed before
calling the failure fixed. The NFC poller allocates through firmware `malloc`,
which aborts on exhaustion rather than returning an error to the app.

Read completion unloads HF or UHF before the result scene. With the hand codec
and UHF split, a physical SIO read completed with public tag state confirmed,
and its complete USB trace replayed. The diagnostic result scene showed
**66,040 free bytes** and a **64,432-byte largest block**. This is a single
successful read, not a repeated heap or stack soak.

The worker owns four 258-byte APDU payload slots plus their lengths. Its 4 KiB
stack is allocated only while a worker runs. The SEC1210 UART path retains a 272-byte RX stream, two
272-byte TX queue frames, a 272-byte bridge TX buffer, and a 272-byte RX frame
buffer on its 3 KiB worker stack. T=1 chained transmit and receive paths allocate
`BitBuffer` objects and copy APDUs. The receive buffer has a tested 512-byte
capacity check. Host tests can inject an allocation failure, but device `malloc`
aborts instead of returning one. These are candidates
for bounded, mode-owned storage after measuring maximum simultaneous APDU use and
chained response size.
The SEC1210 silicon's 261-byte smart-card FIFO is not a documented limit for the
CCID-over-UART firmware framing, so do not shrink host buffers from that figure.

## Next decision gates

1. Capture heap free, largest free block, and stack high water at SAM startup,
   each plugin entry and exit, and result display. Repeat 20 HF, UHF, USB CCID,
   and loclass transitions. A downward post-exit largest-block trend signals
   fragmentation.
2. Measure peak APDU slot occupancy and T=1 chained payload lengths during full
   vector replay and physical reads. Change queue or T=1 buffer capacity only
   when the observed maxima and explicit error paths support it.
3. Repeat HF and UHF physical reads after firmware or plugin API changes.
   Compare free heap and largest block at the same transitions; the one UHF
   read above proves the path works but cannot establish long-run stability.
4. Keep feature work in separate loadable plugins when lifetimes do not overlap.
   Preserve the unlock, read, relock order and unload readers before loading
   result parsing such as Wiegand.
