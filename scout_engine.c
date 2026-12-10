#include "scout_engine.h"

#include <furi.h>
#include <furi_hal_info.h>
#include <furi_hal_nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <toolbox/path.h>

#define TAG "FilterScout"

// 128 x 16 B = 2 KB. A reader poll is a few dozen frames and the app drains it every tick
#define SCOUT_QUEUE_LEN (128U)

// Emulation starts the NFC worker (an 8 KB stack, in one block) and copies the dump (~2.2 KB).
// Flipper's malloc crashes instead of returning NULL, so this check is the only graceful refusal
#define SCOUT_HEAP_FREE_MIN  (32U * 1024U)
#define SCOUT_HEAP_BLOCK_MIN (12U * 1024U)

#define SCOUT_NAME_PREFIX "Mifare "

// The first API with NfcTraceEventTypeRxUnanswered (Unleashed PR #1277)
#define SCOUT_API_UNANSWERED_MAJOR (88U)
#define SCOUT_API_UNANSWERED_MINOR (33U)

struct ScoutEngine {
    Nfc* nfc;
    NfcListener* listener;
    FuriMessageQueue* queue;
    volatile uint32_t dropped; // written by the NFC worker only
    ScoutDump dump;
};

// NFC worker thread: copy and queue, never wait, allocate or log
static void scout_engine_trace_callback(const NfcTraceEvent* event, void* context) {
    ScoutEngine* engine = context;

    ScoutFrame frame = {0};
    switch(event->type) {
    case NfcTraceEventTypeRx:
        frame.type = ScoutFrameTypeRx;
        break;
    case NfcTraceEventTypeTx:
        frame.type = ScoutFrameTypeTx;
        break;
    case NfcTraceEventTypeActivated:
        frame.type = ScoutFrameTypeActivated;
        break;
    case NfcTraceEventTypeRxUnanswered:
        frame.type = ScoutFrameTypeRxUnanswered;
        break;
    default:
        return; // a type newer than this app
    }

    if(event->frame) {
        const size_t bits = bit_buffer_get_size(event->frame);
        const size_t bytes = MIN((bits + 7U) / 8U, (size_t)SCOUT_FRAME_DATA_MAX);
        frame.bits = (uint16_t)MIN(bits, (size_t)UINT16_MAX);
        frame.len = (uint8_t)bytes;
        memcpy(frame.data, bit_buffer_get_data(event->frame), bytes);
    }

    // A queue item is all or nothing, unlike a stream buffer that can take half a record
    if(furi_message_queue_put(engine->queue, &frame, 0) != FuriStatusOk) {
        engine->dropped++;
    }
}

static NfcCommand scout_engine_listener_callback(NfcGenericEvent event, void* context) {
    UNUSED(event);
    UNUSED(context);
    return NfcCommandContinue;
}

static void scout_dump_fill(ScoutDump* dump, const char* path, const MfUltralightData* data) {
    FuriString* file = furi_string_alloc();
    path_extract_filename_no_ext(path, file);
    strlcpy(dump->file, furi_string_get_cstr(file), sizeof(dump->file));
    furi_string_free(file);

    const char* name = mf_ultralight_get_device_name(data, NfcDeviceNameTypeFull);
    if(strncmp(name, SCOUT_NAME_PREFIX, strlen(SCOUT_NAME_PREFIX)) == 0) {
        name += strlen(SCOUT_NAME_PREFIX);
    }
    strlcpy(dump->name, name, sizeof(dump->name));

    size_t uid_len = 0;
    const uint8_t* uid = mf_ultralight_get_uid(data, &uid_len);
    dump->uid0 = uid_len ? uid[0] : 0;

    const bool supported = mf_ultralight_get_feature_support_set(data->type) &
                           MfUltralightFeatureSupportReadVersion;
    const MfUltralightVersion empty = {0};
    dump->has_version = supported && memcmp(&data->version, &empty, sizeof(empty)) != 0;
    dump->version_vendor = data->version.vendor_id;
}

ScoutEngine* scout_engine_alloc(void) {
    ScoutEngine* engine = malloc(sizeof(ScoutEngine));
    memset(engine, 0, sizeof(ScoutEngine));
    engine->queue = furi_message_queue_alloc(SCOUT_QUEUE_LEN, sizeof(ScoutFrame));
    return engine;
}

