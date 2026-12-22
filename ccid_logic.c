#include "ccid_logic.h"

#include <string.h>

bool seader_ccid_t1_parameters_from_atr(
    const uint8_t* atr,
    size_t atr_len,
    SeaderCcidT1Parameters* out) {
    if(!atr || !out || atr_len < 2U) return false;
    SeaderCcidT1Parameters result = {
        .fi_di = 0x11U,
        .guard_time = 0U,
        .wait_ints = 0x4DU,
        .ifsc = 0x20U,
        .crc = false,
    };
    size_t offset = 2U;
    uint8_t presence = atr[1] >> 4U;
    uint8_t protocol = 0U;
    uint8_t group = 1U;
    bool t1_seen = false;
    bool edc_seen = false;
    do {
        if(presence & 1U) {
            if(offset >= atr_len) return false;
            const uint8_t ta = atr[offset++];
            if(group == 1U)
                result.fi_di = ta;
            else if(group > 2U && protocol == 1U)
                result.ifsc = ta;
        }
        if(presence & 2U) {
            if(offset >= atr_len) return false;
            const uint8_t tb = atr[offset++];
            if(group > 2U && protocol == 1U) result.wait_ints = tb;
        }
        if(presence & 4U) {
            if(offset >= atr_len) return false;
            const uint8_t tc = atr[offset++];
            if(group == 1U)
                result.guard_time = tc == 0xFFU ? 0U : tc;
            else if(group > 2U && protocol == 1U && !edc_seen) {
                if(tc > 1U) return false;
                result.crc = tc == 1U;
                edc_seen = true;
            }
        }
        if(!(presence & 8U)) break;
        if(offset >= atr_len) return false;
        const uint8_t td = atr[offset++];
        protocol = td & 0x0FU;
        if(protocol == 1U) t1_seen = true;
        presence = td >> 4U;
        group++;
    } while(group < 8U);
    if(!t1_seen || result.ifsc == 0U || result.ifsc == 0xFFU) return false;
    *out = result;
    return true;
}

uint8_t seader_ccid_sequence_advance(uint8_t* sequence) {
    return (*sequence)++;
}

void seader_ccid_slot_scan_begin(SeaderCcidSlotScan* scan) {
    *scan = (SeaderCcidSlotScan){.active = true, .passes_left = 2U, .restarts_left = 3U};
}

bool seader_ccid_slot_scan_card_in(SeaderCcidSlotScan* scan) {
    if(!scan->active) return false;
    scan->card_arrived = true;
    return true;
}

SeaderCcidScanStep seader_ccid_slot_scan_next(
    SeaderCcidSlotScan* scan,
    SeaderCcidSlotOutcome outcome,
    uint8_t slot_count) {
    scan->pause = false;
    if(outcome != SeaderCcidSlotEmpty) scan->card_seen = true;
    if(outcome == SeaderCcidSlotOtherCard) scan->other_card = true;
    if(scan->card_arrived) {
        scan->card_arrived = false;
        if(scan->restarts_left > 0U) {
            // what the slots answered before the card went in no longer counts
            scan->restarts_left--;
            scan->slot = 0U;
            scan->passes_left = 2U;
            scan->card_seen = false;
            scan->other_card = false;
            scan->pause = true;
            return SeaderCcidScanQuery;
        }
    }
    if(scan->slot + 1U < slot_count) {
        scan->slot++;
        return SeaderCcidScanQuery;
    }
    if(!scan->card_seen && scan->passes_left > 1U) {
        scan->passes_left--;
        scan->slot = 0U;
        scan->pause = true;
        return SeaderCcidScanQuery;
    }
    scan->active = false;
    return scan->other_card ? SeaderCcidScanWrong : SeaderCcidScanMissing;
}

bool seader_ccid_payload_fits_frame(size_t payload_len, size_t uart_buf_size, size_t header_len) {
    if(header_len >= uart_buf_size) {
        return false;
    }
    return payload_len < uart_buf_size - header_len;
}

bool seader_ccid_data_in_scratchpad(
    const uint8_t* tx_buf,
    size_t tx_buf_size,
    size_t header_len,
    const uint8_t* data,
    size_t payload_len) {
    uintptr_t offset = (uintptr_t)data - (uintptr_t)tx_buf;
    return offset >= header_len && offset <= tx_buf_size && payload_len <= tx_buf_size - offset;
}

