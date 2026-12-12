# CK42X PassVault for Flipper Zero

A CK42X-branded external Flipper Zero app (`.fap`) that stores, generates, and types passwords from the Flipper after explicit confirmation.

Website: <https://ck42x.com>

## Flow

1. First launch: set a master PIN (6+ characters, entered twice). Existing legacy `vault.tsv` data is migrated into encrypted storage after setup.
2. Later launches: unlock with the master PIN. A pre-0.5 vault is upgraded on its first unlock; if its PIN is shorter than 6, PassVault asks for a new one.
3. `+ Add New Password`
4. Enter account name
5. Enter username
6. Choose `Generate Password` or `Enter Custom`
7. For generated passwords, choose a preset:
   - Memorable 16+ mix
   - Strict 16+ A/a/0/!
   - Long 20+ passphrase
   - No special char
8. Confirm the entry with `Enter`
9. The saved entry opens directly on its Inject screen
10. Press `Inject`, confirm, and the app HID-types the password only
11. After typing, PassVault returns to the same Inject screen so the password can be injected again
12. `FIDO2 Security Key` starts the experimental USB runtime; Back or Stop
    restores the previous USB mode. Credential creation and assertion require
    an explicit on-device Approve/Deny decision.

## HiveKey: plug in to unlock, pull out to lock

Open `HiveKey` from the main menu and plug the Flipper into the locked computer: it
unlocks with no typing and no button. Pull the Flipper out and the computer locks.
Back or Stop on the Flipper also locks, because the key leaves the USB bus.

HiveKey is the FIDO2 security key with one extra permission: it may sign without a
button press, and only for the desktop lock RP `pam://hivekey`. Websites still need the
on-device Approve. Plain `FIDO2 Security Key` mode never signs silently.

The computer side is the [desktop companion](desktop/hivekey/README.md) (Omarchy/Linux).

## Edit a saved entry

Version `v0.4.6` can update an existing entry without changing the encrypted vault format. The password vault is no longer capped at 20 saved accounts.

1. Open a saved entry.
2. Press `Edit`.
3. Update the prefilled Name and Username fields.
4. Choose `Keep Existing`, `Generate Password`, or `Enter Custom` for the password.
5. Review `Confirm Changes?` and press `Enter` to save.

Cancelling confirmation leaves the original entry unchanged. If encrypted storage fails, PassVault restores the original entry in memory and reports the failed save.

## FIDO2 security key

The experimental FIDO2 runtime in v0.4.6 supports FIDO 2.0 WebAuthn with ES256,
non-resident credentials, allow lists, and physical user presence.

1. Unlock PassVault with the master PIN.
2. Select `FIDO2 Security Key` and wait for `Ready / Waiting`.
3. On the website, choose its security-key or passkey registration/sign-in flow.
4. Approve or deny the ceremony with the Flipper controls.
5. Exit FIDO2 mode with Back when finished. PassVault restores the previous USB
   configuration.

FIDO credentials are limited to 20 records and remain separate from the
password vault. Client PIN, resident credentials, and user verification are not
implemented. Keep another authenticator and account recovery method for every
account.

Browser installer, release notes, and operating guide:
<https://www.ck42x.com/tools/ck42x-passvault/uploader>

## macOS keyboard setup

Version `v0.4.6` includes an explicit one-time setup action for macOS. It keeps the standard Flipper USB HID identity instead of impersonating an Apple keyboard.

1. Connect Flipper Zero directly to the Mac over USB.
2. Unlock PassVault and choose `macOS Keyboard Setup`.
3. If Keyboard Setup Assistant is not already open, launch it from macOS Keyboard settings or open `/System/Library/CoreServices/KeyboardSetupAssistant.app`.
4. Click Continue on the Mac.
5. Press `Send` on Flipper. PassVault sends the ANSI-position keys `Z`, then `/`.
6. Choose `ANSI` on the Mac when prompted.
7. Press Back on Flipper. PassVault keeps HID active for this app session, preventing another keyboard-enumeration cycle before each injection.
8. Focus a password field and use the normal Inject action as many times as needed.
9. Exit PassVault when finished. The original USB mode is restored on app exit.

