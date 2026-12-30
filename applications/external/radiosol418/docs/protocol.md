# RadioRA Classic RF Protocol (418 MHz)

RF physical layer, framing, addressing, checksum, and repeater status bit map for 418 MHz Lutron RadioRA Classic (~1997–late 2000s).

## 1. Physical Layer & CC1101 Presets

- **Frequency:** `418.000 MHz` nominal (transmitters/repeaters drift ±50 kHz; 650 kHz RX bandwidth covers all devices).
- **Modulation:** On-Off Keying (OOK).
- **Chip period:** `63.65 µs` (`15.711 kBaud` chip rate).
- **CC1101 TX Preset:** Custom OOK Async with `MDMCFG4=0x1C, MDMCFG3=0x00` (`101.6 kBaud`, 650 kHz BW) for crisp pulse edges during async DMA TX.
- **CC1101 RX Preset:** OOK Async tuned to the chip rate (`MDMCFG4=0x19, MDMCFG3=0x3D` = `15.72 kBaud`, 650 kHz BW, `FIFOTHR=0x07`). Using the 101.6 kBaud TX preset for RX degrades CC1101 OOK data-slicer accuracy.

## 2. Frame Structure & Line Coding

### Preamble (19 chips)
Every frame begins with:
```text
9 ON (~573 µs), 1 OFF (~64 µs), 1 ON (~64 µs), 8 OFF (~509 µs)
```
Because the first data bit is always a Manchester `'1'` (`01`), the leading `0` chip merges with the 8 OFF preamble chips to produce a **9-chip OFF pulse (~573 µs)** before the first rising edge.

### Standard 3-Byte and 10-Byte Framing
- Each byte is transmitted **low nibble first**, then **high nibble**.
- Each 4-bit nibble is framed as **5 bits**: `[1 (start bit), b0, b1, b2, b3]`.
- Each bit is IEEE 802.3 Manchester coded:
  - `1` → `01` (OFF then ON)
  - `0` → `10` (ON then OFF)
- Therefore:
  - **1 nibble** = `5 bits` = `10 chips`
  - **1 byte** = `10 bits` = `20 chips`
  - **3-byte short frame (Link Claim)** = `30 bits` = `60 chips` (no checksum)
  - **10-byte standard frame** = `100 bits` = `200 chips` (3-byte header + 5-byte payload + 2-byte checksum)

### Nibble-Swapped Multi-Bit Fields
Because nibbles are transmitted low-nibble-first on the wire and our byte decoder packs `(high_nib << 4) | low_nib`, numeric values whose MSBs were placed in the first nibble appear **nibble-swapped** in hex (`((v & 0x0F) << 4) | (v >> 4)`):

| Field | Wire hex | Nibble-swapped | Meaning |
|---|---|---|---|
| Dim level 25% | `0xE3` | `0x3E` (62/255) | 24.3% |
| Dim level 50% | `0xD7` | `0x7D` (125/255) | 49.0% |
| Dim level 95% | `0xDE` | `0xED` (237/255) | 92.9% |
| Dim level 100% | `0xFF` | `0xFF` (255/255) | 100% |
| Fade/Delay 5s | `0x50` | `0x05` | 5 seconds |
| Fade/Delay 15s | `0xF0` | `0x0F` | 15 seconds |
| Fade/Delay 30s | `0xE1` | `0x1E` | 30 seconds |
| Fade/Delay 60s | `0xC3` | `0x3C` | 60 seconds |
| Fade/Delay 120s | `0x87` | `0x78` | 120 seconds |

## 3. Header Bytes (`B0 B1 B2`)

- **`B0` (Phase + Sync):** Low nibble is always `0x9` (sync). High nibble is the transaction phase:
  - `0x09` — 1st Link Claim (3 bytes)
  - `0x19` — 1st Command / Status broadcast (10 bytes)
  - `0x29` — 2nd Link Claim (3 bytes, ~660 ms after 1st command)
  - `0x39` — 2nd Command / Status broadcast (10 bytes)
  - `0x49` — Direct switch reply (10 bytes)
  - `0x59` — Repeater-relayed switch reply (10 bytes)
  - `0x79` — Repeater 32-dimmer Status Bit Map (200 chips)
- **`B1` (House Code):** 8-bit system house code (`0x00–0xFF`, e.g. `0xAA`), randomly assigned by the Main Repeater during installation.
- **`B2` (Repeater Slot + Transaction Counter):**
  - **High nibble:** `0` = originating transmitter; `1, 5, 9, D` = Main Repeater passes; `2, 6, A` = Aux Repeater passes.
  - **Low nibble (`0, 2, 4, 6`):** 2-bit transaction counter (`0..3 << 1`) shared across all frames in one transaction.

## 4. Device Addressing (32 Local Controls)

Per `US5838226A`, each system supports up to **32 dimmers/switches** (`id = 0..31`) plus Master Controls (IDs ending in `6`, e.g. `0x16` wall master, `0x46` RS-232) and Repeaters (IDs ending in `7`, e.g. `0x07` Main Repeater).

