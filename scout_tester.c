#include "scout_tester.h"
#include "scout_poller.h"
#include "scout_iso14443a.h"

#include <furi.h>
#include <furi_hal.h>
#include <nfc/helpers/iso14443_crc.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>

#define TAG "ScoutTester"

#define SCOUT_TESTER_CASCADE_MAX   (3U)
#define SCOUT_TESTER_CASCADE_TAG   (0x88U)
#define SCOUT_TESTER_SAK_CASCADE   (0x04U)
#define SCOUT_TESTER_SELECT_TRIES  (2U) // a slow emulator may need a second field cycle
#define SCOUT_TESTER_READER_REQAS  (2U) // the reader polls again when the ATQA is missing
#define SCOUT_TESTER_PAUSE_REQAS   (3U)
#define SCOUT_TESTER_OFF_MS        (50U)
#define SCOUT_TESTER_SWEEP_OFF_MS  (10U)
#define SCOUT_TESTER_WAIT_MS       (200U)
#define SCOUT_TESTER_FAILS_MAX     (3U)
// A step goes by the majority: a reply near the mask's edge comes whole only some of the time
#define SCOUT_TESTER_SWEEP_VOTES   (3U)
// Runs a step may take: one that finds no tag to time is tried again
#define SCOUT_TESTER_SWEEP_TRIES   (8U)
// Steps in a row with the reply cut: the sweep is past it for good, not on a stray miss
#define SCOUT_TESTER_SWEEP_MISSES  (2U)
#define SCOUT_TESTER_NT_BITS       (MF_CLASSIC_NT_SIZE * 8U)
// 5 ms, as the PM3 script Iron Logic's runs come from waits: 7-bit frames and the SELECTs after
// the pause, Vizit's 40(7) too
#define SCOUT_TESTER_FWT_LONG_FC   (5U * FURI_HAL_NFC_CARRIER_HZ / 1000U)
// An Ultralight takes 4.1 ms to write a page: room for a slower clone
#define SCOUT_TESTER_FWT_WRITE_FC  (10U * FURI_HAL_NFC_CARRIER_HZ / 1000U)
// About 5 s, field cycles and SCOUT_TESTER_WAIT_MS included: for a tag moved mid-test to come back
#define SCOUT_TESTER_RESTORE_TRIES (15U)

// 3 + 3 + 4 bytes: every cascade level but the last gives up a byte to the cascade tag
_Static_assert(
    SCOUT_TESTER_CASCADE_MAX * 3 + 1 <= SCOUT_TAG_UID_MAX,
    "uid[] too small for a triple UID");
_Static_assert(SCOUT_TAG_PAGE_SIZE == MF_ULTRALIGHT_PAGE_SIZE, "a page is an Ultralight page");
_Static_assert(
    SCOUT_TAG_VERSION_BITS == (sizeof(MfUltralightVersion) + ISO14443_CRC_SIZE) * 8,
    "GET_VERSION's answer");
_Static_assert(
    SCOUT_TAG_VERSION_VENDOR == offsetof(MfUltralightVersion, vendor_id),
    "the version's vendor byte");
_Static_assert(SCOUT_ACK == MF_ULTRALIGHT_CMD_ACK, "one ACK");
_Static_assert(SCOUT_NAK_ARGUMENT == MF_ULTRALIGHT_CMD_NACK, "NAK 0");
// Ultralight names no NAK 1: Classic's is the same parity or CRC error
_Static_assert(SCOUT_NAK_CRC == MF_CLASSIC_CMD_NACK_TRANSFER_CRC_ERROR, "NAK 1");
_Static_assert(SCOUT_NAK_AUTH == MF_ULTRALIGHT_CMD_AUTH_NAK, "NAK 4");

typedef enum {
    ScoutTesterHeard,
    ScoutTesterCut, /**< The masked reply didn't come whole. A NAK: none came, or another frame. */
    ScoutTesterLost, /**< No tag to time, or NFC failed: the run doesn't count. */
} ScoutTesterTimed;

/** The reply a sweep times. */
typedef enum {
    ScoutTesterTimeSak, /**< ISO sets it at +0 for every tag. */
    ScoutTesterTimeNt, /**< To AUTH. */
    ScoutTesterTimeNak, /**< To READ with no AUTH: the app's keyless stand-in for MF3's READ. */
} ScoutTesterTime;

struct ScoutTester {
    FuriThread* thread;
    FuriMutex* mutex;
    BitBuffer* tx;
    BitBuffer* rx;
    ScoutTagTest* test;
    uint32_t pause_cycles;
    volatile bool stop;
    ScoutTesterState state;
    uint32_t tested;
};

static void scout_tester_set(ScoutTester* tester, ScoutTesterState state) {
    furi_mutex_acquire(tester->mutex, FuriWaitForever);
    tester->state = state;
    furi_mutex_release(tester->mutex);
}

