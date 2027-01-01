// List of the devices that were heard, directly or through the answers of a hub.
// Does not depend on the Flipper. Times are in ms and may wrap around.
#pragma once
#include "meross_protocol.h"

#define MEROSS_MAX_DEVICES 16
// An MS400 sends every 304 s. Two of these in a row may be missed before it counts as silent.
#define MEROSS_ACTIVE_MS   (11 * 60 * 1000)
// An answer that comes later than this belongs to a message that was not received
#define MEROSS_ANSWER_MS   500
// A sensor without an answer repeats its report after about 1 s, up to two times
#define MEROSS_REPEAT_MS   3000

typedef struct {
    uint32_t id, peer, count, freq;
    uint32_t heard_at, answered_at, reported_at;
    bool heard; // received directly
    bool reported; // a report was received directly
    bool answered; // a hub answered it, so it has sent something
    bool no_answer; // it repeats its report, and no answer was heard since
    MerossKind kind;
    int8_t state; // 1 active, 0 idle, -1 unknown
    int8_t buzzer; // newest setting, of the sensor or its hub: 1 on, 0 off, -1 unknown
    int16_t level; // see meross_level
    int16_t rssi;
    MerossMsg last; // last message received directly
} MerossDevice;

typedef struct {
    MerossDevice items[MEROSS_MAX_DEVICES];
    uint8_t count;
} MerossDevices;

// The device is only known from the answers of a hub since its last message was received,
// so its state may have changed.
static inline bool meross_via_hub(const MerossDevice* x) {
    if(!x->answered) return false;
    return !x->heard || (int32_t)(x->answered_at - x->heard_at) > MEROSS_ANSWER_MS;
}

// Time since the device is known to have sent something
static inline uint32_t meross_age(const MerossDevice* x, uint32_t now) {
    return now - (meross_via_hub(x) ? x->answered_at : x->heard_at);
}

static inline bool meross_active(const MerossDevice* x, uint32_t now) {
    return meross_age(x, now) < MEROSS_ACTIVE_MS;
}

static inline MerossDevice* meross_find(MerossDevices* d, uint32_t id) {
    for(int i = 0; i < d->count; i++)
        if(d->items[i].id == id) return &d->items[i];
    if(d->count >= MEROSS_MAX_DEVICES) return NULL;
    MerossDevice* x = &d->items[d->count++];
    memset(x, 0, sizeof(*x));
    x->id = id;
    x->state = x->buzzer = -1;
    x->level = -1;
    return x;
}

// Returns true if a leak sensor has become wet
static inline bool meross_devices_update(
    MerossDevices* d,
    const MerossMsg* m,
    uint32_t freq,
    int rssi,
    uint32_t now) {
    MerossKind kind = meross_kind(m);
    bool wet = false;
    MerossDevice* x = meross_find(d, m->src);
    if(x) {
        if(kind != MerossKindUnknown) x->kind = kind;
        if(m->type == MerossTypeReport) {
            int state = meross_state(m);
            wet = kind == MerossKindLeak && state == 1 && x->state != 1;
            bool repeat = x->reported && now - x->reported_at < MEROSS_REPEAT_MS;
            x->no_answer = repeat && state == x->state;
            x->reported = true;
            x->reported_at = now;
            x->state = (int8_t)state;
            x->buzzer = (int8_t)meross_buzzer(m);
            x->level = (int16_t)meross_level(m);
        }
        x->heard = true;
        x->heard_at = now;
        x->peer = m->dst;
        x->freq = freq;
        x->rssi = (int16_t)rssi;
        x->count++;
        x->last = *m;
    }
    if(kind == MerossKindHub && m->dst != 0xFFFFFFFF) {
        x = meross_find(d, m->dst);
        if(x) {
            if(x->kind == MerossKindUnknown) x->kind = MerossKindSensor;
            x->answered = true;
            x->answered_at = now;
            x->no_answer = false;
            if(meross_buzzer(m) >= 0) x->buzzer = (int8_t)meross_buzzer(m);
            if(!x->heard) x->peer = m->src;
        }
    }
    return wet;
}
