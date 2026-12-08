#pragma once

#include "il_check_nfc.h"

// The reader's checks, as il_checks.py (PM3, branch hf14a-raw-pause) runs them

#define IL_SEQ_RUNS       (5U)
#define IL_SEQ_PAUSE_RUNS (3U)

typedef struct {
    IlNfcReply reply;
    uint8_t bits;
    uint8_t data[3];
} IlFrame;

typedef struct {
    uint8_t uid[10];
    uint8_t uid_len;
    uint8_t cl1[5]; /**< the answer to 93 20: UID0-3 + BCC, or 88 + UID0-2 + BCC */
} IlCard;

/** REQA, the lone pause, then SELECT CL1 with no anticollision. */
typedef struct {
    bool atqa;
    IlFrame sak;
    uint32_t gap_us; /**< ATQA end to the SELECT, 0 without an ATQA */
} IlProbe;

typedef struct {
    bool selected;
    bool hal_fail;
    IlFrame r50;
    IlFrame r40;
    bool atqa_retry;
    IlProbe probe;
    bool recover_atqa;
    IlFrame recover_sak;
} IlRun;

typedef struct {
    bool hal_fail;
    IlProbe probe;
} IlPauseRun;

typedef enum {
    IlCheck1, /**< silent to 50(7) and 40(7) */
    IlCheck2, /**< silent to the SELECT after the pause */
    IlCheckRecovery, /**< ATQA and SAK again after check 2 */
    IlCheckSeesPause, /**< check 2 on a fresh field, for information */
    IlCheckCount,
} IlCheck;

typedef struct {
    uint8_t k;
    uint8_t n;
    uint8_t first_fail; /**< in runs[], or pauses[] for IlCheckSeesPause; valid when k < n */
} IlScore;

typedef struct {
    IlCard card;
    IlRun runs[IL_SEQ_RUNS];
    IlPauseRun pauses[IL_SEQ_PAUSE_RUNS];
    IlScore score[IlCheckCount];
    uint8_t hal_fails; /**< reader runs voided by an NFC failure */
} IlResult;

typedef struct IlSeq IlSeq;

IlSeq* il_seq_alloc(void);
void il_seq_free(IlSeq* seq);

/** Select the card (up to 5 field cycles) and fill in its UID and CL1. Field off afterwards. */
bool il_seq_discover(IlSeq* seq, IlCard* card);

/** Select, 50(7), 40(7), the probe, then REQA + SELECT CL1 again. A second field cycle if the
 * select fails. */
void il_seq_reader(IlSeq* seq, const IlCard* card, uint32_t pause_cycles, IlRun* run);

/** Fresh field: the probe alone, with REQA tried up to 3 times. */
void il_seq_pause_only(IlSeq* seq, const IlCard* card, uint32_t pause_cycles, IlPauseRun* run);

/** Fill the scores from runs[] and pauses[]. */
void il_result_score(IlResult* result);
const char* il_result_verdict(const IlResult* result);

/** "--", "err", "A(4)", "08 B6 DD" */
void il_frame_format(const IlFrame* frame, char* out, size_t size);
