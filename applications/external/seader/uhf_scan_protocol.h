#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SEADER_UHF_SCAN_FRAME_MAX 64U
#ifndef SEADER_UHF_SCAN_EPC_MAX
#define SEADER_UHF_SCAN_EPC_MAX 32U
#endif

typedef enum {
    SeaderUhfScanEventNone,
    SeaderUhfScanEventTag,
    SeaderUhfScanEventStop,
    SeaderUhfScanEventError,
} SeaderUhfScanEventType;

typedef struct {
    SeaderUhfScanEventType type;
    // Points into the parser and remains valid until the next feed or reset.
    const uint8_t* epc;
    uint8_t epc_len;
    int8_t rssi;
    uint8_t error_code;
} SeaderUhfScanEvent;

typedef struct {
    uint8_t frame[SEADER_UHF_SCAN_FRAME_MAX];
    uint8_t used;
    uint32_t invalid_frames;
} SeaderUhfScanParser;

void seader_uhf_scan_parser_reset(SeaderUhfScanParser* parser);
SeaderUhfScanEventType seader_uhf_scan_parser_feed(
    SeaderUhfScanParser* parser,
    uint8_t byte,
    SeaderUhfScanEvent* event);
