# Validation — 2026-11-29

Hardware: connected MOSFET, Flipper Zero f7, Momentum API 86.1, Windows USB COM10.
Build: uFBT with official SDK 1.3.4, API 86.0. Compiler/linker and FAP import check passed.

## USB and desktop

- Handshake and all four packet types acknowledged by the real device.
- Fragmented frames, malformed hex and an oversized line followed by a valid ping.
- Close and reopen the COM port, then send another message.
- Synthetic TikTok comment through the desktop event handler, queue and actual USB,
  with the send counter incrementing only after device acknowledgement.
- Windows TTS subprocess options exercised with a hidden PowerShell process.

## Display

Actual display framebuffer captures were inspected at native resolution and enlarged:

- Connection menu and connected-but-empty screen.
- Typical chat message and a 16-character wide nickname.
- A 64-character unbroken string, including subsequent pages.
- Older message retained when a new comment arrives, with unread indicator.
- OK restoring the newest message and LIVE mode.
- Full eight-message ring buffer with the oldest selected entry being evicted.

Release builds exclude framebuffer capture and remote-key QA instrumentation.
The screenshots in this repository show the renderer on the physical device.

## Limits

No real TikTok LIVE stream, BLE radio session, physical cable unplug/replug or
other firmware/host-driver combination was exercised. A synthetic LIVE event was
used for the desktop-to-device integration check. Long text remains subject to
the existing 64-character wire-format limit.
