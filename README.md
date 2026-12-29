# [UHF]RFID App for FlipperZero

<div style="
display: flex;
flex-direction: row;
justify-content: space-evenly;
align-items: center;
">
  <img style="
    width: 350px;"
    src="assets/img/uhf_demo_app2.jpg">
  <img style="
    border-radius: 10px;
    width: 400px;"
  src="assets/img/uhf_demo_app.jpg">
</div>

## Overview

This repository contains a UHF RFID application developed for FlipperZero, a versatile multi-tool device. The app leverages the YRM100 module to enable UHF RFID functionality.

## What's Changed

- Added a settings page to allow for changing of the module's settings.
- Added options like baud rate, rf power, region; more to come.
- Tx communication is much more stable and faster now; more improvements to come.
- Bug fixes and improvements.

## Features

- [x] Read Single UHF RFID tag
  - [x] EPC Bank
  - [x] TID Bank
  - [x] USER Bank
  - [x] RFU Bank (bank 00: kill/access passwords and any chip-specific words, when not locked)
- [x] View saved UHF RFID tags
- [x] Write Single UHF RFID tag
  - [x] EPC Bank
  - [x] TID Bank (only on tags that allow it; most are locked at the factory)
  - [x] USER Bank
  - [x] RFU Bank (only when it was read or entered)
- [x] Change Module setting parameters
  - [x] Set Baudrates
  - [x] Set RF Power
  - [x] Set Region
  - [x] Set Frequency Hopping
  - [x] Set the access password to use for locked tags
  - [x] Set or reset a tag's access and kill passwords (in the editor, then **Write to Tag**)
  - [x] Kill Tag (tested in simulation only)
- [x] Edit read and saved tags, and create new ones
  - [x] EPC, PC, TID, User, passwords and RFU, with the CRC worked out automatically
  - [x] Build a TID from the fields of the GS1 Tag Data Standard
- Extras
  - [x] Read multiple tags at once
  - [x] View multiple on a list view
  - [x] Save all found tags to a folder
  - [x] Read all banks of the found tags in the background (optional)
  - [x] Flash the LED of Kiloway tags (TMN 012, 016 and 211)
  - [x] Read the temperature of NMV2D tags (not tested on a real one yet)

## Requirements

To run this application on FlipperZero, you will need:

