/* Attack watch: counts deauth frames per channel and raises an alarm when the
 * rate in the last second reaches the user's level. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "marauder.h"

#define WATCH_CHANNELS 14
#define WATCH_VICTIMS  16
#define WATCH_BUCKETS  10 /* 10 x 100 ms = 1 s window */

typedef struct {
    uint32_t per_channel[WATCH_CHANNELS + 1]; /* index = channel number */
    uint32_t total;
    uint16_t buckets[WATCH_BUCKETS];
    uint32_t bucket_time; /* start of the newest bucket, in 100 ms units */
    uint8_t victims[WATCH_VICTIMS][6];
    uint8_t victim_count;
    uint8_t target[6]; /* most recent network under attack (the frame's source) */
    int last_ch;
    int last_rssi;
} Watch;

void watch_reset(Watch* w);
void watch_add(Watch* w, const MrDeauth* d, uint32_t now_ms);
uint32_t watch_rate(Watch* w, uint32_t now_ms); /* frames in the last second */
bool watch_alarm(Watch* w, uint32_t now_ms, uint32_t level);
