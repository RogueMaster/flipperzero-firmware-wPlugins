#ifdef SEADER_HOST_TEST
#include "lib/host_tests/t_1_host_env.h"
#else
#include "sam_api.h"
#include "t_1.h"
#include "trace_log.h"
#endif

#include "t_1_logic.h"
#include "ccid_logic.h"
#if defined(SEADER_USB_TEST_TRACE_UART) && !defined(SEADER_HOST_TEST)
#include "usb_test_bridge.h"
#endif

#define TAG                     "Seader:T=1"
#define SEADER_T1_MAX_FRAME_LEN (3U + SEADER_T1_IFS_MAX + 1U)
#define SEADER_T1_RETRY_LIMIT   2U

_Static_assert(
    SEADER_CCID_HEADER_LEN + SEADER_T1_MAX_FRAME_LEN + 1U <= SEADER_UART_RX_BUF_SIZE,
    "T=1 and CCID headers and both LRC bytes must fit");

static SeaderT1State* seader_t1_state(SeaderUartBridge* seader_uart) {
    return &seader_uart->t1;
}

static uint8_t seader_next_dpcb(SeaderUartBridge* seader_uart) {
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    uint8_t next_pcb = seader_t1_next_pcb(t1->send_pcb);
    t1->send_pcb = next_pcb;
    return t1->send_pcb;
}

static SeaderUartBridge* seader_t1_active_uart(Seader* seader) {
    furi_check(seader);
    furi_check(seader->worker);
    furi_check(seader->worker->uart);
    return seader->worker->uart;
}

void seader_t_1_reset(SeaderUartBridge* seader_uart) {
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    t1->nad = 0x00;
    if(t1->ifsc == 0 || t1->ifsc > SEADER_T1_IFS_MAX) {
        t1->ifsc = SEADER_T1_IFS_DEFAULT;
    }
    t1->ifsd = SEADER_T1_IFS_DEFAULT;
    t1->ifsd_pending = 0;
    seader_t1_reset_link_state(t1);
}

void seader_t_1_set_IFSD(Seader* seader) {
    SeaderUartBridge* seader_uart = seader_t1_active_uart(seader);
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    uint8_t frame[5];
    uint8_t frame_len = 0;
    /* Negotiate the largest host receive size we support so chained responses stay predictable. */
    uint8_t requested_ifsd = SEADER_T1_IFS_MAX;

    frame[0] = t1->nad;
    frame[1] = SEADER_T1_PCB_S_BLOCK | SEADER_T1_S_BLOCK_IFS;
    frame[2] = 0x01;
    t1->ifsd_pending = requested_ifsd;
    frame[3] = requested_ifsd;
    frame_len = 4;

    frame_len = seader_add_lrc(frame, frame_len);
    seader_ccid_XfrBlock(seader_uart, frame, frame_len);
}

static void seader_t_1_IFSD_response(Seader* seader, uint8_t ifs_value) {
    SeaderUartBridge* seader_uart = seader_t1_active_uart(seader);
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    uint8_t frame[5];
    uint8_t frame_len = 0;

    frame[0] = t1->nad;
    frame[1] = 0xE0 | SEADER_T1_S_BLOCK_IFS;
    frame[2] = 0x01;
    frame[3] = ifs_value;
    frame_len = 4;

    frame_len = seader_add_lrc(frame, frame_len);
    seader_ccid_XfrBlock(seader_uart, frame, frame_len);
}

static void seader_t_1_WTX_response(Seader* seader, uint8_t multiplier) {
    SeaderUartBridge* seader_uart = seader_t1_active_uart(seader);
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    uint8_t frame[5];
    uint8_t frame_len = 0;

    frame[0] = t1->nad;
    frame[1] = 0xE0 | SEADER_T1_S_BLOCK_WTX;
    frame[2] = 0x01;
    frame[3] = multiplier;
    frame_len = 4;

    frame_len = seader_add_lrc(frame, frame_len);
    seader_ccid_XfrBlock(seader_uart, frame, frame_len);
}

