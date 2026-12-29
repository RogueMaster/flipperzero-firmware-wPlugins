/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sniff_capture.h"
#include "sniff_packed_decode.h"

#define SNIFF_PACKED_DIV 32U

typedef struct {
    uint32_t capacity_bytes;
    uint32_t transferred_bytes;
    uint32_t elapsed_cycles;
    uint32_t spi_status;
    uint32_t drained_bytes;
    uint32_t active_cr1;
    uint32_t active_cr2;
    uint32_t active_dma_ccr;
    uint32_t active_dmamux;
    uint32_t stop_status;
    bool spi_restored;
    bool dma_restored;
    bool pins_held;
    bool tim2_untouched;
    bool clock_pin_restored;
} SniffPackedStats;

#define SNIFF_PACKED_LOSSES 8U
typedef enum {
    SniffPackedLossBacklog,
    SniffPackedLossCopy,
    SniffPackedLossStall,
    SniffPackedLossHardware,
    SniffPackedLossTail
} SniffPackedLossCause;
typedef struct {
    uint64_t sample;
    uint32_t skipped_bytes;
    uint8_t cause;
} SniffPackedLoss;
typedef struct {
    uint64_t produced_bytes, consumed_bytes, discarded_bytes, unprocessed_bytes;
    uint64_t raw_start_sample, copy_cycles, decode_cycles, active_decode_cycles;
    uint32_t elapsed_ms, overruns, max_backlog_bytes, backlog_limit_bytes;
    uint32_t max_poll_cycles, max_copy_cycles, max_feed_cycles, feed_calls;
    uint32_t validate_cycles, finish_cycles;
    SniffPackedLoss losses[SNIFF_PACKED_LOSSES], last_loss;
    uint8_t loss_count;
    SniffStopReason stop_reason;
    bool timeline_valid;
} SniffPackedLiveStats;
uint64_t sniff_packed_cursor_update(
    SniffDmaCursor* cursor,
    uint32_t capacity,
    uint32_t remaining,
    uint32_t cycles);
/* Samples the receiver output with SPI1 and circular DMA, and decodes it until
 * cancelled() or a full trace. NFC/SPI1 must already be acquired, the ST25R3916
 * in transparent mode, and the NFC handle deinitialized. SPI, DMA and pins are
 * restored before every return.
 * PB3 (external pin 5) carries the SPI1 clock and must be left disconnected;
 * NFC SCLK (PA5) stays high.
 * The raw samples left in the ring are its last lap in time order, not the whole
 * session. count and remaining are bytes; high, edges and max_run are samples. */
bool sniff_capture_packed_live(
    uint8_t* allocation,
    uint32_t capacity,
    SniffCaptureStats* capture,
    SniffPackedStats* packed,
    SniffPackedStream* stream,
    SniffPackedLiveStats* live,
    bool (*cancelled)(void*),
    void* context);
