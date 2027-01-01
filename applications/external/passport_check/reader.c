#include "reader.h"
#include <furi.h>
#include <furi_hal.h>
#include <nfc/nfc_poller.h>
#include <nfc/helpers/iso14443_crc.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include <nfc/protocols/iso14443_4b/iso14443_4b_poller.h>
#include <stdatomic.h>
#include <string.h>

enum {
    Waiting,
    BaseReady,
    Active,
    Complete,
    Stopping
};

struct Reader {
    Nfc* nfc;
    NfcPoller* poller;
    BitBuffer* tx;
    BitBuffer* rx;
    void* instance;
    bool type_b;
    bool direct;
    BLink link;
    BStatus b_status;
    bool probe;
    bool found_base;
    unsigned passes;
    uint32_t started;
    atomic_uint state;
    atomic_uint percent;
    char fields[21];
    ReadStatus status;
    ReadInfo info;
    size_t size;
    uint8_t* sod;
};

static size_t exchange(void* ctx, const uint8_t* tx, size_t n, uint8_t* rx, size_t cap) {
    Reader* r = ctx;
    if(atomic_load(&r->state) != Active || n > bit_buffer_get_capacity_bytes(r->tx)) return 0;
    if(r->direct) return b_exchange(&r->link, tx, n, rx, cap);
    bit_buffer_copy_bytes(r->tx, tx, n);
    bit_buffer_reset(r->rx);
    bool ok = r->type_b ?
                  iso14443_4b_poller_send_block(r->instance, r->tx, r->rx) ==
                      Iso14443_4bErrorNone :
                  iso14443_4a_poller_send_block(r->instance, r->tx, r->rx) == Iso14443_4aErrorNone;
    if(!ok || bit_buffer_get_size(r->rx) % 8) return 0;
    size_t size = bit_buffer_get_size_bytes(r->rx);
    if(size > cap) return 0;
    memcpy(rx, bit_buffer_get_data(r->rx), size);
    return size;
}

static void progress(void* ctx, unsigned percent) {
    Reader* r = ctx;
    atomic_store(&r->percent, percent);
}

// Only one callback can claim a read, including during a poller switch.
static NfcCommand activated(Reader* r, void* instance) {
    unsigned expected = Waiting;
    if(!atomic_compare_exchange_strong(&r->state, &expected, Active)) return NfcCommandStop;
    if(r->probe) {
        r->status = r->type_b && r->b_status != BReady ? ReadLink : ReadOk;
        atomic_store(&r->state, Complete);
        return NfcCommandStop;
    }
    r->instance = instance;
    uint8_t rnd[24];
    furi_hal_random_fill_buf(rnd, sizeof(rnd));
    r->status = read_sod(r->fields, rnd, exchange, progress, r, r->sod, &r->size, &r->info);
    wipe(rnd, sizeof(rnd));
    wipe(r->fields, sizeof(r->fields));
    atomic_store(&r->state, Complete);
    return NfcCommandStop;
}

static NfcCommand event_cb(NfcGenericEvent event, void* ctx) {
    Reader* r = ctx;
    bool ready =
        r->type_b ?
            ((Iso14443_4bPollerEvent*)event.event_data)->type == Iso14443_4bPollerEventTypeReady :
            ((Iso14443_4aPollerEvent*)event.event_data)->type == Iso14443_4aPollerEventTypeReady;
    return ready ? activated(r, event.instance) : NfcCommandContinue;
}

// Direct mode uses the public NFC transport. CRC and length are checked
// before accepting any part of a response, including discovery frames.
static size_t
    b_frame(void* ctx, const uint8_t* tx, size_t n, uint8_t* rx, size_t cap, uint32_t fwt) {
    Reader* r = ctx;
    if(atomic_load(&r->state) == Stopping || n + 2 > bit_buffer_get_capacity_bytes(r->tx))
        return 0;
    bit_buffer_copy_bytes(r->tx, tx, n);
    iso14443_crc_append(Iso14443CrcTypeB, r->tx);
    bit_buffer_reset(r->rx);
    if(nfc_poller_trx(r->nfc, r->tx, r->rx, fwt) != NfcErrorNone || bit_buffer_get_size(r->rx) % 8)
        return 0;
    size_t bytes = bit_buffer_get_size_bytes(r->rx);
    if(bytes < 3 || bytes - 2 > cap || !iso14443_crc_check(Iso14443CrcTypeB, r->rx)) return 0;
    memcpy(rx, bit_buffer_get_data(r->rx), bytes - 2);
    return bytes - 2;
}

