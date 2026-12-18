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
} ScoutGlyph;

/** Bold title over a rule. Tabs are inverted: "< left" at the left says Left fires it, "right >"
 *  at the right that Right opens it. Either may be NULL. */
void scout_draw_header(Canvas* canvas, const char* title, const char* left, const char* right);

/** A 3x7 arrow with its top left at x, y, in the current color. */
void scout_draw_arrow(Canvas* canvas, int32_t x, int32_t y, bool left);

/** Bold title over a rule, with plain info text at the right; the title is cut to fit. */
void scout_draw_header_info(Canvas* canvas, const char* title, const char* info);

/** Draw a 9x9 glyph with its top left at x, y, in the current color. */
void scout_draw_glyph(Canvas* canvas, ScoutGlyph glyph, int32_t x, int32_t y);

#ifdef __cplusplus
}
#endif
