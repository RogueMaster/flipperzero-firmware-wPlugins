#include "il_check_seq.h"

#include <furi.h>
#include <furi_hal.h>
#include <nfc/helpers/iso14443_crc.h>

#define IL_SEQ_CASCADE_MAX  (3U)
#define IL_SEQ_CASCADE_TAG  (0x88U)
#define IL_SEQ_SAK_CASCADE  (0x04U)
#define IL_SEQ_DISCOVER     (5U)
#define IL_SEQ_SELECT_TRIES (2U)
#define IL_SEQ_READER_REQAS (2U) // the reader polls again when the ATQA is missing
#define IL_SEQ_PAUSE_REQAS  (3U)
#define IL_SEQ_OFF_MS       (50U)
// il_checks.py's -t 5, for 50(7)/40(7) and the SELECTs after the pause
#define IL_SEQ_FWT_PROBE_FC (5U * FURI_HAL_NFC_CARRIER_HZ / 1000U)

// 3 + 3 + 4 bytes: every cascade level but the last gives up a byte to the cascade tag
_Static_assert(
    IL_SEQ_CASCADE_MAX * 3 + 1 <= sizeof(((IlCard*)NULL)->uid),
    "uid[] too small for a triple UID");

struct IlSeq {
    BitBuffer* tx;
    BitBuffer* rx;
};

IlSeq* il_seq_alloc(void) {
    IlSeq* seq = malloc(sizeof(IlSeq));
    seq->tx = bit_buffer_alloc(16);
    seq->rx = bit_buffer_alloc(32);
    return seq;
}

void il_seq_free(IlSeq* seq) {
    bit_buffer_free(seq->tx);
    bit_buffer_free(seq->rx);
    free(seq);
}

static void il_seq_keep(IlFrame* frame, IlNfcReply reply, const BitBuffer* rx) {
    frame->reply = reply;
    frame->bits = MIN(bit_buffer_get_size(rx), 255U);
    memset(frame->data, 0, sizeof(frame->data));
    // Only the head: a long reply would trip bit_buffer_write_bytes()'s size check
    const size_t bytes = MIN(bit_buffer_get_size_bytes(rx), sizeof(frame->data));
    memcpy(frame->data, bit_buffer_get_data(rx), bytes);
}

static bool il_seq_reqa(IlSeq* seq) {
    return il_nfc_reqa(seq->rx) == IlNfcReplyData && bit_buffer_get_size(seq->rx) == 16;
}

static IlNfcReply il_seq_select_cln(IlSeq* seq, uint8_t sel, const uint8_t* cln, uint32_t fwt) {
    bit_buffer_reset(seq->tx);
    bit_buffer_append_byte(seq->tx, sel);
    bit_buffer_append_byte(seq->tx, 0x70);
    bit_buffer_append_bytes(seq->tx, cln, 5);
    iso14443_crc_append(Iso14443CrcTypeA, seq->tx);
    return il_nfc_trx(seq->tx, seq->rx, fwt);
}

// Straight to SELECT CL1, with no anticollision, as the reader does after the pause
static void il_seq_select_cl1(IlSeq* seq, const IlCard* card, IlFrame* frame) {
    il_seq_keep(frame, il_seq_select_cln(seq, 0x93, card->cl1, IL_SEQ_FWT_PROBE_FC), seq->rx);
}

// REQA, then anticollision + SELECT for every cascade level
static bool il_seq_select(IlSeq* seq, IlCard* card) {
    memset(card, 0, sizeof(IlCard));
    if(!il_seq_reqa(seq)) return false;

    for(size_t level = 0; level < IL_SEQ_CASCADE_MAX; level++) {
        const uint8_t sel = 0x93 + 2 * level;
        uint8_t cln[5];

        bit_buffer_reset(seq->tx);
        bit_buffer_append_byte(seq->tx, sel);
        bit_buffer_append_byte(seq->tx, 0x20);
        if(il_nfc_trx(seq->tx, seq->rx, IL_NFC_FWT_FC) != IlNfcReplyData) return false;
        if(bit_buffer_get_size(seq->rx) != 40) return false;
        bit_buffer_write_bytes(seq->rx, cln, sizeof(cln));
        if((cln[0] ^ cln[1] ^ cln[2] ^ cln[3]) != cln[4]) return false;

        if(il_seq_select_cln(seq, sel, cln, IL_NFC_FWT_FC) != IlNfcReplyData) return false;
        // REQA left no_crc_rx set, so the SAK arrives with its CRC
        if(bit_buffer_get_size(seq->rx) != 24) return false;
        if(!iso14443_crc_check(Iso14443CrcTypeA, seq->rx)) return false;

        const bool cascade = bit_buffer_get_byte(seq->rx, 0) & IL_SEQ_SAK_CASCADE;
        if(cascade && cln[0] != IL_SEQ_CASCADE_TAG) return false; // not ISO 14443-3
        const size_t skip = cascade ? 1 : 0;
        memcpy(&card->uid[card->uid_len], &cln[skip], 4 - skip);
        card->uid_len += 4 - skip;
        if(level == 0) memcpy(card->cl1, cln, sizeof(cln));
        if(!cascade) return true;
    }
    return false;
}

bool il_seq_discover(IlSeq* seq, IlCard* card) {
    bool found = false;
    for(size_t i = 0; i < IL_SEQ_DISCOVER && !found; i++) {
        if(!il_nfc_field_on()) break;
        found = il_seq_select(seq, card);
        il_nfc_field_off(IL_SEQ_OFF_MS);
        il_nfc_trace_dump("discover");
    }
    return found;
}

