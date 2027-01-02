# TV Remote to PC for Flipper Zero

Control your computer with any infrared TV remote. The Flipper Zero receives the remote and acts as a USB keyboard with media keys, so nothing needs to be installed on the computer. No extra hardware.

Requested in [flipperzero-firmware#4408](https://github.com/flipperdevices/flipperzero-firmware/discussions/4408).

## Use

1. Connect the Flipper to the computer with USB and open **Apps > Infrared > TV Remote to PC**.
2. Choose an action with Up/Down and press **OK**.
3. Point the remote at the Flipper and press the button you want to use. If the app asks, press the same button again.
4. Done. The button now controls the computer while the app is open, and is remembered next time.

**Left** clears the selected action. **Back** closes the app.

Actions: play/pause, stop, next, previous, volume up/down, mute, left/right arrow, space and F (fullscreen on YouTube).

## Limits

- Remotes with a protocol the firmware does not know are recognised by their pulse pattern. Holding such a button gives one step per press.
- Remotes that send a different code on every press (many air conditioners) do not work, nor do Bluetooth or radio remotes.
- qFlipper cannot connect while the app is open.

## Feedback

Found a bug, or have an idea for how to make the app better? Please [open an issue](https://github.com/franz-molander/flipper-tv-remote-pc/issues/new). For a remote that does not work, include its brand and model and what the screen says.

## Build

With [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```
ufbt
```

For Momentum, first run `ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release`.

Logic test, on a computer: `gcc test_hold.c -o test_hold && ./test_hold`
