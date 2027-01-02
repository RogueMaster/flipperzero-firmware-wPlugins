# IR Macro for Flipper Zero

Record button presses from any infrared remotes, with the pauses between them, and replay them all with one button. For example: TV on, receiver on, switch to HDMI 2. No extra hardware.

Requested in flipperzero-firmware [#1171](https://github.com/flipperdevices/flipperzero-firmware/issues/1171) and [#1800](https://github.com/flipperdevices/flipperzero-firmware/issues/1800).

![Recording](screenshots/2_recording.png) ![Ready to play](screenshots/3_ready.png)

## Use

1. Open **Apps > Infrared > IR Macro** and choose **+ Record new**.
2. Point your remotes at the Flipper and press the buttons as usual. The pauses are recorded too, so wait for slow devices to start.
3. Press **OK** and name the macro.
4. Point the Flipper at your devices and press **OK** to play it.

**Back** stops playing. **Hold Left** deletes the macro.

Macros are text files in `SD Card/apps_data/ir_macro`. `Gap` is the pause before a press in milliseconds and can be edited.

## Limits

- Up to 40 presses per macro and 32 macros. Pauses are at most 60 seconds.
- Signals with an unknown protocol are replayed at 38 kHz, which most remotes use.
- Bluetooth and radio remotes do not work.

## Feedback

Found a bug, or have an idea for how to make the app better? Please [open an issue](https://github.com/franz-molander/flipper-ir-macro/issues/new). For a remote that does not work, include its brand and model.

## Build

With [ufbt](https://github.com/flipperdevices/flipperzero-ufbt): `ufbt`. Logic tests that run on the Flipper are in `test`.
