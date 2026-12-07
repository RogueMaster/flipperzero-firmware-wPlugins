#include "seader_i.h"
#include "ccid_logic.h"
#include "trace_log.h"

#define TAG                  "SeaderCCID"
#define CCID_POWER_SELECT_3V 2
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
    seader_ccid_slot_state(seader_uart, slot)->sequence = 0;
}

static uint8_t seader_ccid_next_sequence(SeaderUartBridge* seader_uart, uint8_t slot) {
    SeaderCcidSlotState* slot_state = seader_ccid_slot_state(seader_uart, slot);
    return seader_ccid_sequence_advance(&slot_state->sequence);
}

static void
    seader_ccid_publish_tx_frame(SeaderUartBridge* seader_uart, const uint8_t* frame, size_t len) {
    if(!seader_uart_tx_enqueue(seader_uart, frame, len)) {
        SEADER_LOG_E(TAG, "Failed to queue CCID frame len=%u", (unsigned)len);
    }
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
    ccid_state->retries = 3;
    ccid_state->t1_unanswered = false;
    ccid_state->ta1_fidi = false;
    ccid_state->cold_reset = false;
    for(size_t slot = 0; slot < SEADER_CCID_SLOT_COUNT; slot++) {
        ccid_state->slots[slot].powered = false;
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
    frame[2 + 6] = seader_ccid_next_sequence(seader_uart, slot);
    frame[2 + 7] = seader_uart->T;
    frame[2 + 8] = 0;
    frame[2 + 9] = 0;

    uint8_t* atr = seader->ATR;
    seader_uart->t1.ifsc = atr[5];

    if(seader_uart->T == 0) {
        // I'm leaving this here for completeness, but it was actually causing ICC_MUTE on the first apdu.
        frame[2 + 10] = 0x11; //atr[2]; //bmFindexDindex
        frame[2 + 11] = 0x00; //bmTCCKST1
        frame[2 + 12] = 0x00; //bGuardTimeT0
        frame[2 + 13] = 0x0a; //bWaitingIntegerT0
        frame[2 + 14] = 0x00; //bClockStop
    } else if(atr[4] == 0xB1 && seader_uart->T == 1) {
        frame[2 + 10] = atr[2]; //bmFindexDindex
        frame[2 + 11] = 0x10; //bmTCCKST1
        frame[2 + 12] = 0xfe; //bGuardTimeT1
        frame[2 + 13] = atr[6]; //bWaitingIntegerT1
        frame[2 + 14] = atr[8]; //bClockStop
        frame[2 + 15] = seader_uart->t1.ifsc; //bIFSC
        frame[2 + 16] = 0x00; //bNadValue
    } else if(seader_uart->T == 1) {
        frame[2 + 10] = seader_ccid_state(seader_uart)->ta1_fidi ? atr[2] : 0x11; //bmFindexDindex
        frame[2 + 11] = 0x10; //bmTCCKST1
        frame[2 + 12] = 0x00; //bGuardTimeT1
        frame[2 + 13] = 0x4d; //atr[6]; //bWaitingIntegerT1
        frame[2 + 14] = 0x00; //atr[8]; //bClockStop
        frame[2 + 15] = seader_uart->t1.ifsc; //bIFSC
        frame[2 + 16] = 0x00; //bNadValue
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
    uint8_t header_len = 2 + 10;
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

size_t seader_ccid_process(Seader* seader, uint8_t* cmd, size_t cmd_len) {
    SeaderUartBridge* seader_uart = seader_ccid_active_uart(seader);
    SeaderWorker* seader_worker = seader->worker;
    CCID_Message message;
    message.consumed = 0;
    SeaderCcidState* ccid_state = seader_ccid_state(seader_uart);

    SEADER_VERBOSE_HEX(FuriLogLevelDebug, TAG, "seader_ccid_process", cmd, cmd_len);

    if(cmd_len == 2) {
        if(cmd[0] == CCID_MESSAGE_TYPE_RDR_TO_PC_NOTIFY_SLOT_CHANGE) {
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
                seader_ccid_reset_slot_sequence(seader_uart, 0);
                seader_ccid_IccPowerOn(seader_uart, 0);
                break;
            case CCID_SLOT_0_CARD_OUT:
                SEADER_VERBOSE_D(TAG, "Card Removed (0)");
                // SAM or not: the next card gets its power on
                ccid_state->slots[0].powered = false;
                if(ccid_state->has_sam && ccid_state->sam_slot == 0) {
                    ccid_state->has_sam = false;
                    ccid_state->retries = 3;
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
                seader_ccid_reset_slot_sequence(seader_uart, 1);
                seader_ccid_IccPowerOn(seader_uart, 1);
                break;
            case CCID_SLOT_1_CARD_OUT:
                SEADER_VERBOSE_D(TAG, "Card Removed (1)");
                // SAM or not: the next card gets its power on
                ccid_state->slots[1].powered = false;
                if(ccid_state->has_sam && ccid_state->sam_slot == 1) {
                    ccid_state->has_sam = false;
                    ccid_state->retries = 3;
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
        // 031516
        SEADER_LOG_W(TAG, "NAK");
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

        if(cmd_len < 2 + 10 + message.dwLength + 1) {
            // Incomplete
            return message.consumed;
        }
        message.consumed += 2 + 10 + message.dwLength + 1;

        if(seader_validate_lrc(cmd, 2 + 10 + message.dwLength + 1) == false) {
            SEADER_LOG_W(
                TAG,
                "Invalid LRC.  Recv: %02x vs Calc: %02x",
                cmd[2 + 10 + message.dwLength],
                seader_calc_lrc(cmd, 2 + 10 + message.dwLength));
            // TODO: Should I respond with an error?
            return message.consumed;
        }

        //0306 81 00000000 0000 0200 01 87
        //0306 81 00000000 0000 0100 01 84
        if(message.bMessageType == CCID_MESSAGE_TYPE_RDR_TO_PC_SLOT_STATUS) {
            uint8_t status = (message.bStatus & BMICCSTATUS_MASK);
            if(status == 0 || status == 1) {
                seader_ccid_IccPowerOn(seader_uart, message.bSlot);
                return message.consumed;
            } else if(status == CCID_ICC_STATUS_NOT_PRESENT) {
                SEADER_LOG_W(TAG, "No ICC is present [retries %d]", ccid_state->retries);
                if(ccid_state->retries-- > 1 && ccid_state->has_sam == false) {
                    furi_delay_ms(100);
                    seader_ccid_GetSlotStatus(seader_uart, ccid_state->retries % 2);
                } else {
                    if(seader_worker->callback) {
                        seader_worker->callback(
                            SeaderWorkerEventSamMissing, seader_worker->context);
                    }
                }
                return message.consumed;
            }
        }

        //0306 80 00000000 0001 42fe 00 38
        if(message.bStatus == 0x41 && message.bError == 0xfe) {
            SEADER_LOG_W(TAG, "card probably upside down");
            ccid_state->has_sam = false;
            if(seader_worker->callback) {
                seader_worker->callback(SeaderWorkerEventSamMissing, seader_worker->context);
            }
            return message.consumed;
        }
        if(message.bStatus == 0x42 && message.bError == 0xfe) {
            SEADER_LOG_W(TAG, "No card");
            if(seader_worker->callback) {
                seader_worker->callback(SeaderWorkerEventSamMissing, seader_worker->context);
            }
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
                return cmd_len;
            }
            // no ATR: one cold reset, a reader can keep the slot active after a failed power on
            if(message.bError == CCID_ERROR_ICC_MUTE && !ccid_state->has_sam &&
               message.bMessageType == CCID_MESSAGE_TYPE_RDR_TO_PC_DATA_BLOCK &&
               !ccid_state->cold_reset) {
                ccid_state->cold_reset = true;
                seader_ccid_IccPowerOff(seader_uart, message.bSlot);
                return cmd_len;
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
            message.consumed = cmd_len;
            if(seader_worker->callback) {
                seader_worker->callback(SeaderWorkerEventSamMissing, seader_worker->context);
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
                    // shown by "Unsupported SAM"
                    seader->ATR_len = MIN((size_t)message.dwLength, sizeof(seader->ATR));
                    memcpy(seader->ATR, message.payload, seader->ATR_len);
                    if(seader_worker->callback) {
                        seader_worker->callback(SeaderWorkerEventSamWrong, seader_worker->context);
                    }
                }
            }
        } else {
            SEADER_LOG_W(TAG, "Unhandled CCID message type %02x", message.bMessageType);
        }
    }

    return message.consumed;
}