static void il_seq_short(IlSeq* seq, uint8_t cmd, IlFrame* frame) {
    bit_buffer_set_size(seq->tx, 7);
    bit_buffer_set_byte(seq->tx, 0, cmd);
    il_seq_keep(frame, il_nfc_trx(seq->tx, seq->rx, IL_SEQ_FWT_PROBE_FC), seq->rx);
}

// REQA until an ATQA, the lone pause, then SELECT CL1. Returns the REQAs sent
static size_t il_seq_probe(
    IlSeq* seq,
    const IlCard* card,
    uint32_t pause_cycles,
    size_t reqas,
    IlProbe* probe) {
    size_t sent = 0;
    while(sent < reqas && !probe->atqa) {
        probe->atqa = il_seq_reqa(seq);
        sent++;
    }
    il_nfc_pause(pause_cycles);
    il_seq_select_cl1(seq, card, &probe->sak);
    probe->gap_us = probe->atqa ?
                        il_nfc_rx_to_tx_cycles() / furi_hal_cortex_instructions_per_microsecond() :
                        0;
    return sent;
}

void il_seq_reader(IlSeq* seq, const IlCard* card, uint32_t pause_cycles, IlRun* run) {
    // A slow emulator may need a second field cycle to be selected
    for(size_t i = 0; i < IL_SEQ_SELECT_TRIES; i++) {
        memset(run, 0, sizeof(IlRun));
        if(il_nfc_field_on()) {
            IlCard now;
            run->selected = il_seq_select(seq, &now) &&
                            !memcmp(now.cl1, card->cl1, sizeof(now.cl1));
            if(run->selected) {
                il_seq_short(seq, 0x50, &run->r50);
                il_seq_short(seq, 0x40, &run->r40);
                run->atqa_retry =
                    il_seq_probe(seq, card, pause_cycles, IL_SEQ_READER_REQAS, &run->probe) > 1;
                run->recover_atqa = il_seq_reqa(seq);
                il_seq_select_cl1(seq, card, &run->recover_sak);
            }
            il_nfc_field_off(IL_SEQ_OFF_MS);
        }
        run->hal_fail = il_nfc_failed();
        il_nfc_trace_dump("reader sequence");
        if(run->selected) break;
    }
}

void il_seq_pause_only(IlSeq* seq, const IlCard* card, uint32_t pause_cycles, IlPauseRun* run) {
    memset(run, 0, sizeof(IlPauseRun));
    if(il_nfc_field_on()) {
        il_seq_probe(seq, card, pause_cycles, IL_SEQ_PAUSE_REQAS, &run->probe);
        il_nfc_field_off(IL_SEQ_OFF_MS);
    }
    run->hal_fail = il_nfc_failed();
    il_nfc_trace_dump("pause only");
}

static bool il_frame_answered(const IlFrame* frame) {
    return frame->reply == IlNfcReplyData || frame->reply == IlNfcReplyError;
}

static bool il_probe_silent(const IlProbe* probe) {
    return probe->atqa && !il_frame_answered(&probe->sak);
}

static void il_score_add(IlScore* score, uint8_t run, bool pass) {
    if(!pass && score->k == score->n) score->first_fail = run;
    score->n++;
    if(pass) score->k++;
}

void il_result_score(IlResult* result) {
    memset(result->score, 0, sizeof(result->score));
    result->hal_fails = 0;
    for(uint8_t i = 0; i < IL_SEQ_RUNS; i++) {
        const IlRun* run = &result->runs[i];
        if(run->hal_fail) result->hal_fails++;
        if(!run->selected || run->hal_fail) continue;
        il_score_add(
            &result->score[IlCheck1],
            i,
            !il_frame_answered(&run->r50) && !il_frame_answered(&run->r40));
        const bool silent = il_probe_silent(&run->probe);
        il_score_add(&result->score[IlCheck2], i, silent);
        if(silent) {
            il_score_add(
                &result->score[IlCheckRecovery],
                i,
                run->recover_atqa && il_frame_answered(&run->recover_sak));
        }
    }
    for(uint8_t i = 0; i < IL_SEQ_PAUSE_RUNS; i++) {
        const IlPauseRun* run = &result->pauses[i];
        if(run->hal_fail || !run->probe.atqa) continue;
        il_score_add(&result->score[IlCheckSeesPause], i, il_probe_silent(&run->probe));
    }
}

// predicted() of il_checks.py, where "Mixed" is its warning sign, plus a short run count
const char* il_result_verdict(const IlResult* result) {
    const IlScore* c1 = &result->score[IlCheck1];
    const IlScore* c2 = &result->score[IlCheck2];
    const IlScore* rec = &result->score[IlCheckRecovery];
    if(c1->n == 0) return result->hal_fails ? "NFC error" : "No select";
    if(c1->k < c1->n) return c1->k ? "Mixed: check 1" : "Clone: check 1";
    if(c2->k < c2->n) return c2->k ? "Mixed: check 2" : "Clone: check 2";
    if(rec->k < rec->n) return "Recovery failed";
    if(c1->n < IL_SEQ_RUNS) return "Too few runs";
    return "Original-like";
}

void il_frame_format(const IlFrame* frame, char* out, size_t size) {
    if(frame->reply == IlNfcReplyNone) {
        snprintf(out, size, "--");
    } else if(frame->reply != IlNfcReplyData) {
        snprintf(out, size, "err");
    } else if(frame->bits < 8) {
        snprintf(out, size, "%X(%u)", frame->data[0], frame->bits);
    } else {
        size_t len = 0;
        for(size_t i = 0; i < MIN(frame->bits / 8U, sizeof(frame->data)) && len < size; i++) {
            len += snprintf(out + len, size - len, i ? " %02X" : "%02X", frame->data[i]);
        }
    }
}
