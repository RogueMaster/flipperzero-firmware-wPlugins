#pragma once

// Test tag: what a tag answered to each filter of the reader picked, and the scores. Pure C,
// like scout_rules: no Flipper headers, so the scores build and run on a PC (see test/).

#include "scout_rules.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Fewer counted runs leave a repeated filter unknown: one run proves little. */
#define SCOUT_TAG_RUNS_MIN (2U)
/** Runs per filter, each on a fresh field. Vizit's OTP runs once; Iron Logic's OTP 2 sweeps. */
#define SCOUT_TAG_RUNS     (3U)

#define SCOUT_TAG_UID_MAX      (10U)
#define SCOUT_TAG_UID_TEXT_MAX (SCOUT_TAG_UID_MAX * 2U + 1U)

/** An Ultralight page. */
#define SCOUT_TAG_PAGE_SIZE      (4U)
#define SCOUT_TAG_PAGE_TEXT_MAX  (SCOUT_TAG_PAGE_SIZE * 3U)
/** GET_VERSION's answer: 8 bytes and the CRC. */
#define SCOUT_TAG_VERSION_BITS   (80U)
/** Its vendor byte, which Vizit checks against UID0: scout_rules_vendor_ok(). */
#define SCOUT_TAG_VERSION_VENDOR (1U)

/** One mask step, in carrier cycles: half a slot. */
#define SCOUT_TAG_MASK_STEP_FC (64U)
/** The last mask step that hears a reply in slot +0 whole; a slot is 128 fc, two steps. On a
 *  Flipper, ATQA and SAK came whole at 15 every time and never at 16. */
#define SCOUT_TAG_PLUS0_STEP   (15U)
/** A reply in slot +1, like an OTP 2.0's UID, comes whole here every time, and never at the next
 *  step. That tag's nT comes whole here only about half the time: it jitters before +1. */
#define SCOUT_TAG_PLUS1_STEP   (SCOUT_TAG_PLUS0_STEP + 2U)
/** Runs at SCOUT_TAG_PLUS1_STEP that must all hear the nT whole for a pass: the reader rejects
 *  a tag the first time its nT comes early. */
#define SCOUT_TAG_PROBE_RUNS   (20U)
/** The sweep: from two slots early to slot +10. */
#define SCOUT_TAG_MASK_FIRST   (SCOUT_TAG_PLUS0_STEP - 4U)
#define SCOUT_TAG_MASK_LAST    (SCOUT_TAG_PLUS0_STEP + 21U)

/** Iron Logic's MF3 rejects a card only when all three match: its nT in SCOUT_TAG_MF3_NT_SLOT,
 *  its READ data in SCOUT_TAG_MF3_READ_SLOT, and a NAK to RATS. Proxmark3 timings of 14 tags
 *  against the reader. */
#define SCOUT_TAG_MF3_NT_SLOT   (6U)
#define SCOUT_TAG_MF3_READ_SLOT (1U)
/** The mask steps each sign is last heard in, two a slot. The nT is last heard a step or two
 *  after a NAK in the same slot (OTP 2.0's n+0 at 16 or 17), and moves a slot between app
 *  launches (the clones' n+6 at 27 and at 29): so the nT window takes in the slots either side. */
#define SCOUT_TAG_MF3_NT_FIRST  (SCOUT_TAG_PLUS0_STEP + 1U + 2U * (SCOUT_TAG_MF3_NT_SLOT - 1U))
#define SCOUT_TAG_MF3_NT_LAST   (SCOUT_TAG_MF3_NT_FIRST + 5U)
#define SCOUT_TAG_MF3_NAK_FIRST (SCOUT_TAG_PLUS0_STEP + 2U * SCOUT_TAG_MF3_READ_SLOT)
#define SCOUT_TAG_MF3_NAK_LAST  (SCOUT_TAG_MF3_NAK_FIRST + 1U)
/** Without a key: a READ with no AUTH, whose NAK 4 comes in the same slot as the READ data on
 *  every tag timed. Block 4: block 0 drew a stray +1 from genuine cards now and then. */
#define SCOUT_TAG_MF3_BLOCK     (4U)
// A last step at the sweep's bound is only a bound: no window may reach it
_Static_assert(
    SCOUT_TAG_MF3_NAK_FIRST > SCOUT_TAG_MASK_FIRST && SCOUT_TAG_MF3_NT_LAST < SCOUT_TAG_MASK_LAST,
    "MF3's windows inside the sweep");

typedef enum {
    ScoutTagReplyNone, /**< Silent until the frame wait ran out. */
    ScoutTagReplyData, /**< A frame, maybe a short one (ACK/NAK). */
    ScoutTagReplyError, /**< It started answering, but no data came out. */
    ScoutTagReplyFail, /**< The NFC chip never reported the end: the run doesn't count. */
} ScoutTagReply;

typedef struct {
    uint8_t reply; /**< ScoutTagReply. */
    uint8_t bits;
    uint8_t data[3]; /**< The first bytes. */
} ScoutTagFrame;