SeaderCcidStatus seader_ccid_decode_status(uint8_t status) {
    SeaderCcidStatus decoded = {
        .icc_status = status & 0x03,
        .command_status = (SeaderCcidDecodedCommandStatus)((status >> 6) & 0x03),
    };
    return decoded;
}

SeaderCcidReplyDecision seader_ccid_reply_decide(
    bool pending,
    uint8_t expected_seq,
    uint8_t response_seq,
    uint8_t status,
    uint8_t error) {
    if(!seader_ccid_response_matches_pending(pending, expected_seq, response_seq)) {
        return SeaderCcidReplyStale;
    }
    SeaderCcidStatus decoded = seader_ccid_decode_status(status);
    if(decoded.command_status == SeaderCcidDecodedCommandStatusTimeExtension) {
        return SeaderCcidReplyWait;
    }
    if(decoded.command_status != SeaderCcidDecodedCommandStatusProcessed || error != 0U) {
        return SeaderCcidReplyFailed;
    }
    return SeaderCcidReplySuccess;
}

uint32_t seader_ccid_decode_le32(const uint8_t bytes[4]) {
    return ((uint32_t)bytes[0]) | ((uint32_t)bytes[1] << 8U) | ((uint32_t)bytes[2] << 16U) |
           ((uint32_t)bytes[3] << 24U);
}

bool seader_ccid_rx_length_valid(uint32_t payload_len, size_t capacity) {
    return capacity >= 13U && payload_len <= capacity - 13U;
}

bool seader_ccid_take_retry(uint8_t* retries) {
    if(*retries >= 2U) return false;
    ++*retries;
    return true;
}

bool seader_ccid_extend_deadline(
    uint32_t* started,
    uint32_t first,
    uint32_t now,
    uint32_t timeout,
    uint32_t total_timeout) {
    if(!started || !first || seader_ccid_pending_timed_out(true, *started, now, timeout) ||
       seader_ccid_pending_timed_out(true, first, now, total_timeout))
        return false;
    *started = now ? now : 1U;
    return true;
}

bool seader_ccid_nak_valid(const uint8_t bytes[3]) {
    return bytes && (uint8_t)(bytes[0] ^ bytes[1] ^ bytes[2]) == 0U;
}

bool seader_ccid_response_matches_pending(bool pending, uint8_t expected_seq, uint8_t response_seq) {
    return pending && expected_seq == response_seq;
}

size_t seader_ccid_find_frame_start(
    const uint8_t* data,
    size_t len,
    uint8_t sync,
    uint8_t ctrl,
    uint8_t nak) {
    size_t i = 0;

    while(i + 1 < len) {
        if(i + 2 < len && data[i] == sync && data[i + 1] == nak) {
            i += 3;
            continue;
        }

        if(data[i] == sync && data[i + 1] == ctrl) {
            return i;
        }

        i++;
    }

    return len;
}

bool seader_ccid_pending_timed_out(
    bool pending,
    uint32_t pending_since_tick,
    uint32_t now_tick,
    uint32_t timeout_ticks) {
    if(!pending || timeout_ticks == 0 || pending_since_tick == 0) {
        return false;
    }

    return (now_tick - pending_since_tick) > timeout_ticks;
}

SeaderCcidDataRoute seader_ccid_route_data_block(
    bool has_sam,
    uint8_t sam_slot,
    uint8_t message_slot,
    uint8_t protocol_t) {
    if(!has_sam) {
        return SeaderCcidDataRouteAtrRecognition;
    }

    if(message_slot != sam_slot) {
        return SeaderCcidDataRouteWrongSlotError;
    }

    if(protocol_t == 0) {
        return SeaderCcidDataRouteSamT0;
    }

    return SeaderCcidDataRouteSamT1;
}

bool seader_ccid_payload_matches_exact(
    const uint8_t* payload,
    size_t payload_len,
    const uint8_t* expected,
    size_t expected_len) {
    if(!payload || !expected || payload_len != expected_len) {
        return false;
    }

    return memcmp(payload, expected, expected_len) == 0;
}

size_t seader_ccid_control_frame_size(size_t payload_len) {
    return 2U + 10U + payload_len;
}
