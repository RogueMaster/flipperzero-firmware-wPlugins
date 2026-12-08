#include "watch.h"
#include <string.h>

void watch_reset(Watch* w) {
    memset(w, 0, sizeof(*w));
}

/* Moves the 1 s window forward to `now`, clearing buckets that fell out. */
static void advance(Watch* w, uint32_t now_ms) {
    uint32_t t = now_ms / 100;
    uint32_t steps = t - w->bucket_time;
    if(steps == 0) return;
    if(steps >= WATCH_BUCKETS) {
        memset(w->buckets, 0, sizeof(w->buckets));
    } else {
        for(uint32_t i = 1; i <= steps; i++)
            w->buckets[(w->bucket_time + i) % WATCH_BUCKETS] = 0;
    }
    w->bucket_time = t;
}

static void add_victim(Watch* w, const uint8_t mac[6]) {
    if(mr_mac_is_broadcast(mac)) return;
    for(int i = 0; i < w->victim_count; i++)
        if(memcmp(w->victims[i], mac, 6) == 0) return;
    if(w->victim_count >= WATCH_VICTIMS) return;
    memcpy(w->victims[w->victim_count++], mac, 6);
}

void watch_add(Watch* w, const MrDeauth* d, uint32_t now_ms) {
    if(d->ch < 1 || d->ch > WATCH_CHANNELS) return;
    if(w->total == 0) w->bucket_time = now_ms / 100;
    advance(w, now_ms);
    w->per_channel[d->ch]++;
    w->total++;
    uint16_t* b = &w->buckets[w->bucket_time % WATCH_BUCKETS];
    if(*b < UINT16_MAX) (*b)++;
    add_victim(w, d->dst);
    memcpy(w->target, d->src, 6);
    w->last_ch = d->ch;
    w->last_rssi = d->rssi;
}

uint32_t watch_rate(Watch* w, uint32_t now_ms) {
    advance(w, now_ms);
    uint32_t sum = 0;
    for(int i = 0; i < WATCH_BUCKETS; i++)
        sum += w->buckets[i];
    return sum;
}

bool watch_alarm(Watch* w, uint32_t now_ms, uint32_t level) {
    return watch_rate(w, now_ms) >= level;
}
