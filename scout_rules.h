#pragma once

// Pure C: no Flipper headers, so the rules build and run on a PC (see test/).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of a frame kept for the rules: every reader command they match fits. */
#define SCOUT_FRAME_DATA_MAX (12U)

typedef enum {
    ScoutFrameTypeRx, /**< Reader to Flipper. */
    ScoutFrameTypeTx, /**< Flipper to reader. */
    ScoutFrameTypeActivated, /**< The chip answered anticollision: the reader polled again. */
    ScoutFrameTypeRxUnanswered, /**< Reader to Flipper while the tag was halted or idle. */
    /** Iron Logic: what the app saw on the pins after the emulation's ATQA to a REQA on the
     *  selected card, which the chip never reports. data: a ScoutWatchResult. */
    ScoutFrameTypeWatch,
    /** Iron Logic: the scan's first AUTH came with nothing before it, TP's tell. The emulation
     *  lets no AUTH through from then on, so the reader can't write to it. data: a uint32_t,
     *  the frames lost before it. */
    ScoutFrameTypeTp,
} ScoutFrameType;

/** What came first after the emulation's ATQA. */
typedef enum {
    ScoutWatchNone, /**< No pause alone: a frame, or nothing in 1.2 ms. */
    ScoutWatchPause, /**< A pause alone, as wide as OTP 1's. */
    ScoutWatchStray, /**< A pause alone, of another width. */
    ScoutWatchBroken, /**< MISO could not be read, or the field went with no frame. */
} ScoutWatch;

/** What came after the emulation's ATQA to a REQA on the selected card. */
typedef struct {
    uint8_t seen; /**< ScoutWatch. */
    uint8_t width_x10; /**< A pause alone: its width on the pin, in 0.1 us. */
    /** A pause alone and a frame after it: from its end to the frame's SOF's, in us. */
    uint16_t before_us;
    /** The frame after it, or the first: whole bytes, parity stripped; 0 if none decoded. */
    uint8_t bits;
    uint8_t data[2]; /**< Its first bytes: a SELECT's code and NVB. */
} ScoutWatchResult;

_Static_assert(sizeof(ScoutWatchResult) <= SCOUT_FRAME_DATA_MAX, "a watch fits one frame");

/** One frame as the NFC thread hands it over: fixed size, no pointers. */
typedef struct {
    uint8_t type; /**< ScoutFrameType. */
    uint8_t len; /**< Bytes kept in data, at most SCOUT_FRAME_DATA_MAX. */
    uint16_t bits; /**< Length on air, CRC included. */
    uint32_t end; /**< When the frame ended, in 64 MHz cycles that wrap. */
    uint8_t data[SCOUT_FRAME_DATA_MAX];
} ScoutFrame;

// The engine's queue is sized from this: 128 frames = 2.5 KB
_Static_assert(sizeof(ScoutFrame) == 20, "ScoutFrame is a 20-byte queue item");

/** The Ultralight page Vizit's OTP filter writes. */
#define SCOUT_OTP_PAGE      (3U)
/** UID0 and GET_VERSION vendor bytes: NXP's, and Mikron's, which every Vizit key has. */
#define SCOUT_VENDOR_NXP    (0x04U)
#define SCOUT_VENDOR_MIKRON (0x34U)

/** The reader family, picked by the dump, or by the user in Test tag: each runs its own
 *  filters. */
typedef enum {
    ScoutReaderVizit, /**< Ultralight dumps, like Vizit keys. */
    ScoutReaderIronLogic, /**< MIFARE Classic dumps. */
    ScoutReaderCount,
} ScoutReader;

typedef enum {
    // Vizit
    ScoutFilterGen1, /**< Sends 40(7), the Gen1 backdoor wake-up: any answer means a clone. */
    ScoutFilterVersion, /**< GET_VERSION vendor byte: see scout_rules_vendor_ok(). */
    ScoutFilterOtp, /**< Writes the OTP page and reads it back. */
    // Iron Logic, in the order the reader sends them
    /** 50(7), HALT's first byte alone, then 40(7), the Gen1 backdoor wake-up, to the selected
     *  card. */
    ScoutFilterIlGen1,
    ScoutFilterIlOtp1, /**< REQA to the selected card, an RF pause, a blind SELECT. */
    /** nT at +0 or earlier fails: the reader then authenticates to sector 2 to mark the card. */
    ScoutFilterIlOtp2,
    /** RATS right after the first SAK, then a new select: the reader times the card's replies
     *  and rejects MF-3 (CUID) clones by their nT, READ and RATS answers together. */
    ScoutFilterIlMf3,
    /** Beta. A counter the reader writes to the card each pass it accepts, and rejects when old.
     *  With it on no other filter runs: nothing reaches the selected card before its first
     *  AUTH. */
    ScoutFilterIlTp,
    ScoutFilterCount,
} ScoutFilter;

