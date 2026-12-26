#include "scout_draw.h"
#include "../ink/ink.h"

void scout_draw_glyph(Canvas* canvas, ScoutGlyph glyph, int32_t x, int32_t y) {
    switch(glyph) {
    case ScoutGlyphScan: // field rings
        canvas_draw_circle(canvas, x + 4, y + 4, 4);
        canvas_draw_circle(canvas, x + 4, y + 4, 2);
        canvas_draw_dot(canvas, x + 4, y + 4);
        break;
    case ScoutGlyphGuide: // open book
        canvas_draw_frame(canvas, x, y + 1, 9, 7);
        canvas_draw_line(canvas, x + 4, y + 1, x + 4, y + 7);
        canvas_draw_line(canvas, x + 1, y + 3, x + 2, y + 3);
        canvas_draw_line(canvas, x + 6, y + 3, x + 7, y + 3);
        canvas_draw_line(canvas, x + 1, y + 5, x + 2, y + 5);
        canvas_draw_line(canvas, x + 6, y + 5, x + 7, y + 5);
        break;
    case ScoutGlyphInfo:
        canvas_draw_circle(canvas, x + 4, y + 4, 4);
        canvas_draw_dot(canvas, x + 4, y + 2);
        canvas_draw_line(canvas, x + 4, y + 4, x + 4, y + 6);
        break;
    case ScoutGlyphCheck:
        ink_glyph(canvas, x, y, InkGlyphCheck);
        break;
    case ScoutGlyphDash:
        canvas_draw_line(canvas, x + 2, y + 5, x + 6, y + 5);
        break;
    case ScoutGlyphList:
        for(int32_t row = 0; row < 3; row++) {
            canvas_draw_dot(canvas, x, y + 2 + row * 3);
            canvas_draw_line(canvas, x + 2, y + 2 + row * 3, x + 8, y + 2 + row * 3);
        }
        break;
    case ScoutGlyphTag: // key fob with its ring hole
        canvas_draw_rframe(canvas, x, y + 1, 9, 7, 2);
        canvas_draw_circle(canvas, x + 2, y + 4, 1);
        break;
    case ScoutGlyphFolder:
        ink_glyph(canvas, x, y, InkGlyphFolder);
        break;
    case ScoutGlyphCross: // two pixels thick, like the check
        canvas_draw_line(canvas, x + 1, y + 1, x + 7, y + 7);
        canvas_draw_line(canvas, x + 2, y + 1, x + 8, y + 7);
        canvas_draw_line(canvas, x + 7, y + 1, x + 1, y + 7);
        canvas_draw_line(canvas, x + 8, y + 1, x + 2, y + 7);
        break;
    case ScoutGlyphLock: // padlock, its keyhole left open
        canvas_draw_line(canvas, x + 3, y, x + 5, y);
        canvas_draw_line(canvas, x + 2, y + 1, x + 2, y + 3);
        canvas_draw_line(canvas, x + 6, y + 1, x + 6, y + 3);
        canvas_draw_box(canvas, x + 1, y + 4, 7, 2);
        canvas_draw_box(canvas, x + 1, y + 6, 3, 2);
        canvas_draw_box(canvas, x + 5, y + 6, 3, 2);
        canvas_draw_line(canvas, x + 1, y + 8, x + 7, y + 8);
        break;
    case ScoutGlyphUnknown:
        ink_glyph(canvas, x, y, InkGlyphUnknown);
        break;
    case ScoutGlyphAgain: // a ring open at the top right, its arrow head there
        canvas_draw_line(canvas, x + 3, y + 1, x + 6, y + 1);
        canvas_draw_line(canvas, x + 5, y, x + 5, y + 2);
        canvas_draw_dot(canvas, x + 2, y + 2);
        canvas_draw_line(canvas, x + 1, y + 3, x + 1, y + 5);
        canvas_draw_dot(canvas, x + 2, y + 6);
        canvas_draw_line(canvas, x + 3, y + 7, x + 5, y + 7);
        canvas_draw_dot(canvas, x + 6, y + 6);
        canvas_draw_line(canvas, x + 7, y + 4, x + 7, y + 5);
        break;
    case ScoutGlyphNone:
    default:
        break;
    }
}
