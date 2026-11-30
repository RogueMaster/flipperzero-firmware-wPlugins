# Frequencies, identification and safety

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

## Identification

Every D-STAR transmission carries callsigns in its header (a digital ID).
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
