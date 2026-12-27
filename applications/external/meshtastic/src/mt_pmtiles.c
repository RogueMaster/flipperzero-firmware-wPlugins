// SPDX-License-Identifier: GPL-3.0-only
#include "mt_pmtiles.h"

#include <string.h>

// ---- reading

void mt_pm_cursor_init(MtPmCursor* cursor, MtPmRead read, void* context) {
    memset(cursor, 0, sizeof(*cursor));
    cursor->read = read;
    cursor->context = context;
}

static void mt_pm_at(MtPmCursor* c, uint64_t start, uint64_t end) {
    c->pos = start;
    c->end = end;
    c->error = false;
}

static uint8_t mt_pm_byte(MtPmCursor* c) {
    if(c->error) return 0;
    if(c->pos >= c->end) {
        c->error = true;
        return 0;
    }
    if(c->pos < c->buf_at || c->pos >= c->buf_at + c->buf_len) {
        uint64_t n = c->end - c->pos;
        if(n > MT_PM_BUF) n = MT_PM_BUF;
        if(!c->read(c->context, c->pos, c->buf, (size_t)n)) {
            c->buf_len = 0;
            c->error = true;
            return 0;
        }
        c->buf_at = c->pos;
        c->buf_len = (uint16_t)n;
    }
    return c->buf[c->pos++ - c->buf_at];
}

static uint64_t mt_pm_varint(MtPmCursor* c) {
    uint64_t v = 0;
    for(int shift = 0; shift < 64; shift += 7) {
        uint8_t b = mt_pm_byte(c);
        v |= (uint64_t)(b & 0x7f) << shift;
        if(!(b & 0x80)) return v;
    }
    c->error = true;
    return 0;
}

static void mt_pm_skip(MtPmCursor* c, uint64_t n) {
    if(c->error) return;
    if(n > c->end - c->pos) {
        c->error = true;
        return;
    }
    c->pos += n;
}

static uint64_t mt_pm_le(const uint8_t* p, int n) {
    uint64_t v = 0;
    for(int i = n - 1; i >= 0; i--)
        v = (v << 8) | p[i];
    return v;
}

// ---- the archive

bool mt_pm_header(MtPmCursor* cursor, MtPmHeader* header) {
    uint8_t h[127];
    if(!cursor->read(cursor->context, 0, h, sizeof(h))) return false;
    if(memcmp(h, "PMTiles", 7) != 0 || h[7] != 3) return false;
    // internal compression, tile compression: 1 = none; tile type: 1 = vector tiles
    if(h[97] != 1 || h[98] != 1 || h[99] != 1) return false;
    header->root_offset = mt_pm_le(h + 8, 8);
    header->root_length = mt_pm_le(h + 16, 8);
    header->leaf_offset = mt_pm_le(h + 40, 8);
    header->tile_offset = mt_pm_le(h + 56, 8);
    header->min_zoom = h[100];
    header->max_zoom = h[101];
    header->center_zoom = h[118];
    header->center_lon_i = (int32_t)mt_pm_le(h + 119, 4);
    header->center_lat_i = (int32_t)mt_pm_le(h + 123, 4);
    return header->min_zoom <= header->max_zoom;
}

uint64_t mt_pm_tile_id(uint8_t z, uint32_t x, uint32_t y) {
    uint64_t id = 0; // the tiles of the zooms above: 1 + 4 + 16 + ...
    for(uint8_t i = 0; i < z; i++)
        id += (uint64_t)1 << (2 * i);
    uint32_t n = (uint32_t)1 << z;
    for(uint32_t s = n / 2; s > 0; s /= 2) {
        uint32_t rx = (x & s) ? 1 : 0;
        uint32_t ry = (y & s) ? 1 : 0;
        id += (uint64_t)s * s * ((3 * rx) ^ ry);
        if(!ry) {
            if(rx) {
                x = n - 1 - x;
                y = n - 1 - y;
            }
            uint32_t t = x;
            x = y;
            y = t;
        }
    }
    return id;
}

typedef struct {
    uint64_t tile_id;
    uint64_t offset;
    uint64_t length;
    uint64_t run_length;
} MtPmEntry;

