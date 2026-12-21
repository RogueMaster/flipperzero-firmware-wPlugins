#include "scout_engine.h"
#include "scout_mfc.h"
#include "scout_xtx.h"

#include <furi.h>
#include <furi_hal_info.h>
#include <furi_hal_nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <toolbox/path.h>

#define TAG "FilterScout"

// 128 x 20 B = 2.5 KB. A reader poll is a few dozen frames and the app drains it every tick
#define SCOUT_QUEUE_LEN (128U)

// Emulation starts the NFC worker (an 8 KB stack, in one block) and copies the dump (~2.2 KB
// for an Ultralight, ~5 KB for any Classic with the app's own emulation), once the dump itself
// is loaded: the block is checked before and after the load.
// Flipper's malloc crashes instead of returning NULL, so this check is the only graceful refusal
#define SCOUT_HEAP_FREE_MIN  (32U * 1024U)
#define SCOUT_HEAP_BLOCK_MIN (12U * 1024U)

#define SCOUT_NAME_PREFIX "Mifare "

#define SCOUT_API_MAJOR            (88U)
// The first API with NfcTraceEventTypeRxUnanswered (Unleashed PR #1277)
#define SCOUT_API_UNANSWERED_MINOR (33U)

struct ScoutEngine {
    Nfc* nfc;
    NfcListener* listener;
    ScoutMfc* mfc; // Classic only, with xtx
    ScoutXtx* xtx;
    FuriMessageQueue* queue;
    volatile uint32_t dropped; // written by the NFC worker only
    ScoutTpResult tp_sent; // the rules' TP; the NFC worker's while emulating
    ScoutTpResult tp_last; // the emulation's at the stop, for scout_engine_drain; app thread
    bool tp_unsent; // tp_last never reached the queue; app thread
    ScoutDump dump;
};

// A queue item is all or nothing, unlike a stream buffer that can take half a record
static void scout_engine_queue(ScoutEngine* engine, const ScoutFrame* frame) {
    if(furi_message_queue_put(engine->queue, frame, 0) != FuriStatusOk) engine->dropped++;
}

// Compares all but dropped, which the emulation never sets
_Static_assert(sizeof(ScoutTpResult) == 8U, "scout_engine_tp_same: compare the new field");
static bool scout_engine_tp_same(const ScoutTpResult* a, const ScoutTpResult* b) {
    return a->state == b->state && a->block == b->block && a->auth_us == b->auth_us;
}

static ScoutFrame scout_engine_tp_frame(const ScoutTpResult* tp) {
    ScoutFrame frame = {.type = ScoutFrameTypeTp, .end = DWT->CYCCNT, .len = sizeof(*tp)};
    memcpy(frame.data, tp, sizeof(*tp));
    return frame;
}

// The rules learn TP from this alone. A change the queue had no room for goes with the next
// call, or from scout_engine_drain after the stop: lost, the rules would lag the emulation,
// showing TP held while AUTHs went through
static void scout_engine_tp(ScoutEngine* engine) {
    ScoutTpResult tp = scout_mfc_get_tp(engine->mfc);
    if(scout_engine_tp_same(&tp, &engine->tp_sent)) return;
    tp.dropped = engine->dropped;
    const ScoutFrame frame = scout_engine_tp_frame(&tp);
    if(furi_message_queue_put(engine->queue, &frame, 0) == FuriStatusOk) engine->tp_sent = tp;
}

// Iron Logic's OTP 2 rejects a card whose nT comes at +0, about 8 slots before the chip's own
// path can send it: to test for it, the frame after the select is taken, and an AUTH answered,
// outside the chip. activated: the SAK's stamp, which the frame is timed from
static void scout_engine_xtx(ScoutEngine* engine, uint32_t activated) {
    const ScoutXtxResult* res = scout_xtx_run(engine->xtx, activated);
    // What nfc.c does with the listener's command, which the chip's own path would have returned
    switch(scout_mfc_take(engine->mfc, res)) {
    case NfcCommandHalt:
        furi_hal_nfc_listener_sleep();
        break;
    case NfcCommandSleep:
        furi_hal_nfc_listener_idle();
        break;
    default:
        break;
    }
    // A sent nT draws the next: encoded now, while the reader's {nR}{aR} comes
    scout_xtx_prepare(engine->xtx, scout_mfc_peek_nt(engine->mfc)->data);
    // Lost like a frame a full queue drops: it may have been a filter's
    if(res->lost) engine->dropped++;
    // The chip never saw the frame: the rules get it from here, its parity stripped as the
    // chip's trace would. Stamped late, which nothing times
    if(res->bits) {
        ScoutFrame frame = {
            .type = ScoutFrameTypeRx,
            .end = DWT->CYCCNT,
            .bits = res->bits == 7U ? 7U : 32U,
            .len = res->bits == 7U ? 1U : 4U,
        };
        memcpy(frame.data, res->data, frame.len);
        scout_engine_queue(engine, &frame);
    }
    scout_engine_tp(engine);
}

