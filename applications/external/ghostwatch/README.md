# GhostWatch

Defensive **Tri-Band RF and GNSS Anti-Spoofing Sentinel** companion app for Flipper Zero paired with an ESP32-C6 GPIO board (such as the Rabbit-Labs Ghost Board) and an optional GNSS module.

GhostWatch automatically enables 5V on GPIO on launch and turns it off on exit.

## Features

- **Sentinel HUD:** Fused 6-sensor GNSS anti-spoofing and jamming threat gauge with vibration and LED alerts on CRITICAL events.
- **Live 2.4 GHz Spectrum Analyzer:** 16-channel IEEE 802.15.4 energy-detection bar graph (Ch 11-26) with adaptive baseline ticks directly on the Flipper screen.
- **Mini Polar GNSS Skyplot:** Real-time satellite azimuth and elevation radar with one-button **RF Fingerprint Zone** saving for GPS-free indoor location verification and cold-boot spoof detection.
- **True Tri-Band Sentinel:** Passively monitors Flipper Zero's internal **CC1101 Sub-GHz radio** (315, 433.92, 868.35, and 915 MHz) alongside **L1 GNSS (1575 MHz)** and **2.4 GHz ED** on one screen.
- **CSI Perimeter Tripwire Sentry:** Uses ESP32-C6 Wi-Fi 6 Channel State Information (CSI) as an armable room motion tripwire with a 5-second exit delay, live sparkline, and MicroSD breach logging.
- **Hidden Camera Detector and Audio Geiger Foxhunt:** Detects sustained streaming Wi-Fi emitters and camera OUIs, then locks onto any Wi-Fi emitter or BLE tracker with a live RSSI meter and piezo Geiger counter clicks.
- **Remote Control Menu:** Toggle SoftAP Web UI stealth mode, cycle RGB LED modes, run built-in indoor spoof/jam/drone simulators, save RF zones, arm CSI Sentry, or switch UART ports (USART 13/14 or LPUART 15/16).

## Controls

- **Left / Right:** Switch between the 7 screens.
- **OK on Skyplot:** Save current ambient RF environment as an RF Fingerprint Zone.
- **OK on Tri-Band:** Toggle internal CC1101 Sub-GHz sweep on or off.
- **OK / Up / Down on CSI Sentry:** Arm or disarm tripwire, recalibrate quiet room, or clear breach log.
- **OK / Up / Down on Foxhunt:** Cycle locked target, mute or unmute piezo Geiger audio, or stop foxhunt.
- **Up / Down / OK on Control:** Navigate and toggle board settings.
- **Back:** Exit GhostWatch and restore 5V GPIO power state.

## Hardware Requirements

- **Flipper Zero** (Tri-Band Sub-GHz page works standalone even without a GPIO board connected).
- **ESP32-C6 GPIO Board** (such as the Rabbit-Labs Ghost Board) flashed with GhostWatch firmware over UART0 (GPIO 16/17 to Flipper Pins 13/14 at 115200 baud).
- **Optional GNSS Module** (such as Rabbit-Labs Quectel LC86L) and FAT32 MicroSD card for live satellite skyplots and forensic logging.
