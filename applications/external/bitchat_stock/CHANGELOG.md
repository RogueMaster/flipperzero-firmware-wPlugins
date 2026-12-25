v0.6:
Added private 1-to-1 end-to-end encrypted DMs using Noise_XX_25519_ChaChaPoly_SHA256 with automatic handshakes and delivery receipts.
Added decompression for compressed Bitchat packets (isCompressed / raw DEFLATE).
Added incoming message alerts (All, Vibe+LED, LED only, Off) persisted in config.txt.
Added custom quick preset messages loaded from /ext/apps_data/bitchat_stock/presets.txt (or preset= lines in config.txt).

v0.5:
Added UTF-8 rendering for Swedish and other Nordic letters in chat, nicknames and on-screen keyboard.
Added host tests for UTF-8 handling.

v0.4:
Fixed BLE message reception and sending with a GATT stream assembler and MTU-safe chunked notifications.
Added clock-sync re-announce.

v0.3:
Fixed BLE advertising overflow for the 128-bit Bitchat service UUID.
Improved MAC offset and Bluetooth status tracking.

v0.2:
Fixed a stack overflow on Save by moving packet and event buffers off thread stacks.

v0.1:
Initial release of the peripheral-only Bitchat BLE mesh client for official stock firmware.
