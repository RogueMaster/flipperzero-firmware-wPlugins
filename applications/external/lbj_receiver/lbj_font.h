/**
 * Chinese text for route and station names: glyphs and Unicode values of GB2312
 * characters, read from the font file that is installed with the app (tools/make_font.py).
 */
#pragma once

#include <storage/storage.h>

#include "views/lbj_draw.h"

typedef struct LbjFont LbjFont;

LbjFont* lbj_font_alloc(Storage* storage);
void lbj_font_free(LbjFont* font);

/** False when the font file is missing or not what was expected. */
bool lbj_font_is_loaded(LbjFont* font);

/**
 * Glyphs for a route name, one cell per character (ASCII is drawn full width).
 * @param route   LBJ_ROUTE_BYTES of GB2312, space padded
 * @param glyphs  receives the cells
 * @return number of cells, 0 if the font is not loaded or the name is blank
 */
uint8_t lbj_font_render_route(
    LbjFont* font,
    const uint8_t* route,
    uint8_t glyphs[LBJ_ROUTE_CELLS][LBJ_GLYPH_BYTES]);

/** The same for a station name of the timetable. */
uint8_t lbj_font_render_station(
    LbjFont* font,
    const uint8_t* station,
    uint8_t glyphs[LBJ_STATION_CELLS][LBJ_GLYPH_BYTES]);

/**
 * Route name as UTF-8 with the padding removed. Characters the font file does
 * not know come out as '?'.
 */
void lbj_font_route_utf8(LbjFont* font, const uint8_t* route, FuriString* text);
