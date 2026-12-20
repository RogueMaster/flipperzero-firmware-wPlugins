# Monza 4QT access on the M100

The product path now uses a persistent private write followed immediately by a
persistent public write, with readback verification and bounded recovery. The
manufacturer's M100 example and our bench measurements show that volatile QT
state is lost between commands. **The user must keep the tag in the field until
Seader confirms that it is relocked.** If confirmation fails, Retry relock uses
a new SAM authorization. The live private-map capture is
`lib/host_tests/vectors/uhf_current_test_credential_private_map.json`.

The current bench credential is `E280110500007238000078C6F76308D8`. Its SAM exchange and
module replies are in `lib/host_tests/vectors/uhf_current_test_credential_sam.json`. That is
the only diversified access password added as a test vector.

The previous persistent private/public round trip in
`~/Projects/CinderSocket/uhf_live_vectors.json` used a different bench credential,
ending `7AD491520AD1`, and its own SAM-derived password. For the current
credential, the SAM returned `AF73DBB2`. A live QT Read with an all-zero password
returned `FF/2E` for the current EPC, while the SAM password returned `E5` with
the same EPC and control `0x4000`. The current password is therefore accepted by
this tag for QT access; the historical persistent write does not test this key.

The SAM accepted card detection and returned a password. The M100 accepted QT Read with
control `0x4000` and acknowledged a QT Write with persistence `0` and control `0x0000`.
The next QT Read reported `0x4000` again. Reads of the six-word private TID, public EPC
in private-map EPC words 6–11, and four user words returned `A3` (memory overrun). The
same result occurred with public-EPC selection, TID selection, with and without an
intermediate select, and with and without the module's `B0 FF` continuous carrier command.
Each experiment finished with an acknowledged RF-off command.

The attached M100 V2.3.5 acknowledged `1D 00` (disable automatic sleep) and
`04 00 01 00` (exit IDLE, disable the IDLE timer). After those commands and US radio
configuration, the same bench credential still read back `0x4000` after a volatile QT
write, and private reads still returned `A3`. Seader now sends both commands at the
start of each UHF visit and requires both acknowledgments. This prevents the module's
timed sleep and IDLE transitions during a visit, but does not keep a tag powered
between operations.

Select mode `0x01` was also tested to suppress Select before each tag operation.
The module first accepted an exact 128-bit TID mask, then acknowledged `12 01`.
An authenticated QT Read confirmed this bench tag was public (`0x4000`). The
volatile private write returned `E6/00` for the expected EPC, but an immediate
QT Read returned `0x4000` and a private TID read returned `FF/A3`. The session
ended with RF off and Select mode restored to `0x02`. The complete exchange is
in `lib/host_tests/vectors/uhf_current_test_credential_select_mode_01.json`.
Suppressing automatic Select alone did not preserve the temporary QT state.

The YRM100 Android Bluetooth/Wi-Fi SDK also contains an OEM `98` setting for
power-on inventory. Its disable frame (`98 00`) returned `FF/17` (unknown
command) on the attached M100 V2.3.5 with RF off. The enable frame was not sent;
this extension is unavailable through this module's current UART firmware.
The exchange is in `lib/host_tests/vectors/yrm100_power_on_inventory_rejected.json`.

The JRD-100 SDK's active-mode note defines `05 00` as stop and `05 01` as start
autonomous inventory, with the setting retained across power loss. With RF off,
`05 00` returned `FF/17` (unknown command) on this same M100 V2.3.5. The start
frame was not sent because this firmware rejected the stop frame. The raw
exchange is in `lib/host_tests/vectors/yrm100_autonomous_inventory_rejected.json`.

The YRM100 handheld SDK also has OEM MagicRF-style commands: `9A` combined
EPC+TID inventory, `CE` buffered-tag count, `CC` indexed buffered-tag retrieval,
and `99` buzzer control. The SDK supplies a `9A 22 FF FF` request and a `28`
stop; the inferred one-round form is `9A 22 00 01`. On the attached M100 V2.3.5,
both `9A` forms, `CE`, `CC 00 00 01`, and a zero-payload `99` query all returned
`FF/17`. `28` still acknowledged. The SDK evidences `99` write forms; it does
not establish a zero-payload read form. These results are in
`lib/host_tests/vectors/yrm100_handheld_extensions_rejected.json`. The handheld's
`SetReaderMode` power control uses a separate VANCH packet format, not the
module's `BB ... 7E` UART protocol.

The desktop SDK additionally defines `19` restart, `09` save/erase NV
configuration, `0A` load NV configuration, and `F5` receiver environment
mode. On this M100 V2.3.5, an empty `19` returned `FF/19`; the module kept
answering immediately and retained its Select mask, so a restart was not
confirmed. With a neutral Select mask and RF off, `09 01` acknowledged and
`0A` replayed region and power commands before acknowledging. Region remained
US and power remained 20 dBm. The SDK says `09 00` erases saved configuration;
it was not sent. The raw tests are in `yrm100_restart_probe.json` and
`yrm100_config_probe.json` in the host vector directory.

