// SPDX-License-Identifier: GPL-3.0-only
#include "mt_map.h"

#include <string.h>

typedef enum {
    MtMapLayerNone = -1,
    MtMapLayerWater,
    MtMapLayerRoads,
    MtMapLayerPlaces,
} MtMapLayer;

// How each kind of line is drawn: a dash pattern (a bit a pixel along it) and how thick.
typedef enum {
    MtMapStyleHighway,
    MtMapStyleMajor,
    MtMapStyleMinor,
    MtMapStyleRail,
    MtMapStylePath,
    MtMapStyleShore,
    MtMapStyleRiver,
    MtMapStyleStream,
    MtMapStyleCount,
} MtMapStyle;

static const struct {
    const char* kind; // as mapslim.py names it in its layer
    uint8_t dash;
    bool thick;
} mt_map_styles[MtMapStyleCount] = {
    [MtMapStyleHighway] = {"highway", 0xff, true},
    [MtMapStyleMajor] = {"major", 0xff, false},
    [MtMapStyleMinor] = {"minor", 0xff, false},
    [MtMapStyleRail] = {"rail", 0xf0, false},
    [MtMapStylePath] = {"path", 0xaa, false},
    [MtMapStyleShore] = {"shore", 0xee, false},
    [MtMapStyleRiver] = {"river", 0xcc, false},
    [MtMapStyleStream] = {"stream", 0x88, false},
};

bool mt_map_open(MtMap* map, MtPmRead read, void* context) {
    memset(map, 0, sizeof(*map));
    mt_pm_cursor_init(&map->a, read, context);
    mt_pm_cursor_init(&map->b, read, context);
    map->ready = mt_pm_header(&map->a, &map->header);
    return map->ready;
}

uint8_t mt_map_min_zoom(const MtMap* map) {
    int z = (int)map->header.min_zoom - MT_MAP_UNDERZOOM;
    return z < 0 ? 0 : (uint8_t)z;
}

uint8_t mt_map_max_zoom(const MtMap* map) {
    int z = map->header.max_zoom + MT_MAP_OVERZOOM;
    return z > 20 ? 20 : (uint8_t)z;
}

// ---- pixels

static void mt_map_set(MtMap* map, int32_t x, int32_t y) {
    if(x < 0 || y < 0 || x >= MT_MAP_W || y >= MT_MAP_H) return;
    map->bits[y * (MT_MAP_W / 8) + x / 8] |= 1 << (x & 7);
}

// Cohen-Sutherland, to a margin past the screen (a thick line's second pixel): a segment
// far off it, as a magnified tile has many, costs nothing to draw.
enum {
    MtClipLeft = 1,
    MtClipRight = 2,
    MtClipTop = 4,
    MtClipBottom = 8
};
#define MT_MAP_X0 (-2)
#define MT_MAP_Y0 (-2)
#define MT_MAP_X1 (MT_MAP_W + 1)
#define MT_MAP_Y1 (MT_MAP_H + 1)

static int mt_map_outcode(int32_t x, int32_t y) {
    int code = 0;
    if(x < MT_MAP_X0) code |= MtClipLeft;
    if(x > MT_MAP_X1) code |= MtClipRight;
    if(y < MT_MAP_Y0) code |= MtClipTop;
    if(y > MT_MAP_Y1) code |= MtClipBottom;
    return code;
}

static bool mt_map_clip(int32_t* x0, int32_t* y0, int32_t* x1, int32_t* y1) {
    int c0 = mt_map_outcode(*x0, *y0), c1 = mt_map_outcode(*x1, *y1);
    while(true) {
        if(!(c0 | c1)) return true;
        if(c0 & c1) return false;
        int c = c0 ? c0 : c1;
        // A magnified tile's points are some thousands of pixels off the screen at most.
        int32_t dx = *x1 - *x0, dy = *y1 - *y0;
        int32_t x, y;
        if(c & MtClipBottom) {
            x = *x0 + dx * (MT_MAP_Y1 - *y0) / dy;
            y = MT_MAP_Y1;
        } else if(c & MtClipTop) {
            x = *x0 + dx * (MT_MAP_Y0 - *y0) / dy;
            y = MT_MAP_Y0;
        } else if(c & MtClipRight) {
            y = *y0 + dy * (MT_MAP_X1 - *x0) / dx;
            x = MT_MAP_X1;
        } else {
            y = *y0 + dy * (MT_MAP_X0 - *x0) / dx;
            x = MT_MAP_X0;
        }
        if(c == c0) {
            *x0 = x;
            *y0 = y;
            c0 = mt_map_outcode(x, y);
        } else {
            *x1 = x;
            *y1 = y;
            c1 = mt_map_outcode(x, y);
        }
    }
}

