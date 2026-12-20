# FZ WiFi Companion

On-device Flipper Zero companion for the official **ESP32-S2 Wi-Fi Developer Board V1** running [fz-wifi firmware](https://github.com/securecodelabs/fz-wifi).
It is built for simple, standalone field operation directly from the Flipper screen—no laptop or serial terminal needed once the Wi-Fi board is flashed.
Use guided four-button menus for 2.4 GHz AP/client discovery, single-AP and batch automation, live M1–M4 handshake indicators, direct SD PCAPNG recording (or explicit `.pcap`), and an optional USB terminal bridge.

Download a packaged app from [GitHub Releases](https://github.com/securecodelabs/fz-wifi-companion/releases/latest)
or [build from source](#build-on-windows) to test changes on `main`.

## Hardware and fz-wifi firmware

This application requires the official **Flipper Zero Wi-Fi Developer Board V1 (ESP32-S2)** flashed with matching firmware from the [fz-wifi repository](https://github.com/securecodelabs/fz-wifi).
It does not work with Flipper Zero alone, stock Blackmagic firmware, or Marauder firmware.
The pinned app build uses official Flipper firmware 1.5.1, hardware f7 and API 88.2.
Build against the SDK matching the firmware on your device. The application
manifest and version header identify this source version.

### Install fz-wifi firmware on the Wi-Fi board

Flashing replaces the Wi-Fi Developer Board's firmware (not Flipper's firmware). Disconnect the board from Flipper before flashing:

1. Download the latest firmware ZIP and `.sha256` file from [fz-wifi GitHub Releases](https://github.com/securecodelabs/fz-wifi/releases) (`wifi` for full features, or `wifi_legacy` for the stock-driver profile without targeted deauthentication) and verify its SHA-256 checksum.
2. Connect the Wi-Fi Developer Board V1 directly to your computer with a USB data cable and close any open serial terminals.
3. Put the board into ROM download mode: hold **BOOT**, press and release **RESET**, then release **BOOT**.
4. Extract the release ZIP and run the exact `esptool` `write_flash` command in `INSTALL.txt` with your board's serial port. Alternatively, on Windows, clone [fz-wifi](https://github.com/securecodelabs/fz-wifi) and run `.\scripts\setup.ps1`, `.\scripts\build.ps1`, `.\scripts\ports.ps1`, and `.\scripts\flash.ps1 -Port COMx` (see the [fz-wifi user guide](https://github.com/securecodelabs/fz-wifi/blob/main/docs/user-guide.md)).
5. Press **RESET without holding BOOT** to start the firmware.
6. Power off Flipper Zero, attach the flashed Wi-Fi board to the GPIO header, power Flipper back on, exit USB-UART Bridge if open, and launch **Apps → GPIO → FZ WiFi Companion**.

### Install a release

1. Download the ZIP ending in `-flipper-<firmware>.zip` for your firmware and
   its matching `.zip.sha256` file. In the download folder, run
   `Get-FileHash .\fz-wifi-companion-*.zip -Algorithm SHA256` in PowerShell.
   Compare the hash for your ZIP with the one in the checksum file.
2. Extract the ZIP and use qFlipper to copy `fz_wifi_companion.fap` to
   `/ext/apps/GPIO/` on the Flipper. The archive includes `INSTALL.txt` and
   `component.json` with the build version, SDK, tag and source commit.
3. Close qFlipper and exit the USB-UART Bridge. On the Flipper, open
   **Apps → GPIO → FZ WiFi Companion**.

### USB terminal and files

Companion takes over the USB serial port and board UART while running. Open
the app's serial port with DTR enabled. The welcome line shows the app version.
`sd help` lists local commands and `sd status` reports the recorder state.
The board prompt is separate from the USB connection.

Finish recording, return to Home and press **Back** to exit before reconnecting
qFlipper. The normal Flipper CLI becomes available again on exit. Under
`/ext/apps_data/fz_wifi/`, `captures/` holds binary recordings and `logs/`
holds optional text session logs. A `.partial` file indicates unfinished
output. Keep recordings and logs out of public issues and commits.

## Menu controls

Use the Flipper's **Back** key to return one screen at a time. On Home, Back
exits the app. **Left**, **OK** and **Right** only perform the actions shown
along the bottom of the screen. A blank position does nothing.

On a running menu task, Back requests the displayed **Cancel** or **Stop**.
Wait for cleanup to finish. Back also dismisses notices and completed results.
On Terminal/SD status, Back returns to Home and leaves the task running.

On About, press **Right** for Details and again to step through the four
pages. **Back** retraces the pages to the artwork. The first two pages show
board information. **Refresh** returns when the pending query finishes or
times out.

## Build on Windows

From the repository root, use PowerShell and Python 3.10+ with venv. First run
setup to install uFBT 0.2.6, download the pinned SDK and build the app.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\setup.ps1 -Python python
```

For subsequent builds, use the existing tools. The output is
`dist\fz_wifi_companion.fap`. Copy it to the same folder as a release build.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1 -Python <python.exe> -SdkHome <directory>` selects explicit tools.
`-FirmwareVersion <version>` selects a different official SDK. Rebuild after a
firmware/API change. Building does not install the application or operate the radio.

The build can reuse tools from a sibling `fz-wifi` checkout. See
[testing](docs/testing.md) for standalone checks and optional board integration.

## Documentation and scope

- [Architecture](docs/architecture.md) describes the UI, transport and storage.
- [Testing](docs/testing.md) covers host tests and device checks.
- [Flipper Apps Catalog guide](docs/app-store.md), [store description](docs/catalog/README.md) and [store changelog](docs/catalog/changelog.md) track official Flipper catalog assets.
- [Hardware bench testing](docs/acceptance.md) documents optional ISO 29119
  and hardware-in-the-loop (HIL) validation outside the release workflow.
- [Board firmware (`fz-wifi`)](https://github.com/securecodelabs/fz-wifi) and its [Windows user guide](https://github.com/securecodelabs/fz-wifi/blob/main/docs/user-guide.md) cover flashing and direct board commands.
- [Capture format](https://github.com/securecodelabs/fz-wifi/blob/main/docs/pcapng.md) defines PCAPNG metadata and the classic wire format.
- [putty-log2pcap](https://github.com/securecodelabs/putty-log2pcap) exports terminal logs offline.

### Limitations

- **2.4 GHz Wi-Fi only:** The official ESP32-S2 Wi-Fi Developer Board operates strictly on 2.4 GHz channels. 5 GHz and 6 GHz networks—and clients that reconnect on 5 GHz—cannot be scanned or captured.
- **External board and `fz-wifi` firmware required:** Requires the official ESP32-S2 Wi-Fi Dev Board V1 flashed with [fz-wifi](https://github.com/securecodelabs/fz-wifi).
- **Single-channel capture and bounded board queue:** Capture stays on the selected 2.4 GHz channel without channel hopping, and heavy traffic can drop packets in the board's bounded RAM queue.
- **Structural validation only, no on-device password recovery:** Message indicators (M1–M4) and structural checks do not establish cryptographic validity. Convert saved PCAPNG files offline with [wifi-cap2hashcat](https://github.com/securecodelabs/wifi-cap2hashcat) and run authorized recovery on a computer with [wifi-gpu](https://github.com/securecodelabs/wifi-gpu) or Hashcat.
- **Authorized networks only:** Use only on networks you own or are explicitly authorized to assess. Offline test results do not prove radio behavior or SD durability on a physical device.

## Continuous integration

[CI](.github/workflows/ci.yaml) runs on pull requests and pushes to `main`.
GitHub-hosted runners run Linux and Windows host tests, audit dependencies
and build the app with the pinned SDK. Hardware validation is separate.
Actions logs and artifacts may be public. See [Contributing](CONTRIBUTING.md)
and the [security policy](SECURITY.md).

## Releases

Merge a version bump into `main` through a pull request. Publication starts
when an authorized maintainer pushes a new version tag on the merge commit.
CI runs host tests, sanitizers, security checks and the pinned SDK build
without requiring operator input or physical device testing.
See the [release checklist](docs/releases.md) for version rules, CI checks
and release assets.

## License

Original project code is licensed under [Apache-2.0](LICENSE). Dependencies and
upstream-derived material retain their own terms; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
