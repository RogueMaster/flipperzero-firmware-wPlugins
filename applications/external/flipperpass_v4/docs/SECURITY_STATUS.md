# FlipperPass v4.5 security and test status

## Implemented

- A normal open requires the master password and the device binding. A Recovery Key remains an independent recovery credential. Recovery enrollment and rotation, master-password change and backup restore all create fresh root key material and re-encrypt the vault.
- High to Standard, Recovery Key enrollment or rotation, and removing an existing record's USB block require fresh master-password verification in the backend.
- USB typing uses a cancellable countdown after connection. Back or a lost connection ends the session. The device cannot verify host identity, application focus or the expected domain. Password text is fetched after the countdown and cleared at the end.
- Record detail state holds metadata. Standard mode's separate reveal buffer is cleared after 30 seconds, or when leaving the reveal context or locking. Editing retains a draft while active, and transient parsing buffers are wiped after use.
- New and imported vaults require a confirmed master password of at least 4 characters. Incorrect credentials incur a three-second in-app delay. The delay is session-local.
- Newly written files require two matching authenticated current checkpoints. A verified staged file can finish publishing if its staging checkpoint survived. A missing checkpoint with no matching staged file requires explicit backup recovery. The recovery UI authenticates the backup, displays its version and verifies archived source files before publishing a new High-mode vault.
- An independently stored check code is required to detect a full microSD image rollback. The removable FAP trusts the loaded firmware, and slot 11 does not isolate the plaintext device factor from the executing firmware.

## Verification

The FAP built with official SDK 1.5.1 (F7, API 88.2). Static checks and host regression tests with simulated storage, time, USB and crypto covered key rotation, reauthentication, master-password changes, High and reveal expiry, connection loss and Back cancellation, checkpoint failure, staged resumption and explicit backup restore. Migration tests used fixtures from the 4.0 and 4.1 builds. The FVLT2 header parser also passed 100,000 randomized inputs under AddressSanitizer and UndefinedBehaviorSanitizer.

Before release, check on physical hardware.

1. Run crypto known-answer tests on the official HAL and exercise enclave errors. Verify migration and import using two devices.
2. Use a disposable card and cut power during temporary writes, checkpoint writes and database publication. Verify both safe resumption and explicit backup restoration, including the original-file archive.
3. Use a test editor to verify the USB countdown, no Enter, Back, disconnect and reconnect, and restoration of the prior USB mode.

## Historical v4.3 input and unlock (USB input superseded by v4.6)

- The on-device keyboard masks password fields. USB input is opt-in and sends a password in plaintext over a direct connection. The computer can see the input. Enable it only on a trusted computer and confirm acceptance on the device.
- Unlock runs in a worker. Back requests that its result be discarded after the worker finishes.
- PBKDF2-HMAC-SHA256 keeps its existing iteration limits and matches OpenSSL for the 18 tested length and iteration combinations. Normal unlock still checks the authenticated digest of the full vault. Per-record tags are checked when records are opened, and the full record validation remains in migration and import paths.
- The new USB input and unlock timing still need testing on a physical Flipper.

## v4.5 password policy

The minimum master-password length is four for both QWERTY and Pad Pass. PBKDF2 parameters and device binding are unchanged. A four-tap Pad Pass has only 256 possible sequences, and the three-second retry delay is session-local. A longer unpredictable password is safer for a vault that stores real credentials.


## v4.6.0 FPSI v1 (source preview)

- The legacy plaintext USB input is replaced, with no fallback. Only an unlocked
  vault and a locally opened new-record context can start an import.
- A 16-byte random secret in hexadecimal is shown with USB configuration disabled.
  After the hardware OK event, the secret is removed from the screen and memory;
  CDC starts after the secret-free screen is drawn. The app rejects software/RPC
  input events (including during normal editor review). Turn off Bluetooth and close
  qFlipper before import. The code must not be captured or exposed to an untrusted
  endpoint. A removable FAP cannot isolate itself from malicious firmware, privileged
  RPC mechanisms, a compromised PC, or another channel that observes the screen.
- Exactly one authenticated packet is allowed per session. The deadline is 60 seconds
  and is not extended by USB input. Invalid frames, failed authentication, disconnect,
  cancellation or lock clear the session state. The received password is not returned
  to the PC, written to a transfer file, or sent to the backend without local review.
  The existing FVLT2 format, transaction/checkpoint logic, Root DEK, recovery and
  device binding are unchanged. USB typing is not enabled by a full import.
- AES-256-GCM provides an authentication tag, not a public-key signature. The session
  secret has 128 bits of entropy. Persistent Ed25519 PC enrollment is intentionally
  not part of this source preview.
- Frame specification: the device responds to ASCII `?\n` with 22 bytes:
  `FPSI | version=1 (u8) | mode (u8) | session_id (16B)`.
  Mode 1 is a password; mode 2 is a new record. The PC derives a 32-byte AES key
  via HKDF-SHA256 (IKM=16-byte secret; salt=session_id; info=ASCII
  "FlipperPass/FPSI/v1/PC-to-device"). One frame follows: 36-byte associated-data
  header `FPSI | version (u8) | mode (u8) | payload_len (u16 LE) | session_id (16B) |
  nonce (12B)`, ciphertext of exactly payload_len bytes, and 16-byte GCM tag.
  Mode 1 plaintext is 1–64 printable ASCII bytes. Mode 2 is four u8 field lengths
  followed by their ASCII bytes in order: service, login, password, expected_domain;
  no trailing bytes, ID, or flags accepted. Service and password must be nonempty.
- Host tests compile the real new C parser and USB session module with independent
  OpenSSL crypto and simulated CDC, time and backend state. Tested interoperability,
  wrong keys, changed header/ciphertext/tag bytes, malformed/truncated records,
  replay, maximum field lengths, physical-accept gating, USB-off code stage,
  disconnect, cancellation and timeout. These are not Flipper HAL or hardware tests.
- **Not tested on the physical Flipper or built with its 1.5.1 SDK yet.** Before release,
  verify firmware API compatibility, USB disable/restore, screen timing and rejection
  of virtual input (USB and Bluetooth RPC), USB enumeration and connection-loss paths.
  Use a disposable vault, and verify password persistence and checkpoint recovery
  after power interruption. Never use real credentials until reviewed and tested.