static void scout_tester_keep(ScoutTagFrame* frame, ScoutTagReply reply, const BitBuffer* rx) {
    frame->reply = reply;
    frame->bits = MIN(bit_buffer_get_size(rx), 255U);
    memset(frame->data, 0, sizeof(frame->data));
    // memcpy: bit_buffer_write_bytes() furi_checks that the whole reply fits
    const size_t bytes = MIN(bit_buffer_get_size_bytes(rx), sizeof(frame->data));
    memcpy(frame->data, bit_buffer_get_data(rx), bytes);
}

static bool scout_tester_reqa(ScoutTester* tester) {
    return scout_poller_reqa(tester->rx) == ScoutTagReplyData &&
           bit_buffer_get_size(tester->rx) == 16;
}

static ScoutTagReply
    scout_tester_select_cln(ScoutTester* tester, uint8_t sel, const uint8_t* cln, uint32_t fwt) {
    bit_buffer_reset(tester->tx);
    bit_buffer_append_byte(tester->tx, sel);
    bit_buffer_append_byte(tester->tx, 0x70);
    bit_buffer_append_bytes(tester->tx, cln, 5);
    iso14443_crc_append(Iso14443CrcTypeA, tester->tx);
    return scout_poller_trx(tester->tx, tester->rx, fwt);
}

// REQA, then anticollision + SELECT per cascade level. A mask, in steps, goes on the last SELECT;
// cut, if given, says the select failed there: the tag had just answered the anticollision
static bool scout_tester_select(ScoutTester* tester, ScoutTagCard* card, uint8_t mask, bool* cut) {
    memset(card, 0, sizeof(ScoutTagCard));
    const size_t mask_level =
        tester->test->card.uid_len > 4 ? (tester->test->card.uid_len - 4U) / 3U : 0;
    if(!scout_tester_reqa(tester)) return false;

    for(size_t level = 0; level < SCOUT_TESTER_CASCADE_MAX; level++) {
        const uint8_t sel = 0x93 + 2 * level;
        uint8_t cln[5];

        bit_buffer_reset(tester->tx);
        bit_buffer_append_byte(tester->tx, sel);
        bit_buffer_append_byte(tester->tx, 0x20);
        if(scout_poller_trx(tester->tx, tester->rx, SCOUT_POLLER_FWT_FC) != ScoutTagReplyData) {
            return false;
        }
        if(bit_buffer_get_size(tester->rx) != 40) return false;
        bit_buffer_write_bytes(tester->rx, cln, sizeof(cln));
        if((cln[0] ^ cln[1] ^ cln[2] ^ cln[3]) != cln[4]) return false;
        // Before the SELECT: a sweep that cuts the SAK still knows which tag it timed
        if(level == 0) memcpy(card->cl1, cln, sizeof(cln));

        // By the known UID's size: a single-size UID may start with 88 too
        const bool masked = mask && level == mask_level;
        if(masked) scout_poller_mask(mask);
        const ScoutTagReply reply = scout_tester_select_cln(tester, sel, cln, SCOUT_POLLER_FWT_FC);
        // REQA left no_crc_rx set, so the SAK arrives with its CRC
        if(reply != ScoutTagReplyData || bit_buffer_get_size(tester->rx) != 24 ||
           !iso14443_crc_check(Iso14443CrcTypeA, tester->rx)) {
            if(cut) {
                *cut = masked && (reply == ScoutTagReplyData || reply == ScoutTagReplyError);
            }
            return false;
        }

        const bool cascade = bit_buffer_get_byte(tester->rx, 0) & SCOUT_TESTER_SAK_CASCADE;
        if(cascade && cln[0] != SCOUT_TESTER_CASCADE_TAG) return false; // not ISO 14443-3
        const size_t skip = cascade ? 1 : 0;
        memcpy(&card->uid[card->uid_len], &cln[skip], 4 - skip);
        card->uid_len += 4 - skip;
        if(!cascade) {
            card->sak = bit_buffer_get_byte(tester->rx, 0);
            return true;
        }
    }
    return false;
}

// The tag found at the start, not another one moved in. The whole UID: tags from one batch may
// share CL1, and the OTP check writes
static bool scout_tester_reselect(ScoutTester* tester) {
    const ScoutTagCard* card = &tester->test->card;
    ScoutTagCard now;
    return scout_tester_select(tester, &now, 0, NULL) && now.uid_len == card->uid_len &&
           !memcmp(now.uid, card->uid, now.uid_len);
}

static void scout_tester_short_frame(ScoutTester* tester, uint8_t cmd, ScoutTagFrame* frame) {
    bit_buffer_set_size(tester->tx, 7);
    bit_buffer_set_byte(tester->tx, 0, cmd);
    scout_tester_keep(
        frame, scout_poller_trx(tester->tx, tester->rx, SCOUT_TESTER_FWT_LONG_FC), tester->rx);
}

static ScoutTagReply
    scout_tester_trx_crc(ScoutTester* tester, const uint8_t* bytes, size_t len, uint32_t fwt) {
    bit_buffer_copy_bytes(tester->tx, bytes, len);
    iso14443_crc_append(Iso14443CrcTypeA, tester->tx);
    return scout_poller_trx(tester->tx, tester->rx, fwt);
}

