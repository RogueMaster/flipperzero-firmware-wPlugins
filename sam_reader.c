#include "sam_reader.h"

#include "seader_i.h"
#include "seader_worker_i.h"
#include "t_1.h"
#include "trace_log.h"
#include "plugin_loader.h"
#include "resource_instrumentation.h"
#include "usb_sam_reader_fal/usb_sam_reader_interface.h"

#include <storage/storage.h>
#include <flipper_format/flipper_format.h>

static bool seader_reader_relay_once(
    Seader* seader,
    SeaderReader* reader,
    const uint8_t* apdu,
    uint16_t apdu_len,
    uint8_t* out,
    uint16_t out_cap,
    uint16_t* out_len,
    uint32_t timeout_ms);

#define TAG                        "SeaderReader"
#define SEADER_USB_SAM_PLUGIN_PATH APP_ASSETS_PATH("plugins/plugin_usb_sam_reader.fal")

#define SEADER_READER_CFG_PATH STORAGE_APP_DATA_PATH_PREFIX "/usb_reader.conf"
static const char* seader_reader_cfg_header = "Seader USB Reader";
static const uint32_t seader_reader_cfg_version = 1;

/* Grace SAM ATR used only if the live ATR was not captured. */
static const uint8_t SEADER_READER_FALLBACK_ATR[] =
    {0x3b, 0x95, 0x96, 0x80, 0xb1, 0xfe, 0x55, 0x1f, 0xc7, 0x47, 0x72, 0x61, 0x63, 0x65, 0x13};

struct SeaderReader {
    SeaderReaderConfig cfg;

    FuriMutex* lock;
    FuriSemaphore* resp_ready;

    bool waiting;
    uint32_t resp_len;
    uint8_t resp_buf[SEADER_READER_MAX_APDU];
    PluginManager* plugin_manager;
    const PluginUsbSamReader* plugin;
    void* plugin_context;
};

/* -------------------- Persisted identity (name + PID) -------------------- */

