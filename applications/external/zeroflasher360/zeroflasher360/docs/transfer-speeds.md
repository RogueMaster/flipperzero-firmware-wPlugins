<!-- SPDX-License-Identifier: GPL-2.0-only -->

# Transfer speeds and troubleshooting

**Reading a saved file?** The Flipper only uses the microSD card and USB. Changing the SPI clock or rewiring the console cannot speed up **Read → SD to J-Runner**.

**Reading a console?** The wiring, flash controller and selected clock also affect the result. A verified SD backup includes two console reads and a check of the saved file. Allow more time than for one read into J-Runner.

## Check a slow SD transfer

You can do this without connecting an Xbox. Use a saved image you can compare with the original.

1. Connect the Flipper to your PC with a USB data cable. Close qFlipper and other apps using the serial port.
2. Open **Settings → Diagnostics → USB speed test**. Select the image and share it. You can also use [Read → SD to J-Runner](../README.md#read-a-saved-sd-image-in-j-runner).
3. In J-Runner, check that PicoFlasher appears. Choose a fresh output folder, set the read count to **1** and select **Read NAND**. For a full big-block image, select the full dump if prompted.
4. Wait for J-Runner to finish. Record its elapsed time. Press **Back** on the Flipper and open **Settings → Diagnostics → Last transfer** before starting another operation.
5. Compare the size and SHA-256 of the PC copy with the original over the same range. A different filename is fine. If the hashes differ, keep the original and investigate the mismatch before using the copy.

For a cable comparison, keep the same PC, USB port, Flipper, card and image. Change only the cable. If times vary, run three reads with each cable and compare the middle times. Two reads of a saved file cannot confirm that the console itself reads consistently.

### Compare the files on Windows

After ending USB sharing, use qFlipper to copy the original image from the microSD card into a separate folder on your PC. In PowerShell, run `Get-FileHash -Algorithm SHA256 -LiteralPath 'C:\Backups\original.nand'` once for each file, replacing the example path with the actual path. Compare the **Hash** values. A full raw dump includes the spare bytes, so a partial dump or a copy with the spare bytes removed will give a different result.

### Read the results

| What you see | What to check next |
| --- | --- |
| J-Runner takes longer than the Flipper’s **Time** | The Flipper measures the transfer itself. Check the read count and how much time the PC spends before and after the stream. |
| **SD wait** takes up a large part of the transfer | The USB sender often waited for the next buffer. Run **Settings → Diagnostics → SD speed test → Read** on the same image. Card access and time waiting for the Flipper to schedule the read can both contribute. |
| **SD wait** is low but both times are long | Most card reads overlapped with USB. Try a different cable, then a different port, keeping the other conditions the same. A low value alone cannot identify the cause. |
| **Batch** is small | The app chooses how many pages to read at once based on available memory. A small batch means more file reads. If the app reports insufficient memory, close other apps or restart the Flipper. |

The Flipper prepares the next group of pages while sending the previous one. For example, a 16 MiB NAND image contains 32,768 raw pages. At **Batch 16**, the Flipper can fetch those pages in 2,048 file reads. J-Runner still receives the same page data and status bytes. A larger batch does not change the image or the number of NAND passes.

## What times are realistic?

These are individual observations for **one 16.5 MiB raw file**, including spare bytes. The saved-file measurements used a Momentum Flipper Zero and real microSD and USB transfers. None measured a wired Xbox.

| Operation | Observed time | What it tells you |
| --- | ---: | --- |
| SD to Windows J-Runner, one read | 1 min 26 s | An earlier version, before buffered SD reads. A comparable Windows time for the buffered version is still unavailable. |
| SD to a Mac, one read saved to disk | 40.48 s before buffering, 23.80 s with buffering | Same Mac, cable, card and image. Both copies matched the original SHA-256. The Mac receiver used J-Runner’s read pattern. Windows J-Runner may give different results. |

A separate simulation on the Flipper took **43.85 s** for one read and **282.60 s** for a protected page-by-page write. Including a separate full readback brought that write to **326.77 s**. The simulation used the card to stand in for the flash chip and excluded the initial console speed check and backup. These figures explain why published read and write times can differ so much. They cannot predict a console transfer or establish a comparison with physical PicoFlasher hardware.

## Console speed and wiring

Choose the [wiring layout](wiring.md) you actually connected. SPI1 offers the highest clock options. The app compares repeated samples with a slow baseline and selects the fastest reliable result it measured. After changing wires or consoles, use **Settings → Wiring & speed → Retest speed**.

These estimates show the **minimum time spent clocking data and commands** for a 16 MiB NAND. The model counts 389,021,696 clocks for one read and 1,916,403,712 for a protected write, including reads to save and check the original data and verify changes. Divide the clock count by the clock rate in Hz to get seconds.

| Selected clock | One read | Protected write |
| --- | ---: | ---: |
| 4 MHz | 97.26 s | 479.10 s |
| 8 MHz | 48.63 s | 239.55 s |
| 16 MHz | 24.31 s | 119.78 s |
| 32 MHz | 12.16 s | 59.89 s |

Actual operations also spend time waiting for flash, processing commands, accessing the card and transferring data over USB. Some work overlaps. The table excludes the initial backup and a separate final readback. **Only use 32 MHz if the app selects it for your wiring.** Use the [automatic speed check and fallback](../README.md#speed-profiles) and compare complete reads before writing.

## Why a write can pause

[J-Runner r8](jrunner-progress.md#what-the-pc-expects) streams full console writes from address zero and waits for one final status. Individual write commands get a reply after each page or sector. At the start of a NAND block the Flipper saves the original block, checks it against the console and verifies the erase. The first page can therefore take longer than the rest. For eMMC, the Flipper saves the original sector before each overwrite.

If the PC reports success while the Flipper still shows activity, let the Flipper finish. **Verify the entire intended range before booting.** See [J-Runner write timing and recovery](jrunner-progress.md#check-the-result-before-booting) for what to do after a timeout or interruption.
