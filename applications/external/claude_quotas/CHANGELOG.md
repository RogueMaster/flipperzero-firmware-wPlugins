# Changelog

## 1.1.0

Every mix of versions 1.0 and 1.1 of the app, the relay and the Devboard firmware works. See [Updating from 1.0](README.md#updating-from-10).

### Added

- Weekly limits of single models (Opus, Sonnet, or any other name Claude gives), only when they exist for the plan. Nothing is estimated.
- App: pages, a status icon, larger percentages, countdowns to the minute, grey bars for old values, "No data" for missing ones.
- Messages for DNS, certificate and unexpected answers, separate from a relay that is off.
- `install.sh`: guided Docker installation, status, update with automatic way back, backup, restore, renewal and export for the Devboard.
- `relay.py account`: status, sign-in, change of account and sign-out, without ever opening the credentials.
- `relay.py renew`: new certificate and token, with a way back.
- `relay.py board`: state of a Devboard, and a test of the whole way to the relay run by the board itself.
- `relay.py health`, `--setup` for `doctor` and `provision`, `--host` several times for `init`.
- Tests: the real Docker image and installer, the Devboard firmware on a simulated board, real handshakes with its Mbed TLS version, account commands, and a pixel check of every screen.

### Fixed

- "Relay offline" with a certificate made for an IP address. Mbed TLS 2.28 on the Devboard ignores the IP entries of a certificate. The firmware now compares them itself, and new certificates also carry the address in the form that firmware 1.0 understands. TLS verification stays fully on.
- An expired Claude sign-in was shown as "Claude offline". It now says "Sign in to Claude".
- Wi-Fi: a stuck connection attempt is dropped before the next one, and requests received during a slow attempt get one answer.
- After a reset time, the percentage of the previous period is no longer shown.

### Changed

- OK goes through remaining, used and time until reset. Left and Right change page, and keep their 1.0 role when there is a single page.
- The Docker image uses a tested version of Claude Code instead of `latest`.
- `provision` finds the Devboard and checks its firmware before it asks for the Wi-Fi password, then tests the connection.

### Security

- At most 16 connections to the relay and 8 per address, 12 seconds each.
- The relay log names refused tokens and certificates by address, at most every ten minutes, never what was sent.
- The health check of the image verifies the certificate of the relay.
- The Devboard erases the settings from its working memory once saved.
- `.gitignore` covers keys, certificates, tokens, settings and backups.

## 1.0

- 5-hour session and weekly limits, remaining or used, and time until each reset
- USB relay, or Wi-Fi with the official Devboard and a self-hosted relay
- English and French
