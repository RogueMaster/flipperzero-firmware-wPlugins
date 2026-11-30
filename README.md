# Flipper D-STAR Hotspot

![D-STAR Hotspot](docs/banner.png)

Turn a Flipper Zero into a **D-STAR hotspot**. The Flipper's own sub-GHz radio sends and
receives D-STAR voice on 70 cm, and its USB port speaks the same MMDVM protocol as a
commercial hotspot board. Plug it into a Linux PC, or a Raspberry Pi running Pi-Star, and
reach D-STAR reflectors from your handheld.

With nothing plugged in it's a **D-STAR monitor**: it shows who is talking on a frequency.

https://github.com/user-attachments/assets/dd5bc1a2-36dc-4b52-8910-442c1e37cf53

> **Status: an experiment that works**, tested with one Flipper and one radio (a Kenwood
> TH-D75).
> - **Works on air** on Unleashed firmware with a Linux PC: the radio and the Flipper decode
>   each other, the echo test plays back, and XRF and XLX reflectors link.
> - **Pi-Star 4.3.7** works on an emulated Raspberry Pi. A real Pi, WPSD, Icom radios and
>   REF reflectors are untested.
> - **Official firmware 1.5.1** installs and transmits on 434.000. Receiving there has not
>   been retested since a receiver fix.
> - **Known problems:** about 1 key-up in 8 loses its header (the voice still comes
>   through), and the Flipper froze once during rapid settings changes.
>
> How each part was tested: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

| Setup wizard | 1. Frequency | 2. Key your radio |
|---|---|---|
| ![wizard](app/catalog/wizard-1-welcome.png) | ![frequency](app/catalog/wizard-2-frequency.png) | ![key your radio](app/catalog/wizard-3-key-radio.png) |
| **3. Test transmit** | **All set** | **Monitor / status** |
| ![test](app/catalog/wizard-4-test.png) | ![done](app/catalog/wizard-5-done.png) | ![status](app/catalog/status.png) |

## You need

- **A Flipper Zero.** Official firmware transmits only where your region allows (in the
  US, 433.05–434.79 MHz inside 70 cm).
- **An amateur radio licence.** The hotspot transmits under your callsign.
- **A D-STAR radio.** Tested with a Kenwood TH-D75; Icom radios should work but are untried.
- **For reflectors:** a Linux PC with podman or docker, or a Raspberry Pi with Pi-Star.

## Quick start

### 1. Install the app

