/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <furi.h>
#include <storage/storage.h>
#include "../app/nand_bus.h"
#include "zf_transport.h"
#include "zf_capture.h"

/* Low-level operations shared only by ZeroFlasher360; the main app retains its original limits. */
ZF_IO_CODE uint32_t
    zf_bus_command(NandBus* bus, unsigned command, uint32_t argument, uint8_t data[528]);
uint32_t zf_bus_clock(uint32_t khz);

typedef struct {
    uint32_t next, remaining, chunk_remaining;
    bool active, selected, chunk_open;
} ZfBusStream;
ZF_IO_CODE bool
    zf_bus_stream_begin(NandBus* bus, ZfBusStream* stream, uint32_t first, uint32_t count);
ZF_IO_CODE bool zf_bus_stream_next(NandBus* bus, ZfBusStream* stream, uint8_t data[528]);
/* Idempotent, including after cancellation. Completes controller cleanup before returning. */
ZF_IO_CODE bool zf_bus_stream_end(NandBus* bus, ZfBusStream* stream);

typedef struct ZfHost ZfHost;
enum {
    ZfImageBatchMax = 16,
    ZfImageFrameMax = 4 + 528
};
/* Worker only, inside a validated SD stream. On success each sector is
 * preceded by its four-byte status. On error discard the entire batch. */
ZF_IO_CODE uint32_t
    zf_host_image_frames(ZfHost* host, uint8_t* frames, size_t space, unsigned count);
ZfHost* zf_host_alloc(Storage* storage, FuriMessageQueue* keys, bool writable);
/* Fresh, read-only host only. Caller retains the open file and grants exclusive
 * access until host_free. Even a failed bind leaves the host offline. */
bool zf_host_bind_image(ZfHost* host, File* file, uint32_t config, uint32_t pages, uint32_t sector);
void zf_host_free(ZfHost* host);
bool zf_host_cancelled(ZfHost* host);
/* Bind only while the command owner is idle; clear after joining its worker. */
void zf_host_set_cancel_check(ZfHost* host, bool (*check)(void*), void* context);
ZF_IO_CODE uint32_t
    zf_host_command(void* context, unsigned command, uint32_t argument, uint8_t data[528]);
const char* zf_host_error(ZfHost* host);
const char* zf_host_journal(ZfHost* host);
/* Read-only suggestion for the recovery picker. No bus access. */
bool zf_host_latest_undo(Storage* storage, char path[64]);
ZF_IO_CODE bool zf_host_recover(ZfHost* host, const char* path);
ZF_IO_CODE bool zf_host_tune(ZfHost* host, ZfTransportProfile profile, ZfTuneResult* result);
/* Read-only requalification. A nonzero ceiling excludes that rate and above. */
ZF_IO_CODE bool zf_host_tune_below(
    ZfHost*,
    ZfTransportProfile,
    ZfTuneResult*,
    uint32_t ceiling,
    uint32_t expected_config);
typedef void (*ZfTransfer)(void*, const char*, uint32_t, uint32_t, unsigned);
/* Register only outside a session. Never called from an IRQ or worker. */
void zf_usb_observe(ZfTransfer report, void* context);
typedef struct {
    unsigned batch, wait_percent;
} ZfImageTiming;
/* Application thread only, valid on the final SD stream progress update. */
ZfImageTiming zf_usb_image_timing(void);
/* Last session, app thread only. Counts individual verified page/sector
 * writes, including repeats, never an independent whole-image comparison. */
uint32_t zf_usb_verified_writes(void);
const char* zf_usb_undo_path(void);
const char* zf_usb_run(Storage* storage, FuriMessageQueue* keys, bool writable);
const char* zf_usb_capture_run(Storage*, FuriMessageQueue*, File*, uint32_t, ZfCapture*);
const char* zf_usb_image_run(
    Storage* storage,
    FuriMessageQueue* keys,
    File* file,
    uint32_t config,
    uint32_t pages,
    uint32_t sector);
