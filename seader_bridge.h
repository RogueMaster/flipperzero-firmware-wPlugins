#pragma once

#include <stdlib.h> // malloc
#include <stdint.h> // uint32_t
#include <stdarg.h> // __VA_ARGS__
#include <string.h>
#include <stdio.h>

#include <furi.h>
#include <furi_hal.h>

#include "t_1_logic.h"
#include "uart_tx_logic.h"
#include "ccid_logic.h"

// https://ww1.microchip.com/downloads/en/DeviceDoc/00001561C.pdf
#define SEADER_UART_RX_BUF_SIZE (272)
#define SEADER_CCID_SLOT_COUNT  (2U)

typedef struct BitBuffer BitBuffer;
typedef struct SeaderWorker SeaderWorker;
typedef struct Seader Seader;

typedef struct {
    uint8_t uart_ch;
    uint8_t flow_pins;
    uint8_t baudrate_mode;
    uint32_t baudrate;
} SeaderUartConfig;

typedef struct {
    uint8_t protocol;
} SeaderUartState;

typedef struct {
    bool powered;
    /* CCID sequence counter for this slot. */
    uint8_t sequence;
    bool pending;
    uint8_t pending_sequence;
    uint8_t pending_response_type;
    uint8_t lrc_retries;
    uint32_t pending_since_tick;
    uint32_t pending_first_tick;
} SeaderCcidSlotState;

typedef struct {
    bool has_sam;
    uint8_t sam_slot;
    /* The search for a SAM across the slots. */
    SeaderCcidSlotScan scan;
    /* A valid frame has come from the bridge since the last search began: its supply is up.
       Written by the UART thread, read by the start scene. */
    volatile bool bridge_seen;
    /* T=1 parameters set, no block from the SAM yet. */
    bool t1_unanswered;
    /* Fi/Di from the ATR, after no answer at the default. */
    bool ta1_fidi;
    /* Power off sent after a mute power on. */
    bool cold_reset;
    uint8_t nak_retries;
    SeaderCcidSlotState slots[SEADER_CCID_SLOT_COUNT];
} SeaderCcidState;

struct SeaderUartBridge {
    Seader* owner;
    SeaderUartConfig cfg;
    SeaderUartConfig cfg_new;

    FuriThread* thread;
    FuriThread* tx_thread;

    FuriStreamBuffer* rx_stream;
    volatile bool rx_overflow;
    FuriMessageQueue* tx_queue;
    FuriHalSerialHandle* serial_handle;

    SeaderUartState st;

    uint8_t tx_buf[SEADER_UART_RX_BUF_SIZE];
    size_t tx_len;

    // T=0 or T=1
    uint8_t T;
    SeaderCcidState ccid;
    SeaderT1State t1;
};

typedef struct SeaderUartBridge SeaderUartBridge;
