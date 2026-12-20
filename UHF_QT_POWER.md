# Temporary QT access on the M100

The current bench credential is `E280110500007238000078C6F76308D8`. Its SAM exchange and
module replies are in `lib/host_tests/vectors/uhf_current_test_credential_sam.json`. That is
the only diversified access password added as a test vector.

The SAM accepted card detection and returned a password. The M100 accepted QT Read with
control `0x4000` and acknowledged a QT Write with persistence `0` and control `0x0000`.
The next QT Read reported `0x4000` again. Reads of the six-word private TID, public EPC
in private-map EPC words 6–11, and four user words returned `A3` (memory overrun). The
same result occurred with public-EPC selection, TID selection, with and without an
intermediate select, and with and without the module's `B0 FF` continuous carrier command.
Each experiment finished with an acknowledged RF-off command.

The Monza 4QT datasheet places TID in private-map words 0–5 and public EPC in EPC-bank
words 6–11. The earlier 12-word TID read crossed that boundary; Seader now uses the
correct ranges and checks the public EPC before returning data to the SAM.

The supplied *Unit RFID-UHF Protocol EN*, sections 2.8, 2.23, and 2.36, defines separate
Read, continuous carrier, and QT commands. `B0 FF` enables a continuous carrier test
mode, but the live readback shows it does not preserve this
credential's volatile QT state across those commands. The vendor demo asks operators
to stop continuous inventory before other commands. A reader path that keeps the tag
powered through QT and Read is still needed. Do not substitute a persistent QT write
for a customer credential.
