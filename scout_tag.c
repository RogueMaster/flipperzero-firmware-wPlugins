#include "scout_tag.h"
#include "scout_iso14443a.h"

#include <stdio.h>
#include <string.h>

uint32_t scout_tag_filters(const ScoutTagTest* test) {
    return scout_rules_reader_filters(test->reader);
}

bool scout_tag_frame_answered(const ScoutTagFrame* frame) {
    return frame->reply == ScoutTagReplyData || frame->reply == ScoutTagReplyError;
}

bool scout_tag_frame_nibble(const ScoutTagFrame* frame) {
    return frame->reply == ScoutTagReplyData && frame->bits == SCOUT_ACK_BITS;
}

bool scout_tag_frame_ack(const ScoutTagFrame* frame) {
    return scout_tag_frame_nibble(frame) && (frame->data[0] & 0x0FU) == SCOUT_ACK;
}

// A NAK that wrote nothing. 5, a failed EEPROM write, may have written part of the page, and
// any other nibble may be a garbled ACK
static bool scout_tag_frame_refused(const ScoutTagFrame* frame) {
    const uint8_t nak = frame->data[0] & 0x0FU;
    return scout_tag_frame_nibble(frame) &&
           (nak == SCOUT_NAK_ARGUMENT || nak == SCOUT_NAK_CRC || nak == SCOUT_NAK_AUTH);
}

// The tag acted on the write: it wrote, or refused the page. NAK 1 never got the frame, NAK 5
// failed the EEPROM write, and any other nibble is garbled
static bool scout_tag_frame_decided(const ScoutTagFrame* frame) {
    const uint8_t nibble = frame->data[0] & 0x0FU;
    return scout_tag_frame_nibble(frame) &&
           (nibble == SCOUT_ACK || nibble == SCOUT_NAK_ARGUMENT || nibble == SCOUT_NAK_AUTH);
}

bool scout_tag_has_version(const ScoutTagFrame* frame) {
    return frame->reply == ScoutTagReplyData && frame->bits == SCOUT_TAG_VERSION_BITS;
}

bool scout_tag_page_zero(const uint8_t* page) {
    static const uint8_t zeros[SCOUT_TAG_PAGE_SIZE] = {0};
    return !memcmp(page, zeros, sizeof(zeros));
}

// Only with read_back
static bool scout_tag_otp_changed(const ScoutTagOtpRun* otp) {
    return memcmp(otp->before, otp->after, SCOUT_TAG_PAGE_SIZE);
}

// Without a read-back, assume it changed unless the write was refused or the page held zeros
bool scout_tag_otp_must_restore(const ScoutTagOtpRun* otp) {
    const ScoutTagOtpVerdict verdict = scout_tag_otp_verdict(otp);
    return verdict == ScoutTagOtpChanged ||
           (verdict == ScoutTagOtpNoReadBack && !scout_tag_frame_refused(&otp->write));
}

ScoutTagRestore scout_tag_otp_restore(const ScoutTagOtpRun* otp) {
    if(!scout_tag_otp_must_restore(otp)) return ScoutTagRestoreNone;
    return otp->restored ? ScoutTagRestoreDone : ScoutTagRestoreFailed;
}

bool scout_tag_unrestored(const ScoutTagTest* test) {
    return scout_tag_otp_restore(&test->otp) == ScoutTagRestoreFailed;
}

// A change is proof whatever else happened. A kept page proves nothing if it held zeros, which
// zeros can't change, or if the tag may never have acted on the write
ScoutTagOtpVerdict scout_tag_otp_verdict(const ScoutTagOtpRun* otp) {
    if(!otp->read) return ScoutTagOtpNotRead;
    if(otp->read_back && scout_tag_otp_changed(otp)) return ScoutTagOtpChanged;
    if(scout_tag_page_zero(otp->before)) return ScoutTagOtpZero;
    if(!otp->read_back) return ScoutTagOtpNoReadBack;
    if(otp->hal_fail || !scout_tag_frame_decided(&otp->write)) return ScoutTagOtpNoAnswer;
    return ScoutTagOtpKept;
}

