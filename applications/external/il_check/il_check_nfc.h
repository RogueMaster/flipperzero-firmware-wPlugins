#pragma once

#include <furi_hal_nfc.h>
#include <toolbox/bit_buffer.h>

// Direct ISO14443-A poller on furi_hal_nfc, step by step, plus the lone RF pause the IronLogic
// CP-Z-2 (mod. MF-I) reader sends after the ATQA. Call everything from the thread that called
// il_nfc_acquire(): the HAL mutex and its events belong to that thread.

/** 1 ms for REQA and the select steps. */
#define IL_NFC_FWT_FC (FURI_HAL_NFC_CARRIER_HZ / 1000U)

/** One Miller pause: 32/fc, 2.36 us. */
#define IL_NFC_PAUSE_FC (32U)

typedef enum {
    IlNfcReplyNone, /**< silent until the frame wait time ran out */
    IlNfcReplyData, /**< a frame, maybe a short one (ACK/NACK) */
    IlNfcReplyError, /**< the card started answering but no data came out */
    IlNfcReplyFail, /**< the HAL never reported the end of TX, or of the wait */
} IlNfcReply;

bool il_nfc_acquire(void);
void il_nfc_release(void);

/** Field on, then wait the 5 ms guard time. */
bool il_nfc_field_on(void);
/** Field off and wait, so the card loses power. */
void il_nfc_field_off(uint32_t off_ms);
/** The field did not come on, or the HAL timed out, since the last il_nfc_field_on(). */
bool il_nfc_failed(void);

IlNfcReply il_nfc_reqa(BitBuffer* rx);
IlNfcReply il_nfc_trx(const BitBuffer* tx, BitBuffer* rx, uint32_t fwt_fc);

/** Field off for width_cycles and nothing else, driven through transparent mode. */
void il_nfc_pause(uint32_t width_cycles);

/** Cycles from the end of the last reply to the start of the last transmit. */
uint32_t il_nfc_rx_to_tx_cycles(void);

/** At log level debug, log every frame since the last dump, timed from the first one. */
void il_nfc_trace_dump(const char* title);
