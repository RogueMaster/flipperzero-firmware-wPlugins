#pragma once

// The app's icons. Some are drawn by Ink, the rest here.

#include <gui/canvas.h>

#ifdef __cplusplus
extern "C" {
#endif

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

/** Draw a 9x9 glyph with its top left at x, y, in the current color. */
void scout_draw_glyph(Canvas* canvas, ScoutGlyph glyph, int32_t x, int32_t y);

#ifdef __cplusplus
}
#endif