This setup is intended for a US ANSI keyboard layout. Password symbols can be wrong when the Mac input source uses a different physical layout because USB HID sends key positions, not Unicode characters. Disconnecting USB, exiting PassVault, or switching away from HID creates a new enumeration event; reopen Mac mode before the next injection session if necessary.

## Branding

The app icon is a Flipper-compatible 10x10 monochrome simplification of the CK42X crowned bee mark from `ck42x.com`. The full source logo reference is preserved in `ck42x_website_bee_crown.png` for provenance.

The app also includes an `About / ck42x.com` menu item so users can find CK42X after installing the `.fap`.

## Build

From this directory:

```bash
/home/x3y5x/.local/share/venvs/ufbt/bin/ufbt
```

Output:

```text
dist/ck42x_passvault.fap
```

## Install / launch when Flipper is reachable over USB

From WSL if the Flipper is visible there:

```bash
/home/x3y5x/.local/share/venvs/ufbt/bin/ufbt launch
```

From Windows HERM when the Flipper is physically connected to HERM:

```powershell
C:\Users\lordb\.hermes\venvs\ufbt\Scripts\ufbt.exe launch FLIP_PORT=COM9
```

Adjust `COM9` if Windows assigns a different Flipper CDC port.

If USB automation is unavailable, copy `dist/ck42x_passvault.fap` to the Flipper SD card under `/ext/apps/Tools/` with qFlipper or another mounted SD path.

## Security note

Generated passwords use the Flipper RNG and the app checks generated passwords against saved entries before saving, so it will not intentionally create a duplicate generated password already in the vault.

The vault lives in app data as AES-GCM encrypted `vault.pv1`. Since v0.5.0 (format `CKPV2`):

- A random 256-bit data key encrypts the entries. It is wrapped (AES-GCM) under a key-encryption key.
- KEK = HMAC-SHA256(PBKDF2-HMAC-SHA256(PIN, domain + salt, 10,000), domain + device secret).
- The device secret is a salt-bound challenge encrypted with the Flipper's per-device enclave key
  (`FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT`). It never leaves the Flipper.
- Header fields (iterations, flags, salt) are authenticated as AAD. Each save uses a fresh nonce and
  writes a temp file that is renamed over the vault.
- PINs need 6+ characters. A v1 vault (`CKPV1`, 4096-round SHA-256 KDF) still opens with its old PIN
  and is upgraded in place on first unlock. The data key is kept, so `fido2.pv1` keeps opening.

What this buys: a copied SD card, a stolen `hivekey backup`, or a synced vault file cannot be
brute-forced on another machine. What it does not: anyone holding the Flipper itself can run code
that asks the enclave for the same secret, so then the PIN is the only wall. Use a long PIN with
letters, and revoke HiveKey keys if the Flipper is lost. The vault only opens on the Flipper that
sealed it; there is no cross-device restore, so keep a separate copy of passwords you cannot lose. Saved password entries grow as needed; the old 20-entry cap is gone. A 256 KiB encrypted-file sanity bound remains so a corrupt vault cannot request an unbounded allocation.

FIDO2 credentials are kept separately in AES-GCM encrypted `fido2.pv1`, using
distinct file magic/AAD and the unlocked data key. The experimental store is
bounded to 20 non-resident credentials and does not change `vault.pv1`.

If a legacy plaintext `vault.tsv` exists and no encrypted vault exists, first PIN setup imports it once, saves the encrypted vault, and removes the plaintext file after the encrypted save succeeds.

This is still a small Flipper utility, not a hardened audited password manager. Device compromise, weak PINs, shoulder surfing, debug access, or modified firmware can still expose vault contents.

The FIDO2 runtime in `v0.4.6` remains experimental. Physical testing on an Oaspote
Flipper Zero proved CTAP2 GetInfo, browser WebAuthn registration and
authentication in Chromium, credential persistence across a FIDO-mode restart,
ES256 signature verification, signature-counter advancement, and restoration of
the prior USB serial mode after exit. This is not a FIDO conformance or security
certification.

Flipper Zero has no secure element for these credentials. This build is not
equivalent to a hardened YubiKey, Titan, or other certified authenticator. Do not
use it as your only authenticator or recovery method; retain a backup security
key and account recovery path. Client PIN, resident credentials, and user
verification are intentionally unsupported.

