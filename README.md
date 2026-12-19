# FZ WiFi Companion

Flipper Zero application for the official ESP32-S2 Wi-Fi Developer Board.
It provides AP/client menus, board information, a terminal bridge and SD recording.
New menu recordings use PCAPNG; explicit classic PCAP output remains available.

This is a source snapshot prepared for public review. Private history, device
recordings, SDK caches and prebuilt FAP files are excluded. Intended repository
links do not mean this preparation has published a repository or release.

## Hardware and compatibility

Use the official Wi-Fi Developer Board V1 with the matching
[board firmware](https://github.com/securecodelabs/fz-wifi-public).
The pinned build uses official Flipper firmware 1.5.1, hardware f7 and API 88.2.
Build against the SDK matching the firmware on your device. The application
manifest and version header identify this source version.

The app owns the board UART while running. Exit the USB-UART Bridge before
opening it. Recordings are stored under `/ext/apps_data/fz_wifi/captures/`.
Finish recording and exit the app before copying files with qFlipper.
Completed PCAPNG/PCAP files are already binary captures; readable session logs
are separate. Device disconnects and loss of power can leave incomplete files.

## Menu controls

Use the Flipper's **Back** key to return one screen at a time. On Home, Back
exits the app. **Left**, **OK** and **Right** only perform the actions shown
along the bottom of the screen. A blank position does nothing.

On a running menu task, Back requests the displayed **Cancel** or **Stop**.
Wait for cleanup to finish. Back also dismisses notices and completed results.
On Terminal/SD status, Back returns to Home and leaves the task running.

## Build on Windows

Python 3.10+ with venv and PowerShell are required. Setup installs uFBT 0.2.6
and downloads the pinned SDK into the local tools directory:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\setup.ps1 -Python python
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build.ps1
```

`build.ps1 -Python <python.exe> -SdkHome <directory>` selects explicit tools.
`-FirmwareVersion <version>` selects a different official SDK. Rebuild after a
firmware/API change; changing the application version alone does not make an old
FAP compatible. Building does not install the application or operate the radio.

Keep `fz-wifi-public` as a sibling for shared tool detection. Host checks can
select other locations with `scripts/test.ps1 -Compiler <zig.exe>
-FirmwareRoot <directory>`. See [testing](docs/testing.md) for standalone checks
and limitations.

## Documentation and scope

- [Architecture](docs/architecture.md): worker, UI, transport and storage ownership.
- [Testing](docs/testing.md): offline coverage and remaining hardware validation.
- [Capture format](https://github.com/securecodelabs/fz-wifi-public/blob/main/docs/pcapng.md): PCAPNG metadata and classic wire format.
- [putty-log2pcap-public](https://github.com/securecodelabs/putty-log2pcap-public): offline exporter for terminal logs.

Use only authorized networks. Board capabilities and capture completeness are
distinct from file-format validation. Message indicators and structural checks
do not establish cryptographic validity. Password recovery is not implemented
in this application. Offline test results do not prove radio behavior or SD
durability on a physical device.

## Continuous integration

The workflows in `.github/workflows/` run host checks and security audits on
GitHub-hosted Linux and Windows runners. Device builds use the pinned SDKs.
No private suite checkout or personal runner is required. Optional cross-project
host tests require the related public sources explicitly; see the testing guide.
CI does not validate physical hardware. Actions logs and artifacts may be public.

For an authorized release, push a new `vX.Y.Z` tag. GitHub Actions runs CI and publishes the release. See [SECURITY.md](SECURITY.md) and
[CONTRIBUTING.md](CONTRIBUTING.md).

## License

Original project code is licensed under [Apache-2.0](LICENSE). Dependencies and
upstream-derived material retain their own terms; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
