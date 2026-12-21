#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The M100 sometimes pauses in the middle of a reply: the first bytes arrive on time and
   the rest about 590 ms after the command (measured on every command type). Anything sent
   during the pause is swallowed, so a reply that has started is waited out. */
#define SEADER_UHF_REPLY_STALL_MS 800U

static inline uint32_t seader_uhf_reply_timeout_ms(size_t bytes_received, uint32_t silent_ms) {
    return bytes_received ? SEADER_UHF_REPLY_STALL_MS : silent_ms;
}

uint8_t seader_uhf_frame_checksum(const uint8_t* data, size_t len);
bool seader_uhf_build_frame(
    uint8_t command,
    const uint8_t* payload,
    size_t payload_len,
    uint8_t* frame_out,
    size_t frame_out_cap,
    size_t* frame_out_len);
bool seader_uhf_try_parse_frame(
    const uint8_t* stream,
    size_t stream_len,
    uint8_t expected_type,
    uint8_t expected_cmd,
    uint8_t* payload,
    size_t payload_cap,
    size_t* payload_len);
