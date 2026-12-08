#include "pwn_pcap.h"

#include <storage/storage.h>
#include <furi_hal_rtc.h>
#include <datetime/datetime.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// Filenames are intentionally bounded; snprintf truncates safely.
#pragma GCC diagnostic ignored "-Wformat-truncation"

#define PWN_PCAP_THREAD_STACK 4096
#define PWN_PCAP_FILENAME_LEN 96

typedef struct __attribute__((packed)) {
    uint32_t session_id;
    uint32_t ts_ms;
    uint8_t channel;
    int8_t rssi;
    uint16_t len;
    uint8_t data[PWN_PCAP_FRAME_MAX];
} PcapQueueItem;

struct PwnPcap {
    FuriThread* worker;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    volatile bool running;
    volatile bool recording;
    volatile uint32_t session_id;

    // File state is protected by mutex.
    Storage* storage;
    File* file;
    char filepath[PWN_PCAP_FILENAME_LEN];
    uint64_t file_size;
    uint32_t frames_since_flush;
    uint32_t last_flush_tick;

    // Time sync
    bool time_synced;
    uint64_t base_epoch_ms;
    uint32_t base_esp_ms;
    bool rtc_valid;

    // Target name (SSID) used in the filename.
    char target_name[40];

    bool worker_started;
};

// PCAP global header (24 bytes, little-endian)
static const uint8_t pcap_global_header[24] = {
    0xd4, 0xc3, 0xb2, 0xa1, // magic
    0x02, 0x00, // version major
    0x04, 0x00, // version minor
    0x00, 0x00, 0x00, 0x00, // thiszone
    0x00, 0x00, 0x00, 0x00, // sigfigs
    0xff, 0xff, 0x00, 0x00, // snaplen 65535
    0x7f, 0x00, 0x00, 0x00, // linktype 127 (radiotap)
};

static uint64_t get_epoch_ms(PwnPcap* pcap, uint32_t esp_ts_ms) {
    if(!pcap->time_synced) {
        DateTime dt;
        furi_hal_rtc_get_datetime(&dt);
        pcap->rtc_valid = (dt.year >= 2024);

        if(pcap->rtc_valid) {
            // Convert RTC to epoch milliseconds (UTC approximation).
            uint64_t epoch_sec = 0;
            for(uint16_t y = 1970; y < dt.year; y++) {
                bool leap = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
                epoch_sec += (leap ? 366 : 365) * 86400ULL;
            }
            static const uint16_t mdays[] = {
                0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
            if(dt.month >= 1 && dt.month <= 12) {
                epoch_sec += mdays[dt.month - 1] * 86400ULL;
                bool leap = (dt.year % 4 == 0 && (dt.year % 100 != 0 || dt.year % 400 == 0));
                if(leap && dt.month > 2) epoch_sec += 86400ULL;
            }
            epoch_sec += (uint64_t)(dt.day - 1) * 86400ULL;
            epoch_sec += (uint64_t)dt.hour * 3600ULL;
            epoch_sec += (uint64_t)dt.minute * 60ULL;
            epoch_sec += dt.second;

            pcap->base_epoch_ms = epoch_sec * 1000ULL;
            pcap->base_esp_ms = esp_ts_ms;
        } else {
            // Fallback: monotonic ticks, still 64-bit base.
            pcap->base_epoch_ms = furi_get_tick();
            pcap->base_esp_ms = esp_ts_ms;
        }
        pcap->time_synced = true;
    }

    const int32_t delta = (int32_t)(esp_ts_ms - pcap->base_esp_ms);
    int64_t value = (int64_t)pcap->base_epoch_ms + delta;
    if(value < 0) value = 0;
    return (uint64_t)value;
}

static void build_radiotap(uint8_t* rt, uint8_t channel, int8_t rssi) {
    // Radiotap 13 bytes: version, pad, len, present, channel, flags, signal.
    rt[0] = 0;
    rt[1] = 0;
    rt[2] = 13;
    rt[3] = 0;
    rt[4] = 0x28;
    rt[5] = 0;
    rt[6] = 0;
    rt[7] = 0;

    uint16_t freq;
    if(channel == 14) {
        freq = 2484;
    } else if(channel >= 32) {
        freq = 5000 + (uint16_t)channel * 5;
    } else {
        freq = 2412 + ((uint16_t)channel - 1) * 5;
    }
    rt[8] = freq & 0xFF;
    rt[9] = (freq >> 8) & 0xFF;
    rt[10] = 0x80;
    rt[11] = 0x00;
    rt[12] = (uint8_t)rssi;
}

static void sanitize_name(const char* in, char* out, size_t out_size) {
    size_t j = 0;
    for(size_t i = 0; in[i] != '\0' && j + 1 < out_size; i++) {
        const char c = in[i];
        if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '.') {
            out[j++] = c;
        } else {
            out[j++] = '_';
        }
    }
    out[j] = '\0';
    if(j == 0) {
        strncpy(out, "target", out_size - 1);
        out[out_size - 1] = '\0';
    }
}

