# Codex Quotas 1.5: Wi-Fi quick start

[Instructions détaillées en français](WIFI.md)

You need a Flipper Zero, the **official ESP32-S2 Wi-Fi Devboard**, a trusted 2.4 GHz network and a Linux host or VM with Python 3, OpenSSL and Codex CLI. The relay exposes quota percentages and reset countdowns only. Your ChatGPT session stays on the server. Keep the port local; do not forward it to the Internet.

## Server

1. Set a stable LAN address and LAN DNS name (for example `quota.home.arpa`). The board and provisioning PC must resolve the name.
2. Extract into `~/codex-quotas-wifi` and enter that folder. Sign in with `codex login` as the Linux service user; on an eligible headless account use `codex login --device-auth`. You may skip sign-in for demo mode.
3. Generate certificates and a relay token. Replace the sample name and LAN address.

```bash
cd ~/codex-quotas-wifi
python3 wifi/setup_relay.py --host quota.home.arpa --output ~/.config/codex-quotas-wifi
read -rp "Server LAN IPv4: " RELAY_BIND
python3 relais_wifi.py --bind "$RELAY_BIND" --config ~/.config/codex-quotas-wifi --demo
```

## Computer and board

Copy only `ca.crt` and `token` to a private folder on your PC. Do **not** copy `server.key` or any Codex login files. Check the URL from the same Wi-Fi first (replace the file paths):

```bash
python3 wifi/doctor.py --url https://quota.home.arpa:8765/v1/quotas --ca ./ca.crt --token-file ./token
```

Use a USB data cable to flash the Devboard. Hold BOOT, press and release RESET, then release BOOT to enter flash mode. This replaces the existing Devboard firmware. Use a matching firmware package or build with `pio run -d wifi/board`. For a source build, copy `bootloader.bin`, `partitions.bin` and `firmware.bin` from `wifi/board/.pio/build/flipper-wifi-devboard/` into `firmware/devboard/`. Copy `boot_app0.bin` from the framework's `tools/partitions/` folder (usually `~/.platformio/packages/framework-arduinoespressif32/`) into the same directory. On Windows, use `py -m venv .venv`, `.venv\Scripts\python.exe` and your COM port instead of the Linux Python and serial paths below.

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt 'esptool>=5,<6'
.venv/bin/python -m esptool --chip esp32s2 --port /dev/ttyACM0 --before no-reset --after no-reset write-flash \
  0x1000 firmware/devboard/bootloader.bin \
  0x8000 firmware/devboard/partitions.bin \
  0xe000 firmware/devboard/boot_app0.bin \
  0x10000 firmware/devboard/firmware.bin
```

Press RESET. Check the serial port again; it can change. Provision the board over USB:

```bash
.venv/bin/python wifi/configure_board.py --port /dev/ttyACM0 \
  --url https://quota.home.arpa:8765/v1/quotas --ca ./ca.crt --token-file ./token
```

The board prompts for the Wi-Fi network and password locally. It needs a valid clock to check TLS. Use `--ntp` if your LAN requires a specific time server.

## Flipper

Install the FAP built for your Flipper firmware. With the Flipper powered off, attach the board to GPIO. Power on, open Codex Quotas, and press **Up** for Wi-Fi. Press **Down** to request a refresh; a cached reading can be reused. Press Up again to return to USB.

Once demo mode works, stop the demo relay and run it without `--demo`. For a persistent relay, the [systemd user-service instructions](WIFI.md#4-activer-le-service-permanent) use the supplied service template and the same Linux account. You can reinstall the stock Devboard firmware from [Flipper's official update guide](https://developer.flipper.net/flipperzero/doxygen/dev_board_fw_update.html).

## App-only flash (keep existing Wi-Fi settings)

For a board already running Codex Quotas Wi-Fi 1.4 or 1.5 with this project's partition map, write just the app. Enter flash mode manually, identify the board's serial port again, and use:

```bash
.venv/bin/python -m esptool --chip esp32s2 --port /dev/ttyACM0 --before no-reset --after no-reset write-flash \
  0x10000 firmware/devboard/firmware.bin
```

Do not erase the entire flash: the saved Wi-Fi and relay config are in a separate partition. If another firmware changed the layout, follow the full install instructions and provision the board again. See the [LED legend](README.md#get-started-over-wi-fi).
