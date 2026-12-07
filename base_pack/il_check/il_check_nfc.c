#include "il_check_nfc.h"

#include <furi.h>
#include <furi_hal.h>
#include <drivers/st25r3916.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>

#define TAG "IlNfc"

#define IL_NFC_RAW_MAX     (32U)
// Bound on one HAL wait, so a stuck chip ends the run instead of hanging it
#define IL_NFC_EVENT_MS    (50U)
// A reader run with a 10-byte UID and the REQA retry is 29 entries
#define IL_NFC_TRACE_MAX   (32U)
#define IL_NFC_TRACE_BYTES (9U)

typedef enum {
    IlTraceTx,
    IlTraceRx,
    IlTraceSilent,
    IlTracePause,
    IlTraceError,
} IlTraceKind;

typedef struct {
    uint32_t at;
    uint16_t bits; // cycles held for a pause
    uint8_t kind;
    uint8_t data[IL_NFC_TRACE_BYTES];
} IlTraceEntry;

// Frames are kept in RAM and logged once the field is off: logging between the ATQA and the
// SELECT would stretch the gap the reader keeps short
static struct {
    uint8_t raw[IL_NFC_RAW_MAX];
    uint32_t rx_end_at;
    uint32_t rx_to_tx; // taken at transmit time: the reply to come overwrites rx_end_at
    bool failed;
    IlTraceEntry trace[IL_NFC_TRACE_MAX];
    size_t trace_len;
} il_nfc;

static void il_nfc_trace_add(IlTraceKind kind, const uint8_t* data, size_t bits) {
    if(il_nfc.trace_len >= IL_NFC_TRACE_MAX) return;
    IlTraceEntry* entry = &il_nfc.trace[il_nfc.trace_len++];
    entry->at = DWT->CYCCNT;
    entry->kind = kind;
    entry->bits = bits;
    if(data) memcpy(entry->data, data, MIN((bits + 7) / 8, IL_NFC_TRACE_BYTES));
}

bool il_nfc_acquire(void) {
    il_nfc.trace_len = 0;
    return furi_hal_nfc_acquire() == FuriHalNfcErrorNone;
}

void il_nfc_release(void) {
    furi_hal_nfc_release();
}

static void il_nfc_wait_block_tx(void) {
    while(furi_hal_nfc_timer_block_tx_is_running()) {
        FuriHalNfcEvent event = furi_hal_nfc_poller_wait_event(IL_NFC_EVENT_MS);
        if(event & (FuriHalNfcEventTimerBlockTxExpired | FuriHalNfcEventTimeout)) break;
    }
    furi_hal_nfc_timer_block_tx_stop();
}

bool il_nfc_field_on(void) {
    il_nfc.failed = false;
    if(furi_hal_nfc_low_power_mode_stop() != FuriHalNfcErrorNone) {
        // It registered the IRQ callback before the oscillator failed: a second one would crash
        furi_hal_nfc_low_power_mode_start();
        FURI_LOG_E(TAG, "NFC oscillator did not start");
        il_nfc.failed = true;
        return false;
    }
    furi_hal_nfc_set_mode(FuriHalNfcModePoller, FuriHalNfcTechIso14443a);
    furi_hal_nfc_poller_field_on();
    furi_hal_nfc_timer_block_tx_start_us(ISO14443_3A_GUARD_TIME_US);
    il_nfc_wait_block_tx();
    return true;
}

void il_nfc_field_off(uint32_t off_ms) {
    furi_hal_nfc_reset_mode();
    furi_hal_nfc_low_power_mode_start();
    furi_delay_ms(off_ms);
}

bool il_nfc_failed(void) {
    return il_nfc.failed;
}

// Same flow as nfc_poller_trx_state_machine(), with a bounded wait
static IlNfcReply il_nfc_exchange(uint32_t fwt_fc, BitBuffer* rx) {
    bit_buffer_reset(rx);
    bool tx_end = false;
    bool rx_start = false;

    while(true) {
        FuriHalNfcEvent event = furi_hal_nfc_poller_wait_event(IL_NFC_EVENT_MS);
        if(event & FuriHalNfcEventTimeout) {
            furi_hal_nfc_timer_fwt_stop();
            il_nfc_trace_add(IlTraceError, NULL, 0);
            if(rx_start) return IlNfcReplyError;
            il_nfc.failed = true;
            return IlNfcReplyFail;
        }
        if((event & FuriHalNfcEventTxEnd) && !tx_end) {
            tx_end = true;
            furi_hal_nfc_timer_fwt_start(fwt_fc);
            furi_hal_nfc_timer_block_tx_start_us(ISO14443_3A_POLL_POLL_MIN_US);
        }
        if(!tx_end) continue;
        if(event & (FuriHalNfcEventRxStart | FuriHalNfcEventRxEnd)) {
            rx_start = true;
            furi_hal_nfc_timer_fwt_stop();
        }
        if(event & FuriHalNfcEventRxEnd) {
            il_nfc.rx_end_at = DWT->CYCCNT;
            furi_hal_nfc_timer_block_tx_stop();
            furi_hal_nfc_timer_block_tx_start(ISO14443_3A_FDT_POLL_FC);
            size_t bits = 0;
            if(furi_hal_nfc_poller_rx(il_nfc.raw, sizeof(il_nfc.raw), &bits) !=
               FuriHalNfcErrorNone) {
                bits = 0;
            }
            il_nfc_trace_add(bits ? IlTraceRx : IlTraceError, il_nfc.raw, bits);
            if(!bits) return IlNfcReplyError;
            bit_buffer_copy_bits(rx, il_nfc.raw, bits);
            return IlNfcReplyData;
        }
        if((event & FuriHalNfcEventTimerFwtExpired) && !rx_start) {
            il_nfc_trace_add(IlTraceSilent, NULL, 0);
            return IlNfcReplyNone;
        }
    }
}

