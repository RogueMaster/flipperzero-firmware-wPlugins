#include "passes.h"

#include <math.h>
#include <string.h>

#if defined(FURI_NDEBUG) || defined(FURI_DEBUG)
#include <furi.h>
#define PASSES_YIELD() furi_thread_yield()
#else
#define PASSES_YIELD()
#endif

static bool sample(
    TleSat* sat,
    double unix_seconds,
    const Observer* observer,
    LookAngle* look,
    bool* sunlit) {
    double minutes = (unix_seconds - sat->epoch_unix) / ((double)60.0L);
    double r[3];
    double v[3];
    if(!sgp4_propagate(&sat->sat, minutes, r, v)) return false;
    astro_look(r, unix_seconds, observer, look);
    *sunlit = astro_satellite_sunlit(r, unix_seconds);
    return true;
}

bool passes_look_now(
    TleSat* sat,
    double unix_seconds,
    const Observer* observer,
    LookAngle* look,
    bool* sunlit) {
    if(!sat->ready) return false;
    return sample(sat, unix_seconds, observer, look, sunlit);
}

static double
    refine_crossing(TleSat* sat, const Observer* observer, double t0, double t1, bool rising) {
    for(int i = 0; i < 12; i++) {
        double mid = ((double)0.5L) * (t0 + t1);
        LookAngle look;
        bool sunlit;
        if(!sample(sat, mid, observer, &look, &sunlit)) break;
        bool above = look.elevation_deg >= ((double)0.0L);
        if(above == rising)
            t1 = mid;
        else
            t0 = mid;
    }
    return ((double)0.5L) * (t0 + t1);
}

static void consider_pass(PassList* list, const SatPass* pass) {
    if(list->count < PASS_MAX) {
        list->items[list->count++] = *pass;
        return;
    }
    int worst = 0;
    for(int i = 1; i < list->count; i++) {
        if(list->items[i].rise_unix > list->items[worst].rise_unix) worst = i;
    }
    if(pass->rise_unix < list->items[worst].rise_unix) list->items[worst] = *pass;
}

static void sort_passes(PassList* list) {
    for(int i = 0; i < list->count; i++) {
        for(int j = i + 1; j < list->count; j++) {
            if(list->items[j].rise_unix < list->items[i].rise_unix) {
                SatPass tmp = list->items[i];
                list->items[i] = list->items[j];
                list->items[j] = tmp;
            }
        }
    }
}

void passes_find(
    TleSet* set,
    double start_unix,
    double hours,
    const Observer* observer,
    PassList* list) {
    memset(list, 0, sizeof(*list));
    const double step = ((double)30.0L);
    double end = start_unix + hours * ((double)3600.0L);

    for(int s = 0; s < set->count; s++) {
        TleSat* sat = &set->sats[s];
        if(!sat->ready) continue;

        bool in_pass = false;
        SatPass pass;
        memset(&pass, 0, sizeof(pass));
        double prev_t = start_unix;
        LookAngle prev_look;
        bool prev_sunlit = false;
        if(!sample(sat, start_unix, observer, &prev_look, &prev_sunlit)) continue;
        if(prev_look.elevation_deg >= ((double)0.0L)) {
            in_pass = true;
            pass.sat_index = s;
            pass.rise_unix = start_unix;
            pass.rise_azimuth_deg = prev_look.azimuth_deg;
            pass.max_elevation_deg = prev_look.elevation_deg;
            pass.max_unix = start_unix;
            pass.max_azimuth_deg = prev_look.azimuth_deg;
        }

        int steps = 0;
        for(double t = start_unix + step; t <= end; t += step) {
            LookAngle look;
            bool sunlit = false;
            if(!sample(sat, t, observer, &look, &sunlit)) continue;

            if(!in_pass && prev_look.elevation_deg < ((double)0.0L) &&
               look.elevation_deg >= ((double)0.0L)) {
                in_pass = true;
                memset(&pass, 0, sizeof(pass));
                pass.sat_index = s;
                pass.rise_unix = refine_crossing(sat, observer, prev_t, t, true);
                LookAngle rise_look;
                bool rise_sun;
                sample(sat, pass.rise_unix, observer, &rise_look, &rise_sun);
                pass.rise_azimuth_deg = rise_look.azimuth_deg;
                pass.max_elevation_deg = -((double)90.0L);
            }

            if(in_pass) {
                if(look.elevation_deg > pass.max_elevation_deg) {
                    pass.max_elevation_deg = look.elevation_deg;
                    pass.max_unix = t;
                    pass.max_azimuth_deg = look.azimuth_deg;
                }
                bool dark = astro_sun_elevation_deg(t, observer) < -((double)6.0L);
                if(sunlit && dark && look.elevation_deg >= ((double)10.0L)) {
                    if(!pass.visible) {
                        pass.visible = true;
                        pass.visible_start_unix = t;
                    }
                    pass.visible_end_unix = t;
                }
            }

            if(in_pass && prev_look.elevation_deg >= ((double)0.0L) &&
               look.elevation_deg < ((double)0.0L)) {
                pass.set_unix = refine_crossing(sat, observer, prev_t, t, false);
                LookAngle set_look;
                bool set_sun;
                sample(sat, pass.set_unix, observer, &set_look, &set_sun);
                pass.set_azimuth_deg = set_look.azimuth_deg;
                consider_pass(list, &pass);
                in_pass = false;
            }

            prev_t = t;
            prev_look = look;
            prev_sunlit = sunlit;
            steps++;
            if((steps % 16) == 0) PASSES_YIELD();
        }
        (void)prev_sunlit;
    }
    sort_passes(list);
}
