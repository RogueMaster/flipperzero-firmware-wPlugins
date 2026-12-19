# FZ WiFi Companion

Flipper Zero application for the official ESP32-S2 Wi-Fi Developer Board.
It provides AP/client menus, board information, a terminal bridge and SD recording.
Menu recordings use PCAPNG. Explicit `.pcap` filenames select classic PCAP.

Download a packaged app from [GitHub Releases](https://github.com/securecodelabs/fz-wifi-companion-public/releases/latest)
or [build from source](#build-on-windows) to test changes on `main`.

## Hardware and compatibility

Use the official Wi-Fi Developer Board V1 with the matching
[board firmware](https://github.com/securecodelabs/fz-wifi-public).
The pinned build uses official Flipper firmware 1.5.1, hardware f7 and API 88.2.
Build against the SDK matching the firmware on your device. The application
manifest and version header identify this source version.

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

The build can reuse tools from a sibling `fz-wifi-public` checkout. See
[testing](docs/testing.md) for standalone checks and optional board integration.

## Documentation and scope

- [Architecture](docs/architecture.md) describes the UI, transport and storage.
- [Testing](docs/testing.md) covers host tests and device checks.
- [Release acceptance](docs/acceptance.md) defines mandatory ISO 29119 testing
  and hardware-in-the-loop (HIL) evidence.
- [Capture format](https://github.com/securecodelabs/fz-wifi-public/blob/main/docs/pcapng.md) defines PCAPNG metadata and the classic wire format.
- [putty-log2pcap-public](https://github.com/securecodelabs/putty-log2pcap-public) exports terminal logs offline.

Use only authorized networks. Board capabilities and capture completeness are
distinct from file-format validation. Message indicators and structural checks
do not establish cryptographic validity. Password recovery is not implemented
in this application. Offline test results do not prove radio behavior or SD
durability on a physical device.

## Continuous integration

[CI](.github/workflows/ci.yaml) runs on pull requests and pushes to `main`.
GitHub-hosted runners run Linux and Windows host tests, audit dependencies
and build the app with the pinned SDK. Hardware validation is separate.
Actions logs and artifacts may be public. See [Contributing](CONTRIBUTING.md)
and the [security policy](SECURITY.md).

## Releases

Merge a version bump into `main` through a pull request. Qualify the merge
commit on real hardware with three consecutive regression rounds, 10,000
consecutive USB commands, 100 launch/exit cycles and a one-hour continuous
soak. Publication requires an authorized annotated tag with the passing test
summary and successful CI on that commit.
See the [release checklist](docs/releases.md) for version rules, CI checks
and release assets.

## License

Original project code is licensed under [Apache-2.0](LICENSE). Dependencies and
upstream-derived material retain their own terms; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
