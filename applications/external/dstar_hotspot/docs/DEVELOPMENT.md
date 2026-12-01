# Development notes

How the app works inside, what the hardware forces, and how each piece was verified.
For using the hotspot, see the [README](../README.md); what's planned is in [ROADMAP.md](ROADMAP.md).

## Prior art (checked 2026-11-28)

GitHub search turned up no projects for flipper + dstar/mmdvm or cc1101 + dstar/gmsk/mmdvm.
Closest:

- [yeckel/D-StarBeacon](https://github.com/yeckel/D-StarBeacon) (OK1CHP, BSD-2): ESP32 + SX1278,
  header and slow data only. No voice pass-through, no MMDVM. Tested against an IC-705.
- MMDVM_HS hats (ADF7021): the off-the-shelf answer. They were the fallback had the CC1101's deviation been too wide; it wasn't.
- CC1200/SX1255 M17 hotspots ([m17-hotspot-os](https://github.com/jancona/m17-hotspot-os)) are
  the same idea for M17.

## What the hardware forces

- **TX is GFSK only.** The datasheet gives MSK only at ≥26 kBaud, and not in async mode. GFSK is
  BT 0.5 like D-STAR, but the minimum deviation with the 26 MHz crystal is 1.587 kHz against
  D-STAR's 1.2 kHz. The TH-D75 decodes it anyway (2026-11-28).
- **Frequency must be calibrated.** The Flipper's crystal can be several kHz off at 441 MHz (this
  one: about +6 kHz). FM radios don't mind; a D-STAR demodulator does. The wizard's key-up step
  takes the median FREQEST over the user's transmission and sets `Correct`
  (`app/core/setup.c` `setup_calibrate`). FREQEST only resolves 1.587 kHz, and the TH-D75 decodes
  the Flipper in a window about 1.6–2.4 kHz wide, sometimes narrower, that drifts as the
  Flipper warms. So the test step finishes the job with the user's radio: bursts at
  0.8 kHz steps out to ±2.4 kHz, then the 0.4 kHz points between, each answered yes/no
  (`setup_tune_*`).
- **The internal radio is async only.** GDO2 drives the Flipper's antenna switch
  (`furi_hal_subghz_set_path` writes IOCFG2), so there is no bit-clock pin. The app gets
  (level, µs) runs and recovers the clock in software (`app/core/cdr.c`). Never write IOCFG2.
- **Ending.** On air, Icom ends a transmission with the end pattern 72 bits into a frame, right
  after the last voice data (seen on the off-air fixture). TX does the same.
- **Polarity.** RX hunts both polarities. TX polarity is a Flipper setting: Normal (the
  default, right for the TH-D75), Inverted, or Auto (copies the last RX). The wizard tries the
  other polarity if no offset decodes. MMDVMHost's RX/TX invert flags are ignored, because Pi-Star
  defaults to TXInvert=1 for hats.

## Layout

- `app/core/`: portable C, shared by the app and the host tests. It lives inside `app/`
  because the Flipper app catalog builds from that folder alone.
  - `dstar.c`: CRC, header FEC/Viterbi, interleave and scrambler, written from the JARL spec and
    following the same author's separate D-STAR decoder (a clean-room implementation in Swift,
    referred to below as "the reference decoder").
  - `dstar_rx.c`: hunt, header, stream, late entry, end and lost.
  - `dstar_tx.c`: item queue and bit pump, silence fill, Icom-style end.
  - `cdr.c`: clock recovery, with duty-cycle compensation measured on the preamble.
  - `mmdvm.c`: the modem side of the MMDVM protocol.
  - `setup.c`: first-run logic (calibration, default frequency per firmware band, callsign
    check, the fine-tune search).
  - `cw.c`: MCW CW ID (800 Hz tone keyed on the FSK carrier, 20 wpm).
- `app/`: the FAP. Radio (`radio.c`), USB (`usb_link.c`: two CDC ports with the CLI on the first, or
  one port for Pi-Star/WPSD), UI and modem thread.
- `host/`:
  - `make test`: unit tests.
  - `sim/fixture_rx`: off-air fixture through a simulated CC1101 slicer.
  - `sim/gfsk_tx`: our TX as a CC1101-GFSK discriminator signal.
  - `sim/vmodem`: the core on a pty for real MMDVMHost.
  - `sim/runs_rx`: replays a run capture from the app's debug build (`DS_RUNCAP`).
  - `mmdvmhost/`: the container and launch scripts (`run-hotspot.sh` with the gateway,
    `run-flipper.sh` MMDVMHost alone).
- `tools/fzscreen.py`: grab the Flipper's screen over RPC (512x256, LCD colours), optionally after
  short key presses. It never sends a long press, so it can't arm TX.
- `ref/` (gitignored): MMDVMHost and DStarGateway sources (GPL), fetched by `host/bootstrap.sh`.
- `host/mac/flipper_bridge.py`: on macOS, the container VM can't see USB serial ports, so this
  owns `/dev/cu.usbmodemflip_*` on the Mac (find, GET_VERSION probe, relaunch once) and relays
  it to MMDVMHost's `Protocol=udp` modem on 127.0.0.1:3334; the container reaches it as
  `flipper-modem` (`--add-host flipper-modem:host-gateway`). Standard library only.
- `flipper-hotspot`, `host/bootstrap.sh`: the one-command Linux and macOS host. `host/container.sh`
  picks podman or docker for both.

## Verified on the host (simulation, no hardware)

| Test | Result |
|---|---|
| Unit tests (`make -C host test`) | 255 checks pass: CRC check value, scrambler = 70 4F 93, FEC fixes 8 random errors in 199/200, RX/TX loopback both polarities, late entry, lost, 10 min noise with no output, CDR ±300 ppm with jitter, silence fill keeping resync slots, back-to-back transmissions, stale-item cleanup, MMDVM frames, calibration and default frequencies, callsign checks, CW encoded and decoded back, the fine-tune search against simulated radio windows (including ones narrower than a probe step), the overload detector (strong+decoding, weak, one warning per episode, quiet re-key, short spikes) |
| Off-air Signal ID Wiki recording through the simulated CC1101 async slicer + CDR | Both headers CRC-good (WB7DZG reply with end pattern; KB7WUK H/WORC > CQCQCQ). Of 435 voice frames, 412 are bit-exact with the reference decoder, 22 are off by 1 bit and 1 by 2 bits (hard vs soft decisions) |
| Our TX → GFSK BT 0.5 at 1.587 and 1.2 kHz, noise and offset, both polarities → the reference decoder (separate code, same author, so not fully independent) | Header, slow-data text, 105/105 frames, 0 AMBE errors, end detected |
| Real MMDVMHost (c145bc8) ↔ vmodem | Opens as protocol v2, "Modes: D-Star". Logs the simulated D75 call (header, text, end, BER 0.0%). AckReply goes out through the TX path and decodes back |

## On the device (Unleashed unlshd-095, 2026-11-28/29, with a TH-D75)

| Check | Result |
|---|---|
| Build | Clean against Unleashed unlshd-095 (API 88.26) and official 1.5.1 (API 88.2) |
| Launch and exit | Runs; heap steady. USB re-enumerates as dual CDC and returns to single CDC on exit. `loader close` (and so `ufbt launch`) closes it |
| MMDVM port | `GET_VERSION`/`GET_STATUS` answered over the real USB link |
| Real MMDVMHost (c145bc8) over USB | `MMDVM protocol version: 2, description: FlipperDSTAR 0.1 CC1101 GFSK D-Star only` (0.2 since), `Modes: D-Star`. Connected 45 s: one open, no errors, no modem timeouts or reconnects. Flipper shows `MMDVM up` and the host frequency |
| TX gating | Unleashed's region check always passes (`furi_hal_region_is_frequency_allowed` returns true), so on Unleashed the app's 420–450 MHz window is the only gate. 441.000 shows `OK: menu  hold OK: TX`; outside the window it shows `Listen only on this freq` |
| Stack | Worst worker-stack path (header Viterbi decode) ≈ 1.4 KB of 4 KB (`-fstack-usage`, ARM build) |
| **RX from a real radio** | TH-D75 keyed in DV (EL, other room, no speech): Flipper shows `<call> > CQCQCQ via DIRECT norm`, −46 dBm, 2 good headers, 104 voice frames |
| **TX to a real radio (the go/no-go)** | **Passed.** Flipper test TX (+10 dBm, polarity Normal, Correct −6352 Hz) fully decoded by the TH-D75 in DV on 441.000: `DIRECT 441.000`, `<call> /FLPR`, `UR: CQCQCQ` and the slow-data text "Flipper D-STAR test" (so header, voice frames and slow data all decode). The 1.587 kHz deviation is fine |
| **End to end as a hotspot** | **Works.** TH-D75 in DR mode (Hotspot List entry: RPT1 `<call> B`, RPT2 `<call> G`, 441.000) → Flipper → USB → real MMDVMHost: `received RF header ... to CQCQCQ`, `end of transmission ... 2.6 seconds, BER: 0.0%` (twice). MMDVMHost's AckReply went back out through the Flipper and the D75 showed `<call> B`, `BER: 0.0%` at full scale |
| **Networked (DStarGateway v0.7)** | `run-hotspot.sh <call> B 441000000`: gateway local Echo test from the D75 (DR, TO → Reflector → Echo Test): 1.9 s in at BER 0.0%, played back as `<call> /ECHO`, 1.9 s, 0% packet loss, heard on the D75 |
| **Setup wizard (v0.2)** | From a blank install (2026-11-29): the key-up calibrated to −5955 Hz ("On frequency") and the confirm page read `<call>` from the D75's header. The test burst decoded from a few metres away (not right next to the Flipper: green bars only), at the centre offset; ±0.8 kHz didn't, so it kept the centre. An earlier run (2026-11-29 00:39) settled between two decoding offsets |
| **CW ID** | `CWID_MINUTES=1`: MMDVMHost logged `sending CW ID`, the Flipper showed `CW ID` for ~4.5 s (<call> at 20 wpm plus carrier lead and tail), and the D75 in FM heard the Morse |
| **Overload warning** | 30 cm from the Flipper on EL: −15/−14 dBm, nothing decoded → warning box, red flashes, beeps, buzz. Key-ups reading −31 to −19 dBm (H power, further away) decoded with no warning |
| **Pi-Star 4.3.7** (emulated Raspberry Pi 3, QEMU raspi3b; the Flipper's modem port bridged in as a USB serial adapter, so Pi-Star's modem type was "STM32-DVM (USB)" on /dev/ttyUSB0) | Pi-Star's own MMDVMHost (20250925_PS4), set up through its web page: `MMDVM protocol version: 2, description: FlipperDSTAR 0.2 ...`; D75 key-ups through the hotspot at BER 0.0%; echo test played back; the BER reply reached the D75. Works with USB = PC (port if02) and USB = Pi-Star (the single port, which a real Pi names /dev/ttyACM0) |
| **macOS host** (2026-11-30, Docker Desktop on Apple silicon, macOS 26, `host/mac/flipper_bridge.py`) | MMDVMHost (UDP modem) through the bridge: `FlipperDSTAR 0.2`, `Modes: D-Star`, no timeouts. On air as a networked hotspot at 441.000: 13 TH-D75 transmissions at BER 0.0% (0.5 to 36.5 s), linked REF001 C and REF030 C from the radio, 49 network transmissions sent to the Flipper, BER reply heard. Bridge exit stops the container and vice versa; the relaunch-once recovery works |
| Frequency error | This Flipper's CC1101 runs ≈ +6.3 kHz (≈ 14 ppm) high at 441 MHz (FREQEST −6347 Hz on the D75's carrier). Without correction the D75 only heard noise; each Flipper needs its own `Correct` |

