A peripheral-only Bitchat BLE mesh client for official stock Flipper Zero firmware. Nearby iPhone, Android, or Mac devices running Bitchat automatically discover and connect to the Flipper without pairing so you can read and send messages in public #mesh chat or private 1-to-1 encrypted DMs.

## Features

- Official stock firmware support, built with the official Flipper Zero SDK.
- Bitchat v1 wire protocol with Ed25519 signed announcements and messages.
- Public #mesh chat and private 1-to-1 end-to-end encrypted DMs (Noise XX + ChaCha20-Poly1305).
- Decompression of compressed Bitchat payloads (raw DEFLATE).
- Incoming message alerts (sound, vibration, and LED blink) with selectable modes in the menu.
- Scrollable chat history and customizable quick preset messages loaded from the SD card.
- Built-in on-screen keyboard for composing messages.
- Swedish and other Nordic letters are rendered in chat and nicknames.
- Optional external keyboards: I2C CardKB or a GPIO UART ASCII keyboard.
- Sends a leave notice on exit and restores the default Bluetooth profile so the Flipper mobile app reconnects normally.

## Controls

- Up and Down scroll the chat history.
- Left and Right cycle quick preset messages.
- Short OK opens the on-screen keyboard for the active target (#mesh or @peer DM).
- Long OK opens the menu: chat target (#mesh or private DM peer), peers and info, alerts mode, change nickname, send announce, and clear chat.
- Back exits the app.

## Requirements

- A nearby phone or computer running Bitchat that connects to the Flipper as the Bluetooth central.
- Bluetooth must be enabled on the Flipper Zero.

## Limitations

- Peripheral-only: the Flipper cannot scan for or connect to other devices, and does not relay messages.

## Credits

Thanks to Jack Dorsey and Permissionless Tech for the original Bitchat concept and BLE mesh protocol.

Source code and full documentation: [flipper-bitchat-stock on GitHub](https://github.com/runestone74/flipper-bitchat-stock)
