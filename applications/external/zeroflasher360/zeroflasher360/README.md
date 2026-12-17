<!-- SPDX-License-Identifier: GPL-2.0-only -->

# ZeroFlasher360

ZeroFlasher360 reads and writes Xbox 360 NAND and eMMC on a Flipper Zero running official firmware or Momentum. Save images to microSD without a PC or connect to J-Runner over USB.

**Physical GPIO and console writes still need validation.** A power loss, wiring fault or incorrect image can prevent the console from booting. Preserve independent originals and compare two complete reads before writing.

## Install

[Choose the download for your firmware](../README.md#download-and-install) or [build it locally](#build-and-scope). Use the **OFW** file for official Flipper firmware and the **Momentum** file for Momentum. Copy the downloaded `.fap` directly to `/ext/apps/GPIO/` on the microSD card and open **Apps → GPIO → ZeroFlasher360**. Install just one copy. If the loader reports an API mismatch, check the download and rebuild with the SDK for your installed firmware.

ZeroFlasher360 stores backups and recovery files in `/ext/apps_data/zeroflasher360/`. In qFlipper, `/ext/` means **SD Card**. Keep a separate copy of the entire folder, including receipts, journals and checkpoints.

## Try a saved image

You can try the app with the Xbox disconnected. Copy a saved image into `/ext/apps_data/zeroflasher360/`, choose **Console info → Open SD image**, then press **OK → Verify SD image** to calculate its SHA-256. Compare it with the original file on your computer.

## Start here

| Home screen | What to do |
| --- | --- |
| **Read** | **Console to SD** [saves a verified backup](#read-flash-to-the-card). **Console to J-Runner** reads the connected console. **SD to J-Runner** [shares a saved dump](#read-a-saved-sd-image-in-j-runner) over read-only USB. |
| **Write** | **SD to console** [opens a full image](#restore-a-backup-or-write-a-full-image) for review. **J-Runner to console** verifies a new SD backup before you enable USB writes. **J-Runner to SD** [requires individual page or sector writes](#capture-a-full-image-from-j-runner). For r8, copy the BIN directly to the card. |
| **Verify** | **Console vs SD** checks the connected flash. **Compare images**, **Flash health** and **Audit backups** [check saved images](#verify-and-check-flash-health). |
| **Console info** | **Connected console** detects the flash. [My consoles](#my-consoles) groups backups. **Open SD image** [shows a saved dump](#use-a-microsd-card-without-a-pc) without a console. Press **OK** for available file actions. |
| **Settings** | [Choose wiring or retest speed](#speed-profiles), review interrupted writes, use [Diagnostics and Preferences](#diagnostics-and-preferences), or open **Quick help**. |

Open **Settings → Recovery** to check a pending SD write or undo PC writes. **Settings → About** shows the app name, description, version and [RaggedBlade’s GitHub repository](https://github.com/RaggedBlade/ZeroFlasher360). Press **OK** or **Back** to return.

**Up/Down** moves the selection. Read the hint for the highlighted row and press **OK** to choose it. **Right** opens submenus only. **Left** or **Back** returns to the parent menu. **Back** exits from home or requests cancellation during an operation.

### Read a saved SD image in J-Runner

1. Connect the Flipper to the PC over USB. No console or GPIO wiring is needed. Close other apps using the Flipper serial port.
2. Choose **Read → SD to J-Runner** and select a saved image. Check its filename and board. Press **OK** to share it read-only.
3. In J-Runner, select a fresh output folder, check that PicoFlasher is detected and choose **Read NAND**. If prompted for a big-block NAND, choose the full dump for a complete copy.
4. Wait for J-Runner to finish. Press **Back** on the Flipper to end sharing. Check the PC copy against the original file before relying on it. Two reads in this mode read the same saved file.

At 100%, **Time** shows the Flipper's transfer duration. Open **Settings → Diagnostics → Last transfer** after leaving USB or enable detailed progress to see the additional measurements. **Batch** shows how many pages the app requests per SD read. **SD wait** shows the percentage of transfer time the USB sender spent waiting for the next buffer. A low value means most SD work overlapped with USB. See [how to interpret the results and compare cables](docs/transfer-speeds.md#read-the-results).

The shared source can be a full raw NAND with spare bytes or a 48 MiB eMMC system image. Use `.nand`, `.emmc` or `.bin`. A matching backup receipt can supply the flash configuration. Otherwise, the reader reports a compatible configuration based on the file size, layout and available board information. It rejects ambiguous NAND layouts and partial big-block images. The configuration is for USB reads only. It grants no restore permission.

J-Runner can report an eMMC initialization error because the image contains no physical card registers. The file reader serves the saved sectors directly. It never writes to the image or accesses a connected console.

### Capture a full image from J-Runner

> [!IMPORTANT]
> **J-Runner r8 cannot use this capture mode in 0.1.** It [streams writes from address zero](docs/jrunner-progress.md#what-the-pc-expects). The Flipper accepts only individual page or sector commands for SD capture. If you see **Capture refused**, repeating the same r8 transfer will not help.

With r8, copy the complete `.bin` directly to `/ext/apps_data/zeroflasher360/` under a new name. Keep the original backup and its receipt untouched. Run **Verify SD image** and compare the SHA-256 with the PC file. A copied BIN follows the [external image checks](#restore-a-backup-or-write-a-full-image).

For a client that sends **individual pages or sectors**, use the following steps.

1. Connect only USB. Close other serial clients. Choose **Write → J-Runner to SD**, then select the target flash type and capacity. You can start with an empty card. The Flipper creates a new numbered file. On Momentum, allow space for one new image plus 1 MiB. On official firmware, allow space for two new images plus 1 MiB while the app copies and verifies the capture.
2. Check the target and raw file size, then press **Start**. Use **Write NAND** with a complete image of that size in J-Runner. Leave the cable connected. The app expects every NAND page including spare, or all 98,304 sectors of the eMMC system area, in order starting at zero.
3. Wait for **Saved in app data** on the Flipper. Check the displayed `JRunner-####.bin` under `/ext/apps_data/zeroflasher360/`. Before using **Write → SD to console**, confirm the saved file matches your intended output. The normal external BIN checks, verified recovery backup and confirmation still apply.

The older [NAND and eMMC writers at revision `24083e4`](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L847-L1230) send individual payloads and wait for a status. They provide no final host hash. The app syncs and rereads its new file and compares SHA-256 with the received stream. This does not establish that the PC chose the right image or that it will boot. No console backup receipt is created.

Partial writes, repeated or skipped addresses, erases and bulk-write commands are unsupported in capture mode. An interrupted capture can leave a numbered `.part` file or, on official firmware, an incomplete `.bin`. Only use the new file after the Flipper reports **Saved in app data** and you have compared it with the intended PC image. If the final check fails, keep the file aside and do not program it. Do not rely solely on J-Runner's success message. No console pins are used. The Flipper advertises the selected geometry. It has no physical eMMC registers to report, so J-Runner may print an initialization warning for eMMC. A `.bin.part` marker blocks restoration while the final BIN is unverified. Keep interrupted files aside. Restart from zero with a compatible client or copy the complete PC file directly. Windows capture testing remains pending.

### Connect a console to J-Runner

Choose the transfer direction. At **Confirm wiring**, follow the on-screen labels. [SPI1](docs/wiring-spi1.svg) uses clock pin 5 and [GPIO](docs/wiring.svg) uses clock pin 7. **OK** selects the suggested option, initially SPI1. **Right** selects the other option. The app remembers your choice and [tests the speed automatically](#speed-profiles) before it opens USB.

- **Read → Console to J-Runner** opens USB with writes disabled. Read twice and compare on the PC. This mode saves no SD copy.
- **Write → J-Runner to console** backs up the current NAND or the 48 MiB eMMC system area to microSD. Check the verified backup filename. At **Allow PC writes?**, choose **Enable** to allow experimental writes or **Cancel** to stop. Keep this session open for both original reads, the write and an independent full readback.

[Trinity walkthrough](docs/trinity-jrunner.md) · [USB reply timing](docs/jrunner-progress.md) · [Transfer speeds](docs/transfer-speeds.md) · [PicoFlasher feature comparison](docs/picoflasher-parity.md)

## SPI wiring for NAND and 4 GB eMMC

Start with the [illustrated wiring guide](docs/wiring.md) for the Flipper top view, numbered Xbox headers, board references and first read. The diagrams below group wires by signal.

On the Flipper open **Settings → Wiring & speed → Wiring diagrams**. **OK** cycles Trinity, Corona and Phat. **Left/Right** changes the displayed wiring layout. **Up/Down** scrolls the seven connections. F numbers are Flipper pins and the number after the dot is the Xbox pad. On the reviewed Phat boards the flash header is `J1D2` and the debug header is `J2B1`. Confirm the revision using the references below. Viewing the guide leaves the active wiring setting unchanged.

Choose **SPI1** for hardware-controlled transfers using pins 2–8. The **GPIO** option uses software timing on pins 4–8, 15 and 16. Use the same column for all seven wires and select the matching option in the app.

Disconnect the console PSU and switch off the Flipper before soldering or changing wiring. Verify pad orientation, continuity, adjacent-pad shorts and signal voltage with suitable test equipment before connecting the Flipper. Share ground and use appropriate level conversion if the target’s logic levels are incompatible with 3.3 V. Leave both Flipper power pins and all Xbox power pads disconnected. Power the console from its own PSU in standby during SPI operations, with the console switched off. See the [Flipper Zero GPIO photo and pin numbering](https://docs.flipper.net/zero/gpio-and-modules) and [PicoFlasher v4.2 wiring](https://codeberg.org/hax360/PicoFlasher/src/tag/v4.2/README.md).

![Recommended SPI1 wiring](docs/wiring-spi1.svg)

[GPIO wiring diagram](docs/wiring.svg)

| Photo wire | Xbox signal | Xbox pad | Pico photo label | SPI1 pin | GPIO pin |
| --- | --- | --- | --- | --- | --- |
| Orange | `SPI_MISO` | 9-pin header, pad 4 | GP16 | **3** (`PA6`) | **15** (`PC1`) |
| Brown | `SPI_SS_N` | 9-pin header, pad 2 | GP17 | **7** (`PC3`) | **6** (`PB2`) |
| Red | `SPI_CLK` | 9-pin header, pad 3 | GP18 | **5** (`PB3`) | **7** (`PC3`) |
| Black | `SPI_MOSI` | 9-pin header, pad 1 | GP19 | **2** (`PA7`) | **16** (`PC0`) |
| Blue | `SMC_DBG_EN` | 13-pin header, pad 6 | GP20 | **4** (`PA4`) | **4** (`PA4`) |
| Green | `SMC_RST_XDK_N` | 13-pin header, pad 5 | GP21 | **6** (`PB2`) | **5** (`PB3`) |
| Yellow or yellow-green | GND | 9-pin header, pad 6 | GND | **8** (GND) | **8** (GND) |

Use one Flipper pin column throughout. The linked motherboard photos show Pico pin labels and use black for MOSI. Count the Xbox pads from the pin 1 marking on each board. Check the [9-pin](../picoflasher/docs/xbox_9pin.svg) and [13-pin](../picoflasher/docs/xbox_13pin.svg) header drawings.

### Phat

The reviewed Xenon, Zephyr, Falcon and Jasper boards use `J1D2` for flash and `J2B1` for debug. Leave debug pad 11 disconnected. It controls power. Check the numbered pads against the [Phat reference photo](https://consolemods.org/wiki/File:PhatPicoFlasherWiringDiagram.png).

### Trinity

The 9-pin flash header is `J2C1` and the 13-pin debug header is `J2C3`. See the [Trinity reference photo](https://consolemods.org/wiki/File:TrinityPicoFlasherWiringDiagram.png).

### Corona, Waitsburg and Stingray

Match the revision to the `J2C1` and `J2C3` headers before soldering. This wiring uses the SPI service interface for both 16 MB NAND and 4 GB eMMC models with that interface. On 4 GB eMMC boards, SPI provides access to the 48 MiB system area. The 4 GB chip’s direct eMMC pins and crystal are left alone. [ConsoleMods motherboard diagrams](https://consolemods.org/wiki/Xbox_360:PicoFlasher#PicoFlasher_Usage).

[TheWeekendModder](https://weekendmodder.com/picoflasher) provides the board reference images, including Corona. The Phat artwork credits **@Absolucyyy**. Trinity and Corona credit **WeekendModder.com**.

## Speed profiles

Choose the actual wiring when prompted, or select it in **Settings → Wiring & speed** ahead of time. The app never probes both pin layouts. On the first console operation it tests only the selected wiring layout. Simply opening or sharing a saved SD image skips the test and leaves the console pins alone.

| Wiring choice | Harness | Nominal clock ceiling |
| --- | --- | --- |
| **SPI1 - recommended** | [SPI1 diagram](docs/wiring-spi1.svg) | 32 MHz using hardware SPI1. A console or cable may require much less. |
| **GPIO** | [GPIO diagram](docs/wiring.svg) | 4 MHz using software timing. CPU overhead reduces the actual rate. |

Wire with both devices powered off. To use SPI1, connect **3/PA6 → MISO, 2/PA7 → MOSI, 5/PB3 → CLK, 7/PC3 → SS, 4/PA4 → DBG, 6/PB2 → reset, 8 → GND** at the same Xbox endpoints as above.

The app reads the flash configuration and eight scattered pages twice at a nominal 250 kHz. Both passes must agree. It then checks each candidate rate twice against those bytes, stopping at the first failure. It chooses the fastest matching sample by elapsed time, including the slow baseline on the same pins. A tie favors the higher clock.

**Console info** shows the selected wiring and its tested clock. **Not tested** means the app still needs to check that wiring layout. **Connected console** reads the flash configuration and samples the header and SMC to identify the board family. An unreadable family stays unknown. **Last** shows the last result for that wiring, not a live connection indicator. Opening an SD file leaves it unchanged.

The app keeps one result per wiring layout in memory until exit. SD and USB operations share it, including comparisons, writes and recovery. If you change consoles or cables, check the selected wiring and choose **Settings → Wiring & speed → Retest speed** or restart the app. The USB link has no separate clock setting. The protocol’s `clock` command cannot exceed the tested console clock.

**If the link becomes unstable**, the app can close the failed read, check the same wiring again and try a strictly lower speed. Each retry requires the same flash configuration and a new matching baseline. At 250 kHz it stops. Local comparisons restart from the beginning. After a read-only J-Runner stream fails, restart the read in J-Runner once the session ends and the lower speed passes. The app never replays an erase, program or recovery operation.

A missing response, all ones, varying configuration, timeouts, unsupported flash and mismatched samples give different prompts. Treat wiring suggestions as checks. The app cannot identify a particular broken lead.

The test never programs or erases flash. Writes use the same clock ceiling as reads. The sample cannot predict write throughput or guarantee reliability across the entire flash. Keep independent backups and verify the complete readback. See [how clock speed affects transfer time](docs/transfer-speeds.md#console-speed-and-wiring).

### Progress and preflight

**Time** measures the current pass. **Step left** estimates that pass alone. **Est. left** includes the remaining passes through the next decision or completion. During backup this includes the second read and SD publication checks. The write preview uses observed read, comparison and hash times to estimate programming and verification, allowing two read-time equivalents per changed unit until actual programming data arrives. The forecast changes with SD performance and the distribution of changed blocks. It excludes time spent reading prompts. Resumed reads measure only new work. USB requests that specify a page count show progress against that count. Individual J-Runner page commands do not specify the final length. In that case the Flipper shows pages and speed, and J-Runner tracks overall progress.

The app checks contiguous RAM for the operation, available SD space for the staged and published backup, and pending SD recovery before enabling writes. The app runs a read-only speed test the first time you use each wiring layout. Backups also repeat a page read to catch an unstable connection. If a check fails, follow the displayed instructions before retrying. SD space for PC mode includes an allowance for one undo pass over the backup area. Repeated PC writes or writes outside the 48 MiB eMMC system area may require more space. Every undo record still has to be saved and verified before changing flash.

### Diagnostics and preferences

Open **Settings → Diagnostics** for these checks.

| Option | How it works |
| --- | --- |
| Last transfer | Shows the latest completed operation in this session. Timing covers the last measured phase. For SD export it includes the batch size and how long USB waited for data. |
| SD speed test | Choose **Read** to time the first 1 MiB of a selected image. **Both** creates an exclusive temporary file, writes and syncs 1 MiB, reads and checks it, then removes it. Allow 2 MiB free. The sample includes file I/O and verification work. |
| USB speed test | Select a dump, share it and run **Read NAND** in J-Runner. After the transfer, press **Back** to see the Flipper results. This measures SD through USB with a real receiver. |
| Console speed test | Confirm your actual SPI1 or GPIO wiring. This reruns the read-only link test and shows the selected speed and baseline. |
| Memory | Shows current free heap, largest contiguous block and the lowest free heap since startup. |
| Debug UART | [Open a serial log](#kernel-and-smc-debug-uart). |

In **Settings → Preferences**, press **OK** on a setting to toggle it. The label shows its current value. The app can suggest a wiring layout, remember the last image folder, show detailed progress and vibrate on completion. The wiring prompt still requires confirmation. Changing the suggestion does not switch the active wiring layout. To switch now, use **Wiring & speed**. No speed test results or write permissions persist. A missing or damaged `.zf-prefs` in `/ext/apps_data/zeroflasher360` restores defaults.

Detailed progress adds page counts when space permits and shows SD wait and batch size on a completed SD export. The app reserves USB working memory before switching away from the CLI. If there is no safe allocation even at one page per buffer, the app stays in normal USB mode. Close other apps or restart the Flipper if RAM is fragmented.

## Use a microSD card without a PC

### Verify and check flash health

- **Verify → Console vs SD** performs a read-only comparison. Select the intended full image, check the wiring layout and confirm **Compare** with the Xbox in standby. A match covers every physical NAND byte including spare or the 48 MiB eMMC system area. A mismatch reports the first differing page. This does not issue a restore receipt.
- **Verify → Flash health → Live** reads each page twice. **Reads** shows disagreements. Check wiring and retest speed before attributing unstable reads to failing flash. The live NAND scan retains raw pages with recoverable controller flags and reports how many pages were flagged. A fatal controller error stops the scan. Raw NAND also reports marked blocks, pages with ECC errors and likely remaps. eMMC exposes data only.
- **Flash health → SD** opens a saved image. For a recognized raw layout and readable console sample, choose **Trend** and select an older backup. Matching size, layout and full sample digest are required. The report counts newly marked blocks and changes in ECC page and likely remap counts. The app leaves both files unchanged.
- **Verify → Audit backups** checks images in `/ext/apps_data/zeroflasher360` and its Xbox folders, including truncated dumps. It compares SHA-256 with each available backup receipt and flags missing or malformed receipts and duplicate contents. Imported BINs normally lack a receipt. **Quiet** continues to the summary. Low memory can limit duplicate detection and the app reports this. No files are deleted.

### My consoles

**Console info → Connected console** reads the grouping region twice and looks for the existing folder. A match selects that folder for image pickers during the session. A successful grouped backup also selects its folder. Use **Up one folder** to browse elsewhere. After changing consoles, retest wiring and run detection again. The folder suggestion never approves a write.

Choose **Console info → My consoles** to see grouped backups. Select a console for board, capacity, kernel slots and image count. The card prefers `Original.nand` or `Original.emmc`. If it cannot find the matching `.verified` file, it skips that original in the count and samples the first eligible file instead. A missing entry does not mean the image was deleted. Check **Verify → Audit backups** or **Open SD image**. **Name** sets a nickname, **Files** opens its images and **History** shows the sampled filename, receipt status and three latest recorded activities in that folder (month/day and device time). A receipt indicates backup history. Use **Verify SD image** to check the current hash.

The optional `.zf-log` in a console folder records successful operations and scan outcomes only. It never grants restore permission. Missing logs and renamed originals cannot establish which file came first. Images outside grouped folders remain available under **Open SD image**.

### Open an image and scroll through console information

1. Choose **Console info → Open SD image**. By default the first list shows saved console folders and images in `/ext/apps_data/zeroflasher360/` with a supported extension and size. Choose **Browse SD card** for other folders. **Back** from any file list returns directly to the menu. Press **OK** on an image to inspect it. The size filter cannot prove that a dump is complete or safe to write.
2. Use **Up/Down** to scroll, or **Left/Right** to move a screen at a time. Look for the motherboard family, kernel builds, SMC version, flash size, format, header build, bootloader versions and spare layout. **Back** returns to the browser.
3. Press **OK** for available actions on physical images. **Rename backup** works offline. **Compare to console** reads the attached flash and compares every byte. For a writable file, **Restore backup** or **Write external BIN** requires another confirmation. Choose **Why no restore?** to check why a file allows comparison only. A stripped NAND dump without spare bytes is view-only.

The first screen shows the file's write status.

- **Verified at backup** means a matching-size backup receipt is present. The app rechecks the full hash and flash configuration before restoring.
- **BIN: verify to write** means an external image is eligible for console checks. No receipt is needed. Viewing and read-only USB sharing do not run the write checks.
- **View only** means writing is unavailable. Physical images may still allow comparison. Use **Why no restore?** for the reason.

**Compare two SD images.** Choose **Verify → Compare images** or open the first dump and press **OK → Compare SD images**. Select a different file with the same size and compatible layout. The summary compares board families, paired CF/CG kernel slots and changed blocks. **Details** shows the percentage of identical bytes, the console data comparison and, for different images, the first changed page and counts of changed data and spare bytes. **Map** jumps to the first affected block. The comparison preserves physical differences including bad-block markers and spare data. J-Runner's [compareNands](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/MainForm.cs#L1641-L1725) processes bad blocks before hashing. The Flipper streams both files unchanged and retains both copies. Blank or unreadable samples show as unknown. A match does not authenticate a console or authorize writing.

**Inspect blocks.** Choose **OK → NAND block map** on a raw image or continue from a comparison. The grid shows 64 blocks at a time, numbered from zero. **Left/Right** moves one block, **Up/Down** jumps to a flagged block or another grid, **OK** gives the page range and all flags and **Back** returns to the image. Health flags refer to the first image. **B** marks bad blocks, **E** indicates an ECC error, **R** marks a possible reserve remap, **+** means different bytes and **.** means no flags. Open details when multiple flags coincide. Data-only or ambiguous layouts use logical groups and omit unsupported marker checks.

The reserve check follows the system ranges in [J-Runner BadBlock.checkifremapped](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Nand/BadBlock.cs#L64-L152). ZeroFlasher360 requires matching first and last spare IDs pointing to a marked bad block and clean reserve ECC. This conservative check can miss remaps. It never relocates data.

**Verify a file offline.** Open an image, press **OK → Verify SD image** and wait for the full scan. The app reads the entire file, checks for recognizable headers and computes SHA-256. Choose **Show** to see the complete digest. A matching receipt verifies the bytes against the saved backup. Without a receipt, compare the digest with an independent copy. The scan never creates a receipt or authorizes a write.

Raw NAND scans report ECC failures, the count of distinct marked blocks and the first marked block when the spare layout is known. Data-only images and eMMC files have no NAND spare bytes to check. An unknown layout means the app cannot reliably identify bad blocks. The scanner does not repair data, remap blocks or establish that the image will boot.

**Which kernel is on this dump?** Each readable update slot gets a kernel build number when its CF and CG headers agree. If the headers disagree or CG is missing, the viewer lists the individual readings. Two slots can hold different builds. The dump alone cannot establish which one the console boots. Check the running console's System Info to confirm the active dashboard.

Opening a file uses only the card. It samples metadata in small reads and checks ECC on the raw pages it reads. It cannot certify the full dump, infer a missing remap, identify an individual motherboard or prove that an image will boot. The header build is not necessarily the installed dashboard version. Missing fields stay unknown.

Open files inside ZeroFlasher360. A launcher can also pass an absolute `/ext/…` image path to the app. Open the image from the app even if your firmware's file browser has no association for the extension.

### Console and image compatibility

Use **Console info → Connected console** to check the flash type and capacity. **Open SD image** can identify the motherboard family from a readable system management controller (SMC) record. A family name alone cannot identify the exact motherboard revision, wiring points or a replacement flash chip.

The [J-Runner console list](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/variables.cs#L172-L193) and [PicoFlasher flash detection](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L464-L534) describe different things. The console list includes variants such as Xenon Elpis and Jasper XSB. The programmer uses the flash configuration to decide how much data to read.

| Board family in J-Runner | Image types listed for that family |
| --- | --- |
| Xenon, Zephyr, Falcon | 16 or 64 MiB small-block NAND |
| Jasper | 16 MiB NAND including XSB, or big-block NAND |
| Trinity | 16 MiB NAND or big-block NAND |
| Corona, Winchester | 16 MiB NAND, big-block NAND or 4 GB eMMC |

These are software formats. Verify your specific board exposes the required service connections before using live access. Do not assume that the wiring for a similar model is interchangeable.

- **Small-block NAND** can have a complete 64 MiB image. The raw file includes extra bytes for every page.
- **Big-block NAND** can hold 256 or 512 MiB. J-Runner can read just the first 64 MiB of a connected chip. That partial dump can be inspected, but the Flipper requires full images for SD sharing, capture and restoration. Choose **No** when [J-Runner asks whether to read only the system area](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L699-L774) if you need a full image.
- **4 GB eMMC** uses the first 48 MiB for these backups, matching [J-Runner's default read](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L991-L1066). Save user data separately. A saved system image cannot supply physical eMMC card registers.

### Read flash to the card

1. Check the wiring layout and connect the Xbox PSU. Leave the Xbox off. To check the flash before backing up, choose **Console info → Connected console**. On eMMC, it can also save the card registers to `mini_emmc_card_####.bin` in `/ext/apps_data/zeroflasher360/`. The file contains 16 bytes of CSD, 16 bytes of CID in controller response order, and 512 bytes of EXT_CSD.
2. Choose **Read → Console to SD**. Follow the prompts to confirm your wiring and start the backup. The app reads the flash twice, compares every byte and verifies the saved file on microSD. At **Saved and verified**, choose **Done**, **View** to inspect the image or **Name** to label it. Keep the image and its `.verified` sidecar together in `/ext/apps_data/zeroflasher360/`. Copy both to a separate safe location.
3. Open the file and choose **OK → Compare to console** for an independent byte-for-byte read against the console. Press **Back** to cancel. Keep any unfinished `.part` until you resume the read or have another verified copy. A usable backup has a `.nand` or `.emmc` image and its matching `.verified` file.

| Detected media | Backup file size | Bytes per stored page |
| --- | ---: | ---: |
| 16 MiB NAND | 16.5 MiB | 528, including spare/ECC |
| 64 MiB NAND | 66 MiB | 528, including spare/ECC |
| 256 MiB NAND | 264 MiB | 528, including spare/ECC |
| 512 MiB NAND | 528 MiB | 528, including spare/ECC |
| 4 GB eMMC | 48 MiB system area | 512 |

**Resume an interrupted read.** An unfinished `read-*.part` file appears as a hint under **Read**. Reconnect the same console and choose **Read → Console to SD**. The app looks for a stage matching the flash configuration, capacity and a nonblank console-specific sample. Choose **Resume** to check every complete saved page against the live console, replace an incomplete last page and continue. It syncs new data every 256 pages and still requires a full independent second read, verified publication and a receipt. Resume saves SD rewriting. It still reads all console pages for verification.

A different saved prefix stops the read. **New** keeps the old stage and starts a separate one-time backup. This separate backup, blank identity samples and backups made for writing use the normal nonresumable path. The app never resumes programming.

Each verified backup needs free space for two raw images plus 1 MiB while it is being saved. At the slow fallback rate, a single 16 MiB NAND pass can take tens of minutes or longer, and large NAND devices may take many hours. Faster clocks can reduce transfer time. The console, SD verification and journaling still limit overall performance. Unknown configurations and controller errors stop the operation. A physical NAND with bad blocks or an image that fails ECC checks may require different recovery equipment.

### Label backups from several consoles

**Read → Console to SD** and **Write → J-Runner to console** group new backups under `/ext/apps_data/zeroflasher360/Xbox-<id>/`. The ID is a short fingerprint of a console-specific region. It helps organize files but cannot prove the motherboard's identity. A changed region can produce a new folder. If unavailable, the app saves a numbered `Unsorted` backup at the top level. Existing files stay where they are.

The first saved image in a group is **Original.nand** or **Original.emmc**. This means the first capture, which may already be modified. The app protects that name from being replaced or renamed. Later captures use the first available numbered name starting at **Backup-0002**. SD write recovery backups remain separate under their existing recovery names.

1. Choose **Name** after saving, or open an image in a console folder and choose **OK → Name console**. The label appears in the list with a short ID. The folder and its contents keep their paths. To label an individual numbered backup, choose **Rename backup** instead.
2. Enter a label such as `LivingRoom_Trinity` or `Bench_02` and save. Use up to 24 letters, digits, hyphens, underscores or internal spaces. Leave off the extension. **Back** cancels.
3. If you renamed a file, reopen it under its new name. The app preserves the extension and the matching `.verified` receipt. It refuses an occupied name. Restore still checks the complete SHA-256.

Rename is for full backups saved by this app in `/ext/apps_data/zeroflasher360/`. On official firmware, renaming requires free space for one additional image plus 1 MiB. The app verifies both copies and their receipts before removing the old files. Momentum can rename the backup in place. Imported images, separate checksum records and recovery files keep their names. Resolve any pending write first. Leave the SD card in place and avoid other file operations during a rename. If interrupted, keep all files under both names until you have checked the image and receipt.

### Restore a backup or write a full image

Keep an independent original backup. Wire the console with power disconnected, reconnect standby power and leave the console off. Check that the selected SPI1 or GPIO profile matches the wiring layout. Choose **Write → SD to console**, select the image and review its console information. Press **OK** to prepare. You can also start from **Console info → Open SD image** and choose the available write action.

- **Restore backup** requires the original image and its matching `.verified` file. The app checks the flash configuration, full size and SHA-256 before writing. A missing or unreadable receipt blocks restore. Only restore to the original motherboard. Other consoles can share the same configuration.
- **Write external BIN** is for a trusted full physical `.bin` prepared for this console, with no receipt. NAND must include the spare bytes. For eMMC, use the 48 MiB system image. The app checks the metadata, layout, size and a standard nonblank 16 KiB console data region against the connected console. This catches mismatches but cannot authenticate a file. A malformed receipt blocks this path. Do not rename a failed backup to bypass a check.

For a modified J-Runner image, save the full output under its own name, for example `/ext/apps_data/zeroflasher360/Trinity-modified.bin`. Keep the original image and its receipt untouched. Choose **Write → SD to console**, select that BIN and press **OK → Check** with the original Xbox connected. A modified image can pass because the console comparison covers a specific region. If that region changed, or another check fails, writing stops. There is no override.

Both paths are experimental. Choose **Check** to validate the source. The app checks the console-specific region for both imports and restores. A mismatch, an unreadable region, an unsupported header or a conflicting board family stops the write. This can also prevent a restore to a damaged console. Review the SD and Xbox board families, capacity, media and kernel slots. Different builds can be intentional. An unknown build does not establish compatibility. Choose **Back up** to create a fresh double-read backup of the current flash. Review the details and choose **Write** only when ready to program. It checks the backup against the console, records the pending write on microSD, verifies programmed pages and reads the entire target back. Wait for **Write verified** before disconnecting. Bad markers, invalid ECC or incompatible geometry stop the operation. This app does not remap bad blocks.

**Differential SD writes.** After backup, **Write preview** shows how many blocks or sectors would be written and skipped, along with an estimated time left. **Cancel** leaves flash unchanged. **Next** opens the final confirmation. The last prompt shows the number and percentage of changed NAND blocks or eMMC sectors. The writer compares complete blocks against the fresh verified backup and skips identical ones. A difference anywhere, including spare bytes, requires programming the entire NAND erase block. If nothing differs, **Verify** runs the checks without creating a pending write. The final pass reads every target page, including skipped blocks, and hashes the readback against the approved source digest. The writer also rechecks the SD source and recovery backup. The eMMC check covers the 48 MiB system area. The extra SD reads can cost time when most blocks differ. This optimization applies only to **SD to console**. J-Runner controls its own USB write sequence.

### Recovery files to keep

Copy `/ext/apps_data/zeroflasher360/` to another device, including all subfolders and hidden files. Keep each console’s data private. After an interruption, leave the console off and review **Settings → Recovery**.

| Keep together | Purpose |
| --- | --- |
| `.nand` or `.emmc` and its `.verified` file | Original image and backup receipt for restore checks |
| `prewrite_backup_####.*`, `write.pending` and archived write records | [Check an SD write](#check-an-interrupted-sd-write) and [verify its automatic backup](#restore-an-automatic-recovery-backup) |
| All `mini_usb_####.undo` files, matching `.undo.state` files and hidden `.usb-sequence` | [Recover PC writes](#recover-pc-writes) in order, newest first |
| `.pc-pending` if present | Reminder to review a possibly interrupted PC write |
| `.part` files and their associated images | Incomplete reads or captures. Keep them separate from verified backups. |

### Restore an automatic recovery backup

Open the `prewrite_backup_####.nand` or `.emmc` image under **Console info → Open SD image**. Choose **Verify recovery backup**. The app finds the matching pending or archived write record, checks the complete backup hash and saves its receipt. An old record without a bound backup digest cannot approve a restore.

If an SD write is still pending, review and archive it under **Settings → Recovery → Check SD write**. Archiving records your acknowledgement and clears that pending operation. Reopen the verified recovery image and choose **Restore backup**. The normal target checks, new safety backup, preview and confirmation still apply.

### Check an interrupted SD write

Keep the images, receipts and `write.pending`. Do not boot a partially written console.

- If a pending record appears at launch, choose **Review** to open it or **Later** to leave it in place.
- To return later, choose **Settings → Recovery → Check SD write**. Choose **Keep** to retain the record. If a backup hash is available, **Check** verifies the saved file offline. The console may still be incomplete.
- Choose **More** and confirm **Archive** to keep the record and unlock SD writes. This does not resume or repair the write. For a USB interruption, follow [Recover PC writes](#recover-pc-writes).

## Kernel and SMC debug UART

Open **Settings → Diagnostics → Debug UART** and choose **Kernel UART**, **SMC UART** or **Both UARTs**. Stop any SPI operation, power down, and disconnect the SPI wires before wiring the UARTs. Disconnect both SPI and optional SMBus wiring before dual mode. Pins 15 and 16 carry flash signals in the GPIO layout or SMBus signals in the SPI1 layout. Confirm the Xbox UART voltage and connect ground first. Xbox TX goes to Flipper RX. For monitoring, the ground and RX wires are sufficient. Some retail boards do not route SMC RX to the header. Check continuity and leave the Flipper’s TX wire disconnected when that pin is unavailable. [PicoFlasher v4.2 UART wiring](https://codeberg.org/hax360/PicoFlasher/src/tag/v4.2/README.md).

| Flipper pin | Kernel mode, 13-pin Xbox header | SMC mode, 13-pin Xbox header |
| --- | --- | --- |
| **13** (`PB6`, TX) | Pad 1, `KER_DBG_RXD` | Pad 3, `SMC_DBG_RXD` |
| **14** (`PB7`, RX) | Pad 2, `KER_DBG_TXD` | Pad 4, `SMC_DBG_TXD` |
| **8** (GND) | Pad 12, GND | Pad 12, GND |

The table above applies to the two single-port modes. The first USB interface is the Flipper CLI and the second carries the selected Xbox UART.

For **Both UARTs**, wire both channels on the same 13-pin Xbox header.

| Flipper pin | Xbox pad and signal | USB interface |
| --- | --- | --- |
| **13** (`PB6`, TX) | Pad 1, `KER_DBG_RXD` | First (Kernel) |
| **14** (`PB7`, RX) | Pad 2, `KER_DBG_TXD` | First (Kernel) |
| **15** (`PC1`, TX) | Pad 3, `SMC_DBG_RXD` | Second (SMC) |
| **16** (`PC0`, RX) | Pad 4, `SMC_DBG_TXD` | Second (SMC) |
| **8** (GND) | Pad 12, GND | Shared |

1. Select the UART mode that matches your wiring. Dual mode temporarily disconnects the Flipper USB CLI to make both USB interfaces available for diagnostics.
2. Use USB interface order to identify the ports. OS-assigned port names may change when the Flipper switches modes. Open each terminal at **115200 baud, 8 data bits, no parity, 1 stop bit**, with flow control off and DTR asserted. Each port applies its own supported terminal settings. On the second port in dual mode, a request for 1.5 stop bits uses 1 stop bit.
3. Press **Back** to close the bridge and restore the Flipper’s normal USB configuration and CLI. Disconnect power before changing the wiring.

## USB programmer and recovery

For a [live connection to J-Runner](#connect-a-console-to-j-runner), the Flipper must be able to read the console flash during the speed check.

- **Read → Console to J-Runner** allows reads, identification, comparisons and card information.
- **Write → J-Runner to console** requires a verified SD backup. At **Allow PC writes?**, choose **Enable** to permit programming, NAND erase, register writes and SMBus write commands or **Cancel** to stop.

J-Runner automatically requests a continuous stream for full reads. The Flipper can prepare the next page while it sends the current one. You do not need a patch or a speed setting in J-Runner. J-Runner r8 streams console writes starting at zero and expects one final status. Other starting addresses use a separate command and reply for each page or sector.

The command port uses PicoFlasher VID `600D`, PID `7001` and protocol version 5. The Flipper CLI is temporarily disconnected and restored when you press **Back**. Programmer mode exposes **one command port**. Use the separate UART modes for diagnostics; disconnect flash and SMBus wiring before dual UART use.

**NAND auto-erase follows PicoFlasher:** writing the first page of a block erases the entire block. A short image or range can therefore erase neighboring pages not present in the input. The complete original block is retained in the undo journal. Use complete block images or deliberately plan the affected range; this mode does not build ECC, remap bad blocks, or create a hacked image for you. USB raw reads preserve physical spare/ECC and recoverable controller flags; a raw-read warning does not establish that the image is bootable. Illegal-address, write/erase and timeout errors still stop operations.

Host eMMC commands reach beyond the local workflow’s 48 MiB system area, up to the smaller of EXT_CSD `SEC_COUNT` and the controller’s 32-bit byte-address range (4 GiB). If `SEC_COUNT` is zero, the controller-address limit applies and the device must reject nonexistent sectors. Never treat that fallback limit as measured card capacity.

When writing to a console, the Flipper enforces a **12-second work deadline** for each individual USB page write, sector write or erase. An error or expiry ends the session after the worker stops. Keep the undo files and compare before retrying an uncertain write. Protocol v5 streaming writes return one final status without timed partial replies.

> [!WARNING]
> At the 250 kHz software fallback, the first write to a 256- or 512-page NAND block can exceed the 12-second deadline even after a successful read test. Avoid PC writes in this case. See the [estimated block times](docs/picoflasher-parity.md#deliberate-differences-and-limits).

**Always read back and compare the full image after a PC write.** J-Runner revision `24083e4` can report success after a status timeout. J-Runner r8 reports a timeout error. In either case, let the Flipper stop before checking the result. See [how USB replies and timeouts work](docs/jrunner-progress.md).

### Recover PC writes

When PC writes are enabled, the Flipper creates a checked `.pc-pending` reminder with the backup label. A clean session exit removes the reminder. If the Flipper warns of a possible interruption, leave the Xbox off and review **Settings → Recovery → Check PC write**. Keep the backup and every undo file. Compare the console or recover it before starting another write. **Clear** acknowledges the reminder only. It never restores data, deletes journals or resumes a write. A pending reminder blocks new writes and backup renaming while allowing recovery.

At session end, **Page checks only** counts confirmed page or sector writes, including repeats. It cannot prove that the PC sent the intended complete image. An idle disconnect between commands can also be a normal port close. Always read back the complete intended range and compare on the PC.

Before any NAND erase/program, the app saves the entire erase block once per session. For eMMC it saves the sector before each overwrite. Each snapshot is SHA-256 checked on microSD and compared with a second console read before mutation. A failed snapshot disables further writes in that session. Every programmed page is read back; standalone NAND erase checks the erased block. These checks add time but do not replace a separate original stock backup.

After an interrupted PC command, press **Back** and re-enter the appropriate programmer mode before reconnecting. Keep **all** `/ext/apps_data/zeroflasher360/mini_usb_####.undo` files. They are created exclusively and never overwritten or deleted by the app. Files roll over at 1 GiB so full eMMC access fits FAT32. After an interrupted or unwanted PC write, choose **Settings → Recovery → Undo PC writes**, select the newest journal for that same console, confirm and wait for verification. Recover multiple segments/sessions in descending filename order until reaching the desired original state. Each file replays its records in reverse order, including repeated writes to an eMMC sector. Keep each `.undo.state` file and the hidden `.usb-sequence` file with the journals. The app checks the expected journal length, record chain and target evidence before recovery. eMMC checks the physical card ID. NAND checks sampled console contents, then checks each SD batch before programming it. Missing committed data or a changed sample stops recovery. Journal numbers increase across sessions, and newer sessions must be recovered before older ones. A checked recovery position allows an interrupted replay to be retried. Journals without checkpoint files cannot establish completeness and are refused by automatic recovery; retain them and use an independently verified original backup. Content samples cannot prove physical console identity when two targets contain identical sampled bytes. Keep journals after recovery so an interrupted recovery can be retried.

Flash configuration is a media check, not a unique console identity. Label backups and journals by motherboard and do not restore another console’s records. Raw register writes that would program/erase flash or change eMMC persistent configuration are refused; use the journalled flash commands. SMBus writes can change console state and **are not covered by the flash undo journal**.

### Optional SMBus wiring

| SPI1 profile | GPIO profile | Xbox 13-pin debug header |
| --- | --- | --- |
| **15** (`PC1`, open-drain SDA) | **2** (`PA7`, open-drain SDA) | Pad 9, `SMB_DATA` |
| **16** (`PC0`, open-drain SCL) | **3** (`PA6`, open-drain SCL) | Pad 10, `SMB_CLK` |
| **8** (GND) | **8** (GND) | Pad 12, GND |

The selected pair can coexist with its matching SPI wiring layout. SPI1 uses pins 2/3 for flash, so SMBus must move to 15/16 in that profile. Use compatible target pull-ups or level translation; do not connect a Flipper power rail. Transfers support 7-bit addresses, up to 64 bytes in each leg, repeated START for write-then-read, ACK/NACK and a 100 ms clock-stretch timeout. The software clock is at most 100 kHz. Any write leg requires the confirmed USB write mode.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| Speed test stopped or flash unavailable | Check the wiring layout under **Settings → Wiring & speed**. Confirm console standby, common ground, GPIO orientation, and MOSI/MISO and reset connections. Inspect solder joints and shorts with the PSU disconnected. |
| Backup stops or two passes differ | Check SD free space, SPI signal levels, wire length, and soldering. A consistent NAND controller error may indicate flash damage. |
| Restore refuses the selected file | Check the image, `.verified` sidecar, console media, and any pending write record. A matching SHA-256 requires an unchanged original backup. |
| USB mode could not be restored | Keep undo files, stop the PC client and reboot the Flipper before using USB again. Flash pins and app callbacks are released even when USB restoration fails. |
| No UART output | Verify the selected mode, USB interface order, DTR, and terminal settings. Check that the console drives the selected UART and its TX is wired to pin 14 or, for dual SMC, pin 16. |

## Build and scope

Follow the [build instructions for official firmware or Momentum](../README.md#build-from-source) from the repository root. The firmware SDK determines which storage functions the app can use. Both builds expose the same menus and use the same image and receipt formats.

The `.fap` is a single installable app. Run `ufbt` at the [repository root](../README.md#build-from-source) beside `application.fam`. It builds `dist/zeroflasher360.fap` from this directory and the shared modules in `../app/`. ZeroFlasher360 uses [GPL-2.0-only](../LICENSE). See [third-party notices and credits](../README.md#licensing-and-credits).

The protocol reference is [hax360 PicoFlasher v5-rc2](https://codeberg.org/hax360/PicoFlasher/src/commit/26cd270ad0a32eb9aed73443ea82dde93dc6635c), commit `26cd270ad0a32eb9aed73443ea82dde93dc6635c`, which was also upstream `main` on 2026-12-01. The original PicoFlasher reference was v4.2 (`14da77f06db6ee746c19a4a93640532ae30360e7`). The pinned [J-Runner client](https://github.com/Octal450/J-Runner-with-Extras/blob/24083e41e95dcdf8c09b8311cc5e595757cd7416/J-Runner/Classes/PicoFlasher.cs#L972), revision `24083e41e95dcdf8c09b8311cc5e595757cd7416`, reads the first 48 MiB of eMMC by default. The comparison record lists every current protocol operation, the implementation and platform differences. Pico UF2 bootloader entry is adapted to leaving programmer mode; update the Flipper through its normal app/firmware workflow. No Pico firmware image is installed on the Flipper.

The release builds passed the F7 API checks for official firmware 1.5.1 (88.2) and [Momentum mntm-012](https://github.com/Next-Flip/Momentum-Firmware/releases/tag/mntm-012) (87.1). An earlier Windows test read a saved SD file in J-Runner. That test did not exercise the Xbox interface. Windows discovery and capture with version 0.1, GPIO timing and voltage, UART, SMBus and live console read, write and recovery cycles still need hardware validation.
