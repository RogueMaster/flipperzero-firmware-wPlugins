---
description: Pairing the device with the computer once, and what happens after.
---

# Pairing

The app is a Bluetooth keyboard of its own, `Claude Remote`,
with an address and keys apart from the device's stock Remote,
so pairing one leaves the other's untouched.
It advertises whatever the device's Bluetooth setting.

## Once per computer

1. On the device, open Apps → Bluetooth → `Claude Remote`.
   `mise run launch` opens it too, with the device on its desktop.
   Run over the open Apps browser, it leaves the pairing dialog waiting behind the browser,
   and closing the app hangs until the browser ends.
2. If the device shows [`Reconnect stopped`](../domain.md#stopped-screen), press any button but Back:
   the computer can reach the device only for a minute after that press or the launch.
3. In the Mac's Bluetooth settings, click Connect on `Claude Remote` under Nearby Devices,
   and accept the request.
4. Press OK in `Verify code` on the device.
   Cancel leaves the app open on [`No link`](../domain.md#no-link-screen).
5. Close Keyboard Setup Assistant if it opens: the device has no keys for it.

## After pairing

From then on the computer connects by itself, within a second of a drop,
and the app reconnects with no press when it opens again.
Past a minute with no [link](../domain.md#link), the device needs a press first, on `Reconnect stopped`.

To pair again, forget the device on the computer first.
Connecting then shows `Verify code` again.

While the app is on Bluetooth it holds the radio,
so the phone app's connection waits.
On taking [USB](usb.md) or exiting, it hands the radio back,
and the device's Bluetooth stands as its setting says.
