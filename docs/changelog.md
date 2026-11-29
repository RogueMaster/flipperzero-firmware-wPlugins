v1.0:
 - First catalog release. Needs a Proxmark5 connected to the Flipper's CEP (Type-C extend) port
 - Read: EM4100, T5577 configuration, Hitag2 UID and HF 14A (UID/ATQA/SAK), with rescan and save
 - Saved: browse and reopen saved reads and waveform captures
 - Capture: LF and HF waveform capture with a scrollable viewer
 - Hardware: PM5 status dashboard, PM5 report, antenna check with live voltage, BWM power settings
 - Reliable CEP transport: complete replies, DMA SPI transfers, replies matched to their request
 - Fixes for UI lockups and freezes after failed reads and on app exit