Logical dimmer/switch index `id` (`0..31`) maps to wire address via nibble swap:
```c
addr = ((id & 0x0F) << 4) | ((id >> 4) & 0x01);
```
- `id = 0..15` → `0x00, 0x10, 0x20, ..., 0xF0`
- `id = 16..31` → `0x01, 0x11, 0x21, ..., 0xF1`

Bits `2` (`0x04`) and `3` (`0x08`) are unused by the 32-device address space and are reused as **Delay (`0x04`)** and **Fade (`0x08`)** flags in `0x99` timed commands.

## 5. Checksum (10-Byte Frames)

Bytes `8` and `9` (`S2`, `S1`) are a Fletcher-style mod-255 checksum over bytes `0..7`, with the fixed `0x9` sync nibble subtracted and `0` encoded as `0xFF`:
```c
uint32_t s1 = 0, s2 = 0;
for(uint32_t i = 0; i < 8; i++) {
    s1 += pkt[i];
    s2 += (i + 1) * pkt[i];
}
uint32_t r1 = (s1 + 255 - 9) % 255;
uint32_t r2 = (s2 + 255 - 9) % 255;
pkt[8] = (r2 == 0) ? 0xFF : (uint8_t)r2; // S2
pkt[9] = (r1 == 0) ? 0xFF : (uint8_t)r1; // S1
```

## 6. Four-Frame Transaction Timing

A complete command transmission consists of two link-claim + command passes:
1. `09 <HOUSE> 04` → `112 ms` silence
2. `19 <HOUSE> 04 <5-byte payload> <S2> <S1>` → `660 ms` silence
3. `29 <HOUSE> 04` → `112 ms` silence
4. `39 <HOUSE> 04 <5-byte payload> <S2> <S1>` → `200 ms` silence

For single-address commands (`45`/`55`), the target switch replies `49`/`59` approximately `350–600 ms` after the `39` frame. For silent house scanning, repeaters echo a standalone `09 <HOUSE> 04` link claim within `~8–20 ms`.

## 7. Repeater 32-Dimmer Status Bit Map (`0x79`)

After multi-zone commands (`All On`, `All Off`, or multi-light scenes), repeaters aggregate all switch replies into a **200-chip** frame (`US5838226A` ¶179–180):
- **Chips `0..79` (4 Manchester bytes):** `79 <HOUSE> <RPTR> 12`
- **Chips `80..159` (8 × 10-chip chunks):** Each chunk starts with a 2-chip Manchester `'1'` start bit (`01`) followed by **4 dimmers × 2 raw chips**:
  - `10` → **ON**
  - `01` → **OFF**
  - `00` or `11` (alternating for 50% duty cycle) → **No response**
  - Chunk `c` (`0..7`), slot `k` (`0..3`) corresponds to device index `id = c * 4 + k` (`0..31`).
- **Chips `160..199` (2 Manchester bytes):** Standard 16-bit Fletcher mod-255 checksum (`S2`, `S1`, subtracting `9`) computed over a **12-byte body** consisting of `hdr[0..3]` followed by 8 bitmap bytes `b[4..11]`, where each 8-chip chunk `c[0..7]` maps to one byte via:
  ```c
  hi = ((~c[3] & 1) << 3) | ((~c[2] & 1) << 2) | ((~c[1] & 1) << 1) | (~c[0] & 1);
  lo = ((~c[7] & 1) << 3) | ((~c[6] & 1) << 2) | ((~c[5] & 1) << 1) | (~c[4] & 1);
  b[4 + chunk] = (hi << 4) | lo;
  ```

> Note: Because `00`/`11` pairs adjacent to `10`/`01` produce 3-chip (`~191 µs`) and 4-chip (`~255 µs`) pulse runs, the RX decoder must allow 1–4 chip pulses before falling back to `decode_status_bitmap()`.

## 8. Repeater Topology & TDMA Slot Encoding

A RadioRA Classic system supports up to **5 repeaters** per house code: 1 Main Repeater (`0x07`) and up to 4 Auxiliary Repeaters. Repeaters relay link claims (`09`/`29`), commands (`19`/`39`), switch replies (`59`), and status bitmaps (`79`) using fixed TDMA time slots to prevent RF collisions.

- **Slot & pass encoding (`B2` high nibble):**
  - `0` — Originating transmitter
  - `1, 5, 9, D` — Main Repeater (slot 1 across relay passes)
  - `2, 6, A, E` — Auxiliary Repeater 1 (slot 2)
  - `3, 7, B, F` — Auxiliary Repeater 2 (slot 3)
  - Additional auxiliary repeaters occupy subsequent non-zero slots.
- **Repeater enumeration:** Transmitting a standalone 3-byte link claim (`09 <HOUSE> 04`) causes each repeater within RF range to echo `09 <HOUSE> <slot|04>` in its assigned TDMA window (`~8–100 ms`) without altering any load state. Counting distinct non-zero `B2 >> 4` slots across the echo window (or passively across `09`/`19`/`29`/`39` frames) enumerates all repeaters within RF range of the receiver.