static void seader_t1_send_control(SeaderUartBridge* uart, uint8_t pcb) {
    uint8_t frame[4] = {uart->t1.nad, pcb, 0, 0};
    seader_add_lrc(frame, 3U);
    seader_ccid_XfrBlock(uart, frame, sizeof(frame));
}

void seader_send_t1_chunk(SeaderUartBridge* uart, uint8_t pcb, uint8_t* chunk, size_t len) {
    if(len > SEADER_T1_IFS_MAX) return;
    /* CCID also keeps this frame in place for serial NAK recovery. The APDU
       may already be part of the same buffer, including the header area. */
    uint8_t* frame = uart->tx_buf + SEADER_CCID_HEADER_LEN;
    if(len) memmove(frame + 3, chunk, len);
    frame[0] = uart->t1.nad;
    frame[1] = pcb;
    frame[2] = (uint8_t)len;
    size_t frame_len = seader_add_lrc(frame, 3U + len);
    seader_ccid_XfrBlock(uart, frame, frame_len);
}

bool seader_send_get_response(SeaderUartBridge* uart, uint8_t le) {
    uint8_t command[] = {0x00, 0xC0, 0x00, 0x00, le};
    if(uart->T == 1) return seader_send_t1(uart, command, sizeof(command));
    seader_ccid_XfrBlock(uart, command, sizeof(command));
    return true;
}

bool seader_send_t1(SeaderUartBridge* seader_uart, uint8_t* apdu, size_t len) {
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    uint8_t ifsc = t1->ifsc;

    if(ifsc == 0 || ifsc > SEADER_T1_IFS_MAX) {
        ifsc = SEADER_T1_IFS_DEFAULT;
    }

    if(!apdu || !len || t1->resynch_pending) return false;
    if(t1->tx_buffer && (apdu != bit_buffer_get_data(t1->tx_buffer) ||
                         t1->tx_buffer_offset >= bit_buffer_get_size_bytes(t1->tx_buffer))) {
        return false;
    }
    if(t1->tx_buffer == NULL) {
        bool in_scratchpad =
            seader_t1_apdu_in_scratchpad(seader_uart->tx_buf, SEADER_UART_RX_BUF_SIZE, apdu);
        if(in_scratchpad &&
           len > sizeof(seader_uart->tx_buf) - (size_t)(apdu - seader_uart->tx_buf)) {
            return false;
        }
        t1->retries = 0;

        if(in_scratchpad && len <= ifsc) {
            seader_send_t1_chunk(seader_uart, seader_next_dpcb(seader_uart), apdu, len);
            t1->last_tx_len = len;
            return true;
        }

        t1->tx_buffer = bit_buffer_alloc(len);
        if(t1->tx_buffer == NULL) {
#ifndef SEADER_HOST_TEST
            SEADER_LOG_E(TAG, "T=1 transmit buffer unavailable");
#endif
            return false;
        }
        bit_buffer_copy_bytes(t1->tx_buffer, apdu, len);
        t1->tx_buffer_offset = 0;
    }

    size_t total_len = bit_buffer_get_size_bytes(t1->tx_buffer);
    size_t remaining = total_len - t1->tx_buffer_offset;
    size_t copy_length = seader_t1_chunk_length(total_len, t1->tx_buffer_offset, ifsc);
    uint8_t* chunk = (uint8_t*)bit_buffer_get_data(t1->tx_buffer) + t1->tx_buffer_offset;

    uint8_t pcb;
    if(remaining > ifsc) {
        pcb = seader_next_dpcb(seader_uart) | SEADER_T1_PCB_I_BLOCK_MORE;
    } else {
        pcb = seader_next_dpcb(seader_uart);
    }

    seader_send_t1_chunk(seader_uart, pcb, chunk, copy_length);
    t1->last_tx_len = copy_length;
    t1->tx_buffer_offset += copy_length;
    return true;
}

