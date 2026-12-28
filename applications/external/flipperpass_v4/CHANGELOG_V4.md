# FlipperPass v4.0 changes

- Removed `FP_DEMO_BUILD` and the any-nonempty-password unlock path.
- Added FVLT2 512-byte explicit binary header codec.
- Added bounded PBKDF2-HMAC-SHA256 KDF and HKDF-SHA256 adapters via mbedTLS.
- Added Flipper HAL AES-256-GCM wrappers with authentication failure wiping.
- Added slot-11 device binding adapter.
- Added encrypted index loading and per-record authenticated decryption.
- Added CSPRNG password generator.
- Added real USB HID typing path with explicit GUI confirmation, 5-second delay, no ENTER, release-all and wipe.
- Added High Security HID lock and high-value HID denial.
- Removed sample credentials and plaintext RAM demo database.
- Added production/security status documentation and static checks.
- Mutation and recovery-enrollment paths are fail-closed rather than mocked until hardware atomic-save/recovery validation is completed.

## Device-test update

- Implemented persistent add, edit and delete with authenticated staging and an encrypted backup.
- Fixed first-run KDF build compatibility with the official SDK and enabled USB configuration switching, UI error feedback, and inactivity locking.

## 4.1.0

- Require a second master-password entry to create a vault.
- Add persistent High/Standard mode selection and offline Recovery Key enrollment.
- Authenticate and import a vault onto a second device with fresh destination keys.
- Add authenticated local rollback checkpoints and a separately recordable check code.

## 4.2.0

- Rekey and re-encrypt on Recovery Key enrollment or rotation and master-password changes.
- Require fresh master-password authorization to weaken an existing security setting.
- Add cancellable USB countdown, fail closed on USB disconnect, and bound plaintext reveal to 30 seconds in Standard.
- Require confirmed master passwords of at least 12 characters for new vaults and import, and throttle incorrect credentials.
- Require matching authenticated checkpoints and add explicit, non-destructive backup restore.

## 4.3.0

- Add D-pad QWERTY and update the pass menu and record action icons.
- Add opt-in USB serial input with a host helper and physical confirmation.
- Run unlock on a worker, reuse fixed HMAC states in PBKDF2, and avoid eager record decryption when an authenticated checkpoint already covers the vault.

## 4.4.0

- Add Welcome, Help, input-method selection, and a masked directional entry mode.
- Outline the QWERTY keys, update USB and footer graphics, and animate the Unlocking indicator.
- Use the official DolphinDone and DolphinWait images on Welcome and Unlocking, respectively, through an optional microSD asset.

## 4.5.0

- Accept a minimum of four characters for new master passwords, including Pad Pass.
- Center OK and right-align Back on Pad Pass. Use inverted bottom actions on Welcome, Pad Pass, Details, and Help.
- Use the official Flipper Zero Round Loader frames alongside the original DolphinWait picture. Keep support for the earlier two-image SD-card asset with a fallback indicator.

## 4.5.1

- Frame the password display in QWERTY and Pad Pass.
- Add position counters to Library and Help. Keep library entries clear of the footer.
- Give Details five dedicated footer positions. Show reveal only in Standard mode and USB typing only for records that permit it.

## 4.5.2

- Add a locked-screen vault reset beside backup restore. Require a two-second OK hold followed by release.
- Delete local vault data and settings, including recovery copies, import files, and checkpoints. Report incomplete resets so the user can retry.

## 4.5.3

- Bundle the original Flipper Zero artwork for Welcome and Unlocking, including the animated Round Loader, in the FAP.

## 4.5.4

- Round the headers and the library selection. Use light text on the selected row.
- Remove individual QWERTY key borders. Use rounded dark action buttons and skip unavailable actions.
- Move record deletion to Left and Standard-mode password reveal to Down. Keep the confirmation prompts.
- Preserve the original dolphin outlines during downscaling. Animate a ring of dots beside the unlock status.

## 4.5.5

- Add a combination-safe icon to the Flipper application list.
- Redraw and align the shield, open book, plus, padlock and help icons in Pass Menu.
- Use evenly spaced dots and a rounded leading dot on the unlock indicator.


## 4.6.0 — Secure Import (source preview)

- Add one-record import and secure password-only input for new records via FPSI v1.
- Reuse the existing editor, crypto adapters, and FVLT2 backend; no vault-format migration.
- Replace legacy plaintext USB input with single-use AES-GCM authenticated packets.
- Hide the one-time pairing secret before opening USB; reject RPC/virtual button events.
- Remove master-password and existing-record USB entry. Require local review and save.
- Add host interoperability and simulated USB lifecycle tests. Hardware/SDK verification pending.

## 4.6.0 — Desktop companion

- Add a native Tkinter client for full-record and password-only FPSI transfers.
- Add a 32-character local password generator, manual serial-port selection and
  masked pairing-code input; no automatic port probes or persistent credentials.
- Add user-local Linux/macOS and Windows installers and a unified `flipperpass`
  command with `--cli` dispatch.
- Add desktop transport and POSIX launcher tests and a complete installation guide.
- No on-device source, firmware version or FVLT2 format changes in this companion update.
