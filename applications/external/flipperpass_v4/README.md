<h1 align="center">FlipperPass</h1>

<p align="center"><strong>An offline password vault for Flipper Zero</strong></p>

<p align="center">
  <img alt="Flipper Zero" src="https://img.shields.io/badge/Platform-Flipper_Zero-F58220?style=flat-square">
  <img alt="C" src="https://img.shields.io/badge/Firmware-C-2D343C?style=flat-square">
  <img alt="Desktop" src="https://img.shields.io/badge/Desktop-Linux%20%7C%20macOS%20%7C%20Windows-2D343C?style=flat-square">
  <a href="LICENSE"><img alt="GPL-3.0-only" src="https://img.shields.io/badge/License-GPL--3.0--only-2D343C?style=flat-square"></a>
</p>

<p align="center"><img src="docs/interface.png" alt="FlipperPass on-device interface: pass menu, Security settings, and Pad pass entry" width="900"></p>

FlipperPass stores usernames and passwords in an encrypted FVLT2 vault on a microSD card.
Unlock, create, edit and lock records on the Flipper Zero itself. The companion desktop
client can send a new record or password over an authenticated, encrypted USB session,
without giving the computer the master password, Recovery Key, root key or access to the
vault through the import protocol. No server, account, cloud sync or background service is required.

## What you can do

| Device | Available actions |
| --- | --- |
| Flipper Zero | Create, edit, generate and lock passwords offline. Review each imported entry before saving. |
| Linux, macOS or Windows | Prepare a new entry in the GUI or CLI. Generate a 32-character password or enter your own. |
| Second Flipper Zero | Transfer a vault using a Recovery Key and the [device migration guide](docs/USAGE.md). |

## How a USB import works

The Flipper generates a fresh 16-byte secret and displays it as 32 hexadecimal characters while USB is disabled. You enter it on the computer. After **OK Connect**, the device sends a public session ID over the second USB serial interface. Both sides derive the same temporary key using HKDF-SHA256.

The desktop encrypts one proposal with AES-256-GCM. The 36-byte authenticated header binds the version, operation, length, session ID and nonce to the ciphertext. The Flipper verifies the 16-byte tag before decoding fields. Each session accepts one packet and expires after 60 seconds. A valid packet opens a draft for review. Only **OK Save** writes the entry to FVLT2.

## How FlipperPass protects your data

- **Storage:** FVLT2 uses AES-256-GCM for index and entry encryption. Standard
  unlocking uses PBKDF2-HMAC-SHA256 and device binding.
- **Import:** FPSI v1 derives a separate session key via HKDF-SHA256 from a 128-bit
  one-time secret. AES-GCM authenticates the payload and session header. This is a
  symmetric authentication tag, not a persistent Ed25519 signature.
- **No direct database editing:** the desktop supplies a proposed new record;
  Flipper validates it, requires physical input and uses the existing vault backend.
- **Recovery Key:** store the 32 hexadecimal characters separately from the microSD.
  It may be used to transfer the encrypted vault to another Flipper.
- **Rollback checks:** two authenticated checkpoints verify the vault generation.
  Use the latest independently saved verification code through **Next → Verified
  unlock** to detect a rollback of the complete microSD image.
- **Backups:** keep the vault and checkpoints together. Store the latest verification code separately.

The desktop does not persist entered passwords, pairing codes or logs of secret
values. Fields are cleared when a transfer starts, but Python/Tk cannot guarantee
erasure of all in-memory copies. A malicious PC, compromised firmware, exposed screen
or another privileged device channel remains outside the protocol's protection.
The GUI does not authenticate a save receipt or read records back.

See [Security status and threat model](docs/SECURITY_STATUS.md) for the packet
format and scope of host verification. This source preview has not received a
formal security audit or completed hardware verification.

**Release status:** v4.6.0 with FPSI v1 and the desktop client is a source preview.
The firmware target is the official Flipper Zero firmware **1.5.1 (F7, API 88.2)**,
as used by v4.5.6. The current firmware changes have not yet been built against
that SDK or verified on physical Flipper hardware. Desktop transport and POSIX
launcher tests use host simulations; macOS/Windows installation and the visible GUI
have not been verified on those systems. Use test credentials until verified.