// The chip, not the tag: never silence. The poller also sets hal_fail, this doesn't rely on it
static bool scout_tag_frame_failed(const ScoutTagFrame* frame) {
    return frame->reply == ScoutTagReplyFail;
}

static void scout_tag_add(ScoutTagScore* score, uint8_t run, bool pass) {
    if(!pass && score->k == score->n) score->first_fail = run;
    if(pass && !score->k) score->first_pass = run;
    score->n++;
    if(pass) score->k++;
}

static ScoutTagScore scout_tag_settle(ScoutTagScore score, uint8_t runs_min) {
    if(score.n < runs_min) {
        score.outcome = ScoutTagUnknown;
    } else if(score.k == score.n) {
        score.outcome = ScoutTagPass;
    } else {
        score.outcome = score.k ? ScoutTagMixed : ScoutTagCaught;
    }
    return score;
}

static bool scout_tag_run_counts(const ScoutTagRun* run) {
    return run->selected && !run->hal_fail && !scout_tag_frame_failed(&run->reply);
}

// A genuine tag ignores these 7-bit frames, selected or halted: any answer gives a clone away
static bool scout_tag_unanswered(const ScoutTagTest* test, const ScoutTagFrame* reply) {
    (void)test;
    return !scout_tag_frame_answered(reply);
}

// Against the tag's UID as it is now: a tag with no version can't pass
static bool scout_tag_vizit_vendor(const ScoutTagTest* test, const ScoutTagFrame* reply) {
    return scout_tag_has_version(reply) &&
           scout_rules_vendor_ok(test->card.uid[0], reply->data[SCOUT_TAG_VERSION_VENDOR]);
}

static ScoutTagScore scout_tag_runs(
    const ScoutTagTest* test,
    const ScoutTagRun* runs,
    bool (*pass)(const ScoutTagTest* test, const ScoutTagFrame* reply)) {
    ScoutTagScore score = {0};
    for(uint8_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        if(!scout_tag_run_counts(&runs[i])) continue;
        scout_tag_add(&score, i, pass(test, &runs[i].reply));
    }
    return scout_tag_settle(score, SCOUT_TAG_RUNS_MIN);
}

// One run: each one writes the tag, and a change is proof on its own
static ScoutTagScore scout_tag_otp(const ScoutTagOtpRun* otp) {
    ScoutTagScore score = {0};
    const ScoutTagOtpVerdict verdict = scout_tag_otp_verdict(otp);
    if(verdict == ScoutTagOtpChanged || verdict == ScoutTagOtpKept) {
        scout_tag_add(&score, 0, verdict == ScoutTagOtpKept);
    }
    return scout_tag_settle(score, 1);
}

static bool scout_tag_silent(const ScoutTagPauseRun* run) {
    return run->atqa && !scout_tag_frame_answered(&run->sak);
}

// The pause must put the tag back to idle, and the reader's next poll must find it again
static ScoutTagScore scout_tag_otp1(const ScoutTagPauseRun* runs) {
    ScoutTagScore score = {0};
    for(uint8_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        const ScoutTagPauseRun* run = &runs[i];
        if(!run->selected || run->hal_fail || scout_tag_frame_failed(&run->sak) ||
           scout_tag_frame_failed(&run->recover_sak)) {
            continue;
        }
        // The reader goes on only with a SAK it can read
        const bool recovered = run->recover_atqa && run->recover_sak.reply == ScoutTagReplyData &&
                               run->recover_sak.bits == 24;
        scout_tag_add(&score, i, scout_tag_silent(run) && recovered);
    }
    return scout_tag_settle(score, SCOUT_TAG_RUNS_MIN);
}

