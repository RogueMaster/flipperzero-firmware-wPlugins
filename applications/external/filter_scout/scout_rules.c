#include "scout_rules.h"

#include <string.h>

#define SCOUT_CMD_PWD_AUTH    (0x1B)
#define SCOUT_CMD_HALT        (0x50)
#define SCOUT_CMD_GET_VERSION (0x60)
#define SCOUT_CMD_COMP_WRITE  (0xA0)
#define SCOUT_CMD_WRITE       (0xA2)

// 7-bit frames
#define SCOUT_CMD_REQA (0x26)
#define SCOUT_CMD_GEN1 (0x40) // the Gen1 backdoor wake-up
#define SCOUT_CMD_WUPA (0x52)

#define SCOUT_OTP_PAGE (3U)

// Tag replies to PWD_AUTH: PACK + CRC, or a 4-bit NAK
#define SCOUT_PACK_BITS (32U)
#define SCOUT_ACK_BITS  (4U)
#define SCOUT_ACK       (0x0AU)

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

static uint16_t scout_crc_a(const uint8_t* data, size_t len) {
    uint16_t crc = 0x6363;
    for(size_t i = 0; i < len; i++) {
        uint8_t byte = data[i] ^ (uint8_t)crc;
        byte ^= (uint8_t)(byte << 4);
        crc = (crc >> 8) ^ ((uint16_t)byte << 8) ^ ((uint16_t)byte << 3) ^ (byte >> 4);
    }
    return crc;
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

static uint32_t scout_rules_short(ScoutRules* rules, uint8_t cmd, bool unanswered) {
    if(cmd == SCOUT_CMD_GEN1) return scout_rules_hit(rules, ScoutFilterGen1);
    // REQA or WUPA to a sleeping tag is the reader polling, not probing
    if(unanswered && (cmd == SCOUT_CMD_REQA || cmd == SCOUT_CMD_WUPA)) return 0;
    scout_other_add(rules, cmd, true);
    return 0;
}

// unanswered: sent while the tag was halted or idle, so no reply follows
static uint32_t scout_rules_rx(ScoutRules* rules, const ScoutFrame* frame, bool unanswered) {
    const uint8_t prev = rules->last_cmd;
    rules->last_cmd = 0;

    // 7 bits on air. The chip may hand an unanswered one over as 8 bits with bit 8 clear
    const bool short_frame = frame->bits < 8U || (unanswered && frame->bits == 8U && frame->len &&
                                                  !(frame->data[0] & 0x80U));
    // Never a COMP_WRITE's data half: a NAKed part 1 leaves prev set, and 40(7) may follow it
    if(short_frame) return frame->len ? scout_rules_short(rules, frame->data[0], unanswered) : 0;

    // The data half of a COMP_WRITE, not a command
    if(prev == SCOUT_CMD_COMP_WRITE) return 0;

    // Longer than kept, so its CRC can't be checked: still a command the reader sent
    if(frame->bits % 8U == 0 && frame->bits > SCOUT_FRAME_DATA_MAX * 8U) {
        scout_other_add(rules, frame->data[0], false);
        return 0;
    }

    const size_t payload = scout_standard_payload(frame);
    if(!payload) {
        scout_inc16(&rules->garbled);
        return 0;
    }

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

void scout_rules_reset(ScoutRules* rules, bool version_ok, bool sees_unanswered) {
    memset(rules, 0, sizeof(*rules));
    rules->version_ok = version_ok;
    rules->sees_unanswered = sees_unanswered;
}

uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame) {
    if(rules->frames < UINT32_MAX) rules->frames++;

    uint32_t found = 0;
    switch(frame->type) {
    case ScoutFrameTypeRx:
        found = scout_rules_rx(rules, frame, false);
        break;
    case ScoutFrameTypeRxUnanswered:
        found = scout_rules_rx(rules, frame, true);
        break;
    case ScoutFrameTypeTx:
        scout_rules_tx(rules, frame);
        break;
    case ScoutFrameTypeActivated:
        scout_inc16(&rules->polls);
        rules->last_cmd = 0;
        rules->poll_authed = false;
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

uint32_t scout_rules_watched(const ScoutRules* rules) {
    // Gen1's probe comes after a HALT: without unanswered frames it shows only if sent to an
    // active tag, so not seeing it proves nothing
    if(rules->sees_unanswered) return SCOUT_FILTERS_ALL;
    return SCOUT_FILTERS_ALL & ~SCOUT_FILTER_BIT(ScoutFilterGen1);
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

const char* scout_rules_command_name(uint8_t cmd) {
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
