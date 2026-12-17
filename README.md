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

## What's Ongoing

Working on the settings page to allow for changing of the module's settings.
Adding options like settings the access password, baud rate, rf power, channel, etc.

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
  - [ ] TID Bank (Not Supported if locked)
  - [x] USER Bank
  - [x] RFU Bank (optional, off by default; only when it was read from the source tag)
- [ ] Change Module setting parameters **(In Progress)**
  - [x] Set Baudrates
  - [x] Set RF Power
  - [x] Set Region
  - [x] Set Frequency Hopping
  - [ ] Set/Reset Access Password
  - [ ] Set Kill Password
  - [ ] Kill Tag
- [ ] Edit/Create new data to write.
- Extras
  - [x] Read multiple tags at once
  - [x] View multiple on a list view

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

## Usage

1. Connect the UHF module to the Flipper's GPIO (5V, GND, TX, RX) and open **Apps → GPIO → [YRM100] UHF RFID**. The app turns on the 5V pin and shows the module info.
2. **Read Tag** reads one tag: EPC, TID, User and, if not locked, the RFU bank (kill and access passwords). The result screen shows the chip type when it can be identified from the TID. **Save** stores it; **More → Info** shows every bank.
3. **Read Multiple** lists every tag in range with how often each was seen; pick one to read it in full.
4. **Saved** opens a stored tag to view, write onto another tag, or delete.
5. **Settings** sets baud rate, RF power, region, frequency hopping, and which banks a write copies (EPC by default).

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
- [UHF tag and IC database](https://github.com/Didgitalpunk/UHF-tag-and-IC-database) by @Didgitalpunk: datasheets for UHF chips and tags, and the MDID/TMN list the app uses to name chips. To update the app's chip table, regenerate it from that list:
  ```sh
  python3 tools/gen_chip_db.py "path/to/Digits'_mdid_list.json" > uhf_tag_chip_db.c
  ```

## Contact

For any inquiries or support, you can reach out to us at :

- Personal Email : [frux.infoc@gmail.com](mailto:frux.infoc@gmail.com)
- Discord Server: [Flipper Zero Tutorial-Unoffical by @jamisonderek](https://discord.gg/REunuAnTX9)
- Discord User: [frux.c]()
