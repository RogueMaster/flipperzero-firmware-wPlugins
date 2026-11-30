# Flipper D-STAR Hotspot

![D-STAR Hotspot](docs/banner.png)

Turn a Flipper Zero into a **D-STAR hotspot**. The Flipper's own sub-GHz radio (the CC1101)
sends and receives D-STAR digital voice on 70 cm, and its USB port speaks the same MMDVM
protocol as a commercial hotspot board. Plug it into a Raspberry Pi running Pi-Star or WPSD,
or into a Linux PC, and you can reach D-STAR reflectors worldwide from your handheld.

With nothing plugged in it's a **D-STAR monitor**: it shows who is talking on a frequency.

https://github.com/user-attachments/assets/dd5bc1a2-36dc-4b52-8910-442c1e37cf53

> **Status:** an experiment that works, tested with one Flipper and one radio (a Kenwood
> TH-D75) on Unleashed firmware.
> - **Works on air:** the radio decodes the Flipper; MMDVMHost reads the radio through the
>   Flipper at 0.0-0.1% bit errors; the BER reply and the gateway's echo test come back; XRF
>   and XLX reflectors link from the radio; the setup wizard and the CW ID.
> - **Pi-Star 4.3.7:** tested on an emulated Raspberry Pi 3 (receive, the BER reply, echo),
>   not yet on a real Pi. **WPSD:** not tested.
> - **Official firmware 1.5.1:** installs, defaults to 434.000 and transmits there (the
>   TH-D75 decoded it). Receiving at 434 lost most headers in that test; a receiver fix
>   for lost headers went in afterwards and has not been retested on official firmware.
> - **Not tested:** Icom radios, REF reflectors, Windows, a real Raspberry Pi.
> - **Known problems:** the Flipper froze once during rapid settings changes and needed a
>   reboot (cause not found yet), and in the last test 1 key-up in 8 lost its header (the
>   voice still comes through; MMDVMHost shows it as a "late entry").
>
> See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md) for how each part was tested.

| Setup wizard | 1. Frequency | 2. Key your radio |
|---|---|---|
| ![wizard](app/catalog/wizard-1-welcome.png) | ![frequency](app/catalog/wizard-2-frequency.png) | ![key your radio](app/catalog/wizard-3-key-radio.png) |
| **3. Test transmit** | **All set** | **Monitor / status** |
| ![test](app/catalog/wizard-4-test.png) | ![done](app/catalog/wizard-5-done.png) | ![status](app/catalog/status.png) |

## You need

