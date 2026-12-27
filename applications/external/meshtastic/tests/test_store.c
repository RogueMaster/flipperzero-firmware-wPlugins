// Host test for mt_store: the hash spreads node numbers, and records merge right.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_store.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    // sequential numbers (as a batch of radios often has) land all over the table
    static uint8_t used[MT_STORE_SLOTS];
    int collisions = 0;
    for(uint32_t n = 0x12340000; n < 0x12340000 + 1024; n++) {
        uint32_t h = mt_store_home(n);
        assert(h < MT_STORE_SLOTS);
        if(used[h]++) collisions++;
    }
    printf("1024 sequential numbers: %d collisions\n", collisions);
    assert(collisions < 250);

    MtStoreRecord a, b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    a.num = b.num = 0xA1B2C3D4;
    a.day = 20000;
    a.bins[0] = 0x01;
    a.last_heard = 100;
    strcpy(a.short_name, "BASE");
    strcpy(a.long_name, "Base Camp");
    a.flags = MT_STORE_NAMED | MT_STORE_HAS_POSITION;
    a.latitude_i = 1;
    // the same day: bins join; an unnamed newer record keeps the names, takes the time
    b.day = 20000;
    b.bins[0] = 0x80;
    b.last_heard = 200;
    strcpy(b.short_name, "c3d4");
    mt_store_merge(&a, &b);
    assert(a.bins[0] == 0x81 && a.last_heard == 200);
    assert(strcmp(a.short_name, "BASE") == 0 && a.latitude_i == 1);
    assert(a.flags & MT_STORE_HAS_POSITION);
    // a newer day: its bins replace the old day's
    b.day = 20001;
    b.bins[0] = 0x02;
    mt_store_merge(&a, &b);
    assert(a.day == 20001 && a.bins[0] == 0x02);
    // an older day's bins add nothing
    b.day = 19999;
    b.bins[0] = 0xF0;
    mt_store_merge(&a, &b);
    assert(a.day == 20001 && a.bins[0] == 0x02);
    // an older time does not take over
    b.last_heard = 50;
    b.hops_away = 5;
    mt_store_merge(&a, &b);
    assert(a.last_heard == 200 && a.hops_away == 0);
    // metrics: what `now` reported replaces, what it did not is kept
    a.metrics = MT_METRIC_BATTERY | MT_METRIC_TEMPERATURE;
    a.battery_level = 80;
    a.temperature = 21.5f;
    memset(&b, 0, sizeof(b));
    b.num = a.num;
    b.metrics = MT_METRIC_BATTERY | MT_METRIC_VOLTAGE;
    b.battery_level = 75;
    b.voltage = 3.9f;
    b.last_direct = 150;
    b.flags = MT_STORE_HAS_KEY;
    b.key_fp[0] = 0xAB;
    mt_store_merge(&a, &b);
    assert(a.battery_level == 75 && a.voltage == 3.9f && a.temperature == 21.5f);
    assert(a.metrics == (MT_METRIC_BATTERY | MT_METRIC_VOLTAGE | MT_METRIC_TEMPERATURE));
    assert(a.last_direct == 150 && (a.flags & MT_STORE_HAS_KEY) && a.key_fp[0] == 0xAB);
    assert(strcmp(a.short_name, "BASE") == 0); // b is unnamed
    // into an empty slot: a copy
    MtStoreRecord empty;
    memset(&empty, 0, sizeof(empty));
    mt_store_merge(&empty, &a);
    assert(memcmp(&empty, &a, sizeof(a)) == 0);
    printf("test_store: ok\n");
    return 0;
}