The app isn't in the Flipper app catalog yet. Build it with
[ufbt](https://pypi.org/project/ufbt/), with the Flipper on USB and qFlipper closed:

```sh
pip install ufbt
git clone https://github.com/jdmills-edu/flipper-dstar-hotspot
cd flipper-dstar-hotspot/app
ufbt update     # SDK for official firmware; for custom firmware, use that firmware's SDK
ufbt launch     # builds, installs to Apps → Sub-GHz and starts it
```

Rebuild after a firmware update: an app only loads on the firmware it was built for.

### 2. Run the setup wizard

It opens the first time you start **D-STAR Hotspot**:

1. **Pick a frequency.** The default is 434.000 MHz on official firmware, and 441.000 MHz
   where the firmware allows it. **Outside the US, check your band plan first:** in IARU Region 1, 70 cm
   ends at 440 MHz.
2. **Key your radio** for 3 seconds, in DV mode, on low power, a few metres away. The app
   corrects for the Flipper's crystal error and reads your callsign.
3. **Answer the test bursts.** The Flipper transmits and asks whether your radio showed
   `YOURCALL /FLPR`, adjusting until it does.

What each step does: [docs/SETUP.md](docs/SETUP.md).

### 3. Connect a computer

**Linux PC:**

```sh
git clone https://github.com/jdmills-edu/flipper-dstar-hotspot
cd flipper-dstar-hotspot
./flipper-hotspot YOURCALL B 441.000   # your callsign, module letter, the wizard's frequency
```

The first run builds MMDVMHost and DStarGateway in a container, which takes a few minutes.

**Pi-Star:** on the Flipper, set **Settings → USB → Pi-Star**. In Pi-Star choose
**MMDVMHost**, **Simplex Node**, modem type **MMDVM / MMDVM_HS / Teensy / ZUM (USB)**, and
turn on **D-Star Mode**.

Full steps, WPSD, Windows, macOS, and what the script contacts on the internet:
[docs/SETUP.md](docs/SETUP.md).

### 4. Arm the transmitter

On the status screen, **hold OK** until it shows `TX ARMED`. A short press opens Settings.

The transmitter is off every time the app starts, so arm again after each launch. While
armed, the Flipper transmits whatever the host sends: reflector traffic, announcements,
and Pi-Star's hourly time. You are the control operator, so stay with it.

### 5. Set up your radio

Add the hotspot as a simplex repeater on the Flipper's frequency:

- **RPT1:** your callsign with **B** as the 8th character (`N0CALL B`)
- **RPT2:** your callsign with **G** as the 8th character (`N0CALL G`)

Pad shorter callsigns with spaces so the letter lands in the 8th place.

Then use DR mode with FROM = the hotspot and TO = CQCQCQ. Step-by-step for each radio:
[docs/RADIOS.md](docs/RADIOS.md).

## Reflectors

In DR mode with FROM = the hotspot, set TO to one of these and tap PTT:

| TO | Does |
|---|---|
| `       E` (Echo Test) | Records you and plays it back. Nothing goes to the internet |
| `       I` (Reflector Info) | Says what the hotspot is linked to |
| `XRF054CL`, `DCS001CL`, `XLX485CL`… | Links to reflector 054 C, and so on. The **L** means "link" |
| `       U` (Unlink) | Unlinks |

Then set TO back to **CQCQCQ** to talk.

- **XRF, DCS and XLX** reflectors are open to anyone. **REF** reflectors need a
  [registered callsign](https://regist.dstargateway.org/instructions/) with terminal entries
  added; without them the reflector refuses the link
  ([docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md)).
- `./flipper-hotspot` never links on its own. On Pi-Star, check for a startup reflector.
- The hotspot is **simplex**: it can't hear you while it's sending you a busy reflector.
  To unlink or switch, key up in the gap after someone finishes.

## Frequencies

Choose a clear simplex channel your band plan allows for hotspots, and listen first.

- **US:** 441.000 MHz is a common hotspot channel. Official firmware only transmits on
  433.05–434.79 MHz, so the app defaults to 434.000 there.
- **IARU Region 1:** 70 cm is 430–440 MHz, so 441.000 is out of band.
- **Custom firmware** may transmit anywhere in 420–450 MHz, including places your licence
  doesn't allow. Staying legal is on you.
- **Everywhere:** stay clear of 433.92 MHz, where key fobs and weather sensors live.

Band plans, identification and the CW ID: [docs/FREQUENCIES.md](docs/FREQUENCIES.md).

## Safety

- Transmit is **off at every launch**. The host can transmit only after you hold OK to
  arm. The wizard's test bursts are the only other transmissions, and each one starts
  with you pressing OK.
- Transmit is refused outside 420–450 MHz and wherever the firmware's region forbids it.
- Power is 10 mW by default. The signal is not textbook D-STAR and has no extra
  filtering: it's an experiment for your own shack, not a repeater.
- Keep high-power radios a few metres away. The Flipper's receiver overloads easily and
  warns you with "Signal too strong!".

More detail: [docs/FREQUENCIES.md](docs/FREQUENCIES.md#safety).

## Troubleshooting

| Symptom | Fix |
|---|---|
| Your radio stays silent during the test | Rerun the wizard from Settings → Setup wizard |
| Your radio shows green bars but no callsign | It's too close. Move a few metres away |
| It worked, then stopped decoding | The crystal drifts as it warms. Rerun the wizard's test step |
| "Signal too strong!" | Move your radio a few metres away or use low power |
| "Listen only on this freq" | Your firmware won't transmit there. Pick an allowed frequency |

Everything else: [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md).

## Credits

D-STAR coding written from the JARL D-STAR standard. The host side uses
[MMDVMHost](https://github.com/g4klx/MMDVMHost) (G4KLX) and
[DStarGateway](https://github.com/F4FXL/DStarGateway) (F4FXL), both GPL, fetched and built
locally rather than bundled. How it works inside:
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md). What's planned: [docs/ROADMAP.md](docs/ROADMAP.md).

Flipper Zero is a trademark of Flipper Devices Inc.; Kenwood, Icom, Raspberry Pi, Pi-Star and
WPSD belong to their owners. This project is not affiliated with any of them. The banner
image was generated with an AI image model; the video's device drawings are original.

## Licence

Copyright © 2026 jdmills-edu. GPL-3.0 (see [LICENSE](LICENSE)).