typedef struct {
    uint8_t uid[SCOUT_TAG_UID_MAX];
    uint8_t uid_len;
    uint8_t cl1[5]; /**< The answer to 93 20: UID0-3 + BCC, or 88 + UID0-2 + BCC. */
    uint8_t sak; /**< The last level's. */
} ScoutTagCard;

/** A run counts when the tag was selected and the NFC chip never failed. */
typedef struct {
    /** For GET_VERSION with no version: the tag still answered a REQA. If not, the run is tried
     *  again, then doesn't count. */
    bool selected;
    bool hal_fail;
    ScoutTagFrame reply; /**< To the run's last frame: see ScoutTagTest. */
} ScoutTagRun;

typedef enum {
    ScoutTagRestoreNone, /**< Page 3 kept its value, or nothing was written. */
    ScoutTagRestoreDone, /**< The old value went back and read back the same. */
    ScoutTagRestoreFailed, /**< It changed, or may have, and never read back as the old value. */
} ScoutTagRestore;

/** Vizit's OTP write test, once: page 3, then 00 00 00 00 written to it, then page 3 again on a
 *  fresh field. Fields after read are valid only when read is set. */
typedef struct {
    bool selected;
    bool hal_fail; /**< The read and write's field; a failed read-back is just !read_back. */
    bool read; /**< Page 3 came before the write: only then was anything written. */
    uint8_t before[SCOUT_TAG_PAGE_SIZE];
    ScoutTagFrame write; /**< To the write: a Vizit key, its page 3 locked, NAKs. */
    bool read_back; /**< Page 3 came again. Never tried for a page of zeros. */
    uint8_t after[SCOUT_TAG_PAGE_SIZE];
    /** The old value went back. The restore reads into a buffer of its own and leaves the
     *  fields above as the test left them: scout_tag_otp_restore() decides from them. */
    bool restored;
} ScoutTagOtpRun;

/** How the OTP write test went, in the order it is decided. */
typedef enum {
    ScoutTagOtpNotRead, /**< No page 3 came, so nothing was written: unknown. */
    ScoutTagOtpChanged, /**< Page 3 read back changed: caught, whatever the write got. */
    ScoutTagOtpZero, /**< 00 00 00 00, which zeros can't change: unknown. */
    ScoutTagOtpNoReadBack, /**< Page 3 didn't come again: unknown. */
    ScoutTagOtpNoAnswer, /**< NFC failed, or the write's answer doesn't show the tag acted on
                          *   it (only an ACK, NAK 0 or NAK 4 does): a kept page proves
                          *   nothing. Unknown. */
    ScoutTagOtpKept, /**< The tag acted on the write, and page 3 kept its value: passes. */
} ScoutTagOtpVerdict;

/** REQA, the lone pause, then the blind SELECT; recovery = REQA and SELECT again. */
typedef struct {
    bool selected; /**< The reader's flow selected the tag, then 50(7), 40(7); not in pause[]. */
    bool hal_fail;
    bool atqa;
    ScoutTagFrame sak; /**< To the blind SELECT: a genuine card stays silent. */
    bool recover_atqa;
    ScoutTagFrame recover_sak;
} ScoutTagPauseRun;

/** Last mask step at which a reply was still heard whole, per sweep. */
typedef struct {
    bool hal_fail;
    bool lost; /**< No tag to time, or another one: the slot can't be trusted. */
    bool answered; /**< The reply came whole with no mask: the sweep is valid. */
    uint8_t last; /**< SCOUT_TAG_MASK_FIRST - 1 when the first step already cut it. */
    uint8_t probed; /**< Runs at SCOUT_TAG_PLUS1_STEP, up to the first early one. nT only. */
    bool early; /**< One of them cut the nT: it came before slot +1. */
    /** NAK sweep: the last reply with no mask, whose code MF3 reads. */
    ScoutTagFrame control;
} ScoutTagSweep;

typedef struct {
    uint8_t reader; /**< ScoutReader: whose filters run. */
    ScoutTagCard card;
    // Vizit
    ScoutTagRun halt_gen1[SCOUT_TAG_RUNS]; /**< To 40(7), after a HALT. */
    ScoutTagRun version[SCOUT_TAG_RUNS]; /**< To GET_VERSION. */
    ScoutTagOtpRun otp;
    // Iron Logic
    ScoutTagRun emu[SCOUT_TAG_RUNS]; /**< To 50(7). */
    ScoutTagRun il_gen1[SCOUT_TAG_RUNS]; /**< To 40(7), after 50(7) as the reader sends it. */
    ScoutTagPauseRun otp1[SCOUT_TAG_RUNS];
    ScoutTagPauseRun pause[SCOUT_TAG_RUNS]; /**< A fresh field with no select: info only. */
    ScoutTagSweep nt; /**< nT, the answer to AUTH. */
    ScoutTagSweep sak; /**< The SAK, which ISO sets at +0 for every tag. */
    ScoutTagRun rats[SCOUT_TAG_RUNS]; /**< To RATS, right after the select. */
    ScoutTagSweep nak; /**< The NAK to READ SCOUT_TAG_MF3_BLOCK with no AUTH. */
} ScoutTagTest;