// Ends the last exchange's frame wait and drops its stale FWT flag, which would read as silence
static void il_nfc_tx_begin(const uint8_t* data, size_t bits) {
    furi_hal_nfc_trx_reset();
    il_nfc_wait_block_tx();
    furi_hal_nfc_event_start();
    il_nfc_trace_add(IlTraceTx, data, bits);
    il_nfc.rx_to_tx = DWT->CYCCNT - il_nfc.rx_end_at;
}

IlNfcReply il_nfc_reqa(BitBuffer* rx) {
    static const uint8_t reqa = 0x26;
    il_nfc_tx_begin(&reqa, 7);
    furi_hal_nfc_iso14443a_poller_trx_short_frame(FuriHalNfcaShortFrameAllReq);
    return il_nfc_exchange(IL_NFC_FWT_FC, rx);
}

IlNfcReply il_nfc_trx(const BitBuffer* tx, BitBuffer* rx, uint32_t fwt_fc) {
    const uint8_t* data = bit_buffer_get_data(tx);
    const size_t bits = bit_buffer_get_size(tx);
    il_nfc_tx_begin(data, bits);
    furi_hal_nfc_poller_tx(data, bits);
    return il_nfc_exchange(fwt_fc, rx);
}

void il_nfc_pause(uint32_t width_cycles) {
    const FuriHalSpiBusHandle* handle = &furi_hal_spi_bus_handle_nfc;
    il_nfc_wait_block_tx();

    // Detach the IRQ line, as furi_hal_nfc_transparent_mode_enter() does
    furi_hal_gpio_disable_int_callback(&gpio_nfc_irq_rfid_pull);
    st25r3916_direct_cmd(handle, ST25R3916_CMD_TRANSPARENT_MODE);
    // CS is pulled up so the chip stays transparent; MOSI becomes a GPIO driving the modulator
    furi_hal_spi_bus_handle_deinit(handle);

    FURI_CRITICAL_ENTER();
    const uint32_t start = DWT->CYCCNT;
    furi_hal_gpio_write(&gpio_spi_r_mosi, true);
    while(DWT->CYCCNT - start < width_cycles) {
    }
    furi_hal_gpio_write(&gpio_spi_r_mosi, false);
    const uint32_t held = DWT->CYCCNT - start;
    FURI_CRITICAL_EXIT();

    // The next CS low leaves transparent mode
    furi_hal_spi_bus_handle_init(handle);
    furi_hal_gpio_disable_int_callback(&gpio_nfc_irq_rfid_pull); // drops an edge latched meanwhile
    furi_hal_gpio_enable_int_callback(&gpio_nfc_irq_rfid_pull);

    il_nfc_trace_add(IlTracePause, NULL, held);
}

uint32_t il_nfc_rx_to_tx_cycles(void) {
    return il_nfc.rx_to_tx;
}

void il_nfc_trace_dump(const char* title) {
    // At info level the frames would cost ~0.35 s per test in blocking serial writes
    if(furi_log_get_level() < FuriLogLevelDebug) {
        il_nfc.trace_len = 0;
        return;
    }

    FuriString* line = furi_string_alloc();
    const uint32_t per_us = furi_hal_cortex_instructions_per_microsecond();
    const uint32_t t0 = il_nfc.trace_len ? il_nfc.trace[0].at : 0;

    FURI_LOG_D(TAG, "== %s", title);
    for(size_t i = 0; i < il_nfc.trace_len; i++) {
        const IlTraceEntry* entry = &il_nfc.trace[i];
        furi_string_printf(line, "%7lu us ", (entry->at - t0) / per_us);
        switch(entry->kind) {
        case IlTraceTx:
        case IlTraceRx:
            furi_string_cat_str(line, entry->kind == IlTraceTx ? ">> " : "<< ");
            for(size_t b = 0; b < MIN((entry->bits + 7U) / 8U, IL_NFC_TRACE_BYTES); b++) {
                furi_string_cat_printf(line, "%02X ", entry->data[b]);
            }
            if(entry->bits % 8) furi_string_cat_printf(line, "(%u bits)", entry->bits);
            break;
        case IlTraceSilent:
            furi_string_cat_str(line, "<< --");
            break;
        case IlTracePause:
            furi_string_cat_printf(
                line, "~~ pause %u cycles (%lu ns)", entry->bits, entry->bits * 1000 / per_us);
            break;
        default:
            furi_string_cat_str(line, "<< rx error / no data");
            break;
        }
        FURI_LOG_D(TAG, "%s", furi_string_get_cstr(line));
    }
    il_nfc.trace_len = 0;
    furi_string_free(line);
}