// nfc_alloc furi_checks the chip is free, so a busy chip would crash the app: ask first. Not
// airtight (the nfc CLI could take it before nfc_alloc), so the caller probes last
static bool scout_engine_nfc_free(void) {
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) return false;
    furi_hal_nfc_release();
    return true;
}

void scout_engine_free(ScoutEngine* engine) {
    furi_check(engine);
    scout_engine_stop(engine);
    furi_message_queue_free(engine->queue);
    free(engine);
}

ScoutStartResult scout_engine_start(ScoutEngine* engine, const char* path) {
    furi_check(engine);
    furi_check(!engine->listener);

    const size_t heap_free = memmgr_get_free_heap();
    const size_t heap_block = memmgr_heap_get_max_free_block();
    if(heap_free < SCOUT_HEAP_FREE_MIN || heap_block < SCOUT_HEAP_BLOCK_MIN) {
        FURI_LOG_W(TAG, "Heap too low: %zu free, %zu block", heap_free, heap_block);
        return ScoutStartNoMemory;
    }

    NfcDevice* device = nfc_device_alloc();
    ScoutStartResult result = ScoutStartFileError;
    do {
        if(!nfc_device_load(device, path)) break;

        result = ScoutStartUnsupported;
        if(nfc_device_get_protocol(device) != NfcProtocolMfUltralight) break;

        const MfUltralightData* data = nfc_device_get_data(device, NfcProtocolMfUltralight);
        scout_dump_fill(&engine->dump, path, data);
        furi_message_queue_reset(engine->queue);
        engine->dropped = 0;

        result = ScoutStartBusy;
        if(!scout_engine_nfc_free()) break;

        // Held only while emulating, so the guide and the results never keep the chip
        engine->nfc = nfc_alloc();
        // Only allowed while the NFC instance is idle (it furi_checks), so before the start.
        // No raw-parity flag: it deafens the chip after a WUPA from HALT
        nfc_set_trace_callback(engine->nfc, NfcTraceFlagNone, scout_engine_trace_callback, engine);
        // The listener copies the data, so device can be freed below
        engine->listener = nfc_listener_alloc(engine->nfc, NfcProtocolMfUltralight, data);
        nfc_listener_start(engine->listener, scout_engine_listener_callback, engine);
        result = ScoutStartOk;
    } while(false);
    nfc_device_free(device);

    return result;
}

void scout_engine_stop(ScoutEngine* engine) {
    furi_check(engine);
    if(!engine->listener) return;

    // Joins the NFC worker: no trace callback can run once this returns
    nfc_listener_stop(engine->listener);
    nfc_set_trace_callback(engine->nfc, NfcTraceFlagNone, NULL, NULL);
    nfc_listener_free(engine->listener);
    engine->listener = NULL;
    nfc_free(engine->nfc);
    engine->nfc = NULL;
}

size_t scout_engine_drain(ScoutEngine* engine, ScoutRules* rules, uint32_t* new_hits) {
    furi_check(engine);
    furi_check(rules);
    furi_check(new_hits);

    ScoutFrame frame;
    size_t count = 0;
    // Bounded, so a busy reader cannot keep the app thread here
    while(count < SCOUT_QUEUE_LEN &&
          furi_message_queue_get(engine->queue, &frame, 0) == FuriStatusOk) {
        *new_hits |= scout_rules_feed(rules, &frame);
        count++;
    }
    rules->dropped = engine->dropped;
    return count;
}

const ScoutDump* scout_engine_get_dump(const ScoutEngine* engine) {
    furi_check(engine);
    return &engine->dump;
}

bool scout_engine_sees_unanswered(void) {
    // The loader checks only the API major, so this app also runs on older 88.x firmware,
    // where unanswered frames never come
    uint16_t major = 0;
    uint16_t minor = 0;
    furi_hal_info_get_api_version(&major, &minor);
    return major == SCOUT_API_UNANSWERED_MAJOR ? minor >= SCOUT_API_UNANSWERED_MINOR :
                                                 major > SCOUT_API_UNANSWERED_MAJOR;
}

bool scout_dump_version_ok(const ScoutDump* dump) {
    return dump->has_version && dump->version_vendor == dump->uid0;
}
