// Map tiles from the SD card: a PMTiles v3 archive (https://github.com/protomaps/PMTiles)
// with nothing compressed, its tiles Mapbox Vector Tiles, as tools/mapslim.py writes them.
// Read a few hundred bytes at a time, so a tile of any size costs only the cursors here.
// Pure C with no Flipper dependencies, so it can be unit-tested on a host.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reads len bytes of the archive from offset: all of them, or false.
typedef bool (*MtPmRead)(void* context, uint64_t offset, void* buf, size_t len);

#define MT_PM_BUF 512

// A place in the archive and what was last read around it.
typedef struct {
    MtPmRead read;
    void* context;
    uint64_t pos; // the next byte
    uint64_t end; // the end of what is being read (a directory, a tile)
    uint64_t buf_at; // where buf starts in the archive
    uint16_t buf_len;
    bool error; // a read failed or ran past end: everything after is 0
    uint8_t buf[MT_PM_BUF];
} MtPmCursor;

typedef struct {
    uint64_t root_offset;
    uint64_t root_length;
    uint64_t leaf_offset;
    uint64_t tile_offset;
    uint8_t min_zoom;
    uint8_t max_zoom;
    uint8_t center_zoom;
    int32_t center_lat_i; // 1e-7 degrees
    int32_t center_lon_i;
} MtPmHeader;

void mt_pm_cursor_init(MtPmCursor* cursor, MtPmRead read, void* context);

// The header: false when it is not a PMTiles v3 archive of vector tiles with nothing
// compressed (a Protomaps download is gzipped: tools/mapslim.py makes one that is not).
bool mt_pm_header(MtPmCursor* cursor, MtPmHeader* header);

// A tile's id: its place along the Hilbert curve of its zoom, after all the tiles above it.
uint64_t mt_pm_tile_id(uint8_t z, uint32_t x, uint32_t y);

// Where a tile's bytes are; false when the archive does not have it. Two cursors, as a
// directory's offsets are read alongside its lengths.
bool mt_pm_find(
    const MtPmHeader* header,
    MtPmCursor* a,
    MtPmCursor* b,
    uint64_t tile_id,
    uint64_t* offset,
    uint32_t* length);

// What a vector tile holds, given as it is read. Each layer's keys and values must come
// before its features (mapslim.py writes them so): a feature's tags are indexes into them.
#define MT_MVT_TAGS   8
#define MT_MVT_STRING 24 // longer names and values are cut

typedef enum {
    MtMvtPoint = 1,
    MtMvtLine = 2,
    MtMvtPolygon = 3,
} MtMvtType;

typedef struct {
    void* context;
    // A layer, by name: true to be told its values and features, false to skip it.
    bool (*layer)(void* context, const char* name);
    // One of its values that is a string, by its index among them all.
    void (*value)(void* context, uint16_t index, const char* text);
    // A feature, its tags (key, value, key, value...) and the layer's extent (its tile's
    // width in the units of its points): true for its points.
    bool (*feature)(
        void* context,
        MtMvtType type,
        const uint16_t* tags,
        uint8_t tag_count,
        uint32_t extent);
    // Its points: a line starts with a move; a point is a move; polygon rings are closed.
    void (*move)(void* context, int32_t x, int32_t y);
    void (*line)(void* context, int32_t x, int32_t y);
    // Asked between features: true to give up on the tile. May be NULL.
    bool (*stop)(void* context);
} MtMvtSink;

// False when the tile could not be read, or the sink gave up.
bool mt_mvt_decode(MtPmCursor* cursor, uint64_t offset, uint32_t length, const MtMvtSink* sink);
