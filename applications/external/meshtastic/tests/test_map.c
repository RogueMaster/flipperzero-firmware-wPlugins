// Host test for mt_pmtiles and mt_map, on an archive tools/mapslim.py made: the fixture
// (the VLA at zooms 6-10), or MT_MAP_FILE. With MT_MAP_PBM set to a folder, the pictures
// are written there to look at. Built by run_tests.sh.
// SPDX-License-Identifier: GPL-3.0-only
#include "../src/mt_geo.h"
#include "../src/mt_map.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned reads;

static bool file_read(void* context, uint64_t offset, void* buf, size_t len) {
    FILE* f = context;
    reads++;
    return fseek(f, (long)offset, SEEK_SET) == 0 && fread(buf, 1, len, f) == len;
}

static void write_pbm(const char* dir, const char* name, const MtMap* map, const uint8_t* bits) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.pbm", dir, name);
    FILE* f = fopen(path, "w");
    assert(f);
    fprintf(f, "P1\n%d %d\n", MT_MAP_W, MT_MAP_H);
    for(int y = 0; y < MT_MAP_H; y++) {
        for(int x = 0; x < MT_MAP_W; x++)
            fputc(mt_map_pixel(bits, x, y) ? '1' : '0', f);
        fputc('\n', f);
    }
    fclose(f);
    printf(
        "  %s: %u tiles, %u missing, %u labels:",
        name,
        map->tiles_drawn,
        map->tiles_missing,
        map->label_count);
    for(int i = 0; i < map->label_count; i++) {
        printf(
            " %s%s@%d,%d",
            map->labels[i].poi ? "*" : "",
            map->labels[i].text,
            map->labels[i].x,
            map->labels[i].y);
    }
    printf("\n");
}

static int pixels(const uint8_t* bits) {
    int n = 0;
    for(int y = 0; y < MT_MAP_H; y++)
        for(int x = 0; x < MT_MAP_W; x++)
            n += mt_map_pixel(bits, x, y);
    return n;
}

static bool give_up(void* context) {
    int* left = context;
    return --*left < 0;
}

int main(int argc, char** argv) {
    (void)argc;
    // Tile ids, as the pmtiles Python package gives them.
    assert(mt_pm_tile_id(0, 0, 0) == 0);
    assert(mt_pm_tile_id(1, 1, 0) == 4);
    assert(mt_pm_tile_id(6, 12, 25) == 2184);
    assert(mt_pm_tile_id(12, 823, 1635) == 8947823);
    assert(mt_pm_tile_id(14, 3294, 6540) == 143165177);
    assert(mt_pm_tile_id(16, 65535, 1) == 5726623057ULL);

    const char* path = getenv("MT_MAP_FILE");
    char fixture[512];
    if(!path) {
        snprintf(fixture, sizeof(fixture), "%s", MT_MAP_FIXTURE);
        path = fixture;
    }
    FILE* f = fopen(path, "rb");
    if(!f) {
        printf("test_map: no %s\n", path);
        return 1;
    }
    static MtMap map;
    assert(mt_map_open(&map, file_read, f));
    assert(map.header.min_zoom <= map.header.max_zoom);

    // Not an archive this can draw: the reader says so and draws nothing.
    static MtMap none;
    FILE* self = fopen(argv[0], "rb");
    assert(self && !mt_map_open(&none, file_read, self));
    fclose(self);

    const char* pbm = getenv("MT_MAP_PBM");
    static uint8_t bits[MT_MAP_BYTES];
    // Base Camp, the VLA's middle.
    const int32_t lat = 340784000, lon = -1076184000;
    int drawn = 0;
    for(uint8_t zoom = mt_map_min_zoom(&map); zoom <= mt_map_max_zoom(&map); zoom++) {
        int32_t x, y;
        mt_geo_world_px(lat, lon, zoom, &x, &y);
        reads = 0;
        assert(mt_map_draw(&map, x - MT_MAP_W / 2, y - MT_MAP_H / 2, zoom, bits, NULL, NULL));
        char name[16];
        snprintf(name, sizeof(name), "vla_z%02u", zoom);
        if(pbm) write_pbm(pbm, name, &map, bits);
        if(pbm) printf("    %d px, %u reads\n", pixels(bits), reads);
        assert(map.tiles_drawn > 0);
        drawn += pixels(bits) > 0;
    }
    assert(drawn > 0);

    // Off the archive's area: nothing there, and no trouble.
    int32_t x, y;
    mt_geo_world_px(476062000, -1223321000, 10, &x, &y);
    assert(mt_map_draw(&map, x, y, 10, bits, NULL, NULL));
    assert(map.tiles_drawn == 0 && pixels(bits) == 0);

    // Given up on, partway.
    int left = 2;
    mt_geo_world_px(lat, lon, map.header.max_zoom, &x, &y);
    assert(!mt_map_draw(&map, x - 64, y - 32, map.header.max_zoom, bits, give_up, &left));

    fclose(f);
    printf("test_map: ok\n");
    return 0;
}
