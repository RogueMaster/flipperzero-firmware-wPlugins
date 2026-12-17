<!-- SPDX-License-Identifier: GPL-2.0-only -->

# Wire an Xbox 360 to a Flipper Zero

[ZeroFlasher360](../../README.md) · [Pin table](#connect-the-seven-wires) · [First backup](#make-the-first-backup) · [Trinity and J-Runner](trinity-jrunner.md)

Use this guide for **Console to SD**, live console access from J-Runner, and comparisons with a wired Xbox. You need seven wires. You can [inspect a dump](../README.md#open-an-image-and-scroll-through-console-information) or [share it with J-Runner](../README.md#read-a-saved-sd-image-in-j-runner) without any Xbox wiring.

> [!WARNING]
> Physical console reads and writes are still experimental. **Unplug the Xbox PSU, disconnect USB and power down the Flipper before making or changing any connection.** The Xbox has live standby rails even when its front light is off. Each device needs its own power source.

## Choose a wiring layout

**Start with SPI1.** It uses the Flipper's hardware SPI controller for the clock and data signals. All seven wires fit together on pins **2–8**. The clock wire goes to **pin 5**.

**GPIO** is an alternative that uses software to control the signals. Choose this option if your wires follow the GPIO column below. It uses pins **4–8, 15 and 16**, with the clock on **pin 7**.

The seven Xbox pads are the same for both layouts. Follow one Flipper column for all seven wires. At **Confirm wiring**, select the layout you used. The app tests the transfer speed after you choose. Both profiles use the Xbox SPI service interface. On supported 4 GB boards this reaches the eMMC system area. Leave the direct eMMC connections and crystal alone.

## Orient the Flipper

Look straight into the sockets along the top edge. Hold the **eight sockets on the left** with `1 / 5V` at the far left. The ten sockets on the right start at `9 / 3V3`. The numbers are the physical socket numbers printed on the case. For example, `F5` means socket **5**, marked **B3** on the housing and named `PB3` in the code.

![Flipper Zero top edge with pin numbers, printed labels and the signals for both layouts](flipper-top.svg)

[Open full size](flipper-top.svg) · [Official Flipper Zero pinout and electrical limits](https://docs.flipper.net/zero/gpio-and-modules)

**Do not wire either supply pin.** Leave F1 and F9 empty. On SPI1 the app drives chip select on **F7 / PC3**. **F4 / PA4** is debug enable for both layouts. A generic SPI pinout can put chip select on the wrong wire.

## Find the two Xbox headers

Identify the motherboard revision first. Look for two groups of through-holes. The **9-pin flash header** supplies the four SPI signals and ground. The **13-pin debug header** supplies reset and debug enable. These are separate footprints and may face different directions on the board.

| Motherboard | Flash · 9 pads | Debug · 13 pads | Photo reference |
| --- | --- | --- | --- |
| Phat (Xenon, Zephyr, Falcon, Jasper) | `J1D2` | `J2B1` | [Phat board](https://consolemods.org/wiki/File:PhatPicoFlasherWiringDiagram.png) |
| Trinity | `J2C1` | `J2C3` | [Trinity board](https://consolemods.org/wiki/File:TrinityPicoFlasherWiringDiagram.png) |
| Corona, Waitsburg, Stingray | `J2C1` | `J2C3` | [SPI layouts by revision](https://consolemods.org/wiki/Xbox_360:PicoFlasher#Diagrams) · [Corona photos](https://weekendmodder.com/picoflasher) |

If your board revision is missing from the table, including boards identified as Winchester, confirm the programming pads and voltage levels from documentation for that exact board before connecting it. The Flipper can identify a saved image even when the board's physical wiring has not been verified.

Use the photos to locate the **Xbox pads**. The `GP` numbers in those photos belong to a Raspberry Pi Pico. Use the Flipper numbers below. Check the board markings against your revision, especially on Phat boards. For Corona use the SPI illustration. Some revisions differ around `R2C10` near `J2C3`. If the board differs from the reference, verify its routing before proceeding. Photo credits go to **@Absolucyyy** for Phat and **WeekendModder.com** for Trinity and Corona.

> [!CAUTION]
> **Leave debug pad 11 disconnected.** It carries a power control signal (`EXT_PWR_ON_DBG`). Debug pad **12** is ground. Use **flash pad 6** for ground on the seven-wire harness. On Phat boards, look for **J1D2** for flash access.

Check the connector drawings for [Xenon, p. 56](https://xbox360hub.com/wp-content/uploads/2021/02/Xbox_360_Xenon_Schematic.pdf#page=56), [Zephyr A, p. 56](https://xbox360hub.com/wp-content/uploads/2021/03/Xbox_360_Zephyr_A_Schematic.pdf#page=56), [Falcon, p. 58](https://xbox360hub.com/wp-content/uploads/2021/02/Xbox_360_Falcon_Schematic.pdf#page=58), [Jasper, p. 58](https://xbox360hub.com/wp-content/uploads/2021/06/Xbox_360_Jasper_Schematic.pdf#page=58), [Trinity, p. 59](https://xbox360hub.com/wp-content/uploads/2021/06/Xbox_360_Trinity_Schematic.pdf#page=59) or [Corona Waitsburg, p. 62](https://xbox360hub.com/wp-content/uploads/2024/05/Xbox_360_Corona_Waitsburg_Schematic.pdf#page=62).

### Count from pad 1 on each header

1. Find the square pad or pin 1 mark on the first footprint. Rotate the drawing until it matches the board. In the drawing pad **1** is at the upper right, with **2** to its left.
2. Odd numbers run down the right and even numbers down the left. The empty position opposite **9** or **13** is a second orientation check. The `×` in the drawing marks this gap.
3. Repeat on the other header independently. Looking through the board from the opposite side reverses the layout. If the square pad and missing position disagree, stop and recheck the viewing side.

![Xbox flash header with five connections and debug header with two connections. The colored boxes show the matching Flipper pin for each layout.](xbox-headers.svg)

[Open full size](xbox-headers.svg) · Original PicoFlasher drawings for the [9-pin header](../../picoflasher/docs/xbox_9pin.svg) and [13-pin header](../../picoflasher/docs/xbox_13pin.svg)

## Connect the seven wires

Keep the cable short and secure it so it cannot pull on a solder pad. Start with ground. Use the **header name and pad number** together. Both headers use a pad numbered 6 for different purposes. The colors match the diagrams and are optional.

| Xbox header | Pad | Signal | SPI1 · recommended | GPIO | Color |
| --- | ---: | --- | --- | --- | --- |
| Flash · 9-pin | **6** | `GND` · common ground | **F8** GND | **F8** GND | Yellow |
| Flash · 9-pin | **1** | `SPI_MOSI` · data to Xbox | **F2** A7 | **F16** C0 | Black |
| Flash · 9-pin | **2** | `SPI_SS_N` · chip select | **F7** C3 | **F6** B2 | Brown |
| Flash · 9-pin | **3** | `SPI_CLK` · clock | **F5** B3 | **F7** C3 | Red |
| Flash · 9-pin | **4** | `SPI_MISO` · data to Flipper | **F3** A6 | **F15** C1 | Orange |
| Debug · 13-pin | **5** | `SMC_RST_XDK_N` · reset | **F6** B2 | **F5** B3 | Green |
| Debug · 13-pin | **6** | `SMC_DBG_EN` · debug enable | **F4** A4 | **F4** A4 | Blue |

**Quick SPI1 check.** Start at F2 and follow the Flipper sockets in order. F2 and F3 go to flash pads 1 and 4. F4 goes to debug pad 6. F5 goes to flash pad 3. F6 goes to debug pad 5. F7 and F8 go to flash pads 2 and 6. Each socket from 2 to 8 should have exactly one wire.

> [!CAUTION]
> Black carries **MOSI** in this diagram. Yellow is **ground**. Leave flash pad **5** and debug pads **7, 8 and 13** unconnected. These carry power. Leave every other unused pad open as well.

For a wire-by-wire view, open the [SPI1 signal map](wiring-spi1.svg) or [GPIO signal map](wiring.svg). Only the first group of seven connections is needed for flash access. [UART](../README.md#kernel-and-smc-debug-uart) and [SMBus](../README.md#optional-smbus-wiring) are separate functions that can reuse pins.

## Check before applying power

- [ ] With all power removed, check each lead end to end with a meter. Check for solder bridges and unintended shorts between adjacent pads, ground and supply rails.
- [ ] Confirm that F8 reaches **flash pad 6** and F4 reaches **debug pad 6**. Verify the clock, select and reset against the same column.
- [ ] Confirm the board signals are compatible with [3.3 V Flipper logic](https://docs.flipper.net/zero/gpio-and-modules). Use appropriate level conversion if required. If unsure, leave the Flipper disconnected until you have verified the levels.
- [ ] Confirm that the cable has exactly seven wires and no power connection. Secure the board and cable, then connect the Xbox's own PSU. **Leave the Xbox switched off in standby** for flash operations.

## Make the first backup

1. Start **Apps → GPIO → ZeroFlasher360**. The same seven connections are available on the Flipper under **Settings → Wiring & speed → Wiring diagrams**. **OK** cycles boards, **Left/Right** previews layouts and **Up/Down** scrolls. Previewing a diagram leaves the selected layout unchanged.
2. Open **Console info → Connected console**. At **Confirm wiring**, follow the on-screen button label for **SPI1** or **GPIO**. The app tests read speeds using only the selected pins. Check the detected media and capacity before continuing.
3. Choose **Read → Console to SD**. Allow space for two full images plus 1 MiB. Check the [backup size for your flash type](../README.md#read-flash-to-the-card) before you start. The app reads twice, compares the data and verifies the saved file.
4. Wait for **Saved and verified**. Keep the `.nand` or `.emmc` image and matching `.verified` receipt together under `/ext/apps_data/zeroflasher360/`. Copy both to a separate safe location. The receipt records the backup checks. An imported file or a J-Runner capture has no such receipt.
5. Run **Verify → Console vs SD** to compare the saved file against a fresh console read. If any byte differs, stop before considering a write. Exit the operation and remove power from both devices before disconnecting wires.

Prefer to save the reads on a PC? Close qFlipper, connect a USB data cable and choose **Read → Console to J-Runner**. Wait for PicoFlasher detection, then perform two full reads and compare them. This path does not save a backup to the card. See the [Trinity walkthrough](trinity-jrunner.md) for the PC steps.

## If the check fails

| Symptom | Check first |
| --- | --- |
| No flash or all ones | Verify standby power, common ground, pad 1 orientation, chip select, debug enable and reset. Check that you chose the correct layout. |
| Configuration changes or reads disagree | Power down, inspect solder joints and shorten loose leads. Use **Settings → Wiring & speed → Retest speed** after changing cables or consoles. |
| The test selects a lower speed | Let the app use the passing rate. It caches one result per layout until exit. An unstable read can trigger a slower retest. Writes are never replayed automatically. |
| J-Runner cannot see PicoFlasher | Close other serial clients, check the USB data cable and start a J-Runner transfer on the Flipper. The home screen does not start the bridge. |
| A write stopped | Keep the SD files and leave the console off. Use **Settings → Recovery** and follow the [SD write](../README.md#check-an-interrupted-sd-write) or [PC write](../README.md#recover-pc-writes) instructions. |

[Speed test details](../README.md#speed-profiles) · [Backup sizes and resume](../README.md#read-flash-to-the-card) · [Restore and external BIN checks](../README.md#restore-a-backup-or-write-a-full-image)
