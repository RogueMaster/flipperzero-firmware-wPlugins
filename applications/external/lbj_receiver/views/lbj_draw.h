/**
 * What the screens look like. Only the canvas is used here, so the same
 * code draws on the Flipper and in the host renderer (test/render).
 */
#pragma once

#include <gui/canvas.h>

#include "../lbj_names.h"
#include "../lbj_store.h"
#include "../lbj_timetable.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Route and station names are drawn with 12x12 glyphs, 2 bytes per row, XBM bit order */
#define LBJ_GLYPH_SIZE    12
#define LBJ_GLYPH_BYTES   24
#define LBJ_ROUTE_CELLS   LBJ_ROUTE_BYTES
#define LBJ_STATION_CELLS (LBJ_STATION_BYTES / 2)

#define LBJ_MAIN_ROWS 4

typedef struct {
    uint32_t now; /**< ms tick */
    int16_t rssi; /**< dBm */
    bool external; /**< receiving with an external CC1101 module */
    const char* error; /**< why the radio is not receiving, NULL when it is */
    uint32_t sync_count;
    uint32_t codewords;
    bool have_time; /**< a time broadcast was received */
    uint8_t hour;
    uint8_t minute;
} LbjStatus;

typedef struct {
    LbjTrain trains[LBJ_STORE_CAPACITY];
    uint8_t count;
    uint8_t selected;
    uint8_t top; /**< first row on screen */
    LbjStatus status;
} LbjMainModel;

typedef struct {
    LbjTrain train;
    uint8_t position; /**< place in the list, 1 = newest; 0 when it has dropped out */
    uint8_t total;
    uint8_t route_cells;
    uint8_t route_glyphs[LBJ_ROUTE_CELLS][LBJ_GLYPH_BYTES];
    uint8_t origin_cells; /**< both 0 when the train is not in the timetable */
    uint8_t origin_glyphs[LBJ_STATION_CELLS][LBJ_GLYPH_BYTES];
    uint8_t destination_cells;
    uint8_t destination_glyphs[LBJ_STATION_CELLS][LBJ_GLYPH_BYTES];
    /* In English these take the place of the glyphs, and the cells are 0 */
    char route_text[LBJ_ENGLISH_SIZE];
    char origin_text[LBJ_ENGLISH_SIZE];
    char destination_text[LBJ_ENGLISH_SIZE];
    uint32_t now;
} LbjDetailModel;

/** 20261229 as 2026-12-29 */
void lbj_format_date(char* text, size_t size, uint32_t date);

void lbj_draw_main(Canvas* canvas, const LbjMainModel* model);
void lbj_draw_detail(Canvas* canvas, const LbjDetailModel* model);
void lbj_draw_sync(Canvas* canvas, const LbjTimetableInfo* info);

#ifdef __cplusplus
}
#endif
