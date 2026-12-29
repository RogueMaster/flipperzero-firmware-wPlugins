# MeshTalk for Flipper Zero

Download and setup guide for the [MTools Tec LoRa Mesh Module for Flipper Zero](https://shop.mtoolstec.com/product/lora-mesh-module-for-flipper-zero).

## Install the Flipper app

1. Build with uFBT as described in the [README](README.md) or use a matching [CI artifact](https://github.com/mtoolstec/fz-meshtalk/actions). The [older preview](https://github.com/mtoolstec/fz-meshtalk/releases/tag/v1.0-preview.1) predates the configurable clock offset.
2. Copy `gat_mesh.fap` to `apps/GPIO/` on the microSD card using qFlipper or a card reader.
3. Power off the Flipper, attach the antenna to the module and fit the module to the GPIO header. Never transmit without an antenna. Set your local radio region and observe power limits.
4. Open **Apps → GPIO → MeshTalk**. Let the app detect the radio or choose **Right → Radio mode**. Select a channel or contact with **Left** and compose a message with **OK**.

## Which firmware do I need?

Match your group’s network and channel settings. MeshCore and Meshtastic operate separately. The same Flipper app works with both. Changing Radio mode does not install firmware on the module.

- **MeshCore** uses Companion firmware with serial support. Disconnect your phone if it holds the serial session.
- **Meshtastic** needs Serial enabled in PROTO mode. Use a 250 ms timeout and disable echo and console override.

To change the module firmware, back up settings, open the [MTools Web Flasher](https://mtoolstec.com/flasher/) in desktop Chrome or Edge and select **LoRa Mesh Module for Flipper Zero**. Confirm the device and system before flashing over a USB data cable.

## Troubleshooting

If the app reports **Busy**, close USB-UART Bridge and any other app using the serial port. If you see an API mismatch, check the release notes and use a compatible build. Message history is stored unencrypted on the microSD card.

[Contact support](https://shop.mtoolstec.com/contact-us) with your Flipper firmware version, radio firmware and the message on screen.
