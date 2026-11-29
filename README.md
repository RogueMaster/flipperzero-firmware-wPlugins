# FlipTok Live — Flipper Zero Display

Monitor TikTok LIVE chat on Flipper Zero through **USB or Bluetooth Low Energy**.
The Python desktop program receives LIVE events and forwards them to the Flipper.

<div align="center">
  <img src="screenshots/menu.png" alt="USB and Bluetooth selection" width="256">
  <img src="screenshots/waiting.png" alt="Connected and waiting for chat" width="256">
  <img src="screenshots/chat.png" alt="Readable single-message chat view" width="256">
</div>

These images are actual 128 × 64 framebuffer captures from a Flipper Zero.

## Version 1.2

- One message at a time, with a distinct nickname row and a larger, bold font.
- Word wrapping uses the font's actual pixel widths. Long messages have pages;
  only an oversized nickname is shortened with an ellipsis.
- Eight-message history. Incoming messages do not interrupt reading history or
  another text page. An unread counter shows what arrived; OK returns to LIVE.
- USB CDC transport with acknowledgements, keepalive and reconnect on the PC.
- USB/Bluetooth selection on both devices; the binary BLE packet remains unchanged.
- Windows text-to-speech starts PowerShell without opening a console window.

## Install and connect

Requirements: Flipper Zero f7 firmware, Python 3, internet access and a TikTok account
currently broadcasting LIVE. USB requires a cable that supports data transfer.

### Flipper application

From this project directory, build with uFBT:

```sh
ufbt
```

Copy `dist/fliptok_live_chat.fap` to `/ext/apps/Bluetooth/` on the SD card.
Open **Apps → Bluetooth → FlipTok Live**, choose **USB** or **Bluetooth**, and press OK.
The category name remains Bluetooth for compatibility with existing installations.

The build installed and tested on MOSFET used the official 1.3.4 SDK (API 86.0)
and ran on Momentum firmware API 86.1. Build against a suitable SDK for your firmware.
The same tested binary is available at
[`builds/fliptok_live_chat-api86.fap`](builds/fliptok_live_chat-api86.fap).

### Desktop program

```sh
python -m pip install -r requirements.txt
python tiktok_server_gui.py
```

On Windows, `Uruchom_FlipTok.cmd` creates a local virtual environment, installs the
dependencies and opens the program. TTS uses Windows System.Speech.

1. Keep **Wysyłaj do Flippera** enabled.
2. Select the same connection type as on the Flipper.
3. For USB, click **Odśwież** after selecting USB on the device and choose its COM port.
   The tested MOSFET uses COM10; other devices and computers may use different ports.
   Some drivers expose two CDC ports: use the application data port. The program
   checks for a FlipTok handshake and reports a wrong port instead of counting a send.
4. Enter the TikTok username without `@`. An optional Sign API key can be supplied
   if required by the signing service.
5. Click **START**. **STOP** disconnects the session; wait for START to become available
   before starting again. Uncheck Flipper output to run only the PC monitor.

Close qFlipper or other tools using the selected port. On some Windows drivers,
USB app mode exposes only the application port; Back on the Flipper restores the
previous USB configuration and normal CLI access.

Bluetooth mode advertises as `FlipTok <device name>`. Enable PC Bluetooth, select
Bluetooth in the desktop program and click START.

## Flipper controls

| Button | Action |
| --- | --- |
| Up / Down | Older / newer message; pauses following new arrivals |
| Left / Right | Previous / next page of a long message; pauses following |
| OK | Return to the latest message, first page, and resume LIVE |
| Back | Exit and restore the previous USB/Bluetooth configuration |

The top bar shows the transport and LIVE or the selected history position.
The bottom bar shows unread arrivals and page navigation where needed.

## Events and display limits

Chat comments are displayed with a green LED and beep. Gifts use a red LED;
likes use a blue LED without adding a message. Follow packets add a message and
use the blue LED. The desktop program currently subscribes to comment and gift
events. All four packet types are accepted by the Flipper.

Nicknames are limited to 16 ASCII characters and message text to 64, as in the
existing protocol. Polish letters are transliterated on the PC; unsupported
characters are replaced with `?`. Paging prevents additional clipping on the screen.

## Protocol

Each event has the same 83-byte payload for USB and BLE:

```c
typedef struct __attribute__((packed)) {
    uint8_t type;       // 0=chat, 1=like, 2=gift, 3=follow
    char username[17];  // null-terminated, at most 16 characters
    char message[65];   // null-terminated, at most 64 characters
} TikTokMessage;
```

BLE writes the binary payload to RX characteristic
`19ed82ae-ed21-4c9d-4145-228e62fe0000`.

USB uses CDC interface 1. Interface 0 is reserved for firmware CLI where the host
driver supports it. Lines use ASCII and end in `\n`:

- `FT?` — handshake / keepalive; the device replies `FTOK\n`.
- `FT:` followed by 166 hexadecimal characters — one 83-byte event. A valid event
  is acknowledged with `FTOK\n` after processing.
- `FTEXIT` — close the application and restore USB mode.

The line receiver handles fragmented input and rejects malformed or oversized
lines. The desktop sender waits for an acknowledgement before sending the next
event, retries USB connections, and pings on idle. Its queue is bounded to avoid
unbounded memory growth during a disconnection. A lost ACK can cause a retried
event to be displayed twice; the protocol does not use sequence numbers.

## Validation

See [TESTING.md](TESTING.md) for the device checks and their limits.
Transport unit checks can be run without a Flipper:

```sh
python -m unittest discover -s tests
```

TikTok LIVE availability depends on TikTokLive and its signing service. If USB
works but TikTok cannot connect, check that the account is LIVE and review the
program log and Sign API settings.

## Author and license

Dr.Mosfet. BLE Serial helper based on Willy-JL's work in
[Xtreme-Apps](https://github.com/Flipper-XFW/Xtreme-Apps).
MIT License — see [LICENSE](LICENSE).
