#include "scout_rules.h"
#include "scout_iso14443a.h"

#include <string.h>

#define SCOUT_CMD_PWD_AUTH    (0x1B)
#define SCOUT_CMD_HALT        (0x50)
#define SCOUT_CMD_GET_VERSION (0x60)
#define SCOUT_CMD_COMP_WRITE  (0xA0)
#define SCOUT_CMD_WRITE       (0xA2)

// MIFARE Classic
#define SCOUT_CMD_AUTH_A (0x60)
#define SCOUT_CMD_AUTH_B (0x61)

// Cascade levels 1-3: anticollision and SELECT, which the NFC chip answers itself
#define SCOUT_CMD_SEL_CL1 (0x93)
#define SCOUT_CMD_SEL_CL2 (0x95)
#define SCOUT_CMD_SEL_CL3 (0x97)
#define SCOUT_NVB_SELECT  (0x70) // the whole UID follows: SELECT, not anticollision

#define SCOUT_FILTERS_VIZIT                                                     \
    (SCOUT_FILTER_BIT(ScoutFilterGen1) | SCOUT_FILTER_BIT(ScoutFilterVersion) | \
     SCOUT_FILTER_BIT(ScoutFilterOtp))
#define SCOUT_FILTERS_IRONLOGIC                                                  \
    (SCOUT_FILTER_BIT(ScoutFilterIlEmu) | SCOUT_FILTER_BIT(ScoutFilterIlGen1) |  \
     SCOUT_FILTER_BIT(ScoutFilterIlOtp1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp2) | \
     SCOUT_FILTER_BIT(ScoutFilterIlMf3))
_Static_assert(
    (SCOUT_FILTERS_VIZIT | SCOUT_FILTERS_IRONLOGIC) == SCOUT_FILTERS_ALL &&
        (SCOUT_FILTERS_VIZIT & SCOUT_FILTERS_IRONLOGIC) == 0,
    "every filter belongs to one reader");

// Without unanswered frames these prove nothing unseen: Vizit's Gen1 may come after a HALT, and
// Iron Logic's OTP1 SELECT reaches the card once it went idle
#define SCOUT_FILTERS_UNANSWERED \
    (SCOUT_FILTER_BIT(ScoutFilterGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp1))

// Iron Logic, end of the emulation's ATQA to the REQA to end of the SELECT: 1,124.1 us with the
// pause (OTP 1), 1,067.5 us without it (OTP 1 off), each within 0.2 us over 6 and 8 polls of one
// reader. The REQA's own end stamp came 65-74 us early in 2 of those polls, so it is no reference
#define SCOUT_IL_OTP1_MIN_CYCLES (70131U) // halfway: 1,095.8 us at 64 MHz

// MIFARE Classic, after the plain AUTH: the reader's {nR}{aR}, the card's aT
#define SCOUT_IL_NR_AR_BITS     (64U)
#define SCOUT_IL_AT_BITS        (32U)
#define SCOUT_IL_SECTOR_BLOCKS  (4U) // sectors 0-31
#define SCOUT_IL_OTP2_SECTOR    (2U)
// Polls in a row with nothing in them: one alone also follows a failed AUTH
#define SCOUT_IL_PRESENCE_POLLS (2U)

// Tag replies to PWD_AUTH: PACK + CRC, or a 4-bit NAK
#define SCOUT_PACK_BITS (32U)

static void scout_inc16(uint16_t* counter) {
    if(*counter < UINT16_MAX) (*counter)++;
}

// A 4-bit reply other than ACK
static bool scout_is_nak(const ScoutFrame* frame) {
    return frame->bits == SCOUT_ACK_BITS && frame->len && (frame->data[0] & 0x0FU) != SCOUT_ACK;
}

// The poll got past the password and the tag left it: whatever the reader checks was checked
static void scout_rules_poll_end(ScoutRules* rules) {
    if(rules->poll_authed) scout_inc16(&rules->checks);
    rules->poll_authed = false;
}

// Payload length of a whole frame of at most SCOUT_FRAME_DATA_MAX bytes with a good CRC_A; else 0
static size_t scout_standard_payload(const ScoutFrame* frame) {
    if(frame->bits % 8U) return 0;
    const size_t len = frame->bits / 8U;
    if(len < 3U || len > frame->len) return 0;
    const uint16_t crc = scout_crc_a(frame->data, len - 2U);
    if(frame->data[len - 2U] != (uint8_t)crc || frame->data[len - 1U] != (uint8_t)(crc >> 8)) {
        return 0;
    }
    return len - 2U;
}

