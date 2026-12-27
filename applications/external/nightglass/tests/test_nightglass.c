#include "../astro.h"
#include "../passes.h"
#include "../sgp4.h"
#include "../tle.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void expect_near(const char* label, double got, double want, double tol) {
    if(fabs(got - want) > tol) {
        printf("FAIL %s: got %.8f want %.8f\n", label, got, want);
        failures++;
    } else {
        printf("OK   %s\n", label);
    }
}

static void check_vector(
    const char* name,
    const char* line1,
    const char* line2,
    double minutes,
    const double r_want[3],
    const double v_want[3]) {
    char text[256];
    snprintf(text, sizeof(text), "%s\n%s\n%s\n", name, line1, line2);
    TleSet set;
    char error[64];
    if(!tle_parse_set(text, &set, error, sizeof(error))) {
        printf("FAIL parse %s: %s\n", name, error);
        failures++;
        return;
    }
    double r[3];
    double v[3];
    if(!sgp4_propagate(&set.sats[0].sat, minutes, r, v)) {
        printf("FAIL propagate %s error %d\n", name, set.sats[0].sat.error);
        failures++;
        return;
    }
    char label[64];
    for(int i = 0; i < 3; i++) {
        snprintf(label, sizeof(label), "%s r[%d] t=%.0f", name, i, minutes);
        expect_near(label, r[i], r_want[i], 1.0e-3);
        snprintf(label, sizeof(label), "%s v[%d] t=%.0f", name, i, minutes);
        expect_near(label, v[i], v_want[i], 1.0e-5);
    }
}

int main(void) {
    const double r0[3] = {2328.96975262, -5995.22051338, 1719.97297192};
    const double v0[3] = {2.912073281, -0.983417956, -7.090816210};
    const double r360[3] = {2456.10706533, -6071.93855503, 1222.89768554};
    const double v360[3] = {2.679390040, -0.448290811, -7.228792155};
    check_vector(
        "88888",
        "1 88888U          80275.98708465  .00073094  13844-3  66816-4 0    87",
        "2 88888  72.8435 115.9689 0086731  52.6988 110.5714 16.05824518  1058",
        0.0,
        r0,
        v0);
    check_vector(
        "88888",
        "1 88888U          80275.98708465  .00073094  13844-3  66816-4 0    87",
        "2 88888  72.8435 115.9689 0086731  52.6988 110.5714 16.05824518  1058",
        360.0,
        r360,
        v360);

    const double r5[3] = {7022.46529266, -1400.08296755, 0.03995155};
    const double v5[3] = {1.893841015, 6.405893759, 4.534807250};
    check_vector(
        "00005",
        "1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753",
        "2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667",
        0.0,
        r5,
        v5);

    if(tle_checksum_ok("1 88888U          80275.98708465  .00073094  13844-3  66816-4 0    80")) {
        printf("FAIL bad checksum accepted\n");
        failures++;
    } else {
        printf("OK   bad checksum rejected\n");
    }

    /* Las Vegas, using the shipped ISS element set, should see the station
     * somewhere in a two-day window. This checks the pass finder runs end to end. */
    const char* iss = "ISS (ZARYA)\n"
                      "1 25544U 98067A   26357.63940718  .00004349  00000+0  84233-4 0  9994\n"
                      "2 25544  51.6328  82.4039 0006743 159.3593 200.7669 15.49966089601125\n";
    TleSet set;
    char error[64];
    if(!tle_parse_set(iss, &set, error, sizeof(error))) {
        printf("FAIL ISS parse: %s\n", error);
        failures++;
    } else {
        Observer obs = {.lat_deg = 36.1699, .lon_deg = -115.1398, .alt_m = 610.0};
        PassList list;
        passes_find(&set, set.sats[0].epoch_unix, 48.0, &obs, &list);
        if(list.count <= 0) {
            printf("FAIL no ISS passes over Las Vegas in 48h\n");
            failures++;
        } else {
            printf(
                "OK   ISS passes found: %d, first max el %.1f\n",
                list.count,
                list.items[0].max_elevation_deg);
        }
        double sun = astro_sun_elevation_deg(set.sats[0].epoch_unix, &obs);
        printf("OK   sun elevation at ISS epoch %.2f deg\n", sun);
    }

    if(failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}