// The directory's last entry at or before tile_id. Its columns, one after another: tile
// ids (each from the last), run lengths, lengths, offsets (0: straight after the last).
static bool mt_pm_entry(
    MtPmCursor* a,
    MtPmCursor* b,
    uint64_t start,
    uint64_t length,
    uint64_t tile_id,
    MtPmEntry* entry) {
    uint64_t end = start + length;
    mt_pm_at(a, start, end);
    uint64_t n = mt_pm_varint(a);
    uint64_t id = 0;
    uint64_t k = UINT64_MAX;
    for(uint64_t i = 0; i < n && !a->error; i++) {
        id += mt_pm_varint(a);
        if(id <= tile_id) {
            k = i;
            entry->tile_id = id;
        }
    }
    if(k == UINT64_MAX || a->error) return false;
    for(uint64_t i = 0; i < n; i++) {
        uint64_t v = mt_pm_varint(a);
        if(i == k) entry->run_length = v;
    }
    uint64_t lengths = a->pos;
    for(uint64_t i = 0; i < n; i++) {
        uint64_t v = mt_pm_varint(a);
        if(i == k) entry->length = v;
    }
    mt_pm_at(b, lengths, end);
    uint64_t offset = 0;
    uint64_t last_offset = 0;
    uint64_t last_length = 0;
    for(uint64_t i = 0; i <= k && !a->error && !b->error; i++) {
        uint64_t v = mt_pm_varint(a);
        uint64_t len = mt_pm_varint(b);
        offset = (v == 0 && i > 0) ? last_offset + last_length : v - 1;
        last_offset = offset;
        last_length = len;
    }
    entry->offset = offset;
    return !a->error && !b->error;
}

bool mt_pm_find(
    const MtPmHeader* header,
    MtPmCursor* a,
    MtPmCursor* b,
    uint64_t tile_id,
    uint64_t* offset,
    uint32_t* length) {
    uint64_t start = header->root_offset;
    uint64_t len = header->root_length;
    for(int depth = 0; depth < 4; depth++) {
        MtPmEntry e = {0};
        if(!mt_pm_entry(a, b, start, len, tile_id, &e)) return false;
        if(e.run_length > 0) {
            if(tile_id >= e.tile_id + e.run_length) return false;
            *offset = header->tile_offset + e.offset;
            *length = (uint32_t)e.length;
            return true;
        }
        start = header->leaf_offset + e.offset; // a leaf directory
        len = e.length;
    }
    return false;
}

// ---- vector tiles (protobuf, read field by field)

enum {
    MtPbVarint = 0,
    MtPb64 = 1,
    MtPbBytes = 2,
    MtPb32 = 5,
};

static void mt_mvt_skip_field(MtPmCursor* c, uint32_t wire) {
    if(wire == MtPbVarint) {
        mt_pm_varint(c);
    } else if(wire == MtPb64) {
        mt_pm_skip(c, 8);
    } else if(wire == MtPbBytes) {
        mt_pm_skip(c, mt_pm_varint(c));
    } else if(wire == MtPb32) {
        mt_pm_skip(c, 4);
    } else {
        c->error = true;
    }
}

static void mt_mvt_string(MtPmCursor* c, char* out) {
    uint64_t len = mt_pm_varint(c);
    uint64_t keep = len < MT_MVT_STRING - 1 ? len : MT_MVT_STRING - 1;
    for(uint64_t i = 0; i < keep; i++)
        out[i] = (char)mt_pm_byte(c);
    out[keep] = '\0';
    mt_pm_skip(c, len - keep);
}

static int32_t mt_mvt_zigzag(uint64_t v) {
    return (int32_t)((v >> 1) ^ (~(v & 1) + 1));
}

static void mt_mvt_geometry(MtPmCursor* c, uint64_t end, const MtMvtSink* sink) {
    int32_t x = 0, y = 0, x0 = 0, y0 = 0;
    while(c->pos < end && !c->error) {
        uint64_t cmd = mt_pm_varint(c);
        uint32_t id = cmd & 7;
        uint64_t count = cmd >> 3;
        if(id == 1 || id == 2) {
            for(uint64_t i = 0; i < count && c->pos < end && !c->error; i++) {
                x += mt_mvt_zigzag(mt_pm_varint(c));
                y += mt_mvt_zigzag(mt_pm_varint(c));
                if(id == 1) {
                    x0 = x;
                    y0 = y;
                    sink->move(sink->context, x, y);
                } else {
                    sink->line(sink->context, x, y);
                }
            }
        } else if(id == 7) {
            sink->line(sink->context, x0, y0);
        } else {
            c->error = true;
        }
    }
    c->pos = end;
}

