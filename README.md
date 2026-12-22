# Ring My Phone

A Flipper Zero app to find **your own phone** at home: it turns the volume up and starts the music over Bluetooth.
The phone must have been paired by you first.

![Ring My Phone](screenshots/1_in_range.png)

## Install

1. Download [`download/ring_my_phone.fap`](download/ring_my_phone.fap).
2. Copy it to `apps/Bluetooth` on the SD card (Flipper mobile app: Options > File Manager, or qFlipper).
3. On the Flipper: Apps > Bluetooth > Ring My Phone.

How to use it: [docs/description.md](docs/description.md).

Built for the official release firmware. If the Flipper says the app is outdated after an update, download it again here.

## Build

`ufbt` in this folder. GitHub also rebuilds the app on every change.

## Notes

- Written with the help of an AI assistant (Claude).
- An earlier French-only version was tested on a Flipper Zero (firmware 1.5.1) with an iPhone. Android has not been tested.
- Screenshots are rendered from the app's drawing code with the Flipper fonts.

## Français

Retrouvez **votre propre téléphone** à la maison : le Flipper monte le volume et lance la musique. Le téléphone doit avoir été jumelé avant.
Copiez `ring_my_phone.fap` dans `apps/Bluetooth`, ouvrez l'application, appuyez sur **Droite** pour passer en français,
puis jumelez « Ring … » dans les réglages Bluetooth du téléphone. **OK** fait sonner, puis arrête. Retirez vos écouteurs avant : le volume monte à fond.

## License

[MIT](LICENSE)
