# RadioRA Classic Opcodes & Limitations

Known opcodes, payload layouts, and protocol quirks for 418 MHz Lutron RadioRA Classic. Examples use placeholder house code `0xAA`.

## 1. Opcode Table

Because nibbles are transmitted low-nibble-first on the wire, `Pay[0]` (`bytes[3]`) in our packed hex payloads is nibble-swapped relative to the **logical opcode** below (`packed = ((op & 0x0F) << 4) | (op >> 4)`). Sorted by ascending logical opcode, Lutron's opcode families line up cleanly (`0x0x` System/Program, `0x1x` Status & Master, `0x2x` Repeater, `0x5x` Direct Control, `0x6x` Security, `0x9x` Timed):

| Opcode | Operation | RS-232 | Packed Payload Layout (`Pay[0..4]`) | Example | Notes |
|---|---|---|---|---|---|
| **`0x0A`** | Prg Lock (Enter) | `RSM` *(fb)* | `A0 00 00 00 16` | `A0 00 00 00 16` | Master Enter Program Mode; locks out other masters (flashing LEDs). (`A0 <btn> 00 10 16` selects a button inside Program Mode.) |
| **`0x0F`** | Prg Unlock (Exit) | `RSM` *(fb)* | `F0 00 00 02 16` | `F0 00 00 02 16` | Master Exit Program Mode; unlocks all masters. |
| **`0x10`** | Local Status ON | `LZC` *(fb)* | `01 <lvl> FF 00 <addr>` | `01 A7 FF 00 00` | Switch/dimmer tapped ON locally (`<lvl>` nibble-swapped; `FF`=100%). Can be spoofed to update masters/RS-232 without changing load. |
| **`0x11`** | Local Status OFF | `LZC` *(fb)* | `11 00 FF 00 <addr>` | `11 00 FF 00 90` | Switch/dimmer tapped OFF locally. Can be spoofed. |
| **`0x12`** | Command Reply ON | `ZMP` *(fb)* | `21 <lvl> FF FF <addr>` | `21 DE FF FF 00` | Sent in `49`/`59` reply after a command turns a load ON/dims it. |
| **`0x13`** | Command Reply OFF | `ZMP` *(fb)* | `31 <prev> FF FF <addr>` | `31 00 FF FF 90` | Sent in `49`/`59` reply after a command turns a load OFF. `<prev>` may be `00`, `FF`, or previous dim level. |
| **`0x17`** | All Lights ON | `BP,16,ON` | `71 F0 00 02 46` | `71 F0 00 02 46` | Master/RS-232 All On. |
| **`0x18`** | All Lights OFF | `BP,17,OFF` | `81 01 00 02 46` | `81 01 00 02 46` | Master/RS-232 All Off. |
| **`0x19`** | Master Button ON | `BP,<b\>,ON[,<s\>[,DS]]` / `MBP` | `91 <btn\|flg> <sec> 10 <mid>` | `91 B0 00 10 16` | Control panel or RS-232 Phantom Button ON (`<btn>` nibble-swapped 0-indexed button; `<mid>` Master ID ending in `6`). Optional `<flg>`: `0x08` = Fade (`<sec>` nibble-swapped seconds), `0x04` = Fade + Delay Switch (`DS`). |
| **`0x1A`** | Master Button OFF | `BP,<b\>,OFF[,<s\>[,DS]]` / `MBP` | `A1 <btn\|flg> <sec> 10 <mid>` | `A1 B0 00 10 16` | Control panel or RS-232 Phantom Button OFF (same optional `<flg>` / `<sec>` fade & delay-switch encoding). |
| **`0x20`** | Master Raise / Lower | `RAISE,<b>` / `LOWER,<b>` / `RBP` / `LBP` | `02 <btn> <delta> 00 <mid>` | `02 E0 03 00 46` | Sent on `B0 = 0x39` every `~440 ms` while Raise/Lower is held (`STOPRL` emits no RF frame). `<delta>` is nibble-swapped signed step: Raise `01` (`+0x10`) then `03` (`+0x30`); Lower `FE` (`-0x11`) then `DC` (`-0x33`). |
| **`0x21`** | Status Bit Map | `ZMP` *(fb)* | *(on `B0 = 0x79`)* | `79 AA 10 12 ...` | 200-chip repeater-aggregated 32-dimmer ON/OFF status bit map. |
| **`0x26`** | Repeater Flash ON | — | `62 FF FF 00 07` | `62 FF FF 00 07` | Repeater diagnostic FLASH Mode enter (`0x07` = Main Repeater). |
| **`0x27`** | Repeater Flash OFF | — | `72 FF FF 00 07` | `72 FF FF 00 07` | Repeater diagnostic FLASH Mode exit. |
| **`0x54`** | Direct ON / Dim | `SDL,<z>,<lvl>` / `SSL,<z>,ON` | `45 <addr> <lvl> 10 46` | `45 90 D7 10 46` | Sets dimmer/switch `<addr>` directly to `<lvl>` (`nibble_swap(0..255)`). |
| **`0x55`** | Direct OFF | `SDL,<z>,0` / `SSL,<z>,OFF` | `55 <addr> 00 10 46` | `55 90 00 10 46` | Turns dimmer/switch `<addr>` directly OFF. |
| **`0x60`** | Security Solid ON | `SSM,<b>,ON` | `06 <btn> 00 02 46` | `06 F0 00 02 46` | Enters Security Solid Mode (`<btn>` = `F0` for All On / `16`, or scene button `00..E0`). Auto-exits after 5 min unless refreshed. |
| **`0x61`** | Security Solid OFF | `SSM,<b>,OFF` | `16 <btn> 00 02 46` | `16 F0 00 02 46` | Exits Security Solid Mode. |
| **`0x62`** | Security Flash ON | `SFM,<b>,ON` | `26 <btn> 00 02 46` | `26 F0 00 02 46` | Enters Security Flash Mode. Auto-exits after 5 min unless refreshed. |
| **`0x63`** | Security Flash OFF | `SFM,<b>,OFF` | `36 <btn> 00 02 46` | `36 F0 00 02 46` | Exits Security Flash Mode. |
| **`0x96`** | Master LED Control | `LC,<m>,<b>,<ON\|OFF>` | `69 <mid> <btn\|st> 10 46` | `69 16 E2 10 46` | Sets LED on unassigned button `<btn>` (0-indexed high nibble) of Master `<mid>`: `st = 0x02` (ON), `0x00` (OFF). Enables external-LED mode on `<mid>`. |
| **`0x99`** | Timed Fade / Delay | `SDL,<z>,<lvl>,<s>` / `SSL,<z>,<st>,<s>` | `99 <addr\|flag> <sec> 10 <lvl>` | `99 98 F0 10 D7` | `flag = 0x08` (Fade), `flag = 0x04` (Delay). `<sec>` = `nibble_swap(0..255)` seconds; `<lvl>` = `nibble_swap(0..255)`. |

