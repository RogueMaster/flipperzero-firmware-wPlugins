#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    SEADER_CCID_HEADER_LEN = 12U
};

bool seader_ccid_take_retry(uint8_t* retries);
bool seader_ccid_extend_deadline(
    uint32_t* started,
    uint32_t first,
    uint32_t now,
    uint32_t timeout,
    uint32_t total_timeout);

typedef enum {
    SeaderCcidDecodedCommandStatusProcessed = 0,
    SeaderCcidDecodedCommandStatusFailed = 1,
    SeaderCcidDecodedCommandStatusTimeExtension = 2,
} SeaderCcidDecodedCommandStatus;

typedef struct {
    uint8_t icc_status;
    SeaderCcidDecodedCommandStatus command_status;
} SeaderCcidStatus;

typedef enum {
    SeaderCcidReplyStale,
    SeaderCcidReplyWait,
    SeaderCcidReplyFailed,
    SeaderCcidReplySuccess,
} SeaderCcidReplyDecision;

typedef struct {
    uint8_t fi_di;
    uint8_t guard_time;
    uint8_t wait_ints;
    uint8_t ifsc;
    bool crc;
} SeaderCcidT1Parameters;

bool seader_ccid_t1_parameters_from_atr(
    const uint8_t* atr,
    size_t atr_len,
    SeaderCcidT1Parameters* out);

typedef enum {
    SeaderCcidDataRouteSamT0 = 0,
    SeaderCcidDataRouteSamT1 = 1,
    SeaderCcidDataRouteAtrRecognition = 2,
    SeaderCcidDataRouteWrongSlotError = 3,
} SeaderCcidDataRoute;

uint8_t seader_ccid_sequence_advance(uint8_t* sequence);
bool seader_ccid_retry_slot_status(uint8_t* retries, bool has_sam);
bool seader_ccid_payload_fits_frame(size_t payload_len, size_t uart_buf_size, size_t header_len);
bool seader_ccid_data_in_scratchpad(
    const uint8_t* tx_buf,
    size_t tx_buf_size,
    size_t header_len,
    const uint8_t* data,
    size_t payload_len);
SeaderCcidStatus seader_ccid_decode_status(uint8_t status);
SeaderCcidReplyDecision seader_ccid_reply_decide(
    bool pending,
    uint8_t expected_seq,
    uint8_t response_seq,
    uint8_t status,
    uint8_t error);
uint32_t seader_ccid_decode_le32(const uint8_t bytes[4]);
bool seader_ccid_rx_length_valid(uint32_t payload_len, size_t capacity);
bool seader_ccid_nak_valid(const uint8_t bytes[3]);
bool seader_ccid_response_matches_pending(bool pending, uint8_t expected_seq, uint8_t response_seq);
size_t seader_ccid_find_frame_start(
    const uint8_t* data,
    size_t len,
    uint8_t sync,
    uint8_t ctrl,
    uint8_t nak);
bool seader_ccid_pending_timed_out(
    bool pending,
    uint32_t pending_since_tick,
    uint32_t now_tick,
    uint32_t timeout_ticks);
SeaderCcidDataRoute seader_ccid_route_data_block(
    bool has_sam,
    uint8_t sam_slot,
    uint8_t message_slot,
    uint8_t protocol_t);
bool seader_ccid_payload_matches_exact(
    const uint8_t* payload,
    size_t payload_len,
    const uint8_t* expected,
    size_t expected_len);
size_t seader_ccid_control_frame_size(size_t payload_len);
