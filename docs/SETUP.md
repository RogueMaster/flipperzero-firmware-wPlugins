# Setup in detail

The short version is in the [README](../README.md). This page has the detail for each step
and for each kind of host computer.

## The setup wizard

The wizard runs the first time you open **D-STAR Hotspot**, and again from
**Settings → Setup wizard**. It has three steps:

1. **A frequency.** It starts on one your firmware allows (434.000 MHz on official
   firmware; 441.000 MHz, a common US hotspot channel, where the firmware allows it) and
   warns you when a frequency is receive-only. **Outside the US, check your band plan
   first:** in IARU Region 1 the 70 cm band ends at 440 MHz, so 441.000 is not yours to
   use. See [FREQUENCIES.md](FREQUENCIES.md).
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

## Linux PC

Any distro with git, python3, curl, and podman or docker:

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

## Pi-Star and WPSD

First, on the Flipper, set **Settings → USB → Pi-Star**. Pi-Star and WPSD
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

## Windows

Not yet tested. The Linux steps should work inside WSL 2, once the Flipper is
handed to WSL with [usbipd-win](https://learn.microsoft.com/windows/wsl/connect-usb). Start the
D-STAR Hotspot app on the Flipper first, then in Windows run `usbipd list` to find its bus ID,
`usbipd bind --busid <id>` once (as administrator), and
`usbipd attach --wsl --busid <id> --auto-attach`. Auto-attach matters: the Flipper reconnects
over USB whenever the app starts or exits. Then install git and podman or docker in WSL and
follow the Linux steps.

## macOS

The same command as on Linux, with Docker Desktop (or podman machine) running:

```sh
./flipper-hotspot YOURCALL B 441.000
```

Containers on a Mac run inside a Linux virtual machine that can't see the Mac's USB serial
ports, so the Flipper stays on the Mac side. `host/mac/flipper_bridge.py` opens the Flipper's
hotspot port (`/dev/cu.usbmodemflip_…`) and relays it over UDP to MMDVMHost in the container,
using MMDVMHost's own UDP modem transport. The script starts and stops the bridge for you; it
needs only Python 3 (standard library) and listens on 127.0.0.1 only. If the app exits or the
Flipper is unplugged, the bridge ends and stops the container with it.

Nothing needs installing apart from Docker (or podman), git and Python 3. Tested on air with
Docker Desktop on Apple silicon (macOS 26), Unleashed firmware at 441.000 MHz and a TH-D75:
13 transmissions from the radio at BER 0.0%, links to REF001 C and REF030 C, and reflector
traffic and the BER reply heard on the radio. The launcher's relaunch-once recovery works
here too. Not yet tested on a Mac: podman machine, and the "Pi-Star" USB setting.
