# Phone link protocol (v3)

| Version | Flipper app | Change |
|---|---|---|
| 1 | 0.10 | first version |
| 2 | 0.11 | `DB_INFO`, `DB_READ` |
| 3 | 0.12 | own GATT service, PIN-less pairing, device approval with a token |

The Flipper app exposes a **thin IR bridge** over BLE; the phone holds the databases and all logic.

## Transport

* Own GATT service with the same UUIDs as the stock serial service, advertised as
  `SmartIR <flipper name>` with a MAC derived from the Flipper's and app-private bonding keys:

| Role | UUID | Properties |
|---|---|---|
| Service | `8FE5B3D5-2E7F-4A98-2A48-7ACC60FE0000` | |
| Phone → Flipper (RX) | `19ED82AE-ED21-4C9D-4145-228E62FE0000` | write (≤ 486 bytes, encrypted link required) |
| Flipper → Phone (TX) | `19ED82AE-ED21-4C9D-4145-228E61FE0000` | read/notify |

* Pairing is "Just Works" (encrypted, no PIN) unless the client asks for MITM protection: Apple
  Watch cannot do PIN pairing with third-party accessories. Who may use the link is decided by
  the approval step below. This stops passive eavesdropping, not an active attacker who is
  present during the very first pairing.
* **Write once before subscribing** (a `PING` will do) and enable notifications after that write
  is acknowledged: pairing happens on the first protected write and resets an earlier subscription.
* v1 and v2 used the stock serial service with numeric-comparison pairing.
* The link is a **byte stream**: frames may be split across or packed into BLE writes.
* **Stop-and-wait:** the phone sends one request and waits for its response before the next one,
  so the Flipper's receive buffer can never overflow.

## Frame

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | `0xA5` start byte |
| 1 | 1 | type |
| 2 | 1 | request id (echoed in the response) |
| 3 | 2 | payload length *n*, little-endian, ≤ 480 |
| 5 | *n* | payload |
| 5+*n* | 1 | CRC-8 (poly 0x07, init 0x00) over bytes 1 … 4+*n* |

On a bad CRC the receiver drops bytes until the next `0xA5`. All integers are little-endian.

## Requests (phone → Flipper)

| Type | Name | Payload | Response |
|---|---|---|---|
| `0x01` | HELLO | `u8 len, char client_name[len], u8 token[16]` (all zero: no token); empty for v1/v2 clients | `0x81` |
| `0x02` | SEND | `u8 len, char protocol[len], u32 address, u32 command` | `0x80` |
| `0x03` | SEND_RAW | `u32 freq, u8 duty%, u16 total, u16 offset, u16 timings[k]` | `0x80` |
| `0x04` | LISTEN | `u8 on` | `0x80`, then `0x90` events while on |
| `0x05` | FILE_BEGIN | `u8 len, char name[len]` (no path, no extension)`, u8 flags` (optional; bit 0: add to Flipper favorites) | `0x80` |
| `0x06` | FILE_DATA | raw bytes of the `.ir` file | `0x80` |
| `0x07` | FILE_END | – | `0x80` |
| `0x08` | PING | – | `0x80` |
| `0x09` | DB_INFO | – | `0x82` |
| `0x0A` | DB_READ | `u8 category, u32 offset, u16 length` | `0x83` |

* `SEND` protocol names are Flipper's (`NEC`, `NECext`, `RC5`, `Samsung32`, `SIRC`, …).
* `SEND_RAW` is sent in chunks of at most 235 timings; the Flipper transmits when
  `offset + k == total`. `total` ≤ 1024. Timings are microseconds, starting with a mark.
* Categories: `0` TV, `1` audio, `2` projector, `3` set-top box, `4` fan/heater (app 0.14). Clients skip
  categories they do not know.
* Files are written to `/ext/infrared/<name>.ir`; the name is reduced to `[A-Za-z0-9_-]`, at most
  32 characters, and a numeric suffix is added instead of overwriting. Maximum size 64 KiB.

## Device approval (v3)

Until a client is approved, everything except `HELLO` and `PING` is answered with status `6`.

1. The client sends `HELLO` with its name and the token it stored for this Flipper (or zeros).
2. A known token is approved at once. Otherwise the Flipper shows *New device – Allow / Deny* and
   answers `pending`; the client repeats `HELLO` (about once a second) until the answer changes.
3. After *Allow* the next `HELLO` response carries a new random 16-byte token. The client stores
   it and is not asked about again. The Flipper keeps the last 8 devices; holding *Down* on the
   Phone link screen forgets all of them.

Clients that send an empty `HELLO` cannot store a token and are asked about on every connection.

## Responses and events (Flipper → phone)

| Type | Name | Payload |
|---|---|---|
| `0x80` | RESULT | `u8 request type, u8 status`; for FILE_END also `u8 len, char file_name[len]` (the name actually used) |
| `0x81` | HELLO | `u8 protocol version, u16 max payload, u8 len, char app_version[len], u8 len, char device_name[len]`; v3 adds `u8 approval` (0 pending, 1 approved, 2 denied) and, once after approval, `u8 token[16]` |
| `0x82` | DB_INFO | `u8 n`, then *n* × `u8 category, u32 size, u32 crc32, u16 format` |
| `0x83` | DB_DATA | `u32 offset, u8 data[]` |
| `0x90` | IR_EVENT | decoded: `u8 1, u8 len, char protocol[len], u32 address, u32 command`; raw: `u8 0, u16 timings` |

Status: `0` ok, `1` bad frame, `2` bad argument, `3` busy, `4` I/O error, `5` unsupported, `6` not approved.