// What a run sends to the selected tag; it keeps the reply that scores it
typedef void (*ScoutTesterSend)(ScoutTester* tester, ScoutTagRun* run);

// Iron Logic, right after the select: HALT's first byte alone
static void scout_tester_send_emu(ScoutTester* tester, ScoutTagRun* run) {
    scout_tester_short_frame(tester, MF_CLASSIC_CMD_HALT_MSB, &run->reply);
}

// Then 40(7), as the reader sends it: Zero answers it only after the 50
static void scout_tester_send_il_gen1(ScoutTester* tester, ScoutTagRun* run) {
    scout_tester_send_emu(tester, run);
    scout_tester_short_frame(tester, SCOUT_CMD_GEN1, &run->reply);
}

// MF3's RATS, right after the select: the clones it rejects all NAK it, and a silent tag passes
static void scout_tester_send_rats(ScoutTester* tester, ScoutTagRun* run) {
    static const uint8_t rats[] = {SCOUT_CMD_RATS, SCOUT_RATS_PARAM};
    ScoutTagReply reply =
        scout_tester_trx_crc(tester, rats, sizeof(rats), SCOUT_TESTER_FWT_LONG_FC);
    // Neither a NAK nor a whole frame: no answer can be read in it
    if(reply == ScoutTagReplyData && bit_buffer_get_size(tester->rx) != SCOUT_ACK_BITS &&
       !iso14443_crc_check(Iso14443CrcTypeA, tester->rx)) {
        reply = ScoutTagReplyError;
    }
    scout_tester_keep(&run->reply, reply, tester->rx);
}

// Vizit, as its reader's trace shows: HALT, then 40(7) to the halted tag
static void scout_tester_send_halt_gen1(ScoutTester* tester, ScoutTagRun* run) {
    static const uint8_t halt[] = {MF_CLASSIC_CMD_HALT_MSB, MF_CLASSIC_CMD_HALT_LSB};
    scout_tester_trx_crc(tester, halt, sizeof(halt), SCOUT_POLLER_FWT_FC); // no answer to HALT
    scout_tester_short_frame(tester, SCOUT_CMD_GEN1, &run->reply);
}

static void scout_tester_send_version(ScoutTester* tester, ScoutTagRun* run) {
    static const uint8_t get_version[] = {MF_ULTRALIGHT_CMD_GET_VERSION};
    ScoutTagReply reply =
        scout_tester_trx_crc(tester, get_version, sizeof(get_version), SCOUT_POLLER_FWT_FC);
    // A version with a bad CRC can't be read
    if(reply == ScoutTagReplyData && bit_buffer_get_size(tester->rx) == SCOUT_TAG_VERSION_BITS &&
       !iso14443_crc_check(Iso14443CrcTypeA, tester->rx)) {
        reply = ScoutTagReplyError;
    }
    scout_tester_keep(&run->reply, reply, tester->rx);
    // No version counts only from a tag still there. A tag still selected takes the first REQA as
    // a command it didn't expect and goes idle without a word; the second REQA finds it
    if(reply == ScoutTagReplyNone || reply == ScoutTagReplyError) {
        run->selected = scout_tester_reqa(tester) || scout_tester_reqa(tester);
    }
}

// One run on a fresh field: select the tag found at the start, then send
static void scout_tester_run_once(ScoutTester* tester, ScoutTesterSend send, ScoutTagRun* run) {
    for(size_t i = 0; i < SCOUT_TESTER_SELECT_TRIES; i++) {
        memset(run, 0, sizeof(ScoutTagRun));
        if(scout_poller_field_on()) {
            run->selected = scout_tester_reselect(tester);
            if(run->selected) send(tester, run);
            scout_poller_field_off(SCOUT_TESTER_OFF_MS);
        }
        run->hal_fail = scout_poller_failed();
        if(run->selected) break;
    }
}

static void scout_tester_runs(ScoutTester* tester, ScoutTesterSend send, ScoutTagRun* runs) {
    for(size_t i = 0; i < SCOUT_TAG_RUNS && !tester->stop; i++) {
        scout_tester_run_once(tester, send, &runs[i]);
    }
}

// READ returns 4 pages and the CRC: the first is the one asked for
static bool scout_tester_read_page(ScoutTester* tester, uint8_t* page) {
    static const uint8_t read[] = {MF_ULTRALIGHT_CMD_READ_PAGE, SCOUT_OTP_PAGE};
    if(scout_tester_trx_crc(tester, read, sizeof(read), SCOUT_POLLER_FWT_FC) !=
           ScoutTagReplyData ||
       bit_buffer_get_size_bytes(tester->rx) !=
           sizeof(MfUltralightPageReadCommandData) + ISO14443_CRC_SIZE ||
       !iso14443_crc_check(Iso14443CrcTypeA, tester->rx)) {
        return false;
    }
    memcpy(page, bit_buffer_get_data(tester->rx), SCOUT_TAG_PAGE_SIZE);
    return true;
}

