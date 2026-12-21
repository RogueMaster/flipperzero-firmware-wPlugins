# Codex Quotas for Flipper Zero

A small, unofficial app for checking the **shared ChatGPT + Codex allowance** on a Flipper Zero. It shows used and remaining percentages for the 5-hour and weekly windows, plus the time until a reset. If your plan does not have a window, the app shows `--` rather than guessing. Text conversations in Instant aren't included in this shared allowance. [OpenAI's usage guide](https://help.openai.com/en/articles/20001733-bringing-chat-and-work-together-in-chatgpt)

**Version 1.5 source is here.** Check [the Flipper Apps Catalog](https://lab.flipper.net/apps/codex_quotas) for the version currently available there.

[Guide USB en français](LISEZ-MOI.md) · [Guide Wi-Fi en français](WIFI.md) · [Wi-Fi guide in English](WIFI-EN.md) · [1.5 release notes](NOTES-1.5.md)

## Choose USB or Wi-Fi

| Mode | What you need | How it works |
| --- | --- | --- |
| USB | Flipper Zero, a data cable, and a Linux computer with Python 3 and Codex CLI | The computer reads quotas through the local Codex App Server and sends them over USB. No Devboard needed. |
| Wi-Fi | Flipper Zero, the official ESP32-S2 Wi-Fi Devboard, and a Linux PC or VM on the same trusted network | You host your own HTTPS relay. The Devboard receives the readings and forwards them over GPIO. No PC cable while in use. |

Sign in to Codex CLI with the account whose quotas you want to display. The app does not open conversations or run Codex tasks. Your ChatGPT credentials remain on the computer running Codex CLI. The board keeps only its Wi-Fi and relay settings. Keep the HTTPS relay on a trusted LAN: **do not forward its port to the internet**.

## Get started over USB

1. Install the matching FAP from the catalogue when available, or build it from source (see below). For a manual install, copy it with qFlipper to **SD Card → apps → Tools**.
2. Close qFlipper, disconnect USB, open **Apps → Tools → Codex Quotas**, then reconnect USB.
3. From this companion directory on Linux, run:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python relais.py --demo
```

The demo uses fake values. For your own data, run `codex login status` and start `.venv/bin/python relais.py` without `--demo`. Use `--check` to test the account without the Flipper.

## Get started over Wi-Fi

Use the [English](WIFI-EN.md) or [French](WIFI.md) guide to build/flash the official Devboard, create your own certificate and relay token, test HTTPS, and provision the board over USB. No host name, account, certificate, or password is shared between installations. Use `wifi/doctor.py` to distinguish DNS, TLS, token, and relay/Codex issues. The relay caches a reading across clients and makes no Codex calls while unused.

After connecting the board with the Flipper **powered off**, open the app and press **Up**. The Devboard starts connecting when the app asks for a reading. Its status LED normally stays off:

| LED | Meaning |
| --- | --- |
| Brief blue | Board started |
| Brief cyan | Joined Wi-Fi |
| Quick green | Reading forwarded to the Flipper |
| Red, about one second | Wi-Fi lost, or unable to join after the initial grace period |
| Orange | Wi-Fi connected, but repeated relay or clock errors |

Persistent errors are rate-limited per type. To update an existing Codex Quotas Devboard, see the **app-only flash** section in the Wi-Fi guide so the Wi-Fi config partition is left intact.

## Controls

| Button | Action |
| --- | --- |
| Left or Right | Show remaining or used percentage |
| OK | Toggle reset countdowns |
| Hold OK | Switch English/French |
| Up | Switch USB/Wi-Fi |
| Down | Ask for a Wi-Fi refresh (the relay can reuse a recent reading) |
| Back | Exit |

When the relay stops responding, the display keeps the last reading and marks it as old. Reconnect or diagnose the relay instead of interpreting that value as live.

## Build and test

- **Flipper FAP**: run `./fbt fap_codex_quotas` from the RM repository root.
- **Official ESP32-S2 Devboard**: install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) and run `pio run -d wifi/board`. Flashing steps and file locations are in the Wi-Fi guides.

The [upstream host tests](https://github.com/MrOlim7/codex-quotas-flipper/tree/a310cd8844b5f6f1bf6d5d44db089735df76fa23/source/tests) cover the relay, frame parser and LED state.

[GPL-3.0](../LICENSE).