// One "run": caught if the nT came before slot +1 even once, as the reader marks the tag then
static ScoutTagScore scout_tag_otp2(const ScoutTagSweep* nt) {
    ScoutTagScore score = {0};
    if(!scout_tag_sweep_valid(nt)) return scout_tag_settle(score, 1);
    if(scout_tag_slot(nt) < 1 || nt->early) {
        scout_tag_add(&score, 0, false);
    } else if(nt->probed >= SCOUT_TAG_PROBE_RUNS) {
        scout_tag_add(&score, 0, true);
    }
    return scout_tag_settle(score, 1);
}

static ScoutTagSign scout_tag_sign(bool match) {
    return match ? ScoutTagSignMatch : ScoutTagSignDiffers;
}

static bool scout_tag_in_window(const ScoutTagSweep* sweep, uint32_t first, uint32_t last) {
    return sweep->last >= first && sweep->last <= last;
}

static bool scout_tag_nak(const ScoutTagFrame* frame) {
    return scout_tag_frame_nibble(frame) && !scout_tag_frame_ack(frame);
}

ScoutTagMf3 scout_tag_mf3(const ScoutTagTest* test) {
    ScoutTagMf3 mf3 = {0};
    const ScoutTagSweep* nt = &test->nt;
    if(scout_tag_sweep_valid(nt)) {
        mf3.nt =
            scout_tag_sign(scout_tag_in_window(nt, SCOUT_TAG_MF3_NT_FIRST, SCOUT_TAG_MF3_NT_LAST));
    }

    // The clones all NAK 4 the bare READ: no NAK at all differs, as surely as a late one. Cut at
    // the first step, the NAK would come before slot -2: the mask hid it
    const ScoutTagSweep* nak = &test->nak;
    if(!nak->hal_fail && !nak->lost && !(nak->answered && scout_tag_sweep_floor(nak))) {
        const bool nak4 = nak->answered && (nak->control.data[0] & 0x0FU) == SCOUT_NAK_AUTH;
        mf3.read = scout_tag_sign(
            nak4 && scout_tag_in_window(nak, SCOUT_TAG_MF3_NAK_FIRST, SCOUT_TAG_MF3_NAK_LAST));
    }

    for(uint8_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        const ScoutTagRun* run = &test->rats[i];
        // Garbled: the tag answered, but no NAK can be read in it
        if(!scout_tag_run_counts(run) || run->reply.reply == ScoutTagReplyError) continue;
        mf3.rats_runs++;
        if(scout_tag_nak(&run->reply)) mf3.rats_naks++;
    }
    // One NAK is enough, as the reader judges each poll's RATS alone; no NAK takes more runs
    if(mf3.rats_naks) {
        mf3.rats = ScoutTagSignMatch;
    } else if(mf3.rats_runs >= SCOUT_TAG_RUNS_MIN) {
        mf3.rats = ScoutTagSignDiffers;
    }
    return mf3;
}

// One "run": caught on all three signs, passed on any one that differs
static ScoutTagScore scout_tag_mf3_score(const ScoutTagTest* test) {
    const ScoutTagMf3 mf3 = scout_tag_mf3(test);
    const uint8_t signs[] = {mf3.nt, mf3.read, mf3.rats};
    bool differs = false;
    bool unknown = false;
    for(size_t i = 0; i < sizeof(signs) / sizeof(signs[0]); i++) {
        differs |= signs[i] == ScoutTagSignDiffers;
        unknown |= signs[i] == ScoutTagSignUnknown;
    }
    ScoutTagScore score = {0};
    if(scout_tag_mf3_testable(test) && (differs || !unknown)) scout_tag_add(&score, 0, differs);
    return scout_tag_settle(score, 1);
}

bool scout_tag_mf3_testable(const ScoutTagTest* test) {
    return test->card.sak == SCOUT_SAK_MFC_1K;
}