static uint8_t* seader_t1_retry_frame(SeaderUartBridge* uart) {
    SeaderT1State* t1 = &uart->t1;
    uint8_t* frame = uart->tx_buf + SEADER_CCID_HEADER_LEN;
    if(t1->last_tx_len > SEADER_T1_IFS_MAX || frame[0] != t1->nad || frame[1] != t1->send_pcb ||
       !seader_t1_validate_block(frame, t1->last_tx_len + 4U)) {
        return NULL;
    }
    return frame;
}

static void seader_t1_abort(Seader* seader, SeaderHfReadFailureReason reason, const char* detail) {
    seader_t1_reset_link_state(&seader_t1_active_uart(seader)->t1);
    if(!seader_apdu_runner_fail(seader))
        seader_abort_active_read_with_reason(seader, reason, detail);
}

static bool seader_t1_retransmit(SeaderUartBridge* uart) {
    SeaderT1State* t1 = &uart->t1;
    if(t1->tx_buffer) {
        size_t end = t1->tx_buffer_offset;
        size_t size = bit_buffer_get_size_bytes(t1->tx_buffer);
        if(end > size || end < t1->last_tx_len) return false;
        uint8_t pcb = t1->send_pcb;
        if(end < size) pcb |= SEADER_T1_PCB_I_BLOCK_MORE;
        uint8_t* bytes = (uint8_t*)bit_buffer_get_data(t1->tx_buffer);
        seader_send_t1_chunk(uart, pcb, bytes + (end - t1->last_tx_len), t1->last_tx_len);
    } else {
        uint8_t* frame = seader_t1_retry_frame(uart);
        if(!frame) return false;
        seader_ccid_XfrBlock(uart, frame, t1->last_tx_len + 4U);
    }
    return true;
}

