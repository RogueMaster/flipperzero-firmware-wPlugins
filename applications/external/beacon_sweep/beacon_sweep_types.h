#pragma once

#include <furi.h>
#include <datetime/datetime.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define BEACON_MAX_FINDINGS    128
#define BEACON_KEY_LEN         44
#define BEACON_MOD_LEN         12
#define BEACON_PROTO_LEN       32
#define BEACON_LABEL_LEN       32
#define BEACON_SUMMARY_LEN     96
#define BEACON_RAW_PAYLOAD_MAX 16

#define BEACON_LOG_DIR "/ext/apps_data/beacon_sweep"

typedef enum {
    ScanTargetSub315Am = 0,
    ScanTargetSub433Am,
    ScanTargetSub433Fm,
    ScanTargetSub868Am,
    ScanTargetSub868Fm,
    ScanTargetSub915Fm,
    ScanTargetCount,
} ScanTargetId;

typedef enum {
    ScanStateStopped = 0,
    ScanStateRunning,
    ScanStatePaused,
} ScanState;

typedef struct {
    char key[BEACON_KEY_LEN];
    uint32_t frequency_hz;
    char modulation[BEACON_MOD_LEN];
    char protocol[BEACON_PROTO_LEN];
    char label[BEACON_LABEL_LEN];
    char payload_summary[BEACON_SUMMARY_LEN];
    uint8_t raw_payload[BEACON_RAW_PAYLOAD_MAX];
    uint8_t raw_payload_len;
    int8_t rssi_last;
    int8_t rssi_best;
    uint32_t hit_count;
    DateTime last_seen;
} BeaconFinding;

typedef struct {
    uint16_t dwell_time_sec;
    bool target_enabled[ScanTargetCount];
    bool sd_logging_enabled;
    bool sound_enabled;
    bool repeat_sound_enabled;
    bool vibro_enabled;
    int8_t subghz_raw_rssi_threshold;
} BeaconSweepConfig;

typedef struct {
    FuriMutex* mutex;
    BeaconFinding items[BEACON_MAX_FINDINGS];
    size_t count;
    uint32_t total_hits;
    uint32_t generation;
} BeaconStore;

static inline const char* scan_target_short_name(ScanTargetId id) {
    switch(id) {
    case ScanTargetSub315Am:
        return "315.00 AM";
    case ScanTargetSub433Am:
        return "433.92 AM";
    case ScanTargetSub433Fm:
        return "433.92 FM";
    case ScanTargetSub868Am:
        return "868.35 AM";
    case ScanTargetSub868Fm:
        return "868.35 FM";
    case ScanTargetSub915Fm:
        return "915.00 FM";
    default:
        return "IDLE";
    }
}

static inline const char* frequency_band_tag(uint32_t frequency_hz) {
    if(frequency_hz < 380000000UL) return "315";
    if(frequency_hz < 700000000UL) return "433";
    if(frequency_hz < 900000000UL) return "868";
    return "915";
}

static inline void beacon_config_set_defaults(BeaconSweepConfig* cfg) {
    cfg->dwell_time_sec = 10;
    for(size_t i = 0; i < ScanTargetCount; i++) {
        cfg->target_enabled[i] = true;
    }
    cfg->sd_logging_enabled = true;
    cfg->sound_enabled = true;
    cfg->repeat_sound_enabled = true;
    cfg->vibro_enabled = true;
    cfg->subghz_raw_rssi_threshold = -82;
}

static inline BeaconStore* beacon_store_alloc(void) {
    BeaconStore* store = malloc(sizeof(BeaconStore));
    furi_check(store != NULL);
    memset(store, 0, sizeof(BeaconStore));
    store->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    furi_check(store->mutex != NULL);
    return store;
}

static inline void beacon_store_free(BeaconStore* store) {
    if(!store) return;
    if(store->mutex) {
        furi_mutex_free(store->mutex);
    }
    free(store);
}

static inline void beacon_store_clear(BeaconStore* store) {
    if(!store) return;
    furi_mutex_acquire(store->mutex, FuriWaitForever);
    store->count = 0;
    store->total_hits = 0;
    store->generation++;
    furi_mutex_release(store->mutex);
}

/**
 * Insert or update a deduplicated finding in RAM.
 * Returns true if this was a newly discovered entry, false if it updated an existing entry.
 */
static inline bool beacon_store_upsert(
    BeaconStore* store,
    const BeaconFinding* incoming,
    uint32_t* out_hit_count) {
    bool is_new = false;
    uint32_t hits = 1;

    furi_mutex_acquire(store->mutex, FuriWaitForever);

    int existing_idx = -1;
    for(size_t i = 0; i < store->count; i++) {
        if(strncmp(store->items[i].key, incoming->key, BEACON_KEY_LEN) == 0) {
            existing_idx = (int)i;
            break;
        }
    }

    if(existing_idx >= 0) {
        BeaconFinding* dst = &store->items[existing_idx];
        dst->hit_count++;
        dst->rssi_last = incoming->rssi_last;
        if(incoming->rssi_last > dst->rssi_best) {
            dst->rssi_best = incoming->rssi_last;
        }
        dst->last_seen = incoming->last_seen;
        if(incoming->payload_summary[0] != '\0') {
            strlcpy(dst->payload_summary, incoming->payload_summary, BEACON_SUMMARY_LEN);
        }
        if(incoming->raw_payload_len > 0) {
            uint8_t copy_len = incoming->raw_payload_len;
            if(copy_len > BEACON_RAW_PAYLOAD_MAX) copy_len = BEACON_RAW_PAYLOAD_MAX;
            memcpy(dst->raw_payload, incoming->raw_payload, copy_len);
            dst->raw_payload_len = copy_len;
        }
        hits = dst->hit_count;
    } else {
        size_t insert_idx = store->count;
        if(store->count >= BEACON_MAX_FINDINGS) {
            memmove(
                &store->items[0],
                &store->items[1],
                sizeof(BeaconFinding) * (BEACON_MAX_FINDINGS - 1));
            insert_idx = BEACON_MAX_FINDINGS - 1;
        } else {
            store->count++;
        }

        BeaconFinding* dst = &store->items[insert_idx];
        memcpy(dst, incoming, sizeof(BeaconFinding));
        dst->hit_count = 1;
        dst->rssi_best = incoming->rssi_last;
        is_new = true;
        hits = 1;
    }

    store->total_hits++;
    store->generation++;
    furi_mutex_release(store->mutex);

    if(out_hit_count) {
        *out_hit_count = hits;
    }
    return is_new;
}
