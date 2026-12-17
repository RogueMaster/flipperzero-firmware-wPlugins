# Socket Remote — C baseline (five channels)

Native Flipper Zero external app. This repository contains source code and is
not itself a prebuilt `.fap`. Menus and analysis/creation screens use landscape
orientation; remote-control screens use portrait orientation. It builds with
uFBT.

This project is licensed under GNU GPL version 3 or any later version. See
[LICENSE](LICENSE).

## Implemented in this baseline
- External FAP manifest and uFBT project layout.
- Menu order: Create Remote, Create From File, Universal Remote, Analyze Sender,
  Analyze Receiver, saved remotes.
- Create From File opens the native Flipper Zero file browser at `/ext/subghz`.
- Selected files must be UTF-8 text with Unix line endings and begin with
  `Filetype: Flipper SubGhz Key File` or `Filetype: Flipper SubGhz RAW File`.
- Key files must contain the exact frequency, preset, Princeton protocol, 24-bit
  value, and a non-empty 8-byte `Key` in Flipper's hexadecimal format. A
  24-bit Princeton key uses five leading `00` bytes followed by three key bytes,
  for example `00 00 00 00 00 5A 55 55`. RAW files must contain the exact frequency,
  preset, RAW protocol, and one or more non-empty `RAW_Data` entries. Entries
  are combined in order, and a RAW capture is searched for 433.92 MHz Princeton
  pulse frames; a decodable 24-bit frame is required.
- Valid Key files and RAW captures with a decodable Princeton frame display
  their DIP positions, channel, and command in a read-only Create From File
  screen. The DIP positions appear as `L`/`U` at the bottom right and the
  channel/command at the bottom left. Pressing Save enters the standard remote
  naming flow with the source filename (without `.sub`) preloaded; Back from
  any Create From File screen returns to the main menu.
- Create Remote screen: an interactive, five-switch DIP board with ON/DIP
  markings and switch numbering, default `LLLLL`; LEFT/RIGHT selects,
  UP/DOWN toggles, the current DIP positions are shown at the bottom left,
  and the center Save button continues to remote naming. BACK cancels this stage.
- DIP positions are stored as a 5-bit integer (`0`–`31`) in memory. Bit `i`
  represents position `i` (`0` lower, `1` upper); DIP text uses `L` and `U`.
- Each custom remote is stored as one flat file in
  `/ext/apps_data/socket_remote`. The UTF-8 filename is the user-given
  name followed by `.sub`. Its contents are a Unix-LF Flipper Sub-GHz Key File
  with a Princeton ON key for channel A and the remote's DIP configuration.
- Saved remotes are displayed by the filename without `.sub` and sorted
  alphabetically. The key is validated and decoded to recover the DIP
  configuration when opening a remote.
- Five-channel operating screen with five compact rows and two command columns;
  UP/DOWN navigates A–E, LEFT/RIGHT selects ON/OFF. Remote-control screens are
  portrait-oriented.
- Custom-remote Princeton keys are calculated from the selected remote's DIP
  bitmask and button coordinates, then transmitted on a worker thread using the
  firmware Princeton encoder and internal CC1101, subject to firmware region
  restrictions. Each set sends 10 repeats; hold OK to send additional sets.
  Releasing it finishes the current set without starting another.
  The magenta LED strobe runs for the duration of the send; remote-button
  navigation remains responsive meanwhile.
- Universal Remote transmits the selected channel/command once for each DIP
  configuration from `0` through `31`, sending 10 repeats for each generated
  Princeton key. A modal progress overlay shows the absolute `n/32` position
  using regular-weight text. BACK stops while sending and resumes while paused;
  OK pauses or sends one additional signal. While paused, LEFT/RIGHT move the
  next DIP position backward/forward, and UP saves the last transmitted DIP
  configuration by opening remote naming. The send LED strobe is off while
  paused.
- Saved remote files discovered on app startup; legacy directories are ignored.
- Analyze Sender listens at 433.92 MHz and, on the first recognized
  Socket Remote frame, displays its DIP combination and channel/command
  translation before stopping reception. Its LED strobes cyan/turquoise while
  listening. Scan (left button) restarts listening;
  Send (center button) retransmits the decoded signal and returns to the
  results screen; Save (right button) opens remote naming with the decoded DIP
  preset. Backing out of name entry returns to the results screen.
- Analyze Receiver asks for a channel and current state, then tests candidate
  DIP halves from left to right in batches of 16, 8, 4, 2, and 1. Selecting `?`
  scans all 32 DIP combinations on each channel, asking for feedback after each
  channel before starting the normal DIP search. Confirm (center) during a
  channel scan stops the sweep and accepts that channel. Once a channel is
  identified, the search accounts for the receiver having switched to the
  opposite of its initially reported state. During each DIP batch, Confirm
  (center) stops the remaining candidates and accepts the current half. Positive
  feedback immediately starts the next batch without an extra confirmation.
  The completed DIP code is shown on a non-interactive five-switch board. The
  channel screen uses
  LEFT/RIGHT to select and center Select to continue; current-state selection
  uses LEFT/RIGHT to change and center Start. User feedback selects each bit,
  and positive feedback toggles the command for the next batch. After
  selection, the screen shows completed iterations (`n/5`) and the centered
  partial DIP code. The feedback screen omits that footer and uses the standard
  bottom No/Yes buttons. BACK cancels an active batch; completion can continue
  to remote naming with the center-button Create Remote action. If neither half
  triggers the receiver, standard bottom Retry and Exit buttons are shown.

## Still pending
- Analyze Sender: saving and browsing generic RAW captures.
- Migration of legacy remote folders.

Sub-GHz transmissions use the firmware's Princeton protocol encoder. Verify
the generated channel mappings and transmission behavior with the intended
physical receiver.

## Signal parameters
433,920,000 Hz; `FuriHalSubGhzPresetOok650Async`; Princeton; 24-bit key;
`TE=320` us; `Guard_time=32`; repeat count is configured with
`sr_set_signal_repeat_count()` (default 10, allowed range 1–100). L DIP = `01`;
U DIP = `00`.
In the in-memory DIP bitmask, position 0 is the least-significant bit; lower
(`L`) = `0` and upper (`U`) = `1`.

The five channel pairs (pairs 6–10) are:

| Channel | 10-bit value | Pairs |
|---|---|---|
| A | `0001010101` | `00 01 01 01 01` |
| B | `0100010101` | `01 00 01 01 01` |
| C | `0101000101` | `01 01 00 01 01` |
| D | `0101010001` | `01 01 01 00 01` |
| E | `0101010100` | `01 01 01 01 00` |

The command occupies pairs 11–12: ON = `0001`, OFF = `0100`. This keeps the full
codeword at 24 bits.