static void generate_filename(PwnPcap* pcap) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    bool valid = (dt.year >= 2024);

    char name[40] = {0};
    if(pcap->target_name[0] != '\0') {
        sanitize_name(pcap->target_name, name, sizeof(name));
    } else {
        strncpy(name, "multi", sizeof(name) - 1);
    }

    if(valid) {
        snprintf(
            pcap->filepath,
            PWN_PCAP_FILENAME_LEN,
            "%s/%s_%02d_%02d_%04d_%02d_%02d.pcap",
            PWN_PCAP_DIR,
            name,
            dt.day,
            dt.month,
            dt.year,
            dt.hour,
            dt.minute);
    } else {
        uint32_t up = furi_get_tick() / 1000;
        snprintf(
            pcap->filepath,
            PWN_PCAP_FILENAME_LEN,
            "%s/%s_uptime_%lu.pcap",
            PWN_PCAP_DIR,
            name,
            (unsigned long)up);
    }

    // Never overwrite an existing capture from the same minute.
    FileInfo info;
    if(storage_common_stat(pcap->storage, pcap->filepath, &info) == FSE_OK) {
        char base[PWN_PCAP_FILENAME_LEN];
        strncpy(base, pcap->filepath, sizeof(base) - 1);
        base[sizeof(base) - 1] = '\0';
        char* dot = strrchr(base, '.');
        if(dot) *dot = '\0';
        for(uint8_t n = 2; n < 100; n++) {
            snprintf(pcap->filepath, PWN_PCAP_FILENAME_LEN, "%s_%u.pcap", base, n);
            if(storage_common_stat(pcap->storage, pcap->filepath, &info) != FSE_OK) {
                break;
            }
        }
    }
}

