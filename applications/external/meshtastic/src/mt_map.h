// The map screen's picture: the tiles under a 128x64 window of the world, from an archive
// tools/mapslim.py made (mt_pmtiles.h), drawn as one-bit lines, and the names to write on
// it. Pure C with no Flipper dependencies, so it can be unit-tested (and looked at) on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_pmtiles.h"

#define MT_MAP_W         128
#define MT_MAP_H         64
#define MT_MAP_BYTES     (MT_MAP_W * MT_MAP_H / 8) // XBM: rows of bytes, the first pixel the low bit
#define MT_MAP_LABELS    10
#define MT_MAP_NAME      21
#define MT_MAP_OVERZOOM  4 // zoom levels past the archive's deepest, its tiles magnified
#define MT_MAP_UNDERZOOM 2 // and above its shallowest, shrunk
#define MT_MAP_CACHE     12 // tiles looked up lately, found or not

typedef struct {
    int16_t x, y; // on the screen
    bool poi; // a point of interest, not a town
    char text[MT_MAP_NAME];
} MtMapLabel;

typedef struct {
    MtPmHeader header;
    bool ready; // the archive's header was read and is one this can draw
    MtPmCursor a, b;

    struct {
        uint64_t tile_id;
        uint64_t offset;
        uint32_t length; // 0: not in the archive
    } cache[MT_MAP_CACHE];
    uint8_t cache_count;
    uint8_t cache_next;

    // While a picture is drawn.
    uint8_t* bits;
    int32_t tile_x, tile_y; // the tile's corner on the screen
    int32_t scale; // screen pixels = tile units * scale / (extent << shrink)
    uint8_t shrink;
    uint32_t extent;
    int8_t layer; // MtMapLayer
    uint8_t style; // of the feature being drawn
    int32_t last_x, last_y; // its last point, on the screen
    uint8_t dash; // where its dashes are along it
    uint16_t place_name; // a place's tags: its name's value index, its kind's
    uint16_t place_kind;
    uint16_t poi_value; // the places layer's value "poi"
    uint8_t kinds[8]; // the layer's values that are kinds, by index: a style
    char names[6][MT_MAP_NAME]; // the places layer's first values: names
    bool (*stop)(void* context);
    void* stop_context;

    MtMapLabel labels[MT_MAP_LABELS];
    uint8_t label_count;
    uint16_t tiles_drawn;
    uint16_t tiles_missing;
} MtMap;

// Reads the archive's header: false when it is not one to draw (map->ready says so after).
bool mt_map_open(MtMap* map, MtPmRead read, void* context);

// The zooms the map can be drawn at.
uint8_t mt_map_min_zoom(const MtMap* map);
uint8_t mt_map_max_zoom(const MtMap* map);

// Draws the window whose top left corner is (left, top) in world pixels at zoom (as
// mt_geo_world_px gives them) into bits (MT_MAP_BYTES, cleared first) and fills labels.
// stop, when not NULL, is asked now and then: true gives up (and returns false).
bool mt_map_draw(
    MtMap* map,
    int32_t left,
    int32_t top,
    uint8_t zoom,
    uint8_t* bits,
    bool (*stop)(void* context),
    void* stop_context);

static inline bool mt_map_pixel(const uint8_t* bits, int x, int y) {
    return bits[y * (MT_MAP_W / 8) + x / 8] & (1 << (x & 7));
}