/** One of MF3's three signs, each needed to reject a card. */
typedef enum {
    ScoutTagSignUnknown,
    ScoutTagSignMatch, /**< As the rejected clones answer. */
    ScoutTagSignDiffers, /**< Not so: MF3 lets the card through, whatever the other two say. */
} ScoutTagSign;

typedef struct {
    uint8_t nt; /**< ScoutTagSign: the nT within a slot of SCOUT_TAG_MF3_NT_SLOT. */
    uint8_t read; /**< ScoutTagSign: a NAK 4 in SCOUT_TAG_MF3_READ_SLOT. */
    uint8_t rats; /**< ScoutTagSign: a NAK, in any run. */
    uint8_t rats_naks; /**< Counted runs that NAKed RATS. */
    uint8_t rats_runs; /**< Counted runs. */
} ScoutTagMf3;

typedef enum {
    ScoutTagUnknown, /**< No run counted. */
    ScoutTagPass,
    ScoutTagCaught, /**< Failed every run that counted. */
    ScoutTagMixed, /**< Failed some runs: the reader may let it in only sometimes. */
} ScoutTagOutcome;

typedef struct {
    uint8_t outcome; /**< ScoutTagOutcome. */
    uint8_t k; /**< Runs passed. */
    uint8_t n; /**< Runs that counted. */
    uint8_t first_fail; /**< Run index, valid when k < n. */
    uint8_t first_pass; /**< Run index, valid when k > 0. */
} ScoutTagScore;

/** The filters of test->reader, the ones Test tag runs. */
uint32_t scout_tag_filters(const ScoutTagTest* test);

ScoutTagScore scout_tag_score(const ScoutTagTest* test, ScoutFilter filter);

/** Pause on a fresh field: passed = silent to the SELECT, as a genuine card is. */
ScoutTagScore scout_tag_sees_pause(const ScoutTagTest* test);

/** Answered with no mask by the tag timed, the NFC chip working: its steps can be read. */
bool scout_tag_sweep_valid(const ScoutTagSweep* sweep);

/** The sweep's slot relative to +0: 1 = a slot late. Only for an answered sweep. */
int32_t scout_tag_slot(const ScoutTagSweep* sweep);

/** The first step already cut the reply: its slot or sooner. */
bool scout_tag_sweep_floor(const ScoutTagSweep* sweep);

/** MF3's three signs: Caught when all match, Pass when one differs. */
ScoutTagMf3 scout_tag_mf3(const ScoutTagTest* test);

/** MF3 sends its RATS to SAK 08 cards alone: how it judges another is unknown. */
bool scout_tag_mf3_testable(const ScoutTagTest* test);

/** The tag sent something, even a broken frame. */
bool scout_tag_frame_answered(const ScoutTagFrame* frame);

/** A 4-bit ACK or NAK. */
bool scout_tag_frame_nibble(const ScoutTagFrame* frame);

/** A 4-bit ACK. */
bool scout_tag_frame_ack(const ScoutTagFrame* frame);

/** A whole GET_VERSION answer: its vendor byte is data[SCOUT_TAG_VERSION_VENDOR]. */
bool scout_tag_has_version(const ScoutTagFrame* frame);

/** 00 00 00 00: writing zeros can't change it. */
bool scout_tag_page_zero(const uint8_t* page);

/** Page 3 changed, or may have: the old value must go back. */
bool scout_tag_otp_must_restore(const ScoutTagOtpRun* otp);

/** None unless the old value had to go back: then whether it did. Failed also when a restore
 *  that was due never ran. Read it once the state is Done or the tester's thread ended. */
ScoutTagRestore scout_tag_otp_restore(const ScoutTagOtpRun* otp);

/** Page 3 needs its old value back, and the app couldn't write it: tell the user. As
 *  scout_tag_otp_restore(), only once the state is Done or the tester's thread ended. */
bool scout_tag_unrestored(const ScoutTagTest* test);

ScoutTagOtpVerdict scout_tag_otp_verdict(const ScoutTagOtpRun* otp);

/** Heard at the sweep's last step: the slot is a lower bound. */
bool scout_tag_sweep_open(const ScoutTagSweep* sweep);

/** Filters the tag passed in every run, and filters that caught it in every run. */
void scout_tag_split(const ScoutTagTest* test, uint32_t* passed, uint32_t* caught);

/** "--", "err", "A(4)", "08 B6 DD". */
void scout_tag_frame_format(const ScoutTagFrame* frame, char* out, size_t size);

/** The tag's UID in hex, "" before one was found. */
void scout_tag_uid_format(const ScoutTagCard* card, char* out, size_t size);

/** "00 0A 1B 2C": size SCOUT_TAG_PAGE_TEXT_MAX holds it all. */
void scout_tag_page_format(const uint8_t* page, char* out, size_t size);

#ifdef __cplusplus
}
#endif