static ScoutTagReply scout_tester_write_page(ScoutTester* tester, const uint8_t* page) {
    uint8_t write[2 + SCOUT_TAG_PAGE_SIZE] = {MF_ULTRALIGHT_CMD_WRITE_PAGE, SCOUT_OTP_PAGE};
    memcpy(&write[2], page, SCOUT_TAG_PAGE_SIZE);
    return scout_tester_trx_crc(tester, write, sizeof(write), SCOUT_TESTER_FWT_WRITE_FC);
}

// On a fresh field: a tag that NAKed went idle, and only what reached its memory reads back
static bool scout_tester_page_again(ScoutTester* tester, uint8_t* page) {
    bool read = false;
    if(scout_poller_field_on()) {
        read = scout_tester_reselect(tester) && scout_tester_read_page(tester, page);
        scout_poller_field_off(SCOUT_TESTER_OFF_MS);
    }
    return read;
}

// The old value back, as the reader writes it, until it reads back. Never stopped: a tag moved
// mid-test may come back in time, and Back waits for it
static void scout_tester_restore(ScoutTester* tester, ScoutTagOtpRun* otp) {
    for(size_t i = 0; i < SCOUT_TESTER_RESTORE_TRIES && !otp->restored; i++) {
        if(i) furi_delay_ms(SCOUT_TESTER_WAIT_MS);
        if(!scout_poller_field_on()) continue;
        const bool selected = scout_tester_reselect(tester);
        if(selected) scout_tester_write_page(tester, otp->before);
        scout_poller_field_off(SCOUT_TESTER_OFF_MS);
        uint8_t now[SCOUT_TAG_PAGE_SIZE];
        otp->restored = selected && scout_tester_page_again(tester, now) &&
                        !memcmp(now, otp->before, sizeof(now));
    }
}

// Vizit's OTP write test: page 3, 00 00 00 00 written to it, page 3 again, then the old value
// back if it changed, or may have. Never stopped halfway: a cut here could leave it zeroed
static void scout_tester_otp(ScoutTester* tester, ScoutTagOtpRun* otp) {
    static const uint8_t zeros[SCOUT_TAG_PAGE_SIZE] = {0};
    // Nothing is written before page 3 came, so a failed read can be tried again
    for(size_t i = 0; i < SCOUT_TESTER_SELECT_TRIES && !otp->read; i++) {
        memset(otp, 0, sizeof(ScoutTagOtpRun));
        if(scout_poller_field_on()) {
            otp->selected = scout_tester_reselect(tester);
            otp->read = otp->selected && scout_tester_read_page(tester, otp->before);
            if(otp->read) {
                scout_tester_keep(&otp->write, scout_tester_write_page(tester, zeros), tester->rx);
            }
            scout_poller_field_off(SCOUT_TESTER_OFF_MS);
        }
        otp->hal_fail = scout_poller_failed();
    }
    // Zeros over zeros can't change: no read-back, no restore
    if(!otp->read || scout_tag_page_zero(otp->before)) return;

    for(size_t i = 0; i < SCOUT_TESTER_SELECT_TRIES && !otp->read_back; i++) {
        otp->read_back = scout_tester_page_again(tester, otp->after);
    }
    if(scout_tag_otp_must_restore(otp)) scout_tester_restore(tester, otp);
}

// REQA until an ATQA, the lone pause, then SELECT CL1 with no anticollision
static void scout_tester_probe(ScoutTester* tester, size_t reqas, ScoutTagPauseRun* run) {
    for(size_t sent = 0; sent < reqas && !run->atqa; sent++) {
        run->atqa = scout_tester_reqa(tester);
    }
    scout_poller_pause(tester->pause_cycles);
    scout_tester_keep(
        &run->sak,
        scout_tester_select_cln(tester, 0x93, tester->test->card.cl1, SCOUT_TESTER_FWT_LONG_FC),
        tester->rx);
}

// The reader's flow: select, 50(7), 40(7), the probe, then its next poll
static void scout_tester_otp1(ScoutTester* tester, ScoutTagPauseRun* run) {
    for(size_t i = 0; i < SCOUT_TESTER_SELECT_TRIES; i++) {
        memset(run, 0, sizeof(ScoutTagPauseRun));
        if(scout_poller_field_on()) {
            run->selected = scout_tester_reselect(tester);
            if(run->selected) {
                ScoutTagRun ignored;
                scout_tester_send_il_gen1(tester, &ignored);
                scout_tester_probe(tester, SCOUT_TESTER_READER_REQAS, run);
                run->recover_atqa = scout_tester_reqa(tester);
                scout_tester_keep(
                    &run->recover_sak,
                    scout_tester_select_cln(
                        tester, 0x93, tester->test->card.cl1, SCOUT_TESTER_FWT_LONG_FC),
                    tester->rx);
            }
            scout_poller_field_off(SCOUT_TESTER_OFF_MS);
        }
        run->hal_fail = scout_poller_failed();
        if(run->selected) break;
    }
}

