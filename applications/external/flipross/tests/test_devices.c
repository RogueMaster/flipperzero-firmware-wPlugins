// Host tests of the device list. All IDs are invented.
#include "../meross_devices.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x)                                        \
    do {                                                \
        if(!(x)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            exit(1);                                    \
        }                                               \
    } while(0)

#define HUB 0xE9000001u
#define S1  0x10200001u
#define S2  0x10200002u

static MerossMsg report(uint32_t src, uint8_t state) {
    return (MerossMsg){
        HUB, src, MerossTypeReport, {0xD6, state, 0x79, 0x82, 0xAD, 0x7D, 0xAE}, 7, {0}, 0};
}

static MerossMsg answer(uint32_t dst, uint8_t type) {
    return (MerossMsg){dst, HUB, type, {0xCD}, 1, {0}, 0};
}

// Runs the same story from different start times, also across the wrap of the clock
static void story(uint32_t t) {
    MerossDevices d = {0};
    MerossMsg dry = report(S1, 0xD5), wet = report(S1, 0xD4);
    MerossMsg ack1 = answer(S1, MerossTypeAck), ack2 = answer(S2, MerossTypeAck);

    // Heard, then answered at once: not "via hub"
    CHECK(!meross_devices_update(&d, &dry, 434750000, -70, t));
    CHECK(!meross_devices_update(&d, &ack1, 434750000, -55, t + 70));
    CHECK(d.count == 2);
    MerossDevice *s1 = &d.items[0], *hub = &d.items[1];
    CHECK(s1->id == S1 && s1->kind == MerossKindLeak && s1->state == 0 && !meross_via_hub(s1));
    CHECK(hub->id == HUB && hub->kind == MerossKindHub && !meross_via_hub(hub));

    // Its next message is missed, but the hub answers it: active, state not certain
    CHECK(!meross_devices_update(&d, &ack1, 434750000, -55, t + 306000));
    CHECK(meross_via_hub(s1) && meross_age(s1, t + 307000) == 1000 && s1->state == 0);
    CHECK(s1->count == 1 && s1->rssi == -70); // values of the last message received

    // A sensor that was never received itself
    CHECK(!meross_devices_update(&d, &ack2, 434750000, -55, t + 310000));
    MerossDevice* s2 = &d.items[2];
    CHECK(d.count == 3 && s2->id == S2 && s2->kind == MerossKindSensor && s2->peer == HUB);
    CHECK(!s2->heard && s2->state == -1 && meross_via_hub(s2) && meross_active(s2, t + 310000));

    // Received again: certain again, and the alarm is given once
    CHECK(meross_devices_update(&d, &wet, 434750000, -72, t + 320000));
    CHECK(!meross_devices_update(&d, &wet, 434750000, -72, t + 321000));
    CHECK(!meross_via_hub(s1) && s1->state == 1);

    // Active and silent
    CHECK(meross_active(s1, t + 321000 + MEROSS_ACTIVE_MS - 1));
    CHECK(!meross_active(s1, t + 321000 + MEROSS_ACTIVE_MS));
    CHECK(!meross_active(s2, t + 310000 + MEROSS_ACTIVE_MS));

    // The pairing answer counts too
    MerossMsg paired = answer(S2, MerossTypePaired);
    meross_devices_update(&d, &paired, 434000000, -55, t + 2000000);
    CHECK(meross_active(s2, t + 2000001) && hub->count == 4);
}

// A sensor repeats its report when the hub does not answer
static void hub_lost(uint32_t t) {
    MerossDevices d = {0};
    MerossMsg dry = report(S1, 0xD5), wet = report(S1, 0xD4), ack = answer(S1, MerossTypeAck);
    meross_devices_update(&d, &dry, 434750000, -70, t);
    MerossDevice* s = &d.items[0];
    CHECK(!s->no_answer && s->buzzer == 1 && s->level == 27); // one report alone proves nothing
    meross_devices_update(&d, &dry, 434750000, -70, t + 1000);
    CHECK(s->no_answer);
    meross_devices_update(&d, &dry, 434750000, -70, t + 2000);
    CHECK(s->no_answer);
    meross_devices_update(&d, &ack, 434750000, -55, t + 2070); // the last try was answered
    CHECK(!s->no_answer);

    meross_devices_update(&d, &dry, 434750000, -70, t + 306000);
    meross_devices_update(&d, &wet, 434750000, -70, t + 307000); // a change is not a repeat
    CHECK(!s->no_answer);
    meross_devices_update(&d, &wet, 434750000, -70, t + 308000);
    CHECK(s->no_answer);
    wet.payload[6] = 0xAF;
    meross_devices_update(&d, &wet, 434750000, -70, t + 612000); // single again: answered
    CHECK(!s->no_answer && s->buzzer == 0);
    ack.frame_len = 21; // the hub sends a new setting
    ack.frame[18] = 0x0F;
    meross_devices_update(&d, &ack, 434750000, -55, t + 612070);
    CHECK(s->buzzer == 1);
    ack.dst = S2; // also for a sensor that was never received itself
    ack.frame[18] = 0x0E;
    meross_devices_update(&d, &ack, 434750000, -55, t + 613000);
    CHECK(!d.items[2].heard && d.items[2].buzzer == 0 && s->buzzer == 1);
}

int main(void) {
    hub_lost(0);
    hub_lost(0xFFFFFFFFu - 1500);
    story(0);
    story(123456789);
    story(0xFFFFFFFFu - 200000); // the clock wraps in the middle
    story(0xFFFFFFFFu - 30);

    MerossDevices d = {0}; // a full list drops new devices without harm
    for(uint32_t i = 0; i < 40; i++) {
        MerossMsg m = report(S1 + i, 0xD5), a = answer(S1 + 100 + i, MerossTypeAck);
        meross_devices_update(&d, &m, 434750000, -70, i);
        meross_devices_update(&d, &a, 434750000, -70, i);
    }
    CHECK(d.count == MEROSS_MAX_DEVICES);
    printf("ok\n");
}
