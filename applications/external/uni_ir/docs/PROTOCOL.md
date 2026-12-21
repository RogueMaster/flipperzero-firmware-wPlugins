# Phone link protocol (v1)

The Flipper app exposes a **thin IR bridge** over BLE; the phone holds the databases and all logic.

## Transport

* Flipper serial GATT service (same UUIDs as the stock firmware, advertised under its own name
  `SmartIR <flipper name>` and a MAC derived from the Flipper's, with app-private bonding keys):

| Role | UUID | Properties |
|---|---|---|
| Service | `8FE5B3D5-2E7F-4A98-2A48-7ACC60FE0000` | |
| Phone → Flipper (RX) | `19ED82AE-ED21-4C9D-4145-228E62FE0000` | write |
| Flipper → Phone (TX) | `19ED82AE-ED21-4C9D-4145-228E61FE0000` | indicate/notify |
| Flow control | `19ED82AE-ED21-4C9D-4145-228E63FE0000` | read/notify |

  (Taken from `targets/f7/ble_glue/services/serial_service_uuid.inc`; bytes there are little-endian.)
* Pairing: PIN confirmation (numeric comparison) on first connect; the bond is kept in the app's
  own key file, so the phone's bond with the stock Flipper profile is untouched.
* The link is a **byte stream**: frames may be split across or packed into BLE writes.
* **Stop-and-wait:** the phone sends one request and waits for its response before the next one,
  so the Flipper's 512-byte receive buffer can never overflow.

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
| `0x01` | HELLO | – | `0x81` |
| `0x02` | SEND | `u8 len, char protocol[len], u32 address, u32 command` | `0x80` |
| `0x03` | SEND_RAW | `u32 freq, u8 duty%, u16 total, u16 offset, u16 timings[k]` | `0x80` |
| `0x04` | LISTEN | `u8 on` | `0x80`, then `0x90` events while on |
| `0x05` | FILE_BEGIN | `u8 len, char name[len]` (no path, no extension) | `0x80` |
| `0x06` | FILE_DATA | raw bytes of the `.ir` file | `0x80` |
| `0x07` | FILE_END | – | `0x80` |
| `0x08` | PING | – | `0x80` |

* `SEND` protocol names are Flipper's (`NEC`, `NECext`, `RC5`, `Samsung32`, `SIRC`, …).
* `SEND_RAW` is sent in chunks of at most 235 timings; the Flipper transmits when
  `offset + k == total`. `total` ≤ 1024. Timings are microseconds, starting with a mark.
* Files are written to `/ext/infrared/<name>.ir`; the name is reduced to `[A-Za-z0-9_-]`, at most
  32 characters, and a numeric suffix is added instead of overwriting. Maximum size 64 KiB.

## Responses and events (Flipper → phone)

| Type | Name | Payload |
|---|---|---|
| `0x80` | RESULT | `u8 request type, u8 status` |
| `0x81` | HELLO | `u8 protocol version (1), u16 max payload, u8 len, char app_version[len], u8 len, char device_name[len]` |
| `0x90` | IR_EVENT | decoded: `u8 1, u8 len, char protocol[len], u32 address, u32 command`; raw: `u8 0, u16 timings` |

Status: `0` ok, `1` bad frame, `2` bad argument, `3` busy, `4` I/O error, `5` unsupported.
