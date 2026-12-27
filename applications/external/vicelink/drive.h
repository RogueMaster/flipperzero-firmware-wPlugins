#pragma once
#include "protocol.h"
#include <string.h>

// The stopwatch uses monotonic milliseconds. Saved events use the local RTC.
enum {
    Pursuit,
    Escaped,
    Run100,
    Cruise,
    HardBrake,
    EngineHit,
    EventCount,
    LogSize = 8
};
enum {
    Sprinter = 1,
    Smooth = 2,
    Getaway = 4
};
typedef struct {
    uint32_t when;
    uint16_t value;
    uint8_t event, hero;
} RoadEvent;
typedef struct {
    uint32_t revision;
    uint16_t best, last;
    uint8_t awards, count;
    RoadEvent log[LogSize];
} RoadBook;
typedef struct {
    uint32_t seconds;
    uint16_t peak, chases;
    RoadBook book;
    uint32_t previous, started, cruising, brake, damage;
    uint16_t speed;
    uint8_t hero, stars, engine;
    bool valid, armed, racing, smooth, chased, driving, save;
} Trip;

static bool valid_book(const RoadBook* b) {
    if(b->count > LogSize || b->awards > 7 || b->best > 60000 || b->last > 60000 ||
       b->best > b->last)
        return false;
    for(unsigned i = 0; i < b->count; i++) {
        const RoadEvent* e = &b->log[i];
        if(e->event >= EventCount || !e->hero || e->hero > 2) return false;
    }
    return true;
}
static void road_log(Trip* t, unsigned code, unsigned value, uint32_t date) {
    RoadBook* b = &t->book;
    memmove(b->log + 1, b->log, (LogSize - 1) * sizeof(RoadEvent));
    b->log[0] = (RoadEvent){date, (uint16_t)value, (uint8_t)code, t->hero};
    if(b->count < LogSize) ++b->count;
    t->save = true;
}
static void halt_trip(Trip* t) {
    t->armed = t->racing = t->smooth = t->valid = t->chased = false;
}
// Return the local mood effect. Never grant transferable relationship points.
static int drive(Trip* t, const Frame* f, uint32_t ms, uint32_t date) {
    uint32_t gap = ms - t->previous;
    if(f->menu || !f->hero || (f->mode != 'L' && f->mode != 'D')) {
        halt_trip(t);
        return 0;
    }
    if(f->new_context || t->hero != f->hero || gap > 850 || t->driving != f->driving) halt_trip(t);
    t->hero = f->hero;
    unsigned awards = t->book.awards;
    int effect = 0;
    if(t->valid && t->stars == 0 && f->stars > 0 && f->stars <= 6) {
        if(t->chases < 65535) ++t->chases;
        t->chased = true;
        road_log(t, Pursuit, f->stars, date);
    }
    if(f->stars == 7) t->chased = false;
    if(t->chased && !f->stars) {
        t->chased = false;
        road_log(t, Escaped, 0, date);
        if(f->driving) t->book.awards |= Getaway;
    }
    if(f->driving && f->speed < 1023) {
        if(f->speed > t->peak) t->peak = f->speed;
        bool braking = t->valid && t->speed < 1023 && gap >= 80 && t->speed > f->speed + 12 &&
                       1000u * (t->speed - f->speed) >= 45u * gap;
        bool damaged = t->valid && t->engine <= 100 && f->engine + 10 <= t->engine;
        if(damaged && (!t->damage || ms - t->damage >= 15000)) {
            t->damage = ms;
            road_log(t, EngineHit, f->engine, date);
            effect = -3;
        } else if(braking && (!t->brake || ms - t->brake >= 15000)) {
            t->brake = ms;
            road_log(t, HardBrake, t->speed - f->speed, date);
            effect = -1;
        }
        if(f->speed <= 1) {
            t->armed = true;
            t->racing = false;
        } else if(t->armed && t->valid) {
            t->armed = false;
            t->racing = true;
            t->started = t->previous;
        }
        if(t->racing && ms - t->started > 60000) t->racing = false;
        if(t->racing && f->speed >= 100) {
            t->racing = false;
            // Interpolate the 100 km/h crossing between the two received samples.
            unsigned elapsed = ms - t->started - gap * (f->speed - 100) / (f->speed - t->speed);
            if(elapsed >= 500 && elapsed <= 60000) {
                t->book.last = (uint16_t)elapsed;
                if(!t->book.best || elapsed < t->book.best) t->book.best = (uint16_t)elapsed;
                if(elapsed <= 10000) t->book.awards |= Sprinter;
                road_log(t, Run100, elapsed, date);
            }
        }
        if(!braking && !damaged && f->speed >= 50 && f->speed <= 100 && !f->stars) {
            if(!t->smooth) {
                t->cruising = ms;
                t->smooth = true;
            }
            if(ms - t->cruising >= 30000 && !(t->book.awards & Smooth)) {
                t->book.awards |= Smooth;
                road_log(t, Cruise, 30, date);
            }
        } else
            t->smooth = false;
    } else
        t->armed = t->racing = t->smooth = false;
    t->speed = f->speed;
    t->stars = f->stars;
    t->engine = f->engine;
    t->previous = ms;
    t->valid = true;
    t->driving = f->driving;
    return effect + (awards != t->book.awards ? 3 : 0);
}
