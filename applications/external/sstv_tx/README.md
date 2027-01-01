# Flipper-SSTV

[English](#english) | [Français](#français)

## English

Flipper Zero application that encodes a picture in SSTV (**Robot36**, **Martin**, **Scottie** and **PD** modes) and transmits it in FM with the internal radio (CC1101). No external module needed.

### Features

- PNG, JPEG or BMP picture of any size, chosen on the SD card and converted automatically, or built-in test card
- Any frequency the firmware allows, in 1 kHz steps, with three presets: 433.400, 434.000 and 434.500 MHz
- Callsign or short text written over the picture
- Power (nominal setting): -30, -20 or -10 dBm
- Seven modes:

| Mode | Picture | Duration |
| --- | --- | --- |
| Robot36 | 320x240 | 37 s |
| Martin M1 | 320x256 | 115 s |
| Martin M2 | 320x256 | 59 s |
| Scottie S1 | 320x256 | 111 s |
| Scottie S2 | 320x256 | 72 s |
| PD90 | 320x256 | 91 s |
| PD120 | 640x496 | 127 s |

PD120 has the best resolution, Robot36 is the fastest.

### Install

Download the file for your firmware from the [Releases](https://github.com/k4n3d4-sh0t4r0/Flipper-SSTV/releases) page:

- Momentum: `sstv_tx-momentum.fap`
- Official firmware: `sstv_tx-official.fap`

Each release gives the firmware versions it was built for.

Copy it to `apps/Sub-GHz/` on the SD card, for example with qFlipper. The application then appears in `Apps > Sub-GHz`. If the Flipper reports that the application is not compatible with the firmware, build it for your version as explained below.

### Build and install

With [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```bash
pip install ufbt
```

#### Momentum SDK

The application is compatible with the [Momentum](https://github.com/Next-Flip/Momentum-Firmware) firmware (build checked with `mntm-012`). Download `flipper-z-f7-sdk-mntm-012.zip` from the [mntm-012](https://github.com/Next-Flip/Momentum-Firmware/releases/tag/mntm-012) page, then:

```bash
ufbt update --local flipper-z-f7-sdk-mntm-012.zip --hw-target f7
```

Use the SDK of the version installed on your Flipper. Without this step, ufbt uses the SDK of the official firmware (build checked with version 1.5.1).

#### Compile and install

Compile (the `.fap` file is created in `dist/`):

```bash
ufbt
```

Install and start it on a Flipper connected over USB:

```bash
ufbt launch
```

Without ufbt, copy `sstv_tx.fap` to `apps/Sub-GHz/` on the SD card.

The application then appears in `Apps > Sub-GHz > SSTV TX`.

### Pictures

Copy your pictures to the `sstv` folder of the SD card (`SD Card/sstv` in qFlipper). The application creates it the first time it starts, and its file browser opens there. Pictures stored elsewhere on the card can still be chosen: press Left or Back in the browser to go up to the other folders. At the root of the card, Back closes the browser.

Choose a picture in the application. It is converted to the size of the mode just before transmitting. Its proportions are always kept. The Framing row sets what happens when they differ from those of the mode:

- `Fit` (default): the whole picture is shown, with black bars
- `Crop`: the picture fills the frame, and what sticks out is cut equally on both sides

| Format | Limits |
| --- | --- |
| PNG | No interlaced PNG. Transparent areas become white. |
| JPEG | No progressive or CMYK JPEG. |
| BMP | 24 or 32 bits, uncompressed. |

- Many JPEG files found on the web are progressive: convert them to PNG on a computer. Renaming the file is not enough.
- The maximum size is 16384 pixels per side, as long as there is enough free memory.
- The larger the picture, the longer the conversion. Back cancels it. As an example, a 3000x4000 PNG photo took 1 min 08 s.
- `Not enough memory`: restart the Flipper (hold Left and Back), then try again. This frees the memory left in pieces by other applications.
- The orientation stored by phones (EXIF) is ignored: a photo may appear rotated.

If a picture is refused, too slow or rotated, prepare it on a computer with ImageMagick (640x496 suits every mode):

```bash
convert photo.jpg -auto-orient -resize 640x496 image.png
```

To use it with `Crop`, add `^` so that the picture stays large enough to fill the frame:

```bash
convert photo.jpg -auto-orient -resize 640x496^ image.png
```

### Callsign or text

On the Text row, OK opens the keyboard: type up to 20 characters, then choose SAVE. Left and Right place the text at the `Top`, `Middle` or `Bottom` of the picture, or hide it (`Off`) without erasing it. To erase it, save an empty text.

The text is white with a black outline, so that it stays readable on any picture. It is added while transmitting: the picture file is not changed, and changing the text does not require a new conversion.

### Usage

| Key | Action |
| --- | --- |
| Up / Down | Change row; the menu scrolls, and Up on the first row goes straight to TRANSMIT |
| Left / Right | Change the framing, text position, mode, frequency or power; on the Image row, go back to the test card |
| OK | Choose a picture, type a text or a frequency, or transmit |
| Back | Stop the transmission, or quit |

Any key closes a message.

The framing, text, mode, frequency and power are saved when transmitting and when quitting, in `apps_data/sstv_tx/settings.txt` on the SD card. Delete this file to go back to the default settings.

To receive: a receiver set to narrow FM (NFM) on the same frequency, and an SSTV decoder set to the same mode or to automatic.

#### Choosing a frequency

Press OK on the Freq row. Left and Right select a digit, Up and Down change it, OK confirms and Back cancels. The screen shows at once whether transmitting is possible (`Transmission possible`), blocked by the firmware (`Blocked by firmware`) or outside the Flipper's range (`Outside Flipper range`).

| Band | Official firmware | Momentum, default settings |
| --- | --- | --- |
| 300 MHz | 300 to 348 MHz | 300 to 350 MHz |
| 400 MHz | 387 to 464 MHz | 387 to 467.75 MHz |
| 800-900 MHz | 779 to 928 MHz | 779 to 928 MHz |

These are the limits of the hardware and firmware. The firmware also blocks frequencies that are not allowed in the Flipper's region, and the application follows it.

### Code structure

- `sstv.c`, `sstv.h`: SSTV encoder, no Flipper dependency
- `convert.c`, `convert.h`: reads PNG, JPEG and BMP pictures and scales them, no Flipper dependency
- `overlay.c`, `overlay.h`: writes the text over the picture, no Flipper dependency
- `picojpeg/`: [picojpeg](https://github.com/richgel999/picojpeg) JPEG decoder by Rich Geldreich (public domain)
- `sstv_tx.c`: user interface and radio transmission
- `application.fam`: application manifest

### Regulations

Radio transmission is regulated. The application accepting a frequency does not mean you are allowed to use it: many of these frequencies are reserved for other services (emergency, aviation, telephony). In particular, never transmit between 406.0 and 406.1 MHz, which is reserved for distress beacons. Check that the frequency, power and type of transmission are allowed in your country, and whether an amateur radio licence is required.

### Credits

This code was made with [Claude](https://claude.com), Anthropic's AI assistant. The JPEG decoder is [picojpeg](https://github.com/richgel999/picojpeg), by Rich Geldreich.

### License

[MIT](LICENSE), copyright k4n3d4_sh0t4r0. The files in `picojpeg/` are in the public domain.

---

## Français

Application pour Flipper Zero qui encode une image en SSTV (modes **Robot36**, **Martin**, **Scottie** et **PD**) et l'émet en FM avec la radio interne (CC1101), sans module externe.

### Fonctions

- Image PNG, JPEG ou BMP de n'importe quelle taille choisie sur la carte SD et convertie automatiquement, ou mire de test intégrée
- Fréquence au choix, réglable au kHz près, avec trois préréglages : 433.400, 434.000 et 434.500 MHz
- Indicatif ou court texte écrit sur l'image
- Puissance (réglage nominal) : -30, -20 ou -10 dBm
- Sept modes :

| Mode | Image | Durée |
| --- | --- | --- |
| Robot36 | 320x240 | 37 s |
| Martin M1 | 320x256 | 115 s |
| Martin M2 | 320x256 | 59 s |
| Scottie S1 | 320x256 | 111 s |
| Scottie S2 | 320x256 | 72 s |
| PD90 | 320x256 | 91 s |
| PD120 | 640x496 | 127 s |

PD120 a la meilleure définition, Robot36 est le plus rapide.

### Installation

Télécharger le fichier qui correspond au firmware depuis la page [Releases](https://github.com/k4n3d4-sh0t4r0/Flipper-SSTV/releases) :

- Momentum : `sstv_tx-momentum.fap`
- Firmware officiel : `sstv_tx-official.fap`

Chaque release indique les versions de firmware pour lesquelles elle a été compilée.

Le copier dans `apps/Sub-GHz/` sur la carte SD, par exemple avec qFlipper. L'application apparaît ensuite dans `Apps > Sub-GHz`. Si le Flipper indique que l'application n'est pas compatible avec le firmware, la compiler pour sa version comme expliqué ci-dessous.

### Compilation et installation

Avec [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) :

```bash
pip install ufbt
```

#### SDK Momentum

L'application est compatible avec le firmware [Momentum](https://github.com/Next-Flip/Momentum-Firmware) (compilation vérifiée avec `mntm-012`). Télécharger `flipper-z-f7-sdk-mntm-012.zip` depuis la page [mntm-012](https://github.com/Next-Flip/Momentum-Firmware/releases/tag/mntm-012), puis :

```bash
ufbt update --local flipper-z-f7-sdk-mntm-012.zip --hw-target f7
```

Prendre le SDK de la version installée sur le Flipper. Sans cette étape, ufbt utilise le SDK du firmware officiel (compilation vérifiée avec la version 1.5.1).

#### Compiler et installer

Compiler (le fichier `.fap` est créé dans `dist/`) :

```bash
ufbt
```

Installer et lancer sur le Flipper branché en USB :

```bash
ufbt launch
```

Sans ufbt, copier `sstv_tx.fap` dans `apps/Sub-GHz/` sur la carte SD.

L'application apparaît ensuite dans `Apps > Sub-GHz > SSTV TX`.

### Images

Copier les images dans le dossier `sstv` de la carte SD (`SD Card/sstv` dans qFlipper). L'application le crée à son premier lancement, et son sélecteur de fichiers s'ouvre dedans. Les images rangées ailleurs sur la carte restent accessibles : appuyer sur Gauche ou Retour dans le sélecteur pour remonter aux autres dossiers. À la racine de la carte, Retour ferme le sélecteur.

Choisir une image dans l'application. Elle est convertie à la taille du mode juste avant l'émission. Ses proportions sont toujours gardées. La ligne Framing règle ce qui se passe quand elles ne sont pas celles du mode :

- `Fit` (par défaut) : l'image est affichée en entier, avec des bandes noires
- `Crop` : l'image remplit tout le cadre, et ce qui dépasse est coupé également des deux côtés

| Format | Limites |
| --- | --- |
| PNG | Pas de PNG entrelacé. Les zones transparentes deviennent blanches. |
| JPEG | Pas de JPEG progressif ni CMJN. |
| BMP | 24 ou 32 bits, non compressé. |

- Beaucoup de JPEG trouvés sur le web sont progressifs : les convertir en PNG sur un ordinateur. Renommer le fichier ne suffit pas.
- La taille maximale est de 16384 pixels de côté, dans la limite de la mémoire libre.
- Plus l'image est grande, plus la conversion est longue. Retour l'annule. À titre d'exemple, une photo PNG de 3000x4000 a pris 1 min 08 s.
- `Not enough memory` (mémoire insuffisante) : redémarrer le Flipper (maintenir Gauche et Retour), puis réessayer. Cela libère la mémoire que d'autres applications ont laissée morcelée.
- L'orientation enregistrée par les téléphones (EXIF) est ignorée : une photo peut apparaître tournée.

Pour une image refusée, trop lente ou tournée, la préparer sur ordinateur avec ImageMagick (640x496 convient à tous les modes) :

```bash
convert photo.jpg -auto-orient -resize 640x496 image.png
```

Pour l'utiliser avec `Crop`, ajouter `^` afin que l'image reste assez grande pour remplir le cadre :

```bash
convert photo.jpg -auto-orient -resize 640x496^ image.png
```

### Indicatif ou texte

Sur la ligne Text, OK ouvre le clavier : saisir jusqu'à 20 caractères, puis choisir SAVE. Gauche et Droite placent le texte en haut (`Top`), au milieu (`Middle`) ou en bas (`Bottom`) de l'image, ou le masquent (`Off`) sans l'effacer. Pour l'effacer, enregistrer un texte vide.

Le texte est blanc avec un contour noir, pour rester lisible sur toutes les images. Il est ajouté pendant l'émission : le fichier de l'image n'est pas modifié, et changer le texte ne demande pas de nouvelle conversion.

### Utilisation

L'application est en anglais :

| Ligne du menu | Signification |
| --- | --- |
| Image | Image à envoyer (`test card` : mire de test) |
| Framing | Cadrage : `Fit` (image entière) ou `Crop` (cadre rempli) |
| Text | Texte ajouté sur l'image : `Off` (masqué), `Top` (en haut), `Middle` (au milieu) ou `Bottom` (en bas) |
| Mode | Mode SSTV et sa durée |
| Freq | Fréquence en MHz |
| Power | Puissance |
| TRANSMIT | Émettre |

| Touche | Action |
| --- | --- |
| Haut / Bas | Changer de ligne ; le menu défile, et Haut sur la première ligne mène directement à TRANSMIT |
| Gauche / Droite | Changer le cadrage, la position du texte, le mode, la fréquence ou la puissance ; sur la ligne Image, revenir à la mire |
| OK | Choisir une image, saisir un texte ou une fréquence, ou émettre |
| Retour | Arrêter l'émission, ou quitter |

N'importe quelle touche ferme un message.

Le cadrage, le texte, le mode, la fréquence et la puissance sont enregistrés à chaque émission et quand on quitte, dans `apps_data/sstv_tx/settings.txt` sur la carte SD. Supprimer ce fichier pour revenir aux réglages de départ.

Pour recevoir : un récepteur réglé en FM étroite (NFM) sur la même fréquence, et un décodeur SSTV réglé sur le même mode ou en automatique.

#### Choisir une fréquence

Sur la ligne Freq, appuyer sur OK. Gauche et Droite changent de chiffre, Haut et Bas le modifient, OK valide et Retour annule. L'écran indique en direct si l'émission est possible (`Transmission possible`), bloquée par le firmware (`Blocked by firmware`) ou hors des limites du Flipper (`Outside Flipper range`).

| Bande | Firmware officiel | Momentum, par défaut |
| --- | --- | --- |
| 300 MHz | 300 à 348 MHz | 300 à 350 MHz |
| 400 MHz | 387 à 464 MHz | 387 à 467.75 MHz |
| 800-900 MHz | 779 à 928 MHz | 779 à 928 MHz |

Ce sont les limites du matériel et du firmware. Le firmware bloque aussi les fréquences interdites dans la région du Flipper, et l'application respecte ce blocage.

### Structure du code

- `sstv.c`, `sstv.h` : encodeur SSTV, sans dépendance au Flipper
- `convert.c`, `convert.h` : lecture des images PNG, JPEG et BMP et mise à la taille, sans dépendance au Flipper
- `overlay.c`, `overlay.h` : écriture du texte sur l'image, sans dépendance au Flipper
- `picojpeg/` : décodeur JPEG [picojpeg](https://github.com/richgel999/picojpeg) de Rich Geldreich (domaine public)
- `sstv_tx.c` : interface et émission radio
- `application.fam` : manifeste de l'application

### Réglementation

L'émission radio est réglementée. Le fait que l'application accepte une fréquence ne veut pas dire que son usage est autorisé : beaucoup de ces fréquences sont réservées à d'autres services (secours, aviation, téléphonie). En particulier, ne jamais émettre entre 406.0 et 406.1 MHz, réservé aux balises de détresse. Vérifiez que la fréquence, la puissance et le type d'émission sont autorisés dans votre pays, et si une licence radioamateur est nécessaire.

### Crédits

Ce code a été fait avec [Claude](https://claude.com), l'assistant IA d'Anthropic. Le décodeur JPEG est [picojpeg](https://github.com/richgel999/picojpeg), de Rich Geldreich.

### Licence

[MIT](LICENSE), copyright k4n3d4_sh0t4r0. Les fichiers du dossier `picojpeg/` sont dans le domaine public.
