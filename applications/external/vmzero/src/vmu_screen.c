/* The VMU's 48x32 LCD drawn 2x on the Flipper's 128x64 canvas. Composition and
 * drawing are split across threads: the app thread composes, the GUI thread's
 * callback only blits. vmu_core_pixel() is already in the VMU's orientation. */
#include "vmu_screen.h"

#include <furi.h>
#include <stdio.h>
#include <string.h>

#define VMU_W 48
#define VMU_H 32
#define SCALE 2

/* The letterbox margins, either side of the 96px-wide picture. */
#define VMU_SIDE_W (128 - VMU_FRAME_W) / 2

/* The letterbox sidebars: a 45-degree hatch, mirrored about the picture. Games that
 * bound the play field with a thin dark line lose that edge against plain white,
 * and a border rule would mark only the vertical edges while costing two of the 64
 * rows. The 4x4 tiles hold one lit pixel per row, so every row has 4 and every
 * column 16 (crosshatching bands instead). The right tile is the exact horizontal
 * reversal of the left, not the opposite slant, which would be offset a pixel.
 * LSB-first, as canvas_draw_xbm() expects.
 */
static const uint8_t vmu_margin_left[] = {
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
    0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88, 0x11, 0x11, 0x22, 0x22, 0x44, 0x44, 0x88, 0x88,
};
static const uint8_t vmu_margin_right[] = {
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
    0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11, 0x88, 0x88, 0x44, 0x44, 0x22, 0x22, 0x11, 0x11,
};
_Static_assert(
    sizeof(vmu_margin_left) == (VMU_SIDE_W / 8) * VMU_FRAME_H,
    "left margin tile must be exactly one sidebar at one byte per 8 pixels");
_Static_assert(
    sizeof(vmu_margin_right) == (VMU_SIDE_W / 8) * VMU_FRAME_H,
    "right margin tile must be exactly one sidebar at one byte per 8 pixels");

void vmu_screen_render(const VmuCore* core, uint8_t* out, bool* on) {
    furi_assert(core);
    furi_assert(out);

    memset(out, 0, VMU_FRAME_BYTES);

    /* `on` is reported but deliberately not acted on: some games clear the LCD
     * controller's enable bit on an idle auto-off (SkiesOfArcadiaPinataQuest and
     * LinearWatch at about 59.5 s) while their picture stays in RAM exactly as it
     * was, and no input restores the bit. Honouring it here blanked a game that
     * was still there, with only the sidebars drawn around the hole. */
    *on = vmu_core_screen_on(core);

    for(int y = 0; y < VMU_H; y++) {
        for(int x = 0; x < VMU_W; x++) {
            if(!vmu_core_pixel(core, x, y)) continue;
            for(int dy = 0; dy < SCALE; dy++) {
                for(int dx = 0; dx < SCALE; dx++) {
                    int px = x * SCALE + dx, py = y * SCALE + dy;
                    out[py * VMU_FRAME_STRIDE + px / 8] |= 1u << (px & 7);
                }
            }
        }
    }
}

void vmu_screen_blit(Canvas* canvas, const uint8_t* image) {
    furi_assert(canvas);
    furi_assert(image);

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, 0, 128, 64);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    /* The sidebars are drawn here rather than composed into the frame, so the
     * composed picture stays exactly the VMU's own output and nothing about the
     * LCD depends on how the host frames it. */
    canvas_draw_xbm(canvas, 0, 0, VMU_SIDE_W, VMU_FRAME_H, vmu_margin_left);
    canvas_draw_xbm(canvas, 128 - VMU_SIDE_W, 0, VMU_SIDE_W, VMU_FRAME_H, vmu_margin_right);

    canvas_draw_xbm(canvas, (128 - VMU_FRAME_W) / 2, 0, VMU_FRAME_W, VMU_FRAME_H, image);
}

/* Draw straight from a core, for the host-side checks only: rendering happens
 * here, so this is not safe from a draw callback. */
void vmu_screen_draw(Canvas* canvas, const VmuCore* core) {
    furi_assert(core);
    uint8_t image[VMU_FRAME_BYTES];
    bool on;

    vmu_screen_render(core, image, &on);
    vmu_screen_blit(canvas, image);
}
