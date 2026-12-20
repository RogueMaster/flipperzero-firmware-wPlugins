# Seader memory optimization experiment

## Reproducible build measurements

Use `python3 tools/check_fap_ram.py normal` after `ufbt`. The gate counts `.text`, `.rodata`,
`.data`, and `.bss` in each debug ELF. It excludes debug symbols and FAP package metadata.
For the instrumented USB build, run
`SEADER_USB_TEST_MODE=1 SEADER_RESOURCE_TRANSITION_LOG=1 ufbt` followed by
`python3 tools/check_fap_ram.py diagnostic`.

On the current local SDK, the normal core was 83,905 bytes before the loclass split and is
79,913 bytes afterward, a 3,992-byte reduction. The new loclass plugin is 4,712 bytes and is
loaded only for virtual Picopass authentication or Picopass file export. The HF, UHF, USB SAM,
and Wiegand plugins are about 6,780, 8,250, 3,480, and 1,160 bytes respectively. These are
loaded-section sizes, not measured peak heap use. Trace logging and resource instrumentation
remain opt-in.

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

The loclass split is the first isolated overlay experiment. Its two core callers are virtual
Picopass authentication and Picopass file export. Virtual processing loads the plugin before
starting the worker and unloads it after the worker joins. File export loads it for the duration
of the save. Device validation must confirm plugin loading and release, and measure UHF-mode free
heap and largest block against the prior baseline. Feature entry checks reject overlap among
HF, UHF, USB CCID, and loclass; the save transition unloads UHF before Picopass export.
A final normal-build launch reported 40,024 free heap bytes and a 23,544-byte largest block;
the previous normal build had 36,240 and 23,544 respectively.

Read completion now unloads HF or UHF before entering the result scene. A diagnostic live EPC
attempt with two tags correctly reported "Multiple UHF tags". The USB broker measured 26,000
free heap bytes while still in the UHF read scene and 34,744 in a later result-scene run, where the
mode was None. The largest free block remained 23,544 bytes. This verifies the failure-path
handoff; a successful single-tag replay and an HF read still need device validation.

## Decision gates

1. Record a successful baseline with reliable SAM initialization and at least 20 complete mode
   cycles. A fragmenting mode is one whose post-exit largest block trends downward.
2. Test UHF ASN.1 descriptor relocation in isolation. Keep it only if the normal core shrinks,
   peak plugin residency remains acceptable, and host and physical UHF tests pass.
3. Measure maximum simultaneous APDU slot use before changing the four-slot pool. Keep a slot
   reduction only if replayed and live SAM traffic show no queue exhaustion.
4. Do not split a shared or latency-sensitive subsystem merely because its source is large.
   Preserve the unlock, read, relock sequence and explicit plugin unload ordering.