## 2. Known Limitations & Hardware Quirks

1. **Dimmers and Relay Switches are indistinguishable over RF:**
   - RadioRA relay switches accept `45 <addr> <lvl> 10 46` and echo the intermediate `<lvl>` byte in their `21`/`31` replies just like dimmers, while the physical relay snaps ON for any non-zero level.
   - `RadioSol418` cannot auto-classify dimmers vs. switches over RF; toggle **Set as Relay Switch / Set as Dimmer** in Switch Actions.
2. **Timed Fade/Delay (`0x99` and timed `91`/`A1`) hardware cutoff:**
   - Timed fade/delay commands require Dimmers and Switches shipped **after February 1, 2001** (and `RA-RS232` interfaces shipped after August 1, 2001). Earlier dimmers/switches silently ignore `0x99` frames while still responding normally to `45`/`55`.
3. **Security Mode 5-minute timeout:**
   - Security Solid (`06`) and Security Flash (`26`) automatically exit after **5 minutes** unless re-sent periodically.
4. **Repeater `BEEP` Mode is local:**
   - Repeater `BEEP` mode does not emit RF frames.
5. **Master Button (`91`/`A1`) vs. Switch Address:**
   - A `91`/`A1` packet identifies `(Master_ID, Button_ID)`, not the switch's own address. Each dimmer stores locally which master buttons it listens to. To control an individual switch from a single observed status packet, use **`45`/`55`** direct commands (which `RadioSol418` builds automatically).

## 3. Undocumented Opcodes

- GRAFIK Eye / Sivoia scene (`SGS`) and Cordless Master wake/sleep (`CWU` / `CGS`).

- `ACTIVATE CONTROLS` / `ACTIVATE REPEATER` addressing and installation modes.
