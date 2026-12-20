# Memory budget and next measurements

## Reproduce the current section budget

Build with `ufbt`, then run `python3 tools/check_fap_ram.py normal`. The gate sums
`.text`, `.rodata`, `.data`, and `.bss` from each debug ELF. It measures loaded
sections, not peak heap or the size of the packaged FAP. For the diagnostic build,
run `SEADER_USB_TEST_MODE=1 SEADER_RESOURCE_TRANSITION_LOG=1 ufbt` followed by
`python3 tools/check_fap_ram.py diagnostic`. CI runs both gates.

On the local release SDK at `3823ebd`, the normal core is **80,345 / 81,920 bytes**.
The diagnostic core is **87,924 / 92,160 bytes**. Individually loadable plugin
sections are loclass **4,712**, HF **6,780**, UHF **8,501**, USB SAM reader **3,480**,
and Wiegand **1,160** bytes. These numbers depend on the SDK and build options;
rerun the commands after changing code or dependencies. The normal core has only
1,575 bytes of margin under its current gate.

## Runtime evidence and limits

An earlier normal device build measured 40,024 free heap bytes after the loclass
split. The largest free block stayed at 23,544 bytes. A 64-byte occupied gap
separated that block from a lower free region, and the gap remained after Seader
exited. Those are historical measurements, not a current peak-heap result.

Read completion unloads HF or UHF before the result scene. A prior diagnostic
failure-path run measured 26,000 free bytes in the UHF read scene and 34,744 in
the result scene. A later physical UHF SIO read completed with public state
confirmed, and its full USB trace replayed through Seader. That read did not
record comparable heap high-water measurements, so a successful-mode heap
recovery claim remains open.

The worker owns four 258-byte APDU payload slots plus their lengths, and has a
4 KiB stack. The SEC1210 UART path also retains a 272-byte RX stream, two
272-byte TX queue frames, a 272-byte bridge TX buffer, and a 272-byte RX frame
buffer on its 3 KiB worker stack. T=1 chained transmit and receive paths allocate
`BitBuffer` objects and copy APDUs. The receive buffer starts at 512 bytes, and
the append path does not check remaining capacity before calling an API that
requires it. Add a tested bound before changing that storage. These are candidates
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
3. Try moving UHF-specific ASN.1 descriptors out of the resident core in
   isolation. Keep the split only if total peak residency improves and host,
   device replay, and physical UHF reads still pass.
4. Keep feature work in separate loadable plugins when lifetimes do not overlap.
   Preserve the unlock, read, relock order and unload readers before loading
   result parsing such as Wiegand.
