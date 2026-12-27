---
description: When the device can become a USB keyboard, how, what the Mac asks, what changes, and how it returns to Bluetooth.
---

# USB

USB is a fallback for a computer with no Bluetooth [link](../domain.md#link).
A paired computer in range reconnects within a second, before [`No link`](../domain.md#no-link-screen) can be used,
so there USB takes forgetting `Claude Remote` on the computer or turning its Bluetooth off.

## Taking USB

`No link` shows Right's hold, `Switch to` and the USB mark, white on black.
Hold Right on it until the [long press](../domain.md#long-press) fires,
and connect the cable, before or after.
The hold counts only if Right went down on that screen,
and it neither buzzes nor flashes.

![The main screen on USB](../assets/screenshot/main-usb.png)

The [status row](../domain.md#status-row) then carries the USB mark,
`Connect the cable` until the cable is in,
and the layout's name once it is.

## What the Mac asks

A Mac laptop with Apple silicon asks before it trusts a new USB accessory,
and it did for this keyboard, the first time.
Allow it: declined, the Mac ignores the keyboard,
though the main screen may come up.
Keyboard Setup Assistant did not open.

## What USB changes

The buttons, the keys and `keybindings.json` stay the same,
and [Claude Code setup](claude-code-setup.md) needs nothing more.

The device has no USB console until the app gives USB back,
so `mise run launch` finds no device.

A minute with no link still ends in [`Reconnect stopped`](../domain.md#stopped-screen), with the backlight off.
A cable connected then waits for a press.

## Returning

With the cable out, `No link` shows Right's hold with the Bluetooth mark.
Hold Right on it to return to Bluetooth,
with no need to exit the app.
Holding Back exits the app, from either link.

The link is not saved: the next launch opens on Bluetooth.