// A fresh field and the probe alone: does the tag see the pause by itself?
static void scout_tester_pause_only(ScoutTester* tester, ScoutTagPauseRun* run) {
    memset(run, 0, sizeof(ScoutTagPauseRun));
    if(scout_poller_field_on()) {
        scout_tester_probe(tester, SCOUT_TESTER_PAUSE_REQAS, run);
        scout_poller_field_off(SCOUT_TESTER_OFF_MS);
    }
    run->hal_fail = scout_poller_failed();
}

// After the select: AUTH for the nT, or READ with no AUTH for the NAK; keeps the reply if asked
static ScoutTesterTimed scout_tester_masked_reply(
    ScoutTester* tester,
    ScoutTesterTime time,
    uint8_t steps,
    ScoutTagFrame* reply) {
    static const uint8_t auth[] = {MF_CLASSIC_CMD_AUTH_KEY_A, 0x00};
    static const uint8_t read[] = {MF_CLASSIC_CMD_READ_BLOCK, SCOUT_TAG_MF3_BLOCK};
    furi_assert(time != ScoutTesterTimeSak);
    const bool nak = time == ScoutTesterTimeNak;
    if(steps) scout_poller_mask(steps);
    const ScoutTagReply got = scout_tester_trx_crc(
        tester, nak ? read : auth, nak ? sizeof(read) : sizeof(auth), SCOUT_TESTER_FWT_LONG_FC);
    if(reply) scout_tester_keep(reply, got, tester->rx);
    if(got == ScoutTagReplyData &&
       bit_buffer_get_size(tester->rx) == (nak ? SCOUT_ACK_BITS : SCOUT_TESTER_NT_BITS)) {
        return ScoutTesterHeard;
    }
    if(nak) {
        // So short that a mask past its start leaves nothing to hear, as a drop does
        if(got == ScoutTagReplyNone) return ScoutTesterCut;
        // With no mask nothing cuts it: only a whole frame is another answer, the rest is noise
        if(!steps) {
            return got == ScoutTagReplyData && iso14443_crc_check(Iso14443CrcTypeA, tester->rx) ?
                       ScoutTesterCut :
                       ScoutTesterLost;
        }
    }
    // Silence is a missed run for the nT, which no mask hides whole; a broken reply is a cut
    return got == ScoutTagReplyData || got == ScoutTagReplyError ? ScoutTesterCut :
                                                                   ScoutTesterLost;
}

// One field with the mask on the reply timed. A tag gone or swapped is Lost, not Cut: it would
// read as an early reply
static ScoutTesterTimed scout_tester_masked(
    ScoutTester* tester,
    ScoutTesterTime time,
    uint8_t steps,
    bool* hal_fail,
    ScoutTagFrame* reply) {
    if(!scout_poller_field_on()) {
        *hal_fail = true;
        return ScoutTesterLost;
    }
    scout_poller_mask(0);
    ScoutTagCard now;
    ScoutTesterTimed timed = ScoutTesterLost;
    if(time == ScoutTesterTimeSak) {
        bool cut = false;
        if(scout_tester_select(tester, &now, steps, &cut)) {
            timed = ScoutTesterHeard;
        } else if(cut) {
            timed = ScoutTesterCut;
        }
    } else if(scout_tester_select(tester, &now, 0, NULL)) {
        timed = scout_tester_masked_reply(tester, time, steps, reply);
    }
    if(timed != ScoutTesterLost && memcmp(now.cl1, tester->test->card.cl1, sizeof(now.cl1))) {
        timed = ScoutTesterLost;
    }
    scout_poller_field_off(SCOUT_TESTER_SWEEP_OFF_MS);
    if(scout_poller_failed()) {
        *hal_fail = true;
        timed = ScoutTesterLost;
    }
    return timed;
}

// Heard or cut in SCOUT_TESTER_SWEEP_VOTES runs; Lost if the tag kept missing
static ScoutTesterTimed
    scout_tester_step(ScoutTester* tester, ScoutTesterTime time, uint8_t steps, bool* hal_fail) {
    size_t heard = 0;
    size_t cuts = 0;
    for(size_t i = 0; i < SCOUT_TESTER_SWEEP_TRIES && heard < SCOUT_TESTER_SWEEP_VOTES &&
                      cuts < SCOUT_TESTER_SWEEP_VOTES && !tester->stop;
        i++) {
        const ScoutTesterTimed timed = scout_tester_masked(tester, time, steps, hal_fail, NULL);
        if(timed == ScoutTesterHeard) heard++;
        if(timed == ScoutTesterCut) cuts++;
    }
    if(heard == SCOUT_TESTER_SWEEP_VOTES) return ScoutTesterHeard;
    return cuts == SCOUT_TESTER_SWEEP_VOTES ? ScoutTesterCut : ScoutTesterLost;
}