// NFC worker thread: copy and queue, never allocate or log; after a Classic select, also take the
// next frame
static void scout_engine_trace_callback(const NfcTraceEvent* event, void* context) {
    ScoutEngine* engine = context;

    ScoutFrame frame = {.end = event->end};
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

    // A TP change the queue had no room for, before the poll it belongs to ends
    if(frame.type == ScoutFrameTypeActivated && engine->mfc) scout_engine_tp(engine);
    scout_engine_queue(engine, &frame);
    if(frame.type == ScoutFrameTypeActivated && engine->xtx) scout_engine_xtx(engine, frame.end);
}

// Iron Logic's OTP 1 pause never reaches the chip, and the watch takes the SELECT after it: one
// frame with all it saw, so OTP1 settles on the watch alone
static void scout_engine_watch(ScoutEngine* engine) {
    const ScoutWatchResult watch = scout_xtx_watch();
    ScoutFrame frame = {
        .type = ScoutFrameTypeWatch,
        .len = sizeof(watch),
        .bits = watch.bits,
        .end = DWT->CYCCNT,
    };
    memcpy(frame.data, &watch, sizeof(watch));
    scout_engine_queue(engine, &frame);
}

static NfcCommand scout_engine_mfc_callback(NfcGenericEvent event, void* context) {
    ScoutEngine* engine = context;
    const NfcCommand command = scout_mfc_run(event, engine->mfc);
    // Right after the probe ATQA: OTP 1's pause comes ~70 us later
    if(scout_mfc_take_probe_atqa(engine->mfc)) scout_engine_watch(engine);
    scout_engine_tp(engine);
    // The chip's own path answers a plain AUTH, too late for +0, when the frame came after the
    // wait: its next nonce is encoded here, not in the short gap between the next select and its
    // AUTH
    scout_xtx_prepare(engine->xtx, scout_mfc_peek_nt(engine->mfc)->data);
    return command;
}

static NfcCommand scout_engine_listener_callback(NfcGenericEvent event, void* context) {
    UNUSED(event);
    UNUSED(context);
    return NfcCommandContinue;
}

static void scout_dump_fill(
    ScoutDump* dump,
    const char* path,
    const NfcDevice* device,
    ScoutReader reader) {
    memset(dump, 0, sizeof(*dump));
    FuriString* file = furi_string_alloc();
    path_extract_filename_no_ext(path, file);
    strlcpy(dump->file, furi_string_get_cstr(file), sizeof(dump->file));
    furi_string_free(file);

    const char* name = nfc_device_get_name(device, NfcDeviceNameTypeFull);
    if(strncmp(name, SCOUT_NAME_PREFIX, strlen(SCOUT_NAME_PREFIX)) == 0) {
        name += strlen(SCOUT_NAME_PREFIX);
    }
    strlcpy(dump->name, name, sizeof(dump->name));

    size_t uid_len = 0;
    const uint8_t* uid = nfc_device_get_uid(device, &uid_len);
    dump->uid0 = uid_len ? uid[0] : 0;

    dump->reader = reader;
    if(reader == ScoutReaderIronLogic) {
        const MfClassicData* data = nfc_device_get_data(device, NfcProtocolMfClassic);
        dump->sak = iso14443_3a_get_sak(mf_classic_get_base_data(data));
        return;
    }
    const MfUltralightData* data = nfc_device_get_data(device, NfcProtocolMfUltralight);
    const bool supported = mf_ultralight_get_feature_support_set(data->type) &
                           MfUltralightFeatureSupportReadVersion;
    const MfUltralightVersion empty = {0};
    dump->has_version = supported && memcmp(&data->version, &empty, sizeof(empty)) != 0;
    dump->version_vendor = data->version.vendor_id;
}

