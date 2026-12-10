# WiiM Remote for Flipper Zero

A Flipper Zero app that works as a Bluetooth remote for WiiM streamers and amplifiers: playback, volume, mute, input source, presets 1–8, and standby power. The WiiM Home app also shows your Flipper's battery level and charging status.

<p>
  <img src="screenshots/ss0.png" width="256" alt="Media remote">
  <img src="screenshots/ss2.png" width="256" alt="Presets 1-8">
  <img src="screenshots/ss3.png" width="256" alt="System and settings">
</p>

## Controls

### Media

| Flipper | Action |
|---|---|
| Up / Down | Volume up / down (hold to repeat) |
| Left / Right (short) | Previous / next track |
| Left (hold 1 s) | Mute |
| Right (hold 1 s) | Switch input source |
| OK (short) | Play / pause |
| OK (hold 1 s) | Switch to Presets |
| Back (short) | Cycle views (Media › Presets › System & Settings) |
| Back (hold 1 s) | Exit app |

### Presets 1–8

| Flipper | Action |
|---|---|
| Up / Right / Down / Left | Presets 1–4 (or 5–8) |
| OK (short) | Switch bank (1–4 / 5–8) |
| OK (hold 1 s) | Back to Media |

### System & Settings

Use **Up / Down** to move and **OK** to select (or **Left / Right** on Auto Sleep):

- **WiiM Power:** toggle standby on the WiiM.
- **BT Audio Pair:** holds play/pause for 3 seconds to enter Bluetooth audio pairing on the WiiM.
- **Sleep Now:** turn off the screen and sleep immediately.
- **Auto Sleep:** idle sleep timer (`15s`, `45s` default, `2m`, `5m`, or `Off`). Press any key to wake.
- **Unpair Remote:** clear the saved pairing on the Flipper.

Keep the app open while controlling your WiiM; while it runs, the Flipper's own Bluetooth (for the Flipper mobile app) is off. When asleep, pressing a key on Media wakes the remote and sends the command once reconnected, while on Presets or System & Settings the first press only wakes the screen. The LED flashes briefly when sending commands and stays off while idle or sleeping.

## Install

Use either of these ways:

- Download `wiim_remote.fap` from [Releases](https://github.com/zuyan9/Flipper-Zero-WiiM-Remote/releases) and copy it to `apps/Bluetooth` on the Flipper's SD card with qFlipper or the Flipper mobile app. Built for official firmware 1.5.1.
- Build it yourself with [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) (`pipx install ufbt`): connect the Flipper over USB and run `ufbt launch` in this folder. ufbt builds against the latest official firmware release by default.

The app is then in Apps › Bluetooth.

## Pairing

Open the app on your Flipper (it starts in **Pair Mode**) and keep it within a meter or two of your WiiM. In the **WiiM Home** app, go to Device Settings › Voice Remote › Pair. Once connected, the Bluetooth icon turns solid. If the Flipper goes to sleep while waiting to pair or reconnect, press any key to wake it.

To pair with a different WiiM or pair again, select **Unpair Remote** in System & Settings, and remove the old remote in the WiiM Home app before pairing again.

## Known limits

- Flipper Zero has no microphone, so voice commands are not supported.
- Designed for WiiM models that support the WiiM Voice Remote 2 (Mini, Pro, Pro Plus, Amp, Amp Pro, Ultra, Amp Ultra, Sound, and Sound Lite) on up-to-date WiiM firmware; tested on a WiiM Pro. Presets 5–8 and standby behavior can vary by model and firmware.
- Not for WiiM Vibelink Amp, Sub Pro, or WiiM Bar.
- The Flipper's own Bluetooth (for the Flipper mobile app) is unavailable while this app is open. Reconnecting after closing the app or waking from deep sleep can take several seconds, and range is slightly shorter than the physical remote.

Not affiliated with Linkplay Technology or WiiM. WiiM is a trademark of Linkplay Technology Inc.
