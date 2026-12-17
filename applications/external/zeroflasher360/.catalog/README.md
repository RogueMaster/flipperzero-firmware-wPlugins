Inspect an Xbox 360 NAND or eMMC image on microSD, identify the motherboard family and compare backups on your Flipper Zero. You can check a saved image without connecting a console.

## What you need

- **Saved images** — Copy a supported image to /ext/apps_data/zeroflasher360/ on your microSD card. Choose **Console info** and **Open SD image**.
- **Console backups** — Connect the Flipper GPIO pins using the [wiring guide](https://github.com/RaggedBlade/ZeroFlasher360/blob/main/zeroflasher360/docs/wiring.md). The app compares two reads and verifies the saved copy.
- **Optional PC connection** — Use a USB data cable and J-Runner for Windows. The [manual](https://github.com/RaggedBlade/ZeroFlasher360/blob/main/zeroflasher360/README.md) explains which transfers work with your client.

**Console access is experimental.** A failed write can leave a console unable to boot. Keep independent copies of matching backups and all recovery files before writing.
