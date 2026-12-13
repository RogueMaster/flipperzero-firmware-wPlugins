# HiveKey desktop companion

HiveKey pairs CK42X PassVault with a Linux desktop. It has four parts.

| Part | Where | What it does |
|---|---|---|
| Lock Computer | Flipper menu | Sends the OS lock shortcut over USB. No install needed. |
| Buzz Off | `hivekey buzz-off` | Locks the computer after the Flipper's Bluetooth has been silent for 20 s. |
| Tap In | `pam_u2f` + `hivekey enroll` | Unlocks the lock screen with a tap on the Flipper's FIDO2 key. |
| Fallbacks | `hivekey revoke`, `hivekey backup` | Recovery when the Flipper is lost, stolen, or broken. |

## Install

```sh
desktop/hivekey/install.sh          # symlinks ~/.local/bin/hivekey, adds the user unit
hivekey status
```

## Buzz Off

1. On the Flipper, set Settings > Bluetooth to ON. Leave it unpaired from the phone app.
   The Flipper only advertises while no phone is connected.
2. Run `hivekey learn`. It scans for 20 s and saves the Flipper's address.
3. Run `hivekey buzz-off --dry-run`, walk away, and confirm `WOULD LOCK` appears.
4. Run `systemctl --user enable --now hivekey-buzz-off`.

Safeguards:

- It arms only after it has seen the Flipper in this session.
- It locks once per departure.
- The kill switch is `hivekey off` or `hivekey toggle`. Bind `hivekey toggle` to a key.
- `--rssi-floor -80` ignores weak, far-away sightings.

Spoofing the Flipper's Bluetooth can only stop a lock. It cannot unlock anything.

## Tap In (lock screen only)

Tap In runs in convenience mode. The account password always keeps working, and boot login and
`sudo` are untouched.

```sh
sudo pacman -S pam-u2f
hivekey enroll --label flipper      # PassVault > FIDO2 Security Key open, approve on Flipper
hivekey enroll --label backup       # a second key, e.g. a YubiKey
hivekey pam install                 # stages the edit and prints the exact sudo commands
```

To unlock: type any character, press Enter, and approve on the Flipper. When no key answers,
the typed text is checked as the password, exactly as before.

`pam_u2f` runs without `nouserok`. With no key enrolled it fails closed to the password.
It never unlocks.

## Lost, stolen, or broken Flipper

- **Password**: always valid. Nothing here replaces it.
- **Revoke**: `hivekey revoke flipper` removes only that key. Over Tailscale SSH from a phone,
  run `ssh alert1 ~/.local/bin/hivekey revoke flipper`.
- **Backup key**: enroll a second key so Tap In survives a dead Flipper.
- **Vault backup**: `hivekey backup` copies the encrypted `vault.pv1` and `fido2.pv1` to
  `~/.local/share/hivekey/backups/` with mode 0600. Close PassVault first.
  A thief holding the SD card can attack the PIN offline, so use a long PIN.
- **Undo Tap In**: `hivekey pam uninstall`, or restore `/etc/pam.d/omarchy-lock-password.pre-hivekey`.