// The loader checks the API major and the imports: 88.32, before RxUnanswered, still loads
static bool scout_engine_api_at_least(uint16_t minor_min) {
    uint16_t major = 0;
    uint16_t minor = 0;
    furi_hal_info_get_api_version(&major, &minor);
    return major == SCOUT_API_MAJOR ? minor >= minor_min : major > SCOUT_API_MAJOR;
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

static bool scout_engine_heap_ok(void) {
    const size_t heap_free = memmgr_get_free_heap();
    const size_t heap_block = memmgr_heap_get_max_free_block();
    if(heap_free >= SCOUT_HEAP_FREE_MIN && heap_block >= SCOUT_HEAP_BLOCK_MIN) return true;
    FURI_LOG_W(TAG, "Heap too low: %zu free, %zu block", heap_free, heap_block);
    return false;
}

ScoutStartResult scout_engine_start(ScoutEngine* engine, const char* path) {
    furi_check(engine);
    furi_check(!engine->listener);

    if(!scout_engine_heap_ok()) return ScoutStartNoMemory;

    NfcDevice* device = nfc_device_alloc();
    ScoutStartResult result = ScoutStartFileError;
    do {
        if(!nfc_device_load(device, path)) break;

        // The tag type picks the reader family
        const NfcProtocol protocol = nfc_device_get_protocol(device);
        ScoutReader reader;
        if(protocol == NfcProtocolMfUltralight) {
            reader = ScoutReaderVizit;
        } else if(protocol == NfcProtocolMfClassic) {
            reader = ScoutReaderIronLogic;
        } else {
            result = ScoutStartUnsupported;
            break;
        }

        result = ScoutStartNoMemory;
        if(!scout_engine_heap_ok()) break;
        result = ScoutStartBusy;
        if(!scout_engine_nfc_free()) break;

        // Only now: a start that fails leaves the last scan's dump and drop count as they were
        scout_dump_fill(&engine->dump, path, device, reader);
        furi_message_queue_reset(engine->queue);
        engine->dropped = 0;
        engine->tp_unsent = false;

        // Held only while emulating, so the guide and the results never keep the chip
        engine->nfc = nfc_alloc();
        // Only allowed while the NFC instance is idle (it furi_checks), so before the start.
        // No raw-parity flag: it deafens the chip after a WUPA from HALT
        nfc_set_trace_callback(engine->nfc, NfcTraceFlagNone, scout_engine_trace_callback, engine);
        // The listeners copy the data, so device can be freed below
        if(protocol == NfcProtocolMfClassic) {
            const MfClassicData* data = nfc_device_get_data(device, protocol);
            engine->listener = nfc_listener_alloc(
                engine->nfc, NfcProtocolIso14443_3a, mf_classic_get_base_data(data));
            engine->mfc = scout_mfc_alloc(data);
            // As the rules start, so nothing is sent before the reader speaks
            engine->tp_sent = scout_mfc_get_tp(engine->mfc);
            engine->xtx = scout_xtx_alloc(scout_mfc_peek_nt(engine->mfc)->data);
            nfc_listener_start(engine->listener, scout_engine_mfc_callback, engine);
        } else {
            engine->listener =
                nfc_listener_alloc(engine->nfc, protocol, nfc_device_get_data(device, protocol));
            nfc_listener_start(engine->listener, scout_engine_listener_callback, engine);
        }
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
    if(engine->mfc) {
        engine->tp_last = scout_mfc_get_tp(engine->mfc);
        engine->tp_last.dropped = engine->dropped;
        engine->tp_unsent = !scout_engine_tp_same(&engine->tp_last, &engine->tp_sent);
        scout_mfc_free(engine->mfc);
        engine->mfc = NULL;
        scout_xtx_free(engine->xtx);
        engine->xtx = NULL;
    }
    nfc_free(engine->nfc);
    engine->nfc = NULL;
}

void scout_engine_drain(ScoutEngine* engine, ScoutRules* rules, uint32_t* new_hits) {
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
    // After every frame queued before it: what the results say of TP's guard rests on it
    if(engine->tp_unsent && !furi_message_queue_get_count(engine->queue)) {
        frame = scout_engine_tp_frame(&engine->tp_last);
        *new_hits |= scout_rules_feed(rules, &frame);
        engine->tp_unsent = false;
    }
    rules->dropped = engine->dropped;
}

const ScoutDump* scout_engine_get_dump(const ScoutEngine* engine) {
    furi_check(engine);
    return &engine->dump;
}

bool scout_engine_sees_unanswered(void) {
    return scout_engine_api_at_least(SCOUT_API_UNANSWERED_MINOR);
}

bool scout_dump_version_ok(const ScoutDump* dump) {
    return dump->has_version && scout_rules_vendor_ok(dump->uid0, dump->version_vendor);
}
