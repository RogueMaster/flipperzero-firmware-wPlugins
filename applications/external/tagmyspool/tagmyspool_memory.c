#include "tagmyspool_memory.h"

#include <furi.h>
#include <nfc/helpers/iso13239_crc.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/protocols/iso15693_3/iso15693_3.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_poller.h>

#define TMS_FLAG_DONE (1UL << 0)

#define TMS_ISO15693_BUFFER       64
/** A tag may take up to 20 ms to store a block; in 13.56 MHz carrier cycles. */
#define TMS_ISO15693_WRITE_FWT_FC 271200

#define TMS_ISO15693_FLAGS (ISO15693_3_REQ_FLAG_SUBCARRIER_1 | ISO15693_3_REQ_FLAG_DATA_RATE_HI)

// NTAG / MIFARE Ultralight

typedef struct {
    FuriThreadId thread_id;
    uint8_t page;
    size_t count;
    const uint8_t* write_data;
    uint8_t* read_data;
    bool ok;
} TmsUltralightJob;

static bool tms_ultralight_run(MfUltralightPoller* poller, const TmsUltralightJob* job) {
    if(job->read_data) {
        MfUltralightPageReadCommandData pages = {};
        if(mf_ultralight_poller_read_page(poller, job->page, &pages) != MfUltralightErrorNone) {
            return false;
        }
        memcpy(job->read_data, pages.page, TMS_UNIT_SIZE * TMS_UNITS_MAX);
        return true;
    }

    for(size_t i = 0; i < job->count; i++) {
        MfUltralightPage page;
        memcpy(page.data, &job->write_data[i * TMS_UNIT_SIZE], TMS_UNIT_SIZE);
        if(mf_ultralight_poller_write_page(poller, job->page + i, &page) !=
           MfUltralightErrorNone) {
            return false;
        }
    }
    return true;
}

static NfcCommand tms_ultralight_callback(NfcGenericEventEx event, void* context) {
    TmsUltralightJob* job = context;
    const Iso14443_3aPollerEvent* parent_event = event.parent_event_data;

    job->ok = parent_event->type == Iso14443_3aPollerEventTypeReady &&
              tms_ultralight_run(event.poller, job);
    furi_thread_flags_set(job->thread_id, TMS_FLAG_DONE);
    return NfcCommandStop;
}

static bool tms_ultralight_execute(Nfc* nfc, TmsUltralightJob* job) {
    job->thread_id = furi_thread_get_current_id();

    NfcPoller* poller = nfc_poller_alloc(nfc, NfcProtocolMfUltralight);
    nfc_poller_start_ex(poller, tms_ultralight_callback, job);
    furi_thread_flags_wait(TMS_FLAG_DONE, FuriFlagWaitAny, FuriWaitForever);
    nfc_poller_stop(poller);
    nfc_poller_free(poller);
    return job->ok;
}

bool tms_ultralight_read(Nfc* nfc, uint8_t page, uint8_t* data) {
    TmsUltralightJob job = {.page = page, .read_data = data};
    return tms_ultralight_execute(nfc, &job);
}

bool tms_ultralight_write(Nfc* nfc, uint8_t page, size_t count, const uint8_t* data) {
    TmsUltralightJob job = {.page = page, .count = count, .write_data = data};
    return tms_ultralight_execute(nfc, &job);
}

// ISO 15693
//
// Talks to the tag directly: the firmware's own poller reads the whole tag each
// time it starts, and has no command for writing.

typedef struct TmsIso15693Job TmsIso15693Job;

struct TmsIso15693Job {
    Nfc* nfc;
    FuriThreadId thread_id;
    BitBuffer* tx;
    BitBuffer* rx;
    bool (*run)(TmsIso15693Job* job);

    uint8_t block;
    size_t count;
    const uint8_t* request;
    size_t request_len;
    uint8_t* response;
    size_t response_len;
    bool ok;
};

/** Send job->tx. On success job->rx holds the response flags and data, without CRC. */
static bool tms_iso15693_transceive(TmsIso15693Job* job, uint32_t fwt) {
    iso13239_crc_append(Iso13239CrcTypeDefault, job->tx);
    bit_buffer_reset(job->rx);
    if(nfc_poller_trx(job->nfc, job->tx, job->rx, fwt) != NfcErrorNone) return false;
    if(bit_buffer_get_size_bytes(job->rx) <= ISO13239_CRC_SIZE) return false;
    if(!iso13239_crc_check(Iso13239CrcTypeDefault, job->rx)) return false;
    iso13239_crc_trim(job->rx);
    return (bit_buffer_get_byte(job->rx, 0) & ISO15693_3_RESP_FLAG_ERROR) == 0;
}

static bool tms_iso15693_run_command(TmsIso15693Job* job) {
    bit_buffer_reset(job->tx);
    bit_buffer_append_bytes(job->tx, job->request, job->request_len);
    if(!tms_iso15693_transceive(job, TMS_ISO15693_WRITE_FWT_FC)) return false;

    const size_t size = bit_buffer_get_size_bytes(job->rx);
    if(size > TMS_ISO15693_RX_MAX) return false;
    bit_buffer_write_bytes(job->rx, job->response, size);
    job->response_len = size;
    return true;
}

