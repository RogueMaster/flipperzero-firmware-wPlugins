v0.6.0:
- new vaults lock with a D-pad combo instead of a typed PIN: 8 to 12 taps and holds on Up, Down, Left, Right and OK, so 10 symbols per move; the moves feed the same device-bound PBKDF2 key, nothing about the crypto got weaker
- every move clicks a rising pentatonic note chosen by how many moves are in, never by which key, so the sound gives nothing away; tap versus hold is felt only (one tick vs a double thunk)
- the last move auto-submits because the vault header records the combo length; the dial ratchets while the key is derived, then a C major arpeggio with a green flash and the shackle lifts, or a falling buzz with a red flash and the padlock shakes
- wrong unlocks (combo or PIN) are counted on the SD card: four free tries, then a 30 s cool-off that doubles per miss up to 15 min, and restarting the app does not reset it
- Back on the main menu now locks the vault with a shackle-drop clunk instead of quitting; Back on the padlock quits
- the vault locks itself after 3 minutes without a key press, except while serving FIDO2 or HiveKey
- `Switch to Combo Lock` / `Change Unlock Combo` in the main menu re-wraps the same data key, so FIDO2 and HiveKey credentials keep working; if the save fails, the old unlock still works
- existing PIN vaults keep opening with their PIN until switched
- vault header byte 13 (was reserved) holds the combo length behind a new `combo` flag; older builds reject a combo vault instead of misreading it

v0.5.0:
- hardened the vault key: a random data key is now wrapped under PBKDF2-HMAC-SHA256 (10,000 rounds) of the PIN mixed with a per-device secret from the Flipper's secure enclave, so a copied SD card or vault backup cannot be brute-forced on another machine
- new vault format `CKPV2`; v1 vaults still open with the old PIN and are upgraded in place on first unlock, keeping the same data key so FIDO2 and HiveKey credentials keep working
- new PINs need 6+ characters; a v1 vault with a shorter PIN asks for a new PIN (entered twice) right after unlocking
- vault saves go to a temp file and rename over the old vault, so a pulled cable cannot truncate it
- Back on a setup failure screen now exits instead of reaching the menu while locked
- added HiveKey mode: plug the Flipper into a locked Linux computer to unlock it, pull it out to lock; it signs only the `pam://hivekey` RP without a button press, and plain FIDO2 mode is unchanged
- added the `desktop/hivekey` companion: Omarchy lock-screen PAM flow, unplug-lock watcher, key enroll/revoke, and encrypted vault backup
- releases now ship two builds, official firmware (API 88) and Momentum (API 87); the ck42x.com web installer reads the Flipper's API version and picks the right one

v0.4.7:
- fixed password typing silently doing nothing on Linux hosts and through USB hubs: typing now waits until the computer has accepted the USB keyboard, then pauses briefly for the desktop to start reading it
- shows Host Not Ready when the computer never accepts the keyboard, and Typing Cut Off when keys are dropped, instead of failing silently

v0.4.6:
- removed the 20-entry password vault cap so saved accounts grow until Flipper memory or SD write fails
- existing encrypted `vault.pv1` format is unchanged; larger vaults use the same AES-GCM file
- FIDO2 credential storage remains separately limited to 20 records

v0.4.5:
- added editing for saved Name, Username, and Password fields
- added Keep Existing, Generate Password, and Enter Custom choices during editing
- pre-fills current values and requires confirmation before encrypted save
- restores the original entry in memory if the encrypted save fails
- added an explicit `macOS Keyboard Setup` action for Apple's Keyboard Setup Assistant
- sends the standard ANSI identification positions (`Z`, then `/`) only when the user presses Send
- keeps the normal Flipper USB HID identity instead of spoofing an Apple VID/PID
- keeps HID active after setup so repeated injections do not re-enumerate the keyboard
- restores the previous USB mode only when PassVault exits or setup is cancelled
- leaves the existing Windows/Linux password injection path unchanged

v0.4.3:
- added a clean-room FIDO 2.0 security-key runtime with CTAPHID and CTAP2
- added non-resident ES256 WebAuthn credentials with physical Approve/Deny user presence
- stores up to 20 FIDO credentials in a separate AES-GCM encrypted `fido2.pv1` store
- added credential persistence, allow-list matching, signature counters, cancellation, and USB restoration on exit
- verified Chromium registration and authentication, restart persistence, ES256 signatures, and physical USB lifecycle behavior
- improved new-entry navigation so saved entries open on Inject and return there after typing

v0.4:
- added master PIN setup/unlock gate before vault access
- replaced plaintext active vault storage with AES-GCM encrypted `vault.pv1`
- first unlock setup migrates legacy plaintext `vault.tsv` once, then removes it after encrypted save succeeds

v0.3:
- generated passwords are checked against saved vault entries before saving to prevent duplicate generated passwords already in the vault
- updated app/about/README wording to describe PassVault plainly as a password storage, generation, and USB HID typing tool

v0.2:
- added `About / ck42x.com` menu item
- updated app description to include CK42X.com
- replaced app icon with a Flipper-compatible 10x10 monochrome simplification of the CK42X crowned bee logo from ck42x.com
- added catalog screenshot

v0.1:
- first public build
- local plaintext TSV vault in app data
- add account / username / password entries
- generated password presets
- opt-in USB HID password typing after confirmation
