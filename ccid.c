#include "seader_i.h"
#include "ccid_logic.h"
#include "trace_log.h"

#define TAG                      "SeaderCCID"
#define CCID_POWER_SELECT_3V     2
#define CCID_RESPONSE_TIMEOUT_MS 30000U
/* Allow four response windows for slow commands, with a hard end to extensions. */
#define CCID_TOTAL_TIMEOUT_MS    120000U
const uint8_t SAM_ATR[] =
    {0x3b, 0x95, 0x96, 0x80, 0xb1, 0xfe, 0x55, 0x1f, 0xc7, 0x47, 0x72, 0x61, 0x63, 0x65, 0x13};
const uint8_t SAM_ATR2[] = {0x3b, 0x90, 0x96, 0x91, 0x81, 0xb1, 0xfe, 0x55, 0x1f, 0xc7, 0xd4};
//3b95968011fc47726163653c
const uint8_t SAM_ATR3[] = {0x3b, 0x95, 0x96, 0x80, 0x11, 0xfc, 0x47, 0x72, 0x61, 0x63, 0x65, 0x3c};
//3b95978011fc47726163653d
const uint8_t SAM_ATR4[] = {0x3b, 0x95, 0x97, 0x80, 0x11, 0xfc, 0x47, 0x72, 0x61, 0x63, 0x65, 0x3d};

static SeaderCcidState* seader_ccid_state(SeaderUartBridge* seader_uart) {
    return &seader_uart->ccid;
}

static SeaderCcidSlotState* seader_ccid_slot_state(SeaderUartBridge* seader_uart, uint8_t slot) {
    furi_check(slot < SEADER_CCID_SLOT_COUNT);
    return &seader_ccid_state(seader_uart)->slots[slot];
}

static uint8_t seader_ccid_current_slot(SeaderUartBridge* seader_uart) {
    return seader_ccid_state(seader_uart)->sam_slot;
}

static void seader_ccid_reset_slot_sequence(SeaderUartBridge* seader_uart, uint8_t slot) {
    SeaderCcidSlotState* state = seader_ccid_slot_state(seader_uart, slot);
    state->sequence = 0;
    state->pending = false;
}

static uint8_t seader_ccid_next_sequence(SeaderUartBridge* seader_uart, uint8_t slot) {
    SeaderCcidSlotState* slot_state = seader_ccid_slot_state(seader_uart, slot);
    return seader_ccid_sequence_advance(&slot_state->sequence);
}

static void
    seader_ccid_publish_tx_frame(SeaderUartBridge* seader_uart, const uint8_t* frame, size_t len) {
    /* Record what is awaited before the frame is queued: the reply can arrive before this
       thread runs again, and would be dropped as stale. */
    SeaderCcidSlotState* slot = seader_ccid_slot_state(seader_uart, frame[7]);
    const SeaderCcidSlotState previous = *slot;
    slot->lrc_retries = 0;
    slot->pending = true;
    slot->pending_sequence = frame[8];
    switch(frame[2]) {
    case CCID_MESSAGE_TYPE_PC_TO_RDR_ICC_POWER_ON:
    case CCID_MESSAGE_TYPE_PC_TO_RDR_XFR_BLOCK:
        slot->pending_response_type = CCID_MESSAGE_TYPE_RDR_TO_PC_DATA_BLOCK;
        break;
    case CCID_MESSAGE_TYPE_PC_TO_RDR_SET_PARAMETERS:
    case CCID_MESSAGE_TYPE_PC_TO_RDR_GET_PARAMETERS:
        slot->pending_response_type = CCID_MESSAGE_TYPE_RDR_TO_PC_PARAMETERS;
        break;
    default:
        slot->pending_response_type = CCID_MESSAGE_TYPE_RDR_TO_PC_SLOT_STATUS;
        break;
    }
    slot->pending_since_tick = furi_get_tick();
    if(slot->pending_since_tick == 0U) slot->pending_since_tick = 1U;
    slot->pending_first_tick = slot->pending_since_tick;
    seader_trace(
        TAG,
        "tx %02x slot=%u seq=%u t=%lu",
        frame[2],
        frame[7],
        frame[8],
        (unsigned long)slot->pending_since_tick);

    if(!seader_uart_tx_enqueue(seader_uart, frame, len)) {
        SEADER_LOG_E(TAG, "Failed to queue CCID frame len=%u", (unsigned)len);
        *slot = previous;
        if(frame[7] < SEADER_CCID_SLOT_COUNT &&
           frame[2] == CCID_MESSAGE_TYPE_PC_TO_RDR_ICC_POWER_ON) {
            slot->powered = false;
        }
        return;
    }
    if(frame != seader_uart->tx_buf) memcpy(seader_uart->tx_buf, frame, len);
    seader_uart->tx_len = len;
    seader_uart->ccid.nak_retries = 0;
}