// A drop sounds like a cut, but no mask makes a NAK up: one with the control's code settles the
// step. A mask over a NAK's first bit shifts the rest, 5 comes as 2: another code is a cut, so
// noise can't date the NAK later
static ScoutTesterTimed
    scout_tester_nak_step(ScoutTester* tester, uint8_t steps, bool* hal_fail, uint8_t code) {
    size_t cuts = 0;
    ScoutTagFrame nak = {0};
    for(size_t i = 0;
        i < SCOUT_TESTER_SWEEP_TRIES && cuts < SCOUT_TESTER_SWEEP_VOTES && !tester->stop;
        i++) {
        const ScoutTesterTimed timed =
            scout_tester_masked(tester, ScoutTesterTimeNak, steps, hal_fail, &nak);
        if(timed == ScoutTesterHeard && (nak.data[0] & 0x0FU) == code) return ScoutTesterHeard;
        if(timed != ScoutTesterLost) cuts++;
    }
    return cuts == SCOUT_TESTER_SWEEP_VOTES ? ScoutTesterCut : ScoutTesterLost;
}

// The NAK's code, from runs with no mask that agree: 4 bits carry no parity. No NAK only when no
// run brought one, as a tag that drops a few still NAKs
static ScoutTesterTimed
    scout_tester_nak_control(ScoutTester* tester, bool* hal_fail, ScoutTagFrame* nak) {
    size_t heard = 0;
    size_t none = 0;
    uint8_t code = 0;
    for(size_t i = 0;
        i < SCOUT_TESTER_SWEEP_TRIES && heard < SCOUT_TESTER_SWEEP_VOTES && !tester->stop;
        i++) {
        const ScoutTesterTimed timed =
            scout_tester_masked(tester, ScoutTesterTimeNak, 0, hal_fail, nak);
        if(timed == ScoutTesterHeard) {
            const uint8_t got = nak->data[0] & 0x0FU;
            if(heard++ && got != code) return ScoutTesterLost;
            code = got;
        } else if(timed != ScoutTesterLost) {
            none++;
        }
    }
    if(heard == SCOUT_TESTER_SWEEP_VOTES) return ScoutTesterHeard;
    return none == SCOUT_TESTER_SWEEP_TRIES ? ScoutTesterCut : ScoutTesterLost;
}

// Widen the mask a step at a time: the last step that still hears the reply dates it
static void scout_tester_sweep(ScoutTester* tester, ScoutTesterTime time, ScoutTagSweep* sweep) {
    memset(sweep, 0, sizeof(ScoutTagSweep));
    sweep->last = SCOUT_TAG_MASK_FIRST - 1U;
    bool hal_fail = false;
    const bool nak = time == ScoutTesterTimeNak;
    const ScoutTesterTimed control =
        nak ? scout_tester_nak_control(tester, &hal_fail, &sweep->control) :
              scout_tester_step(tester, time, 0, &hal_fail);
    sweep->answered = control == ScoutTesterHeard;
    sweep->lost = control == ScoutTesterLost;
    const uint8_t code = sweep->control.data[0] & 0x0FU;

    size_t misses = 0;
    for(uint32_t step = SCOUT_TAG_MASK_FIRST;
        sweep->answered && !sweep->lost && step <= SCOUT_TAG_MASK_LAST &&
        misses < SCOUT_TESTER_SWEEP_MISSES && !tester->stop;
        step++) {
        const ScoutTesterTimed timed = nak ? scout_tester_nak_step(tester, step, &hal_fail, code) :
                                             scout_tester_step(tester, time, step, &hal_fail);
        sweep->lost = timed == ScoutTesterLost;
        if(timed == ScoutTesterHeard) sweep->last = step;
        misses = timed == ScoutTesterHeard ? 0 : misses + 1;
    }
    // A tag that stopped NAKing reads as cuts: it must still NAK with no mask
    if(nak && sweep->answered && !sweep->lost && !tester->stop &&
       scout_tester_nak_step(tester, 0, &hal_fail, code) != ScoutTesterHeard) {
        sweep->lost = true;
    }
    sweep->hal_fail = hal_fail;
}

// The sweep dates the usual nT; this catches one that only sometimes comes before slot +1
static void scout_tester_probe_early(ScoutTester* tester, ScoutTagSweep* nt) {
    if(!scout_tag_sweep_valid(nt) || nt->last < SCOUT_TAG_PLUS1_STEP) return;
    bool hal_fail = false;
    size_t tries = 0;
    while(nt->probed < SCOUT_TAG_PROBE_RUNS && !nt->early && !tester->stop &&
          tries++ < SCOUT_TAG_PROBE_RUNS * 2) {
        const ScoutTesterTimed timed =
            scout_tester_masked(tester, ScoutTesterTimeNt, SCOUT_TAG_PLUS1_STEP, &hal_fail, NULL);
        if(timed == ScoutTesterLost) continue;
        nt->probed++;
        nt->early = timed == ScoutTesterCut;
    }
    nt->hal_fail |= hal_fail;
}