static bool open_new_file(PwnPcap* pcap) {
    if(pcap->file) {
        storage_file_close(pcap->file);
        storage_file_free(pcap->file);
        pcap->file = NULL;
    }

    storage_common_mkdir(pcap->storage, "/ext/apps_data");
    storage_common_mkdir(pcap->storage, "/ext/apps_data/gotchiflip");
    storage_common_mkdir(pcap->storage, PWN_PCAP_DIR);

    generate_filename(pcap);

    pcap->file = storage_file_alloc(pcap->storage);
    if(!storage_file_open(pcap->file, pcap->filepath, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_free(pcap->file);
        pcap->file = NULL;
        return false;
    }

    storage_file_write(pcap->file, pcap_global_header, sizeof(pcap_global_header));
    pcap->file_size = sizeof(pcap_global_header);
    pcap->frames_since_flush = 0;
    pcap->last_flush_tick = furi_get_tick();
    return true;
}

static void rotate_if_needed(PwnPcap* pcap) {
    if(pcap->file_size >= PWN_PCAP_ROTATE_SIZE) {
        storage_file_close(pcap->file);
        storage_file_free(pcap->file);
        pcap->file = NULL;
        open_new_file(pcap);
    }
}

static void flush_file(PwnPcap* pcap) {
    if(pcap->file) {
        storage_file_sync(pcap->file);
        pcap->frames_since_flush = 0;
        pcap->last_flush_tick = furi_get_tick();
    }
}

// Called with pcap->mutex held.
static void write_frame(PwnPcap* pcap, const PcapQueueItem* item) {
    if(!pcap->file) return;

    rotate_if_needed(pcap);
    if(!pcap->file) return;

    const uint64_t epoch_ms = get_epoch_ms(pcap, item->ts_ms);
    const uint32_t ts_sec = (uint32_t)(epoch_ms / 1000ULL);
    const uint32_t ts_usec = (uint32_t)((epoch_ms % 1000ULL) * 1000ULL);

    uint8_t rt[13];
    build_radiotap(rt, item->channel, item->rssi);

    const uint16_t incl_len = 13 + item->len;

    uint8_t rec_hdr[16];
    rec_hdr[0] = ts_sec & 0xFF;
    rec_hdr[1] = (ts_sec >> 8) & 0xFF;
    rec_hdr[2] = (ts_sec >> 16) & 0xFF;
    rec_hdr[3] = (ts_sec >> 24) & 0xFF;
    rec_hdr[4] = ts_usec & 0xFF;
    rec_hdr[5] = (ts_usec >> 8) & 0xFF;
    rec_hdr[6] = (ts_usec >> 16) & 0xFF;
    rec_hdr[7] = (ts_usec >> 24) & 0xFF;
    rec_hdr[8] = incl_len & 0xFF;
    rec_hdr[9] = (incl_len >> 8) & 0xFF;
    rec_hdr[10] = 0;
    rec_hdr[11] = 0;
    rec_hdr[12] = incl_len & 0xFF;
    rec_hdr[13] = (incl_len >> 8) & 0xFF;
    rec_hdr[14] = 0;
    rec_hdr[15] = 0;

    storage_file_write(pcap->file, rec_hdr, 16);
    storage_file_write(pcap->file, rt, 13);
    storage_file_write(pcap->file, item->data, item->len);
    pcap->file_size += 16 + 13 + item->len;
    pcap->frames_since_flush++;

    const uint32_t now = furi_get_tick();
    if(pcap->frames_since_flush >= PWN_PCAP_FLUSH_INTERVAL_FRAMES ||
       now - pcap->last_flush_tick >= PWN_PCAP_FLUSH_INTERVAL_MS) {
        flush_file(pcap);
    }
}

static int32_t pcap_worker_thread(void* context) {
    PwnPcap* pcap = context;
    PcapQueueItem item;

    while(pcap->running) {
        if(furi_message_queue_get(pcap->queue, &item, 500) != FuriStatusOk) {
            continue;
        }

        furi_mutex_acquire(pcap->mutex, FuriWaitForever);
        if(pcap->recording && pcap->file && item.session_id == pcap->session_id) {
            write_frame(pcap, &item);
        }
        furi_mutex_release(pcap->mutex);
    }

    return 0;
}

PwnPcap* pwn_pcap_alloc(void) {
    PwnPcap* pcap = malloc(sizeof(PwnPcap));
    furi_check(pcap != NULL);
    memset(pcap, 0, sizeof(PwnPcap));

    pcap->queue = furi_message_queue_alloc(PWN_PCAP_QUEUE_DEPTH, sizeof(PcapQueueItem));
    pcap->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    pcap->worker =
        furi_thread_alloc_ex("PwnPcap", PWN_PCAP_THREAD_STACK, pcap_worker_thread, pcap);
    return pcap;
}

void pwn_pcap_free(PwnPcap* pcap) {
    if(!pcap) return;
    pwn_pcap_stop(pcap);

    pcap->running = false;
    if(pcap->worker_started) {
        furi_thread_join(pcap->worker);
        pcap->worker_started = false;
    }

    furi_message_queue_free(pcap->queue);
    furi_mutex_free(pcap->mutex);
    furi_thread_free(pcap->worker);
    free(pcap);
}

bool pwn_pcap_start(PwnPcap* pcap) {
    furi_check(pcap != NULL);

    furi_mutex_acquire(pcap->mutex, FuriWaitForever);
    if(pcap->recording) {
        furi_mutex_release(pcap->mutex);
        return true;
    }

    // Drop stale queued frames from a previous session.
    PcapQueueItem stale;
    while(furi_message_queue_get(pcap->queue, &stale, 0) == FuriStatusOk) {
    }

    pcap->storage = furi_record_open(RECORD_STORAGE);
    pcap->time_synced = false;
    pcap->session_id++;

    if(!open_new_file(pcap)) {
        furi_record_close(RECORD_STORAGE);
        pcap->storage = NULL;
        furi_mutex_release(pcap->mutex);
        return false;
    }

    if(!pcap->worker_started) {
        pcap->running = true;
        furi_thread_start(pcap->worker);
        pcap->worker_started = true;
    }

    pcap->recording = true;
    furi_mutex_release(pcap->mutex);
    return true;
}

void pwn_pcap_stop(PwnPcap* pcap) {
    if(!pcap) return;

    furi_mutex_acquire(pcap->mutex, FuriWaitForever);
    if(!pcap->recording) {
        furi_mutex_release(pcap->mutex);
        return;
    }

    pcap->recording = false;

    // Drop queued frames; the current worker write (if any) is serialized
    // by the mutex and will be finished before this section runs.
    PcapQueueItem stale;
    while(furi_message_queue_get(pcap->queue, &stale, 0) == FuriStatusOk) {
    }

    if(pcap->file) {
        flush_file(pcap);
        storage_file_close(pcap->file);
        storage_file_free(pcap->file);
        pcap->file = NULL;
        // Remove captures that never received a single frame (header only),
        // so passive "multi" sessions don't leave empty files behind.
        if(pcap->file_size <= sizeof(pcap_global_header) && pcap->storage) {
            storage_common_remove(pcap->storage, pcap->filepath);
        }
    }

    if(pcap->storage) {
        furi_record_close(RECORD_STORAGE);
        pcap->storage = NULL;
    }
    furi_mutex_release(pcap->mutex);
}

bool pwn_pcap_is_recording(PwnPcap* pcap) {
    return pcap && pcap->recording;
}

bool pwn_pcap_enqueue(
    PwnPcap* pcap,
    uint32_t ts_ms,
    uint8_t channel,
    int8_t rssi,
    const uint8_t* raw_data,
    uint16_t raw_len) {
    if(!pcap || !pcap->recording || !raw_data || raw_len == 0) return false;
    if(raw_len > PWN_PCAP_FRAME_MAX) return false;

    PcapQueueItem item;
    item.session_id = pcap->session_id;
    item.ts_ms = ts_ms;
    item.channel = channel;
    item.rssi = rssi;
    item.len = raw_len;
    memcpy(item.data, raw_data, raw_len);

    return furi_message_queue_put(pcap->queue, &item, 0) == FuriStatusOk;
}

void pwn_pcap_set_target(PwnPcap* pcap, const char* name) {
    if(!pcap) return;
    furi_check(pcap->mutex != NULL);
    furi_mutex_acquire(pcap->mutex, FuriWaitForever);
    if(name && name[0] != '\0') {
        strncpy(pcap->target_name, name, sizeof(pcap->target_name) - 1);
        pcap->target_name[sizeof(pcap->target_name) - 1] = '\0';
    } else {
        pcap->target_name[0] = '\0';
    }
    furi_mutex_release(pcap->mutex);
}