void seader_reader_settings_load(Seader* seader) {
    furi_check(seader);
    SeaderReaderConfig identity;
    seader_reader_config_default(&identity);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    FuriString* tmp = furi_string_alloc();
    uint32_t version = 0;
    do {
        if(!flipper_format_file_open_existing(file, SEADER_READER_CFG_PATH)) break;
        if(!flipper_format_read_header(file, tmp, &version)) break;
        if(furi_string_cmp_str(tmp, seader_reader_cfg_header) ||
           version != seader_reader_cfg_version)
            break;
        if(flipper_format_read_string(file, "Manufacturer", tmp)) {
            seader_reader_identity_apply(&identity, furi_string_get_cstr(tmp), NULL, 0U, false);
        }
        if(flipper_format_read_string(file, "Product", tmp)) {
            seader_reader_identity_apply(&identity, NULL, furi_string_get_cstr(tmp), 0U, false);
        }
        uint32_t pid = 0;
        const bool has_pid = flipper_format_read_uint32(file, "PID", &pid, 1);
        seader_reader_identity_apply(&identity, NULL, NULL, pid, has_pid);
    } while(false);
    strlcpy(seader->reader_manufacturer, identity.manufacturer, SEADER_READER_NAME_MAX);
    strlcpy(seader->reader_product, identity.product, SEADER_READER_NAME_MAX);
    seader->reader_pid = identity.pid;
    furi_string_free(tmp);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

void seader_reader_settings_save(Seader* seader) {
    furi_check(seader);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_file_alloc(storage);
    do {
        if(!flipper_format_file_open_always(file, SEADER_READER_CFG_PATH)) break;
        if(!flipper_format_write_header_cstr(
               file, seader_reader_cfg_header, seader_reader_cfg_version))
            break;
        if(!flipper_format_write_string_cstr(file, "Manufacturer", seader->reader_manufacturer))
            break;
        if(!flipper_format_write_string_cstr(file, "Product", seader->reader_product)) break;
        uint32_t pid = seader->reader_pid;
        if(!flipper_format_write_uint32(file, "PID", &pid, 1)) break;
    } while(false);
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

/* -------------------- CCID gadget callbacks -------------------- */

/* Called from the USB gadget on ICC power-on (USB thread). */
/* Grace getSamVersion single-shot, used as a sacrificial warm-up. */
static const uint8_t SEADER_READER_WARMUP[] = {
    0xA0,
    0xDA,
    0x02,
    0x63,
    0x00,
    0x00,
    0x0A,
    0x44,
    0x0A,
    0x44,
    0x00,
    0x00,
    0x00,
    0xA0,
    0x02,
    0x82,
    0x00,
    0x00,
    0x00};

static void seader_reader_get_atr(void* ctx, uint8_t* atr, uint16_t* atr_len) {
    Seader* seader = ctx;
    SeaderReader* reader = seader->reader;

    /* Warm up the SAM link on power-on: the first exchange after connect can be
       dropped/rejected (SamKeyScan resets+retries for the same reason), so send
       a sacrificial getSamVersion and discard the result before the host's real
       commands arrive. */
    if(reader) {
        uint8_t scratch[64];
        uint16_t slen = 0;
        seader_reader_relay_once(
            seader,
            reader,
            SEADER_READER_WARMUP,
            sizeof(SEADER_READER_WARMUP),
            scratch,
            sizeof(scratch),
            &slen,
            1000); /* short timeout so a mute SAM doesn't stall SCardConnect */
    }

    if(seader->ATR_len > 0 && seader->ATR_len <= SEADER_MAX_ATR_SIZE) {
        memcpy(atr, seader->ATR, seader->ATR_len);
        *atr_len = (uint16_t)seader->ATR_len;
    } else {
        memcpy(atr, SEADER_READER_FALLBACK_ATR, sizeof(SEADER_READER_FALLBACK_ATR));
        *atr_len = (uint16_t)sizeof(SEADER_READER_FALLBACK_ATR);
    }
    SEADER_LOG_I(TAG, "ICC power on, ATR len=%u", (unsigned)*atr_len);
}

/* Relay one APDU to the SAM and block for its response. Copies up to out_cap
   bytes into out and sets *out_len. Runs on the ccid worker thread; the UART-RX
   thread wakes us via seader_reader_sam_response. Returns true on success. */
static bool seader_reader_relay_once(
    Seader* seader,
    SeaderReader* reader,
    const uint8_t* apdu,
    uint16_t apdu_len,
    uint8_t* out,
    uint16_t out_cap,
    uint16_t* out_len,
    uint32_t timeout_ms) {
    if(apdu_len == 0 || apdu_len > SEADER_READER_MAX_APDU) return false;

    furi_semaphore_acquire(reader->resp_ready, 0); /* drain stale token */
    furi_mutex_acquire(reader->lock, FuriWaitForever);
    reader->resp_len = 0;
    reader->waiting = true;
    furi_mutex_release(reader->lock);

    seader_trace_hex("Reader", "SAM TX", apdu, apdu_len);

    SeaderUartBridge* uart = seader->uart;
    if(uart->T == 1) {
        if(!seader_send_t1(uart, (uint8_t*)apdu, apdu_len)) {
            furi_mutex_acquire(reader->lock, FuriWaitForever);
            reader->waiting = false;
            furi_mutex_release(reader->lock);
            return false;
        }
    } else {
        seader_ccid_XfrBlock(uart, (uint8_t*)apdu, apdu_len);
    }

    FuriStatus st = furi_semaphore_acquire(reader->resp_ready, furi_ms_to_ticks(timeout_ms));

    bool ok = false;
    furi_mutex_acquire(reader->lock, FuriWaitForever);
    reader->waiting = false;
    if(st == FuriStatusOk && reader->resp_len >= 2) {
        uint16_t n = (uint16_t)reader->resp_len;
        seader_trace_hex("Reader", "SAM RX", reader->resp_buf, reader->resp_len);
        if(n > out_cap) n = out_cap;
        memcpy(out, reader->resp_buf, n);
        *out_len = n;
        ok = true;
    } else {
        seader_trace(
            "Reader", "SAM RX none/short st=%d len=%lu", st, (unsigned long)reader->resp_len);
    }
    furi_mutex_release(reader->lock);
    return ok;
}

/* The plugin owns host-facing normalization and chaining. This callback is the
   one canonical, single-command SAM transport. */
static bool seader_reader_transceive(
    void* ctx,
    const uint8_t* apdu,
    uint16_t apdu_len,
    uint8_t* resp,
    uint16_t resp_capacity,
    uint16_t* resp_len) {
    Seader* seader = ctx;
    SeaderReader* reader = seader->reader;
    if(!reader) {
        *resp_len = 0;
        return false;
    }

    return seader_reader_relay_once(
        seader, reader, apdu, apdu_len, resp, resp_capacity, resp_len, SEADER_READER_TIMEOUT_MS);
}

/* -------------------- SAM response (UART-RX thread context) --------------- */

bool seader_reader_sam_response(Seader* seader, uint8_t* apdu, uint32_t len) {
    furi_check(seader);
    SeaderReader* reader = seader->reader;
    if(!reader) {
        return false;
    }

    furi_mutex_acquire(reader->lock, FuriWaitForever);
    if(reader->waiting) {
        uint32_t n = len;
        if(n > sizeof(reader->resp_buf)) {
            n = sizeof(reader->resp_buf);
        }
        memcpy(reader->resp_buf, apdu, n);
        reader->resp_len = n;
        furi_semaphore_release(reader->resp_ready);
    } else {
        SEADER_LOG_D(TAG, "Dropping unsolicited SAM response len=%lu", (unsigned long)len);
    }
    furi_mutex_release(reader->lock);
    return true;
}

uint32_t seader_reader_apdu_count(Seader* seader) {
    UsbSamReaderStats stats;
    if(!seader || !seader->reader || !seader->reader->plugin || !seader->reader->plugin_context)
        return 0;
    seader->reader->plugin->get_stats(seader->reader->plugin_context, &stats);
    return stats.apdu_count;
}

const char* seader_reader_active_name(Seader* seader) {
    if(!seader || !seader->reader) {
        return SEADER_READER_DEFAULT_PRODUCT;
    }
    return seader->reader->cfg.product;
}

uint32_t seader_reader_ccid_count(Seader* seader) {
    UsbSamReaderStats stats;
    if(!seader || !seader->reader || !seader->reader->plugin || !seader->reader->plugin_context)
        return 0;
    seader->reader->plugin->get_stats(seader->reader->plugin_context, &stats);
    return stats.ccid_count;
}

const char* seader_reader_ccid_last_name(Seader* seader) {
    UsbSamReaderStats stats;
    if(!seader || !seader->reader || !seader->reader->plugin || !seader->reader->plugin_context)
        return "-";
    seader->reader->plugin->get_stats(seader->reader->plugin_context, &stats);
    return stats.last_command ? stats.last_command : "-";
}

void seader_reader_ccid_debug(Seader* seader, uint16_t* atr_len, int32_t* tx_last) {
    UsbSamReaderStats stats = {0};
    if(seader && seader->reader && seader->reader->plugin && seader->reader->plugin_context) {
        seader->reader->plugin->get_stats(seader->reader->plugin_context, &stats);
    }
    if(atr_len) *atr_len = stats.atr_length;
    if(tx_last) *tx_last = stats.last_usb_write;
}

/* -------------------- Lifecycle (worker thread) --------------------------- */

static SeaderReader* seader_reader_alloc(void) {
    SeaderReader* reader = malloc(sizeof(SeaderReader));
    memset(reader, 0, sizeof(SeaderReader));
    seader_reader_config_default(&reader->cfg);
    reader->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    reader->resp_ready = furi_semaphore_alloc(1, 0);
    return reader;
}

static void seader_reader_free(SeaderReader* reader) {
    if(!reader) {
        return;
    }
    furi_semaphore_free(reader->resp_ready);
    furi_mutex_free(reader->lock);
    free(reader);
}

static void seader_reader_plugin_release(SeaderReader* reader) {
    if(!reader) return;
    const bool had_plugin = reader->plugin_manager != NULL;
    if(reader->plugin && reader->plugin_context) {
        reader->plugin->stop(reader->plugin_context);
        reader->plugin->free(reader->plugin_context);
        reader->plugin_context = NULL;
    }
    reader->plugin = NULL;
    if(reader->plugin_manager) {
        seader_plugin_unload(&reader->plugin_manager);
    }
    if(had_plugin) {
        seader_resource_instrumentation_transition(SeaderResourceCheckpointReaderTransition);
    }
}

static bool seader_reader_plugin_acquire(Seader* seader, SeaderReader* reader) {
    const SeaderPluginSpec spec = {
        USB_SAM_READER_PLUGIN_APP_ID,
        USB_SAM_READER_PLUGIN_API_VERSION,
        SEADER_USB_SAM_PLUGIN_PATH};
    reader->plugin = seader_plugin_load(&spec, &reader->plugin_manager);
    if(!reader->plugin) {
        SEADER_LOG_E(TAG, "Failed to load USB SAM Reader plugin");
        seader_reader_plugin_release(reader);
        return false;
    }

    UsbSamReaderIdentity identity = {
        .vid = reader->cfg.vid,
        .pid = reader->cfg.pid,
    };
    strlcpy(identity.manufacturer, reader->cfg.manufacturer, sizeof(identity.manufacturer));
    strlcpy(identity.product, reader->cfg.product, sizeof(identity.product));
    const UsbSamReaderHost host = {
        .context = seader,
        .get_atr = seader_reader_get_atr,
        .transceive = seader_reader_transceive,
    };
    reader->plugin_context = reader->plugin->alloc(&identity, &host);
    if(!reader->plugin_context || !reader->plugin->start(reader->plugin_context)) {
        SEADER_LOG_E(TAG, "Failed to start USB SAM Reader plugin");
        seader_reader_plugin_release(reader);
        return false;
    }
    seader_resource_instrumentation_transition(SeaderResourceCheckpointReaderTransition);
    return true;
}

void seader_reader_run(Seader* seader) {
    furi_check(seader);
    if(!seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUsbCcid)) return;
    if(seader->mode_runtime != SeaderModeRuntimeNone || seader->plugin_hf || seader->plugin_uhf ||
       seader->loclass.manager) {
        SEADER_LOG_E(TAG, "Reject USB SAM reader while another feature is loaded");
        return;
    }
    SeaderWorker* worker = seader->worker;
    furi_check(worker);

    SeaderReader* reader = seader_reader_alloc();
    seader->reader = reader;

    /* Apply the persisted, user-editable identity (falls back to defaults). */
    strlcpy(reader->cfg.manufacturer, seader->reader_manufacturer, SEADER_READER_NAME_MAX);
    if(seader->reader_product[0]) {
        strlcpy(reader->cfg.product, seader->reader_product, SEADER_READER_NAME_MAX);
    }
    if(seader->reader_pid) {
        reader->cfg.pid = seader->reader_pid;
    }

    if(!seader_reader_plugin_acquire(seader, reader)) {
        seader->reader = NULL;
        seader_reader_free(reader);
        return;
    }

    uint32_t last_ccid = UINT32_MAX;
    while(seader_worker_get_state(worker) == SeaderWorkerStateReaderEmulation) {
        furi_delay_ms(50);
        /* Refresh the UI on any CCID activity (PowerOn/SlotStatus/XfrBlock/...),
           not just relayed APDUs, so the on-screen command indicator is live. */
        uint32_t ccid = seader_reader_ccid_count(seader);
        if(ccid != last_ccid) {
            last_ccid = ccid;
            if(worker->callback) {
                worker->callback(SeaderWorkerEventReaderUpdate, worker->context);
            }
        }
    }

    seader_reader_plugin_release(reader);
    seader->reader = NULL;
    seader_reader_free(reader);
}
