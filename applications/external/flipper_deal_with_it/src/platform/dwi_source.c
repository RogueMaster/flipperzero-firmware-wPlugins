#include "include/platform/dwi_source.h"

#include "include/domain/dwi_rssi.h"

#include <furi.h>
#include <infrared_worker.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <string.h>

#define SUBGHZ_FREQUENCY_HZ 433920000
#define SUBGHZ_POLL_MS      100
#define RSSI_SCALE          16.0f

struct DwiSourceHandle {
    DwiSource source;
    DwiSampleCb cb;
    void* ctx;
    InfraredWorker* worker;
    volatile uint32_t ir_sample;
    volatile bool ir_pending;
    const SubGhzDevice* device;
    uint32_t last_poll_ms;
    DwiRssiGate gate;
};

static void on_ir_signal(void* context, InfraredWorkerSignal* signal) {
    DwiSourceHandle* h = context;
    if(infrared_worker_signal_is_decoded(signal)) {
        return;
    }
    const uint32_t* timings;
    size_t count;
    infrared_worker_get_raw_signal(signal, &timings, &count);
    uint32_t total = 0;
    for(size_t i = 0; i < count; i++) {
        total += timings[i];
    }
    __atomic_store_n(&h->ir_sample, total * 2654435761U ^ (uint32_t)count, __ATOMIC_RELAXED);
    __atomic_store_n(&h->ir_pending, true, __ATOMIC_RELEASE);
}

static bool open_infrared(DwiSourceHandle* h) {
    h->worker = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(h->worker, false);
    infrared_worker_rx_enable_blink_on_receiving(h->worker, true);
    infrared_worker_rx_set_received_signal_callback(h->worker, on_ir_signal, h);
    infrared_worker_rx_start(h->worker);
    return true;
}

static bool open_subghz(DwiSourceHandle* h) {
    subghz_devices_init();
    h->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(h->device == NULL) {
        subghz_devices_deinit();
        return false;
    }
    if(!subghz_devices_begin(h->device)) {
        h->device = NULL;
        subghz_devices_deinit();
        return false;
    }
    if(!subghz_devices_is_frequency_valid(h->device, SUBGHZ_FREQUENCY_HZ)) {
        subghz_devices_end(h->device);
        h->device = NULL;
        subghz_devices_deinit();
        return false;
    }
    subghz_devices_reset(h->device);
    subghz_devices_load_preset(h->device, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(h->device, SUBGHZ_FREQUENCY_HZ);
    subghz_devices_set_rx(h->device);
    h->last_poll_ms = furi_get_tick();
    dwi_rssi_gate_init(&h->gate);
    return true;
}

DwiSourceHandle* dwi_source_open(DwiSource s, DwiSampleCb cb, void* ctx) {
    DwiSourceHandle* h = malloc(sizeof(*h));
    memset(h, 0, sizeof(*h));
    h->source = s;
    h->cb = cb;
    h->ctx = ctx;
    bool ok = true;
    if(s == DwiSourceInfrared) {
        ok = open_infrared(h);
    } else if(s == DwiSourceSubGhz) {
        ok = open_subghz(h);
    }
    if(!ok) {
        free(h);
        return NULL;
    }
    return h;
}

void dwi_source_close(DwiSourceHandle* h) {
    if(h == NULL) {
        return;
    }
    if(h->worker != NULL) {
        infrared_worker_rx_stop(h->worker);
        infrared_worker_free(h->worker);
    }
    if(h->device != NULL) {
        subghz_devices_idle(h->device);
        subghz_devices_sleep(h->device);
        subghz_devices_end(h->device);
        subghz_devices_deinit();
    }
    free(h);
}

static void poll_infrared(DwiSourceHandle* h) {
    if(__atomic_exchange_n(&h->ir_pending, false, __ATOMIC_ACQUIRE)) {
        h->cb(h->ctx, __atomic_load_n(&h->ir_sample, __ATOMIC_RELAXED));
    }
}

static void poll_subghz(DwiSourceHandle* h) {
    uint32_t now = furi_get_tick();
    if(now - h->last_poll_ms < SUBGHZ_POLL_MS) {
        return;
    }
    h->last_poll_ms = now;
    int32_t rssi_x16 = (int32_t)(subghz_devices_get_rssi(h->device) * RSSI_SCALE);
    if(dwi_rssi_gate_feed(&h->gate, rssi_x16)) {
        h->cb(h->ctx, (uint32_t)rssi_x16);
    }
}

void dwi_source_poll(DwiSourceHandle* h) {
    if(h == NULL) {
        return;
    }
    if(h->source == DwiSourceInfrared) {
        poll_infrared(h);
    } else if(h->source == DwiSourceSubGhz) {
        poll_subghz(h);
    }
}