bool seader_recv_t1(Seader* seader, CCID_Message* message) {
    SeaderUartBridge* seader_uart = seader_t1_active_uart(seader);
    SeaderWorker* seader_worker = seader->worker;
    SeaderT1State* t1 = seader_t1_state(seader_uart);
    uint8_t* apdu = NULL;
    size_t apdu_len = 0;

    if(t1->resynch_pending) {
        /* Never reissue the application command after losing synchronization. */
        bool confirmed = message->dwLength == 4 && seader_t1_validate_block(message->payload, 4) &&
                         message->payload[1] ==
                             (SEADER_T1_PCB_S_BLOCK | SEADER_T1_S_BLOCK_RESPONSE_BIT);
        seader_t1_abort(
            seader,
            SeaderHfReadFailureReasonProtocolError,
            confirmed ? NULL : "SAM resync failed");
        return false;
    }

    SeaderT1Action action =
        seader_t1_handle_block(t1, message->payload, message->dwLength, &apdu, &apdu_len);
#if defined(SEADER_USB_TEST_TRACE_UART) && !defined(SEADER_HOST_TEST)
    const uint8_t t1_note[] = {
        (uint8_t)action,
        (uint8_t)message->dwLength,
        t1->send_pcb,
        t1->recv_pcb,
        t1->rx_buffer ? 1U : 0U,
        t1->tx_buffer ? 1U : 0U,
    };
    seader_test_bridge_event(6U, t1_note, sizeof(t1_note));
#endif

    if(action == SeaderT1ActionRetransmit || action == SeaderT1ActionSendNak ||
       action == SeaderT1ActionWrongSequence) {
        if(++t1->retries > SEADER_T1_RETRY_LIMIT) {
            seader_t1_reset_link_state(t1);
            t1->resynch_pending = true;
            seader_t1_send_control(seader_uart, SEADER_T1_PCB_S_BLOCK | SEADER_T1_S_BLOCK_RESYNCH);
            return false;
        }
    } else if(
        action == SeaderT1ActionSendMoreData || action == SeaderT1ActionSendAck ||
        action == SeaderT1ActionDeliverAPDU) {
        t1->retries = 0;
    }

    /* Preserve the single-block retry image only if a control frame would
       overwrite it. A normal request/reply needs no dynamic transmit buffer. */
    if(!t1->tx_buffer && t1->last_tx_len &&
       (action == SeaderT1ActionSendNak || action == SeaderT1ActionWrongSequence ||
        action == SeaderT1ActionSendIFSResponse || action == SeaderT1ActionSendWTXResponse)) {
        uint8_t* frame = seader_t1_retry_frame(seader_uart);
        if(!frame) {
            seader_t1_abort(seader, SeaderHfReadFailureReasonProtocolError, NULL);
            return false;
        }
        t1->tx_buffer = bit_buffer_alloc(t1->last_tx_len);
        if(!t1->tx_buffer) {
            action = SeaderT1ActionResourceExhausted;
        } else {
            bit_buffer_copy_bytes(t1->tx_buffer, frame + 3U, t1->last_tx_len);
            t1->tx_buffer_offset = t1->last_tx_len;
        }
    }

    /* Keep transport decisions here so host tests exercise the same action-to-wire mapping. */
    switch(action) {
    case SeaderT1ActionDeliverAPDU:
        if(t1->rx_buffer != NULL) {
            BitBuffer* completed = t1->rx_buffer;
            t1->rx_buffer = NULL;
            seader_worker_process_sam_message(seader, apdu, apdu_len);
            bit_buffer_free(completed);
            return true;
        }
        return seader_worker_process_sam_message(seader, apdu, apdu_len);

    case SeaderT1ActionSendAck:
    case SeaderT1ActionSendNak:
    case SeaderT1ActionWrongSequence: {
        uint8_t error = action == SeaderT1ActionSendAck ? 0 :
                        action == SeaderT1ActionSendNak ? 1 :
                                                          2;
        seader_t1_send_control(seader_uart, SEADER_T1_PCB_R_BLOCK | (t1->recv_pcb >> 2) | error);
        return false;
    }

    case SeaderT1ActionSendIFSResponse:
        seader_t_1_IFSD_response(seader, apdu[0]);
        return false;

    case SeaderT1ActionSendWTXResponse:
        seader_t_1_WTX_response(seader, apdu[0]);
        return false;

    case SeaderT1ActionSendResynchResponse:
        seader_t1_reset_link_state(t1);
        seader_t1_send_control(
            seader_uart, SEADER_T1_PCB_S_BLOCK | SEADER_T1_S_BLOCK_RESPONSE_BIT);
        return false;

    case SeaderT1ActionSendVersion:
        seader_worker_send_version(seader);
        if(seader_worker->callback) {
            seader_worker->callback(SeaderWorkerEventSamPresent, seader_worker->context);
        }
        return false;

    case SeaderT1ActionSendMoreData:
        if(!seader_send_t1(
               seader_uart,
               (uint8_t*)bit_buffer_get_data(t1->tx_buffer),
               bit_buffer_get_size_bytes(t1->tx_buffer))) {
            seader_t1_abort(seader, SeaderHfReadFailureReasonResourceExhausted, NULL);
        }
        return false;

    case SeaderT1ActionRetransmit:
        if(!seader_t1_retransmit(seader_uart)) {
            seader_t1_abort(seader, SeaderHfReadFailureReasonProtocolError, NULL);
        }
        return false;

    case SeaderT1ActionResourceExhausted:
        SEADER_LOG_W(TAG, "T=1 chained APDU allocation failed");
        seader_t1_abort(seader, SeaderHfReadFailureReasonResourceExhausted, NULL);
        return false;

    case SeaderT1ActionNone:
        return true;

    case SeaderT1ActionError:
    default:
        SEADER_LOG_W(TAG, "T=1 error or unhandled action %d", action);
        seader_t1_abort(seader, SeaderHfReadFailureReasonProtocolError, NULL);
        return false;
    }
}
