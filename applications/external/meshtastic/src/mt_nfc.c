// SPDX-License-Identifier: GPL-3.0-only
#include "mt_nfc.h"

#include <furi.h>
#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller_sync.h>

#define TAG "MtNfc"

// Not bit 0: the synchronous poller waits on that one in this same thread.
#define MT_NFC_FLAG_STOP       (1 << 8)
#define MT_NFC_RETRY_MS        250
#define MT_NFC_FIRST_DATA_PAGE 4
#define MT_NFC_FLAG_READ       (1 << 10) // the poller's callback: a read ended
#define MT_NFC_LOOK_MS         500 // how long one look for a tag lasts

struct MtNfc {
    FuriThread* thread;
    MtNfcCallback callback;
    void* context;
};

static bool mt_nfc_wait_stop(uint32_t ms) {
    uint32_t flags = furi_thread_flags_wait(MT_NFC_FLAG_STOP, FuriFlagWaitAny, ms);
    return !(flags & FuriFlagError) && (flags & MT_NFC_FLAG_STOP);
}

// One look for a tag, with the asynchronous poller: the data area is copied out of the
// poller's own card data, not the whole card into another (a 2 KB MfUltralightData).
typedef struct {
    NfcPoller* poller;
    FuriThreadId thread;
    uint8_t* buf;
    size_t size;
    size_t len;
    bool done;
} MtNfcOnce;

static NfcCommand mt_nfc_once_callback(NfcGenericEvent event, void* context) {
    MtNfcOnce* once = context;
    const MfUltralightPollerEvent* e = event.event_data;
    if(e->type == MfUltralightPollerEventTypeRequestMode) {
        e->data->poller_mode = MfUltralightPollerModeRead;
        return NfcCommandContinue;
    }
    if(e->type == MfUltralightPollerEventTypeAuthRequest) {
        e->data->auth_context.skip_auth = true;
        return NfcCommandContinue;
    }
    if(e->type != MfUltralightPollerEventTypeReadSuccess &&
       e->type != MfUltralightPollerEventTypeReadFailed) {
        return NfcCommandContinue;
    }
    if(e->type == MfUltralightPollerEventTypeReadSuccess) {
        const MfUltralightData* card = nfc_poller_get_data(once->poller);
        if(card->pages_read > MT_NFC_FIRST_DATA_PAGE) {
            size_t len =
                (size_t)(card->pages_read - MT_NFC_FIRST_DATA_PAGE) * MF_ULTRALIGHT_PAGE_SIZE;
            if(len > once->size) len = once->size;
            memcpy(once->buf, card->page[MT_NFC_FIRST_DATA_PAGE].data, len);
            once->len = len;
        }
        once->done = true;
    }
    furi_thread_flags_set(once->thread, MT_NFC_FLAG_READ);
    return NfcCommandStop;
}

size_t
    mt_nfc_read_once(uint8_t* buf, size_t size, uint32_t ms, uint32_t stop_flag, bool* stopped) {
    Nfc* nfc = nfc_alloc();
    MtNfcOnce once = {.thread = furi_thread_get_current_id(), .buf = buf, .size = size};
    once.poller = nfc_poller_alloc(nfc, NfcProtocolMfUltralight);
    nfc_poller_start(once.poller, mt_nfc_once_callback, &once);
    uint32_t flags = furi_thread_flags_wait(MT_NFC_FLAG_READ | stop_flag, FuriFlagWaitAny, ms);
    nfc_poller_stop(once.poller);
    nfc_poller_free(once.poller);
    nfc_free(nfc);
    furi_thread_flags_clear(MT_NFC_FLAG_READ);
    if(stopped) *stopped = !(flags & FuriFlagError) && (flags & stop_flag);
    return once.done ? once.len : 0;
}

static int32_t mt_nfc_thread(void* context) {
    MtNfc* reader = context;
    uint8_t* buf = malloc(MT_NFC_READ_MAX);
    while(true) {
        bool stopped;
        size_t len =
            mt_nfc_read_once(buf, MT_NFC_READ_MAX, MT_NFC_LOOK_MS, MT_NFC_FLAG_STOP, &stopped);
        if(stopped) break;
        if(len) {
            bool wanted = reader->callback && reader->callback(reader->context, buf, len);
            FURI_LOG_I(TAG, "tag: %u bytes, %s", len, wanted ? "taken" : "not it");
            if(wanted) {
                mt_nfc_wait_stop(FuriWaitForever);
                break;
            }
            if(mt_nfc_wait_stop(MT_NFC_RETRY_MS)) break;
        }
    }
    free(buf);
    return 0;
}

