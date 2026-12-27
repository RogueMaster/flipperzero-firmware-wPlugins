# Security policy

Nightglass runs on a Flipper Zero as an SD-card FAP. It reads the clock,
screen, buttons, vibration motor, NFC reader, and files under
`/ext/apps_data/nightglass/`. It does not join Wi-Fi, talk to the
internet, or install firmware.

## Supported versions

| Version | Supported |
| --- | --- |
| 0.1.x | Yes |

## What to report

Report a problem privately if it can:

- crash or reboot official firmware
- overwrite or leak files outside `/ext/apps_data/nightglass/`
- accept a TLE from NFC without the checksum and two-satellite checks
- execute unexpected code from a tag, TLE file, or settings file

Pass-time mistakes from stale TLEs, a wrong clock, or a wrong location
are ordinary bugs. File those as public issues.

## How to report

Use GitHub private vulnerability reporting on
[pfrederiksen/nightglass](https://github.com/pfrederiksen/nightglass/security/advisories/new)
when that form is available. If it is not available, open a public issue
that says a security report is waiting and leave out exploit details.

Include:

- Nightglass version or release tag
- Flipper firmware version, for example official 1.5.1
- the screen or file involved
- steps to reproduce on official firmware

Do not attach other people's TLEs, NFC dumps, or device identifiers
unless they are required to reproduce the bug.

## What to expect

The maintainer will confirm the report, say whether it is in scope, and
publish a fix or a note when the issue is understood. Please give time
for a FAP rebuild against the official SDK before public disclosure.
