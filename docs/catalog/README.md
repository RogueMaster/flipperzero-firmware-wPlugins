# FZ WiFi Companion

On-device Flipper Zero companion for the official **ESP32-S2 Wi-Fi Developer Board V1** running [fz-wifi firmware](https://github.com/securecodelabs/fz-wifi). Scan 2.4 GHz access points, observe associated clients, watch live handshake indicators, and record standard PCAPNG captures straight to Flipper's SD card with simple button menus.

## Designed for easy on-device use

- **No laptop needed in the field:** Once the Wi-Fi board is flashed, run scans, client discovery, single-AP automation, and multi-AP batch sessions directly from the Flipper Zero screen.
- **Simple four-button controls:** Every screen displays its active **Left**, **OK**, and **Right** actions along the bottom footer, while **Back** cancels a running task or returns one screen at a time.
- **Guided single-AP and batch workflows:** Pick a scanned network and run passive capture or single-AP/batch automation without typing serial commands.
- **Live handshake visibility:** On-screen M1-M4 indicators and structural checks show capture progress in real time.
- **Direct SD card PCAPNG recording:** Completed captures are saved as binary PCAPNG files under /ext/apps_data/fz_wifi/captures/ with embedded metadata, ready to copy with qFlipper and convert offline.
- **Optional USB terminal bridge:** Connect Flipper over USB with DTR enabled if you also want serial commands or diagnostics.

## Required hardware and fz-wifi firmware

This app requires the **official Flipper Zero Wi-Fi Developer Board V1 (ESP32-S2)** flashed with matching firmware from the [fz-wifi firmware repository](https://github.com/securecodelabs/fz-wifi). It will not work with Flipper Zero alone, stock Blackmagic firmware, or Marauder firmware.

## How to install fz-wifi firmware

Flashing replaces the Wi-Fi board's firmware (not Flipper's firmware). Disconnect the Wi-Fi board from Flipper before flashing:

1. Download the latest firmware ZIP and its .sha256 checksum from [fz-wifi GitHub Releases](https://github.com/securecodelabs/fz-wifi/releases). Choose the **wifi** archive for full features, or **wifi_legacy** for the stock-driver profile without targeted deauthentication.
2. Connect the Wi-Fi Developer Board V1 directly to your computer with a USB data cable and close any open serial terminals.
3. Enter ROM download mode on the Wi-Fi board: hold **BOOT**, press and release **RESET**, then release **BOOT**.
4. Extract the release ZIP and run the exact esptool write_flash command shown in INSTALL.txt with your board's serial port. On Windows, you can also clone the [fz-wifi repository](https://github.com/securecodelabs/fz-wifi) and run setup.ps1, build.ps1, ports.ps1, and flash.ps1 as documented in the [fz-wifi Windows user guide](https://github.com/securecodelabs/fz-wifi/blob/main/docs/user-guide.md).
5. Press **RESET without holding BOOT** so the board starts the new firmware.
6. Power off Flipper Zero, attach the flashed Wi-Fi board to the GPIO header, power Flipper back on, make sure USB-UART Bridge is closed, and open **Apps - GPIO - FZ WiFi Companion**.

## Limitations and scope

- **2.4 GHz Wi-Fi only:** The official ESP32-S2 Wi-Fi Developer Board only supports 2.4 GHz channels. 5 GHz and 6 GHz networks, and clients that roam to 5 GHz, cannot be scanned or captured.
- **External board and fz-wifi firmware required:** Flipper Zero has no built-in Wi-Fi radio; the official ESP32-S2 Wi-Fi Dev Board V1 flashed with [fz-wifi](https://github.com/securecodelabs/fz-wifi) is mandatory.
- **Single-channel capture and bounded board queue:** Capture stays on the selected 2.4 GHz channel without channel hopping, and heavy wireless traffic can drop packets in the board's bounded RAM queue.
- **Structural validation only, no on-device recovery:** On-screen M1-M4 indicators and structural checks do not prove cryptographic validity or recover passwords on Flipper. Convert saved captures offline with [wifi-cap2hashcat](https://github.com/securecodelabs/wifi-cap2hashcat) and run authorized recovery on a computer with [wifi-gpu](https://github.com/securecodelabs/wifi-gpu) or Hashcat.
- **Exit cleanly before using qFlipper:** Stop any active recording, return to Home, and press **Back** to exit before reconnecting qFlipper. Power loss, disconnects, or SD errors leave a .partial file to mark unfinished captures.
- **Authorized networks only:** Use this app and firmware only on networks and devices you own or have explicit permission to assess.
