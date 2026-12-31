# Metroflip
Metroflip is a multi-protocol metro card reader app for the Flipper Zero, inspired by the Metrodroid project. It enables the parsing and analysis of metro cards from transit systems around the world, providing a proof-of-concept for exploring transit card data in a portable format. 

# Author
[@luu176](https://github.com/luu176)

# Discord Community Server 

Please join the server https://discord.gg/NR5hhbAXqS if you have any questions for me.
---

![Menu-Top-Screenshot](screenshots/Menu-Top.png)

# Setup Instructions

## Using a pre-built release: Stable (Recommended) or Beta (Newer updates, less stable)
1. Download the appropriate `metroflip.fap` file from the [Releases section](https://github.com/luu176/Metroflip/releases).
2. Drag and drop the `metroflip.fap` file into the `apps` folder on your Flipper Zero's SD card.

## Manual Build Instructions
To build Metroflip manually, follow these steps:

1. **Install Git**  
   Download and install Git on your Windows computer.  
   Run the first command to download the app:  

**Either**:
Stable Release (recommended): 
```git clone https://github.com/luu176/Metroflip.git```

**OR**:
Beta (newer updates but not fully tested): 
```git clone --single-branch --branch dev https://github.com/luu176/Metroflip.git```

2. **Navigate to the Project Folder**  
Run the second command to enter the app folder:  

```cd Metroflip```

3. **Install Python**  
Download and install Python from the [official website](https://www.python.org).  

4. **Install UFBT**  
Run the third command to install UFBT:  

```pip install ufbt```

5. **Update and Build the Project**  
Run the following commands in order to build the app:  

```ufbt update```
```ufbt fap_metroflip```

6. **Connect Your Flipper Zero**  
Ensure your Flipper Zero is connected via USB and close the qFlipper application (if it’s open).  

7. **Launch the Build**  
Run the final command to launch the app on your flipper:  

```ufbt launch```

---

# Metroflip - Card Support TODO List

This is a list of metro cards and transit systems that need support or have partial support.

## ✅ Supported Cards

| **Card / Agency**  | **City / Country**                           | **Card Type**     |
|--------------------|----------------------------------------------|-------------------|
| **BIP (GTT)**      | 🇮🇹 Turin / Piedmont, Italy                   | Calypso           |
| **Bip!**           | 🇨🇱 Santiago de Chile, Chile                  | MIFARE Classic    |
| **MetroSD / SDGO** | 🇩🇴 Santo Domingo, Dominican Republic         | MIFARE Classic    |
| **Charliecard**    | 🇺🇸 Boston, MA, USA                           | MIFARE Classic    |
| **Clipper**        | 🇺🇸 San Francisco, CA, USA                    | MIFARE DESFire    |
| **Go Card**        | 🇦🇺 Gold Coast, QLD, Australia                | MIFARE Classic    |
| **Intertic**       | 🇫🇷 France, About 21 Cities / Companies       | ST25TB            |
| **ITSO**           | 🇬🇧 United Kingdom                            | MIFARE DESFire    |
| **Metromoney**     | 🇬🇪 Tbilisi, Georgia                          | MIFARE Classic    |
| **myki**           | 🇦🇺 Melbourne (and surrounds), VIC, Australia | MIFARE DESFire    |
| **Navigo**         | 🇫🇷 Paris, France                             | Calypso           |
| **nol**            | 🇦🇪 Dubai, UAE                                | MIFARE DESFire    |
| **Octopus**        | 🇭🇰 Hong Kong                                 | FeliCa            |
| **Opal**           | 🇦🇺 Sydney (and surrounds), NSW, Australia    | MIFARE DESFire    |
| **Opus**           | 🇨🇦 Montreal, QC, Canada                      | Calypso           |
| **Rav-Kav**        | 🇮🇱 Israel                                    | Calypso           |
| **RENFE**          | 🇪🇸 Spain                                     | MIFARE Classic    |
| **SmartRider**     | 🇦🇺 Perth, WA, Australia                      | MIFARE Classic    |
| **Suica**          | 🇯🇵 Japan                                     | FeliCa            |
| **T-Mobilitat**    | 🇪🇸 Barcelona, Spain                          | ISO 14443-4A      |
| **Troika**         | 🇷🇺 Moscow, Russia                            | MIFARE Classic    |
| **Trt**            | 🇨🇳 Tianjin, China                            | MIFARE Ultralight |

### New in the beta

How these cards store their data is known from other open source projects, mostly Metrodroid: see
[CREDITS.md](CREDITS.md). The last column tells how the app was tested:

- ✅ with the data of a real card
- 🧪 only with made-up cards so far. If you have one of these, please tell in an
  [issue](https://github.com/luu176/Metroflip/issues) whether everything is right. The saved file helps a lot, but it
  holds everything that is on the card, so think twice before you publish the one of a personal card

| **Card / Agency** | **City / Country** | **Card Type** | **Shows** | |
|---|---|---|---|---|
| **Cashbee** | 🇰🇷 South Korea | ISO 14443-4A | Balance, last trips with their stations, top-ups | ✅ trips and payments only |
| **EZ-Link, NETS FlashPay** | 🇸🇬 Singapore | ISO 14443-4B (CEPAS) | Balance, last trips and top-ups | ✅ |
| **HSL**, also the paper ticket | 🇫🇮 Helsinki, Finland | MIFARE DESFire, Ultralight | Balance, tickets, last trips | ✅ |
| **MOBIB** | 🇧🇪 Brussels / Belgium | Calypso | Tickets, last trips | ✅ blank card only |
| **Movilidad Integrada** | 🇲🇽 Mexico City, Mexico | Calypso | Balance, last top-up, last trips with the line | ✅ |
| **ORCA** (first version) | 🇺🇸 Seattle, WA, USA | MIFARE DESFire | Balance, last trips and top-ups | ✅ |
| **OV-chipkaart** | 🇳🇱 Netherlands | MIFARE Classic, needs keys | Balance, trips, top-ups, products | ✅ |
| **T-Money** | 🇰🇷 South Korea | ISO 14443-4A | Balance, last trips with their stations | ✅ |
| **T-Union** (交通联合) | 🇨🇳 China | ISO 14443-4A | Balance, last trips with their stations | ✅ |
| **Compass**, paper ticket | 🇨🇦 Vancouver, BC, Canada | MIFARE Ultralight | Ticket, last taps, card number | ✅ |
| **Moscow**, paper tickets | 🇷🇺 Moscow, Russia | MIFARE Ultralight | Ticket, trips left, last trip | ✅ |
| **Ventra**, paper ticket | 🇺🇸 Chicago, IL, USA | MIFARE Ultralight | Ticket, last taps | ✅ |
| **Bilhete Único** | 🇧🇷 São Paulo, Brazil | MIFARE Classic, needs keys | Balance, last trip and top-up | 🧪 |
| **Bonobús** | 🇪🇸 Cádiz, Spain | MIFARE Classic, needs keys | Balance, last trips and top-ups | 🧪 |
| **Carta Mobile**, also the paper ticket | 🇮🇹 Pisa, Italy | Calypso, MIFARE Ultralight | Tickets, last trips | 🧪 |
| **City cards of China**: Beijing, Shenzhen Tong, Wuhan Tong, Suzhou Tong, Tianfu Tong, Lingnan Pass, City Union (Shanghai and others) | 🇨🇳 China | ISO 14443-4A | Balance, last trips and top-ups, in Shanghai, Shenzhen and Hangzhou with the station | 🧪 |
| **Clipper**, paper ticket | 🇺🇸 San Francisco, CA, USA | MIFARE Ultralight | Ticket, last rides | 🧪 |
| **Envibus, KorriGo, OùRA, Pass Pass, TaM, Tisséo (Pastel), TransGironde** | 🇫🇷 Sophia Antipolis, Brittany, Grenoble, Lille, Montpellier, Toulouse, Gironde | Calypso | Tickets, last trips | 🧪 |
| **Gautrain** | 🇿🇦 Johannesburg and Pretoria, South Africa | MIFARE Classic, needs keys | Balance, trips, card number | 🧪 |
| **Hafilat** | 🇦🇪 Abu Dhabi, UAE | MIFARE DESFire | Tickets, last trips | 🧪 |
| **K-Cash, MOIBA, NAMANE, Rail+** | 🇰🇷 South Korea | ISO 14443-4A | Balance, last trips and top-ups | 🧪 |
| **Kartu Multi Trip, MRT Jakarta** | 🇮🇩 Jakarta, Indonesia | FeliCa | Balance, last trips | 🧪 |
| **Kazan** | 🇷🇺 Kazan, Russia | MIFARE Classic | Balance or ticket, last trip | 🧪 |
| **Lisboa Viva** | 🇵🇹 Lisbon, Portugal | Calypso | Tickets, Zapping balance, last trips | 🧪 |
| **Macau Pass** | 🇲🇴 Macau | ISO 14443-4A | Balance, last payments | 🧪 |
| **metroCARD** | 🇦🇺 Adelaide, SA, Australia | MIFARE DESFire | Tickets, last trips | 🧪 |
| **METRO Q Card** | 🇺🇸 Houston, TX, USA | MIFARE Classic, needs keys | Balance, kind of ticket | 🧪 |
| **Moscow Social Card** | 🇷🇺 Moscow, Russia | MIFARE Classic | Tickets, last trip | 🧪 |
| **Oyster** (first type) | 🇬🇧 London, United Kingdom | MIFARE Classic, needs keys | Balance, tickets, trips | 🧪 |
| **Podorozhnik**, also in the Two Cities card | 🇷🇺 Saint Petersburg, Russia | MIFARE Classic | Balance, last trip and top-up | 🧪 |
| **RicaricaMi** | 🇮🇹 Milan, Italy | MIFARE Classic, needs keys | Tickets, last trips | 🧪 |
| **Snapper** | 🇳🇿 Wellington, New Zealand | ISO 14443-4A | Balance, last trips and top-ups | 🧪 |
| **Suburban trains**: SZPPK, SevPPK, SKPPK | 🇷🇺 Saint Petersburg, Yaroslavl, North Caucasus, Russia | MIFARE Classic | Tickets, last trip | 🧪 |
| **Touch 'n Go** | 🇲🇾 Malaysia | MIFARE Classic, needs keys | Balance, trips, top-up | 🧪 |
| **U-Money** | 🇲🇳 Ulaanbaatar, Mongolia | ISO 14443-4A | Balance, last trips and top-ups | 🧪 |
| **Umarsh**: Yoshkar-Ola, Strizh, Barnaul, Vladimir, Kirov, SitiCard, OMKA, Penza, Ekarta, Crimea | 🇷🇺 Russia | MIFARE Classic, needs keys | Balance or ticket, last trip | 🧪 |
| **Venezia Unica**, also the paper ticket | 🇮🇹 Venice, Italy | Calypso, MIFARE Ultralight | Tickets, last trips | 🧪 |
| **Waltti** | 🇫🇮 39 other regions of Finland | MIFARE DESFire | Balance, tickets, last trips | 🧪 |
| **Warsaw City Card** | 🇵🇱 Warsaw, Poland | MIFARE Classic, needs keys | Ticket, last trips | 🧪 |
| **Zolotaya Korona** | 🇷🇺 Russia | MIFARE Classic, needs keys | Balance, last trip and top-up | 🧪 |

Any other Calypso card with a purse shows its balance, the last top-up and the last payments.

Only the number can be read from these, the rest is locked or not on the card: **AT HOP** (Auckland), **Astana
Transcard**, **Compass, Breeze, EASY and FREEDOM** (Vancouver, Atlanta, Miami, Philadelphia), **HOLO** (Honolulu),
**Hop Fastpass** (Portland), **Istanbulkart**, **Nortic** (Norway and Sweden), **PRESTO** (Ontario).

## 🔑 MIFARE Classic cards that need keys

Some MIFARE Classic cards have keys of their own. When Metroflip says "Keys needed":

1. Press OK to open the NFC app of the Flipper Zero, and read the card there
2. [Find all of its keys](https://flipper.wiki/mifareclassic/)
3. Save the card in the NFC app. It only keeps the keys of cards that are saved
4. Leave the NFC app. Metroflip comes back and scans, hold the card to it again: it uses these keys

A file that the NFC app has saved can be opened too: copy it from `nfc` to `apps_data/metroflip` on the SD card, and choose
"Saved" in the menu.

## 🛠️ Add a card

[scenes/plugins/README.md](scenes/plugins/README.md) explains how.

---

# Credits
- **App Author:** [@luu176](https://github.com/luu176)
- **Info Slaves:** [@equipter](https://github.com/equipter), [@TheDingo8MyBaby](https://github.com/thedingo8mybaby), [@ry4000](https://github.com/ry4000), [@WillyJL](https://github.com/WillyJL), 
- **BIP GTT Parser:** [@filippo-ferrando](https://github.com/filippo-ferrando)
- **Bip! Parser:** [@rbasoalto](https://github.com/rbasoalto), [@gornekich](https://github.com/gornekich)
- **Charliecard Parser:** [@zacharyweiss](https://github.com/zacharyweiss)
- **Clipper Parser:** [@ke6jjj](https://github.com/ke6jjj)
- **Go Card Parser:** [@luu176](https://github.com/luu176)
- **Intertic Parser (21 Cities):** [@luu176](https://github.com/luu176), [@gentilkiwi](https://github.com/gentilkiwi)
- **ITSO Parser:** [@gsp8181](https://github.com/gsp8181), [@hedger](https://github.com/hedger), [@gornekich](https://github.com/gornekich)
- **Metromoney Parser:** [@Leptopt1los](https://github.com/Leptopt1los)
- **myki Parser:** [@gornekich](https://github.com/gornekich)
- **Navigo Parser:** [@luu176](https://github.com/luu176), [@DocSystem](https://github.com/docsystem)
- **nol Parser:** [@zinongli](https://github.com/zinongli)
- **Octopus Parser:** [@zinongli](https://github.com/zinongli)
- **Opal Parser:** [@gornekich](https://github.com/gornekich)
- **Opus Parser:** [@DocSystem](https://github.com/docsystem)
- **Rav-Kav Parser:** [@luu176](https://github.com/luu176)
- **RENFE Parser:** [@BocamoCM](https://github.com/BocamoCM)
- **SmartRider Parser:** [@luu176](https://github.com/luu176)
- **Suica Parser:** [@zinongli](https://github.com/zinongli)
- **T-Mobilitat Parser:** [@luu176](https://github.com/luu176)
- **T-Money Parser:** [@justus-perlwitz](https://github.com/justus-perlwitz)
- **Troika Parser:** [@gornekich](https://github.com/gornekich)
- **TRT Parser:** [@luu176](https://github.com/luu176), [@zinongli](https://github.com/zinongli)
- **v1.1 Memory Safety:** [@FatherDivine](https://github.com/FatherDivine)
- **All other cards, the stations and their licences:** [CREDITS.md](CREDITS.md)

---

### Special Thanks
Huge thanks to [@equipter](https://github.com/equipter) & [@ry4000](https://github.com/ry4000) for helping out the Discord community!