ScoutTagScore scout_tag_score(const ScoutTagTest* test, ScoutFilter filter) {
    switch(filter) {
    case ScoutFilterGen1:
        return scout_tag_runs(test, test->halt_gen1, scout_tag_unanswered);
    case ScoutFilterVersion:
        return scout_tag_runs(test, test->version, scout_tag_vizit_vendor);
    case ScoutFilterOtp:
        return scout_tag_otp(&test->otp);
    case ScoutFilterIlEmu:
        return scout_tag_runs(test, test->emu, scout_tag_unanswered);
    case ScoutFilterIlGen1:
        return scout_tag_runs(test, test->il_gen1, scout_tag_unanswered);
    case ScoutFilterIlOtp1:
        return scout_tag_otp1(test->otp1);
    case ScoutFilterIlOtp2:
        return scout_tag_otp2(&test->nt);
    case ScoutFilterIlMf3:
        return scout_tag_mf3_score(test);
    default:
        return scout_tag_settle((ScoutTagScore){0}, 1);
    }
}

ScoutTagScore scout_tag_sees_pause(const ScoutTagTest* test) {
    ScoutTagScore score = {0};
    for(uint8_t i = 0; i < SCOUT_TAG_RUNS; i++) {
        const ScoutTagPauseRun* run = &test->pause[i];
        if(run->hal_fail || !run->atqa || scout_tag_frame_failed(&run->sak)) continue;
        scout_tag_add(&score, i, scout_tag_silent(run));
    }
    return scout_tag_settle(score, SCOUT_TAG_RUNS_MIN);
}

int32_t scout_tag_slot(const ScoutTagSweep* sweep) {
    // Rounded down, so a step before +0's two is -1
    const int32_t steps = (int32_t)sweep->last - (int32_t)SCOUT_TAG_PLUS0_STEP;
    return steps >= 0 ? steps / 2 : (steps - 1) / 2;
}

bool scout_tag_sweep_valid(const ScoutTagSweep* sweep) {
    return sweep->answered && !sweep->lost && !sweep->hal_fail;
}

bool scout_tag_sweep_open(const ScoutTagSweep* sweep) {
    return sweep->last >= SCOUT_TAG_MASK_LAST;
}

bool scout_tag_sweep_floor(const ScoutTagSweep* sweep) {
    return sweep->last < SCOUT_TAG_MASK_FIRST;
}

void scout_tag_split(const ScoutTagTest* test, uint32_t* passed, uint32_t* caught) {
    *passed = 0;
    *caught = 0;
    const uint32_t filters = scout_tag_filters(test);
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        const ScoutTagScore score = scout_tag_score(test, i);
        if(score.outcome == ScoutTagPass) *passed |= SCOUT_FILTER_BIT(i);
        if(score.outcome == ScoutTagCaught) *caught |= SCOUT_FILTER_BIT(i);
    }
}

// Cut to size, always terminated
static void scout_tag_hex(
    const uint8_t* data,
    size_t count,
    size_t max,
    bool spaced,
    char* out,
    size_t size) {
    if(!size) return;
    out[0] = '\0';
    size_t len = 0;
    for(size_t i = 0; i < count && i < max && len < size; i++) {
        len += (size_t)snprintf(out + len, size - len, spaced && i ? " %02X" : "%02X", data[i]);
    }
}

void scout_tag_frame_format(const ScoutTagFrame* frame, char* out, size_t size) {
    if(frame->reply == ScoutTagReplyNone) {
        snprintf(out, size, "--");
    } else if(frame->reply != ScoutTagReplyData) {
        snprintf(out, size, "err");
    } else if(frame->bits < 8) {
        snprintf(out, size, "%X(%u)", frame->data[0], frame->bits);
    } else {
        scout_tag_hex(frame->data, frame->bits / 8U, sizeof(frame->data), true, out, size);
    }
}

void scout_tag_uid_format(const ScoutTagCard* card, char* out, size_t size) {
    scout_tag_hex(card->uid, card->uid_len, sizeof(card->uid), false, out, size);
}

void scout_tag_page_format(const uint8_t* page, char* out, size_t size) {
    scout_tag_hex(page, SCOUT_TAG_PAGE_SIZE, SCOUT_TAG_PAGE_SIZE, true, out, size);
}