// An error when page 3 wasn't restored: the line keeps its old value and the tag's UID
static void scout_tester_log_vizit(const ScoutTagTest* test) {
    const ScoutTagScore gen1 = scout_tag_score(test, ScoutFilterGen1);
    const ScoutTagScore version = scout_tag_score(test, ScoutFilterVersion);
    const ScoutTagOtpRun* otp = &test->otp;
    const ScoutTagRestore restore = scout_tag_otp_restore(otp);
    char uid[SCOUT_TAG_UID_TEXT_MAX];
    char before[SCOUT_TAG_PAGE_TEXT_MAX] = "unread";
    char after[SCOUT_TAG_PAGE_TEXT_MAX] = "unread";
    char write[16];
    scout_tag_uid_format(&test->card, uid, sizeof(uid));
    if(otp->read) scout_tag_page_format(otp->before, before, sizeof(before));
    if(otp->read_back) scout_tag_page_format(otp->after, after, sizeof(after));
    scout_tag_frame_format(&otp->write, write, sizeof(write));
    furi_log_print_format(
        restore == ScoutTagRestoreFailed ? FuriLogLevelError : FuriLogLevelInfo,
        TAG,
        "UID %s: Gen1 %u/%u, VER %u/%u, page 3 %s, write %s, then %s%s",
        uid,
        gen1.k,
        gen1.n,
        version.k,
        version.n,
        before,
        write,
        after,
        restore == ScoutTagRestoreFailed ? ", NOT restored" :
        restore == ScoutTagRestoreDone   ? ", restored" :
                                           "");
}

static const char* scout_tester_sweep_state(const ScoutTagSweep* sweep, const char* none) {
    return sweep->hal_fail ? "NFC failed" : sweep->lost ? "lost" : !sweep->answered ? none : "ok";
}

static void scout_tester_log_iron_logic(const ScoutTagTest* test) {
    const ScoutTagScore emu = scout_tag_score(test, ScoutFilterIlEmu);
    const ScoutTagScore gen1 = scout_tag_score(test, ScoutFilterIlGen1);
    const ScoutTagScore otp1 = scout_tag_score(test, ScoutFilterIlOtp1);
    const ScoutTagScore pause = scout_tag_sees_pause(test);
    const ScoutTagMf3 mf3 = scout_tag_mf3(test);
    char nak[16];
    scout_tag_frame_format(&test->nak.control, nak, sizeof(nak));
    FURI_LOG_I(
        TAG,
        "MF3: RATS NAK %u/%u, READ %s, last step %u (%s), signs nT %u READ %u RATS %u",
        mf3.rats_naks,
        mf3.rats_runs,
        nak,
        test->nak.last,
        scout_tester_sweep_state(&test->nak, "no NAK"),
        mf3.nt,
        mf3.read,
        mf3.rats);
    FURI_LOG_I(
        TAG,
        "EMU %u/%u, Gen1 %u/%u, OTP1 %u/%u, sees pause %u/%u, nT last step %u (%s), early %u "
        "in %u, SAK %u (%s)",
        emu.k,
        emu.n,
        gen1.k,
        gen1.n,
        otp1.k,
        otp1.n,
        pause.k,
        pause.n,
        test->nt.last,
        scout_tester_sweep_state(&test->nt, "no nT"),
        test->nt.early,
        test->nt.probed,
        test->sak.last,
        scout_tester_sweep_state(&test->sak, "no SAK"));
}

// Its runs are in: the screen may read its score
static void scout_tester_tested(ScoutTester* tester, ScoutFilter filter) {
    furi_mutex_acquire(tester->mutex, FuriWaitForever);
    tester->tested |= SCOUT_FILTER_BIT(filter);
    furi_mutex_release(tester->mutex);
}

// Filters in the reader's order
static void scout_tester_run_vizit(ScoutTester* tester) {
    ScoutTagTest* test = tester->test;
    scout_tester_runs(tester, scout_tester_send_halt_gen1, test->halt_gen1);
    scout_tester_tested(tester, ScoutFilterGen1);
    scout_tester_runs(tester, scout_tester_send_version, test->version);
    scout_tester_tested(tester, ScoutFilterVersion);
    if(!tester->stop) {
        scout_tester_otp(tester, &test->otp);
        scout_tester_tested(tester, ScoutFilterOtp);
    }
    // Even when stopped: once page 3 was written, the log keeps its old value
    if(!tester->stop || test->otp.read) scout_tester_log_vizit(test);
}