static size_t seader_ccid_build_control_frame_lrc(uint8_t* frame, size_t frame_len) {
    return seader_add_lrc(frame, frame_len);
}

static SeaderUartBridge* seader_ccid_active_uart(Seader* seader) {
    furi_check(seader);
    furi_check(seader->worker);
    furi_check(seader->worker->uart);
    return seader->worker->uart;
}

void seader_ccid_IccPowerOn(SeaderUartBridge* seader_uart, uint8_t slot) {
    SeaderCcidSlotState* slot_state = seader_ccid_slot_state(seader_uart, slot);
    if(slot_state->powered) {
        seader_trace(TAG, "power on skipped slot=%u", slot);
        return;
    }
    slot_state->powered = true;

    SEADER_VERBOSE_D(TAG, "Sending Power On (%d)", slot);
    uint8_t frame[2 + 10 + 1] = {0};
    frame[0] = SYNC;
    frame[1] = CTRL;
    frame[2 + 0] = CCID_MESSAGE_TYPE_PC_TO_RDR_ICC_POWER_ON;

    frame[2 + 5] = slot;
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, slot);
    frame[2 + 7] = CCID_POWER_SELECT_3V; //power

    seader_uart->tx_len =
        seader_ccid_build_control_frame_lrc(frame, seader_ccid_control_frame_size(0U));
    seader_ccid_publish_tx_frame(seader_uart, frame, seader_uart->tx_len);
}

void seader_ccid_IccPowerOff(SeaderUartBridge* seader_uart, uint8_t slot) {
    seader_ccid_slot_state(seader_uart, slot)->powered = false;

    SEADER_VERBOSE_D(TAG, "Sending Power Off (%d)", slot);
    uint8_t frame[2 + 10 + 1] = {0};
    frame[0] = SYNC;
    frame[1] = CTRL;
    frame[2 + 0] = CCID_MESSAGE_TYPE_PC_TO_RDR_ICC_POWER_OFF;

    frame[2 + 5] = slot;
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, slot);

    seader_uart->tx_len =
        seader_ccid_build_control_frame_lrc(frame, seader_ccid_control_frame_size(0U));
    seader_ccid_publish_tx_frame(seader_uart, frame, seader_uart->tx_len);
}

void seader_ccid_check_for_sam(SeaderUartBridge* seader_uart) {
    SeaderCcidState* ccid_state = seader_ccid_state(seader_uart);
    ccid_state->has_sam = false; // If someone is calling this, reset sam state
    ccid_state->sam_slot = 0;
    seader_ccid_slot_scan_begin(&ccid_state->scan);
    ccid_state->t1_unanswered = false;
    ccid_state->ta1_fidi = false;
    ccid_state->cold_reset = false;
    ccid_state->nak_retries = 0;
    for(size_t slot = 0; slot < SEADER_CCID_SLOT_COUNT; slot++) {
        ccid_state->slots[slot].powered = false;
        ccid_state->slots[slot].pending = false;
    }
    seader_ccid_GetSlotStatus(seader_uart, 0);
}

void seader_ccid_power_off(SeaderUartBridge* seader_uart) {
    for(uint8_t slot = 0; slot < SEADER_CCID_SLOT_COUNT; slot++) {
        if(seader_ccid_slot_state(seader_uart, slot)->powered) {
            seader_ccid_IccPowerOff(seader_uart, slot);
        }
    }
}

void seader_ccid_GetSlotStatus(SeaderUartBridge* seader_uart, uint8_t slot) {
    SEADER_VERBOSE_D(TAG, "seader_ccid_GetSlotStatus(%d)", slot);
    uint8_t frame[2 + 10 + 1] = {0};
    frame[0] = SYNC;
    frame[1] = CTRL;
    frame[2 + 0] = CCID_MESSAGE_TYPE_PC_TO_RDR_GET_SLOT_STATUS;
    frame[2 + 5] = slot;
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, slot);

    seader_uart->tx_len =
        seader_ccid_build_control_frame_lrc(frame, seader_ccid_control_frame_size(0U));
    seader_ccid_publish_tx_frame(seader_uart, frame, seader_uart->tx_len);
}

