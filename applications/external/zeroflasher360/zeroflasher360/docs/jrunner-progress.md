<!-- SPDX-License-Identifier: GPL-2.0-only -->

# J-Runner write timing

**Write → J-Runner to console** is experimental. At **Allow PC writes?**, check the verified SD backup filename and choose **Enable** or **Cancel**. Keep a verified original backup, retain the undo journal and independently compare the whole programmed image before booting. Windows driver timing and writes to a physical console still require validation.

> [!WARNING]
> **A passing read test cannot guarantee a timely write.** With the 250 kHz software fallback, the estimated read delays for the first write to a 256- or 512-page NAND block are about 38 or 75 seconds. Both exceed the Flipper’s 12-second deadline for a single USB write. Avoid live PC writes under these conditions. See the [timing model](picoflasher-parity.md#deliberate-differences-and-limits).

## What the PC expects

ZeroFlasher360 reports PicoFlasher protocol v5. The following differences come from source review. Windows and live console testing are still pending.

| J-Runner client | Writes | Status timeout |
| --- | --- | --- |
| [V3.4.0-r8](https://github.com/J-Runner-With-Extras/J-Runner-with-Extras/blob/V3.4.0-r8/J-Runner/Classes/PicoFlasher.cs#L690-L745) | Streams NAND or eMMC writes starting at zero. Other starting addresses use individual commands. | Uses [five-second serial timeouts](https://github.com/J-Runner-With-Extras/J-Runner-with-Extras/blob/V3.4.0-r8/J-Runner/Classes/PicoFlasher.cs#L343-L346). A [timed-out read raises an error](https://github.com/J-Runner-With-Extras/J-Runner-with-Extras/blob/V3.4.0-r8/J-Runner/Classes/PicoFlasher.cs#L243-L263). |
| [Earlier revision `24083e4`](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L352-L368) | Waits for a four-byte status after each page or sector. | Can interpret an incomplete reply as zero and report success after a timeout. |

**Write → J-Runner to SD** accepts only individual commands. It rejects r8’s full write stream. [Copy the complete BIN to microSD](../README.md#capture-a-full-image-from-j-runner) instead.

For live console writes, the Flipper performs extra checks. The first write to a NAND block takes extra time because the app captures the original block, saves it to microSD, checks the saved record against the console and verifies the erase. It uses a temporary whole-record buffer when available and smaller batches when memory is tight.

## What the Flipper sends

**Streamed console writes** return one final status after the host’s one-byte trailer, or an earlier error. The Flipper sends no timed partial replies on this path. The individual-command deadline does not apply to a stream. A slow operation can still exceed the PC’s timeout.

For **individual console writes and erases**, the app can send one leading zero byte at each of 3, 6 and 9 seconds while work continues. The last byte determines success or failure. The app completes a success reply only after verification. At the 12-second work deadline, it attempts to return an error, requests cancellation and ends the session. These intervals cannot guarantee that the host receives each byte on time.

## Check the result before booting

**A timeout leaves the result uncertain.** The Flipper’s **Page checks only** count tells you how many page or sector writes it confirmed. Repeated writes count again, so the number alone cannot establish that the whole image arrived.

1. Wait for the Flipper to finish. If the connection drops or you press **Back**, a page already in progress can still finish. Keep the Xbox in standby. Preserve the verified backup and receipt, all `.undo` journals, their `.undo.state` checkpoints and the hidden `.usb-sequence` file.
2. Read the programmed range back from the **console** into a fresh PC file. Use **Read → Console to J-Runner** if you need to reconnect. Compare it with the image you intended to write, including the NAND spare bytes. **SD to J-Runner** would only read the saved file again.
3. If you have the intended full image on the card, you can instead use [Verify → Console vs SD](../README.md#verify-and-check-flash-health). This covers the full raw NAND or the 48 MiB eMMC system area. Compare any data written beyond that area separately on the PC.
4. If the result differs or the write was interrupted, leave the console off and open **Settings → Recovery → Check PC write**. **Clear** only dismisses the reminder. Review [how to recover PC writes](../README.md#recover-pc-writes) before retrying.

[Why a write can pause](transfer-speeds.md#why-a-write-can-pause) · [Trinity setup and recovery steps](trinity-jrunner.md)
