# IR Code Catcher (Flipper Zero app)

A universal remote you can **pause**. It sends every code for one button (for example `Power`)
from the Flipper's built-in universal remote library. When the TV reacts, press **OK** to pause,
browse back through the codes, test each one, and **save** the one that worked into a remote you
name. You don't need the original remote.

## How to use

1. Open **Apps → Infrared → IR Code Catcher**.
2. Pick a remote (TVs, Audio Players, Projectors, Air Conditioners), then press a button on the
   remote screen, just like the built-in universal remote. `Power` is the easiest to spot.
3. Point the Flipper at the TV. It starts sending codes.
   - **OK**: pause as soon as the TV reacts.
   - **Left/Right**: faster or slower. The wait between codes goes from 0 ms up to 10 s, default 500 ms.
   - **Back**: stop.
4. While paused (same keys as the built-in remote, plus hold OK):
   - **Left/Right**: go to the previous or next code. Hold to scroll. You can go anywhere in the list.
   - **OK**: send the selected code once. Turn the TV back on with it to check it's the right one.
   - **Hold OK**: save the selected code. Pick **+ New remote** and type a name, or pick one of
     your saved remotes to add the button to it.
   - **Back**: carry on sending from where it paused. Press Back again to stop.

Remotes are saved to `/ext/infrared/<name>.ir` and appear in the **Infrared** app under Saved
Remotes. Save more buttons (Vol_up, Mute...) to the same remote to build a full remote.

## Build and install

You need Python 3 and [ufbt](https://github.com/flipperdevices/flipperzero-ufbt).

```powershell
pip install --upgrade ufbt
```

```powershell
ufbt
```

The built app is `dist/ir_catcher.fap`. Connect the Flipper over USB, close qFlipper, then run:

```powershell
ufbt launch
```

Or copy `dist/ir_catcher.fap` to `SD Card/apps/Infrared/` with qFlipper.

The SDK must match your Flipper's firmware. `ufbt` uses the latest official release by default.

## License

GPL-3.0. The remote layouts, popup layout and icons in `images/` come from the
[Flipper Zero firmware](https://github.com/flipperdevices/flipperzero-firmware) Infrared app, which is also GPL-3.0.