void seader_ccid_SetParameters(Seader* seader, uint8_t slot) {
    SeaderUartBridge* seader_uart = seader_ccid_active_uart(seader);
    SEADER_VERBOSE_D(TAG, "seader_ccid_SetParameters(%d)", slot);

    uint8_t payloadLen = 0;
    if(seader_uart->T == 0) {
        payloadLen = 5;
    } else if(seader_uart->T == 1) {
        payloadLen = 7;
    }
    uint8_t frame[2 + 10 + 7 + 1] = {0};
    frame[0] = SYNC;
    frame[1] = CTRL;
    frame[2 + 0] = CCID_MESSAGE_TYPE_PC_TO_RDR_SET_PARAMETERS;
    frame[2 + 1] = payloadLen;
    frame[2 + 5] = slot;
    frame[2 + 7] = seader_uart->T;
    frame[2 + 8] = 0;
    frame[2 + 9] = 0;

    uint8_t* atr = seader->ATR;
    SeaderCcidT1Parameters t1_params = {0};
    if(seader_uart->T == 1U) {
        if(!seader_ccid_t1_parameters_from_atr(atr, seader->ATR_len, &t1_params) ||
           t1_params.crc) {
            SEADER_LOG_E(TAG, "Unsupported or invalid T=1 ATR");
            return;
        }
        seader_uart->t1.ifsc = t1_params.ifsc;
    }
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, slot);

    if(seader_uart->T == 0) {
        // I'm leaving this here for completeness, but it was actually causing ICC_MUTE on the first apdu.
        frame[2 + 10] = 0x11; //atr[2]; //bmFindexDindex
        frame[2 + 11] = 0x00; //bmTCCKST1
        frame[2 + 12] = 0x00; //bGuardTimeT0
        frame[2 + 13] = 0x0a; //bWaitingIntegerT0
        frame[2 + 14] = 0x00; //bClockStop
    } else if(seader_uart->T == 1U) {
        /* An ATR that announces its rate with B1 gets that rate. Any other SAM is tried at
           the default rate first and at the ATR's rate on the retry after a mute SAM. */
        const bool atr_rate = (seader->ATR_len > 4U && atr[4] == 0xB1U) ||
                              seader_uart->ccid.ta1_fidi;
        frame[2 + 10] = atr_rate ? t1_params.fi_di : 0x11U;
        frame[2 + 11] = 0x10U; // T=1, LRC
        frame[2 + 12] = t1_params.guard_time;
        frame[2 + 13] = t1_params.wait_ints;
        frame[2 + 14] = 0U; // Clock stop is not requested
        frame[2 + 15] = t1_params.ifsc;
        frame[2 + 16] = 0U; // NAD
    }

    seader_uart->tx_len =
        seader_ccid_build_control_frame_lrc(frame, seader_ccid_control_frame_size(payloadLen));
    seader_ccid_publish_tx_frame(seader_uart, frame, seader_uart->tx_len);
}

void seader_ccid_GetParameters(SeaderUartBridge* seader_uart) {
    uint8_t frame[2 + 10 + 1] = {0};
    frame[0] = SYNC;
    frame[1] = CTRL;
    frame[2 + 0] = CCID_MESSAGE_TYPE_PC_TO_RDR_GET_PARAMETERS;
    frame[2 + 1] = 0;
    frame[2 + 5] = seader_ccid_current_slot(seader_uart);
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, seader_ccid_current_slot(seader_uart));
    frame[2 + 7] = 0;
    frame[2 + 8] = 0;
    frame[2 + 9] = 0;

    seader_uart->tx_len =
        seader_ccid_build_control_frame_lrc(frame, seader_ccid_control_frame_size(0U));

    seader_ccid_publish_tx_frame(seader_uart, frame, seader_uart->tx_len);
}

void seader_ccid_XfrBlock(SeaderUartBridge* seader_uart, uint8_t* data, size_t len) {
    seader_ccid_XfrBlockToSlot(seader_uart, seader_ccid_current_slot(seader_uart), data, len);
}