static void scout_other_add(ScoutRules* rules, uint8_t cmd, bool short_frame) {
    for(size_t i = 0; i < rules->other_count; i++) {
        ScoutOther* other = &rules->other[i];
        if(other->cmd == cmd && other->short_frame == short_frame) {
            scout_inc16(&other->count);
            return;
        }
    }

    // Each command past the table is counted once, however often the reader sends it
    const size_t bit = (size_t)cmd * 2U + short_frame;
    const uint8_t mask = (uint8_t)(1U << (bit % 8U));
    if(rules->other_seen[bit / 8U] & mask) return;
    rules->other_seen[bit / 8U] |= mask;

    if(rules->other_count < SCOUT_OTHER_MAX) {
        rules->other[rules->other_count++] =
            (ScoutOther){.cmd = cmd, .short_frame = short_frame, .count = 1};
    } else {
        scout_inc16(&rules->other_dropped);
    }
}

static uint32_t scout_rules_hit(ScoutRules* rules, ScoutFilter filter) {
    const bool first = rules->hits[filter] == 0;
    scout_inc16(&rules->hits[filter]);
    return first ? SCOUT_FILTER_BIT(filter) : 0;
}

// 7 bits on air. The chip may hand an unanswered one over as 8 bits with bit 8 clear
static bool scout_is_short(const ScoutFrame* frame, bool unanswered) {
    return frame->bits < 8U ||
           (unanswered && frame->bits == 8U && frame->len && !(frame->data[0] & 0x80U));
}

// Longer than kept, so its CRC can't be checked: still a command the reader sent
static bool scout_is_long(const ScoutFrame* frame) {
    return frame->bits % 8U == 0 && frame->bits > SCOUT_FRAME_DATA_MAX * 8U;
}

static bool scout_is_poll_cmd(uint8_t cmd) {
    return cmd == SCOUT_CMD_REQA || cmd == SCOUT_CMD_WUPA;
}

// A whole command's payload length, or 0 once a frame too long to check or garbled is counted
static size_t scout_rules_payload(ScoutRules* rules, const ScoutFrame* frame) {
    if(scout_is_long(frame)) {
        scout_other_add(rules, frame->data[0], false);
        return 0;
    }
    const size_t payload = scout_standard_payload(frame);
    if(!payload) scout_inc16(&rules->garbled);
    return payload;
}

static uint32_t scout_rules_short(ScoutRules* rules, uint8_t cmd, bool unanswered) {
    if(cmd == SCOUT_CMD_GEN1) return scout_rules_hit(rules, ScoutFilterGen1);
    // REQA or WUPA to a sleeping tag is the reader polling, not probing
    if(unanswered && scout_is_poll_cmd(cmd)) return 0;
    scout_other_add(rules, cmd, true);
    return 0;
}

// unanswered: sent while the tag was halted or idle, so no reply follows
static uint32_t scout_rules_rx(ScoutRules* rules, const ScoutFrame* frame, bool unanswered) {
    const uint8_t prev = rules->last_cmd;
    rules->last_cmd = 0;

    // Never a COMP_WRITE's data half: a NAKed part 1 leaves prev set, and 40(7) may follow it
    if(scout_is_short(frame, unanswered)) {
        return frame->len ? scout_rules_short(rules, frame->data[0], unanswered) : 0;
    }

    // The data half of a COMP_WRITE, not a command
    if(prev == SCOUT_CMD_COMP_WRITE) return 0;

    const size_t payload = scout_rules_payload(rules, frame);
    if(!payload) return 0;

    const uint8_t* cmd = frame->data;
    rules->last_cmd = cmd[0];
    uint32_t found = 0;
    switch(cmd[0]) {
    case SCOUT_CMD_HALT:
        // Unanswered, the tag had left already: a NAK ended the poll, or the emulation dropped
        // out on a bad frame, which is no finished check
        if(!unanswered) scout_rules_poll_end(rules);
        break;
    case SCOUT_CMD_GET_VERSION:
        found = scout_rules_hit(rules, ScoutFilterVersion);
        break;
    case SCOUT_CMD_WRITE:
    case SCOUT_CMD_COMP_WRITE:
        // Any write to the OTP page probes it, zeros or a restore. The write alone counts: a tag
        // that refuses it goes idle, so the read-back never reaches the emulation
        if(payload >= 2U && cmd[1] == SCOUT_OTP_PAGE) {
            found = scout_rules_hit(rules, ScoutFilterOtp);
        } else {
            scout_other_add(rules, cmd[0], false);
        }
        break;
    case SCOUT_CMD_PWD_AUTH: // its reply is judged in scout_rules_tx
    case 0x30: // READ
    case 0x3A: // FAST_READ
        break;
    default:
        scout_other_add(rules, cmd[0], false);
        break;
    }
    return found;
}

