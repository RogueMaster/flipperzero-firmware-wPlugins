#include "scout_rules.h"
#include "scout_iso14443a.h"

#include <string.h>

#define SCOUT_CMD_PWD_AUTH    (0x1B)
#define SCOUT_CMD_READ        (0x30)
#define SCOUT_CMD_FAST_READ   (0x3A)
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
    (SCOUT_FILTER_BIT(ScoutFilterIlGen1) | SCOUT_FILTER_BIT(ScoutFilterIlOtp1) | \
     SCOUT_FILTER_BIT(ScoutFilterIlOtp2) | SCOUT_FILTER_BIT(ScoutFilterIlMf3) |  \
     SCOUT_FILTER_BIT(ScoutFilterIlTp))
_Static_assert(
    (SCOUT_FILTERS_VIZIT | SCOUT_FILTERS_IRONLOGIC) == SCOUT_FILTERS_ALL &&
        (SCOUT_FILTERS_VIZIT & SCOUT_FILTERS_IRONLOGIC) == 0,
    "every filter belongs to one reader");

// Without unanswered frames this proves nothing unseen: Vizit's Gen1 may come after a HALT
#define SCOUT_FILTERS_UNANSWERED SCOUT_FILTER_BIT(ScoutFilterGen1)

// A lost frame can't hide them: TP's "no" rests on the emulation's word
#define SCOUT_FILTERS_FIRST_AUTH SCOUT_FILTER_BIT(ScoutFilterIlTp)
// TP's first AUTH: sector 14, 3.89-3.90 ms after the SAK (3 traces of one reader). Iron Logic
// with no filters AUTHs to sector 14 at 3.46-3.50 ms (60 traces, 2026-12-19; 3.41 on older
// firmware), but after a REQA: first only if that is lost. Up to the pins' wait: a later AUTH
// comes untimed
#define SCOUT_IL_TP_SECTOR       (14U)
#define SCOUT_IL_TP_AUTH_MIN_US  (3600U)
#define SCOUT_IL_TP_AUTH_MAX_US  (4000U)

// MIFARE Classic, after the plain AUTH: the reader's {nR}{aR}, the card's aT
#define SCOUT_IL_NR_AR_BITS     (64U)
#define SCOUT_IL_SELECT_BITS    (72U) // 93 70, the UID's 4 bytes, BCC and CRC_A
#define SCOUT_IL_AT_BITS        (32U)
#define SCOUT_IL_SECTOR_BLOCKS  (4U) // sectors 0-31
#define SCOUT_IL_OTP2_SECTOR    (2U)
// Polls in a row with nothing in them: one alone also follows a failed AUTH
#define SCOUT_IL_PRESENCE_POLLS (2U)

// Tag replies to PWD_AUTH: PACK + CRC, or a 4-bit NAK
#define SCOUT_PACK_BITS (32U)

// With no password, a poll is full only once it read pages 0-15: the RD-5F reads page 3 before
// its password, and a poll of it cut short there must not count
#define SCOUT_UL_PAGES      (16U)
#define SCOUT_UL_PAGES_READ ((uint16_t)((1UL << SCOUT_UL_PAGES) - 1U))

static bool scout_is_auth_cmd(uint8_t cmd) {
    return cmd == SCOUT_CMD_AUTH_A || cmd == SCOUT_CMD_AUTH_B;
}

static void scout_inc16(uint16_t* counter) {
    if(*counter < UINT16_MAX) (*counter)++;
}

// A 4-bit reply other than ACK
static bool scout_is_nak(const ScoutFrame* frame) {
    return frame->bits == SCOUT_ACK_BITS && frame->len && (frame->data[0] & 0x0FU) != SCOUT_ACK;
}

static bool scout_is_read_cmd(uint8_t cmd) {
    return cmd == SCOUT_CMD_READ || cmd == SCOUT_CMD_FAST_READ;
}