static bool tms_iso15693_run_read(TmsIso15693Job* job) {
    for(size_t i = 0; i < job->count; i++) {
        bit_buffer_reset(job->tx);
        bit_buffer_append_byte(job->tx, TMS_ISO15693_FLAGS);
        bit_buffer_append_byte(job->tx, ISO15693_3_CMD_READ_BLOCK);
        bit_buffer_append_byte(job->tx, job->block + i);
        if(!tms_iso15693_transceive(job, ISO15693_3_FDT_POLL_FC)) return false;
        if(bit_buffer_get_size_bytes(job->rx) != 1 + TMS_UNIT_SIZE) return false;
        memcpy(&job->response[i * TMS_UNIT_SIZE], bit_buffer_get_data(job->rx) + 1, TMS_UNIT_SIZE);
    }
    return true;
}

static bool tms_iso15693_run_write(TmsIso15693Job* job) {
    for(size_t i = 0; i < job->count; i++) {
        bit_buffer_reset(job->tx);
        bit_buffer_append_byte(job->tx, TMS_ISO15693_FLAGS);
        bit_buffer_append_byte(job->tx, ISO15693_3_CMD_WRITE_BLOCK);
        bit_buffer_append_byte(job->tx, job->block + i);
        bit_buffer_append_bytes(job->tx, &job->request[i * TMS_UNIT_SIZE], TMS_UNIT_SIZE);
        if(!tms_iso15693_transceive(job, TMS_ISO15693_WRITE_FWT_FC)) return false;
    }
    return true;
}

static NfcCommand tms_iso15693_callback(NfcEvent event, void* context) {
    TmsIso15693Job* job = context;
    if(event.type != NfcEventTypePollerReady) return NfcCommandContinue;

    job->ok = job->run(job);
    furi_thread_flags_set(job->thread_id, TMS_FLAG_DONE);
    return NfcCommandStop;
}

static bool tms_iso15693_execute(Nfc* nfc, TmsIso15693Job* job) {
    job->nfc = nfc;
    job->thread_id = furi_thread_get_current_id();
    job->tx = bit_buffer_alloc(TMS_ISO15693_BUFFER);
    job->rx = bit_buffer_alloc(TMS_ISO15693_BUFFER);

    nfc_config(nfc, NfcModePoller, NfcTechIso15693);
    nfc_set_guard_time_us(nfc, ISO15693_3_GUARD_TIME_US);
    nfc_set_fdt_poll_fc(nfc, ISO15693_3_FDT_POLL_FC);
    nfc_set_fdt_poll_poll_us(nfc, ISO15693_3_POLL_POLL_MIN_US);
    nfc_start(nfc, tms_iso15693_callback, job);
    furi_thread_flags_wait(TMS_FLAG_DONE, FuriFlagWaitAny, FuriWaitForever);
    nfc_stop(nfc);

    bit_buffer_free(job->tx);
    bit_buffer_free(job->rx);
    return job->ok;
}

size_t
    tms_iso15693_command(Nfc* nfc, const uint8_t* request, size_t request_len, uint8_t* response) {
    if(request_len + ISO13239_CRC_SIZE > TMS_ISO15693_BUFFER) return 0;
    TmsIso15693Job job = {
        .run = tms_iso15693_run_command,
        .request = request,
        .request_len = request_len,
        .response = response,
    };
    return tms_iso15693_execute(nfc, &job) ? job.response_len : 0;
}

bool tms_iso15693_inventory(Nfc* nfc, uint8_t uid[TMS_ISO15693_UID]) {
    const uint8_t request[] = {
        TMS_ISO15693_FLAGS | ISO15693_3_REQ_FLAG_INVENTORY_T5 | ISO15693_3_REQ_FLAG_T5_N_SLOTS_1,
        ISO15693_3_CMD_INVENTORY,
        0x00,
    };
    // Response: flags, DSFID, UID with its least significant byte first.
    uint8_t response[TMS_ISO15693_RX_MAX];
    if(tms_iso15693_command(nfc, request, sizeof(request), response) != 2 + TMS_ISO15693_UID) {
        return false;
    }
    for(size_t i = 0; i < TMS_ISO15693_UID; i++) {
        uid[i] = response[1 + TMS_ISO15693_UID - i];
    }
    return true;
}

bool tms_iso15693_read(Nfc* nfc, uint8_t block, size_t count, uint8_t* data) {
    TmsIso15693Job job = {
        .run = tms_iso15693_run_read,
        .block = block,
        .count = count,
        .response = data,
    };
    return tms_iso15693_execute(nfc, &job);
}

bool tms_iso15693_write(Nfc* nfc, uint8_t block, size_t count, const uint8_t* data) {
    TmsIso15693Job job = {
        .run = tms_iso15693_run_write,
        .block = block,
        .count = count,
        .request = data,
    };
    return tms_iso15693_execute(nfc, &job);
}
