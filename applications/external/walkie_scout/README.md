<p align="center">
  <img src="docs/images/banner.svg" alt="Walkie Scout: FM walkie-talkie scanner for Flipper Zero" width="100%">
</p>

<h1 align="center">Walkie Scout</h1>

<p align="center">
  <b>Turn your Flipper Zero into a walkie-talkie scanner, receiver and recorder.</b><br>
  It finds the channel in use, tunes itself to the voice, and saves what it hears. No extra hardware.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Flipper%20Zero-app-FF8200?logo=flipper&logoColor=white" alt="Flipper Zero app">
  <img src="https://img.shields.io/badge/category-Sub--GHz-FF8200" alt="Category: Sub-GHz">
  <img src="https://img.shields.io/badge/version-1.0-FF8200" alt="Version 1.0">
  <img src="https://img.shields.io/badge/language-C-444444" alt="Language: C">
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-444444" alt="License: GPL-3.0"></a>
  <a href="https://github.com/CyberDemon73/flipperzero-walkie-scout/stargazers"><img src="https://img.shields.io/github/stars/CyberDemon73/flipperzero-walkie-scout?color=444444" alt="GitHub stars"></a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Momentum-tested%20on%20device-2EA44F" alt="Momentum: tested on device">
  <img src="https://img.shields.io/badge/Unleashed-API%20match-0969DA" alt="Unleashed: API match">
  <img src="https://img.shields.io/badge/RogueMaster-API%20match-0969DA" alt="RogueMaster: API match">
  <img src="https://img.shields.io/badge/Official-API%20match-0969DA" alt="Official firmware: API match">
</p>

<p align="center">
  <a href="#quick-start">Quick start</a> ·
  <a href="#features">Features</a> ·
  <a href="#screens">Screens</a> ·
  <a href="#firmware-support">Firmware</a> ·
  <a href="#channels">Channels</a> ·
  <a href="#how-it-works">How it works</a> ·
  <a href="#faq">FAQ</a> ·
  <a href="docs/GUIDE.md">Full guide</a>
</p>

<p align="center">
  <img src="docs/images/demo.gif" alt="Demo: auto-scan finds a voice on CH7, then the app records it" width="544">
</p>

<p align="center"><sub>Demo and screens are drawn on a PC with the Flipper's own fonts and the app's layout. Signal values are examples.</sub></p>

## Why Walkie Scout?

The Flipper's radio chip was made for remote controls, not for voices. It has no audio output, only a pin that
says **on** or **off**. Play that directly and you get hum, whistle and noise.

Walkie Scout puts a small speech processor in between:

- **It tunes itself.** Two radios never sit on exactly the same frequency. The app measures the error while you
  talk, corrects it, then locks.
- **It removes the buzz.** Many walkie-talkies send a hidden CTCSS tone under the voice. The app checks for 50
  standard tones and cuts out the one it finds.
- **It picks the right channel.** A nearby radio shows up on many channels at once. Auto-scan compares them all
  and stops on the strongest.
- **It keeps the recording.** Signals are saved as normal `.sub` files on the SD card, and a new one never
  overwrites the last.

## Features

| | Feature | What you get | Status |
|:-:|---|---|:-:|
| <img src="docs/images/icons/listen.svg" alt="" width="40"> | **Listen** | Live speech on the built-in buzzer, with signal bar, squelch and mute | ✅ |
| <img src="docs/images/icons/scan.svg" alt="" width="40"> | **Auto-scan** | Steps through every channel and stops on the strongest signal | ✅ |
| <img src="docs/images/icons/record.svg" alt="" width="40"> | **Record** | Up to 20 seconds per recording, earlier ones are kept | ✅ |
| <img src="docs/images/icons/tune.svg" alt="" width="40"> | **Automatic tuning** | Finds the other radio's exact frequency and remembers it | ✅ |
| <img src="docs/images/icons/clean.svg" alt="" width="40"> | **Voice clean-up** | Speech filter, CTCSS tone removal, noise gate and automatic volume | 🧪 |
| <img src="docs/images/icons/channels.svg" alt="" width="40"> | **Your own channels** | Add up to 29 from a text file on the SD card | 🧪 |
| <img src="docs/images/icons/beep.svg" alt="" width="40"> | **Call beep** | Sends a two-tone ring on 434 MHz | 🔬 |
| <img src="docs/images/icons/morse.svg" alt="" width="40"> | **Text as Morse** | Type a message, send it at 10 to 20 words per minute | 🔬 |
| <img src="docs/images/icons/replay.svg" alt="" width="40"> | **Replay** | Sends your latest recording on 434 MHz | 🔬 |

