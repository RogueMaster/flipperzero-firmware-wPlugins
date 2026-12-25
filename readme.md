# 🔐 Seader

A [Flipper Zero](https://flipperzero.one/) application (aka "fap") 
that read credential from HID: iClass, iClass SE, Desfire EV1/EV2, Seos, and UHF (Monza 4QT) using a HID SAM and UART adapter. UHF also needs a board with an M100 module, like the Flippermeister, and a SAM that holds the UHF keys.  Latest release on the [App Catalog](https://lab.flipper.net/apps/seader).

## 🐬 Bugs

File issues in [GitHub](https://github.com/bettse/seader/issues).

## 🛠️ Hardware

### Option 1: SAMAdams

Buy it at [Red Team Tools](https://www.redteamtools.com/sam-adams-for-flipper-zero/)

New runs happen from time to time, so if it's out of stock, use the "notify me" button on the product page and you'll hear when the next batch lands.

### Option 2: Flippermeister

Buy it at [Red Team Tools](https://www.redteamtools.com/flippermeister/).

### Option 3: Smart Card 2 Click

Buy an HID SAM: eBay is the best bet these days, search for the HP part numbers "Y7C07A" or "Y7C07B".

Put SAM into **[adapter](https://a.co/d/1E9Zk1h)** (because of chip on top) and plug into **Smart Card 2 Click** ([Mikroe](https://www.mikroe.com/smart-card-2-click) [digikey](https://www.digikey.com/en/products/detail/mikroelektronika/MIKROE-5492/20840872) with cheaper US shipping). Connect Smart Card 2 Click to Flipper Zero (See `Connections` below).

Optionally 3d print a [case designed by sean](https://www.printables.com/model/543149-case-for-flipper-zero-devboard-smart2click-samsim)

#### Connections

| Smart Card 2 Click | Flipper     |
| ------------------ | ----------- |
| 5v                 | 1           |
| GND                | 8 / 11 / 18 |
| TX                 | 16          |
| RX                 | 15          |

## 🧩 Development

### To Build App

 * Install [ufbt](https://github.com/flipperdevices/flipperzero-ufbt)
 * `git submodule update --init --recursive` to get dependencies
 * `ufbt` to build
 * `ufbt launch` to launch

### To Build With More Logs

`ufbt` builds print only errors. For more, build with a higher `SEADER_LOG_LEVEL`:

| `SEADER_LOG_LEVEL` | Prints | Macro | Read with |
|---|---|---|---|
| `FuriLogLevelNone` | nothing | | |
| `FuriLogLevelError` (`ufbt` default) | errors | `SEADER_LOG_E` | `log error` |
| `FuriLogLevelWarn` | + warnings | `SEADER_LOG_W` | `log warn` |
| `FuriLogLevelInfo` | + info | `SEADER_LOG_I` | `log info` |
| `FuriLogLevelDebug` | + debug | `SEADER_LOG_D` | `log debug` |
| `FuriLogLevelTrace` (`./fbt DEBUG=1` default) | + trace | `SEADER_LOG_T` | `log trace` |

#### Same level for the whole app

Build with the level as an option, e.g. Debug:

```
ufbt --extra-define=SEADER_LOG_LEVEL=FuriLogLevelDebug
```

#### A different level for each part

`application.fam` defines Seader, five loadable plugins, and HardwareExerciser. Set a log level in each `App()` that needs one, then build with `ufbt`:

```python
App(
    appid="seader",
    ...
    cdefines=[
        "APP_SEADER",
        ...
        "SEADER_LOG_LEVEL=FuriLogLevelDebug",
    ],
    ...
)

App(
    appid="plugin_wiegand",
    apptype=FlipperAppType.PLUGIN,
    entry_point="plugin_wiegand_ep",
    cdefines=["SEADER_LOG_LEVEL=FuriLogLevelWarn"],
    ...
)

App(
    appid="plugin_hf",
    apptype=FlipperAppType.PLUGIN,
    entry_point="plugin_hf_ep",
    cdefines=["SEADER_LOG_LEVEL=FuriLogLevelTrace"],
    ...
)
```

`...` stands for the lines already there, unchanged. An `App()` without the line keeps the `ufbt` default, errors only.

Build with `SEADER_TRACE_LOG=1 ufbt` only when packet trace capture is needed. Trace logging is off in normal builds.

#### Read the logs

With the Flipper on USB, run `ufbt cli`, then the `log` command of the highest level you built (last column of the table), e.g. `log debug` after the `ufbt` example, `log trace` after the `application.fam` one.

### To Build ASN1 (if you change seader.asn1)

 * Install git version of [asnc1](https://github.com/vlm/asn1c) (`brew install asn1c --head` on macos)
 * Run `asn1c -D ./lib/asn1 -no-gen-example -no-gen-OER -no-gen-PER -pdu=all seader.asn1` in in root to generate asn1c files

## 🗃️ References

- [omnikey_5025_cl_software_developer_guide_mn_en](https://www.virtualsecurity.nl/amfile/file/download/file/18/product/1892/)
- [omnikey_5326_dfr_softwaredeveloperguide](https://www.hidglobal.com/sites/default/files/documentlibrary/omnikey_5326_dfr_softwaredeveloperguide.pdf)
- [omnikey_5027_software_developer_guide](https://www.hidglobal.com/sites/default/files/documentlibrary/omnikey_5027_software_developer_guide.pdf)
- [PLT-03362 A.0 - iCLASS Reader Writer Migration Application Note](http://web.archive.org/web/20230330180023/https://info.hidglobal.com/rs/289-TSC-352/images/PLT-03362%20A.0%20-%20iCLASS%20Reader%20Writer%20Migration%20Application%20Note.pdf)
- [HID SE reader消息模块的ANS.1 BER学习](https://blog.csdn.net/eyasys/article/details/8501200)

## 💾 Memory usage commands

- `arm-none-eabi-nm ~/.ufbt/build/seader.fap -CS --size-sort`
- `arm-none-eabi-readelf ~/.ufbt/build/seader.fap -t`
- `ufbt cli` -> `free_blocks`


## 🔌 USB SAM Reader (ACR39U-style passthrough)

Seader can present the attached HID SAM to a host PC as a **USB CCID contact
smart-card reader**, so any PC/SC application can drive the SAM directly (e.g.
the PM3 SAM host tools). The SAM appears as the card in slot 0.

Menu: with a SAM detected, choose **USB SAM Reader**. Connect the Flipper to a
PC over USB; a PC/SC reader appears (default identity: ACS / "ACR39U ICC
Reader"). Press **Back** to stop and restore the normal USB console.

- Host APDUs (`PC_TO_RDR_XfrBlock`) are relayed to the SAM over Seader's
  existing T=1 / CCID path; the response is returned to the host verbatim.
- The reader name is **user-editable in the app**: SAM detected → **USB Reader
  Name** → set the **manufacturer**, then the **product** string. Both persist
  (`usb_reader.conf`) and the USB PID auto-bumps on any change so Windows
  re-enumerates a fresh device node instead of showing the cached old name.
  Windows builds the PC/SC reader name as `<manufacturer> <product> <slot>`,
  which is what name-matching host tools key on. Keep at least the manufacturer
  non-empty: with no manufacturer string (`iManufacturer = 0`) Windows names the
  reader from the generic driver description and PC/SC apps stop finding it.
  Compile-time defaults / VID live in `sam_reader.h` (`SEADER_READER_DEFAULT_*`).
  Neutral VID `0x1209` keeps the inbox CCID driver bound (avoid a real vendor's
  VID like ACS `0x072F`, which loads the vendor driver and refuses a non-genuine
  device).
- Implementation: `usb_ccid_reader.{c,h}` (self-contained USB CCID gadget) +
  `sam_reader.{c,h}` (SAM relay bridge) + `scenes/seader_scene_reader.c`, worker
  state `SeaderWorkerStateReaderEmulation`.

**Why a custom USB gadget:** the firmware's stock `usb_ccid` interface
advertises only 2 endpoints (no interrupt IN) and `dwProtocols = T=0` only.
Windows' WUDF usbccid driver refuses to start it ("This device cannot start.
Code 10"), and it can't present a T=1 card. `usb_ccid_reader.c` therefore
defines its own `FuriHalUsbInterface` with a 3-endpoint descriptor (bulk
in/out + interrupt in) and `dwProtocols = T=0|T=1`, then bridges host APDUs to
the SAM. Built against the f7 SDK's `libusb_stm32` (`usb_ccid.h`, `usb_std.h`,
`usbd_core.h`) + `furi_hal_usb.h`.
