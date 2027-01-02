# Proxmark5 for Flipper Zero

Run a Proxmark5 from the Flipper Zero. The Flipper talks to the PM5 over the
PM5's extended USB-C port (CEP), so no computer or phone is needed.

## Requirements

- A Proxmark5 on current Proxmark3 firmware with CEP support.
- The PM5 FPGA image loaded, for any LF or HF function.
- A PM5 with the BWM add-on for battery, Wi-Fi, BLE and BWM Power Settings.

Plug the PM5 into the Flipper and open Proxmark5 from Apps → RFID. A splash
shows for two seconds while it connects, then the main page shows the
connection result and Read, Saved, Capture and Hardware.

## Read

- **HF 14a Reader** and **Hitag2 Reader** show the selected tag's UID.
- **EM4100 Reader** reads an EM4100 ID and can save it as a Flipper RFID key.
- **NTAG21x Reader** shows the UID, model, user pages and NDEF records.
  Save writes a partial PM3 `.bin` dump covering pages 0–39 (NTAG213),
  0–129 (NTAG215) or 0–225 (NTAG216). It omits the dynamic lock and
  configuration pages.
- **T5577 Info** reads and decodes the T5577 configuration block.
- Save HF 14a, Hitag2 and T5577 reads and reopen them from Saved → Tag Reads.

## Saved

- **NTAG21x Dumps** opens partial and full PM3 `.bin` dumps in `ntag21x/`.
- **Open NTAG21x NFC** opens supported Flipper v4 `.nfc` files.
- **EM4100 Tags** lists EM4100 keys saved in the Flipper's lfrfid folder.
- **Tag Reads** reopens saved HF 14a, Hitag2 and T5577 reads.
- **LF Waveform** and **HF Waveform** reopen saved captures.

## Capture

- **LF Waveform** and **HF Waveform** capture a waveform from the PM5 antenna.
  Pan and zoom the plot and save it.
- Captures use the Proxmark .pm3 format, so they also open in the Proxmark3
  client. LF captures use 16,384 samples, or 8,192 when the Flipper is low on
  RAM (shown as LF: low RAM).

## Hardware

- **Hardware Status** shows PM5 link diagnostics, BWM battery details,
  Wi-Fi state and IPv4 address, and BLE state, name, pairing and bonded
  device count. Press OK to refresh.
- **Antenna Check** measures LF and HF antenna voltage, with a live view.
- **PM5 Report** shows the PM5 status report. Scroll with Up and Down.
- **BWM Power Settings** changes BWM power save and Wi-Fi sleep. Press OK to
  edit, Left/Right to choose and OK to apply. Back before Apply discards the
  edit.

## Links

- [Proxmark3 firmware](https://github.com/RfidResearchGroup/proxmark3)
- [PM5 and Flipper usage](https://github.com/RfidResearchGroup/proxmark3/blob/master/doc/md/PM5_Start_Here/PM5-FLIPPER-USAGE.md)
- [Screenshots](https://github.com/RfidResearchGroup/Proxmark5_FlipperZero_FAP/tree/master/screenshots)

## Credits

- **DXL**: original app, CEP handshake and PM5 CEP firmware
- **Tom Harkness**: CEP transport fixes, HF 14a Reader, Hardware Status,
  release and catalog
- **Adrian Stepien**: readers, saved reads, waveform capture, Antenna Check,
  PM5 Report, BWM Power Settings, DMA CEP transfers
- **Msprg**: frame cache and Hitag2 page fixes
- **Iceman** and **Philippe Teuwen**: Proxmark3 firmware, review and
  maintenance

## License

GPL-3.0-or-later. See LICENSE.