// The thread (and its stack) is there only while reading.
MtNfc* mt_nfc_alloc(void) {
    MtNfc* reader = malloc(sizeof(MtNfc));
    memset(reader, 0, sizeof(MtNfc));
    return reader;
}

void mt_nfc_free(MtNfc* reader) {
    furi_check(reader);
    mt_nfc_stop(reader);
    free(reader);
}

void mt_nfc_set_callback(MtNfc* reader, MtNfcCallback callback, void* context) {
    reader->callback = callback;
    reader->context = context;
}

void mt_nfc_start(MtNfc* reader) {
    if(reader->thread) return;
    reader->thread = furi_thread_alloc_ex("MtNfc", 2560, mt_nfc_thread, reader);
    furi_thread_start(reader->thread);
}

void mt_nfc_stop(MtNfc* reader) {
    if(!reader->thread) return;
    furi_thread_flags_set(furi_thread_get_id(reader->thread), MT_NFC_FLAG_STOP);
    furi_thread_join(reader->thread);
    furi_thread_free(reader->thread);
    reader->thread = NULL;
}

// ---- being a tag

#define MT_NTAG215_PAGES      135
#define MT_NTAG215_DATA_PAGES 126 // pages 4..129

struct MtNfcTag {
    Nfc* nfc;
    NfcListener* listener;
    MfUltralightData* data;
};