- ✅ **Tested:** works on a real Flipper Zero with a 16-channel UHF walkie-talkie
- 🧪 **In testing:** built in, still being checked on the device
- 🔬 **Experimental:** the Flipper transmits, but no other radio has been confirmed to receive it yet

## Screens

<table>
  <tr>
    <td align="center"><img src="docs/images/screens/menu.png" alt="Main menu" width="210"><br><b>Main menu</b></td>
    <td align="center"><img src="docs/images/screens/listen.png" alt="Listen screen receiving on CH1" width="210"><br><b>Listen</b></td>
    <td align="center"><img src="docs/images/screens/scan.png" alt="Auto-scan screen on CH7" width="210"><br><b>Auto-scan</b></td>
    <td align="center"><img src="docs/images/screens/record.png" alt="Record screen, 8 of 20 seconds" width="210"><br><b>Record</b></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/images/screens/send-menu.png" alt="Send menu" width="210"><br><b>Send menu</b></td>
    <td align="center"><img src="docs/images/screens/send-ready.png" alt="Ready to send on S1" width="210"><br><b>Ready to send</b></td>
    <td align="center"><img src="docs/images/screens/sending.png" alt="Sending on S1" width="210"><br><b>Sending</b></td>
    <td align="center"><img src="docs/images/screens/settings.png" alt="Settings" width="210"><br><b>Settings</b></td>
  </tr>
</table>

## Quick start

You need a Flipper Zero with an SD card, a USB cable, and Python and Git on the PC. Close qFlipper first,
because it blocks the connection.

**1. Get the build tool and the code**

```sh
python -m pip install --upgrade ufbt
git clone https://github.com/CyberDemon73/flipperzero-walkie-scout.git
cd flipperzero-walkie-scout
```

**2. Get the SDK for your firmware** (pick one line)

```sh
# Momentum
ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release

# Unleashed
ufbt update --index-url=https://up.unleashedflip.com/directory.json --channel=release

# Official
ufbt update --index-url=https://update.flipperzero.one/firmware/directory.json --channel=release
```

**3. Build, install and start**

```sh
ufbt launch
```

The app is then under **Apps > Sub-GHz > Walkie Scout**.

**4. Try it.** Open **Auto-scan**, hold the talk button on a walkie-talkie about 2 m away, and speak. The LED
turns green when the Flipper hears you. Give it a second or two to tune in.

### Controls

| Button | On the radio screen |
|---|---|
| Left / Right | Change channel |
| Up / Down | Raise or lower the squelch |
| OK | Mute, skip, record or send, depending on the screen |
| Back | Stop, or leave |

The LED is green while receiving and red while sending.

## Firmware support

| Firmware | Checked release | API | Result |
|---|---|:-:|---|
| **Momentum** | `mntm-012` | 87.1 | ✅ Built and tested on a Flipper Zero |
| **Unleashed** | `unlshd-098` | 88.39 | 🔎 API match, not run yet |
| **RogueMaster** | `RM1230-0208` | 88.45 | 🔎 API match, not run yet |
| **Official** | `1.5.1` | 88.2 | 🔎 API match, not run yet |