## On official firmware 1.5.1 (2026-11-29, same Flipper and TH-D75)

Flashed from Unleashed after a full backup, and flashed back afterwards. This first session
found the header loss at 434 MHz; the cause and the fix are in the last row, and the retest
that passed is in the next section.

| Check | Result |
|---|---|
| Install and launch | Runs (API 88.2), dual CDC as on Unleashed |
| Region | US provisioned: TX allowed only at 304.10–321.95, 433.05–434.79 and 915–928 MHz. The wizard starts on **434.0000** ("Firmware allows TX here"); 441.000 shows "Listen only on this freq" |
| Frequency correction | Applied: the chip's FREQ registers read 433.999969 MHz at Correct 0 and 433.993621 MHz at −6352 Hz; live FREQEST +0 after correction at both 434 and 441 |
| Receive at 441 | Clean headers, also after a forced retune (2 of 2) |
| **Receive at 434** | **Headers mostly lost** (1 of 6 key-ups; voice frames still decoded), so the wizard's calibration step waited forever. Unleashed in the same place and with the same radio got 3 of 3. Moving the Flipper off a nearby powered-on radio didn't change it. Not understood at the time (see the last row). Since then the wizard also calibrates from late-entry streams. Also tried: setting FSCAL/TEST/FIFOTHR in the preset (official firmware resets the CC1101 before loading a preset, so they sit at power-on defaults there). With those, two key-ups at 441 on Unleashed reached MMDVMHost only as late entries (header lost), so they were taken out again until that's understood |
| **Transmit at 434** | **Works**: the TH-D75 decoded the test burst at −6749 Hz (not at −6352/−5955/−5558: its decode window sits about 0.4 kHz below the receive calibration, which the wizard's fine-tune step covers) |
| Header loss, cause found later | On Unleashed at 441 the same symptom appeared after the Flipper was moved (2 of 8 headers). Run captures replayed through `host/sim/runs_rx` showed the preamble arriving ~81% high / 19% low while the CC1101's AFC pulled in; `app/core/cdr.c` now measures that bias on the preamble and follows it as it fades. On air at 441 with the shipped version: 7 of 8 headers, BER 0.0-0.1% on all 8 (an earlier version that held the bias: 5 of 5 headers, BER up to 2.3%). Offline, 12 of 13 recorded key-ups decode their header. Retested on official firmware at 434 in the next section |
| Unleashed, same session | 434: 3 of 3 headers, later 2 of 2, and both test bursts (−6352, −6749 Hz) decoded |

## Official firmware 1.5.1 again, after the receiver fix (2026-11-29, late)

A blank install: saved settings deleted, the app built from the release commit with the
official SDK. Flashed from Unleashed after a full backup and flashed back afterwards
(1600 of 1603 files identical, the 3 app files put back).

| Check | Result |
|---|---|
| Wizard default | 434.0000, "Firmware allows TX here" |
| Band edges | TX allowed at 433.0625 and 434.7750; "Listen only" at 433.0500 and 434.7875, one 12.5 kHz step outside (the app keeps 3.6 kHz inside the firmware's 433.05–434.79 MHz) |
| Wizard calibration | Both key-ups decoded with their headers and the callsign read; −6.34 kHz measured, +0.00 kHz after correction |
| Wizard test | The bursts at the centre and at +0.79 kHz both showed on the TH-D75; settled at −5955 Hz, the same as on Unleashed |
| **Receive at 434** | **9 of 9 key-ups with headers** in direct simplex (MMDVMHost logs those as non-repeater headers and ignores them), then 2 of 2 through the hotspot at BER 0.0% |
| Arm and transmit | Arming allowed at 434.000; the BER reply showed and the echo test played back on the radio |
| Host asks for 441.000 | The status screen shows "TX armed: not here" while armed and "Listen only on this freq" when disarmed; Settings shows "441.0000 host". No host transmission was attempted there |

The same evening on Unleashed at 441.000, with the same app code: 46 of 47 transmissions
arrived with their headers (1 late entry; 45 at BER 0.0%, one at 0.1%, one at 2.5%), and
the host sent 90 transmissions to the Flipper: 10 echo replies, 26 gateway announcements
and 54 from other stations on linked XRF, XLX (DCS) and REF (D-Plus) reflectors.

## Review before release (2026-11-29)

Three independent reviews (app, protocol core, host scripts and docs) plus the catalog's own
validator. Fixed as a result: the catalog build (the app folder is now self-contained and
clang-formatted); the host could transmit during the wizard's test burst without TX being
armed; a retune during a transmission was dropped; an abandoned fine-tune search could leave
the polarity or a probe offset behind; band edges; a transmit underrun broke the 21-frame
resync; a false frame sync on noise blinded the receiver for 137 ms. Checked and found
sound: no transmit path outside 420-450 MHz or the firmware's region, no stuck carrier on any
exit path, no memory or stack overflow, and 155 million fuzzed inputs to the MMDVM parser
without a fault. Left as they are, on purpose: the fine-tune search stops at the first
offset pair that works rather than mapping the whole window; a noisy signal can reset the
duty-cycle estimate (ignoring short runs instead made the recorded key-ups worse); the MMDVM
parser has no inter-byte timeout (it resets when the host closes the port).

## Building

- App: `cd app && ufbt` builds against whichever SDK ufbt has installed (`ufbt update` for
  official firmware; `ufbt update --index-url=https://up.unleashedflip.com/directory.json` for
  Unleashed). An app only loads on the firmware API version it was built for. Before
  committing: `ufbt format` and `ufbt lint` (the catalog rejects unformatted code).
  `ufbt launch` while the app runs closes it, then fails as USB switches back; run it again.
- Host tests: `make -C host test`; `make -C host` also builds the simulators.
- MMDVMHost + DStarGateway: `host/bootstrap.sh` (pinned commits, podman or docker).
- Debug capture: build with `cdefines=["DS_RUNCAP"]` in `application.fam` (never commit that);
  the app then saves the demodulated runs around each header event to
  `/ext/apps_data/dstar_hotspot/runs-NNN-E.bin`, and `host/out/runs_rx FILE` replays one
  (`DC_COMP=1` turns the compensation on). It stops after 40 files, and noise fills those
  in about two hours, so delete old captures before a test.
- Device tools (`tools/`): `fzscreen.py` (RPC screen grab, short presses only), `fzcli.py`
  (CLI helpers), `stress_launch.py` (launch/close cycles checking the MMDVM port).
