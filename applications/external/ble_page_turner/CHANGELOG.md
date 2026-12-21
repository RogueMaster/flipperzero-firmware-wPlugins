v0.1:
- Initial release: BLE HID (HOGP) page-turner remote for Flipper Zero
- GATT profile: HID 0x1812, Battery 0x180F, Device Information 0x180A
- D-pad/OK key remapping with SD persistence, queued keys while disconnected,
  auto-reconnect, insomnia anti-sleep, forget-host with rebond
- Advertises as "Flipper PageTurn" (HID UUID 0x1812)
- Verified on Momentum mntm-012 + Xteink X4 Pro (CrossPoint): pairing, page
  turn both directions, reconnect, key queue, stress reconnect
