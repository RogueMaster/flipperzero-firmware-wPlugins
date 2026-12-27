// Host test for mt_geo, against libm's haversine. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_geo.h"

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static double haversine(double lat1, double lon1, double lat2, double lon2) {
    double r = M_PI / 180, dlat = (lat2 - lat1) * r, dlon = (lon2 - lon1) * r;
    double a = pow(sin(dlat / 2), 2) + cos(lat1 * r) * cos(lat2 * r) * pow(sin(dlon / 2), 2);
    return 6371008.8 * 2 * atan2(sqrt(a), sqrt(1 - a));
}

static void check(double lat1, double lon1, double lat2, double lon2, const char* want) {
    const char* compass = "?";
    uint32_t m = mt_geo_distance_m(
        (int32_t)lround(lat1 * 1e7),
        (int32_t)lround(lon1 * 1e7),
        (int32_t)lround(lat2 * 1e7),
        (int32_t)lround(lon2 * 1e7),
        &compass);
    double real = haversine(lat1, lon1, lat2, lon2);
    if(fabs(m - real) > real * 0.01 + 1 || strcmp(compass, want) != 0) {
        printf(
            "(%g,%g)->(%g,%g): %u m %s, want %.0f m %s\n",
            lat1,
            lon1,
            lat2,
            lon2,
            m,
            compass,
            real,
            want);
        assert(0);
    }
}

static void fmt(uint32_t m, const char* compass, const char* want) {
    char out[24];
    mt_geo_format(out, sizeof(out), m, compass);
    if(strcmp(out, want) != 0) {
        printf("mt_geo_format(%u, %s) = \"%s\", want \"%s\"\n", m, compass, out, want);
        assert(0);
    }
}

int main(void) {
    check(34.0, -107.0, 34.1, -107.0, "N");
    check(34.0, -107.0, 33.9, -107.0, "S");
    check(34.0, -107.0, 34.0, -106.9, "E");
    check(34.0, -107.0, 34.0, -107.1, "W");
    check(34.0, -107.0, 34.1, -106.88, "NE");
    check(34.0, -107.0, 33.9, -107.12, "SW");
    check(34.0, -107.0, 34.1, -107.12, "NW");
    check(34.0, -107.0, 33.9, -106.88, "SE");
    check(34.0, -107.0, 34.0005, -107.0, "N"); // 55 m
    check(60.0, 10.0, 60.3, 11.0, "NE"); // high latitude, 65 km
    check(-33.9, 151.2, -34.4, 150.9, "SW"); // southern hemisphere
    check(0.1, 179.95, 0.1, -179.95, "E"); // across the date line: 11 km, not 40000
    check(47.6, -122.3, 47.6, -122.3, ""); // the same spot

    fmt(0, "", "0 m");
    fmt(850, "NE", "850 m NE");
    fmt(999, "N", "999 m N");
    fmt(1000, "N", "1.0 km N");
    fmt(2349, "SW", "2.3 km SW");
    fmt(99949, "E", "99.9 km E");
    fmt(120400, "N", "120 km N");
    // geo: links
    int32_t lat, lon, alt;
    bool has_alt;
    assert(mt_geo_parse_uri("geo:47.6062,-122.3321", &lat, &lon, &alt, &has_alt));
    assert(lat == 476062000 && lon == -1223321000 && !has_alt);
    assert(mt_geo_parse_uri("GEO:-33.8688197,151.2092955,58;u=12", &lat, &lon, &alt, &has_alt));
    assert(lat == -338688197 && lon == 1512092955 && has_alt && alt == 58);
    assert(mt_geo_parse_uri("geo:34.123456789,-107.5?z=12", &lat, &lon, &alt, &has_alt));
    assert(lat == 341234567 && lon == -1075000000); // past seven places is dropped
    assert(mt_geo_parse_uri("geo:+1,-1,-30", &lat, &lon, &alt, &has_alt) && alt == -30);
    assert(!mt_geo_parse_uri("geo:91,0", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("geo:0,181", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("geo:0,0", &lat, &lon, &alt, &has_alt)); // no fix
    assert(!mt_geo_parse_uri("geo:47.6", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("geo:47.6,x", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("geo:47.6,-122.3,", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("geo:47.6,-122.3abc", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("https://example.com", &lat, &lon, &alt, &has_alt));
    assert(!mt_geo_parse_uri("", &lat, &lon, &alt, &has_alt));
    char uri[48];
    int32_t a = 56;
    assert(mt_geo_format_uri(uri, sizeof(uri), 476062000, -1223321000, NULL));
    assert(strcmp(uri, "geo:47.6062000,-122.3321000") == 0);
    assert(mt_geo_format_uri(uri, sizeof(uri), -5, 5, &a));
    assert(strcmp(uri, "geo:-0.0000005,0.0000005,56") == 0);
    assert(
        mt_geo_parse_uri(uri, &lat, &lon, &alt, &has_alt) && lat == -5 && lon == 5 && alt == 56);
    assert(mt_geo_format_uri(uri, 10, 476062000, -1223321000, NULL) == 0);
    mt_geo_format_position(uri, sizeof(uri), 476062349, -1223321351);
    assert(strcmp(uri, "47.60623, -122.33214") == 0);

    // Web Mercator against libm: within two pixels at zoom 16 (the map's deepest) to 70
    // degrees, 32 at the map's edge; and the tile the VLA is in, as Protomaps has it.
    for(int lat10 = -850; lat10 <= 850; lat10 += 17) {
        for(int z = 0; z <= 16; z += 4) {
            int32_t px, py;
            mt_geo_world_px(lat10 * 1000000, -1076184000, (uint8_t)z, &px, &py);
            double phi = lat10 / 10.0 * M_PI / 180;
            double world = 256.0 * (1 << z);
            double want = (0.5 - log(tan(M_PI / 4 + phi / 2)) / (2 * M_PI)) * world;
            double wantx = (-107.6184 + 180) / 360 * world;
            double slack = abs(lat10) <= 700 ? 2 : 32; // floats run out near the edge
            if(fabs(py - want) > slack || fabs(px - wantx) > 1) {
                printf(
                    "world_px(%d.%d, z%d) = %d,%d want %.1f,%.1f\n",
                    lat10 / 10,
                    abs(lat10 % 10),
                    z,
                    px,
                    py,
                    wantx,
                    want);
                assert(0);
            }
        }
    }
    int32_t px, py;
    mt_geo_world_px(340784000, -1076184000, 14, &px, &py);
    assert(px / 256 == 3294 && py / 256 == 6540);
    mt_geo_world_px(900000000, -1800000000, 2, &px, &py);
    assert(px == 0 && py == 0);
    mt_geo_world_px(-900000000, 1800000000, 2, &px, &py);
    assert(px == 1023 && py == 1023);

    printf("test_geo: ok\n");
    return 0;
}
