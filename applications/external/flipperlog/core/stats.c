#include "stats.h"

#define KEY_INTERVAL "interval"
#define KEY_FREE_RAM "free_ram"

#define UPTIME_WRAP_WINDOW_MS 60000

struct FlipperLogStats {
    FuriMutex* mutex;
    FlipperLogStatsSnapshot values;
};

// ? millis() starts again from zero after 49.7 days, which is not a reset
static bool flipperlog_stats_is_wrap(uint32_t previous, uint32_t current) {
    return previous > UINT32_MAX - UPTIME_WRAP_WINDOW_MS && current < UPTIME_WRAP_WINDOW_MS;
}

FlipperLogStats* flipperlog_stats_alloc(void) {
    FlipperLogStats* stats = malloc(sizeof(FlipperLogStats));
    stats->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    return stats;
}

void flipperlog_stats_free(FlipperLogStats* stats) {
    furi_assert(stats);

    furi_mutex_free(stats->mutex);
    free(stats);
}

void flipperlog_stats_reset(FlipperLogStats* stats) {
    furi_assert(stats);

    furi_check(furi_mutex_acquire(stats->mutex, FuriWaitForever) == FuriStatusOk);
    memset(&stats->values, 0, sizeof(stats->values));
    furi_check(furi_mutex_release(stats->mutex) == FuriStatusOk);
}

void flipperlog_stats_add(FlipperLogStats* stats, const FlipperLogRecord* record) {
    furi_assert(stats);
    furi_assert(record);

    furi_check(furi_mutex_acquire(stats->mutex, FuriWaitForever) == FuriStatusOk);

    FlipperLogStatsSnapshot* values = &stats->values;

    values->lines++;
    values->counts[record->type]++;
    values->last_line_tick = furi_get_tick();

    if(record->type == FlipperLogRecordTypeHeartbeat) {
        uint32_t number = 0;

        if(flipperlog_record_find_uint(record->payload, KEY_INTERVAL, &number)) {
            values->heartbeat_interval = number;
        }
        if(flipperlog_record_find_uint(record->payload, KEY_FREE_RAM, &number)) {
            values->free_ram = number;
            values->has_free_ram = true;
        }
    }

    if(record->type != FlipperLogRecordTypeRaw) {
        const bool went_back = values->has_uptime && record->uptime < values->last_uptime &&
                               !flipperlog_stats_is_wrap(values->last_uptime, record->uptime);

        if(record->type == FlipperLogRecordTypeBoot || went_back) {
            values->boots++;
        }

        values->last_uptime = record->uptime;
        values->has_uptime = true;
    }

    furi_check(furi_mutex_release(stats->mutex) == FuriStatusOk);
}

void flipperlog_stats_get(FlipperLogStats* stats, FlipperLogStatsSnapshot* snapshot) {
    furi_assert(stats);
    furi_assert(snapshot);

    furi_check(furi_mutex_acquire(stats->mutex, FuriWaitForever) == FuriStatusOk);
    *snapshot = stats->values;
    furi_check(furi_mutex_release(stats->mutex) == FuriStatusOk);
}