static void scout_tester_run_iron_logic(ScoutTester* tester) {
    ScoutTagTest* test = tester->test;
    scout_tester_runs(tester, scout_tester_send_emu, test->emu);
    scout_tester_tested(tester, ScoutFilterIlEmu);
    scout_tester_runs(tester, scout_tester_send_il_gen1, test->il_gen1);
    scout_tester_tested(tester, ScoutFilterIlGen1);

    for(size_t i = 0; i < SCOUT_TAG_RUNS && !tester->stop; i++) {
        scout_tester_otp1(tester, &test->otp1[i]);
        scout_tester_pause_only(tester, &test->pause[i]);
    }
    scout_tester_tested(tester, ScoutFilterIlOtp1);

    scout_tester_sweep(tester, ScoutTesterTimeNt, &test->nt);
    scout_tester_probe_early(tester, &test->nt);
    // A stop mid-sweep leaves its last step short
    if(!tester->stop) scout_tester_tested(tester, ScoutFilterIlOtp2);
    // Detail shows the SAK's slot only next to a valid nT
    if(scout_tag_sweep_valid(&test->nt)) {
        scout_tester_sweep(tester, ScoutTesterTimeSak, &test->sak);
    }

    // MF3 also needs the nT's slot, which OTP 2's sweep just dated
    scout_tester_runs(tester, scout_tester_send_rats, test->rats);
    scout_tester_sweep(tester, ScoutTesterTimeNak, &test->nak);
    if(tester->stop) return;
    scout_tester_tested(tester, ScoutFilterIlMf3);
    scout_tester_log_iron_logic(test);
}

static void (*const scout_tester_readers[ScoutReaderCount])(ScoutTester* tester) = {
    [ScoutReaderVizit] = scout_tester_run_vizit,
    [ScoutReaderIronLogic] = scout_tester_run_iron_logic,
};

static void scout_tester_test(ScoutTester* tester) {
    scout_tester_set(tester, ScoutTesterTesting);
    scout_tester_readers[tester->test->reader](tester);
    if(!tester->stop) scout_tester_set(tester, ScoutTesterDone);
}

static int32_t scout_tester_worker(void* context) {
    ScoutTester* tester = context;
    if(!scout_poller_acquire()) {
        scout_tester_set(tester, ScoutTesterBusy);
        return 0;
    }

    bool found = false;
    bool field = true;
    size_t fails = 0;
    while(!found && !tester->stop) {
        field = scout_poller_field_on();
        if(!field) break;
        found = scout_tester_select(tester, &tester->test->card, 0, NULL);
        fails = scout_poller_failed() ? fails + 1 : 0;
        scout_poller_field_off(SCOUT_TESTER_OFF_MS);
        // A stuck chip would otherwise look like no tag forever
        if(fails >= SCOUT_TESTER_FAILS_MAX) {
            field = false;
            break;
        }
        if(!found) furi_delay_ms(SCOUT_TESTER_WAIT_MS);
    }
    if(found) {
        scout_tester_test(tester);
    } else if(!field) {
        scout_tester_set(tester, ScoutTesterError);
    }

    scout_poller_release();
    return 0;
}

ScoutTester* scout_tester_alloc(void) {
    ScoutTester* tester = malloc(sizeof(ScoutTester));
    memset(tester, 0, sizeof(ScoutTester));
    tester->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    tester->tx = bit_buffer_alloc(16);
    tester->rx = bit_buffer_alloc(32);
    // 151 cycles at 64 MHz
    tester->pause_cycles =
        (uint64_t)SCOUT_POLLER_PAUSE_FC * SystemCoreClock / FURI_HAL_NFC_CARRIER_HZ;
    tester->thread = furi_thread_alloc_ex("ScoutTester", 4 * 1024, scout_tester_worker, tester);
    // Keeps the ATQA-to-SELECT gap around the pause short, as the reader keeps it
    furi_thread_set_priority(tester->thread, FuriThreadPriorityHighest);
    return tester;
}

// Between two runs; Vizit's OTP write test and its restore run to the end first
static void scout_tester_stop(ScoutTester* tester) {
    scout_tester_cancel(tester);
    furi_thread_join(tester->thread);
}

void scout_tester_free(ScoutTester* tester) {
    furi_check(tester);
    scout_tester_stop(tester);
    furi_thread_free(tester->thread);
    bit_buffer_free(tester->tx);
    bit_buffer_free(tester->rx);
    furi_mutex_free(tester->mutex);
    free(tester);
}

void scout_tester_start(ScoutTester* tester, ScoutTagTest* test, ScoutReader reader) {
    furi_check(tester);
    furi_check(test);
    furi_check(reader < ScoutReaderCount && scout_tester_readers[reader]);
    scout_tester_stop(tester);
    memset(test, 0, sizeof(ScoutTagTest));
    test->reader = reader;
    tester->test = test;
    tester->stop = false;
    tester->tested = 0;
    scout_tester_set(tester, ScoutTesterWaiting);
    furi_thread_start(tester->thread);
}

void scout_tester_cancel(ScoutTester* tester) {
    furi_check(tester);
    tester->stop = true;
}

bool scout_tester_running(ScoutTester* tester) {
    furi_check(tester);
    return furi_thread_get_state(tester->thread) != FuriThreadStateStopped;
}

ScoutTesterState scout_tester_state(ScoutTester* tester, uint32_t* tested) {
    furi_check(tester);
    furi_mutex_acquire(tester->mutex, FuriWaitForever);
    const ScoutTesterState state = tester->state;
    if(tested) *tested = tester->tested;
    furi_mutex_release(tester->mutex);
    return state;
}
