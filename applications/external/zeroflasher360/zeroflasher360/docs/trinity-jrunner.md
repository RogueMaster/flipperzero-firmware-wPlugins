<!-- SPDX-License-Identifier: GPL-2.0-only -->

# Read and write a Trinity NAND with ZeroFlasher360 and J-Runner

Use [ZeroFlasher360 0.1](https://github.com/RaggedBlade/ZeroFlasher360/releases/tag/0.1) for this procedure. Verify your firmware’s `.fap` file against `SHA256SUMS.txt` before installing it. The sequence is two matching original reads, preservation of those originals, a deliberate write, then an independent complete readback comparison.

Physical Trinity GPIO/NAND operations and Windows J-Runner interoperability remain unqualified. J-Runner writing is explicitly experimental. Establish reliable matching reads before attempting write qualification on a bench target.

## Prepare the PC and Flipper

Use a Windows PC with the complete [J-Runner with Extras package](https://github.com/J-Runner-With-Extras/J-Runner-with-Extras/releases/tag/V3.4.0-r8). The protocol review used an earlier client, [J-Runner source revision 24083e4](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs).

Keep the Flipper microSD installed and leave room for original backups and undo journals. Close qFlipper, serial terminals and other applications using the Flipper COM port. Open **Apps → GPIO → ZeroFlasher360**. See [installation](../../README.md#download-and-install) to choose the build for your firmware.

## Choose a wiring layout

We recommend [SPI1](wiring-spi1.svg) for hardware-controlled transfers on pins 2–8. [GPIO](wiring.svg) uses software timing on pins 4–8, 15 and 16. Use one column for all seven wires. The [illustrated guide](wiring.md) shows how to orient the Flipper and both Xbox headers.

Disconnect the Xbox PSU and power off/unplug the Flipper before soldering or changing wires. Identify pad orientation with the [Trinity board photo](https://consolemods.org/wiki/File:TrinityPicoFlasherWiringDiagram.png). Pad numbers are relative to the header's pin 1 marking.

| Trinity pad | Signal | SPI1 pin | GPIO pin |
| --- | --- | --- | --- |
| J2C1 pad 1 | SPI MOSI | 2 — PA7 | 16 — PC0 |
| J2C1 pad 2 | SPI chip select | 7 — PC3 | 6 — PB2 |
| J2C1 pad 3 | SPI clock | 5 — PB3 | 7 — PC3 |
| J2C1 pad 4 | SPI MISO | 3 — PA6 | 15 — PC1 |
| J2C1 pad 6 | Ground | 8 — GND | 8 — GND |
| J2C3 pad 5 | SMC reset | 6 — PB2 | 5 — PB3 |
| J2C3 pad 6 | SMC debug enable | 4 — PA4 | 4 — PA4 |

Leave Flipper power pins 1 and 9 disconnected from the Xbox. The console uses its own PSU. Verify compatible signal voltage; the [Flipper GPIO interface operates at 3.3 V](https://docs.flipper.net/zero/gpio-and-modules). Check continuity and adjacent-pad shorts before powering either device.

Power the Flipper, then connect the Xbox PSU while leaving the console switched off in standby. Do not boot the Xbox during NAND access.

## Guided setup

1. Choose **Read → Console to J-Runner** for a read-only session or **Write → J-Runner to console** to prepare for an experimental write.
2. At **Confirm wiring**, follow the button labels. Choose **SPI1** if you wired the SPI1 column (clock on pin 5) or **GPIO** for the GPIO column (clock on pin 7). Press **Back** if you need to check the wiring.
3. The first console operation [tests the speed](../README.md#speed-profiles) with repeated reads. The app remembers the fastest matching result per wiring layout until exit. After changing cables or consoles, restart the app or choose **Settings → Wiring & speed → Retest speed** with the correct wiring layout selected.

To check the hardware separately, choose **Console info → Connected console**. Expect a 16 MiB NAND. The [J-Runner detector](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L498) groups `00023010` with both Jasper and Trinity. Stop if detection fails.

| Selected direction | Next step |
| --- | --- |
| **Console to J-Runner** | USB opens immediately with writes disabled. Complete the two original reads below. No SD copy is saved. |
| **J-Runner to console** | The app reads the current NAND twice, verifies the SD copy and saves its `.verified` receipt. Review the backup filename. At **Allow PC writes?**, choose **Enable** to allow experimental PC writes or **Cancel** to stop. Keep this session open through the original reads, write and readback. |

If the backup fails or you cancel, PC writes stay disabled. Keep the displayed image, for example `/ext/apps_data/zeroflasher360/Xbox-<id>/Original.nand`, and its `.verified` file together. Copy both to a safe location. This captures the current contents, so preserve any older originals. After the session, use [Name console](../README.md#label-backups-from-several-consoles) to label the console.

USB reconnects as one command port. ZeroFlasher360 advertises PicoFlasher protocol 5 with VID `600D` and PID `7001`. Confirm J-Runner identifies a PicoFlasher before continuing.

## Read the original twice

In J-Runner, set **Reads** to **2**, then click **Read NAND**. The read log identifies the output location for `nanddump1.bin` and `nanddump2.bin`.

Check all four conditions before writing.

- Both reads finish without errors or interrupted transfers.
- Each raw file is **17,301,504 bytes**, or 16.5 MiB including spare/ECC.
- The two complete files have identical hashes.
- J-Runner identifies the image as a Trinity.

Substitute your file paths in PowerShell to compare SHA-256 hashes.

```powershell
Get-FileHash -Algorithm SHA256 -Path "C:\Trinity\nanddump1.bin","C:\Trinity\nanddump2.bin"
```

If a read-only USB session loses the flash link, the Flipper can retest at a lower speed after that session ends. Keep the interrupted output separate. Reopen **Read → Console to J-Runner** and start the full read again. Only **Read → Console to SD** can resume a saved partial dump.

If the files differ, stop and resolve the wiring, clock or read errors before writing. Copy both accepted originals into a separate backup folder. Keep a second copy away from the working directory so subsequent reads cannot overwrite them.

If you only need a backup, wait for J-Runner to finish and press **Back** on the Flipper. If you started in read-only mode and now want to write, close that session with **Back** and choose **Write → J-Runner to console**. The app reuses the speed test but still makes a new verified backup before you choose **Enable**.

## Select the complete image

Use an image intended for this exact motherboard, such as its original dump or a correctly built complete `updflash.bin`. This procedure covers full-image NAND writes; XeLL/ECC partial-image flashing needs its own image and range steps. A dump from another console is not a substitute for this console's original.

J-Runner r8 streams this full write and uses five-second serial timeouts. The Flipper’s 12-second deadline applies only to individual write and erase commands. A passing read test cannot guarantee a successful write. See [USB timing and recovery](jrunner-progress.md).

## Optional offline handoff

For J-Runner r8, leave the console disconnected and copy the complete raw `.bin` to `/ext/apps_data/zeroflasher360/` under a new name. A 16 MiB Trinity image with spare bytes is **17,301,504 bytes**. Use **Verify SD image** to compare its SHA-256 with the PC file. Preserve your original and its receipt. **Write → J-Runner to SD** [cannot accept r8’s write stream](../README.md#capture-a-full-image-from-j-runner).

Later, use **Write → SD to console** with the correct Trinity in standby. Review the backup, changed blocks, skipped blocks and estimated time before confirming. To recheck the completed write from the Flipper, choose **Verify → Console vs SD**, select the exact intended BIN and confirm **Compare**.

## Write and independently verify

Load the intended image into J-Runner's source field and click **Write NAND**. The app handles block erasure, durable original-data journaling and programmed-page verification. Keep USB, microSD and console standby power connected until the operation has ended.

J-Runner's **Write Successful** message alone is insufficient. Always compare a complete readback. After a timeout or interruption, wait for the Flipper to stop and follow [the recovery checks](jrunner-progress.md#check-the-result-before-booting) before retrying.

After a successful write, keep the existing session open. Use a fresh output folder so J-Runner cannot overwrite your originals. Read the entire NAND. Compare the readback to the exact file you selected for writing. J-Runner can automatically load the newly read file into the source field.

For a normal full-image **Write NAND** without ECC recalculation, both files should match byte for byte. Use your actual file paths.

```powershell
Get-FileHash -Algorithm SHA256 -Path "C:\Trinity\image-to-write.bin","C:\Trinity\readback.bin"
```

Investigate any mismatch before booting the console. When the PC is finished, press **Back** on the Flipper to end the USB session. Keep any undo journals. Disconnect the Xbox PSU before changing or removing wiring.

## If a write fails

Keep a copy of the entire `/ext/apps_data/zeroflasher360/` folder, including hidden files. Preserve every `mini_usb_####.undo` journal, its `.undo.state` checkpoint and the shared `.usb-sequence` file. Automatic recovery requires the checkpoints. **Settings → Recovery → Undo PC writes** can restore them on the same console, newest journal first. Check your records to confirm the originating motherboard. Multiple consoles share the same flash configuration.

Keep standby power available while recovery is running and retain the journals afterward so an interrupted recovery can be retried. Re-establish a stable connection before another attempt. [Undo behavior and safeguards](../README.md#recover-pc-writes).

## Scope of automation

ZeroFlasher360 can test the connection, verify a microSD backup and set up the programmer. Stock J-Runner still needs the operator to choose an image and initiate its PC-side read/write/readback operations. The app does not receive confirmation that J-Runner saved a PC file successfully, and it cannot infer a correct image or a successful final comparison from the USB command sequence alone.

The speed test samples only part of the device. Full reads and independent comparisons still matter. The app never writes test data to the NAND.