static void mt_mvt_feature(MtPmCursor* c, uint64_t end, uint32_t extent, const MtMvtSink* sink) {
    uint16_t tags[MT_MVT_TAGS];
    uint8_t tag_count = 0;
    MtMvtType type = 0;
    while(c->pos < end && !c->error) {
        uint64_t tag = mt_pm_varint(c);
        uint32_t field = (uint32_t)(tag >> 3), wire = tag & 7;
        if(field == 2 && wire == MtPbBytes) {
            uint64_t tags_end = mt_pm_varint(c);
            tags_end += c->pos;
            while(c->pos < tags_end && !c->error) {
                uint64_t v = mt_pm_varint(c);
                if(tag_count < MT_MVT_TAGS) tags[tag_count++] = (uint16_t)v;
            }
        } else if(field == 3 && wire == MtPbVarint) {
            type = (MtMvtType)mt_pm_varint(c);
        } else if(field == 4 && wire == MtPbBytes) {
            uint64_t geometry_end = mt_pm_varint(c);
            geometry_end += c->pos;
            if(sink->feature(sink->context, type, tags, tag_count, extent)) {
                mt_mvt_geometry(c, geometry_end, sink);
            }
            c->pos = geometry_end;
        } else {
            mt_mvt_skip_field(c, wire);
        }
    }
}

static void mt_mvt_layer(MtPmCursor* c, uint64_t end, const MtMvtSink* sink) {
    bool named = false;
    uint32_t extent = 4096;
    uint16_t values = 0;
    char text[MT_MVT_STRING];
    while(c->pos < end && !c->error) {
        uint64_t tag = mt_pm_varint(c);
        uint32_t field = (uint32_t)(tag >> 3), wire = tag & 7;
        if(field == 1 && wire == MtPbBytes) {
            mt_mvt_string(c, text);
            if(!sink->layer(sink->context, text)) break;
            named = true;
        } else if(field == 5 && wire == MtPbVarint) {
            extent = (uint32_t)mt_pm_varint(c);
            if(extent == 0) extent = 4096;
        } else if(field == 4 && wire == MtPbBytes) {
            uint64_t value_end = mt_pm_varint(c);
            value_end += c->pos;
            while(c->pos < value_end && !c->error) {
                uint64_t vtag = mt_pm_varint(c);
                if(vtag == ((1 << 3) | MtPbBytes)) {
                    mt_mvt_string(c, text);
                    if(named) sink->value(sink->context, values, text);
                } else {
                    mt_mvt_skip_field(c, vtag & 7);
                }
            }
            values++;
        } else if(field == 2 && wire == MtPbBytes && named) {
            uint64_t feature_end = mt_pm_varint(c);
            feature_end += c->pos;
            mt_mvt_feature(c, feature_end, extent, sink);
            c->pos = feature_end;
            if(sink->stop && sink->stop(sink->context)) {
                c->error = true;
                break;
            }
        } else {
            mt_mvt_skip_field(c, wire);
        }
    }
}

bool mt_mvt_decode(MtPmCursor* cursor, uint64_t offset, uint32_t length, const MtMvtSink* sink) {
    MtPmCursor* c = cursor;
    mt_pm_at(c, offset, offset + length);
    while(c->pos < c->end && !c->error) {
        uint64_t tag = mt_pm_varint(c);
        if(tag == ((3 << 3) | MtPbBytes)) {
            uint64_t layer_end = mt_pm_varint(c);
            layer_end += c->pos;
            if(layer_end > c->end) {
                c->error = true;
                break;
            }
            mt_mvt_layer(c, layer_end, sink);
            if(c->error) break;
            c->pos = layer_end;
        } else {
            mt_mvt_skip_field(c, tag & 7);
        }
    }
    return !c->error;
}
