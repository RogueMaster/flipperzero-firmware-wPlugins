# Flipper Smart IR Remote (Akıllı IR Kumanda)

[![Build](https://github.com/bcanata/flipper-smart-ir-remote/actions/workflows/build.yml/badge.svg)](https://github.com/bcanata/flipper-smart-ir-remote/actions/workflows/build.yml)
[![App Store](https://img.shields.io/badge/App_Store-iPhone-0D96F6?logo=apple&logoColor=white)](https://apps.apple.com/app/id6849606680)

A universal IR remote for Flipper Zero — **TV, audio, projector and set-top box** — that works on
**code families** (protocol + address) instead of blindly firing a list of Power codes. Once one
code hits, it opens **every button** of that device's remote and saves it as a normal `.ir` file you
can use in the stock Infrared app.

*Türkçe açıklama aşağıda.*

| Menu | Test key | Scanning | Paused on a hit |
|---|---|---|---|
| ![](docs/en/menu.png) | ![](docs/en/secim.png) | ![](docs/en/tarama_calisiyor.png) | ![](docs/en/tarama.png) |

| Full remote | Command explorer | Identify | Saved file in the stock Infrared app |
|---|---|---|---|
| ![](docs/en/kumanda.png) | ![](docs/en/gezgin.png) | ![](docs/en/tani.png) | ![](docs/kaydedilen_kumanda.png) |

| Device category | Brand list (A–Z, Left/Right jumps a letter) | Scanning one brand |
|---|---|---|
| ![](docs/en/kategori.png) | ![](docs/en/markalar.png) | ![](docs/en/marka_tarama.png) |

## Features

- **Scan** with a non-toggling test key (Vol+ or Mute when the TV is on, Power when it is off).
  Pause with OK, step back/forward one code at a time with Left/Right (reaction lag won't make you
  miss the hit), resend with Up, resume with Down. Press **OK ("Bu!")** on the code that worked to
  open the whole remote.
- **Identify**: point any working remote at the Flipper and press a key; the family is decoded
  and looked up directly, no scanning needed.
- **Device categories**: TV, Audio (soundbars, AV receivers, speakers, CD), Projector and
  Set-top box (cable/satellite/DVB-T/streaming). Switch with *Device* in the main menu.
- **Brand list**: alphabetical, with the number of known codes per brand. Up/Down scrolls,
  Left/Right jumps to the previous/next letter. OK scans only that brand's codes (or opens the
  remote directly if the brand has a single code). Only the visible rows are read from the SD card,
  so even the 195-brand audio list costs almost no RAM.
- **Save** the found remote to `/ext/infrared/<name>.ir` (parsed and raw signals).
- **Command explorer**: step through every command of the found address to discover buttons
  missing from the database, and add them to the remote.
- **Raw-only remotes are not lost**: captures that Flipper cannot decode are kept as raw sets,
  grouped by protocol + address where the protocol could be identified, and scanned last.
- **Favorites**: "★ Add to favorites" saves the remote as `.ir` and adds it to the Flipper's own
  favorites (`/ext/favorites.txt`, shared with Archive → Favorites). The app's *Favorites* menu lists
  them and opens any favorite `.ir` (parsed and raw keys) as a remote.
- **Phone link (BLE)**: an opt-in mode that turns the Flipper into a thin IR bridge for the iPhone
  companion app (see below). It advertises as `SmartIR <name>` with its own MAC and bonding keys, so
  the phone's bond with the official Flipper app is untouched; leaving the screen restores the
  default Bluetooth profile.
- **English and Turkish UI** — switch with *Language* in the main menu; the choice is remembered
  (`/ext/apps_data/uni_ir/dil`). English is the default.
- Encoders for protocols Flipper has no encoder for (**JVC, Sharp, Denon, Mitsubishi, Thomson**),
  so the explorer works on those families too. Definitions follow
  [IrpTransmogrifier](https://github.com/bengtmartensson/IrpTransmogrifier)'s `IrpProtocols.xml`; on
  730 of 738 real captures the encoder output decodes to identical bits (both frames).

## iPhone companion app (`apple/`)

iOS has no IR blaster, so the iPhone app does the thinking and the Flipper does the transmitting:
the databases and all logic run on the phone (the same C reader/encoders compiled for iOS), and only
"send this", "listen", and "write this file" go over Bluetooth ([protocol](docs/PROTOCOL.md)).

| Home & favorites | Remote | Scan | Brands | Identify |
|---|---|---|---|---|
| ![](docs/ios/home.png) | ![](docs/ios/remote.png) | ![](docs/ios/scan.png) | ![](docs/ios/brands.png) | ![](docs/ios/identify.png) |

- Connects automatically to a Flipper in *Phone link* mode (PIN confirmation on first pairing).
- Device type tiles, brand list with search and A–Z index, scan with test keys, identify.
- Remote screen laid out like a real remote (power/source/mute, D-pad, volume & channel rockers,
  number pad, transport, colour and app keys, "More").
- Favorites on the phone (stored with every key, independent of database updates) and
  "Save to Flipper" with an optional *add to Flipper favorites*.
- English / Turkish following the phone's language.

Build (Xcode 26, iOS 17+): `cd apple/SmartIRApp && xcodegen generate`, open the project, set your
signing team and run on a device (the simulator has no Bluetooth; it uses a built-in demo link).
`swift test` runs the database tests and `swift run smartir all` exercises every protocol command
from a Mac against a Flipper in Phone link mode.

**[Download on the App Store](https://apps.apple.com/app/id6849606680)** (free). The App Store build
bundles only the public-domain (CC0) Flipper-IRDB databases; if the Flipper app carries the larger
databases, the iPhone app copies them from the Flipper over Bluetooth. Website:
[smartir.canata.dev](https://smartir.canata.dev).

## Databases (`files/*.uir`)

Built offline by `tools/db_uret.py` from [Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB)
plus the firmware's own `tv.ir` / `audio.ir` / `projectors.ir`:

1. Parsed signals are grouped into families `(protocol, address)`; families that co-occur in the
   same remote files (e.g. Sony SIRC/SIRC15, Panasonic Kaseikyo) are merged into one code set.
2. Button names are normalised to a canonical set and chosen by majority vote per command.
3. Raw captures are first run through **Flipper's own decoders compiled for the host**
   (`tools/ham_coz`), so they decode exactly as on the device (~57%).
4. The rest are analysed by `tools/protokol_bul.py`: NEC-like frames with non-standard headers,
   time-scaled Sony captures, mark-stretched RC5 (e.g. Grundig), JVC, Sharp/Denon, Mitsubishi,
   Thomson, Proton, Konka and generic pulse-distance/biphase structures.
5. Families common in Turkey (Vestel, Arçelik/Grundig, Samsung, LG …) are scanned first (TV).
6. A brand index (case-folded, non-brands dropped) lists, per brand, the families and raw sets found
   in that brand's files, ordered by how many of its files use them.

| Category | Code sets | Families (scannable) | Commands | Raw sets | Brands |
|---|---|---|---|---|---|
| TV | 244 | 275 (176) | 6,981 | 53 | 218 |
| Audio | 392 | 450 (248) | 14,733 | 49 | 195 |
| Projector | 99 | 102 (79) | 2,991 | 22 | 83 |
| Set-top box | 157 | 160 (116) | 4,415 | 39 | 161 |

Air conditioners are not included: they send the whole state in every frame and don't fit the
family model.
The generator is deterministic (`PYTHONHASHSEED=0`), so the same sources give a byte-identical `tv.uir`.

Regenerate:

```bash
tools/veritabani_uret.sh
```

## Build & install

```bash
ufbt                 # build -> dist/uni_ir.fap
ufbt launch          # install & run on a connected Flipper
```

Developed and tested on **Unleashed** firmware (`unlshd-097`); CI builds it against both the Unleashed and the official release SDK. The app has been exercised on a real
Flipper (scan, identify screen, brand list, save, explorer), but the codes have **not yet been
verified against many real TVs** — reports are welcome.

## Sources & licenses

| Source | License | Used for |
|---|---|---|
| [Lucaslhm/Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB) (submodule `tools/irdb`) | CC0-1.0 | IR signal database |
| [DarkFlippers/unleashed-firmware](https://github.com/DarkFlippers/unleashed-firmware) | GPL-3.0 | `tv.ir` universal remote data; `lib/infrared/encoder_decoder` copied into `tools/ham_coz/lib` |
| [flipperdevices/flipperzero-firmware](https://github.com/flipperdevices/flipperzero-firmware) / ufbt SDK | GPL-3.0 | App SDK |
| [bengtmartensson/IrpTransmogrifier](https://github.com/bengtmartensson/IrpTransmogrifier) | GPL-3.0 | Protocol timing definitions (IRP notation, referenced in `uir_kod.h`) — no code copied |

This project is licensed under **GPL-3.0** (see [LICENSE](LICENSE)).

---

## Türkçe

Flipper Zero için **kod ailesi** (protokol + adres) mantığıyla çalışan evrensel TV kumandası.
Bir kod tuttuğunda o TV'nin **bütün tuşlarını** açar ve Flipper'ın kendi Infrared uygulamasında
kullanılabilen bir `.ir` dosyası olarak kaydeder.

- **Tara:** Önce deneme tuşu seçilir: Ses+ / Mute (TV açıkken) ya da Power (TV kapalıyken).
  OK ile durdur, Sol/Sağ ile tek tek geri-ileri git, Yukarı ile tekrar gönder, Aşağı ile devam et;
  tutan kodda **OK ("Bu!")**.
- **Tanı:** Çalışan bir kumandanın tuşuna bas; aile doğrudan bulunur.
- **Cihaz:** TV, ses sistemi, projeksiyon, uydu/kablo.
- **Favoriler:** "★ Favorilere ekle" kumandayı `.ir` olarak kaydedip Flipper'ın favorilerine
  (Arşiv → Favoriler ile ortak) ekler; uygulamadaki *Favoriler* menüsü bunları kumanda olarak açar.
- **Telefon bağlantısı:** iPhone uygulaması ([App Store](https://apps.apple.com/app/id6849606680)) Bluetooth ile bağlanır; veritabanı ve mantık telefonda,
  Flipper yalnız gönderir/dinler/kaydeder. iPhone uygulamasında favoriler, gerçek kumanda düzeni,
  marka listesi, tarama ve tanı vardır (`apple/`).
- **Marka listesi:** Alfabetik; Sol/Sağ ile harf atlanır, OK ile yalnız o markanın kodları taranır.
- **Kaydet:** `/ext/infrared/<ad>.ir`.
- **Komut gezgini:** Bulunan adreste veritabanında olmayan komutları dene ve kumandaya ekle.
- Flipper'ın çözemediği ham kayıtlar da kullanılır; Türkiye'de yaygın markalar (Vestel,
  Arçelik/Grundig, Samsung, LG) önce denenir.

Arayüz **Türkçe ve İngilizce**dir; ana menüdeki *Dil* öğesiyle değiştirilir ve seçim hatırlanır
(varsayılan İngilizce). Flipper fontunda Türkçe karakter olmadığı için Türkçe metinler ASCII'dir.

| Menü | Cihaz | Markalar | Marka taraması | Kumanda |
|---|---|---|---|---|
| ![](docs/menu.png) | ![](docs/kategori.png) | ![](docs/markalar.png) | ![](docs/marka_tarama.png) | ![](docs/kumanda.png) |
