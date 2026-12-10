#include "scout_rules.h"

#include <string.h>

#define SCOUT_CMD_READ        (0x30)
#define SCOUT_CMD_FAST_READ   (0x3A)
#define SCOUT_CMD_PWD_AUTH    (0x1B)
#define SCOUT_CMD_HALT        (0x50)
#define SCOUT_CMD_GET_VERSION (0x60)
#define SCOUT_CMD_WRITE       (0xA2)

#define SCOUT_OTP_PAGE (3U)

// Tag replies to PWD_AUTH: PACK + CRC, or a 4-bit NAK
#define SCOUT_PACK_BITS (32U)
#define SCOUT_NAK_BITS  (4U)

static void scout_inc16(uint16_t* counter) {
    if(*counter < UINT16_MAX) (*counter)++;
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

// Payload length of a whole frame with a good CRC_A, else 0
static size_t scout_standard_payload(const ScoutFrame* frame) {
    if(frame->bits % 8U) return 0;
    const size_t len = frame->bits / 8U;
    // A frame longer than we keep is never one of the commands the rules match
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

static bool scout_is_zero(const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        if(data[i]) return false;
    }
    return true;
}

static uint32_t scout_rules_rx(ScoutRules* rules, const ScoutFrame* frame) {
    rules->auth_pending = false;

    // A short frame while the card is selected (normal emulation ignores it)
    if(frame->bits < 8U) {
        if(frame->len) scout_other_add(rules, frame->data[0], true);
        return 0;
    }

    const size_t payload = scout_standard_payload(frame);
    if(!payload) return 0;

    const uint8_t* cmd = frame->data;
    uint32_t found = 0;
    switch(cmd[0]) {
    case SCOUT_CMD_READ:
    case SCOUT_CMD_FAST_READ:
        scout_inc16(&rules->reads);
        break;
    case SCOUT_CMD_PWD_AUTH:
        rules->auth_pending = true;
        break;
    case SCOUT_CMD_HALT:
        break;
    case SCOUT_CMD_GET_VERSION:
        found = scout_rules_hit(rules, ScoutFilterVersion);
        break;
    case SCOUT_CMD_WRITE:
        // The write alone is the probe: a tag that refuses it goes idle, so the read-back
        // that follows never reaches the emulation
        if(payload == 6U && cmd[1] == SCOUT_OTP_PAGE && scout_is_zero(&cmd[2], 4U)) {
            found = scout_rules_hit(rules, ScoutFilterOtp);
        } else {
            scout_other_add(rules, cmd[0], false);
        }
        break;
    default:
        scout_other_add(rules, cmd[0], false);
        break;
    }
    return found;
}

static void scout_rules_tx(ScoutRules* rules, const ScoutFrame* frame) {
    if(!rules->auth_pending) return;
    rules->auth_pending = false;
    if(frame->bits == SCOUT_PACK_BITS) {
        scout_inc16(&rules->auth_ok);
    } else if(frame->bits == SCOUT_NAK_BITS) {
        scout_inc16(&rules->auth_failed);
    }
}

void scout_rules_reset(ScoutRules* rules, bool version_ok) {
    memset(rules, 0, sizeof(*rules));
    rules->version_ok = version_ok;
}

uint32_t scout_rules_feed(ScoutRules* rules, const ScoutFrame* frame) {
    if(rules->frames < UINT32_MAX) rules->frames++;

    uint32_t found = 0;
    switch(frame->type) {
    case ScoutFrameTypeRx:
        found = scout_rules_rx(rules, frame);
        break;
    case ScoutFrameTypeTx:
        scout_rules_tx(rules, frame);
        break;
    case ScoutFrameTypeActivated:
        scout_inc16(&rules->polls);
        rules->auth_pending = false;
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

ScoutVerdict scout_rules_verdict(const ScoutRules* rules) {
    if(!rules->polls) return ScoutVerdictNoReader;
    if(rules->auth_failed && !rules->auth_ok) return ScoutVerdictAuthFailed;
    // The reader stops at a failed check, so the filters after it were never run
    if(rules->hits[ScoutFilterVersion] && !rules->version_ok) return ScoutVerdictDumpFailsVersion;
    if(!rules->reads && !scout_rules_found(rules)) return ScoutVerdictNoRead;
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
    case 0xA0:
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
