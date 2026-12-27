// SPDX-License-Identifier: GPL-3.0-only
#include "mt_store.h"

#include <string.h>

uint32_t mt_store_home(uint32_t num) {
    // node numbers are often sequential in their low bits: mix them first
    uint32_t h = num * 2654435761u;
    return (h ^ (h >> 16)) % MT_STORE_SLOTS;
}

void mt_store_merge(MtStoreRecord* into, const MtStoreRecord* now) {
    if(into->num != now->num) {
        *into = *now;
        return;
    }
    if(now->day > into->day) {
        memcpy(into->bins, now->bins, sizeof(into->bins));
        into->day = now->day;
    } else if(now->day == into->day) {
        for(size_t i = 0; i < sizeof(into->bins); i++)
            into->bins[i] |= now->bins[i];
    }
    if(now->last_heard >= into->last_heard) {
        into->last_heard = now->last_heard;
        into->hops_away = now->hops_away;
        into->snr = now->snr;
    }
    if(now->flags & MT_STORE_NAMED) {
        memcpy(into->short_name, now->short_name, sizeof(into->short_name));
        memcpy(into->long_name, now->long_name, sizeof(into->long_name));
        memcpy(into->short_emoji, now->short_emoji, sizeof(into->short_emoji));
        memcpy(into->long_emoji, now->long_emoji, sizeof(into->long_emoji));
        into->flags |= MT_STORE_NAMED;
    }
    if(now->flags & MT_STORE_HAS_POSITION) {
        into->latitude_i = now->latitude_i;
        into->longitude_i = now->longitude_i;
        into->flags |= MT_STORE_HAS_POSITION;
    }
    if(now->flags & MT_STORE_HAS_KEY) {
        memcpy(into->key_fp, now->key_fp, sizeof(into->key_fp));
        into->flags |= MT_STORE_HAS_KEY;
    }
    if(now->last_direct > into->last_direct) into->last_direct = now->last_direct;
    // Metrics one at a time: a node back in memory may not have sent them all again yet.
    if(now->metrics & MT_METRIC_BATTERY) into->battery_level = now->battery_level;
    if(now->metrics & MT_METRIC_VOLTAGE) into->voltage = now->voltage;
    if(now->metrics & MT_METRIC_CH_UTIL) into->channel_utilization = now->channel_utilization;
    if(now->metrics & MT_METRIC_AIR_UTIL) into->air_util_tx = now->air_util_tx;
    if(now->metrics & MT_METRIC_TEMPERATURE) into->temperature = now->temperature;
    if(now->metrics & MT_METRIC_HUMIDITY) into->relative_humidity = now->relative_humidity;
    if(now->metrics & MT_METRIC_PRESSURE) into->barometric_pressure = now->barometric_pressure;
    into->metrics |= now->metrics;
    into->flags = (uint8_t)((into->flags & ~MT_STORE_FAVORITE) | (now->flags & MT_STORE_FAVORITE));
}
