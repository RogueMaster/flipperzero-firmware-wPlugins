#include <furi.h>
#include <furi/core/memmgr_heap.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include "chat_keyboard.h"
#include "capture_codec.h"
#include "channel_catalog.h"
#include "node_cache.h"
#include "node_index.h"
#include "mc_private.h"
#include "decode_policy.h"
#include <gui/view_dispatcher.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <subghz/devices/devices.h>
#include <subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <stdio.h>
#include <string.h>
#include "detector.h"
#include "payload.h"
#include "profiles.h"
#include "report.h"
#include "protocol.h"
#include <toolbox/saved_struct.h>

#define HISTORY       8
#define STREAM_BYTES  6144
#define CAPTURE_WORDS 6144
#define PRE_WORDS     256

typedef struct {
    LoraDetection event;
    uint32_t frequency, count, tick, generation;
    int rssi;
    uint8_t payload_state, payload_length, copies;
    uint8_t crc_corrections;
    int8_t packet_type;
    uint8_t query_reply;
    char name[33], detail[68];
} Heard;
typedef struct {
    Heard heard[HISTORY];
    unsigned count, scroll, requested, active;
    bool survey, logging, log_error, radio_error, stop, details, decode_available;
    uint32_t drops, rate, headroom, decode_started, decode_skipped;
    uint32_t hold_private_until;
    unsigned decode_progress;
    bool decoding, sound, mt_crypto, mc_crypto, backlight, settings_open, settings_error,
        settings_wait_release;
    uint8_t decode_mode, setting_row;
    bool identity_ready, channel_invalid;
    char hashtag[LORA_MC_CHANNEL_MAX + 1];
} Model;
typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* input;
    FuriStreamBuffer* stream;
    FuriThread* worker;
    FuriThread* decode_worker;
    FuriMessageQueue* decode_jobs;
    ViewPort* viewport;
    NotificationApp* notifications;
    Storage* storage;
    File* catalog_file;
    File* node_file;
    const SubGhzDevice* radio;
    LoraDetector detector;
    LoraPayload* payload;
    int16_t (*advert_metrics)[16];
    Model model, draw_model;
    unsigned profile;
    ViewDispatcher* keyboard;
    bool keyboard_saved;
    LoraIdentity identity;
    LoraMcChannel channel;
    LoraNodeCache node_cache;
    uint32_t generation;
    struct {
        uint32_t pre[PRE_WORDS];
        uint16_t data[CAPTURE_WORDS];
        unsigned pre_write, pre_count, count;
        uint64_t time_us, base_us, end_us, until_us;
        uint32_t frequency, bandwidth, generation, deadline;
        uint8_t decode_mode;
        bool mt_crypto, mc_crypto;
        LoraMcChannel channel;
        struct {
            uint64_t time_us;
            int rssi;
            uint32_t timestamp;
        } signals[8];
        unsigned signal_count;
        /* The same 2.5-second capture rarely contains four complete packets.
         * Retaining four results preserves the usual burst while freeing
         * heap for SD writes and the signed advert's decoder thread. */
        LoraPayloadResult best[4];
        unsigned best_count;
        bool capturing, busy;
    } capture;
    /* ISR writes; worker snapshots only with interrupts masked. Once loss is
     * latched, discard until RX is stopped and the whole stream is reset. */
    volatile bool overrun;
    volatile uint32_t dropped, pulses;
} App;

static bool catalog_read_at(void* context, uint32_t offset, void* out, size_t length);
static bool node_read_at(void* context, uint32_t offset, void* out, size_t length);
static bool node_write_at(void* context, uint32_t offset, const void* data, size_t length);
static uint32_t node_size(void* context);
static bool node_lookup(void* context, const uint8_t* prefix, unsigned length, char name[33]);

typedef struct {
    uint8_t logging, sound, decode_mode, mt_crypto, backlight, scanning, mc_crypto;
} Settings;
#define SETTINGS_COUNT 9
static const uint8_t setting_ids[] = {7, 8, 0, 1, 2, 3, 6, 4, 9};
static const char* decode_names[] = {"Off", "Quick", "Thorough"};
static const NotificationMessage packet_tone = {
    .type = NotificationMessageTypeSoundOn,
    .data.sound = {.frequency = 880, .volume = 0.5f}};
static const NotificationSequence packet_sound =
    {&packet_tone, &message_delay_100, &message_sound_off, NULL};
