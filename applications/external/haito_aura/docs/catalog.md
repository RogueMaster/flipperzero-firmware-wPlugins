# \[haito\] aura

See the radio activity around you. aura only listens: it shows where something is transmitting and how strong it is. It never transmits, jams, replays or connects to anything.

## Modules

- **Sub-GHz 433/868:** activity on seven fixed frequencies from 433.42 to 869.85 MHz, measured against a noise floor the app learns by itself. Uses the internal CC1101, no extra hardware needed.
- **Locator (Sub-GHz):** one frequency with a large level bar, peak hold and the value in dBm. The vibration pulses faster as the signal gets stronger, an optional tone rises in pitch. Left and Right change the frequency, OK switches the tone on or off.
- **2.4 GHz (NRF24):** spectrum across 126 channels from 2400 to 2525 MHz, with markers for Wi-Fi channels 1, 6 and 11. It shows transmitters close by, above about -64 dBm. Needs an NRF24L01+ module on the GPIO header (CE on pin 6, CSN on pin 4 or pin 7).
- **Wi-Fi (ESP32):** access points sorted by signal strength, up to 24 networks. Needs an ESP32 board running Marauder on the UART (pins 13 and 14), for example the official Wi-Fi devboard.
- On the AIO board V1.4, set the slide switch to NRF24 for 2.4 GHz and to ESP32 for Wi-Fi.

## Language

English by default. German can be selected in the main menu, the choice is saved.

## Use responsibly

Use aura on your own premises and devices, or with the owner's permission.

Source code, photos and hardware notes: [github.com/alainszerdahelyi/haito-aura](https://github.com/alainszerdahelyi/haito-aura)
