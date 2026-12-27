// SPDX-License-Identifier: GPL-3.0-only
#include "mt_serial.h"
#include "mt_prof.h"

#include <expansion/expansion.h>
#include <furi_hal_power.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>

#define TAG "MtSerial"

struct MtSerial {
    FuriStreamBuffer* rx_stream;
    FuriThreadId rx_thread;
    uint32_t rx_flag;
    FuriHalSerialHandle* handle;
    Expansion* expansion;
    uint8_t rx_chunk[FURI_HAL_SERIAL_DMA_BUFFER_SIZE]; // the interrupt's, not on its stack
};

// Interrupt context. DMA receives; this runs when the line goes quiet (the end of a burst
// of frames) or the DMA buffer is half or all full, and passes the bytes on in one piece:
// the worker wakes once a burst, not once a byte.
static void mt_serial_rx_callback(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    size_t data_len,
    void* ctx) {
    MtSerial* serial = ctx;
    uint32_t t0 = mt_prof_start();
    if(event & (FuriHalSerialRxEventFrameError | FuriHalSerialRxEventNoiseError |
                FuriHalSerialRxEventOverrunError | FuriHalSerialRxEventParityError)) {
        MT_PROF_COUNT(rx_errors, 1); // (cleared by the report; the framer skips what was lost)
    }
    if(event & (FuriHalSerialRxEventData | FuriHalSerialRxEventIdle)) {
        uint8_t* chunk = serial->rx_chunk;
        const size_t room = sizeof(serial->rx_chunk);
        while(data_len) {
            size_t n = furi_hal_serial_dma_rx(handle, chunk, data_len < room ? data_len : room);
            if(!n) break;
            data_len -= n;
            size_t sent = furi_stream_buffer_send(serial->rx_stream, chunk, n, 0);
            if(sent < n) MT_PROF_COUNT(rx_dropped, n - sent);
        }
        furi_thread_flags_set(serial->rx_thread, serial->rx_flag);
    }
    mt_prof_end(MtProfIsr, t0);
}

MtSerial* mt_serial_alloc(FuriStreamBuffer* rx_stream, FuriThreadId rx_thread, uint32_t rx_flag) {
    MtSerial* serial = malloc(sizeof(MtSerial));
    serial->rx_stream = rx_stream;
    serial->rx_thread = rx_thread;
    serial->rx_flag = rx_flag;
    serial->handle = NULL;
    serial->expansion = NULL;
    return serial;
}

void mt_serial_free(MtSerial* serial) {
    furi_check(serial);
    mt_serial_close(serial);
    free(serial);
}

bool mt_serial_open(MtSerial* serial, uint32_t baud) {
    furi_check(serial);
    if(serial->handle) return true;

    // The expansion service listens on this USART for expansion modules; it has to let go first.
    serial->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(serial->expansion);

    serial->handle = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!serial->handle) {
        FURI_LOG_E(TAG, "USART busy");
        expansion_enable(serial->expansion);
        furi_record_close(RECORD_EXPANSION);
        serial->expansion = NULL;
        return false;
    }

    // Power the add-on from pin 1. Never switched off by the app (see README).
    if(!furi_hal_power_is_otg_enabled()) {
        furi_hal_power_enable_otg();
    }

    furi_hal_serial_init(serial->handle, baud);
    // Errors reported, for the report is what clears them: an overrun (bytes that came before
    // the DMA was ready, with the radio already talking) would otherwise hold the receiver.
    furi_hal_serial_dma_rx_start(serial->handle, mt_serial_rx_callback, serial, true);
    FURI_LOG_I(TAG, "open at %lu baud", baud);
    return true;
}

void mt_serial_close(MtSerial* serial) {
    furi_check(serial);
    if(serial->handle) {
        furi_hal_serial_dma_rx_stop(serial->handle);
        furi_hal_serial_deinit(serial->handle);
        furi_hal_serial_control_release(serial->handle);
        serial->handle = NULL;
    }
    if(serial->expansion) {
        expansion_enable(serial->expansion);
        furi_record_close(RECORD_EXPANSION);
        serial->expansion = NULL;
    }
}

void mt_serial_set_baud(MtSerial* serial, uint32_t baud) {
    furi_check(serial);
    if(!serial->handle) return;
    furi_hal_serial_set_br(serial->handle, baud);
    FURI_LOG_I(TAG, "now at %lu baud", baud);
}

void mt_serial_write(MtSerial* serial, const uint8_t* data, size_t len) {
    furi_check(serial);
    if(!serial->handle || !len) return;
    furi_hal_serial_tx(serial->handle, data, len);
    furi_hal_serial_tx_wait_complete(serial->handle);
}