- FlipperZero device (purchase from [Flipper Devices](https://www.flipperdevices.com))
- YRM100 UHF RFID module (purchase from [Ali-Express](https://www.aliexpress.com/item/1005005296512846.html))

## Setup and Installation

1. Ensure you have set up your FlipperZero device with the YRM100 module properly. You can also read more about how to setup the module from the [Md5Stack Docs page](http://docs.m5stack.com/en/unit/uhf_rfid).
   ![wiring diagram](https://static-cdn.m5stack.com/resource/docs/products/unit/uhf_rfid/uhf_rfid_sch_01.webp)
2. Install the app, either from a prebuilt `.fap` or by building it yourself (below).

### Installing a prebuilt `.fap`

Copy `uhf_rfid.fap` to `SD Card/apps/GPIO/` on the Flipper (for example with [qFlipper](https://flipperzero.one/update)), then open it from **Apps → GPIO**.

A `.fap` only runs on the firmware API it was built for. If the Flipper shows **"API too old"** or **"API mismatch"**, the file was built for a different firmware version than yours: either update your firmware to match, or build the app yourself for your firmware as described next.

### Building it yourself (Windows, macOS, Linux)

The easiest way is [uFBT](https://pypi.org/project/ufbt/), which needs only Python 3:

```sh
python3 -m pip install --upgrade ufbt
ufbt update --channel=release   # SDK for the official release firmware
git clone https://github.com/frux-c/uhf_rfid.git
cd uhf_rfid
ufbt launch                     # builds, installs and starts the app over USB
```

If you run a custom firmware (Unleashed, Momentum, ...), point `ufbt update` at that firmware's SDK instead (see its documentation), so the app is built for the same API. `ufbt` alone builds the `.fap` into `dist/` without installing it.

With a full firmware checkout, you can instead clone this repository into its `applications_user` folder and run `./fbt launch APPSRC=applications_user/uhf_rfid` (Windows: `fbt.cmd`, or `Ctrl+Shift+B` → `Launch App on Flipper` in VSCode).

### Tests

```sh
tests/run.sh
```

runs the reader, writer, editor and SD card code on your computer against a simulated module and simulated tags, with the error codes and timing measured on a real one. It only needs a C compiler. The screens are not covered.

## Usage

1. Connect the UHF module to the Flipper's GPIO (5V, GND, TX, RX) and open **Apps → GPIO → [YRM100] UHF RFID**. The app turns on the 5V pin and shows the module info.
2. **Read Tag** reads the closest tag: EPC, TID, User and, if not locked, the RFU bank (kill and access passwords). The result screen shows the chip type when it can be identified from the TID. **Save** stores it; **More → Info** shows every bank.
3. **Read Multiple** lists every tag in range with its signal strength; pick one to read it in full. **Save All** (Right) stores all the tags found so far in a new folder named by date and time, or as a single file if there is only one. Tags that were saved since the app was opened are not saved again: if one was read further this time, its file is completed. While no new tags turn up, the TID, User and RFU banks of the listed tags are read in the background (a check marks finished tags); finding new tags always comes first. Save All writes whatever has been read by then. To scan for EPCs only, set **Settings → Multi Read** to **EPC**.
4. **Saved** opens a stored tag to view, edit, write onto another tag, or delete.
5. **Edit** (also under **More** for a tag that was just read) lists the tag's values. OK edits one, and Left and Right on the row below set its length. The CRC follows the EPC, and so do the PC's length bits. If you enter a PC for another length, the app asks whether to fix the PC or to keep it and change the EPC's length. **TID Chip** takes the TID apart into maker, model, serial number and the optional segments of GS1 TDS 2.2, with the makers and chips to pick from. **Done**, or Back and **Keep**, keeps the edits. **Write to Tag** makes the tag the same as the one shown: EPC, User and RFU are all written, and what the tag had in its User bank beyond the new data is set to zeros (up to 128 bytes, which is as far as the app reads). The TID is only written with **Settings → Write TID** on, because most chips have a factory-locked one. Passwords and User data that were never read or entered are left alone. If the tag refuses a bank, the app writes the others and tells which one it was. Every bank is read back after writing. A write goes to the closest tag: with several in range, it only starts if one clearly has a stronger signal, or answers more often, than all others.
6. **Create New** opens the same editor with an empty tag, to save or write.
7. **Settings** sets baud rate, RF power, region, frequency hopping, whether **Read Multiple** also reads the other banks, and which banks a write copies (all but the TID by default; edited banks other than the TID are always written). Power, region and the **Read Multiple** choice are remembered. **Access Pwd** is the password used for reading and writing locked tags; it is forgotten when the app closes. The app also asks for it: with **Unlock** after reading a tag that has a locked bank, and when a locked tag refuses a write. A password that doesn't fit a tag is not used on it. Close to the antenna, a tag answers on some radio channels and powers and not on others, so with **Freq Hopping** on the app looks for a good one and hops from there. With it off, the channel stays and only the power changes.

## Contributions

As this app is still in the development stage, I welcome contributions to this project. If you find any issues or want to enhance the application, feel free to create a pull request.

## Disclaimer

- This application is provided as-is and may contain bugs or issues.
- Use it at your own risk.
- I am not responsible for any damage or loss caused by the usage of this app.

## Extra Resources

- [MagicRF M100&QM100_Firmware_manual_en.pdf](assets/res/MagicRF_M100&QM100_Firmware_manual_en.pdf)
- [TDS_1_9_Standard.pdf](assets/res/TDS_1_9_Standard.pdf)
- [M5Stack Docs](https://docs.m5stack.com/en/unit/uhf_rfid)
- [MagicRF Chip DS](http://www.magicrf.com/product_en.htm)
- [UHF tag and IC database](https://github.com/Didgitalpunk/UHF-tag-and-IC-database) by @Didgitalpunk: datasheets for UHF chips and tags, the TID encoder that the TID builder's fields are taken from, and the MDID/TMN list the app uses to name chips. To update the app's chip table, regenerate it from that list:
  ```sh
  python3 tools/gen_chip_db.py "path/to/Digits'_mdid_list.json" > uhf_tag_chip_db.c
  ```

## Contact

For any inquiries or support, you can reach out to us at :

- Personal Email : [frux.infoc@gmail.com](mailto:frux.infoc@gmail.com)
- Discord Server: [Flipper Zero Tutorial-Unoffical by @jamisonderek](https://discord.gg/REunuAnTX9)
- Discord User: [frux.c]()