## Installation and use

- [1. Download](#1-download)
- [2. Install FlipperPass on Flipper Zero](#2-install-flipperpass-on-flipper-zero)
- [3. Install FlipperPass Desktop](#3-install-flipperpass-desktop)
- [4. Launch and import passwords](#4-launch-and-import-passwords)
- [5. Terminal-only client](#5-terminal-only-client)
- [6. On-device operation](#6-on-device-operation)
- [7. Moving to another Flipper](#7-moving-to-another-flipper)
- [8. Troubleshooting](#8-troubleshooting)
- [9. Updates and removal](#9-updates-and-removal)
- [10. Development and tests](#10-development-and-tests)
- [License](#license)

## 1. Download

Choose **Code → Download ZIP** on [GitHub](https://github.com/CreckedFox/FlipperPass_alfa), extract the archive and open the project folder. Skip the clone commands if you downloaded the ZIP.

For Git, use the clone command in the section for your platform. You only need one checkout for both the FAP and the desktop client.

![Get the source, open the project folder and check version 4.6.0](docs/install/download.png)

Look for `fap_version="4.6.0"` in `application.fam`, plus `tools/flipperpass_gui.py` and both desktop installers. If any are missing, check that you downloaded the main branch of FlipperPass_alfa. The nested v4.5.6 test ZIP does not support secure import.

The illustrations below are walkthrough diagrams. Button labels and paths are also written out in each section.

## 2. Install FlipperPass on Flipper Zero

![Build the FAP, copy to the SD card and launch it on Flipper](docs/install/device.png)

Requirements:

- Flipper Zero (F7) with a microSD card.
- Firmware SDK matching the firmware on the device. This source targets official
  firmware 1.5.1; other firmware and SDK versions have not been verified.
- A PC with Git or the downloaded source, Python and [qFlipper](https://flipper.net/pages/downloads).
- For a source build, an Internet connection for uFBT's SDK/toolchain downloads.

Back up your existing vault and recovery material before updating. Keep the existing
vault files together, including checkpoints, and store your latest verification code separately.
The v4.6.0 secure import change does not intentionally modify the FVLT2 storage format.

### Build the FAP from source (Linux/macOS)


With Git installed, start here for a fresh checkout. Skip this block if you already opened the project folder.

~~~sh
git clone https://github.com/CreckedFox/FlipperPass_alfa.git FlipperPass && cd FlipperPass
~~~

From the project root:

```sh
python3 -m venv .build-venv
.build-venv/bin/python -m pip install ufbt
.build-venv/bin/ufbt update --url https://update.flipperzero.one/builds/firmware/1.5.1/flipper-z-f7-sdk-1.5.1.zip
.build-venv/bin/ufbt
```

### Build the FAP from source (Windows PowerShell)

With Git installed, start here for a fresh checkout. Skip this block if you already opened the project folder.

~~~powershell
git clone https://github.com/CreckedFox/FlipperPass_alfa.git FlipperPass
if ($LASTEXITCODE -ne 0) { throw "Clone failed" }
Set-Location .\FlipperPass
~~~


```powershell
py -3 -m venv .build-venv
.\.build-venv\Scripts\python.exe -m pip install ufbt
.\.build-venv\Scripts\ufbt.exe update --url https://update.flipperzero.one/builds/firmware/1.5.1/flipper-z-f7-sdk-1.5.1.zip
.\.build-venv\Scripts\ufbt.exe
```

If `py` is unavailable but `python` works, use `python -m venv .build-venv` instead.
See the [official uFBT documentation](https://github.com/flipperdevices/flipperzero-ufbt)
for platform/SDK requirements. Do not mix the official SDK with a mismatched custom firmware.
A successful build should produce `dist/flipperpass_v4.fap`.

### Copy the FAP to the device

1. Connect the Flipper to qFlipper using a data-capable USB cable.
2. Open File Manager and go to **SD Card → apps → Tools** (create Tools if necessary).
3. Copy the newly built `flipperpass_v4.fap` there.
4. On the Flipper open **Apps → Tools → FlipperPass**.
5. For a new vault, select **Start**, choose **QWERTY** or **Pad pass**, and enter
   the master password twice. For an existing vault, unlock normally.
6. Confirm the application starts and **Import from PC** appears in Pass Menu
   before trying a secure import with dummy credentials.

The desktop installer in the next section does not build, flash or install a FAP.
The firmware app and desktop client are separate components.

## 3. Install FlipperPass Desktop

The installer creates a separate Python virtual environment with PySerial and
Cryptography, copies the native Tkinter client, and installs the `flipperpass`
command. The app does not need administrator rights. Installation needs package
downloads; normal use is local/offline.

Choose your system below. Run the installer from the project root. If you already built the FAP in Section 2, stay in that folder.

### Linux (including Artix and Arch)

![Linux (including Artix and Arch) installation and first launch](docs/install/linux.png)

With Git installed, start here for a fresh checkout. Skip this block if you already opened the project folder.

~~~sh
git clone https://github.com/CreckedFox/FlipperPass_alfa.git FlipperPass && cd FlipperPass
~~~


Requires Python 3.10+ with Tkinter and venv. If they are missing, install your
distribution's Python and Tcl/Tk packages first. For Artix/Arch, for example:

```sh
sudo pacman -S python tk
```

One-command desktop installation:

```sh
sh install-desktop.sh --add-path
```

The `--add-path` option adds the user-local bin directory to your shell startup
file if necessary (zsh, bash, fish, or the POSIX profile). It does not replace the file.
Open a new terminal, then launch:

```sh
flipperpass
```

If the current terminal has not loaded the updated PATH, run
`"$HOME/.local/bin/flipperpass"` directly. The installer stores the app at
`${XDG_DATA_HOME:-$HOME/.local/share}/flipperpass-desktop` and its launcher at
`~/.local/bin/flipperpass`. Use `sh install-desktop.sh` without `--add-path`
if you prefer not to edit your shell configuration.

### macOS (Intel and Apple Silicon)

![macOS (Intel and Apple Silicon) installation and first launch](docs/install/mac.png)

With Git installed, start here for a fresh checkout. Skip this block if you already opened the project folder.

~~~sh
git clone https://github.com/CreckedFox/FlipperPass_alfa.git FlipperPass && cd FlipperPass
~~~


If Python 3.10+ with Tkinter already works, use the same one-command installer:

```sh
sh install-desktop.sh --add-path
```

If Homebrew is installed and Python/Tkinter is missing, this single command installs
the required Homebrew Python/Tk package and the desktop client:

```sh
brew install python-tk@3.13 && PYTHON="$(brew --prefix python@3.13)/bin/python3.13" sh install-desktop.sh --add-path
```

The [Homebrew formula](https://formulae.brew.sh/formula/python-tk@3.13) supplies
matching Python and Tk dependencies. Alternatively install Python from
[python.org](https://www.python.org/downloads/macos/) with working Tkinter.
Open a new Terminal window and run:

```sh
flipperpass
```

### Windows 10/11 (PowerShell)

![Windows 10/11 (PowerShell) installation and first launch](docs/install/win.png)

With Git installed, start here for a fresh checkout. Skip this block if you already opened the project folder.

~~~powershell
git clone https://github.com/CreckedFox/FlipperPass_alfa.git FlipperPass
if ($LASTEXITCODE -ne 0) { throw "Clone failed" }
Set-Location .\FlipperPass
~~~


If Python 3.10+ with Tcl/Tk is already installed:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\install-desktop.ps1
```

If Python is missing and WinGet is available, this command explicitly authorizes
the installer to install Python 3.14 for the current user as well:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\install-desktop.ps1 -InstallPython
```

If WinGet is unavailable, install Python from [python.org](https://www.python.org/downloads/windows/)
with Tcl/Tk enabled and rerun the installer. See the [Microsoft Python installation guide](https://learn.microsoft.com/en-us/windows/python/).
The ExecutionPolicy option applies only to that PowerShell process; it does not
permanently disable PowerShell execution policies.

The installer stores the client and virtual environment under
`%LOCALAPPDATA%\FlipperPass\Desktop` and a CMD launcher under
`%LOCALAPPDATA%\FlipperPass\bin`. It appends only the latter directory to the
current user's PATH (use `-NoPath` to skip this). Open a **new terminal** and launch:

```powershell
flipperpass
```

If the current terminal has not refreshed PATH, use:

```powershell
& "$env:LOCALAPPDATA\FlipperPass\bin\flipperpass.cmd"
```

## 4. Launch and import passwords

Once installed, the same command opens the GUI on all three platforms:

```sh
flipperpass
```

The window supports a complete new record or password-only input, a hidden password
field, a local 32-character password generator, a masked pairing-code field, a
serial-port selector, and encrypted transfer.

### Import a complete new record

![Pair the device and select the second USB port](docs/install/pair.png)

1. Use a trusted computer and a trusted Flipper firmware. Close qFlipper and disable
   Bluetooth on the Flipper before importing.
2. Start the desktop client and select **New record**. Fill in **Service**, **Login**,
   **Domain** (optional) and **Password** (or Generate 32). Use printable ASCII.
3. Unlock FlipperPass on the device and choose **Pass Menu → Import from PC**.
   USB is disabled while the device shows a 32-character one-time secret.
4. Type that secret into the masked **Pairing code** field on the computer. Do not
   photograph, share or store it. Press **OK Connect** physically on the Flipper.
5. Wait for the USB ports to appear, click **Refresh** in the client and explicitly
   select the second Flipper serial port. The client does not probe ports automatically.
6. Click **Send encrypted record**. The client clears the input fields and sends a
   single authenticated AES-GCM packet. There is no plaintext fallback.
7. On the Flipper, check the review screen, press **OK Review**, review the fields
   in the original editor and finally select **Save**. **Block USB typing** starts
   enabled for imported records.
8. Close the transfer only after reviewing or cancelling on Flipper. The desktop
   can report that it sent a packet, but it does not have a signed save receipt;
   verify the record in Password Library.

![Review the draft and save it on the Flipper](docs/install/review.png)

**Password-only mode:** start a new record on Flipper, complete the initial fields
and choose **USB** in the password field. Select **Password only** in the desktop
client and repeat the pairing and transfer steps. This cannot edit an existing record
or input the master password or Recovery Key.

The session expires after 60 seconds from device-side initiation. Back, disconnect
or an invalid packet cancels an unaccepted session. Closing the desktop connection
does not undo a record already accepted or saved on the Flipper.

## 5. Terminal-only client

The GUI and CLI use the same protocol and one installed command:

```sh
flipperpass --cli --record
flipperpass --cli --list
flipperpass --cli
```

- `--record`: enter the four fields and import a complete new record.
- `--list`: list local serial ports.
- No flag after `--cli`: password-only input when creating a new record.

To specify the port explicitly instead of selecting it interactively:

```sh
flipperpass --cli --record /dev/ttyACM1
```

Replace the example port with the actual second interface, e.g.
`/dev/cu.usbmodem...` on macOS or `COM5` on Windows. The master password cannot be
sent via USB. Never place a password or one-time pairing code in command-line
arguments or shell history.

A manual/headless installation is also possible by installing
`pyserial` and `cryptography` in a Python virtual environment and running
`python tools/flipperpass_usb_input.py --record` directly.

## 6. On-device operation

- **Add New:** create a record manually.
- **Password Library:** inspect/select records.
- **Lock:** lock the vault; it also locks after 60 seconds of inactivity.

| Input method | Controls |
| --- | --- |
| QWERTY | Arrow buttons move the cursor, OK selects a character, Done submits. |
| Pad pass | Arrow presses add directions, Back erases, hold Back to cancel, OK submits. |

The minimum new master password length is four characters or four directional
presses. A four-direction password has only 256 possible combinations: choose a
substantially longer unpredictable master password for real credentials.

- **Security → Mode:** High hides entry passwords. Standard allows a temporary
  reveal for up to 30 seconds; switching from High requires the current master password.
- **Security → Change master:** changing the master rotates the vault root key and
  invalidates the existing Recovery Key.
- **USB typing:** when allowed for a record, Flipper can type its password to a
  computer. This is separate from FPSI import and sends plaintext keystrokes.

For detailed operation, refer to [the device user guide](docs/USAGE.md).

## 7. Moving to another Flipper

Install the matching FAP on both devices using Section 2. On the source Flipper, open **Security → Set Recovery Key** and confirm the key. If already enrolled, use the current key. Save a fresh **Show check code** separately after enrollment. Keep the original card intact.

Close the source app. Use a destination folder without existing vaults, backups or checkpoints. Copy the encrypted source `vault.db` to the destination card as `/ext/apps_data/flipperpass/transfer.fvlt2`. On the destination with no existing vault, open **Next → Import vault**, enter the Recovery Key and saved check code, and set a new master password. Verify the entries before retiring the source. See [the full recovery guide](docs/USAGE.md) before resetting either device.

## 8. Troubleshooting

| Problem | What to check |
| --- | --- |
| `flipperpass: command not found` | Open a fresh terminal; use the direct launcher path listed above. |
| Tkinter unavailable | Run `python3 -m tkinter` (Linux/macOS) or `py -3 -m tkinter` (Windows). Install Python with Tk enabled. |
| No second USB port | Unlock the vault, open the correct import mode, enter the pairing code, press OK Connect on-device, connect a data cable and refresh. USB is deliberately off while the secret is shown. |
| Permission denied on Linux | Inspect the actual serial device with `ls -l /dev/ttyACM*`. If your distribution uses a serial-access group (often `uucp` or `dialout`), grant your account access to that specific group and log out/in. Do not run the GUI as root or make the port world-writable. |
| Wrong screen/version | Use the new FPSI firmware, not the historical v4.5.6 FAP; match Full record or Password only mode on both sides. |
| Authentication failed or expired | Cancel, open a fresh session, and use its new 32-character code. |
| Sent but no record in library | A sent packet is not a saved record. Review on the Flipper, then select Save. |
| USB occupied | Close qFlipper or any serial console; refresh ports and select the second interface. |
| Field rejected | Printable ASCII only: service 1–32, login/domain 0–48, password 1–64. |
| FAP fails to open | Verify the actual firmware/SDK match. Rebuild; do not use the historical test ZIP as the new release. |

## 9. Updates and removal

To update the desktop client, download/extract the new source and rerun the same
platform installer. It reuses the isolated virtual environment and updates the
managed launcher. A pre-existing unrelated `flipperpass` command is not overwritten.

To remove the desktop client, delete its managed launcher and its named installation
directory from Section 3 (only these files). You can also remove the single
FlipperPass PATH entry or marked shell configuration block. Desktop removal does
not remove the FAP, microSD vault or backups.

## 10. Development and tests

Project layout:

```text
app/                 on-device UI and FPSI v1 protocol
backend/             existing vault backend
core/                existing core helpers
crypto/              existing cryptographic adapters
fvlt2/               existing encrypted storage format
tools/               desktop GUI, original CLI and asset tools
tests/               host interoperability and session tests
install-desktop.sh   Linux/macOS desktop installer
install-desktop.ps1  Windows desktop installer
```

On Linux/macOS, install Cryptography in a test virtual environment, then run:

```sh
python3 -m venv .test-venv
.test-venv/bin/python -m pip install cryptography
.test-venv/bin/python tests/static_checks.py
.test-venv/bin/python tests/test_secure_import.py
.test-venv/bin/python tests/test_usb_session.py
.test-venv/bin/python tests/test_desktop.py
```

The C host tests require a C compiler and OpenSSL development headers.
`test_desktop.py` exercises the GUI transport with a simulated serial connection
and the POSIX launcher using a mocked dependency installer; it does not test actual
USB or download dependencies. The GUI is a native Tkinter application and requires
a graphical display. See [Changelog](CHANGELOG_V4.md).

## License

The FlipperPass source code is distributed under the **GNU General Public License
v3.0** (SPDX `GPL-3.0-only`). Original dolphin artwork and other third-party materials
retain their respective licenses and source attributions.

[Full GPL-3.0 license text](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