static void scout_rules_tx(ScoutRules* rules, const ScoutFrame* frame) {
    if(rules->last_cmd != SCOUT_CMD_PWD_AUTH) {
        // A NAK sends the emulated tag to IDLE, so the poll's HALT shows only on firmware that
        // traces unanswered frames. Other replies leave last_cmd alone: a COMP_WRITE's ACK
        // comes before its data half
        if(scout_is_nak(frame)) scout_rules_poll_end(rules);
        return;
    }
    rules->last_cmd = 0;
    if(frame->bits == SCOUT_PACK_BITS) {
        scout_inc16(&rules->auth_ok);
        rules->poll_authed = true;
    } else if(scout_is_nak(frame)) {
        scout_inc16(&rules->auth_failed);
    }
}

static uint32_t scout_rules_il_short(ScoutRules* rules, uint8_t cmd, bool unanswered) {
    if(!unanswered && !rules->poll_authed) {
        switch(cmd) {
        case SCOUT_CMD_HALT: // alone, cut to 7 bits
            return scout_rules_hit(rules, ScoutFilterIlEmu);
        case SCOUT_CMD_GEN1:
            return scout_rules_hit(rules, ScoutFilterIlGen1);
        case SCOUT_CMD_REQA:
            // The chip answers REQA itself to an idle card: this one reached a selected card. The
            // next reader frame tells whether it is OTP1
            rules->otp = ScoutOtpReqa;
            return 0;
        default:
            break;
        }
    } else if(scout_is_poll_cmd(cmd)) {
        return 0; // Polling an idle card, or after this poll's AUTH: no filter comes after it
    }
    scout_other_add(rules, cmd, true);
    return 0;
}

// The SELECT OTP1's pause delays: the whole UID, with no anticollision before it
static bool scout_rules_il_blind_select(const ScoutFrame* frame) {
    return frame->len >= 2U && frame->data[0] == SCOUT_CMD_SEL_CL1 &&
           frame->data[1] == SCOUT_NVB_SELECT;
}

// A REQA to the selected card is settled by the next reader frame, NULL for a new poll: a SELECT
// right after its ATQA. The pause never reaches the emulation, it only makes the SELECT late
// (OTP1); on time, OTP 1 is off, as the reader sends both either way. Anything else leaves OTP1
// unknown, not "no"
static uint32_t scout_rules_il_settle(ScoutRules* rules, const ScoutFrame* frame) {
    if(rules->otp == ScoutOtpIdle) return 0;
    const bool timed = rules->otp == ScoutOtpAtqa;
    rules->otp = ScoutOtpIdle;
    if(!timed || !frame || !scout_rules_il_blind_select(frame)) {
        rules->unresolved |= SCOUT_FILTER_BIT(ScoutFilterIlOtp1);
    } else if(frame->end - rules->otp_atqa_end >= SCOUT_IL_OTP1_MIN_CYCLES) {
        return scout_rules_hit(rules, ScoutFilterIlOtp1);
    } else {
        scout_other_add(rules, SCOUT_CMD_REQA, true);
    }
    return 0;
}

