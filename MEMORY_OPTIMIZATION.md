# Seader memory optimization experiment

## Reproducible build measurements

Use `python3 tools/check_fap_ram.py normal` after `ufbt`. The gate counts `.text`, `.rodata`,
`.data`, and `.bss` in each debug ELF. It excludes debug symbols and FAP package metadata.
For the instrumented USB build, run
`SEADER_USB_TEST_MODE=1 SEADER_RESOURCE_TRANSITION_LOG=1 ufbt` followed by
`python3 tools/check_fap_ram.py diagnostic`.

On the current local SDK, the normal core is 83,905 bytes, compared with 91,384 bytes for the
instrumented USB build. Both trace logging and resource instrumentation are opt-in. Disabling
them saves 2,567 loaded bytes compared with the earlier normal build. The HF, UHF, USB SAM, and Wiegand plugins are 6,780, 8,250, 3,480,
and 1,160 bytes respectively. These are loaded-section sizes, not measured peak heap use.

The worker has four 264-byte APDU slots and a 4 KiB stack. UHF-named ASN.1 descriptor symbols
account for about 3,144 bytes of the resident core. This is an upper bound for a simple UHF
descriptor split: shared codecs, cross-references, and plugin API overhead could erase savings.

## Device experiment

With the instrumented diagnostic build, capture status events before and after SAM startup,
UHF plugin entry and exit, HF entry and exit, and USB reader entry and exit. Repeat each mode
transition 20 times and compare both free heap and the largest free block after each exit.
Run the Monza QT public-start, private-start, and relock-failure vectors on the bench credential.
Keep the tag in the field until public state is confirmed, and preserve the existing user warning
when confirmation fails. Do not treat a read that ends with an unconfirmed public state as a pass.

The first read-only device probe after this change reported 29,360 bytes free and a 23,544-byte
largest block. SAM initialization stopped after its first CCID request received no physical UART
response, so no feature-transition or credential-read measurement was obtained. The capture is
`/private/tmp/seader-memory-probe.jsonl` on the test host. The broker sent TestExit on timeout;
the USB device returned to its single-CDC configuration.

With the SAM and UHF module reconnected, the diagnostic SAM probe and a read-only EPC read both
passed. The normal build had 33,800 free heap bytes with the original diagnostic defines and
36,240 after both were gated. Its largest free block stayed at 23,544 bytes in both cases.
This change relieves total heap pressure but does not resolve the largest-block limit.

The device's free-block map explains that limit. While Seader ran, an 8,432-byte region ended at
`0x20029FC0` and the 23,544-byte region started at `0x2002A000`, leaving a 64-byte occupied
gap. After Seader exited, the lower region grew to 88,552 bytes but the same upper region and
gap remained. The separator is therefore outside Seader's lifetime. A small core-size reduction
releases bytes into the lower region without enlarging the current largest block.

The next isolated overlay experiment should move HF-only core behavior into the existing HF
plugin, then compare core size, UHF-mode free heap, and HF read reliability. Symbol names suggest
roughly 3.4 KiB of HF-specific core routines and 2.8 KiB of `loclass` routines, but some callers
are in shared SAM and credential code; those sums are upper bounds, not expected savings.

## Decision gates

1. Record a successful baseline with reliable SAM initialization and at least 20 complete mode
   cycles. A fragmenting mode is one whose post-exit largest block trends downward.
2. Test UHF ASN.1 descriptor relocation in isolation. Keep it only if the normal core shrinks,
   peak plugin residency remains acceptable, and host and physical UHF tests pass.
3. Measure maximum simultaneous APDU slot use before changing the four-slot pool. Keep a slot
   reduction only if replayed and live SAM traffic show no queue exhaustion.
4. Do not split a shared or latency-sensitive subsystem merely because its source is large.
   Preserve the unlock, read, relock sequence and explicit plugin unload ordering.
