# HiveKey desktop companion

Key in means open, key out means locked. Open `HiveKey` in PassVault on the Flipper and
plug it into the locked computer: it unlocks. Pull it out: it locks. That is the whole
interface.

## How it works

| Piece | Where | Job |
|---|---|---|
| HiveKey mode | Flipper, PassVault main menu | FIDO2 key that signs `pam://hivekey` without a button press |
| PAM flow | `/etc/pam.d/omarchy-lock-fingerprint` | Omarchy's lock runs it by itself: wait for the Flipper, then ask it |
| Waiter | `/usr/local/libexec/hivekey-wait` | Blocks until the Flipper's U2F node is usable, so nothing spins while it is away |
| Shim | `~/.local/bin/fprintd-list` | Tells Omarchy's lock its automatic flow is configured |
| `hivekey watch` | `hivekey.service` (user) | Locks on unplug; wakes the lock screen on plug-in |

Omarchy's lock screen runs two PAM flows: the password one (Enter) and the fingerprint one,
which loops by itself while the screen is locked. HiveKey uses the second. The password stack
`/etc/pam.d/omarchy-lock-password` is never edited, so the password always keeps working.

The watcher only arms on a key that reports HiveKey mode (getInfo extension `hivekey`), so
using plain FIDO2 mode for websites never locks the computer.

## Setup

```sh
sudo pacman -S pam-u2f
git clone --depth 1 https://github.com/lordbuffcloud/flipper-ck42x-passvault.git ~/.local/share/flipper-ck42x-passvault
~/.local/share/flipper-ck42x-passvault/desktop/hivekey/install.sh   # links hivekey, writes the fprintd-list shim, installs the unit
hivekey enroll --label flipper      # PassVault > HiveKey open, press OK once on the Flipper
hivekey pam install                 # stages the PAM flow and waiter, prints the two sudo commands
systemctl --user enable --now hivekey
hivekey status
```

Keep the cloned folder: `~/.local/bin/hivekey` is a link into it.

Test before you trust it: lock with the hotkey, plug in, watch it open. Then lock again with the
Flipper away and unlock with the password.

## What this trades

- Anyone holding your Flipper with HiveKey open, past the PassVault combo or PIN, can open this computer
  by plugging it in. Treat HiveKey mode like a car key. Close it when you are not using it.
- Key in means open: an idle lock while the Flipper is plugged in reopens right away. Pull the
  Flipper to keep the computer locked.
- The PassVault unlock KDF is light. Use a 10+ move combo or a long PIN.

## Lost, stolen, or broken Flipper

- **Password**: always valid. Nothing here replaces it.
- **Revoke**: `hivekey revoke flipper`. Over Tailscale SSH from a phone:
  `ssh alert1 ~/.local/bin/hivekey revoke flipper`.
- **Switch off unplug-lock**: `hivekey off` (and `hivekey on`).
- **Vault backup**: `hivekey backup` copies the encrypted `vault.pv1` and `fido2.pv1` to
  `~/.local/share/hivekey/backups/` with mode 0600. Run `hivekey off` first: closing PassVault
  looks like a pull and locks the screen. It uses uFBT's `storage.py`, which needs `colorlog` in
  the uFBT venv (`pip install colorlog`). Run `hivekey on` when done.
  Since PassVault 0.5.0 the vault is bound to the Flipper that sealed it: a backup restores
  onto that same Flipper (after an SD wipe or swap), not onto a different one.
- **Undo**: `hivekey pam uninstall` prints the `sudo rm` for the PAM flow and waiter.
