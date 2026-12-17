#include "vmu_splash.h"

/* The launch animation: a circular Archimedean spiral fitted to the project's
 * logo, 2.73 turns at its stroke-to-pitch ratio. Not a per-pixel copy, but the
 * same proportions and openings at both ends. */
static const int8_t vmu_spiral_points[] = {
    1,   2,   -2,  3,   -5,  1,   -5,  -2,  -4,  -4,  -3,  -6,  0,   -7,  2,   -7,  5,   -7,
    7,   -5,  8,   -3,  9,   -1,  9,   1,   9,   4,   8,   6,   7,   8,   5,   10,  3,   11,
    0,   12,  -2,  12,  -4,  11,  -7,  10,  -9,  9,   -11, 7,   -12, 5,   -13, 3,   -14, 1,
    -14, -2,  -14, -4,  -13, -6,  -12, -9,  -10, -11, -9,  -12, -7,  -14, -5,  -15, -2,  -16,
    0,   -16, 2,   -16, 5,   -16, 7,   -15, 9,   -14, 11,  -13, 13,  -11, 15,  -9,  16,  -7,
    17,  -5,  18,  -3,  18,  0,   18,  2,   18,  5,   17,  7,   16,  9,   15,  11,  14,  13,
    12,  15,  10,  17,  8,   18,  6,   19,  4,   20,  2,   20,  -1,  20,  -3,  20,  -6,  20,
    -8,  19,  -10, 18,  -12, 17,  -14, 16,  -16, 14,  -18, 13,  -19, 11,  -20, 8,   -21, 6,
    -22, 4,   -22, 2,   -23, -1,  -23, -3,  -22, -6,  -22, -8,  -21, -10, -20, -12, -19, -14,
    -17, -16, -15, -18, -14, -20, -12, -21, -9,  -22, -7,  -23, -5,  -24, -3,  -24, 0,   -25,
    2,   -25, 5,   -25, 7,   -24, 9,   -24, 12,  -23, 14,  -22, 16,  -20, 18,  -19, 19,  -17,
    21,  -15, 22,  -14, 24,  -11, 25,  -9,  26,  -7,  26,  -5,  27,  -2,
};

#define VMU_SPIRAL_CX 64
#define VMU_SPIRAL_CY 32

/* The brush: one half-width per row of a disc VMU_SPIRAL_STROKE px across, so 2
 * paints 5 px. A disc, not offset lines: shifting vertically widens horizontal
 * parts of the curve and not vertical ones, which reads as an ink pen. Generate
 * with tools/brush_table.py. */
#define VMU_SPIRAL_STROKE 4
static const int8_t vmu_brush[] = {1, 2, 2, 1};
#define VMU_BRUSH_ROWS ((int)(sizeof(vmu_brush) / sizeof(vmu_brush[0])))

_Static_assert(
    sizeof(vmu_brush) / sizeof(vmu_brush[0]) == VMU_SPIRAL_STROKE,
    "vmu_brush must have one row per pixel of VMU_SPIRAL_STROKE; regenerate it");

static void vmu_spiral_stamp(Canvas* canvas, int x, int y) {
    for(int row = 0; row < VMU_BRUSH_ROWS; row++) {
        int dy = row - (VMU_BRUSH_ROWS - 1) / 2;
        int half = vmu_brush[row];
        for(int dx = -half; dx <= half; dx++) {
            canvas_draw_dot(canvas, x + dx, y + dy);
        }
    }
}

void vmu_splash_draw(Canvas* canvas, uint32_t step, uint32_t steps) {
    if(steps == 0 || step == 0) return;
    if(step > steps) step = steps;

    canvas_set_color(canvas, ColorBlack);

    /* The name first, so the spiral draws over it if they ever touch. The baseline
     * is one descender up from the bottom edge, taken from the font's metrics. */
    canvas_set_font(canvas, FontPrimary);
    const CanvasFontParameters* font = canvas_get_font_params(canvas, FontPrimary);
    int baseline = 64 - 1 - font->descender;
    canvas_draw_str(canvas, 0, baseline, "VMZero");

    /* Reveal a longer prefix of the same polyline rather than a shorter spiral: a
     * shorter one moves its last point every frame and the line appears to swing
     * around, whereas a prefix ends where the curve goes and reads as tracing. */
    size_t points = sizeof(vmu_spiral_points) / (2 * sizeof(int8_t));
    size_t shown = (size_t)((uint64_t)step * (points - 1) / steps);
    if(shown == 0) return;

    /* Stamp along each segment at most one pixel apart, so the disc never skips a
     * pixel on the longer segments. */
    int x_prev = VMU_SPIRAL_CX + vmu_spiral_points[0];
    int y_prev = VMU_SPIRAL_CY + vmu_spiral_points[1];
    vmu_spiral_stamp(canvas, x_prev, y_prev);
    for(size_t i = 0; i < shown; i++) {
        int x = VMU_SPIRAL_CX + vmu_spiral_points[2 * (i + 1)];
        int y = VMU_SPIRAL_CY + vmu_spiral_points[2 * (i + 1) + 1];
        int dx = x - x_prev;
        int dy = y - y_prev;
        int n = (dx < 0 ? -dx : dx);
        if((dy < 0 ? -dy : dy) > n) n = dy < 0 ? -dy : dy;
        for(int k = 1; k <= n; k++) {
            vmu_spiral_stamp(canvas, x_prev + (dx * k) / n, y_prev + (dy * k) / n);
        }
        x_prev = x;
        y_prev = y;
    }
}