**API match** means that all 139 firmware functions and variables the app uses exist in that release, with the
same signatures. A `.fap` is made for one main API number (87 or 88), so build it with the SDK of your own
firmware. Running it on one of these? Please [share the result](https://github.com/CyberDemon73/flipperzero-walkie-scout/issues).

### For firmware and app pack maintainers

You are welcome to include Walkie Scout in your firmware or app pack.

| Item | Details |
|---|---|
| App ID | `walkie_scout` |
| Category | `Sub-GHz` |
| Size | One `.fap` of about 36 KB, 4 KB stack |
| Dependencies | None. No external libraries, no extra modules |
| Source layout | `application.fam` in the root of the repo, so it works as a submodule or subtree |
| Files on the SD card | `apps_data/walkie_scout/` and `subghz/walkie_scout*` |
| Sending | Limited in the app to 434.04 to 434.79 MHz, with a busy check and a 50 second limit |
| Changelog | [docs/changelog.md](docs/changelog.md) |
| License | GPL-3.0 |

To build it inside a firmware tree, put the repo in `applications_user/walkie_scout` and run
`./fbt fap_walkie_scout`.

## Channels

| Channels | Frequencies | Use |
|---|---|---|
| CH1 to CH15 | 450.225 to 463.525 MHz | Listen |
| S1 to S4 | 434.100, 434.300, 434.500 and 434.700 MHz | Listen and send |
| Custom | Up to 29 of your own | Listen. Those inside 434.04 to 434.79 MHz can also send |

CH1 to CH15 are the factory channels of a common 16-channel UHF walkie-talkie. If yours uses others, add them
to `apps_data/walkie_scout/channels.txt` on the SD card, one `NAME,MHZ` per line, and restart the app.

<details>
<summary><b>Copy and paste: PMR446 (Europe), 16 channels</b></summary>

```text
PMR1,446.00625
PMR2,446.01875
PMR3,446.03125
PMR4,446.04375
PMR5,446.05625
PMR6,446.06875
PMR7,446.08125
PMR8,446.09375
PMR9,446.10625
PMR10,446.11875
PMR11,446.13125
PMR12,446.14375
PMR13,446.15625
PMR14,446.16875
PMR15,446.18125
PMR16,446.19375
```

</details>

<details>
<summary><b>Copy and paste: FRS / GMRS (North America), channels 1-7 and 15-22</b></summary>

```text
FRS1,462.5625
FRS2,462.5875
FRS3,462.6125
FRS4,462.6375
FRS5,462.6625
FRS6,462.6875
FRS7,462.7125
FRS15,462.5500
FRS16,462.5750
FRS17,462.6000
FRS18,462.6250
FRS19,462.6500
FRS20,462.6750
FRS21,462.7000
FRS22,462.7250
```

Channels 8 to 14 are near 467 MHz, above the radio chip's rated 464 MHz.

</details>

Both lists together are more than the 29 free places, so choose the one you need.

## Sending to another radio

1. Set the other radio to **434.100 MHz**, FM, with no CTCSS or DCS tone.
2. On the Flipper, open **Send > Call beep** and choose **S1**.
3. Press **OK**.

A radio without a keypad must be programmed to that frequency once. The
[full guide](docs/GUIDE.md#sending-to-a-walkie-talkie) has the steps. Radio rules differ by country, so check
yours before you listen or send.

## How it works

```mermaid
flowchart LR
    A[CC1101 radio chip] -->|on/off signal| B[Read at 64 kHz]
    B --> C[Speech filter]
    C --> D[CTCSS tone removal]
    D --> E[Gate and volume]
    E --> F[Buzzer]
    E --> G[SD card recording]
    B -.->|balance| H[Automatic tuning]
    H -.-> A
```

When two radios match, the chip's pin is **on** about half of the time. If it is not, the frequency is off.
The app uses that balance to steer the tuning, with no extra parts.

| File | Purpose |
|---|---|
| [`walkie_scout.c`](walkie_scout.c) | Menus, screens and settings |
| [`radio.c`](radio.c) | Radio chip: receive, tune, record and send |
| [`audio.c`](audio.c) | Reads the radio pin and drives the buzzer |
| [`voice.c`](voice.c) | Speech filter, tone removal, gate and volume |
| [`tones.c`](tones.c) | Call beep and Morse code |
| [`channels.c`](channels.c) | Channel list and `channels.txt` reader |
| [`tests/`](tests) | PC tests for channels and tones |

## FAQ

<details>
<summary><b>Do I need an external antenna or module?</b></summary>

No. Walkie Scout uses the radio, buzzer and SD card that are already in the Flipper Zero.
</details>

<details>
<summary><b>Can I talk through the Flipper?</b></summary>

No. The Flipper Zero has no microphone. It can send call beeps, Morse code and recordings.
</details>

<details>
<summary><b>Why does the voice sound rough?</b></summary>

The radio chip gives only an on/off signal, and the buzzer is not a real speaker. The app makes speech
understandable, but it will not sound like a real walkie-talkie. Keep **Sound** on Clear and **Filter** on
Narrow for the best result.
</details>

<details>
<summary><b>Can it hear digital or encrypted radios?</b></summary>

No. It receives plain FM voice only, not DMR, dPMR, P25 or encrypted radios.
</details>

<details>
<summary><b>Why is channel 16 missing?</b></summary>

It is 469.950 MHz, above the radio chip's rated 464 MHz.
</details>

## Help wanted

Walkie Scout is young, and testing is the best help you can give:

- [ ] Hear the Flipper's **Call beep** on another radio at 434.100 MHz
- [ ] Run the app on Unleashed, RogueMaster or official firmware
- [ ] Try it with other walkie-talkies, PMR446 or FRS radios
- [ ] Take screenshots on a real device with qFlipper
- [ ] Add PC tests for `voice.c` and `audio.c`

Found a bug or have an idea? [Open an issue](https://github.com/CyberDemon73/flipperzero-walkie-scout/issues).
Pull requests are welcome. Please keep the send limits as they are.

If Walkie Scout is useful to you, a ⭐ helps others find it.

## Documentation

- [Full guide](docs/GUIDE.md): every button, setting and message, test results and troubleshooting
- [Changelog](docs/changelog.md)
- [Developer notes](CLAUDE.md): project rules, status and test plan

## License

Walkie Scout is free software under the [GNU General Public License v3.0](LICENSE).

<sub>Community project, not affiliated with or endorsed by Flipper Devices Inc.</sub>
