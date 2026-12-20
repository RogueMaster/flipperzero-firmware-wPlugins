# Recoverable Monza 4QT reads

## Implementation status

The host model (`tools/test_monza_recovery_model.py`) exercises 16 states,
including lost replies, three failed public writes, removal, cancellation,
private-start recovery, and relock-only retry. The live bench capture in
`lib/host_tests/vectors/uhf_current_test_credential_private_map.json` proves
that private TID bank words 6–11 hold the public EPC and are readable with an
all-zero access-password field. The capture ends with authenticated public QT
readback and RF off. The plugin now uses persistent QT writes, exact EPC
selection, fresh SAM authorization, bounded relock, and an explicit Retry
relock menu action. Host tests and the Flipper build pass. The new app path
still needs an end-to-end device read before reliability can be claimed.

## Product behavior

Read UHF tells the user: **Keep the tag in the field until Seader says it is
relocked.** The private profile is written persistently because the attached
M100 stops powering the tag between operations. Seader reads and restores the
public profile immediately. A power loss, app crash, or removed tag can leave
the tag private. If restoration is unconfirmed, Seader says so plainly and
offers **Retry relock**; another Read UHF visit detects the private starting
state and can restore it. A completed private read still goes to the SAM if
relocking fails. Seader shows the credential and warns that the tag may remain
private; the user chooses whether to retry relocking.

The manufacturer [MonzaQT example](https://github.com/m5stack/M5Unit-RFID/blob/main/examples/UnitUnified/UHF/MonzaQT/main/MonzaQT.cpp)
uses persistent QT writes for this reader because RF stops between operations.
Our bench tag's persistent private/public round trip succeeded. The volatile
write was acknowledged but did not survive the next command; see
`UHF_QT_POWER.md` and its raw vectors. This plan applies to Monza 4QT; Higgs
credential handling remains a separate path.

## One state machine for both starting profiles

1. **Prepare before changing the tag.** Confirm the HID SAM and its Monza 4QT
   configuration, configure the US radio, scan for exactly one supported tag,
   and reserve the fixed read buffers. Reject multiple supported tags. Show
   the keep-in-field notice before a persistent QT write.
2. **Identify the starting profile and derivation ID.** Select the candidate
   and read its base TID. If the extended TID is unavailable, treat it as a
   public candidate and construct the SAM CSN from base TID plus public EPC.
   If the extended TID is present, treat it as a private candidate and read
   the stored public EPC from **TID bank words 6–11**. Construct the same CSN
   from base TID plus that public EPC. Retry RF failures; never classify a
   single failed read as proof of public mode. The current hard-coded
   `seader_uhf_build_sam_csn_from_public_tid` prefix must be removed.
3. **Ask the SAM.** Send `cardDetected` with the state-independent CSN. Use
   only the access password returned by the authorized SAM. If it is absent
   or the QT read fails, do not change the tag. A private tag then receives
   a clear “Cannot relock without authorized SAM” result.
4. **Record the current QT control.** Read it with the SAM password and check
   that QT_MEM agrees with the observed profile. Preserve QT_SR and all
   supported control bits when changing only QT_MEM. If the tag is already
   private, skip the private write.
5. **Public-start read.** Select the exact tag, send QT Write with
   Persistence `1` and QT_MEM `0`, and require the expected tag identity in
   the `E6` response. If that response is missing, assume the write may have
   succeeded and enter recovery. Re-inventory because the tag's EPC changes,
   select the sole private candidate, and confirm its TID and QT control
   before reading.
6. **Read the private data.** Read only the TID and User bytes required by
   the SAM, into preallocated buffers. Keep the private interval short. Finish
   the bounded relock attempt before showing the credential result.
7. **Restore in a `finally` path.** Send QT Write with Persistence `1`,
   QT_MEM `1`, and the original QT_SR bit. Verify by inventory, authenticated
   QT Read, expected public EPC, and public TID view. An `E6/00` alone is not
   verification. If the reply is lost, check the actual state before retrying.
   If still private, reselect using the private identity and retry at most
   three times per visit. Stop writing once public is confirmed. Turn RF off after
   verification or after the bounded recovery attempt.

The public EPC is stored in Monza 4QT's **private-map TID bank**, not the EPC
bank. The current `seader_uhf_peek_read_tid` check of EPC-bank words 6–11
must be corrected. The [Monza 4 datasheet, Table 21](https://www.rfidlabel.com/wp-content/uploads/2025/03/IMPINJ-MONZA-4-tag-chip-datasheet.pdf#page=26)
is the address authority; the private-start bench vector must confirm access
and bytes before the product path uses it.

## Failure and user experience

- **Confirmed public:** show the read result and “Tag relocked.” Clear the
  recovery flag only after all identity and QT checks pass.
- **Unconfirmed public:** if private data was read, deliver it to the SAM and
  show the processed credential with “Tag may be private. Keep it in the field.”
  Offer Relock, but leave the choice to the user. If the tag was removed, the
  user can return that same tag and retry. Do not say “Remove tag from field.”
- **Private at the next visit:** derive the same CSN, get a fresh password from
  the SAM, read if requested, and restore public. Offer a relock-only action
  so recovery does not require another private-data read. Confirm how to end
  the SAM conversation after `SetAccessPassword` without fulfilling a private
  data request; do not cache the password for this action.
- **Cancellation or shutdown:** stop scanning, but do not skip the bounded
  restore path once a persistent private write might have happened. The next
  launch must detect a private tag without relying on RAM state or a stored
  password.

The user notice is essential, but it cannot guarantee restoration if the tag
leaves the field or the Flipper loses power. The app must distinguish
**confirmed public**, **confirmed private**, and **unknown** in both its UI and
its result API.

## Test-driven implementation order

1. Add Munit vectors for public and private Monza memory maps and a generic
   CSN builder. Include a public EPC that does **not** share the bench tag's
   fixed prefix or serial bytes. Prove both profiles produce the same CSN.
2. Extract the QT transaction into host-testable business logic with mocked
   reader and SAM operations. Cover public-start success, private-start
   success, missing `E6` after a successful write, failed private read,
   missing relock reply, tag removal, wrong password, multiple tags, QT_SR=1,
   cancellation, and a second visit after interruption.
   Add Munit cases for the reader configuration save decision and readback.
3. Update the plugin and SAM bridge so all exits attempt restoration and
   completed private data is released even if restoration fails. Replace the
   current volatile `seader_uhf_build_qt_peek_command` and RF-off-only restore.
4. Add the warning, recovery, and relock-only UI states. The current
   `seader_worker.c` text “Remove tag from field” must change, and a failed
   restore must never look like an ordinary read failure.
5. On the authorized bench tag, capture vectors for both starting profiles,
   lost write/restore replies, removed-and-returned tag, and restart recovery.
   Confirm public QT control and public EPC after every test. Then exercise
   cancel and power-loss recovery before calling the product read reliable.

## Reader settings

Apply the chosen US region, hopping, power, Query, demodulator, Select mode,
and idle controls before inventory. Save nonvolatile reader configuration
with `09 01` only when a saved value changes, with a neutral Select mask in
place; never use `09 00`, which the SDK defines as erase. `09 01` and `0A`
worked on the attached M100, but `0A` demonstrably replayed region and power
without restoring a changed demodulator value. Therefore Seader must set and
verify transient settings on each visit even after saving. Do not write NV
on every read. Prove persistence across a controlled power cycle before
claiming that any additional setting is saved. Leave `F5` out of the product
profile until its effect on QT access is understood.
