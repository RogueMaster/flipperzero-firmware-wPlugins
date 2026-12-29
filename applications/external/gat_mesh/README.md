# MeshTalk for Flipper Zero

[中文使用指南](README.zh-CN.md)

MeshTalk is licensed under [GPL-3.0-only](LICENSE). [Module setup and installation](INSTALL.md).

MeshTalk lets you chat on a Meshtastic or MeshCore network from a Flipper Zero. The external radio handles the mesh network. The app handles messages, contacts, local history and radio settings over UART. Selecting a protocol changes how the app talks to the radio. It does not flash the radio or bridge networks.

## Hardware and setup

Connect a compatible radio with a common ground and crossed TX/RX at 3.3 V logic, 115200 baud, 8N1. Supply power separately or through a suitable adapter. MeshTalk leaves GPIO 5 V off. Attach an antenna and check regional frequency and power limits before transmitting.

| Radio firmware | UART configuration |
| --- | --- |
| Meshtastic | Enable Serial in PROTO mode with a 250 ms timeout. Disable echo and console override. Select the RX and TX pins wired to your board. |
| MeshCore | Use Companion firmware with serial support. Disconnect a phone if it owns the session. Radio alerts and Bluetooth controls require compatible firmware extensions. |

## MeshCore clock on connection

Automatic clock writes are off by default. In **Settings → Device → RTC Time**, select the UTC offset of the Flipper clock. From Off, Right starts at UTC and Left starts at UTC+8. Up and Down change whole hours, Left and Right change 15 minutes. Move past UTC+14 or UTC−12 to select Off. OK saves the offset on the SD card and runs a fresh check. Back discards unsaved changes. The offset applies to all MeshCore radios. Update it when daylight saving time or your timezone changes.

With a saved offset, MeshTalk compares the radio clock against UTC after the handshake. It advances the radio once only if the UTC year is 2026–2037 and the radio lags by at least 4 seconds. It never sets the clock backwards or sends an advert on connection. An incorrect future date can cause peers to reject subsequent adverts. Settings → Device shows **RTC OK** within 3 seconds, **RTC synced** after acknowledgement and successful readback, or **Check RTC** for an unsafe or unconfirmed adjustment. Connection continues even if time sync fails.

Opening RTC Time takes a read-only snapshot. Check the Flipper date and time before enabling sync. Drift shows how many seconds the module is fast or slow.

## Flipper battery on the phone

With the matching GAT562 firmware, MeshTalk sends the Flipper battery percentage on the local UART once the radio is identified, then every 30 seconds. MeshCore accepts this report even while the phone owns the session. The firmware reports 100% at startup and after 90 seconds without a valid sample. A valid zero is preserved. Keep MeshTalk open for live updates. The phone refreshes on its own schedule.

Meshtastic uses the percentage directly. MeshCore reports an equivalent voltage (3.00–4.20 V), so rounding and the phone's conversion can affect the displayed value. This voltage is synthetic. The radio's normal telemetry may share the reported battery level with other nodes.

## MeshCore permissions

Open **Settings → Permissions** to choose Deny, By contact or Allow all for base telemetry, location and environment. Base access is required for any reply and includes battery and, when available, MCU temperature. Advert GPS controls location in adverts separately. For By contact, open the contact's **Permissions** action and grant access. Existing grants take effect when By contact is selected.

Use Left/Right to edit, then select **Save to radio** and press OK. Back discards unsaved changes. Saved means the radio returned matching values.

## Build and install

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and run these commands from the app repository root with Python 3.12.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install ufbt
ufbt
```

Copy `dist/gat_mesh.fap` to `/ext/apps/GPIO/` on the Flipper and open **Apps → GPIO → MeshTalk**. Use an SDK compatible with your device firmware. The local build was checked against target 7, API 87.1.

## First conversation

Wait for **Linking** to clear. Auto detect tries the last working protocol first. Press **Right → Radio mode** to choose one manually. If you see **Busy**, close USB-UART Bridge or another app using USART. Check wiring and firmware settings if linking continues.

| In chat | Action |
| --- | --- |
| Left | Select a channel or contact. Hold OK on a row for history, tone and contact actions. |
| OK | Compose up to 100 ASCII characters. Saving sends the message. |
| Hold OK | Choose a quick reply. Press OK to send it immediately. |
| Up / Down | Expand the conversation and scroll through history. |
| Right | Change settings or inspect the radio connection. |

A direct-message acknowledgment confirms delivery to a node. It does not indicate that a person read the message. Offline messages are not automatically resent. Incoming non-ASCII characters display as question marks.

## Privacy and storage

The microSD card stores up to 24 recent messages per radio identity across all chats in two alternating, unencrypted snapshots. Clear local history before reusing a channel slot. Quick replies are shared across conversations. Avoid sharing app data or UART traces, which may contain messages or pairing codes. MeshCore adverts may include location.

## Development

Run the host tests with a C compiler supporting AddressSanitizer and UndefinedBehaviorSanitizer. No radio is required.

```sh
python -m pip install -r requirements-test.txt
python run_tests.py
clang-format --dry-run --Werror gat_mesh.c *.h
```

The test runner executes every `test_*.py` suite in a separate process. Before a release, check both protocols on hardware, including reconnect, message delivery, settings readback and history recovery after a restart.

## GitHub builds and Catalog submissions

Push this app directory as the root of a public GitHub repository under `mtoolstec`. Every push, pull request and manual workflow run builds separate `MeshTalk-release` and `MeshTalk-dev` artifacts in Actions. Install the release build for stable firmware. Each archive contains `gat_mesh.fap`.

For a Catalog release, follow the [contribution guide](https://github.com/flipperdevices/flipper-application-catalog/blob/main/documentation/Contributing.md).

1. Include an owner-approved open source license in `LICENSE` and original qFlipper screenshots in `images/01.png`, `images/02.png` and so on. The first screenshot is the preview. Check for private messages and identifiers before capturing.
2. Set the app repository secret `FLIPPER_CATALOG_TOKEN` with permission to push to `mtoolstec/flipper-application-catalog` and open PRs on `flipperdevices/flipper-application-catalog`. The normal build uses no publishing secret.
3. Update `fap_version` in `application.fam`, prepend the matching `v1.0:` section to `CHANGELOG.md` for version 1.0, and review `CATALOG.md` and the AI disclosure in `.github/catalog-pr.md`.
4. Push a commit with the exact subject `release: 1.0` at the tip of the default branch, substituting the new version. Ordinary commits, tags alone, PRs and manual builds never publish. Both SDK builds and the tests must pass.
5. CI validates the public commit with the official bundler and opens a PR for `applications/GPIO/gat_mesh/manifest.yml`. Review the PR and complete the author checklist. Future submissions require a higher version. A retry reuses the same branch and open PR. A conflicting branch requires manual review.
