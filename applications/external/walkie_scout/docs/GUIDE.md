# Walkie Scout: full guide

The complete reference for Walkie Scout on the Flipper Zero. For a short overview with pictures, see the
[README](../README.md).

Written on 2026-12-30 for app version 1.0 and Momentum firmware `mntm-012` (API 87.1).

**Contents**

- [Status](#status)
- [Using the app](#using-the-app)
- [Channels](#channels)
- [Sending to a walkie-talkie](#sending-to-a-walkie-talkie)
- [Messages on the screen](#messages-on-the-screen)
- [Files on the SD card](#files-on-the-sd-card)
- [Build and install](#build-and-install)
- [How it works](#how-it-works)
- [Resolved issues](#resolved-issues)
- [Test results](#test-results)
- [Troubleshooting](#troubleshooting)

## Status

| Feature | State |
|---|---|
| Listen | Works. Speech from the test walkie-talkie was understandable on CH1 |
| Auto-scan | Works. It stopped on the right channel for CH1, CH2, CH3, CH4 and CH7 |
| Record | Works. Recordings were saved on CH1 and CH3 |
| CTCSS buzz removal | Runs on the Flipper and finds the tone. The sound has not been judged by ear yet |
| Custom channels | The file reader passed its PC tests. Not tried on the Flipper yet |
| Sending | The Flipper transmits, but no other radio has been confirmed to receive it yet |

Two hardware limits:

- **No live talking.** The Flipper has no microphone, so it can only send beeps, Morse and recordings.
- **Harsh sound.** The radio chip outputs only on or off, not a smooth audio signal. The app cleans up the
  speech, but it will never sound like a real walkie-talkie.

## Using the app

### Main menu

| Item | What it does |
|---|---|
| Listen | Plays one channel on the Flipper's buzzer |
| Auto-scan | Steps through all channels and stops on the strongest signal |
| Record | Listens, and saves up to 20 seconds of signal when you press OK |
| Send | Replay recording, Call beep, or Text as Morse |
| Settings | Sound, Filter and Morse speed |
| Help | A short guide on the Flipper |

### Buttons on the radio screen

| Button | Listen | Auto-scan | Record | Send |
|---|---|---|---|---|
| Left / Right | Change channel | Change channel | Change channel (not while recording) | Change channel |
| Up / Down | Squelch | Squelch | Squelch | Squelch |
| OK | Mute on or off | Skip to the next channel | Start, or stop and save | Send |
| Back | Leave | Leave | Stop and save, or leave | Stop sending, or leave |

The bar shows signal strength, and the small line across it marks the squelch level. While recording or
sending, the bar shows progress. The LED is green while a signal is received and red while sending.

**Squelch** decides how strong a signal must be before you hear it. It goes from -50 dBm (only strong
signals) down to -95 dBm, and then to "open" (you hear everything). It starts at -80 dBm.

### Settings

| Setting | Choices | Notes |
|---|---|---|
| Sound | **Clear**, Raw | Clear uses the app's speech filter. Raw plays the chip's output and turns off the filter and the automatic tuning |
| Filter | Voice, **Narrow**, Wide | Narrow was the clearest by ear with the test walkie-talkie. Voice has more treble and more noise. Wide also hears neighbouring channels |
| Morse speed | 10, **13**, 16, 20 wpm | Words per minute |

Defaults are in bold. Settings, squelch and the tuning found for your radio are kept after you close the app.

### Tips

- Talk for a second or two first. The app uses the start of the first transmission to tune in to your radio.
- Keep the walkie-talkie about 2 m away for a test.
- Recordings leave out the time when the squelch is closed.
- Morse text can be up to 24 characters: A-Z, 0-9 and `. , ? /`.

## Channels

| Channel | MHz | Channel | MHz | Channel | MHz |
|---|---|---|---|---|---|
| CH1 | 462.1250 | CH8 | 462.8250 | CH15 | 460.3250 |
| CH2 | 462.2250 | CH9 | 462.9250 | S1 | 434.1000 |
| CH3 | 462.3250 | CH10 | 463.0250 | S2 | 434.3000 |
| CH4 | 462.4250 | CH11 | 463.1250 | S3 | 434.5000 |
| CH5 | 462.5250 | CH12 | 463.2250 | S4 | 434.7000 |
| CH6 | 462.6250 | CH13 | 463.5250 | | |
| CH7 | 462.7250 | CH14 | 450.2250 | | |

- CH1 to CH15 are the factory channels of the 16-channel walkie-talkie used for testing. The app listens to
  them. If yours uses other channels, add them as described below.
- S1 to S4 are the channels used for sending. The app can listen to them too.
- CH16 (469.950 MHz) is missing because it is above the radio chip's rated 464 MHz.

### Adding custom channels

Edit `apps_data/walkie_scout/channels.txt` on the SD card, with one channel per line:

    # NAME,MHZ (name up to 8 characters)
    MYCH,462.5625

Lines that start with `#` are ignored. The app holds 48 channels, so there is room for 29 of your own.
Restart the app to load them.

## Sending to a walkie-talkie

A walkie-talkie only hears the Flipper if both are on the same frequency. The Flipper sends on 434 MHz, while
the test walkie-talkie listens on its factory channels, 450 to 470 MHz. That is why it has stayed silent so
far.

### Ways to test it

| You need | What to do |
|---|---|
| A walkie-talkie with a keypad | Type 434.100 by hand. No PC needed |
| A second Flipper Zero with this app | Listen on S1 |
| A programming cable for a walkie-talkie without a keypad | Set it up once with CHIRP, as described below. No cable is needed after that |

### The test

1. Set the other radio to 434.100 MHz, FM, **no CTCSS or DCS tone**. Put it about 2 m away.
2. On the Flipper, open **Send**, then **Call beep**. Choose **S1** and press **OK**.
3. You should hear a two-tone ring for a bit over a second.
4. Then try **Text as Morse** and **Replay recording**.

### Setting up a walkie-talkie without a keypad once

These steps are for the 16-channel model used for testing. Others can differ.

1. Read the walkie-talkie with CHIRP and **save a backup**.
2. Change only CH15: 434.100 MHz, no tone, narrow FM, Duplex "off".
3. Write it back, and select channel 15 on the walkie-talkie.

Duplex "off" makes the walkie-talkie only listen on that channel. It sends with 1 to 5 W, far more than the
10 mW meant for this band.

### Using the Flipper as the programming cable (not tried)

The Flipper's **GPIO > USB-UART Bridge** might replace the cable, at 9600 baud. No report of anyone doing
this was found. The speed and the wiring below belong to the model used for
testing, so check yours first.

| Flipper pin | Walkie-talkie plug |
|---|---|
| 13 (TX) | 3.5 mm plug, sleeve |
| 14 (RX) | 2.5 mm plug, ring |
| GND | 2.5 mm plug, sleeve |

- **Measure the voltage on the 2.5 mm ring first.** The CHIRP wiki calls this line 5 V, which can damage
  pin 14.
- **Start the bridge before plugging in.** The 3.5 mm sleeve is also the talk button, and a low level there
  makes the walkie-talkie transmit.

## Messages on the screen

| Message | Meaning |
|---|---|
| Saved | The recording is on the SD card |
| Nothing was heard | No signal opened the squelch, so nothing was kept |
| Check the SD card | The recording file could not be created |
| Record something first | There is no recording to replay |
| Channel busy, try again | Another signal is on the channel. Wait, or try S2 to S4 |
| Sent / Stopped | Sending finished, or you stopped it |
| Stopped: time limit | One transmission lasts at most 50 seconds |
| Too long or empty, edit it | The Morse text has nothing to send, or takes too long |

## Files on the SD card

| Path | Content |
|---|---|
| `subghz/walkie_scout.sub` | The latest recording, used by Replay |
| `subghz/walkie_scout/recording*.sub` | Earlier recordings, moved here when a new one starts |
| `apps_data/walkie_scout/channels.txt` | Custom channels |
| `apps_data/walkie_scout/settings.bin` | Settings |

## Build and install

You need Python and uFBT on the PC, and the Flipper on USB. Close qFlipper first, because it blocks the
serial port.

    ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release
    ufbt
    ufbt launch

1. The first command gets the SDK of the newest Momentum release. It must match the firmware on the Flipper.
   A plain `ufbt update` goes back to the official SDK, so keep the options.
2. `ufbt` builds `dist/walkie_scout.fap`.
3. `ufbt launch` installs the app and starts it. It does not refresh `dist/`.

To see the app's log, run `ufbt cli` and type `log`. The app's lines have the tag `WalkieScout`.

If uFBT is missing, install it with `python -m pip install --upgrade ufbt`.

## How it works

### Source files

| File | Purpose |
|---|---|
| `walkie_scout.c` | Menus, screens, settings, and a 50 ms tick for squelch, scan and time limits |
| `radio.c` | The CC1101 radio chip: receive, tune, record and send |
| `audio.c` | Reads the radio pin 64,000 times a second and drives the buzzer |
| `voice.c` | Speech filter, CTCSS tone removal, gate and automatic volume |
| `tones.c` | Makes the call beep and Morse code |
| `channels.c` | Channel list and `channels.txt` reader |
| `tests/test_logic.c` | PC tests for `channels.c` and `tones.c` |

### Receiving

1. The CC1101 receives FM and outputs a stream of highs and lows on one pin.
2. `audio.c` reads that pin at 64 kHz and averages it to 16,000 samples a second.
3. `voice.c` keeps 350 to 3200 Hz, removes the CTCSS buzz, raises the treble, evens out the volume and
   silences the pauses.
4. The result plays on the buzzer. The same cleaned signal goes into the recording.

### Automatic tuning

Two radios are never on exactly the same frequency. When they match, the radio pin is high about 50% of the
time. `radio_follow()` measures this every 0.3 seconds and moves the frequency until it is centred. Then it
locks, because changing the frequency during speech makes a click. The test walkie-talkie sits at -4400 Hz.
Sending uses the same correction.

### CTCSS tone removal

Many walkie-talkies send a quiet, steady tone below the voice. The chip's on/off output turns it into a
buzz. `voice_find_tone()` checks the signal against 50 standard tones, and `voice_process()` then removes
the tone found together with its overtones. The test walkie-talkie sends 69.3 Hz on CH1 and no tone on CH3.

### Auto-scan

A nearby walkie-talkie is so strong that it shows up on many channels. When the scan finds a signal,
`scan_settle()` measures all channels and picks the strongest one.

### Sending

Beeps and Morse are generated as FM tones. A recording is played back from the SD card. Each transmission
starts with 0.4 seconds of silence, so that the other radio can open its squelch.

## Resolved issues

| Problem | Cause | Fix |
|---|---|---|
| Speech hard to hear | Radios not on the same frequency (pin high 80% of the time), wide filter, hum and whistle | Speech filter, 58 kHz radio filters and automatic tuning |
| Gaps in recordings (`Overrun buffer` 12 times) | About 2970 pulses a second to save | The cleaned signal has about 1250. Of the four recordings since, one had a single overrun, at its very end |
| Scan stopped on the wrong channel | A nearby radio opens the squelch on many channels | All channels are compared first |
| A click every 0.3 s | The tuning jumped between two steps | The tuning now locks |
| Buzz in the pauses on CH1 | The walkie-talkie's 69.3 Hz CTCSS tone | Tone removal, and a gate for the pauses |
| A new recording erased the last one | Only one file was used | Earlier recordings are moved to their own folder |

## Test results

### Verified

On the Flipper, with a 16-channel UHF walkie-talkie:

- Opening and closing the radio screens five times left the same free memory.
- Tuning held -4400 Hz for 10 seconds of speech on CH3 without a jump.
- Recordings after the tuning fix, on CH1 (8 s) and CH3 (9 s), had no jumps and no overruns in the log.
- The 69.3 Hz tone on CH1 was found, and the search took 31 ms.
- An earlier recording was moved to its folder with its size unchanged.

On the PC, with a Python copy of the tone removal and the gate: the level in the CH1 pauses fell
from 0.36 to 0.01, and speech went from 0.617 to 0.593.

### Not verified yet

- Any radio receiving the Flipper. Nothing has been sent since sending began to use the tuning correction.
- The tone removal and gate by ear on the Flipper, and a full recording made with them. The gate could cut
  off quiet speech.
- The automatic tuning with a different walkie-talkie.
- Deleting an empty recording.
- Auto-scan on CH8 and CH14. They seemed to match, but the log shows no stop on either.
- `voice.c` and `audio.c` have no PC tests. `tests/test_logic.c` passed earlier but was not run again on the
  latest version. The code it covers has not changed since.

## Troubleshooting

| Problem | Try this |
|---|---|
| Speech suddenly sounds bad | Set Sound to Clear and Filter to Narrow |
| No sound at all | In Listen, press OK in case it is muted. Then lower the squelch with Down |
| Quiet words are cut off | Talk closer to the walkie-talkie. If it stays, lower `GATE_CLOSED` and `GATE_OPEN` in `voice.c` |
| Replay stutters | The SD card may be slow. Look for `Storage is slow` in the log |
| `ufbt launch` cannot connect | Close qFlipper and check the USB cable |
| The Flipper reports an API mismatch | The SDK and the firmware versions differ. Get the SDK that matches the Flipper's firmware, then build again |