static void mt_map_segment(MtMap* map, int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    int32_t len_x = x1 - x0, len_y = y1 - y0;
    uint32_t length = (uint32_t)((len_x < 0 ? -len_x : len_x) + (len_y < 0 ? -len_y : len_y));
    if(!mt_map_clip(&x0, &y0, &x1, &y1)) {
        map->dash = (uint8_t)(map->dash + length); // dashes keep their place off the screen
        return;
    }
    uint8_t pattern = mt_map_styles[map->style].dash;
    bool thick = mt_map_styles[map->style].thick;
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    bool steep = -dy > dx;
    int32_t err = dx + dy;
    while(true) {
        if(pattern & (1 << (map->dash & 7))) {
            mt_map_set(map, x0, y0);
            if(thick) mt_map_set(map, x0 + (steep ? 1 : 0), y0 + (steep ? 0 : 1));
        }
        map->dash++;
        if(x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if(e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if(e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

// ---- what a tile holds (MtMvtSink)

// In 32 bits (64-bit division is library code): a tile's points are within its extent and
// a buffer around it, a few thousand at most, times a scale of 4096 at most.
static void mt_map_screen(const MtMap* map, int32_t x, int32_t y, int32_t* sx, int32_t* sy) {
    int32_t d = (int32_t)(map->extent << map->shrink);
    *sx = map->tile_x + x * map->scale / d;
    *sy = map->tile_y + y * map->scale / d;
}

static bool mt_map_layer(void* context, const char* name) {
    MtMap* map = context;
    memset(map->kinds, MtMapStyleMinor, sizeof(map->kinds));
    memset(map->names, 0, sizeof(map->names));
    map->poi_value = UINT16_MAX;
    if(strcmp(name, "water") == 0) {
        map->layer = MtMapLayerWater;
    } else if(strcmp(name, "roads") == 0) {
        map->layer = MtMapLayerRoads;
    } else if(strcmp(name, "places") == 0) {
        map->layer = MtMapLayerPlaces;
    } else {
        map->layer = MtMapLayerNone;
    }
    return map->layer != MtMapLayerNone;
}

static void mt_map_value(void* context, uint16_t index, const char* text) {
    MtMap* map = context;
    if(map->layer == MtMapLayerPlaces) {
        if(strcmp(text, "poi") == 0) map->poi_value = index;
        if(index < 6) {
            strncpy(map->names[index], text, MT_MAP_NAME - 1);
            map->names[index][MT_MAP_NAME - 1] = '\0';
        }
        return;
    }
    if(index >= sizeof(map->kinds)) return;
    for(uint8_t style = 0; style < MtMapStyleCount; style++) {
        if(strcmp(text, mt_map_styles[style].kind) == 0) map->kinds[index] = style;
    }
}

// The value of a feature's tag with key index `key` (each layer of mapslim.py's has "kind"
// as key 0, and places "name" 0 and "kind" 1); UINT16_MAX when it has none.
static uint16_t mt_map_tag(const uint16_t* tags, uint8_t count, uint16_t key) {
    for(uint8_t i = 0; i + 1 < count; i += 2) {
        if(tags[i] == key) return tags[i + 1];
    }
    return UINT16_MAX;
}

static bool mt_map_feature(
    void* context,
    MtMvtType type,
    const uint16_t* tags,
    uint8_t count,
    uint32_t extent) {
    MtMap* map = context;
    map->extent = extent;
    map->dash = 0;
    if(map->layer == MtMapLayerPlaces) {
        if(type != MtMvtPoint) return false;
        map->place_name = mt_map_tag(tags, count, 0);
        map->place_kind = mt_map_tag(tags, count, 1);
        return map->place_name < 6;
    }
    if(type == MtMvtPoint) return false;
    uint16_t kind = mt_map_tag(tags, count, 0);
    if(map->layer == MtMapLayerWater) {
        map->style = (kind < sizeof(map->kinds) && map->kinds[kind] >= MtMapStyleShore) ?
                         map->kinds[kind] :
                         MtMapStyleShore;
    } else {
        map->style = (kind < sizeof(map->kinds) && map->kinds[kind] < MtMapStyleShore) ?
                         map->kinds[kind] :
                         MtMapStyleMinor;
    }
    return true;
}

static void mt_map_move(void* context, int32_t x, int32_t y) {
    MtMap* map = context;
    mt_map_screen(map, x, y, &map->last_x, &map->last_y);
    if(map->layer != MtMapLayerPlaces) return;
    // A name, when its place is on the screen and the same name is not there yet (a town
    // is in the tiles of every zoom, and on the edges of neighboring ones).
    if(map->last_x < 0 || map->last_y < 0 || map->last_x >= MT_MAP_W || map->last_y >= MT_MAP_H) {
        return;
    }
    if(map->label_count >= MT_MAP_LABELS) return;
    const char* name = map->names[map->place_name];
    if(!name[0]) return;
    for(uint8_t i = 0; i < map->label_count; i++) {
        if(strcmp(map->labels[i].text, name) == 0) return;
    }
    MtMapLabel* label = &map->labels[map->label_count++];
    label->x = (int16_t)map->last_x;
    label->y = (int16_t)map->last_y;
    // The kinds come after the names among the values: "place", then "poi".
    label->poi = map->place_kind == map->poi_value;
    strcpy(label->text, name);
}

static void mt_map_line(void* context, int32_t x, int32_t y) {
    MtMap* map = context;
    int32_t sx, sy;
    mt_map_screen(map, x, y, &sx, &sy);
    mt_map_segment(map, map->last_x, map->last_y, sx, sy);
    map->last_x = sx;
    map->last_y = sy;
}

static bool mt_map_stop(void* context) {
    MtMap* map = context;
    return map->stop && map->stop(map->stop_context);
}

// ---- the window

static bool mt_map_lookup(MtMap* map, uint64_t tile_id, uint64_t* offset, uint32_t* length) {
    for(uint8_t i = 0; i < map->cache_count; i++) {
        if(map->cache[i].tile_id == tile_id) {
            *offset = map->cache[i].offset;
            *length = map->cache[i].length;
            return *length > 0;
        }
    }
    if(!mt_pm_find(&map->header, &map->a, &map->b, tile_id, offset, length)) {
        *offset = 0;
        *length = 0;
    }
    uint8_t slot = map->cache_next;
    map->cache_next = (uint8_t)((map->cache_next + 1) % MT_MAP_CACHE);
    if(map->cache_count < MT_MAP_CACHE) map->cache_count++;
    map->cache[slot].tile_id = tile_id;
    map->cache[slot].offset = *offset;
    map->cache[slot].length = *length;
    return *length > 0;
}

bool mt_map_draw(
    MtMap* map,
    int32_t left,
    int32_t top,
    uint8_t zoom,
    uint8_t* bits,
    bool (*stop)(void* context),
    void* stop_context) {
    memset(bits, 0, MT_MAP_BYTES);
    map->bits = bits;
    map->label_count = 0;
    map->tiles_drawn = 0;
    map->tiles_missing = 0;
    map->stop = stop;
    map->stop_context = stop_context;
    if(!map->ready) return false;

    // The archive's tiles at the zoom nearest this one, magnified or shrunk to it.
    uint8_t z = zoom;
    if(z > map->header.max_zoom) z = map->header.max_zoom;
    if(z < map->header.min_zoom) z = map->header.min_zoom;
    uint8_t up = zoom > z ? (uint8_t)(zoom - z) : 0;
    map->shrink = z > zoom ? (uint8_t)(z - zoom) : 0;
    map->scale = 256 << up;
    int32_t tile_size = (256 << up) >> map->shrink; // on the screen

    MtMvtSink sink = {
        .context = map,
        .layer = mt_map_layer,
        .value = mt_map_value,
        .feature = mt_map_feature,
        .move = mt_map_move,
        .line = mt_map_line,
        .stop = mt_map_stop,
    };
    uint32_t tiles = (uint32_t)1 << z;
    int32_t tx0 = left / tile_size, ty0 = top / tile_size;
    int32_t tx1 = (left + MT_MAP_W - 1) / tile_size, ty1 = (top + MT_MAP_H - 1) / tile_size;
    for(int32_t ty = ty0; ty <= ty1; ty++) {
        for(int32_t tx = tx0; tx <= tx1; tx++) {
            if(tx < 0 || ty < 0 || (uint32_t)tx >= tiles || (uint32_t)ty >= tiles) continue;
            uint64_t offset;
            uint32_t length;
            if(!mt_map_lookup(
                   map, mt_pm_tile_id(z, (uint32_t)tx, (uint32_t)ty), &offset, &length)) {
                map->tiles_missing++;
                continue;
            }
            map->tile_x = tx * tile_size - left;
            map->tile_y = ty * tile_size - top;
            if(!mt_mvt_decode(&map->a, offset, length, &sink)) {
                if(mt_map_stop(map)) return false;
                map->tiles_missing++;
                continue;
            }
            map->tiles_drawn++;
        }
    }
    return true;
}