static int32_t generate_identity(void* context) {
    lora_identity_generate(context);
    return 0;
}
static void load_identity(App* a) {
    const char* path = EXT_PATH("apps_data/lora_detect_rx/identity.bin");
    uint8_t uid[12] = {0};
    size_t size = furi_hal_version_uid_size();
    if(size > sizeof(uid)) size = sizeof(uid);
    memcpy(uid, furi_hal_version_uid(), size);
    bool exists = storage_file_exists(a->storage, path);
    bool loaded = saved_struct_load(path, &a->identity, sizeof(a->identity), 0xBA, 1);
    /* A corrupt existing identity must never silently reset keys or packet IDs. */
    if(exists && !loaded) return;
    bool copied = loaded && memcmp(uid, a->identity.device_uid, sizeof(uid));
    if(!loaded || copied) {
        memset(&a->identity, 0, sizeof(a->identity));
        memcpy(a->identity.device_uid, uid, sizeof(uid));
        uint32_t node = 0;
        if(!copied)
            saved_struct_load(EXT_PATH("apps_data/lora_detect_rx/node.bin"), &node, 4, 0xB9, 1);
        if(node < 4 || node == UINT32_MAX || node == 0xf11f0001) {
            const uint8_t* mac = furi_hal_version_get_ble_mac();
            node = ((uint32_t)mac[2] << 24) | ((uint32_t)mac[3] << 16) | ((uint32_t)mac[4] << 8) |
                   mac[5];
            while(node < 4 || node == UINT32_MAX)
                node = furi_hal_random_get();
        }
        a->identity.mt_node = node;
        /* Key generation has a larger stack, released before RX/decoder startup. */
        FuriThread* generator =
            furi_thread_alloc_ex("LoRaKeys", 8192, generate_identity, &a->identity);
        furi_thread_start(generator);
        furi_thread_join(generator);
        furi_thread_free(generator);
        if(!saved_struct_save(path, &a->identity, sizeof(a->identity), 0xBA, 1)) return;
    }
    if(a->identity.mt_node < 4 || a->identity.mt_node == UINT32_MAX || !a->identity.mc_public[0] ||
       a->identity.mc_public[0] == 255)
        return;
    a->model.identity_ready = true;
}
static void load_settings(App* a) {
    Settings saved = {1, 1, 2, 1, 1, 0, 1};
    Settings loaded;
    if(saved_struct_load(
           EXT_PATH("apps_data/lora_detect_rx/settings.bin"), &loaded, sizeof(loaded), 0xAD, 4) &&
       loaded.logging <= 1 && loaded.sound <= 1 && loaded.decode_mode <= 2 &&
       loaded.mt_crypto <= 1 && loaded.backlight <= 1 && loaded.scanning <= 1 &&
       loaded.mc_crypto <= 1) {
        saved = loaded;
    } else {
        /* Migrate older settings while leaving scanning off by default. */
        uint8_t old[6] = {0};
        bool v3 =
            saved_struct_load(EXT_PATH("apps_data/lora_detect_rx/settings.bin"), old, 6, 0xAD, 3);
        bool v2 = !v3 && saved_struct_load(
                             EXT_PATH("apps_data/lora_detect_rx/settings.bin"), old, 5, 0xAD, 2);
        bool valid =
            v3 || v2 ||
            saved_struct_load(EXT_PATH("apps_data/lora_detect_rx/settings.bin"), old, 4, 0xAD, 1);
        if(valid && old[0] <= 1 && old[1] <= 1 && old[2] <= 2 && old[3] <= 1 &&
           (!(v2 || v3) || old[4] <= 1) && (!v3 || old[5] <= 1)) {
            saved.logging = old[0];
            saved.sound = old[1];
            saved.decode_mode = old[2];
            saved.mt_crypto = old[3];
            if(v2 || v3) saved.backlight = old[4];
            if(v3) saved.scanning = old[5];
        }
    }
    a->model.logging = saved.logging;
    a->model.sound = saved.sound;
    a->model.decode_mode = saved.decode_mode;
    a->model.mt_crypto = saved.mt_crypto;
    a->model.backlight = saved.backlight;
    a->model.survey = saved.scanning;
    a->model.mc_crypto = saved.mc_crypto;
    char hashtag[LORA_MC_CHANNEL_MAX + 1] = {0};
    if(saved_struct_load(
           EXT_PATH("apps_data/lora_detect_rx/hashtag.bin"), hashtag, sizeof(hashtag), 0xBC, 1) &&
       hashtag[LORA_MC_CHANNEL_MAX] == 0 && lora_mc_channel_init(&a->channel, hashtag))
        memcpy(a->model.hashtag, hashtag, sizeof(hashtag));
    uint8_t profile = 0;
    saved_struct_load(EXT_PATH("apps_data/lora_detect_rx/profile.bin"), &profile, 1, 0xAE, 1);
    a->model.requested = profile < LORA_PROFILE_COUNT ? profile : 0;
    a->profile = a->model.requested;
    load_identity(a);
}
static void save_settings(App* a) {
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    Settings saved = {
        a->model.logging,
        a->model.sound,
        a->model.decode_mode,
        a->model.mt_crypto,
        a->model.backlight,
        a->model.survey,
        a->model.mc_crypto};
    uint8_t profile = a->model.requested;
    furi_mutex_release(a->mutex);
    bool ok =
        storage_simply_mkdir(a->storage, EXT_PATH("apps_data/lora_detect_rx")) &&
        saved_struct_save(
            EXT_PATH("apps_data/lora_detect_rx/settings.bin"), &saved, sizeof(saved), 0xAD, 4);
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.settings_error =
        !ok ||
        !saved_struct_save(EXT_PATH("apps_data/lora_detect_rx/profile.bin"), &profile, 1, 0xAE, 1);
    furi_mutex_release(a->mutex);
}

static uint32_t ticks_to_ms(uint32_t ticks) {
    return (uint32_t)((uint64_t)ticks * 1000 / furi_kernel_get_tick_frequency());
}

static void rx_callback(bool level, uint32_t duration, void* context) {
    App* a = context;
    ++a->pulses;
    uint32_t word = (level ? 0x80000000u : 0) | (duration & 0x7fffffffu);
    if(a->overrun || duration > 0x7fffffffu ||
       furi_stream_buffer_send(a->stream, &word, sizeof(word), 0) != sizeof(word)) {
        a->overrun = true;
        ++a->dropped;
    }
}