- A Flipper Zero. On official firmware, transmitting is limited to the bands your region
  allows (in the US, 433.05–434.79 MHz inside 70 cm; see [Frequencies](#frequencies)).
  The app never transmits where the firmware says no.
- An amateur radio licence. The hotspot transmits under your callsign.
- A D-STAR radio. Tested with a Kenwood TH-D75; Icom radios (ID-52, ID-50, IC-705,
  IC-9700…) should work the same way but haven't been tried.
- For internet linking: a Raspberry Pi with Pi-Star or WPSD, or a Linux PC with podman or docker. Windows
  may work through WSL 2 (untested); macOS isn't supported yet. See
  [Connect a computer](#2-connect-a-computer).

## Quick start

### 1. Install the app and run the setup wizard

The app isn't in the Flipper app catalog yet, so build it and copy it over with
[ufbt](https://pypi.org/project/ufbt/) (Flipper connected by USB, qFlipper closed):

```sh
pip install ufbt
git clone https://github.com/jdmills-edu/flipper-dstar-hotspot
cd flipper-dstar-hotspot/app
ufbt update     # the SDK for official firmware; for a custom firmware, point ufbt at that firmware's SDK
ufbt launch     # builds, installs to Apps → Sub-GHz and starts it
```

An app only loads on the firmware version it was built for, so rebuild after a firmware
update. The first time you open **D-STAR Hotspot**, a short wizard:

1. **A frequency.** It starts on one your firmware allows (434.000 MHz on official
   firmware; 441.000 MHz, a common US hotspot channel, where the firmware allows it) and
   warns you when a frequency is receive-only. **Outside the US, check your band plan
   first:** in IARU Region 1 the 70 cm band ends at 440 MHz, so 441.000 is not yours to
   use. See [Frequencies](#frequencies).
2. **Key your radio.** Every Flipper's crystal is a little off: the first one tested was about
   6 kHz high at 441 MHz. FM radios don't mind, but D-STAR does. Put your radio in **DV mode**
   on the same frequency, on **low power**, a few metres away, and key it for 3 seconds. The
   app measures the offset and corrects itself, then asks you to key once more to confirm.
   It also reads **your callsign** from your radio's transmission and asks you to confirm it
   (or type a different one on the Flipper keyboard).
3. **A test, with fine-tuning.** Keep your radio in DV, still a few metres away (right next to
   the Flipper it shows green bars but can't decode). The Flipper sends your callsign for 3
   seconds and asks whether your radio showed `YOURCALL /FLPR`. D-STAR radios only decode the
   Flipper within about a kilohertz of the right spot, finer than the calibration can measure,
   so after each answer it tries a nearby offset (the radio shows which, e.g. "Flipper test
   +794Hz"): 0.8 kHz steps out to ±2.4 kHz, then the 0.4 kHz points in between. It settles in
   the middle of the offsets your radio decoded. Usually a few bursts.

You can rerun the wizard any time from **Settings → Setup wizard**.

### 2. Connect a computer

**Linux PC** (any distro with git, python3, curl, and podman or docker):

```sh
git clone https://github.com/jdmills-edu/flipper-dstar-hotspot
cd flipper-dstar-hotspot
./flipper-hotspot YOURCALL B 441.000   # your callsign, module letter, the Flipper's frequency
```

Use **your own callsign**, and the **frequency the Flipper's wizard chose** (434.000 on
official firmware). The frequency you give here overrides the Flipper's while the host is
connected, so if the firmware can't transmit there the Flipper says "Listen only".

The first run fetches and builds MMDVMHost and DStarGateway in a container (a few minutes).
It uses podman if you have it, otherwise docker (`CONTAINER=docker ./flipper-hotspot …` picks
docker). With podman, your user needs access to `/dev/ttyACM*` (usually the `dialout` group);
with docker, the container runs as your user with the serial port's group added. The script
checks the Flipper's hotspot port is answering before it starts, and relaunches the app once if
it isn't. Either USB setting on the Flipper works here ("PC", the default, or "Pi-Star").
Ctrl-C stops it; so does `podman stop flipper-hotspot` from another terminal.

What it contacts on the internet, so nothing surprises you: GitHub (MMDVMHost and
DStarGateway source, built on your PC), the container registry (a Fedora base image),
`www.pistar.uk` (reflector host lists, at each start), the XLX host list, and the D-Plus
(REF) server, where the gateway logs in with your callsign at each start. It links to a
reflector only when you ask from your radio.

**Pi-Star / WPSD:** first, on the Flipper, set **Settings → USB → Pi-Star**. Pi-Star and WPSD
look for a USB modem at `/dev/ttyACM0`. With the default "PC" setting the Flipper shows up as
two serial ports and the first is its command line, so with "Pi-Star" it shows up as one port:
the hotspot. Then plug it into the Pi and, in Pi-Star's **Configuration** page:

1. Controller Software **MMDVMHost**, Controller Mode **Simplex Node**.
2. Node Callsign: yours. Radio Frequency: the one the Flipper shows. The Flipper follows
   the frequency Pi-Star sends it, so if the two differ, Pi-Star's wins.
3. Radio/Modem Type: **MMDVM / MMDVM_HS / Teensy / ZUM (USB)**. Apply Changes.
4. Turn on **D-Star Mode** and Apply Changes again. Set RPT1 (the module, B by default) to match
   your radio's hotspot entry.
5. Optional: Pi-Star announces the time on the hour ("Time Announce" in the D-Star section), and
   the Flipper transmits it like any other traffic. Untick it if you don't want that.

Tested with Pi-Star 4.3.7 (its own MMDVMHost, 20250925_PS4) on an emulated Raspberry Pi 3:
receive through the hotspot at BER 0.0%, the BER reply back to the radio, and the echo test.
The emulator could only pass the Flipper through as a USB serial adapter, so that test used
Pi-Star's "STM32-DVM (USB)" type; on a real Pi the Flipper is a USB modem at `/dev/ttyACM0`,
which is what the ZUM (USB) type opens.
WPSD uses the same MMDVMHost and the same modem choice; it isn't tested yet. WPSD also has
a "Modem Port" box, so with the "PC" setting you can type `/dev/ttyACM1` there instead.

**Windows** (not yet tested): the Linux steps should work inside WSL 2, once the Flipper is
handed to WSL with [usbipd-win](https://learn.microsoft.com/windows/wsl/connect-usb). Start the
D-STAR Hotspot app on the Flipper first, then in Windows run `usbipd list` to find its bus ID,
`usbipd bind --busid <id>` once (as administrator), and
`usbipd attach --wsl --busid <id> --auto-attach`. Auto-attach matters: the Flipper reconnects
over USB whenever the app starts or exits. Then install git and podman or docker in WSL and
follow the Linux steps.

**macOS:** not supported yet. Podman and Docker Desktop on a Mac run containers inside a Linux
virtual machine that can't see the Mac's USB serial ports (`/dev/cu.usbmodem…`), so MMDVMHost
can't reach the Flipper. A serial-over-TCP bridge would get around that (see
[docs/ROADMAP.md](docs/ROADMAP.md)). For now, use a Raspberry Pi with Pi-Star or WPSD.

### 3. Arm the transmitter

On the Flipper's status screen, **hold OK** until it shows `TX ARMED`. The transmitter is off
every time the app starts, and it disarms when you exit. Start the app before the host
software, and arm again after every launch.

While armed, the Flipper transmits whatever the host sends it: reflector traffic, the
gateway's announcements, and on Pi-Star the hourly time announcement. You are the control
operator of that transmitter: stay with it while it's armed.

(Settings are behind a short press of OK on the status screen.)

### 4. Set up your radio

Add the hotspot as a repeater: RPT1 = your callsign with **B** as the 8th character, RPT2 =
your callsign with **G** as the 8th character (pad with spaces: `N0CALL B` for a 6-character
call, `K1AB   B` for a 4-character one), the Flipper's frequency, simplex. Then use DR mode with FROM = the hotspot and TO = CQCQCQ.
Step-by-step for each radio: [docs/RADIOS.md](docs/RADIOS.md).

## Reflectors

From your radio in DR mode (FROM = hotspot), set TO to one of these and tap PTT:

| TO | Does |
|---|---|
| `       E` (Echo Test) | Records you and plays it back. Stays local: nothing goes to the internet |
| `       I` (Reflector Info) | Says what the hotspot is linked to |
| `XRF054CL`, `DCS001CL`, `XLX485CL`… | Link to reflector 054 C (and so on). The **L** in the 8th character means "link" |
| `       U` (Unlink) | Unlink |

Then set TO back to **CQCQCQ** (Use Reflector) to talk. With `./flipper-hotspot` the gateway
never links on its own; on Pi-Star and WPSD, their own gateway settings decide (check for a
startup reflector).

- **XRF, DCS and XLX** reflectors are open to anyone.
- **REF** reflectors need your callsign registered on the D-STAR network
  ([registration](https://regist.dstargateway.org/instructions/)). Unregistered callsigns
  get read-only access, which the gateway reports as "busy".
- The hotspot is **simplex**: while it's sending a busy reflector to you, it can't hear you.
  To unlink or switch, key up in the gap after someone finishes.

## Troubleshooting

| Symptom | Fix |
|---|---|
| Your radio stays silent for the test, or only buzzes in FM | Rerun the wizard (Settings → Setup wizard): calibrate, then let the test step search |
| During the test your radio shows only green bars, no callsign | It's too close and overloaded. Move a few metres away (another room is fine) and send the test again |
| It worked, then stopped decoding after a while | The Flipper's crystal drifts as it warms up: rerun the wizard's test step |
| The Flipper flashes red, beeps, buzzes and shows "Signal too strong!" | Your radio is overloading its receiver: nothing decodes. Move it a few metres away (distance matters more than power) or use low power |
| The Flipper hears nothing from your radio | Same frequency? Radio in **DV** (not FM)? Too close at high power overloads the Flipper: use low power and a few metres |
| Pi-Star/WPSD: "Unable to read the firmware version" | Set the Flipper's **Settings → USB** to **Pi-Star**, then restart MMDVMHost (or reboot the Pi) |
| USB is on "Pi-Star" and you need the Flipper's command line (qFlipper, updates) | Exit the app, or set USB back to PC. Without touching it: send `FLIPPER-CLI` + Enter on its serial port, e.g. `printf 'FLIPPER-CLI\r' > /dev/ttyACM0` |
| MMDVMHost: "Unable to read the firmware version" | Exit and restart the app on the Flipper (`./flipper-hotspot` does this for you once) |
| REF reflector says "busy" | Your callsign isn't registered for REF; use XRF/DCS/XLX or register |
| Can't unlink a busy reflector | Key up in the gap between other people's transmissions |
| "Listen only on this freq" | Your firmware won't transmit there. Pick another frequency it allows. With a host connected the host's frequency wins: change it there (the frequency you gave `./flipper-hotspot`, or Pi-Star's Radio Frequency) |
| `./flipper-hotspot` says "Still no answer" | Start the app on the Flipper, close qFlipper, and check your user can open the serial port (`ls -l /dev/ttyACM*`; usually `sudo usermod -aG dialout $USER`, then log in again) |
| The wizard keeps saying "Key again for 3 s to check" | It isn't hearing a clean transmission. Check DV mode and the frequency, keep a few metres away, and key for a full 3 seconds. You can also skip with **>** and set the callsign and frequency in Settings |

## Frequencies

The hotspot is simplex on one 70 cm frequency. Choose a clear channel that your local band
plan allows for digital/hotspot use, and listen first.

- **US:** 441.000 MHz is a common hotspot channel. On **official firmware**, the Flipper only
  transmits on 433.05–434.79 MHz inside 70 cm. That range is legal for amateurs and sits
  outside the 431–433 and 435–438 MHz segments that Part 97 closes to repeater and auxiliary
  stations (§97.205(b), §97.201(b)). The ARRL plan lists 433–435 as auxiliary/repeater links,
  so check with your local coordinator. The app defaults to 434.000 there.
- **IARU Region 1 (Europe, Africa, Middle East):** 70 cm is 430–440 MHz, so 441.000 is out
  of band: use a frequency your national band plan gives to digital voice or hotspots.
  Avoid 433.450 (DV calling) and 433.500 (FM calling). 434.000 is used for low-power
  hotspots in the UK, and 433.95–434.05 for voice gateways.
- **Custom firmware** may let the Flipper transmit anywhere in 420–450 MHz, including
  places your licence doesn't. The app's own limit is only that range; the rest is on you.
- **Everywhere:** stay clear of 433.92 MHz, where key fobs and weather sensors live.

**Identification:** every D-STAR transmission carries callsigns in its header (a digital ID).
You still identify by voice as usual. For a CW ID as well (an 800 Hz MCW tone at 20 wpm that
FM listeners on the frequency hear), start the host with `CWID_MINUTES=10 ./flipper-hotspot …`;
the Flipper sends it only while its transmitter is armed.

## Safety

- Transmit is **off at every launch** and off again on exit. The host software can
  transmit only after you arm it by holding OK. The wizard's test bursts are the only
  other transmissions, each one started by you pressing OK (Back stops one).
- It's refused outside 420–450 MHz, closer than 3.6 kHz to a band edge, and wherever the
  firmware's region forbids it.
- A watchdog thread is there to drop the carrier if the transmitter is ever left keyed after
  its last bit. It has never had to act, and has not been made to in a test.
- The signal is not textbook D-STAR: the CC1101 sends 2-level GFSK at about 1.6 kHz
  deviation (D-STAR's GMSK is 1.2 kHz), and its output has no extra filtering beyond the
  Flipper's own. It's a 10 mW experiment for your own shack, not a repeater.
- Power is +10 dBm (10 mW) by default, adjustable down to −30 dBm.
- The Flipper's receiver overloads easily: keep high-power radios a few metres away. It warns
  you (red flashes, beeps, a buzz and "Signal too strong!") when a strong signal isn't decoding.

## Credits

D-STAR coding written from the JARL D-STAR standard. Host side:
[MMDVMHost](https://github.com/g4klx/MMDVMHost) (G4KLX) and
[DStarGateway](https://github.com/F4FXL/DStarGateway) (F4FXL), both GPL, fetched and built
locally by `host/bootstrap.sh`, not bundled. Inside: [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

Flipper Zero is a trademark of Flipper Devices Inc.; Kenwood, Icom, Raspberry Pi, Pi-Star and
WPSD belong to their owners. This project is not affiliated with any of them. The banner
image was generated with an AI image model; the video's device drawings are original.

## Licence

Copyright © 2026 jdmills-edu. GPL-3.0 (see [LICENSE](LICENSE)).