_Static_assert(ScoutFilterCount < 32, "filters are bits of a uint32_t");

#define SCOUT_FILTER_BIT(filter) (1UL << (filter))
#define SCOUT_FILTERS_ALL        (SCOUT_FILTER_BIT(ScoutFilterCount) - 1UL)
/** Filters that judge the card's data, not its chip: every blank passes them with a copy of the
 *  card, and Test tag can't run them. */
#define SCOUT_FILTERS_DATA       SCOUT_FILTER_BIT(ScoutFilterIlTp)

/** Distinct unknown commands remembered; more are only counted. */
#define SCOUT_OTHER_MAX (8U)

typedef struct {
    uint8_t cmd;
    bool short_frame; /**< Under 8 bits on air, e.g. 50(7). */
    uint16_t count;
} ScoutOther;

typedef enum {
    ScoutVerdictNoReader, /**< No poll at all. */
    ScoutVerdictAuthFailed, /**< PWD_AUTH got a NAK, never a PACK. */
    ScoutVerdictDumpFailsVersion, /**< The reader checks the version and the dump fails it. */
    ScoutVerdictIncomplete, /**< No poll finished its filters: the reader may not have finished. */
    ScoutVerdictMissedFrames, /**< Frames were lost while a watched filter was unseen. */
    ScoutVerdictOk, /**< The reader finished, nothing was lost: a watched filter not seen was not run. */
} ScoutVerdict;

/** Iron Logic's plain AUTH, done once the emulation's aT shows the reader has the dump's key. */
typedef enum {
    ScoutAuthIdle,
    ScoutAuthSent, /**< The reader's AUTH: nT follows, from the chip or sent outside it. */
    ScoutAuthAnswered, /**< The reader's {nR}{aR}. */
} ScoutAuth;

typedef struct {
    uint8_t reader; /**< ScoutReader. */
    bool version_ok; /**< The dump's GET_VERSION passes scout_rules_vendor_ok(). */
    /** The dump's SAK. MF3 sends its RATS to SAK 08 cards alone: to another, a RATS is some
     *  other option's, such as SmartMX's to SAK 28 cards. */
    uint8_t sak;
    /** The firmware traces frames to a halted or idle tag: Vizit's Gen1. */
    bool sees_unanswered;

    uint16_t hits[ScoutFilterCount];
    uint16_t polls;
    /** Polls the reader finished checking. Vizit: a PACK, then a HALT or a NAK. Iron Logic: an
     *  AUTH, as Gen1 and OTP 1 come before the first. */
    uint16_t checks;
    uint32_t frames;
    uint32_t
        commands; /**< Reader commands and selects: REQA or WUPA to a sleeping tag is not one. */
    uint16_t auth_ok;
    uint16_t auth_failed;
    uint16_t garbled; /**< Reader frames with a bad CRC or a broken length, never matched. */
    uint32_t dropped; /**< Frames lost before they reached the rules: set by whoever feeds them. */

    ScoutOther other[SCOUT_OTHER_MAX];
    uint8_t other_count;
    uint16_t other_dropped; /**< Distinct commands past SCOUT_OTHER_MAX. */
    uint8_t other_seen[256U * 2U / 8U]; /**< Bit per command and frame kind ever seen. */

    uint8_t last_cmd; /**< The previous reader command with a good CRC, 0 after anything else. */
    bool poll_authed; /**< This poll got a PACK (Vizit) or sent its AUTH (Iron Logic). */
    bool poll_heard; /**< This poll had a reader frame, polling a sleeping tag aside. */
    bool poll_gen1; /**< Iron Logic: this poll had Gen1's 50(7) or 40(7). */
    bool encrypted; /**< Iron Logic: past the AUTH, so the frames are ciphertext. */
    /** Iron Logic: a poll after a check had no AUTH: the pass ended, broke off or starts over. */
    bool auth_gap;
    uint8_t quiet_polls; /**< Iron Logic: polls in a row after a check, with nothing in them. */
    /** Iron Logic: polls with nothing in them followed the checks: the reader finished its pass
     *  and now only checks the card is there. */
    bool pass_over;
    uint8_t auth; /**< ScoutAuth, in this poll. */
    /** Iron Logic: OTP 2 can't be "no": an AUTH may not have gone through at +0 on the dump's
     *  keys. */
    bool pass_unsure;
    /** Iron Logic: a REQA reached the selected card in this poll, maybe OTP1's: the watch after
     *  the emulation's ATQA to it, or to the REQA after it, settles it. */
    bool otp1_reqa;
    ScoutWatchResult otp1_last; /**< The last watch with a pause alone; seen None if none yet. */
    bool otp1_unread; /**< The last watch could not read the pin: why OTP1 is unknown. */
    /** Iron Logic: the reader sent the selected card something before the scan's first AUTH, so
     *  TP is off. Unset, TP stays unknown unless the emulation saw it. */
    bool pre_auth;
    /** Iron Logic: no frame came lost, garbled or as a probe before TP's guard started. Any
     *  such may have been another filter's, and the guard a mistake. */
    bool tp_sure;
    /** Filters whose settling frame went unseen, unknown until one is seen: Iron Logic's OTP1
     *  when the watch after its REQA saw neither OTP 1's pause nor a SELECT with none before it,
     *  or never came; MF3 after a broken or unanswered RATS. OTP2, unknown until a clean pass,
     *  is not kept here: scout_rules_watched works it out. */
    uint32_t unresolved;
} ScoutRules;