// MIFARE Classic: MF3's RATS, EMU, Gen1 and OTP1 come before the first AUTH, ciphertext after
// it. OTP2 shows as a plain AUTH to sector 2
static uint32_t scout_rules_il_rx(ScoutRules* rules, const ScoutFrame* frame, bool unanswered) {
    const uint32_t otp1 = scout_rules_il_settle(rules, frame);
    if(otp1) return otp1;

    if(scout_is_short(frame, unanswered)) {
        // Never ciphertext: the reader is polling again
        rules->encrypted = false;
        return frame->len ? scout_rules_il_short(rules, frame->data[0], unanswered) : 0;
    }
    if(rules->encrypted) {
        if(rules->auth == ScoutAuthSent && frame->bits == SCOUT_IL_NR_AR_BITS) {
            rules->auth = ScoutAuthAnswered;
        }
        return 0;
    }

    // Anticollision has no CRC. Unanswered, it is polling or Iron Logic's blind SELECT
    const uint8_t cmd = frame->data[0];
    if(cmd == SCOUT_CMD_SEL_CL1 || cmd == SCOUT_CMD_SEL_CL2 || cmd == SCOUT_CMD_SEL_CL3) return 0;

    if(!scout_rules_payload(rules, frame)) {
        // A broken frame may have been an AUTH or MF3's RATS; one too long to check was not
        if(!scout_is_long(frame)) {
            rules->pass_unsure = true;
            if(scout_rules_mf3_visible(rules)) {
                rules->unresolved |= SCOUT_FILTER_BIT(ScoutFilterIlMf3);
            }
        }
        return 0;
    }

    switch(cmd) {
    case SCOUT_CMD_AUTH_A:
    case SCOUT_CMD_AUTH_B:
        // Unanswered, the card had left: no nonce, so the reader starts over, untested
        if(unanswered) {
            rules->pass_unsure = true;
            break;
        }
        scout_inc16(&rules->checks);
        rules->poll_authed = true;
        rules->encrypted = true;
        rules->auth = ScoutAuthSent;
        // Its pass never touches sector 2: on an OTP 2 reject it marks the card there
        if(frame->data[1] / SCOUT_IL_SECTOR_BLOCKS == SCOUT_IL_OTP2_SECTOR) {
            return scout_rules_hit(rules, ScoutFilterIlOtp2);
        }
        break;
    case SCOUT_CMD_HALT:
        break;
    case SCOUT_CMD_RATS:
        // MF3 sends it to SAK 08 cards before the poll's AUTH, then selects again
        if(scout_rules_mf3_visible(rules)) {
            if(!unanswered) return scout_rules_hit(rules, ScoutFilterIlMf3);
            // The card had left: this may have been MF3's
            rules->unresolved |= SCOUT_FILTER_BIT(ScoutFilterIlMf3);
        }
        // fall through
    default:
        scout_other_add(rules, cmd, false);
        break;
    }
    return 0;
}

// The emulation's aT finishes an AUTH; its ATQA to a REQA on the selected card times the SELECT
static void scout_rules_il_tx(ScoutRules* rules, const ScoutFrame* frame) {
    if(frame->bits == SCOUT_IL_AT_BITS && rules->auth != ScoutAuthIdle) {
        // Still Sent: the chip's own nT, slots after +0, which the reader's OTP 2 lets through
        if(rules->auth == ScoutAuthAnswered) {
            rules->auth = ScoutAuthIdle;
        } else {
            rules->pass_unsure = true;
        }
        return;
    }
    if(rules->otp == ScoutOtpIdle) return;
    rules->otp = ScoutOtpAtqa;
    rules->otp_atqa_end = frame->end;
}

// The poll that just ended. Empty ones after a check are presence checks, from the second: one
// alone also follows a failed AUTH
static void scout_rules_il_poll(ScoutRules* rules) {
    const bool gap = rules->checks && !rules->poll_authed;
    if(gap) rules->auth_gap = true;
    // pass_over latches long before the count could wrap
    rules->quiet_polls = (uint8_t)(gap && !rules->poll_heard ? rules->quiet_polls + 1U : 0U);
    if(rules->quiet_polls >= SCOUT_IL_PRESENCE_POLLS) rules->pass_over = true;
    rules->encrypted = false;
    // An AUTH still open never got its aT; a REQA still pending had no SELECT after it (every
    // time on firmware without unanswered frames)
    if(rules->auth != ScoutAuthIdle) rules->pass_unsure = true;
    rules->auth = ScoutAuthIdle;
    scout_rules_il_settle(rules, NULL);
}

static const char* scout_rules_mfc_command_name(uint8_t cmd) {
    switch(cmd) {
    case 0x30:
        return "READ";
    case 0x64:
    case 0x65:
        return "BACKDOOR_AUTH";
    case 0xA0:
        return "WRITE";
    case 0xB0:
        return "TRANSFER";
    case 0xC0:
        return "DECREMENT";
    case 0xC1:
        return "INCREMENT";
    case 0xC2:
        return "RESTORE";
    case 0xE0:
        return "RATS";
    default:
        return NULL;
    }
}

