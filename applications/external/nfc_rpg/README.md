# NFC RPG

Turn real-world NFC tags into XP, loot, and epic boss battles!

**NFC RPG** transforms your Flipper Zero into a handheld monster-hunting RPG powered by the everyday NFC cards and tags around you. Scan transit cards, hotel keycards, NFC stickers, or game figures to level up your hero, unlock rare gear evolutions, and survive random boss ambushes.

## Screenshots

| Main Menu | Hero & Gear |
| :---: | :---: |
| <img width="256" alt="Main Menu" src="https://github.com/user-attachments/assets/ed2b7345-1557-41bb-b338-e9fdbfd63914" /> | <img width="256" alt="Hero Stats" src="https://github.com/user-attachments/assets/7008c242-0b3a-43c8-963b-1da6e55fe147" /> |

| NFC Scanning | Tag Used |
| :---: | :---: |
| <img width="256" alt="Scanning" src="https://github.com/user-attachments/assets/2dcba43e-aefe-4813-94cc-f29baa023c8e" /> | <img width="256" alt="Gameplay" src="https://github.com/user-attachments/assets/70fb185e-d8ba-4c24-8d5e-ff4d08b27e51" /> |

## Features

* **Scan to Level Up:** Tap any ISO14443-3A NFC tag to gain random stat boosts (**Max HP**, **ATK**, **DEF**, **LCK**). Every card's Unique ID (UID) is logged to your SD card so you have to hunt down new tags in the wild to keep growing stronger.
* **Tag Rarity System:** Tags are hashed into **Common**, **Rare**, and **Legendary** tiers—with Legendary tags granting double stat surges and bonus Healing Potions.
* **Random Boss Encounters:** After scanning at least 3 tags, new scans have a chance to trigger a turn-based boss ambush against monsters like the *RFID Dragon* and *Crypto Lich*. Defeat them for a massive **+3 Level** boost.
* **Evolving Pixel-Art Hero:** Watch your 1-bit hero sprite evolve from a **Novice** into a sword-and-shield **Knight** at Level 5 and a crowned **Paladin** at Level 10.
* **Tag History & Persistent Saves:** Track your career stats, browse your scanned UID collection, and keep your progress saved safely on your SD card.

## Controls

| Button | Action |
| :--- | :--- |
| **Up / Down** | Navigate menus and scroll through scanned tags |
| **OK** | Select option / Normal Strike in battle |
| **Right** | Heavy Strike in battle (higher damage, lower accuracy) |
| **Left** | Drink Healing Potion in battle |
| **Back** | Return to previous menu / Cancel scan |

## Disclaimer

**NFC RPG is strictly read-only.** It only reads the public Unique Identifier (UID) during standard ISO14443-3A polling and never sends write, format, or modification commands to your tags. However, this software is provided "as is" without warranty of any kind—use at your own risk.