void scout_rules_reset(
    ScoutRules* rules,
    ScoutReader reader,
    bool version_ok,
    uint8_t sak,
    bool sees_unanswered);

/** @return the filters a reader family runs, as SCOUT_FILTER_BIT flags. */
uint32_t scout_rules_reader_filters(ScoutReader reader);

/** @return the reader's filters Test tag runs: all but SCOUT_FILTERS_DATA. */
uint32_t scout_rules_tag_filters(ScoutReader reader);

/** Vizit's version check: the vendor byte matches UID0, or an NXP UID answers Mikron's. */
bool scout_rules_vendor_ok(uint8_t uid0, uint8_t vendor);

/** MF3 sends its RATS to SAK 08 cards alone, and TP's tell is known only on them: with a dump of
 *  another SAK neither can show. */
bool scout_rules_sak08(const ScoutRules* rules);

/** What a frame that decoded clean says of TP, before the scan's first AUTH. */
typedef enum {
    ScoutTpTellNone, /**< Maybe noise: it decides nothing. */
    ScoutTpTellProbe, /**< Another setting's probe: TP is off. */
    ScoutTpTellAuth, /**< The AUTH came first: TP. */
} ScoutTpTell;

/** For the emulation, which decides TP before the reader's {nR}{aR}. @param bits 7, or a
 *  CRC-checked frame's. */
ScoutTpTell scout_rules_tp_tell(size_t bits, uint8_t cmd);

/** @return the filter at index n among filters (SCOUT_FILTER_BIT flags), ScoutFilterCount past
 *  the last: maps a menu row to its filter. */
ScoutFilter scout_rules_nth_filter(uint32_t filters, size_t n);

/** Feed one frame, in the order they happened. @return filters seen for the first time. */
uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame);

/** @return every filter seen so far, as SCOUT_FILTER_BIT flags. */
uint32_t scout_rules_found(const ScoutRules* rules);

/** @return the reader's filters this firmware can't see: their probe goes to a halted or idle
 *  tag. */
uint32_t scout_rules_unseeable(const ScoutRules* rules);

/** @return the reader's filters this scan can see, so "not seen" can mean "not run". */
uint32_t scout_rules_watched(const ScoutRules* rules);

/** @return whether Iron Logic's pass ended with every AUTH on the dump's keys: only then can
 *  OTP 2, which shows at the pass's end, be "no". */
bool scout_rules_il_pass_clean(const ScoutRules* rules);

/** @return the filters seen, and those the reader may have run unseen: what a blank must pass. */
uint32_t scout_rules_may_check(const ScoutRules* rules);

/** @return distinct commands outside the known flow, kept or not. */
uint32_t scout_rules_others(const ScoutRules* rules);

/** ScoutVerdictOk means the filters found are the whole story, so tags can be advised. */
ScoutVerdict scout_rules_verdict(const ScoutRules* rules);

/** @return whether scanning on adds nothing: the reader reached an outcome it can't leave (a
 *  finished check, or a stop at the dump), then repeated it or went quiet. Iron Logic: once its
 *  pass is over, or TP is seen. */
bool scout_rules_done(const ScoutRules* rules, bool quiet);

/** @return the name of a command byte in the reader's protocol, NULL when unknown. */
const char* scout_rules_command_name(ScoutReader reader, uint8_t cmd);

#ifdef __cplusplus
}
#endif