static const char* scout_rules_ul_command_name(uint8_t cmd) {
    switch(cmd) {
    case 0x1A:
        return "AUTH";
    case 0x39:
        return "READ_CNT";
    case 0x3C:
        return "READ_SIG";
    case 0x3E:
        return "CHECK_TEAR";
    case 0x4B:
        return "VCSL";
    case SCOUT_CMD_COMP_WRITE:
        return "COMP_WRITE";
    case SCOUT_CMD_WRITE:
        return "WRITE";
    case 0xA5:
        return "INCR_CNT";
    case 0xA6:
        return "FAST_WRITE";
    case 0xC2:
        return "SECTOR_SEL";
    default:
        return NULL;
    }
}

static bool scout_rules_vizit_finished(const ScoutRules* rules) {
    return rules->checks >= 2U;
}

bool scout_rules_il_pass_clean(const ScoutRules* rules) {
    return rules->pass_over && !rules->pass_unsure;
}

// Iron Logic selects the card again for each sector it reads, each time with an AUTH: stopping
// at the second would cut its pass short, and the reader rejects the card. Its pass is over, or
// its next poll without an AUTH comes after OTP 2 settled or can't be
static bool scout_rules_il_finished(const ScoutRules* rules) {
    return rules->pass_over ||
           (rules->auth_gap && (rules->pass_unsure || rules->hits[ScoutFilterIlOtp2]));
}

static uint32_t scout_rules_il_unknown(const ScoutRules* rules) {
    uint32_t unknown = scout_rules_il_pass_clean(rules) ? 0 : SCOUT_FILTER_BIT(ScoutFilterIlOtp2);
    if(!scout_rules_mf3_visible(rules)) unknown |= SCOUT_FILTER_BIT(ScoutFilterIlMf3);
    return unknown;
}

typedef struct {
    uint32_t filters;
    uint32_t (*rx)(ScoutRules* rules, const ScoutFrame* frame, bool unanswered);
    void (*tx)(ScoutRules* rules, const ScoutFrame* frame); // NULL: the replies tell nothing
    void (*poll)(ScoutRules* rules); // A new poll; NULL: nothing carries over
    bool (*finished)(const ScoutRules* rules); // Verdict Ok: the reader is through
    // Filters unknown until the reader gets further, besides unresolved ones; NULL: none
    uint32_t (*unknown)(const ScoutRules* rules);
    const char* (*command_name)(uint8_t cmd);
} ScoutReaderRules;

static const ScoutReaderRules scout_reader_rules[ScoutReaderCount] = {
    [ScoutReaderVizit] =
        {
            .filters = SCOUT_FILTERS_VIZIT,
            .rx = scout_rules_rx,
            .tx = scout_rules_tx,
            .finished = scout_rules_vizit_finished,
            .command_name = scout_rules_ul_command_name,
        },
    // A card reply times the OTP1 SELECT, and its aT closes an AUTH
    [ScoutReaderIronLogic] =
        {
            .filters = SCOUT_FILTERS_IRONLOGIC,
            .rx = scout_rules_il_rx,
            .tx = scout_rules_il_tx,
            .poll = scout_rules_il_poll,
            .finished = scout_rules_il_finished,
            .unknown = scout_rules_il_unknown,
            .command_name = scout_rules_mfc_command_name,
        },
};

void scout_rules_reset(
    ScoutRules* rules,
    ScoutReader reader,
    bool version_ok,
    uint8_t sak,
    bool sees_unanswered) {
    memset(rules, 0, sizeof(*rules));
    rules->reader = (uint8_t)reader;
    rules->version_ok = version_ok;
    rules->sak = sak;
    rules->sees_unanswered = sees_unanswered;
}

bool scout_rules_mf3_visible(const ScoutRules* rules) {
    return rules->sak == SCOUT_SAK_MFC_1K;
}

bool scout_rules_vendor_ok(uint8_t uid0, uint8_t vendor) {
    return vendor == uid0 || (uid0 == SCOUT_VENDOR_NXP && vendor == SCOUT_VENDOR_MIKRON);
}

uint32_t scout_rules_reader_filters(ScoutReader reader) {
    return scout_reader_rules[reader].filters;
}

ScoutFilter scout_rules_nth_filter(uint32_t filters, size_t n) {
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        if(n-- == 0) return (ScoutFilter)i;
    }
    return ScoutFilterCount;
}

