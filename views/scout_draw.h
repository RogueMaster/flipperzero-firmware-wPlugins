#pragma once

// Drawing shared by every screen, so they all look like one app.

#include <gui/canvas.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOUT_HEADER_BOTTOM (13)
#define SCOUT_GLYPH_SIZE    (9)

typedef enum {
    ScoutGlyphNone,
    ScoutGlyphScan,
    ScoutGlyphGuide,
    ScoutGlyphInfo,
    ScoutGlyphCheck,
    ScoutGlyphDash,
    ScoutGlyphList,
    ScoutGlyphTag,
    ScoutGlyphFolder,
    ScoutGlyphCross,
    ScoutGlyphLock,
    ScoutGlyphUnknown,
    ScoutGlyphAgain,
} ScoutGlyph;

/** Bold title over a rule. tab, inverted at the right with an arrow, says what Right opens; NULL
 *  or empty for none. */
void scout_draw_header(Canvas* canvas, const char* title, const char* tab);

/** A 3x7 arrow to the right with its top left at x, y, in the current color. */
void scout_draw_arrow(Canvas* canvas, int32_t x, int32_t y);

/** Whether title and info both fit whole in scout_draw_header_info(). */
bool scout_draw_header_fits(Canvas* canvas, const char* title, const char* info);

/** Bold title over a rule, with plain info text at the right; the title is cut to fit. */
void scout_draw_header_info(Canvas* canvas, const char* title, const char* info);

/** Draw a 9x9 glyph with its top left at x, y, in the current color. */
void scout_draw_glyph(Canvas* canvas, ScoutGlyph glyph, int32_t x, int32_t y);

#ifdef __cplusplus
}
#endif