static NfcCommand direct_cb(NfcEvent event, void* ctx) {
    Reader* r = ctx;
    if(atomic_load(&r->state) != Waiting) return NfcCommandStop;
    if(event.type != NfcEventTypePollerReady) return NfcCommandContinue;
    if(r->type_b) {
        r->b_status = b_activate(&r->link, b_frame, r, !(r->passes & 4U));
        if(r->b_status == BReady || (r->probe && r->b_status != BSilent))
            return activated(r, NULL);
        if(r->b_status != BSilent) return NfcCommandReset;
    } else {
        // Probe A before anticollision. Only a two-byte ATQA counts.
        bit_buffer_reset(r->rx);
        NfcIso14443aShortFrame request = (r->passes & 2U) ? NfcIso14443aShortFrameAllReqa :
                                                            NfcIso14443aShortFrameSensReq;
        if(nfc_iso14443a_poller_trx_short_frame(
               r->nfc, request, r->rx, ISO14443_3A_FDT_LISTEN_FC) == NfcErrorNone &&
           bit_buffer_get_size(r->rx) == 16) {
            unsigned expected = Waiting;
            atomic_compare_exchange_strong(&r->state, &expected, BaseReady);
            return NfcCommandStop;
        }
    }
    furi_delay_ms(50);
    return atomic_load(&r->state) == Waiting ? NfcCommandContinue : NfcCommandStop;
}

static void start_poller(Reader* r) {
    // Keep the firmware's first normal read pass. On a subsequent B pass,
    // handle activation and ISO-DEP in the app. Never retry after BAC starts.
    r->direct = r->probe ? !r->found_base : (r->type_b && (r->passes & 2U));
    if(r->direct) {
        nfc_config(r->nfc, NfcModePoller, r->type_b ? NfcTechIso14443b : NfcTechIso14443a);
        nfc_set_fdt_poll_fc(r->nfc, r->type_b ? 9000U : ISO14443_3A_FDT_POLL_FC);
        nfc_set_fdt_poll_poll_us(r->nfc, r->type_b ? 1280U : ISO14443_3A_POLL_POLL_MIN_US);
        nfc_set_guard_time_us(r->nfc, 5000);
    } else {
        NfcProtocol protocol = r->type_b ? NfcProtocolIso14443_4b : NfcProtocolIso14443_4a;
        r->poller = nfc_poller_alloc(r->nfc, protocol);
    }
    if(r->passes & 2U) nfc_set_guard_time_us(r->nfc, 20000);
    r->started = furi_get_tick();
    atomic_store(&r->state, Waiting);
    if(r->direct)
        nfc_start(r->nfc, direct_cb, r);
    else
        nfc_poller_start(r->poller, event_cb, r);
}

static void stop_poller(Reader* r) {
    if(r->direct)
        nfc_stop(r->nfc);
    else {
        nfc_poller_stop(r->poller);
        nfc_poller_free(r->poller);
        r->poller = NULL;
    }
}

Reader* reader_start(const char* fields) {
    if(memmgr_get_free_heap() < (fields ? MAX_FILE : 0) + 16384 ||
       memmgr_heap_get_max_free_block() < MAX_FILE + 512)
        return NULL;
    Reader* r = malloc(sizeof(Reader));
    memset(r, 0, sizeof(*r));
    atomic_init(&r->state, Waiting);
    atomic_init(&r->percent, 0);
    r->probe = fields == NULL;
    furi_hal_power_suppress_charge_enter();
    r->nfc = nfc_alloc();
    r->tx = bit_buffer_alloc(72);
    r->rx = bit_buffer_alloc(256);
    if(fields) {
        memcpy(r->fields, fields, sizeof(r->fields));
        r->sod = malloc(MAX_FILE);
    }
    start_poller(r);
    return r;
}

bool reader_poll(
    Reader* r,
    unsigned* percent,
    bool* active,
    bool* type_b,
    ReadStatus* status,
    CheckResult* result,
    ReadInfo* info,
    LinkReport* report) {
    unsigned state = atomic_load(&r->state);
    if(state == BaseReady) {
        stop_poller(r);
        r->found_base = true;
        start_poller(r);
        state = Waiting;
    }
    if(r->probe && (r->found_base || state == Complete)) {
        *active = true;
        *type_b = r->type_b;
        if(state == Complete) {
            *status = r->status;
            if(r->type_b) *report = (LinkReport){r->b_status, r->link.attrib};
            return true;
        }
        if(furi_get_tick() - r->started >= furi_ms_to_ticks(3000)) {
            *status = ReadLink;
            return true;
        }
        return false;
    }
    if(state == Complete) {
        *info = r->info;
        *type_b = r->type_b;
        *status = r->status;
        if(*status == ReadOk) {
            check_document(r->sod, r->size, false, result);
            if(result->status == CheckInvalid) *status = ReadFormat;
        }
        return true;
    }
    uint32_t interval = (r->passes & 2U) ? 1200 : 650;
    if(state == Waiting && furi_get_tick() - r->started >= furi_ms_to_ticks(interval) &&
       atomic_compare_exchange_strong(&r->state, &state, Stopping)) {
        stop_poller(r);
        r->type_b = !r->type_b;
        r->passes++;
        start_poller(r);
    }
    *active = state == Active;
    *type_b = r->type_b;
    *percent = atomic_load(&r->percent);
    return false;
}

void reader_free(Reader* r) {
    if(!r) return;
    atomic_store(&r->state, Stopping);
    stop_poller(r);
    nfc_free(r->nfc);
    furi_hal_power_suppress_charge_exit();
    bit_buffer_free(r->tx);
    bit_buffer_free(r->rx);
    if(!r->probe) {
        wipe(r->sod, MAX_FILE);
        free(r->sod);
    }
    wipe(r, sizeof(*r));
    free(r);
}