`F5 00` (high sensitivity) acknowledged and changed the receiver readback
from `02 06 00 B0` to `02 06 00 A0`; `F5 01` (dense reader) changed it to
`01 02 00 42`. `0A` did not restore the original receiver readback. An
explicit `F0 02 06 00 B0` did, and US region, 20 dBm, and RF-off were
rechecked. In bounded QT trials with each `F5` mode, the authenticated QT
precondition returned `FF/2E`, so no QT write was sent. A subsequent normal
poll still saw both bench tags. The trial is in
`lib/host_tests/vectors/yrm100_f5_qt_precondition.json`. These observations
do not support adding `F5` to Seader's current read profile.

At 26 dBm with US hopping still enabled, power readback was `0x0A28`. The reported
channel changed from `0x2E` to `0x25` to `0x1C` during the QT sequence. The volatile
write again acknowledged, but its immediate readback was `0x4000` and private reads
returned `A3`. The session ended with RF off and the power restored to 20 dBm. The
exact replies are in the bench vector. Channel changes are observed, but these
measurements do not prove that a hop, rather than the M100's per-command RF cycle,
caused the loss of tag state.

The original bench capture helper waited 400 ms after each response. A follow-up sent
the next command as soon as the `E6` write response arrived. Directly reading the
private TID first returned `A3`; repeating the volatile write and reading QT with
the read command's Persistence byte set to `0` still returned `0x4000`. A multi-poll
(`27`) overlap test showed that the M100 does accept QT commands while poll notices
are arriving, but the immediate QT read still returned `0x4000`. These tests narrow
the problem without proving whether the firmware cycles RF between commands or
handles volatile QT incorrectly.

The YRM100 SDK's C# source has an `INTERNAL_DEV` block with `FD` (read SFR),
`FB` (read memory), `FE` (write SFR), `EC` (initialize SFR), and `55` (test reset).
The distributed V2.2 GUI DLL omits the diagnostic builders; the SDK's debug DLL
includes them. With RF off, the attached M100 V2.3.5 returned `FF/17` (unknown
command) for reads of SFR `0x81`, SFR `0x90`, and 16 bytes at `0x0000`, `0x0100`,
and `0x1000`. Version queries succeeded before and after. Thus the documented
UART application on this module does not provide program/data memory readback
through those diagnostic opcodes. The raw frames are in
`lib/host_tests/vectors/yrm100_diagnostic_reads_rejected.json`.

Sending the QT write and subsequent QT read or private TID read in one UART burst
did not produce reliable paired responses. Each trial returned only one frame,
sometimes the write response and sometimes the later command response. This is
not a valid way to preserve tag state across operations. The raw trials are in
`lib/host_tests/vectors/uhf_current_test_credential_pipelined_qt.json`.

A safe control wrote the already active public QT control `0x4000` with Persistence
`1` on this bench tag. The M100 returned `E6/00`, and QT Read remained `0x4000`
before and after. This confirms that the same tag, password, selection, and M100 QT
write path can produce success with Persistence `1`; by itself it does not test a
permanent profile change.

With explicit bench authorization, a persistent private write (`Persistence=1`,
`control=0x0000`) was then tested on this current credential. The module replied
`E6/00`; QT Read returned `0x0000` with private EPC `31313130323139323938382D`.
Private TID and 62 User bytes were read successfully. The first persistent public
restore write (`0x4000`) succeeded. QT Read returned the original public EPC and
`0x4000`, both before and after an acknowledged RF-off boundary. The complete
exchange is in `lib/host_tests/vectors/uhf_current_test_credential_persistent_roundtrip.json`.
The test confirms tag compatibility, the password, and M100 support for persistent
profile changes on this credential. It does not resolve why Persistence `0` loses
its state before the next command.

The live vector confirms private TID in TID-bank words 0–5 and public EPC in
TID-bank words 6–11. Both reads worked with an all-zero access-password field
while private. The earlier EPC-bank address was wrong. Seader checks the stored
public EPC against the scanned tag before returning data to the SAM.

The supplied *Unit RFID-UHF Protocol EN*, sections 2.8, 2.23, and 2.36, defines separate
Read, continuous carrier, and QT commands. `B0 FF` enables a continuous carrier test
mode, but the live readback shows it does not preserve this credential's volatile
QT state across those commands. Persistent switching creates a real interval in
which the tag is private, so the app must warn and verify restoration.

The supplied *MagicRF M100/QM100 Communication Protocol V2.1*, section 4.2, says the
power amplifier opens at the start of a single inventory and closes afterward. Its
section 4.27 defines `1D 00` as no automatic sleep. The later *Unit RFID-UHF Protocol
EN*, sections 2.30 and 2.31, also defines the separate IDLE command. These controls
keep the reader awake; neither promises continuous RF across QT and Read commands.