MtNfcTag* mt_nfc_tag_start(const uint8_t* ndef, size_t size, uint32_t id) {
    if(size > MT_NTAG215_DATA_PAGES * MF_ULTRALIGHT_PAGE_SIZE) return NULL;

    MtNfcTag* tag = malloc(sizeof(MtNfcTag));
    MfUltralightData* data = tag->data = mf_ultralight_alloc();
    data->type = MfUltralightTypeNTAG215;
    data->pages_total = data->pages_read = MT_NTAG215_PAGES;
    static const MfUltralightVersion version = {0x00, 0x04, 0x04, 0x02, 0x01, 0x00, 0x11, 0x03};
    data->version = version;

    // NXP's manufacturer byte, then the node's number: the same radio is the same tag.
    const uint8_t uid[7] = {
        0x04,
        (uint8_t)(id >> 24),
        (uint8_t)(id >> 16),
        (uint8_t)(id >> 8),
        (uint8_t)id,
        0x4D,
        0x54};
    static const uint8_t atqa[2] = {0x44, 0x00};
    mf_ultralight_set_uid(data, uid, sizeof(uid));
    iso14443_3a_set_atqa(data->iso14443_3a_data, atqa);
    iso14443_3a_set_sak(data->iso14443_3a_data, 0x00);

    uint8_t* mem = data->page[0].data;
    mem[0] = uid[0];
    mem[1] = uid[1];
    mem[2] = uid[2];
    mem[3] = 0x88 ^ uid[0] ^ uid[1] ^ uid[2];
    memcpy(mem + 4, uid + 3, 4);
    mem[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
    mem[9] = 0x48;
    // Capability container: NDEF, version 1.0, 496 bytes, read-only.
    static const uint8_t cc[4] = {0xE1, 0x10, 0x3E, 0x0F};
    memcpy(data->page[3].data, cc, sizeof(cc));
    memcpy(data->page[4].data, ndef, size);
    // An NTAG215's own defaults: dynamic lock bytes, no password protection (AUTH0 = FF).
    static const uint8_t tail[5][4] = {
        {0x00, 0x00, 0x00, 0xBD},
        {0x04, 0x00, 0x00, 0xFF},
        {0x00, 0x05, 0x00, 0x00},
        {0xFF, 0xFF, 0xFF, 0xFF},
        {0x00, 0x00, 0x00, 0x00},
    };
    memcpy(data->page[130].data, tail, sizeof(tail));

    tag->nfc = nfc_alloc();
    // The listener keeps a copy of its own (in its NfcDevice): this one can go before the
    // NFC worker's stack is taken, at the start.
    tag->listener = nfc_listener_alloc(tag->nfc, NfcProtocolMfUltralight, data);
    mf_ultralight_free(data);
    tag->data = NULL;
    nfc_listener_start(tag->listener, NULL, NULL);
    return tag;
}

void mt_nfc_tag_stop(MtNfcTag* tag) {
    if(!tag) return;
    nfc_listener_stop(tag->listener);
    nfc_listener_free(tag->listener);
    nfc_free(tag->nfc);
    free(tag);
}

// ---- writing a tag

#define MT_NFC_FLAG_GO (1 << 9)

struct MtNfcWriter {
    FuriThread* thread;
    MtNfcWriteCallback callback;
    void* context;
    uint8_t* data; // whole pages, zero-padded
    uint16_t pages;
};

// Whether the tag that was read can take the data: an NDEF capability container that
// allows writing, with room.
static bool mt_nfc_writer_fits(const MtNfcWriter* writer, const MfUltralightData* tag) {
    if(tag->pages_read <= MT_NFC_FIRST_DATA_PAGE) return false;
    const uint8_t* cc = tag->page[3].data;
    if(cc[0] != 0xE1 || (cc[3] & 0x0F) != 0) return false;
    size_t room = (size_t)cc[2] * 8;
    return (size_t)writer->pages * MF_ULTRALIGHT_PAGE_SIZE <= room &&
           MT_NFC_FIRST_DATA_PAGE + writer->pages <= tag->pages_total;
}

static bool mt_nfc_writer_write(const MtNfcWriter* writer, Nfc* nfc, MfUltralightData* tag) {
    MfUltralightPage page;
    for(uint16_t i = 0; i < writer->pages; i++) {
        memcpy(page.data, writer->data + (size_t)i * MF_ULTRALIGHT_PAGE_SIZE, sizeof(page.data));
        if(mf_ultralight_poller_sync_write_page(nfc, MT_NFC_FIRST_DATA_PAGE + i, &page) !=
           MfUltralightErrorNone) {
            FURI_LOG_W(TAG, "write: page %u failed", MT_NFC_FIRST_DATA_PAGE + i);
            return false;
        }
    }
    // Read back: only what is on the tag counts.
    if(mf_ultralight_poller_sync_read_card(nfc, tag, NULL) != MfUltralightErrorNone) return false;
    if(tag->pages_read < MT_NFC_FIRST_DATA_PAGE + writer->pages) return false;
    return memcmp(
               tag->page[MT_NFC_FIRST_DATA_PAGE].data,
               writer->data,
               (size_t)writer->pages * MF_ULTRALIGHT_PAGE_SIZE) == 0;
}

static int32_t mt_nfc_writer_thread(void* context) {
    MtNfcWriter* writer = context;
    Nfc* nfc = nfc_alloc();
    MfUltralightData* tag = mf_ultralight_alloc();
    bool stop = false;

    while(!stop) {
        if(mf_ultralight_poller_sync_read_card(nfc, tag, NULL) == MfUltralightErrorNone) {
            if(!mt_nfc_writer_fits(writer, tag)) {
                writer->callback(writer->context, MtNfcWriteTagUnusable);
            } else {
                writer->callback(writer->context, MtNfcWriteTagReady);
                uint32_t flags = furi_thread_flags_wait(
                    MT_NFC_FLAG_STOP | MT_NFC_FLAG_GO, FuriFlagWaitAny, FuriWaitForever);
                if(flags & MT_NFC_FLAG_STOP) break;
                if(mt_nfc_writer_write(writer, nfc, tag)) {
                    writer->callback(writer->context, MtNfcWriteDone);
                    mt_nfc_wait_stop(FuriWaitForever);
                    break;
                }
                writer->callback(writer->context, MtNfcWriteFailed);
                stop = mt_nfc_wait_stop(1500); // time to read that before looking again
                continue;
            }
        }
        stop = mt_nfc_wait_stop(MT_NFC_RETRY_MS);
    }

    mf_ultralight_free(tag);
    nfc_free(nfc);
    return 0;
}

MtNfcWriter* mt_nfc_writer_start(
    const uint8_t* data,
    size_t size,
    MtNfcWriteCallback callback,
    void* context) {
    furi_check(callback);
    MtNfcWriter* writer = malloc(sizeof(MtNfcWriter));
    writer->callback = callback;
    writer->context = context;
    writer->pages = (uint16_t)((size + MF_ULTRALIGHT_PAGE_SIZE - 1) / MF_ULTRALIGHT_PAGE_SIZE);
    writer->data = malloc((size_t)writer->pages * MF_ULTRALIGHT_PAGE_SIZE);
    memset(writer->data, 0, (size_t)writer->pages * MF_ULTRALIGHT_PAGE_SIZE);
    memcpy(writer->data, data, size);
    writer->thread = furi_thread_alloc_ex("MtNfcWriter", 4 * 1024, mt_nfc_writer_thread, writer);
    furi_thread_start(writer->thread);
    return writer;
}

void mt_nfc_writer_go(MtNfcWriter* writer) {
    furi_thread_flags_set(furi_thread_get_id(writer->thread), MT_NFC_FLAG_GO);
}

void mt_nfc_writer_stop(MtNfcWriter* writer) {
    if(!writer) return;
    furi_thread_flags_set(furi_thread_get_id(writer->thread), MT_NFC_FLAG_STOP);
    furi_thread_join(writer->thread);
    furi_thread_free(writer->thread);
    free(writer->data);
    free(writer);
}
