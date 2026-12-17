# App Grid icons

Most apps bring their own icon, and App Grid shows that one. These are for apps that
ship without one, such as the firmware’s settings apps in `SD/apps/Settings/`. Any
other app without an icon shows the first letter or digit of its name instead.
RogueMaster also keeps its existing fallback for `GPIO/uwb_bu04.fap`.

<!-- icons:begin -->
<table>
<tr><td align="center"><img src="about.png" width="96" alt="about"><br><code>about</code></td><td align="center"><img src="bt_settings.png" width="96" alt="bt_settings"><br><code>bt_settings</code></td><td align="center"><img src="clock_settings.png" width="96" alt="clock_settings"><br><code>clock_settings</code></td><td align="center"><img src="desktop_settings.png" width="96" alt="desktop_settings"><br><code>desktop_settings</code></td></tr>
<tr><td align="center"><img src="expansion_settings.png" width="96" alt="expansion_settings"><br><code>expansion_settings</code></td><td align="center"><img src="input_settings.png" width="96" alt="input_settings"><br><code>input_settings</code></td><td align="center"><img src="notification_settings.png" width="96" alt="notification_settings"><br><code>notification_settings</code></td><td align="center"><img src="passport.png" width="96" alt="passport"><br><code>passport</code></td></tr>
</table>
<!-- icons:end -->

## The format

The same as a Flipper app’s own `fap_icon`, so an icon drawn here also works as
the icon of the app itself:

| | |
| --- | --- |
| Size | 10 × 10 pixels |
| Colours | Black and white only. Black is a lit pixel; white or transparent is off. |
| File | PNG, not interlaced. 1-bit grayscale is smallest, but any PNG works. |
| Name | The `.fap` file name, for example `clock_settings.png` for `Settings/clock_settings.fap`. Lower-case letters, digits and underscores. |

Leave a pixel free on at least one side where you can: icons sit next to each other
in the Compact layout with only three pixels between them.

## Adding one

1. Draw it in any pixel editor (Piskel, Aseprite, Photoshop with nearest-neighbour
   scaling) and save it here as `<name>.png`.
2. Add a line to `own_icons` in [`app_grid.c`](../app_grid.c):
   `{"Folder/name.fap", &I_name},`. The build turns every PNG in this folder into
   an `I_<name>` icon.
3. To regenerate previews in the upstream App Grid repository:

   ```sh
   python3 tools/icons.py --write
   ```

   This also refreshes the table above.
4. In RogueMaster, build with the firmware. After changing an icon locally, remove only
   `SD/apps_data/app_grid/index.bin` to refresh it. The v1.6 upgrade refreshes it automatically.
   Leave `state.bin` in place to keep pins, recents and the layout.

If the app is yours, give it the icon directly instead: put the PNG next to its
`application.fam` and add `fap_icon="icon.png"`. Then every launcher shows it.
