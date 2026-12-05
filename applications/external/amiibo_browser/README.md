# NFC Figure Browser

Browse NFC figure .nfc files by game and emulate them on the Flipper Zero.

## Usage
- Put your figure dumps under SD:/nfc/Amiibo/By_Game/(Game)/(Figure).nfc.
- You can use your own dumps of figures you own: read the figure with the Flipper's
  **NFC > Read** (NTAG215, all 135 pages), save it, and copy the .nfc into a game folder. New
  folders appear as new games. If you replace a file that was changed in the app, also delete
  SD:/apps_data/nfc_figure_browser/baseline/.
- Open **Apps > NFC > NFC Figure Browser**, pick a game, then pick a figure.
- Hold the Flipper to the console/reader while the emulation screen is shown.
- **Back** stops emulation and returns to the list, remembering your position.
- Like a real figure tag, the console can write owner/registration data to the emulated tag. If the
  data changed, the screen shows "Changed N - Back saves" (N = data pages changed) and a
  "Login ok/bad" count of the console's password logins. Pressing **Back** writes only data
  pages 4-129 of the .nfc file (UID, lock bytes, config/password pages, signature and the file
  header are never touched).
  The first time a file is changed, an untouched copy is kept in
  SD:/apps_data/nfc_figure_browser/baseline/.
- **Reset** (left button, one press) removes ownership by restoring that untouched
  copy to both the running emulation and the .nfc file.
- The **About** entry at the bottom of the game list shows version and credits.