static void log_event(App* a, const Heard* h) {
    bool ok = storage_simply_mkdir(a->storage, EXT_PATH("apps_data/lora_detect_rx"));
    File* file = storage_file_alloc(a->storage);
    if(ok)
        ok = storage_file_open(
            file,
            EXT_PATH("apps_data/lora_detect_rx/detections.csv"),
            FSAM_WRITE,
            FSOM_OPEN_APPEND);
    if(ok && storage_file_size(file) == 0) {
        const char* header =
            "uptime_ms,frequency_hz,bandwidth_hz,sf,sync,preamble,period_us,rssi_dbm,label\n";
        ok = storage_file_write(file, header, strlen(header)) == strlen(header);
    }
    if(ok) {
        char line[180];
        int n = snprintf(
            line,
            sizeof(line),
            "%lu,%lu,%lu,%u,%d,%lu,%.3f,%d,%s\n",
            (unsigned long)ticks_to_ms(h->tick),
            (unsigned long)h->frequency,
            (unsigned long)h->event.bandwidth,
            h->event.sf,
            h->event.sync,
            (unsigned long)h->event.preamble_symbols,
            (double)h->event.period_us,
            h->rssi,
            lora_detection_label(&h->event));
        ok = n > 0 && n < (int)sizeof(line) && storage_file_write(file, line, n) == (size_t)n;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.log_error = !ok;
    furi_mutex_release(a->mutex);
}

#define traffic_type lora_traffic_type

/* Stream bounded chunks to avoid putting a maximum packet dump on the stack. */
static bool write_packet_hex(File* file, const LoraPayloadResult* r, bool lines) {
    char hex[65];
    for(size_t offset = 0; offset < r->decoded_bytes; offset += 32) {
        size_t n = lora_report_hex(hex, sizeof(hex), r, offset);
        if(!n || storage_file_write(file, hex, n) != n) return false;
        if(lines && storage_file_write(file, "\n", 1) != 1) return false;
    }
    return true;
}

static bool log_packet_hex(App* a, const LoraPayloadResult* r, int rssi, uint32_t timestamp) {
    File* file = storage_file_alloc(a->storage);
    bool ok = storage_file_open(
        file, EXT_PATH("apps_data/lora_detect_rx/packets.csv"), FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok && storage_file_size(file) == 0) {
        const char* header =
            "timestamp,frequency_hz,bandwidth_hz,sf,coding_rate,network,rssi_dbm,detection_us,status,complete,crc_present,received_crc,computed_crc,declared_bytes,recovered_bytes,combined_copies,hex\n";
        ok = storage_file_write(file, header, strlen(header)) == strlen(header);
    }
    if(ok) {
        char row[256], signal[16] = "";
        if(rssi != 1000) snprintf(signal, sizeof(signal), "%d", rssi);
        int n = snprintf(
            row,
            sizeof(row),
            "%lu,%lu,%lu,%u,%u,%s,%s,%llu,%s,%u,%u,%04X,%04X,%u,%u,%u,",
            (unsigned long)timestamp,
            (unsigned long)a->capture.frequency,
            (unsigned long)a->capture.bandwidth,
            r->sf,
            r->coding_rate,
            r->meshtastic ? "MT" : "MC",
            signal,
            (unsigned long long)r->detection_time,
            r->status == LoraPayloadCrcOk        ? "crc_ok" :
            r->crc_repaired                      ? "crc_repaired_tentative" :
            r->status == LoraPayloadHeaderFailed ? "header_failed" :
            !r->payload_complete                 ? "incomplete" :
            r->crc_present                       ? "crc_failed" :
                                                   "no_crc",
            r->payload_complete,
            r->crc_present,
            r->received_crc,
            r->computed_crc,
            r->length,
            r->decoded_bytes,
            r->combined_copies);
        ok = n > 0 && n < (int)sizeof(row) && storage_file_write(file, row, n) == (size_t)n;
        if(ok) ok = write_packet_hex(file, r, false);
        if(ok) ok = storage_file_write(file, "\n", 1) == 1;
    }
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

/* Plain UTF-8 text for the stock iPhone app's file viewer. */
static bool
    log_phone_report(App* a, const LoraPayloadResult* result, int rssi, uint32_t timestamp) {
    File* file = storage_file_alloc(a->storage);
    bool ok = storage_simply_mkdir(a->storage, EXT_PATH("apps_data/lora_detect_rx")) &&
              storage_file_open(
                  file,
                  EXT_PATH("apps_data/lora_detect_rx/LoRa Logs.txt"),
                  FSAM_WRITE,
                  FSOM_OPEN_APPEND);
    if(ok && storage_file_size(file) == 0) {
        const char* header = "LoRa Detect - traffic log\n\n"
                             "Logging defaults on. Hold OK opens settings.\n"
                             "Finished decode results appear below, oldest first.\n"
                             "Reopen this file on your phone to refresh.\n"
                             "Dates use the Flipper's clock at detection.\n"
                             "Names/types marked UNVERIFIED are tentative.\n"
                             "No node signatures are verified.\n\n";
        ok = storage_file_write(file, header, strlen(header)) == strlen(header);
    }
    if(ok && result) {
        char when[40] = "Detection time unavailable", entry[512];
        if(timestamp) {
            DateTime dt;
            datetime_timestamp_to_datetime(timestamp, &dt);
            snprintf(
                when,
                sizeof(when),
                "%04u-%02u-%02u %02u:%02u:%02u",
                dt.year,
                dt.month,
                dt.day,
                dt.hour,
                dt.minute,
                dt.second);
        }
        size_t n = lora_report_format(
            entry,
            sizeof(entry),
            result,
            when,
            a->capture.frequency,
            rssi,
            traffic_type(result->packet_type));
        ok = n && storage_file_write(file, entry, n) == n;
        if(ok && result->text[0]) {
            const char* label =
                result->packet_type == 17 ?
                    "Hashtag channel MAC matched; sender unverified\nChat: " :
                result->packet_type == 18 ?
                    "Private two-byte MAC matched; sender key from advert cache\nChat: " :
                result->packet_type == 46 ? "Matched sent-message receipt\nSent text: " :
                result->public_mac_ok ? "Public channel MAC matched; sender unverified\nChat: " :
                                        "Chat: ";
            ok = storage_file_write(file, label, strlen(label)) == strlen(label);
            if(ok && result->packet_type == 17) {
                char channel_line[48];
                int length = snprintf(
                    channel_line,
                    sizeof(channel_line),
                    "Channel: %s\n",
                    result->channel_name[0] ? result->channel_name : "Unknown");
                ok = length > 0 && length < (int)sizeof(channel_line) &&
                     storage_file_write(file, channel_line, length) == (size_t)length;
            }
            size_t len = strlen(result->text);
            if(ok) ok = storage_file_write(file, result->text, len) == len;
            if(ok) ok = storage_file_write(file, "\n\n", 2) == 2;
        }
        if(ok) {
            int used = snprintf(
                entry,
                sizeof(entry),
                "Payload hex: %u/%u bytes recovered%s\n",
                result->decoded_bytes,
                result->length,
                result->status == LoraPayloadHeaderFailed ? " (declared length untrusted)" : "");
            ok = used > 0 && used < (int)sizeof(entry) &&
                 storage_file_write(file, entry, used) == (size_t)used;
            if(ok) ok = write_packet_hex(file, result, true);
            if(ok) ok = storage_file_write(file, "\n", 1) == 1;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

static void log_payload(App* a, const LoraPayloadResult* r, int rssi, uint32_t timestamp) {
    File* file = storage_file_alloc(a->storage);
    bool ok =
        storage_simply_mkdir(a->storage, EXT_PATH("apps_data/lora_detect_rx")) &&
        storage_file_open(
            file, EXT_PATH("apps_data/lora_detect_rx/traffic.csv"), FSAM_WRITE, FSOM_OPEN_APPEND);
    if(ok && storage_file_size(file) == 0) {
        const char* header =
            "decoded_uptime_ms,frequency_hz,rssi_dbm,length,status,type,name,combined_copies\n";
        ok = storage_file_write(file, header, strlen(header)) == strlen(header);
    }
    if(ok) {
        char name[67], line[256], signal[16] = "";
        if(rssi != 1000) snprintf(signal, sizeof(signal), "%d", rssi);
        unsigned j = 0;
        for(unsigned i = 0; r->name[i] && i < sizeof(r->name) - 1; ++i) {
            if(r->name[i] == '"') name[j++] = '"';
            name[j++] = r->name[i];
        }
        name[j] = 0;
        int n = snprintf(
            line,
            sizeof(line),
            "%lu,%lu,%s,%u,%s,%s,\"%s\",%u\n",
            (unsigned long)ticks_to_ms(furi_get_tick()),
            (unsigned long)a->capture.frequency,
            signal,
            r->length,
            r->status == LoraPayloadCrcOk   ? "crc_ok_signature_unchecked" :
            r->crc_repaired                 ? "crc_repaired_tentative" :
            r->status == LoraPayloadDamaged ? "unverified" :
                                              "header_failed",
            traffic_type(r->packet_type),
            name,
            r->combined_copies);
        ok = n > 0 && n < (int)sizeof(line) && storage_file_write(file, line, n) == (size_t)n;
    }
    storage_file_close(file);
    storage_file_free(file);
    bool report_ok = log_phone_report(a, r, rssi, timestamp);
    bool hex_ok = log_packet_hex(a, r, rssi, timestamp);
    ok = ok && report_ok && hex_ok;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.log_error = !ok;
    furi_mutex_release(a->mutex);
}

static void cancel_pending(App* a) {
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    for(unsigned i = 0; i < a->model.count; ++i)
        if(a->model.heard[i].payload_state == 6) a->model.heard[i].payload_state = 5;
    furi_mutex_release(a->mutex);
}

static void payload_decoded(const LoraPayloadResult* raw, void* context) {
    App* a = context;
    LoraPayloadResult parsed = *raw;
    if(parsed.meshtastic && parsed.payload_complete) {
        lora_mt_describe(&parsed, a->capture.mt_crypto);
        if(parsed.packet_type == 33) {
            uint32_t to = (uint32_t)parsed.data[0] | ((uint32_t)parsed.data[1] << 8) |
                          ((uint32_t)parsed.data[2] << 16) | ((uint32_t)parsed.data[3] << 24);
            if(to == UINT32_MAX)
                snprintf(parsed.channel_name, sizeof(parsed.channel_name), "LongFast");
            else
                snprintf(
                    parsed.channel_name,
                    sizeof(parsed.channel_name),
                    "Private !%02X%02X%02X%02X",
                    parsed.data[7],
                    parsed.data[6],
                    parsed.data[5],
                    parsed.data[4]);
        }
    } else if(!parsed.meshtastic) {
        if(lora_mc_public_describe(&parsed, a->capture.mc_crypto))
            snprintf(parsed.channel_name, sizeof(parsed.channel_name), "Public");
        else if(lora_mc_channel_describe(&parsed, &a->capture.channel))
            snprintf(
                parsed.channel_name, sizeof(parsed.channel_name), "%s", a->capture.channel.name);
        else if(a->catalog_file)
            lora_catalog_describe(&parsed, catalog_read_at, a->catalog_file);
        if(parsed.channel_name[0])
            snprintf(
                parsed.detail,
                sizeof(parsed.detail),
                "%.20s: %.25s",
                parsed.channel_name,
                parsed.text);
        const LoraNodeCacheEntry* node = lora_node_cache_observe(&a->node_cache, &parsed);
        if(node && a->node_file) {
            LoraNodeIndexIo io = {a->node_file, node_read_at, node_write_at, node_size};
            if(lora_node_index_put(&io, node->key, node->name) == LoraNodeIndexUpdated)
                storage_file_sync(a->node_file);
        }
        lora_node_cache_enrich(
            &a->node_cache, &parsed, a->node_file ? node_lookup : NULL, a->node_file);
    }
    const LoraPayloadResult* result = &parsed;
    unsigned best = 0;
    for(; best < a->capture.best_count; ++best)
        if(a->capture.best[best].detection_time == result->detection_time) break;
    if(best == a->capture.best_count) {
        if(best == COUNT_OF(a->capture.best)) return;
        ++a->capture.best_count;
    } else if(!lora_payload_better(result, &a->capture.best[best]))
        return;
    a->capture.best[best] = *result;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    for(unsigned i = 0; i < a->model.count; ++i) {
        Heard* h = &a->model.heard[i];
        if(h->event.time_us == result->detection_time && h->generation == a->capture.generation &&
           h->frequency == a->capture.frequency) {
            h->payload_state = result->status == LoraPayloadCrcOk   ? 4 :
                               result->status == LoraPayloadDamaged ? 3 :
                                                                      2;
            h->payload_length = result->length;
            h->crc_corrections = result->crc_corrections;
            h->packet_type = result->packet_type;
            h->copies = result->combined_copies;
            if((result->packet_type == 16 || result->packet_type == 17 ||
                result->packet_type == 33) &&
               result->channel_name[0]) {
                /* The channel moves to the header; all body rows show text. */
                snprintf(h->name, sizeof(h->name), "%.32s", result->channel_name);
                snprintf(h->detail, sizeof(h->detail), "%.67s", result->text);
            } else if(result->packet_type == 2) {
                snprintf(h->name, sizeof(h->name), "%.32s", result->name);
                snprintf(h->detail, sizeof(h->detail), "%.47s", result->detail);
            } else {
                memcpy(h->name, result->name, sizeof(h->name));
                snprintf(h->detail, sizeof(h->detail), "%.47s", result->detail);
            }
            break;
        }
    }
    furi_mutex_release(a->mutex);
}

static uint8_t capture_start(App* a);

static void detected(const LoraDetection* event, void* context) {
    App* a = context;
    Heard h = {
        .event = *event,
        .frequency = lora_profiles[a->profile].frequency,
        .count = 1,
        .tick = furi_get_tick(),
        .rssi = (int)subghz_devices_get_rssi(a->radio)};
    h.packet_type = -1;
    h.generation = a->generation;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    bool decode = a->model.decode_mode != 0, sound = a->model.sound;
    bool backlight = a->model.backlight;
    furi_mutex_release(a->mutex);
    if(backlight) notification_message(a->notifications, &sequence_display_backlight_on);
    if(sound) notification_message(a->notifications, &packet_sound);
    if(a->payload && decode && lora_payload_supported(event)) h.payload_state = capture_start(a);
    if(h.payload_state == 6 && a->capture.signal_count < COUNT_OF(a->capture.signals)) {
        a->capture.signals[a->capture.signal_count].time_us = event->time_us;
        a->capture.signals[a->capture.signal_count].timestamp = furi_hal_rtc_get_timestamp();
        a->capture.signals[a->capture.signal_count++].rssi = h.rssi;
    }
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    Model* m = &a->model;
    /* Busy packets were not captured: do not let them evict the in-flight
     * packet or its results. They are still counted and logged below. */
    if(h.payload_state == 7) {
        ++m->decode_skipped;
        bool logging = m->logging;
        furi_mutex_release(a->mutex);
        if(logging) log_event(a, &h);
        return;
    }
    unsigned index = 0;
    for(; index < m->count; ++index) {
        Heard* old = &m->heard[index];
        if(!h.payload_state && old->frequency == h.frequency && old->event.sf == event->sf &&
           old->event.bandwidth == event->bandwidth && old->event.sync == event->sync) {
            h.count = old->count + 1;
            break;
        }
    }
    if(index == m->count && m->count < HISTORY) ++m->count;
    if(index >= HISTORY) index = HISTORY - 1;
    memmove(&m->heard[1], &m->heard[0], index * sizeof(Heard));
    m->heard[0] = h;
    bool logging = m->logging;
    furi_mutex_release(a->mutex);
    notification_message(a->notifications, &sequence_blink_green_10);
    if(logging) log_event(a, &h);
}

/* Radio worker records bounded snippets; it never performs payload decoding. */
static uint8_t capture_start(App* a) {
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    bool busy = a->capture.busy;
    if(!busy) {
        a->capture.busy = true;
        a->model.decode_progress = 0;
        a->capture.decode_mode = a->model.decode_mode;
        a->capture.mt_crypto = a->model.mt_crypto;
        a->capture.mc_crypto = a->model.mc_crypto;
        a->capture.channel = a->channel;
    }
    furi_mutex_release(a->mutex);
    if(busy) return a->capture.capturing ? 6 : 7;
    a->capture.count = 0;
    uint64_t span = 0;
    for(unsigned j = 0; j < a->capture.pre_count; ++j) {
        uint32_t word =
            a->capture
                .pre[(a->capture.pre_write + PRE_WORDS - a->capture.pre_count + j) % PRE_WORDS];
        furi_check(capture_pack(a->capture.data, &a->capture.count, CAPTURE_WORDS, word));
        span += word & 0x7fffffffu;
    }
    a->capture.base_us = a->capture.time_us - span;
    a->capture.frequency = lora_profiles[a->profile].frequency;
    a->capture.bandwidth = lora_profiles[a->profile].bandwidth;
    a->capture.generation = a->generation;
    a->capture.until_us = a->capture.time_us + 2500000;
    a->capture.deadline = furi_get_tick() + furi_ms_to_ticks(2500);
    a->capture.signal_count = 0;
    a->capture.capturing = true;
    return 6;
}

static void capture_finish(App* a) {
    a->capture.capturing = false;
    a->capture.end_us = a->capture.time_us;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.decoding = true;
    a->model.decode_progress = 0;
    a->model.decode_started = furi_get_tick();
    a->model.decode_skipped = 0;
    for(unsigned i = 0; i < a->model.count; ++i)
        if(a->model.heard[i].payload_state == 6) a->model.heard[i].payload_state = 1;
    furi_mutex_release(a->mutex);
    uint8_t job = 1;
    if(furi_message_queue_put(a->decode_jobs, &job, 0) != FuriStatusOk) {
        /* A late capture can find the one-slot worker queue occupied. Keep
         * RX alive and mark the capture skipped. */
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        for(unsigned i = 0; i < a->model.count; ++i)
            if(a->model.heard[i].generation == a->capture.generation &&
               a->model.heard[i].payload_state == 1)
                a->model.heard[i].payload_state = 7;
        ++a->model.decode_skipped;
        a->model.decoding = false;
        a->capture.busy = false;
        furi_mutex_release(a->mutex);
    }
}

static void capture_feed(App* a, uint32_t word) {
    a->capture.time_us += word & 0x7fffffffu;
    a->capture.pre[a->capture.pre_write] = word;
    a->capture.pre_write = (a->capture.pre_write + 1) % PRE_WORDS;
    if(a->capture.pre_count < PRE_WORDS) ++a->capture.pre_count;
    if(a->capture.capturing) {
        bool stored = capture_pack(a->capture.data, &a->capture.count, CAPTURE_WORDS, word);
        if(!stored || a->capture.count == CAPTURE_WORDS ||
           a->capture.time_us >= a->capture.until_us)
            capture_finish(a);
    }
}

static void replay_detected(const LoraDetection* e, void* context) {
    App* a = context;
    lora_payload_start(a->payload, e);
}

static bool decode_cancelled(void* context) {
    /* Let the GUI, USB and RX threads run between expensive symbols. */
    furi_delay_tick(1);
    App* a = context;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    bool stop = a->model.stop || a->model.decode_mode == 0;
    furi_mutex_release(a->mutex);
    return stop;
}

static bool decode_channel_mac(LoraPayloadResult* r, void* context) {
    App* a = context;
    if(a->capture.mc_crypto && lora_mc_public_describe(r, true)) return true;
    /* Keep SD I/O out of the recursive CRC search on the 4 KB worker stack.
     * Catalogue MAC checks run in payload_decoded after search returns. */
    return lora_mc_channel_describe(r, &a->capture.channel);
}

static bool catalog_read_at(void* context, uint32_t offset, void* out, size_t length) {
    File* file = context;
    return storage_file_seek(file, offset, true) && storage_file_read(file, out, length) == length;
}

static bool node_read_at(void* context, uint32_t offset, void* out, size_t length) {
    return catalog_read_at(context, offset, out, length);
}

static bool node_write_at(void* context, uint32_t offset, const void* data, size_t length) {
    File* file = context;
    /* The SD API rejects an absolute seek on a newly created empty file.
     * Sequential header and record appends already sit at EOF. */
    return (offset == storage_file_tell(file) || storage_file_seek(file, offset, true)) &&
           storage_file_write(file, data, length) == length;
}

static uint32_t node_size(void* context) {
    return storage_file_size(context);
}

static bool node_lookup(void* context, const uint8_t* prefix, unsigned length, char name[33]) {
    LoraNodeIndexIo io = {context, node_read_at, node_write_at, node_size};
    return lora_node_index_lookup(&io, prefix, length, name);
}

static void describe_addressed_private(App* a) {
    if(!a->model.identity_ready) return;
    for(unsigned i = 0; i < a->capture.best_count; ++i) {
        LoraPayloadResult* r = &a->capture.best[i];
        if(r->meshtastic || r->status != LoraPayloadCrcOk || !r->payload_complete ||
           r->length < 6 ||
           (r->packet_type != 0 && r->packet_type != 1 && r->packet_type != 2 &&
            r->packet_type != 7 && r->packet_type != 8))
            continue;
        uint8_t sender[32];
        const uint8_t* peer = NULL;
        if(r->packet_type != 7 && a->node_file) {
            unsigned at = (r->data[0] & 3) == 0 || (r->data[0] & 3) == 3 ? 5 : 1;
            if(at < r->length) {
                unsigned path = r->data[at++];
                at += (path & 63) * ((path >> 6) + 1);
                if(at + 1 < r->length && r->data[at] == a->identity.mc_public[0]) {
                    LoraNodeIndexIo io = {a->node_file, node_read_at, node_write_at, node_size};
                    if(lora_node_index_lookup_key(&io, r->data + at + 1, 1, sender)) peer = sender;
                }
            }
        }
        bool anonymous = r->packet_type == 7;
        if(!lora_mc_private_describe(r, &a->identity, peer)) continue;
        char peer_name[33] = "";
        if(a->node_file && r->packet_type == 18) {
            const uint8_t* key = peer;
            if(anonymous) {
                unsigned at = (r->data[0] & 3) == 0 || (r->data[0] & 3) == 3 ? 5 : 1;
                unsigned path = r->data[at++];
                at += (path & 63) * ((path >> 6) + 1);
                key = r->data + at + 1;
            }
            if(key) node_lookup(a->node_file, key, 32, peer_name);
        }
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        for(unsigned j = 0; j < a->model.count; ++j) {
            Heard* heard = &a->model.heard[j];
            if(heard->event.time_us == r->detection_time &&
               heard->generation == a->capture.generation &&
               heard->frequency == a->capture.frequency) {
                heard->packet_type = r->packet_type;
                if(r->packet_type == 18 && r->text[0]) {
                    snprintf(
                        heard->name,
                        sizeof(heard->name),
                        "Private: %.23s",
                        peer_name[0] ? peer_name : "unknown peer");
                    snprintf(heard->detail, sizeof(heard->detail), "%.67s", r->text);
                } else {
                    snprintf(heard->detail, sizeof(heard->detail), "%.47s", r->detail);
                }
            }
        }
        furi_mutex_release(a->mutex);
    }
}

/* Only a four-byte hash derived from our own sent plaintext can label an ACK.
 * Flood private replies normally carry that hash inside an authenticated PATH
 * envelope; plain ACKs may arrive on other routes. */
static int32_t decode_worker(void* context) {
    App* a = context;
    File* catalog_file = storage_file_alloc(a->storage);
    bool catalog_open = storage_file_open(
        catalog_file, APP_DATA_PATH("channels.bin"), FSAM_READ, FSOM_OPEN_EXISTING);
    if(!catalog_open) {
        storage_file_close(catalog_file);
        catalog_open = storage_file_open(
            catalog_file, APP_ASSETS_PATH("channels.bin"), FSAM_READ, FSOM_OPEN_EXISTING);
    }
    if(catalog_open)
        a->catalog_file = catalog_file;
    else {
        storage_file_close(catalog_file);
        storage_file_free(catalog_file);
        catalog_file = NULL;
    }
    File* node_file = storage_file_alloc(a->storage);
    bool node_open = storage_file_open(
        node_file,
        EXT_PATH("apps_data/lora_detect_rx/nodes.idx"),
        FSAM_READ_WRITE,
        FSOM_OPEN_ALWAYS);
    if(node_open) {
        LoraNodeIndexIo io = {node_file, node_read_at, node_write_at, node_size};
        if(lora_node_index_init(&io)) a->node_file = node_file;
    }
    if(!a->node_file) {
        if(node_open) storage_file_close(node_file);
        storage_file_free(node_file);
        node_file = NULL;
    }
    for(;;) {
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        bool stop = a->model.stop;
        furi_mutex_release(a->mutex);
        if(stop) break;
        uint8_t job;
        if(furi_message_queue_get(a->decode_jobs, &job, furi_ms_to_ticks(100)) != FuriStatusOk)
            continue;
        a->capture.best_count = 0;
        static const float phases[] = {0, -0.5f, -0.25f, 0.25f, 0.5f};
        unsigned passes = a->capture.decode_mode == 2 ? COUNT_OF(phases) : 1;
        for(unsigned phase = 0; phase < passes; ++phase) {
            lora_payload_init(a->payload, payload_decoded, a);
            a->payload->advert_metrics = a->advert_metrics;
            a->payload->channel_mac = decode_channel_mac;
            a->payload->phase_bias = phases[phase] * 1000000.0f / a->capture.bandwidth;
            a->payload->cancelled = decode_cancelled;
            a->payload->time_us = a->capture.base_us;
            LoraDetector detector;
            lora_detector_init(&detector, a->capture.bandwidth, replay_detected, a);
            detector.time_us = a->capture.base_us;
            unsigned pulses = 0;
            for(unsigned i = 0; i < a->capture.count;) {
                if((pulses++ & 31) == 0) {
                    furi_mutex_acquire(a->mutex, FuriWaitForever);
                    stop = a->model.stop || a->model.decode_mode == 0;
                    a->model.decode_progress =
                        (phase * a->capture.count + i) * 100 / (passes * a->capture.count);
                    furi_mutex_release(a->mutex);
                    if(stop) break;
                    furi_delay_tick(1);
                }
                uint32_t word;
                if(!capture_unpack(a->capture.data, a->capture.count, &i, &word)) break;
                lora_payload_feed(a->payload, word >> 31, word & 0x7fffffffu);
                lora_detector_feed(&detector, word >> 31, word & 0x7fffffffu);
            }
            if(stop) break;
            lora_payload_end(a->payload);
            describe_addressed_private(a);
            if(a->model.identity_ready &&
               (lora_decode_foreign_direct(
                    a->capture.best,
                    a->capture.best_count,
                    a->capture.signal_count,
                    a->identity.mc_public[0]) ||
                (a->capture.best_count == 1 && a->capture.signal_count == 1 &&
                 a->capture.best[0].packet_type == 18 &&
                 a->capture.best[0].status == LoraPayloadCrcOk)))
                break;
        }
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        bool logging = a->model.logging && !a->model.stop;
        furi_mutex_release(a->mutex);
        if(logging)
            for(unsigned i = 0; i < a->capture.best_count; ++i) {
                const LoraPayloadResult* result = &a->capture.best[i];
                int rssi = 1000;
                uint32_t timestamp = 0;
                for(unsigned j = 0; j < a->capture.signal_count; ++j)
                    if(a->capture.signals[j].time_us == result->detection_time) {
                        rssi = a->capture.signals[j].rssi;
                        timestamp = a->capture.signals[j].timestamp;
                    }
                log_payload(a, result, rssi, timestamp);
            }
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        for(unsigned i = 0; i < a->model.count; ++i) {
            Heard* h = &a->model.heard[i];
            if(h->generation == a->capture.generation && h->payload_state == 1)
                h->payload_state = stop ? 5 : 8;
        }
        a->model.decoding = false;
        a->model.decode_progress = 100;
        a->capture.busy = false;
        bool wake_display = !stop && !a->model.stop && a->model.backlight;
        furi_mutex_release(a->mutex);
        if(wake_display) notification_message(a->notifications, &sequence_display_backlight_on);
    }
    a->catalog_file = NULL;
    if(catalog_file) {
        storage_file_close(catalog_file);
        storage_file_free(catalog_file);
    }
    a->node_file = NULL;
    if(node_file) {
        storage_file_close(node_file);
        storage_file_free(node_file);
    }
    return 0;
}

/* Called only with RX stopped (also true at initial setup). */
static void tune(App* a) {
    const LoraProfile* p = &lora_profiles[a->profile];
    subghz_devices_idle(a->radio);
    furi_stream_buffer_reset(a->stream);
    a->overrun = false;
    lora_detector_init(&a->detector, p->bandwidth, detected, a);
    if(a->capture.capturing) {
        a->capture.capturing = false;
        cancel_pending(a);
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        a->capture.busy = false;
        furi_mutex_release(a->mutex);
    }
    a->capture.pre_count = a->capture.pre_write = 0;
    a->capture.time_us = 0;
    ++a->generation;
    subghz_devices_load_preset(a->radio, FuriHalSubGhzPresetCustom, lora_presets[p->preset]);
    subghz_devices_set_frequency(a->radio, p->frequency);
    subghz_devices_flush_rx(a->radio);
    subghz_devices_start_async_rx(a->radio, rx_callback, a);
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.active = a->profile;
    furi_mutex_release(a->mutex);
}

static void try_decoder_alloc(App* a) {
    if(a->payload || memmgr_get_free_heap() < sizeof(LoraPayload) + 8192 ||
       memmgr_heap_get_max_free_block() < sizeof(LoraPayload))
        return;
    a->payload = malloc(sizeof(LoraPayload));
    memset(a->payload, 0, sizeof(*a->payload));
    a->decode_jobs = furi_message_queue_alloc(1, sizeof(uint8_t));
    a->decode_worker = furi_thread_alloc_ex("LoRaDecode", 5120, decode_worker, a);
    if(memmgr_get_free_heap() > sizeof(int16_t[264][16]) + 4096 &&
       memmgr_heap_get_max_free_block() >= sizeof(int16_t[264][16]))
        a->advert_metrics = malloc(sizeof(int16_t[264][16]));
    furi_thread_set_priority(a->decode_worker, FuriThreadPriorityNormal);
    furi_thread_start(a->decode_worker);
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.decode_available = true;
    furi_mutex_release(a->mutex);
}

static int32_t worker(void* context) {
    App* a = context;
    subghz_devices_init();
    a->radio = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!a->radio) {
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        a->model.radio_error = true;
        furi_mutex_release(a->mutex);
        subghz_devices_deinit();
        return 0;
    }
    subghz_devices_reset(a->radio);
    tune(a);
    uint32_t hop = furi_get_tick(), stats = hop, previous_pulses = 0;
    uint32_t min_free = STREAM_BYTES, memory_check = 0;
    bool was_survey = false;
    for(;;) {
        furi_mutex_acquire(a->mutex, FuriWaitForever);
        bool stop = a->model.stop, survey = a->model.survey, decode = a->model.decode_mode != 0;
        unsigned requested = a->model.requested;
        furi_mutex_release(a->mutex);
        if(stop) break;
        if(!a->payload && furi_get_tick() - memory_check >= furi_ms_to_ticks(1000)) {
            memory_check = furi_get_tick();
            try_decoder_alloc(a);
        }
        if(!decode && a->capture.capturing) {
            a->capture.capturing = false;
            cancel_pending(a);
            furi_mutex_acquire(a->mutex, FuriWaitForever);
            a->capture.busy = false;
            furi_mutex_release(a->mutex);
        }
        uint32_t now = furi_get_tick();
        if(a->capture.capturing && (int32_t)(now - a->capture.deadline) >= 0) capture_finish(a);
        if(survey && !was_survey) hop = now;
        was_survey = survey;
        if(requested != a->profile || (survey && now - hop >= furi_ms_to_ticks(10000))) {
            if(requested == a->profile) {
                requested = (a->profile + 1) % LORA_PROFILE_COUNT;
                furi_mutex_acquire(a->mutex, FuriWaitForever);
                /* Do not overwrite a manual selection arriving during this hop. */
                if(a->model.requested == a->profile) a->model.requested = requested;
                furi_mutex_release(a->mutex);
            }
            subghz_devices_stop_async_rx(a->radio);
            a->profile = requested;
            tune(a);
            hop = now;
        }
        uint32_t words[64];
        size_t free_bytes = furi_stream_buffer_spaces_available(a->stream);
        if(free_bytes < min_free) min_free = free_bytes;
        size_t bytes =
            furi_stream_buffer_receive(a->stream, words, sizeof(words), furi_ms_to_ticks(20));
        FURI_CRITICAL_ENTER();
        bool lost = a->overrun;
        uint32_t drops = a->dropped, pulses = a->pulses;
        FURI_CRITICAL_EXIT();
        if(lost) {
            subghz_devices_stop_async_rx(a->radio);
            tune(a);
            min_free = 0;
        } else {
            for(size_t i = 0; i < bytes / sizeof(uint32_t); ++i) {
                if(a->payload) capture_feed(a, words[i]);
                lora_detector_feed(&a->detector, words[i] >> 31, words[i] & 0x7fffffffu);
            }
        }
        if(now - stats >= furi_ms_to_ticks(1000)) {
            furi_mutex_acquire(a->mutex, FuriWaitForever);
            a->model.rate =
                (uint32_t)((uint64_t)(pulses - previous_pulses) * 1000 / ticks_to_ms(now - stats));
            a->model.drops = drops;
            a->model.headroom = min_free;
            furi_mutex_release(a->mutex);
            stats = now;
            previous_pulses = pulses;
            min_free = STREAM_BYTES;
        }
    }
    subghz_devices_stop_async_rx(a->radio);
    subghz_devices_idle(a->radio);
    subghz_devices_sleep(a->radio);
    subghz_devices_deinit();
    return 0;
}

static bool listen_extra_status(const Model* m, char* text, size_t capacity) {
    UNUSED(m);
    UNUSED(text);
    UNUSED(capacity);
    return false;
}
#define LORA_LISTEN_HINT "Hold OK: menu"
#include "listen_ui.inc"
#undef LORA_LISTEN_HINT

static void draw(Canvas* canvas, void* context) {
    App* a = context;
    /* GUI service has a small stack: keep the history snapshot in app storage. */
    Model* m = &a->draw_model;
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    *m = a->model;
    furi_mutex_release(a->mutex);
    if(m->settings_open) {
        canvas_set_font(canvas, FontSecondary);
        char title[32];
        snprintf(
            title, sizeof(title), "Settings %u/%u (saved)", m->setting_row + 1, SETTINGS_COUNT);
        canvas_draw_str(canvas, 0, 8, title);
        const char* labels[] = {
            "Logging",
            "Packet sound",
            "Decode",
            "MT LongFast chat",
            "Auto backlight",
            "Scanning",
            "MC Public chat",
            "Channel",
            "Mode",
            "MC hashtag"};
        const char* values[] = {
            m->logging ? "On" : "Off",
            m->sound ? "On" : "Off",
            decode_names[m->decode_mode],
            m->mt_crypto ? "On" : "Off",
            m->backlight ? "On" : "Off",
            m->survey ? "On" : "Off",
            m->mc_crypto ? "On" : "Off",
            lora_profiles[m->requested].name,
            m->survey ? "Scan" : "Watch",
            m->hashtag[0] ? m->hashtag : "(none)"};
        char row[48];
        unsigned first = m->setting_row < 5 ? 0 : m->setting_row - 4;
        for(unsigned i = first; i < first + 5 && i < SETTINGS_COUNT; ++i) {
            snprintf(
                row,
                sizeof(row),
                "%c %s: %s",
                i == m->setting_row ? '>' : ' ',
                labels[setting_ids[i]],
                values[setting_ids[i]]);
            canvas_draw_str(canvas, 0, 18 + (i - first) * 9, row);
        }
        canvas_draw_str(
            canvas,
            0,
            64,
            m->channel_invalid ? "Use #name, no spaces" :
            m->settings_error  ? "Save failed - check SD" :
                                 "Right/OK change  Back close");
        return;
    }
    draw_listen(canvas, m);
}

static void keyboard_done(void* context) {
    App* a = context;
    a->keyboard_saved = true;
    view_dispatcher_stop(a->keyboard);
}
static bool keyboard_back(void* context) {
    App* a = context;
    view_dispatcher_stop(a->keyboard);
    return true;
}
static void
    edit_text(App* a, Gui* gui, char* buffer, size_t limit, const char* title, bool allow_empty) {
    a->keyboard_saved = false;
    view_port_enabled_set(a->viewport, false);
    View* text = chat_keyboard_alloc(buffer, limit, title, allow_empty, keyboard_done, a);
    a->keyboard = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(a->keyboard, a);
    view_dispatcher_set_navigation_event_callback(a->keyboard, keyboard_back);
    view_dispatcher_attach_to_gui(a->keyboard, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_add_view(a->keyboard, 0, text);
    view_dispatcher_switch_to_view(a->keyboard, 0);
    view_dispatcher_run(a->keyboard);
    view_dispatcher_remove_view(a->keyboard, 0);
    chat_keyboard_free(text);
    view_dispatcher_free(a->keyboard);
    a->keyboard = NULL;
    view_port_enabled_set(a->viewport, true);
}
static void edit_channel(App* a, Gui* gui) {
    char name[LORA_MC_CHANNEL_MAX + 1];
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    memcpy(name, a->model.hashtag, sizeof(name));
    furi_mutex_release(a->mutex);
    edit_text(a, gui, name, LORA_MC_CHANNEL_MAX, "MC hashtag", true);
    if(!a->keyboard_saved) return;
    LoraMcChannel channel = {0};
    bool valid = !name[0] || lora_mc_channel_init(&channel, name);
    bool ok = valid &&
              saved_struct_save(
                  EXT_PATH("apps_data/lora_detect_rx/hashtag.bin"), name, sizeof(name), 0xBC, 1);
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    if(ok) {
        a->channel = channel;
        memcpy(a->model.hashtag, name, sizeof(name));
    }
    a->model.settings_error = !ok;
    a->model.channel_invalid = !valid;
    furi_mutex_release(a->mutex);
}
static void input(InputEvent* event, void* context) {
    App* a = context;
    furi_message_queue_put(a->input, event, 0);
}

int32_t lora_detect_app(void* context) {
    UNUSED(context);
    App* a = malloc(sizeof(App));
    memset(a, 0, sizeof(*a));
    a->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    a->input = furi_message_queue_alloc(8, sizeof(InputEvent));
    a->stream = furi_stream_buffer_alloc(STREAM_BYTES, sizeof(uint32_t));
    a->notifications = furi_record_open(RECORD_NOTIFICATION);
    a->storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(a->storage, EXT_PATH("apps_data/lora_detect_rx"));
    load_settings(a);
    a->model.log_error = !log_phone_report(a, NULL, 1000, 0);
    a->model.details = true;
    a->viewport = view_port_alloc();
    view_port_draw_callback_set(a->viewport, draw, a);
    view_port_input_callback_set(a->viewport, input, a);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, a->viewport, GuiLayerFullscreen);
    a->worker = furi_thread_alloc_ex("LoRaRx", 4096, worker, a);
    furi_thread_start(a->worker);
    bool running = true;
    while(running) {
        InputEvent event;
        if(furi_message_queue_get(a->input, &event, furi_ms_to_ticks(100)) == FuriStatusOk) {
            bool save = false, preview_sound = false, wake_screen = false, edit_hashtag = false;
            furi_mutex_acquire(a->mutex, FuriWaitForever);
            Model* m = &a->model;
            if(m->settings_open) {
                if(m->settings_wait_release) {
                    if(event.type == InputTypeRelease && event.key == InputKeyOk)
                        m->settings_wait_release = false;
                } else if(event.type == InputTypeShort || event.type == InputTypeRepeat) {
                    if(event.key == InputKeyBack)
                        m->settings_open = false;
                    else if(event.key == InputKeyUp)
                        m->setting_row = (m->setting_row + SETTINGS_COUNT - 1) % SETTINGS_COUNT;
                    else if(event.key == InputKeyDown)
                        m->setting_row = (m->setting_row + 1) % SETTINGS_COUNT;
                    else if(event.key == InputKeyRight || event.key == InputKeyOk) {
                        if(setting_ids[m->setting_row] == 0) m->logging = !m->logging;
                        if(setting_ids[m->setting_row] == 1) {
                            m->sound = !m->sound;
                            preview_sound = m->sound;
                        }
                        if(setting_ids[m->setting_row] == 2)
                            m->decode_mode = (m->decode_mode + 1) % 3;
                        if(setting_ids[m->setting_row] == 3) m->mt_crypto = !m->mt_crypto;
                        if(setting_ids[m->setting_row] == 4) m->backlight = !m->backlight;
                        if(setting_ids[m->setting_row] == 5) m->survey = !m->survey;
                        if(setting_ids[m->setting_row] == 6) m->mc_crypto = !m->mc_crypto;
                        if(setting_ids[m->setting_row] == 7)
                            m->requested = (m->requested + 1) % LORA_PROFILE_COUNT;
                        if(setting_ids[m->setting_row] == 8)
                            m->survey = !m->survey;
                        else if(setting_ids[m->setting_row] == 9)
                            edit_hashtag = true;
                        else
                            save = true;
                    }
                }
            } else if(event.type == InputTypeShort || event.type == InputTypeRepeat) {
                switch(event.key) {
                case InputKeyBack:
                    running = false;
                    break;
                case InputKeyLeft:
                    /* Deliberately inactive: no accidental channel changes. */
                    break;
                case InputKeyRight:
                    /* No transmit actions in the catalog app. */
                    wake_screen = true;
                    break;
                case InputKeyOk:
                    if(event.type == InputTypeShort) wake_screen = true;
                    break;
                case InputKeyUp:
                    if(m->scroll) --m->scroll;
                    break;
                case InputKeyDown:
                    if(m->scroll + 1 < m->count) ++m->scroll;
                    break;
                default:
                    break;
                }
            } else if(event.type == InputTypeLong && event.key == InputKeyOk) {
                m->settings_open = true;
                m->settings_wait_release = true;
            } else if(event.type == InputTypeLong && event.key == InputKeyUp) {
                m->details = !m->details;
            }
            furi_mutex_release(a->mutex);
            if(edit_hashtag) edit_channel(a, gui);
            if(wake_screen) notification_message(a->notifications, &sequence_display_backlight_on);
            if(save) save_settings(a);
            if(preview_sound) notification_message(a->notifications, &packet_sound);
        }
        view_port_update(a->viewport);
    }
    furi_mutex_acquire(a->mutex, FuriWaitForever);
    a->model.stop = true;
    furi_mutex_release(a->mutex);
    furi_thread_join(a->worker);
    furi_thread_free(a->worker);
    if(a->decode_worker) {
        furi_thread_join(a->decode_worker);
        furi_thread_free(a->decode_worker);
        furi_message_queue_free(a->decode_jobs);
    }
    view_port_enabled_set(a->viewport, false);
    gui_remove_view_port(gui, a->viewport);
    view_port_free(a->viewport);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_stream_buffer_free(a->stream);
    furi_message_queue_free(a->input);
    furi_mutex_free(a->mutex);
    free(a->advert_metrics);
    free(a->payload);
    free(a);
    return 0;
}