void seader_ccid_XfrBlockToSlot(
    SeaderUartBridge* seader_uart,
    uint8_t slot,
    uint8_t* data,
    size_t len) {
    const size_t header_len = SEADER_CCID_HEADER_LEN;
    if(!seader_ccid_payload_fits_frame(len, SEADER_UART_RX_BUF_SIZE, header_len)) {
        SEADER_LOG_E(TAG, "CCID frame too long: %d", (int)(header_len + len));
        return;
    }

    uint8_t* tx_start = (uint8_t*)seader_uart->tx_buf;
    uint8_t* data_addr = (uint8_t*)data;
    bool in_scratchpad = seader_ccid_data_in_scratchpad(
        tx_start, SEADER_UART_RX_BUF_SIZE, header_len, data_addr, len);
    uint8_t* frame;

    if(in_scratchpad) {
        frame = data - header_len;
        seader_uart->tx_len = header_len + len;
        // Shift frame to start of tx_buf for UART worker
        if(frame != seader_uart->tx_buf) {
            memmove(seader_uart->tx_buf, frame, seader_uart->tx_len);
            frame = seader_uart->tx_buf;
        }
    } else {
        frame = seader_uart->tx_buf;
        memset(frame, 0, header_len);
        memcpy(frame + header_len, data, len);
        seader_uart->tx_len = header_len + len;
    }

    frame[0] = SYNC;
    frame[1] = CTRL;
    frame[2 + 0] = CCID_MESSAGE_TYPE_PC_TO_RDR_XFR_BLOCK;
    frame[2 + 1] = (len >> 0) & 0xff;
    frame[2 + 2] = (len >> 8) & 0xff;
    frame[2 + 3] = (len >> 16) & 0xff;
    frame[2 + 4] = (len >> 24) & 0xff;
    frame[2 + 5] = slot;
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, slot);
    frame[2 + 7] = 5;
    frame[2 + 8] = 0;
    frame[2 + 9] = 0;

    seader_uart->tx_len = seader_add_lrc(frame, seader_uart->tx_len);

    seader_ccid_publish_tx_frame(seader_uart, frame, seader_uart->tx_len);
}

static void seader_ccid_fail_pending(Seader* seader, SeaderCcidSlotState* slot) {
    slot->pending = false;
    SeaderUartBridge* uart = seader_ccid_active_uart(seader);
    seader_trace(TAG, "fail pending t=%lu", (unsigned long)furi_get_tick());
    uart->ccid.scan.active = false;
    if(slot == &uart->ccid.slots[uart->ccid.sam_slot] && uart->T == 1)
        seader_t1_reset_link_state(&uart->t1);
    if(!seader_apdu_runner_fail(seader) && seader->worker->callback) {
        seader->worker->callback(SeaderWorkerEventSamMissing, seader->worker->context);
    }
}

/* A slot gave its answer and it was not a SAM. While the slots are being searched that
   moves the search on, and only the last slot reports; at any other time it is the loss of
   the SAM. */
static void seader_ccid_slot_without_sam(
    Seader* seader,
    SeaderCcidSlotState* slot,
    uint8_t slot_index,
    SeaderCcidSlotOutcome outcome) {
    SeaderUartBridge* uart = seader_ccid_active_uart(seader);
    SeaderCcidState* ccid_state = seader_ccid_state(uart);
    seader_trace(
        TAG,
        "slot=%u outcome=%u scan=%u/%u left=%u",
        slot_index,
        outcome,
        ccid_state->scan.active,
        ccid_state->scan.slot,
        ccid_state->scan.passes_left);
    if(!ccid_state->scan.active || ccid_state->has_sam) {
        seader_ccid_fail_pending(seader, slot);
        return;
    }
    slot->pending = false;
    // A card pushed into the other slot during the search is not the slot being asked.
    if(slot_index != ccid_state->scan.slot) return;
    const SeaderCcidScanStep step =
        seader_ccid_slot_scan_next(&ccid_state->scan, outcome, SEADER_CCID_SLOT_COUNT);
    if(step == SeaderCcidScanQuery) {
        ccid_state->t1_unanswered = false;
        ccid_state->ta1_fidi = false;
        ccid_state->cold_reset = false;
        if(ccid_state->scan.pause) furi_delay_ms(100);
        seader_ccid_GetSlotStatus(uart, ccid_state->scan.slot);
    } else if(seader->worker->callback) {
        seader->worker->callback(
            step == SeaderCcidScanWrong ? SeaderWorkerEventSamWrong : SeaderWorkerEventSamMissing,
            seader->worker->context);
    }
}

