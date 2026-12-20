# Seader memory optimization experiment

## Reproducible build measurements

Use `python3 tools/check_fap_ram.py normal` after `ufbt`. The gate counts `.text`, `.rodata`,
`.data`, and `.bss` in each debug ELF. It excludes debug symbols and FAP package metadata.
For the instrumented USB build, run
`SEADER_USB_TEST_MODE=1 SEADER_RESOURCE_TRANSITION_LOG=1 ufbt` followed by
`python3 tools/check_fap_ram.py diagnostic`.

On the current local SDK, the normal core is 86,472 bytes, compared with 93,276 bytes for the
instrumented USB build. The HF, UHF, USB SAM, and Wiegand plugins are 6,780, 8,250, 3,480,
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

## Decision gates

1. Record a successful baseline with reliable SAM initialization and at least 20 complete mode
   cycles. A fragmenting mode is one whose post-exit largest block trends downward.
2. Test UHF ASN.1 descriptor relocation in isolation. Keep it only if the normal core shrinks,
   peak plugin residency remains acceptable, and host and physical UHF tests pass.
3. Measure maximum simultaneous APDU slot use before changing the four-slot pool. Keep a slot
   reduction only if replayed and live SAM traffic show no queue exhaustion.
4. Do not split a shared or latency-sensitive subsystem merely because its source is large.
   Preserve the unlock, read, relock sequence and explicit plugin unload ordering.
