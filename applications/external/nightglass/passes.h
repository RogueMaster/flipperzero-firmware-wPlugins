#pragma once

#include "astro.h"
#include "tle.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PASS_MAX 24

typedef struct {
    int sat_index;
    double rise_unix;
    double set_unix;
    double max_unix;
    double max_elevation_deg;
    double rise_azimuth_deg;
    double set_azimuth_deg;
    double max_azimuth_deg;
    bool visible;
    double visible_start_unix;
    double visible_end_unix;
} SatPass;

typedef struct {
    SatPass items[PASS_MAX];
    int count;
} PassList;

bool passes_look_now(
    TleSat* sat,
    double unix_seconds,
    const Observer* observer,
    LookAngle* look,
    bool* sunlit);

void passes_find(
    TleSet* set,
    double start_unix,
    double hours,
    const Observer* observer,
    PassList* list);

#ifdef __cplusplus
}
#endif
