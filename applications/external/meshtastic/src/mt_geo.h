// How far and which way one node is from another, from the positions they report.
// Pure C with no Flipper dependencies and no libm, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Positions are in 1e-7 degrees, as Meshtastic sends them. Returns the distance in meters
// (good to a percent or so over the tens of kilometers a mesh spans) and sets *compass to
// the direction from the first to the second: "N", "NE", ... ("" when they are at one spot).
uint32_t mt_geo_distance_m(
    int32_t lat1_i,
    int32_t lon1_i,
    int32_t lat2_i,
    int32_t lon2_i,
    const char** compass);

// A geo: link (RFC 5870), "geo:47.6062,-122.3321" or "geo:47.6062,-122.3321,56" with
// an altitude in meters, as a location tag holds it: degrees in 1e-7 units. Anything after
// the numbers (";u=10", "?z=15") is let be. False when it is not one, or out of range.
bool mt_geo_parse_uri(
    const char* uri,
    int32_t* lat_i,
    int32_t* lon_i,
    int32_t* alt_m,
    bool* has_alt);

// And the other way: "geo:47.6062000,-122.3321000" (",56" with an altitude).
size_t mt_geo_format_uri(
    char* dst,
    size_t dst_size,
    int32_t lat_i,
    int32_t lon_i,
    const int32_t* alt_m);

// "47.60620, -122.33210" for a screen: five places, a meter or so.
void mt_geo_format_position(char* dst, size_t dst_size, int32_t lat_i, int32_t lon_i);

// "850 m NE", "2.3 km NE", "120 km N".
void mt_geo_format(char* dst, size_t dst_size, uint32_t meters, const char* compass);

// Web Mercator, as map tiles are cut: where a position is on the world map at a zoom, in
// pixels of 256-pixel tiles (the world is 256 << zoom across; zoom <= 22). Latitudes past
// 85.05 degrees, which the map leaves out, come out at its top or bottom edge.
void mt_geo_world_px(int32_t lat_i, int32_t lon_i, uint8_t zoom, int32_t* x, int32_t* y);
