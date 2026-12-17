<!-- SPDX-License-Identifier: GPL-2.0-only -->

# ZeroFlasher360

[![App 0.1 · GPL-2.0-only · Official 1.5.1 · Momentum mntm-012](docs/builds.svg)](https://github.com/RaggedBlade/ZeroFlasher360/releases/tag/0.1)

Read, back up and write Xbox 360 flash memory with a **Flipper Zero**. Save a backup to microSD without a PC, inspect a saved image on the Flipper, or connect to [J-Runner with Extras for Windows](https://github.com/J-Runner-With-Extras/J-Runner-with-Extras/releases/tag/V3.4.0-r8). In USB programmer mode the Flipper identifies itself as a **PicoFlasher**.

[Download](#download-and-install) · [Console support](#console-support) · [Wiring guide](zeroflasher360/docs/wiring.md) · [User manual](zeroflasher360/README.md) · [Transfer speeds](zeroflasher360/docs/transfer-speeds.md)

> [!WARNING]
> **Console programming is experimental.** Live reads and writes still need hardware validation. A wiring fault, power loss or incorrect image can leave the console unable to boot. Keep independent copies of matching reads before writing.

<p align="center">
  <a href=".catalog/screenshots/01.png"><img src=".catalog/screenshots/01.png" width="512" alt="ZeroFlasher360 main menu with Read, Write, Verify and Console info"></a><br>
  <a href=".catalog/screenshots/02.png"><img src=".catalog/screenshots/02.png" width="256" alt="Read a console to SD or send a saved image to J-Runner"></a>
  <a href=".catalog/screenshots/03.png"><img src=".catalog/screenshots/03.png" width="256" alt="Verify backups, compare images and check flash health"></a><br>
  <a href=".catalog/screenshots/04.png"><img src=".catalog/screenshots/04.png" width="256" alt="Console info for connected hardware or saved images"></a>
  <a href=".catalog/screenshots/05.png"><img src=".catalog/screenshots/05.png" width="256" alt="Settings for wiring, recovery, diagnostics and preferences"></a>
</p>

## Download and install

Choose **one** ZeroFlasher360 **0.1** app file (`.fap`) for the firmware running on your Flipper. If you use the firmware that came with your Flipper, choose **Official**.

| Flipper Zero firmware | Download | Built with |
| --- | --- | --- |
| Official (OFW) | [ZeroFlasher360 · Official firmware (.fap)](https://github.com/RaggedBlade/ZeroFlasher360/releases/download/0.1/zeroflasher360-ofw.fap) | Official 1.5.1 · API 88.2 |
| Momentum | [ZeroFlasher360 · Momentum (.fap)](https://github.com/RaggedBlade/ZeroFlasher360/releases/download/0.1/zeroflasher360-momentum.fap) | [Momentum mntm-012](https://github.com/Next-Flip/Momentum-Firmware/releases/tag/mntm-012) · API 87.1 |

1. Compare the file’s SHA-256 with [SHA256SUMS.txt](https://github.com/RaggedBlade/ZeroFlasher360/releases/download/0.1/SHA256SUMS.txt). In PowerShell, run `Get-FileHash -Algorithm SHA256 .\zeroflasher360-*.fap` from the download folder. **About** shows the app version **0.1**.
2. In [qFlipper](https://flipper.net/pages/downloads), copy the `.fap` directly to **SD Card → apps → GPIO**. Close qFlipper before using J-Runner.
3. On the Flipper, open **Apps → GPIO → ZeroFlasher360**. Use **Up/Down** to move, **OK** to select and **Back** to return.

The app icon shows **ZF** above **360** in the Apps menu.

Both builds use GPL-2.0-only. Download the [0.1 source code](https://github.com/RaggedBlade/ZeroFlasher360/archive/refs/tags/0.1.zip) and [licenses and credits](https://github.com/RaggedBlade/ZeroFlasher360/releases/download/0.1/NOTICES.txt). Keep the notices with copies you share and provide the corresponding source under the [GPLv2 terms](LICENSE).

[Release notes and SHA-256 checksums](https://github.com/RaggedBlade/ZeroFlasher360/releases/tag/0.1) · [Build for another firmware version](#build-from-source)

## Where to start

- **I have a saved dump.** Copy the `.bin`, `.nand` or `.emmc` file to the `apps_data/zeroflasher360` folder at the root of the microSD card. Create the folder if needed. Choose **Console info → Open SD image** to see the board family, flash layout and available kernel builds. You can do this with the Xbox disconnected.
- **I want a console backup.** Follow the [wiring guide](zeroflasher360/docs/wiring.md), leave the Xbox in standby and choose **Read → Console to SD**. The app reads twice, compares every byte and checks the saved file. Keep the image and its `.verified` file together.
- **I want to use J-Runner.** Connect the Flipper to your PC with a USB data cable. Choose **Read → Console to J-Runner** for a wired Xbox or **Read → SD to J-Runner** for a saved image. When J-Runner shows **PicoFlasher**, select **Read NAND**. Reading the same SD file twice cannot verify the original console read.

### What has been tested?

| Operation | Evidence and limits |
| --- | --- |
| Saved images, capture and recovery checks | Automated tests exercise file handling, simulated USB transfers, interrupted operations and recovery checks. |
| SD to J-Runner | [Saved-file transfer results](zeroflasher360/docs/transfer-speeds.md#what-times-are-realistic) include a Windows read. USB discovery and capture with version 0.1 still need Windows testing. |
| Live Xbox, UART and SMBus | Experimental. Electrical compatibility, timing and complete read, write and recovery cycles need hardware validation. |

**J-Runner r8 users** should copy a complete `.bin` directly to `/ext/apps_data/zeroflasher360/` under a new name and verify its SHA-256. The linked Windows release streams full writes, which **Write → J-Runner to SD** cannot accept in 0.1. The [protocol review](zeroflasher360/docs/picoflasher-parity.md) used the earlier revision `24083e4`. See [what changed in r8](zeroflasher360/docs/jrunner-progress.md#what-the-pc-expects). A successful SD transfer does not validate live console access.

## Console support

ZeroFlasher360 recognizes the **Xenon, Zephyr, Falcon, Jasper, Trinity, Corona and Winchester** motherboard families. It handles the nine flash configurations listed by [J-Runner's PicoFlasher interface](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L464-L534). The app identifies the family from the image when that information is readable. For a direct connection, check the exact board revision and programming pads in the [wiring guide](zeroflasher360/docs/wiring.md#find-the-two-xbox-headers).

| Flash type | What a backup contains |
| --- | --- |
| Small-block NAND | All 16 or 64 MiB of data plus spare bytes, including error correction data. |
| Big-block NAND | All 256 or 512 MiB of data plus spare bytes. In J-Runner, choose a **full dump** for use as an SD backup. |
| 4 GB eMMC | The **48 MiB system area** used by J-Runner by default. User storage is excluded. |

See [backup sizes and free space](zeroflasher360/README.md#read-flash-to-the-card) and [J-Runner compatibility](zeroflasher360/README.md#console-and-image-compatibility) for details on board variants and partial images.

### PicoFlasher compatibility

ZeroFlasher360 handles all 24 Xbox commands in PicoFlasher v5-rc2. The Flipper runs the programmer and the two debug serial ports in separate modes. J-Runner uses the programmer port. PicoFlasher’s Go utilities expect all three ports at once, so their automatic detection does not work with this app. See the [command comparison and hardware limits](zeroflasher360/docs/picoflasher-parity.md).

## Wiring

**Use SPI1 for the recommended seven-wire setup.** Connect Flipper pins **2 through 8** to the five flash pads and two debug pads shown below. SPI1 uses the Flipper's hardware controller to transfer data. The alternative **GPIO** layout uses software timing and pins **4 through 8, 15 and 16**.

Follow one row in the Flipper diagram and the matching labels on the Xbox diagram. At **Confirm wiring**, select **SPI1** or **GPIO** to match the wires you connected. The app then tests the connection and selects a speed automatically.

> [!CAUTION]
> Disconnect the Xbox power supply and USB cable and turn off the Flipper before wiring. Connect ground. Leave Flipper pins **1** and **9**, Xbox power pads and **debug pad 11** disconnected. Use **flash pad 6** for ground. Check [board revision, pad orientation and signal voltages](zeroflasher360/docs/wiring.md) before applying standby power.

![Flipper Zero viewed from above with numbered sockets and separate SPI1 and GPIO wiring rows](zeroflasher360/docs/flipper-top.svg)

![Xbox 360 flash and debug headers with numbered pads and the corresponding Flipper pins](zeroflasher360/docs/xbox-headers.svg)

[Step-by-step wiring and first backup](zeroflasher360/docs/wiring.md) · [Speed selection](zeroflasher360/README.md#speed-profiles)

## Choose a transfer

**SD** means the Flipper's microSD card. The first name in each menu option is the source and the second is the destination.

| Flipper menu | What happens | Equipment |
| --- | --- | --- |
| [Read → Console to SD](zeroflasher360/README.md#read-flash-to-the-card) | Saves and verifies a console backup. | Wired Xbox |
| [Read → Console to J-Runner](zeroflasher360/README.md#connect-a-console-to-j-runner) | Sends live reads to the PC without saving an SD copy. | Wired Xbox + PC |
| [Read → SD to J-Runner](zeroflasher360/README.md#read-a-saved-sd-image-in-j-runner) | Shares a saved image over read-only USB. | PC |
| [Write → J-Runner to SD](zeroflasher360/README.md#capture-a-full-image-from-j-runner) | Captures a full image from clients that send individual pages or sectors. **Incompatible with r8 streaming writes.** | PC |
| [Write → SD to console](zeroflasher360/README.md#restore-a-backup-or-write-a-full-image) | Checks a backup or eligible BIN for this console, makes a recovery backup and verifies the full readback. | Wired Xbox |
| [Write → J-Runner to console](zeroflasher360/README.md#connect-a-console-to-j-runner) | Verifies an SD backup before asking you to enable PC writes. Verify the complete result separately. | Wired Xbox + PC |

**Verify** compares images, checks flash health and audits backups. **Console info → My consoles** organizes backups by console. **Settings** includes wiring diagrams, speed tests, recovery and [diagnostics](zeroflasher360/README.md#diagnostics-and-preferences).

### Is a transfer taking longer than expected?

- **Reading a saved image** uses only the card and USB. [Compare the Flipper and J-Runner times](zeroflasher360/docs/transfer-speeds.md#check-a-slow-sd-transfer) to narrow down the delay.
- **Backing up a console** includes two complete reads and a check of the saved file. [See how wiring affects speed](zeroflasher360/docs/transfer-speeds.md#console-speed-and-wiring).
- **Writing from J-Runner** can pause while the Flipper saves undo data. Wait for the Flipper to finish and [check the result before booting](zeroflasher360/docs/jrunner-progress.md#check-the-result-before-booting), even if the PC reports success.

## Build from source

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and keep the full repository together. Run **one** of the following from the repository root. These commands keep the two SDKs separate.

**Official firmware**

```sh
export UFBT_HOME="$HOME/.ufbt-ofw"
ufbt update --channel=release --index-url=https://update.flipperzero.one/firmware/directory.json
ufbt
```

**Momentum**

```sh
export UFBT_HOME="$HOME/.ufbt-momentum"
ufbt update --channel=release --index-url=https://up.momentum-fw.dev/firmware/directory.json
ufbt
```

Run `ufbt` beside the root `application.fam` so the build can include both `app/` and `zeroflasher360/`. Each build writes `dist/zeroflasher360.fap`. The channels above can change. For an exact firmware match, use `ufbt update --local=/path/to/sdk.zip` with the SDK for your installed firmware, then rebuild.

## Troubleshooting and feedback

After an interruption, preserve the [recovery files](zeroflasher360/README.md#recovery-files-to-keep). Check the [troubleshooting table](zeroflasher360/README.md#troubleshooting) before retrying. For an [issue report](https://github.com/RaggedBlade/ZeroFlasher360/issues), include the app revision, firmware, menu path, exact error and, if connected, the motherboard and wiring profile. Keep console dumps, keys, identifiers and undo files private.

## Licensing and credits

ZeroFlasher360 by **RaggedBlade**. The project code, shared code in `app/`, documentation and original diagrams use the [GNU General Public License, version 2 only](LICENSE) (`GPL-2.0-only`). Third-party material retains its own notices and terms.

- The flash transport adapts [PicoFlasher](https://codeberg.org/hax360/PicoFlasher). Its [copyright holders](picoflasher/AUTHORS) specify GPL-2.0-only. The original header drawings in [picoflasher/docs](picoflasher/docs/) come from that project. The [root license](LICENSE) supplies the GPLv2 text.
- The ECC implementation in [nand_image.c](app/nand_image.c) adapts J-Runner code. Its [MIT copyright and permission notice](docs/JRunner-LICENSE.txt) is preserved.
- [Board photographs and credits](zeroflasher360/docs/wiring.md#find-the-two-xbox-headers) remain with their sources. Official and Momentum firmware, their SDKs and uFBT are external dependencies with their own licenses.
