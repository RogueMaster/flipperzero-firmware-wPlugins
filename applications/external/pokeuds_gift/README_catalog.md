# PokeUDS Gift

Sends Mystery Gifts to a 3DS from a Flipper Zero with a Wi-Fi board. The 3DS receives them in the game itself, under **Mystery Gift > Receive Gift > Local Wireless**.

It is made for X, Y, Omega Ruby, Alpha Sapphire, Sun, Moon, Ultra Sun and Ultra Moon. Omega Ruby, Sun, Moon and Ultra Sun are confirmed on a real 3DS; the others are untested.

# What you need

- The official Wi-Fi Developer Board (ESP32-S2), or a BW16 board (RTL8720DN), with this project's firmware on it. **It replaces the firmware that is on the board now**, so make a backup first.
- The gift files on the SD card. The app has none of its own.
- For Sun, Moon, Ultra Sun and Ultra Moon: game version 1.2 and a patch on the 3DS, which needs Luma3DS. The others need nothing on the 3DS.

The board firmware, the gift files, the patches and all the steps are on [the project page](https://github.com/IdontexistVX/pokeuds-gift).

# How to use it

- Attach the board and open the app.
- Pick the game, the language and the gift, and press OK.
- On the 3DS, choose to receive a gift over local wireless.

Back up your save before you receive gifts.

# Credits

The gift protocol was worked out by [PokeUDS](https://github.com/Gr3nSkyDragon/PokeUDS). This is a fan project, not affiliated with or endorsed by the makers of the games or the 3DS.