// The reader polling a sleeping tag, which it does for as long as the tag lies there
static bool scout_is_polling(const ScoutFrame* frame) {
    return frame->type == ScoutFrameTypeRxUnanswered && scout_is_short(frame, true) &&
           frame->len && scout_is_poll_cmd(frame->data[0]);
}

uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame) {
    const bool polling = scout_is_polling(frame);
    if(rules->frames < UINT32_MAX) rules->frames++;
    if(frame->type != ScoutFrameTypeTx && !polling && rules->commands < UINT32_MAX) {
        rules->commands++;
    }

    const ScoutReaderRules* reader = &scout_reader_rules[rules->reader];
    uint32_t found = 0;
    switch(frame->type) {
    case ScoutFrameTypeRx:
    case ScoutFrameTypeRxUnanswered:
        if(!polling) rules->poll_heard = true;
        found = reader->rx(rules, frame, frame->type == ScoutFrameTypeRxUnanswered);
        break;
    case ScoutFrameTypeTx:
        if(reader->tx) reader->tx(rules, frame);
        break;
    case ScoutFrameTypeActivated:
        // Before the poll's state clears: the hook reads the poll that just ended
        if(reader->poll) reader->poll(rules);
        scout_inc16(&rules->polls);
        rules->last_cmd = 0;
        rules->poll_authed = false;
        rules->poll_heard = false;
        break;
    default:
        break;
    }
    return found;
}

uint32_t scout_rules_found(const ScoutRules* rules) {
    uint32_t found = 0;
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(rules->hits[i]) found |= SCOUT_FILTER_BIT(i);
    }
    return found;
}

uint32_t scout_rules_unseeable(const ScoutRules* rules) {
    if(rules->sees_unanswered) return 0;
    return scout_rules_reader_filters(rules->reader) & SCOUT_FILTERS_UNANSWERED;
}

uint32_t scout_rules_watched(const ScoutRules* rules) {
    const ScoutReaderRules* reader = &scout_reader_rules[rules->reader];
    uint32_t unresolved = rules->unresolved;
    if(reader->unknown) unresolved |= reader->unknown(rules);
    // One seen settles a filter left unresolved
    const uint32_t unknown = scout_rules_unseeable(rules) |
                             (unresolved & ~scout_rules_found(rules));
    return scout_rules_reader_filters(rules->reader) & ~unknown;
}

uint32_t scout_rules_may_check(const ScoutRules* rules) {
    return scout_rules_found(rules) |
           (scout_rules_reader_filters(rules->reader) & ~scout_rules_watched(rules));
}

uint32_t scout_rules_others(const ScoutRules* rules) {
    return (uint32_t)rules->other_count + rules->other_dropped;
}

ScoutVerdict scout_rules_verdict(const ScoutRules* rules) {
    if(!rules->polls) return ScoutVerdictNoReader;
    if(rules->auth_failed && !rules->auth_ok) return ScoutVerdictAuthFailed;
    // The reader stops at a failed check, so the filters after it were never run
    if(rules->hits[ScoutFilterVersion] && !rules->version_ok) return ScoutVerdictDumpFailsVersion;
    // A tag taken away mid-poll leaves later filters unseen, which must not read as "none"
    if(!rules->checks) return ScoutVerdictIncomplete;
    // A lost frame may have been the probe of a filter not seen
    if(rules->dropped && (scout_rules_watched(rules) & ~scout_rules_found(rules))) {
        return ScoutVerdictMissedFrames;
    }
    return ScoutVerdictOk;
}

bool scout_rules_done(const ScoutRules* rules, bool quiet) {
    // A second time means the reader went round again, so whatever follows the first one came too
    switch(scout_rules_verdict(rules)) {
    case ScoutVerdictOk:
        return quiet || scout_reader_rules[rules->reader].finished(rules);
    case ScoutVerdictAuthFailed:
        return quiet || rules->auth_failed >= 2U;
    case ScoutVerdictDumpFailsVersion:
        return quiet || rules->hits[ScoutFilterVersion] >= 2U;
    default:
        // No reader yet, a poll cut short or frames lost: the next polls may still settle it
        return false;
    }
}

const char* scout_rules_command_name(ScoutReader reader, uint8_t cmd) {
    return scout_reader_rules[reader].command_name(cmd);
}