void seader_ccid_poll_timeouts(Seader* seader, SeaderUartBridge* uart) {
    const uint32_t now = furi_get_tick();
    for(uint8_t i = 0U; i < SEADER_CCID_SLOT_COUNT; ++i) {
        SeaderCcidSlotState* slot = &uart->ccid.slots[i];
        if(seader_ccid_pending_timed_out(
               slot->pending,
               slot->pending_since_tick,
               now,
               furi_ms_to_ticks(CCID_RESPONSE_TIMEOUT_MS)) ||
           seader_ccid_pending_timed_out(
               slot->pending,
               slot->pending_first_tick,
               now,
               furi_ms_to_ticks(CCID_TOTAL_TIMEOUT_MS))) {
            seader_ccid_fail_pending(seader, slot);
        }
    }
}

size_t seader_ccid_process(Seader* seader, uint8_t* cmd, size_t cmd_len) {
    SeaderUartBridge* seader_uart = seader_ccid_active_uart(seader);
    SeaderWorker* seader_worker = seader->worker;
    CCID_Message message;
    message.consumed = 0;
    SeaderCcidState* ccid_state = seader_ccid_state(seader_uart);

    SEADER_VERBOSE_HEX(FuriLogLevelDebug, TAG, "seader_ccid_process", cmd, cmd_len);
    if(cmd_len <= 40U) seader_trace_hex(TAG, "rx", cmd, cmd_len);

    if(cmd_len == 2) {
        if(cmd[0] == CCID_MESSAGE_TYPE_RDR_TO_PC_NOTIFY_SLOT_CHANGE) {
            ccid_state->bridge_seen = true;
            switch(cmd[1] & CCID_SLOT_0_MASK) {
            case 0:
            case 1:
                // No change, no-op
                break;
            case CCID_SLOT_0_CARD_IN:
                SEADER_VERBOSE_D(TAG, "Card Inserted (0)");
                if(ccid_state->has_sam && ccid_state->sam_slot == 0) {
                    break;
                }
                if(seader_ccid_slot_scan_card_in(&ccid_state->scan)) break;
                seader_ccid_reset_slot_sequence(seader_uart, 0);
                seader_ccid_IccPowerOn(seader_uart, 0);
                break;
            case CCID_SLOT_0_CARD_OUT:
                SEADER_VERBOSE_D(TAG, "Card Removed (0)");
                // SAM or not: the next card gets its power on
                ccid_state->slots[0].powered = false;
                // A search leaves its command in flight: the bridge still answers it, and a
                // second command sent now would be lost.
                if(ccid_state->scan.active && !ccid_state->has_sam) break;
                ccid_state->slots[0].pending = false;
                if(ccid_state->has_sam && ccid_state->sam_slot == 0) {
                    ccid_state->has_sam = false;
                    if(seader_worker->callback) {
                        seader_worker->callback(
                            SeaderWorkerEventSamMissing, seader_worker->context);
                    }
                }
                break;
            };

            switch(cmd[1] & CCID_SLOT_1_MASK) {
            case 0:
            case 1:
                // No change, no-op
                break;
            case CCID_SLOT_1_CARD_IN:
                SEADER_VERBOSE_D(TAG, "Card Inserted (1)");
                if(ccid_state->has_sam && ccid_state->sam_slot == 1) {
                    break;
                }
                if(seader_ccid_slot_scan_card_in(&ccid_state->scan)) break;
                seader_ccid_reset_slot_sequence(seader_uart, 1);
                seader_ccid_IccPowerOn(seader_uart, 1);
                break;
            case CCID_SLOT_1_CARD_OUT:
                SEADER_VERBOSE_D(TAG, "Card Removed (1)");
                // SAM or not: the next card gets its power on
                ccid_state->slots[1].powered = false;
                // A search leaves its command in flight: the bridge still answers it, and a
                // second command sent now would be lost.
                if(ccid_state->scan.active && !ccid_state->has_sam) break;
                ccid_state->slots[1].pending = false;
                if(ccid_state->has_sam && ccid_state->sam_slot == 1) {
                    ccid_state->has_sam = false;
                    if(seader_worker->callback) {
                        seader_worker->callback(
                            SeaderWorkerEventSamMissing, seader_worker->context);
                    }
                }
                break;
            };

            return 2;
        }
    }

    while(cmd_len >= 3 && cmd[0] == SYNC && cmd[1] == NAK) {
        uint8_t last_slot = seader_uart->tx_buf[7];
        if(seader_ccid_nak_valid(cmd) && seader_uart->tx_len >= 13U &&
           last_slot < SEADER_CCID_SLOT_COUNT && ccid_state->slots[last_slot].pending &&
           ccid_state->slots[last_slot].pending_sequence == seader_uart->tx_buf[8] &&
           seader_ccid_take_retry(&ccid_state->nak_retries)) {
            if(!seader_uart_tx_enqueue(seader_uart, seader_uart->tx_buf, seader_uart->tx_len)) {
                SEADER_LOG_W(TAG, "NAK retransmit queue full");
            }
        } else {
            SEADER_LOG_W(TAG, "Invalid or repeated NAK");
        }
        cmd += 3;
        cmd_len -= 3;
        message.consumed += 3;
    }

    while(cmd_len > 2 && (cmd[0] != SYNC || cmd[1] != CTRL)) {
        SEADER_LOG_W(TAG, "invalid start: %02x", cmd[0]);
        cmd += 1;
        cmd_len -= 1;
        message.consumed += 1;
    }

    if(cmd_len > 12 && cmd[0] == SYNC && cmd[1] == CTRL) {
        uint8_t* ccid = cmd + 2;
        message.bMessageType = ccid[0];
        message.dwLength = seader_ccid_decode_le32(ccid + 1);
        message.bSlot = ccid[5];
        message.bSeq = ccid[6];
        message.bStatus = ccid[7];
        message.bError = ccid[8];
        message.payload = ccid + 10;

        if(!seader_ccid_rx_length_valid(message.dwLength, SEADER_UART_RX_BUF_SIZE) ||
           message.bSlot >= SEADER_CCID_SLOT_COUNT) {
            SEADER_LOG_W(TAG, "Invalid CCID length or slot");
            return message.consumed + 1U;
        }
        const size_t frame_len = 13U + (size_t)message.dwLength;
        if(cmd_len < frame_len) {
            // Incomplete
            return message.consumed;
        }
        message.consumed += frame_len;

        SeaderCcidSlotState* slot = seader_ccid_slot_state(seader_uart, message.bSlot);
        if(!seader_validate_lrc(cmd, frame_len)) {
            SEADER_LOG_W(
                TAG,
                "Invalid LRC.  Recv: %02x vs Calc: %02x",
                cmd[2 + 10 + message.dwLength],
                seader_calc_lrc(cmd, 2 + 10 + message.dwLength));
            /* Ask the serial bridge for the reply again. Never repeat the
               application command on the strength of a corrupt response. */
            if(message.bMessageType == slot->pending_response_type &&
               seader_ccid_response_matches_pending(
                   slot->pending, slot->pending_sequence, message.bSeq)) {
                const uint8_t nak[] = {SYNC, NAK, SYNC ^ NAK};
                if(!seader_ccid_take_retry(&slot->lrc_retries) ||
                   !seader_uart_tx_enqueue(seader_uart, nak, sizeof(nak))) {
                    seader_ccid_fail_pending(seader, slot);
                }
            }
            return message.consumed;
        }
        ccid_state->bridge_seen = true;

        SeaderCcidReplyDecision reply = seader_ccid_reply_decide(
            slot->pending, slot->pending_sequence, message.bSeq, message.bStatus, message.bError);
        if(reply == SeaderCcidReplyStale) {
            SEADER_LOG_W(TAG, "Stale CCID response");
            return message.consumed;
        }
        if(message.bMessageType != slot->pending_response_type) {
            SEADER_LOG_W(TAG, "Unexpected CCID response type");
            return message.consumed;
        }
        SeaderCcidStatus status = seader_ccid_decode_status(message.bStatus);
        if(reply == SeaderCcidReplyWait) {
            uint32_t now = furi_get_tick();
            if(!seader_ccid_extend_deadline(
                   &slot->pending_since_tick,
                   slot->pending_first_tick,
                   now,
                   furi_ms_to_ticks(CCID_RESPONSE_TIMEOUT_MS),
                   furi_ms_to_ticks(CCID_TOTAL_TIMEOUT_MS))) {
                seader_ccid_fail_pending(seader, slot);
            } else if(message.bSlot == ccid_state->sam_slot && seader_sam_is_starting_up(seader)) {
                seader->sam_startup_tick = now;
            }
            return message.consumed;
        }
        slot->pending = false;
        if(reply == SeaderCcidReplyFailed && message.bError == 0U) {
            SEADER_LOG_W(TAG, "CCID command failed without error code");
            seader_ccid_slot_without_sam(seader, slot, message.bSlot, SeaderCcidSlotMute);
            return message.consumed;
        }

        //0306 80 00000000 0001 42fe 00 38
        if(message.bStatus == 0x41 && message.bError == 0xfe) {
            SEADER_LOG_W(TAG, "card probably upside down");
            ccid_state->has_sam = false;
            seader_ccid_slot_without_sam(seader, slot, message.bSlot, SeaderCcidSlotMute);
            return message.consumed;
        }
        if(message.bStatus == 0x42 && message.bError == 0xfe) {
            SEADER_LOG_W(TAG, "No card");
            seader_ccid_slot_without_sam(seader, slot, message.bSlot, SeaderCcidSlotEmpty);
            return message.consumed;
        }
        if(message.bError != 0) {
            // no answer at the default rate: cold reset, then the Fi/Di of the ATR
            if(message.bError == CCID_ERROR_ICC_MUTE && ccid_state->t1_unanswered &&
               !ccid_state->ta1_fidi) {
                ccid_state->t1_unanswered = false;
                ccid_state->ta1_fidi = true;
                ccid_state->has_sam = false;
                seader_ccid_IccPowerOff(seader_uart, message.bSlot);
                return message.consumed;
            }
            // no ATR: one cold reset, a reader can keep the slot active after a failed power on
            if(message.bError == CCID_ERROR_ICC_MUTE && !ccid_state->has_sam &&
               message.bMessageType == CCID_MESSAGE_TYPE_RDR_TO_PC_DATA_BLOCK &&
               !ccid_state->cold_reset) {
                ccid_state->cold_reset = true;
                seader_ccid_IccPowerOff(seader_uart, message.bSlot);
                return message.consumed;
            }
            switch(message.bError) {
            case CCID_ERROR_ICC_MUTE:
                SEADER_LOG_W(TAG, "CCID error ICC_MUTE");
                break;
            case CCID_ERROR_HW_ERROR:
                SEADER_LOG_W(TAG, "CCID error HW_ERROR");
                break;
            default:
                SEADER_LOG_W(TAG, "Unhandled CCID error %02x", message.bError);
                break;
            }
            seader_ccid_slot_without_sam(seader, slot, message.bSlot, SeaderCcidSlotMute);
            return message.consumed;
        }

        if(message.bMessageType == CCID_MESSAGE_TYPE_RDR_TO_PC_SLOT_STATUS) {
            uint8_t icc_status = status.icc_status;
            if(icc_status == 0U || icc_status == 1U) {
                // the search powers the slot it asked, whatever an earlier attempt left
                if(ccid_state->scan.active && !ccid_state->has_sam) slot->powered = false;
                seader_ccid_IccPowerOn(seader_uart, message.bSlot);
            } else if(icc_status == CCID_ICC_STATUS_NOT_PRESENT) {
                SEADER_LOG_W(TAG, "No ICC is present (%d)", message.bSlot);
                if(ccid_state->scan.active && !ccid_state->has_sam) {
                    seader_ccid_slot_without_sam(seader, slot, message.bSlot, SeaderCcidSlotEmpty);
                } else if(seader_worker->callback) {
                    seader_worker->callback(SeaderWorkerEventSamMissing, seader_worker->context);
                }
            } else if(ccid_state->scan.active && !ccid_state->has_sam) {
                seader_ccid_slot_without_sam(seader, slot, message.bSlot, SeaderCcidSlotMute);
            }
            return message.consumed;
        }

        if(message.bMessageType == CCID_MESSAGE_TYPE_RDR_TO_PC_PARAMETERS) {
            SEADER_VERBOSE_D(TAG, "Got Parameters");
            if(seader_uart->T == 1) {
                // a SAM powered again restarts its T=1 sequence numbers
                seader_t_1_reset(seader_uart);
                ccid_state->t1_unanswered = true;
                seader_t_1_set_IFSD(seader);
            } else {
                seader_worker_send_version(seader);
                if(seader_worker->callback) {
                    seader_worker->callback(SeaderWorkerEventSamPresent, seader_worker->context);
                }
            }
        } else if(message.bMessageType == CCID_MESSAGE_TYPE_RDR_TO_PC_DATA_BLOCK) {
            if(ccid_state->has_sam) {
                if(message.bSlot == ccid_state->sam_slot) {
                    if(seader_uart->T == 0) {
                        seader_worker_process_sam_message(
                            seader, message.payload, message.dwLength);
                    } else if(seader_uart->T == 1) {
                        ccid_state->t1_unanswered = false;
                        seader_recv_t1(seader, &message);
                    }
                } else {
                    SEADER_VERBOSE_D(TAG, "Discarding message on non-sam slot");
                }
            } else {
                if(seader_ccid_payload_matches_exact(
                       message.payload, message.dwLength, SAM_ATR, sizeof(SAM_ATR))) {
                    SEADER_VERBOSE_I(TAG, "SAM ATR!");
                    ccid_state->has_sam = true;
                    ccid_state->sam_slot = message.bSlot;
                    seader->ATR_len = sizeof(SAM_ATR);
                    memcpy(seader->ATR, message.payload, seader->ATR_len);
                    if(seader_uart->T == 0) {
                        seader_ccid_GetParameters(seader_uart);
                    } else if(seader_uart->T == 1) {
                        seader_ccid_SetParameters(seader, ccid_state->sam_slot);
                    }
                } else if(seader_ccid_payload_matches_exact(
                              message.payload, message.dwLength, SAM_ATR2, sizeof(SAM_ATR2))) {
                    SEADER_VERBOSE_I(TAG, "SAM ATR2!");
                    ccid_state->has_sam = true;
                    ccid_state->sam_slot = message.bSlot;
                    seader->ATR_len = sizeof(SAM_ATR2);
                    memcpy(seader->ATR, message.payload, seader->ATR_len);
                    // I don't have an ATR2 to test with
                    seader_ccid_GetParameters(seader_uart);
                } else if(
                    seader_ccid_payload_matches_exact(
                        message.payload, message.dwLength, SAM_ATR3, sizeof(SAM_ATR3)) ||
                    seader_ccid_payload_matches_exact(
                        message.payload, message.dwLength, SAM_ATR4, sizeof(SAM_ATR4))) {
                    SEADER_VERBOSE_I(
                        TAG,
                        "SAM ATR%d!",
                        seader_ccid_payload_matches_exact(
                            message.payload, message.dwLength, SAM_ATR4, sizeof(SAM_ATR4)) ?
                            4 :
                            3);
                    ccid_state->has_sam = true;
                    ccid_state->sam_slot = message.bSlot;
                    seader->ATR_len = sizeof(SAM_ATR3);
                    memcpy(seader->ATR, message.payload, seader->ATR_len);
                    if(seader_uart->T == 0) {
                        seader_ccid_GetParameters(seader_uart);
                    } else if(seader_uart->T == 1) {
                        seader_ccid_SetParameters(seader, ccid_state->sam_slot);
                    }
                } else {
                    SEADER_LOG_W(TAG, "Unknown ATR");
                    // shown by "Unsupported SAM": the first one met, if the other slot
                    // holds no SAM either
                    if(!ccid_state->scan.active || !ccid_state->scan.other_card) {
                        seader->ATR_len = MIN((size_t)message.dwLength, sizeof(seader->ATR));
                        memcpy(seader->ATR, message.payload, seader->ATR_len);
                    }
                    if(ccid_state->scan.active) {
                        seader_ccid_slot_without_sam(
                            seader, slot, message.bSlot, SeaderCcidSlotOtherCard);
                    } else if(seader_worker->callback) {
                        seader_worker->callback(SeaderWorkerEventSamWrong, seader_worker->context);
                    }
                }
                if(ccid_state->has_sam) ccid_state->scan.active = false;
            }
        } else {
            SEADER_LOG_W(TAG, "Unhandled CCID message type %02x", message.bMessageType);
        }
    }

    return message.consumed;
}