// The pages a READ (4 from its first) or a FAST_READ (first to last) asks for, as poll_pages bits
static uint16_t scout_read_pages(const uint8_t* cmd, size_t payload) {
    const bool read = cmd[0] == SCOUT_CMD_READ;
    if(payload < (read ? 2U : 3U)) return 0;
    const size_t last = read ? cmd[1] + 3U : cmd[2];
    uint16_t pages = 0;
    for(size_t page = cmd[1]; page <= last && page < SCOUT_UL_PAGES; page++) {
        pages |= (uint16_t)(1U << page);
    }
    return pages;
}

// The tag left the poll: past the password, the reader checked all it checks; with none, once it
// read pages 0-15
static void scout_rules_poll_end(ScoutRules* rules) {
    if(rules->poll_authed || rules->poll_pages == SCOUT_UL_PAGES_READ) scout_inc16(&rules->checks);
    rules->poll_authed = false;
    rules->poll_pages = 0;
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

static bool scout_is_select_cmd(uint8_t cmd) {
    return cmd == SCOUT_CMD_SEL_CL1 || cmd == SCOUT_CMD_SEL_CL2 || cmd == SCOUT_CMD_SEL_CL3;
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
    case SCOUT_CMD_READ:
    case SCOUT_CMD_FAST_READ:
        // Unanswered, the tag sent no page
        if(!unanswered) rules->poll_pages |= scout_read_pages(cmd, payload);
        break;
    case SCOUT_CMD_PWD_AUTH: // its reply is judged in scout_rules_tx
        // Pages read before it never finish the poll, even if its PACK goes unseen
        rules->poll_pages = 0;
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
        // traces unanswered frames. One to a READ, or to a frame not read as a command (garbled,
        // too long, a COMP_WRITE's data half), drops the poll's pages. Other replies leave
        // last_cmd alone: a COMP_WRITE's ACK comes before its data half
        if(scout_is_nak(frame)) {
            if(!rules->last_cmd || scout_is_read_cmd(rules->last_cmd)) rules->poll_pages = 0;
            scout_rules_poll_end(rules);
        }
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
        case SCOUT_CMD_GEN1:
            // One setting sends both: one check
            if(rules->poll_gen1) return 0;
            rules->poll_gen1 = true;
            return scout_rules_hit(rules, ScoutFilterIlGen1);
        case SCOUT_CMD_REQA:
            // The chip answers REQA itself to an idle card: this one reached a selected card
            rules->otp1_reqa = true;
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

// The watch after the emulation's ATQA to the REQA: OTP1's pause, or the SELECT with none
// before it, as the reader sends that either way. Anything else leaves OTP1 unknown, not "no"
static uint32_t scout_rules_il_watch(ScoutRules* rules, const ScoutFrame* frame) {
    if(!rules->otp1_reqa) return 0;
    rules->otp1_reqa = false;
    ScoutWatchResult watch;
    memcpy(&watch, frame->data, sizeof(watch));
    rules->otp1_unread = watch.seen == ScoutWatchBroken;
    if(watch.seen == ScoutWatchPause || watch.seen == ScoutWatchStray) rules->otp1_last = watch;
    if(watch.seen == ScoutWatchPause) return scout_rules_hit(rules, ScoutFilterIlOtp1);
    if(watch.seen == ScoutWatchNone && watch.bits == SCOUT_IL_SELECT_BITS &&
       watch.data[0] == SCOUT_CMD_SEL_CL1 && watch.data[1] == SCOUT_NVB_SELECT) {
        // With no pause, they check nothing this app knows
        scout_other_add(rules, SCOUT_CMD_REQA, true);
    } else {
        rules->unresolved |= SCOUT_FILTER_BIT(ScoutFilterIlOtp1);
    }
    return 0;
}

// A frame the reader sent the card while TP wasn't off: a probe, which TP never sends. TP itself
// comes from the emulation: a probe here only makes it less sure
static void scout_rules_il_probed(ScoutRules* rules) {
    if(rules->tp.state != ScoutTpOff) rules->pre_auth = true;
}

// MIFARE Classic: MF3's RATS, Gen1 and OTP1 come before the first AUTH, ciphertext after it.
// OTP2 shows as a plain AUTH to sector 2
static uint32_t scout_rules_il_rx(ScoutRules* rules, const ScoutFrame* frame, bool unanswered) {
    if(scout_is_short(frame, unanswered)) {
        // Never ciphertext: the reader is polling again
        rules->encrypted = false;
        if(!frame->len) return 0;
        // Polling an idle card is no probe
        if(!unanswered || !scout_is_poll_cmd(frame->data[0])) scout_rules_il_probed(rules);
        return scout_rules_il_short(rules, frame->data[0], unanswered);
    }
    if(rules->encrypted) {
        if(rules->auth == ScoutAuthSent && frame->bits == SCOUT_IL_NR_AR_BITS) {
            rules->auth = ScoutAuthAnswered;
        }
        return 0;
    }

    // Anticollision has no CRC. Unanswered, it is polling or a blind SELECT the watch missed
    const uint8_t cmd = frame->data[0];
    if(scout_is_select_cmd(cmd)) return 0;

    if(!scout_rules_payload(rules, frame)) {
        // A broken frame may have been an AUTH or MF3's RATS; one too long to check was not
        if(scout_is_long(frame)) {
            scout_rules_il_probed(rules);
        } else {
            rules->pass_unsure = true;
            if(scout_rules_sak08(rules)) {
                rules->unresolved |= SCOUT_FILTER_BIT(ScoutFilterIlMf3);
            }
        }
        return 0;
    }

    if(!scout_is_auth_cmd(cmd)) scout_rules_il_probed(rules);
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
        if(scout_rules_sak08(rules)) {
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

// The emulation's aT finishes an AUTH
static void scout_rules_il_tx(ScoutRules* rules, const ScoutFrame* frame) {
    if(frame->bits != SCOUT_IL_AT_BITS || rules->auth == ScoutAuthIdle) return;
    // Still Sent: the chip's own nT, slots after +0, which the reader's OTP 2 lets through
    if(rules->auth != ScoutAuthAnswered) rules->pass_unsure = true;
    rules->auth = ScoutAuthIdle;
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
    // An AUTH still open never got its aT; a REQA still pending, its watch
    if(rules->auth != ScoutAuthIdle) rules->pass_unsure = true;
    rules->auth = ScoutAuthIdle;
    if(rules->otp1_reqa) rules->unresolved |= SCOUT_FILTER_BIT(ScoutFilterIlOtp1);
    rules->otp1_reqa = false;
    rules->poll_gen1 = false;
    if(rules->tp.state == ScoutTpHeld) scout_inc16(&rules->tp_held_polls);
}

static const char* scout_rules_mfc_command_name(uint8_t cmd) {
    switch(cmd) {
    case SCOUT_CMD_READ:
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

// TP just went off: the AUTHs before it were held and ran no pass, so the reader's starts now
static void scout_rules_il_pass_restart(ScoutRules* rules) {
    rules->checks = 0;
    rules->auth_gap = false;
    rules->quiet_polls = 0;
    rules->pass_over = false;
    rules->pass_unsure = false;
}

// Iron Logic selects the card again for each sector it reads, each time with an AUTH: stopping
// at the second would cut its pass short, and the reader rejects the card. Its pass is over, or
// its next poll without an AUTH comes after OTP 2 settled or can't be. TP's guard fails every
// AUTH, so no pass runs: with TP on nothing else comes, and a reader held a second poll went
// round again
static bool scout_rules_il_finished(const ScoutRules* rules) {
    return rules->pass_over || rules->hits[ScoutFilterIlTp] ||
           (rules->tp.state == ScoutTpHeld && rules->tp_held_polls >= 2U) ||
           (rules->auth_gap && (rules->pass_unsure || rules->hits[ScoutFilterIlOtp2]));
}

static uint32_t scout_rules_il_unknown(const ScoutRules* rules) {
    uint32_t unknown = scout_rules_il_pass_clean(rules) ? 0 : SCOUT_FILTER_BIT(ScoutFilterIlOtp2);
    if(!scout_rules_sak08(rules)) {
        unknown |= SCOUT_FILTER_BIT(ScoutFilterIlMf3) | SCOUT_FILTER_BIT(ScoutFilterIlTp);
    }
    // Only the emulation's probe rules TP out. An AUTH held may be a reader's with no filters
    if(rules->tp.state != ScoutTpOff) unknown |= SCOUT_FILTER_BIT(ScoutFilterIlTp);
    return unknown;
}

// With TP on the reader runs no other filter
static bool scout_rules_tp_alone(const ScoutRules* rules) {
    return rules->hits[ScoutFilterIlTp] && rules->tp_sure;
}

typedef struct {
    uint32_t filters;
    uint32_t (*rx)(ScoutRules* rules, const ScoutFrame* frame, bool unanswered);
    void (*tx)(ScoutRules* rules, const ScoutFrame* frame); // NULL: the replies tell nothing
    uint32_t (*watch)(ScoutRules* rules, const ScoutFrame* frame); // NULL: never watched for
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
    // The emulation's aT closes an AUTH, and the watch after its ATQA settles OTP1
    [ScoutReaderIronLogic] =
        {
            .filters = SCOUT_FILTERS_IRONLOGIC,
            .rx = scout_rules_il_rx,
            .tx = scout_rules_il_tx,
            .watch = scout_rules_il_watch,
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
    // As the emulation starts
    rules->tp.state =
        (uint8_t)(reader == ScoutReaderIronLogic ? scout_rules_tp_start(sak) : ScoutTpOff);
}

bool scout_rules_sak08(const ScoutRules* rules) {
    return rules->sak == SCOUT_SAK_MFC_1K;
}

ScoutTpTell scout_rules_tp_tell(size_t bits, uint8_t cmd) {
    if(bits == 7U) {
        // The ones Iron Logic's settings send: any other may be noise
        switch(cmd & 0x7FU) {
        case SCOUT_CMD_REQA:
        case SCOUT_CMD_WUPA:
        case SCOUT_CMD_HALT:
        case SCOUT_CMD_GEN1:
            return ScoutTpTellProbe;
        default:
            return ScoutTpTellNone;
        }
    }
    if(bits < 8U) return ScoutTpTellNone;
    if(!scout_is_auth_cmd(cmd)) return ScoutTpTellProbe;
    // An AUTH cut short of its block can't be placed
    return bits >= 16U ? ScoutTpTellAuth : ScoutTpTellNone;
}

ScoutTp scout_rules_tp_start(uint8_t sak) {
    return sak == SCOUT_SAK_MFC_1K ? ScoutTpOpen : ScoutTpOff;
}

ScoutTp scout_rules_tp_next(ScoutTp tp, ScoutTpTell tell, uint8_t block, uint16_t us) {
    if(tp != ScoutTpOpen && tp != ScoutTpHeld) return tp;
    switch(tell) {
    case ScoutTpTellProbe:
        // A reader held went straight to AUTH: only a probe off the pins, right after the SAK,
        // shows another setting. A later one may be it polling again after its AUTH failed
        return tp == ScoutTpHeld && us == SCOUT_TP_UNTIMED ? tp : ScoutTpOff;
    case ScoutTpTellAuth:
        return block / SCOUT_IL_SECTOR_BLOCKS == SCOUT_IL_TP_SECTOR &&
                       us >= SCOUT_IL_TP_AUTH_MIN_US && us <= SCOUT_IL_TP_AUTH_MAX_US ?
                   ScoutTpSeen :
                   ScoutTpHeld;
    default:
        return tp;
    }
}

bool scout_rules_tp_guarded(const ScoutRules* rules) {
    return rules->tp.state == ScoutTpHeld || rules->tp.state == ScoutTpSeen;
}

bool scout_rules_vendor_ok(uint8_t uid0, uint8_t vendor) {
    return vendor == uid0 || (uid0 == SCOUT_VENDOR_NXP && vendor == SCOUT_VENDOR_MIKRON);
}

uint32_t scout_rules_reader_filters(ScoutReader reader) {
    return scout_reader_rules[reader].filters;
}

uint32_t scout_rules_tag_filters(ScoutReader reader) {
    return scout_rules_reader_filters(reader) & ~SCOUT_FILTERS_DATA;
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

// A whole anticollision or SELECT frame. Anticollision has no CRC: its NVB counts the bytes and
// bits sent
static bool scout_is_select_frame(const ScoutFrame* frame) {
    if(frame->len < 2U || !scout_is_select_cmd(frame->data[0])) return false;
    const uint8_t nvb = frame->data[1];
    if(nvb == SCOUT_NVB_SELECT) return scout_standard_payload(frame) == 7U;
    return nvb >> 4U == frame->bits / 8U && (nvb & 0x0FU) == frame->bits % 8U;
}

// Whether a reader frame asks for more than the UID. A broken one may have. A REQA to the
// selected tag doesn't: a reader that keeps its field on polls again that way. Iron Logic sends
// one too, but its AUTH follows
static bool scout_is_past_uid(const ScoutRules* rules, const ScoutFrame* frame) {
    if(!frame->len) return false;
    const uint8_t cmd = frame->data[0];
    if(scout_is_short(frame, frame->type == ScoutFrameTypeRxUnanswered)) {
        return !scout_is_poll_cmd(cmd);
    }
    if(scout_is_select_frame(frame)) return false;
    // Vizit's Gen1 follows a HALT, where older firmware can't see it
    return cmd != SCOUT_CMD_HALT || !scout_standard_payload(frame) || scout_rules_unseeable(rules);
}

// The watch takes the frame after the emulation's ATQA: the chip never reports it
static bool scout_is_watch_past_uid(const ScoutFrame* frame) {
    ScoutWatchResult watch;
    memcpy(&watch, frame->data, sizeof(watch));
    return watch.lost || watch.seen == ScoutWatchPause || watch.seen == ScoutWatchStray ||
           (watch.bits && !scout_is_select_cmd(watch.data[0]));
}

uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame) {
    const bool polling = scout_is_polling(frame);
    if(rules->frames < UINT32_MAX) rules->frames++;
    // Ours: the emulation's, the watch's and TP's, the last two after a REQA or AUTH counted
    const bool ours = frame->type == ScoutFrameTypeTx || frame->type == ScoutFrameTypeWatch ||
                      frame->type == ScoutFrameTypeTp;
    if(!ours && !polling && rules->commands < UINT32_MAX) {
        rules->commands++;
    }

    const ScoutReaderRules* reader = &scout_reader_rules[rules->reader];
    uint32_t found = 0;
    switch(frame->type) {
    case ScoutFrameTypeRx:
    case ScoutFrameTypeRxUnanswered:
        if(!polling) rules->poll_heard = true;
        // Before a select a broken frame is noise: the Flipper is still on its way there. A whole
        // command isn't: the scan started mid-cycle
        const bool whole = scout_standard_payload(frame) || scout_is_long(frame);
        if((rules->polls || whole) && scout_is_past_uid(rules, frame)) {
            rules->past_uid = true;
        }
        found = reader->rx(rules, frame, frame->type == ScoutFrameTypeRxUnanswered);
        break;
    case ScoutFrameTypeTx:
        if(reader->tx) reader->tx(rules, frame);
        break;
    case ScoutFrameTypeWatch:
        if(scout_is_watch_past_uid(frame)) rules->past_uid = true;
        if(reader->watch) found = reader->watch(rules, frame);
        break;
    case ScoutFrameTypeTp:
        if(reader->filters & SCOUT_FILTER_BIT(ScoutFilterIlTp)) {
            const bool was_off = rules->tp.state == ScoutTpOff;
            memcpy(&rules->tp, frame->data, sizeof(rules->tp));
            if(rules->tp.state == ScoutTpOff && !was_off) scout_rules_il_pass_restart(rules);
            if(rules->tp.state == ScoutTpSeen) {
                rules->tp_sure = !rules->tp.dropped && !rules->garbled && !rules->pre_auth;
                found = scout_rules_hit(rules, ScoutFilterIlTp);
            }
        }
        break;
    case ScoutFrameTypeActivated:
        // Before the poll's state clears: the hook reads the poll that just ended
        if(reader->poll) reader->poll(rules);
        scout_inc16(&rules->polls);
        rules->last_cmd = 0;
        rules->poll_authed = false;
        rules->poll_pages = 0;
        rules->poll_heard = false;
        break;
    default:
        break;
    }
    return found;
}

bool scout_rules_only_uid(const ScoutRules* rules) {
    // Gen1's 40(7) before a select has no CRC to tell it from noise, but it is a filter found
    return rules->polls && !rules->past_uid && !rules->dropped && !scout_rules_found(rules);
}

void scout_rules_uid_wait_over(ScoutRules* rules) {
    rules->uid_waited = true;
}

static bool scout_rules_stopped_at_uid(const ScoutRules* rules) {
    return rules->uid_waited && scout_rules_only_uid(rules);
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
    if(scout_rules_stopped_at_uid(rules)) return 0;
    const ScoutReaderRules* reader = &scout_reader_rules[rules->reader];
    uint32_t unresolved = rules->unresolved;
    if(reader->unknown) unresolved |= reader->unknown(rules);
    if(scout_rules_tp_alone(rules)) unresolved = 0;
    // One seen settles a filter left unresolved
    const uint32_t unknown = scout_rules_unseeable(rules) |
                             (unresolved & ~scout_rules_found(rules));
    return scout_rules_reader_filters(rules->reader) & ~unknown;
}

uint32_t scout_rules_may_check(const ScoutRules* rules) {
    if(scout_rules_stopped_at_uid(rules)) return 0;
    return scout_rules_found(rules) |
           (scout_rules_reader_filters(rules->reader) & ~scout_rules_watched(rules));
}

uint32_t scout_rules_others(const ScoutRules* rules) {
    if(scout_rules_stopped_at_uid(rules)) return 0;
    return (uint32_t)rules->other_count + rules->other_dropped;
}

ScoutVerdict scout_rules_verdict(const ScoutRules* rules) {
    if(!rules->polls) return ScoutVerdictNoReader;
    if(scout_rules_stopped_at_uid(rules)) return ScoutVerdictStoppedAtUid;
    if(rules->auth_failed && !rules->auth_ok) return ScoutVerdictAuthFailed;
    // The reader stops at a failed check, so the filters after it were never run
    if(rules->hits[ScoutFilterVersion] && !rules->version_ok) return ScoutVerdictDumpFailsVersion;
    // A tag taken away mid-poll leaves later filters unseen, which must not read as "none"
    if(!rules->checks) {
        // All that keeps the reader from having stopped at the UID, so say it
        return rules->dropped && !rules->past_uid && !scout_rules_found(rules) ?
                   ScoutVerdictMissedFrames :
                   ScoutVerdictIncomplete;
    }
    // A lost frame may have been the probe of a filter not seen
    if(rules->dropped && !scout_rules_tp_alone(rules) &&
       (scout_rules_watched(rules) & ~scout_rules_found(rules) & ~SCOUT_FILTERS_FIRST_AUTH)) {
        return ScoutVerdictMissedFrames;
    }
    return ScoutVerdictOk;
}

bool scout_rules_conclusive(const ScoutRules* rules) {
    const ScoutVerdict verdict = scout_rules_verdict(rules);
    return verdict == ScoutVerdictOk || verdict == ScoutVerdictStoppedAtUid;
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
    case ScoutVerdictStoppedAtUid:
        return true;
    default:
        // No reader yet, a poll cut short or frames lost: the next polls may still settle it
        return false;
    }
}

const char* scout_rules_command_name(ScoutReader reader, uint8_t cmd) {
    return scout_reader_rules[reader].command_name(cmd);
}
