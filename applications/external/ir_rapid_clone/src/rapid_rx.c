#include "rapid_rx.h"
#include <furi.h>
#include <furi_hal_infrared.h>
#include <infrared_worker.h>
#include <stdlib.h>
#include <string.h>

#define RAPID_QUIET_MS     450
#define RAPID_HEAP_RESERVE (12U * 1024U)

struct RapidRx {
    InfraredWorker* worker;
    FuriMutex* lock;
    bool cooling;
    uint32_t last_tick;
    RapidSignalType pending;
    InfraredMessage message;
    size_t count;
    uint32_t timings[MAX_TIMINGS_AMOUNT];
};

static bool rapid_rx_cooling(RapidRx* rx, uint32_t now) {
    if(rx->cooling && (now - rx->last_tick >= furi_ms_to_ticks(RAPID_QUIET_MS))) {
        rx->cooling = false;
    }
    return rx->cooling;
}

// Worker-owned pointers expire on return. Only the dispatcher modifies the batch.
static void rapid_rx_callback(void* context, InfraredWorkerSignal* incoming) {
    RapidRx* rx = context;
    const InfraredMessage* message = NULL;
    const uint32_t* timings = NULL;
    size_t count = 0;
    if(infrared_worker_signal_is_decoded(incoming)) {
        message = infrared_worker_get_decoded_signal(incoming);
        if(!message || !infrared_is_protocol_valid(message->protocol)) return;
    } else {
        infrared_worker_get_raw_signal(incoming, &timings, &count);
        // Ignore isolated edges and short repeat fragments.
        if(!timings || count < 4 || count > MAX_TIMINGS_AMOUNT) return;
    }

    furi_mutex_acquire(rx->lock, FuriWaitForever);
    uint32_t now = furi_get_tick();
    bool blocked = rapid_rx_cooling(rx, now);
    // Even a full repeated frame must extend the quiet interval.
    rx->last_tick = now;
    rx->cooling = true;
    if(!blocked && rx->pending == RapidEmpty && !(message && message->repeat)) {
        if(message) {
            rx->message = *message;
            rx->pending = RapidParsed;
        } else {
            memcpy(rx->timings, timings, count * sizeof(uint32_t));
            rx->count = count;
            rx->pending = RapidRaw;
        }
    }
    furi_mutex_release(rx->lock);
}

RapidRx* rapid_rx_start(void) {
    if(furi_hal_infrared_is_busy()) return NULL;
    RapidRx* rx = calloc(1, sizeof(RapidRx));
    rx->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    rx->worker = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(rx->worker, true);
    infrared_worker_rx_set_received_signal_callback(rx->worker, rapid_rx_callback, rx);
    infrared_worker_rx_start(rx->worker);
    return rx;
}

void rapid_rx_stop(RapidRx* rx) {
    if(!rx) return;
    // Stop joins the worker. Never hold the mailbox lock across the join.
    infrared_worker_rx_stop(rx->worker);
    infrared_worker_free(rx->worker);
    furi_mutex_free(rx->lock);
    free(rx);
}

void rapid_rx_discard_pending(RapidRx* rx) {
    furi_mutex_acquire(rx->lock, FuriWaitForever);
    rx->pending = RapidEmpty;
    furi_mutex_release(rx->lock);
}

RapidRxStatus rapid_rx_poll(RapidRx* rx, RapidSignal* slot) {
    furi_mutex_acquire(rx->lock, FuriWaitForever);
    RapidRxStatus status = rapid_rx_cooling(rx, furi_get_tick()) ? RapidRxCooldown : RapidRxReady;
    if(rx->pending == RapidParsed) {
        rapid_signal_clear(slot);
        slot->message = rx->message;
        slot->type = RapidParsed;
        status = RapidRxCaptured;
    } else if(rx->pending == RapidRaw) {
        size_t bytes = rx->count * sizeof(uint32_t);
        // Furi malloc can panic on exhaustion. Leave space for GUI and SD operations.
        if(memmgr_get_free_heap() < bytes + RAPID_HEAP_RESERVE ||
           memmgr_heap_get_max_free_block() < bytes + 64U) {
            status = RapidRxLowMemory;
        } else {
            uint32_t* copy = malloc(bytes);
            memcpy(copy, rx->timings, bytes);
            rapid_signal_clear(slot);
            slot->raw.timings = copy;
            slot->raw.count = rx->count;
            slot->type = RapidRaw;
            status = RapidRxCaptured;
        }
    }
    rx->pending = RapidEmpty;
    furi_mutex_release(rx->lock);
    return status;
}
