#pragma once

#include <gui/canvas.h>

#include "vmu_core.h"

/* The VMU LCD, rendered 2x into a 96x64 1bpp XBM: 12 bytes a row, 64 rows. */
#define VMU_FRAME_W      96
#define VMU_FRAME_H      64
#define VMU_FRAME_STRIDE (VMU_FRAME_W / 8)
#define VMU_FRAME_BYTES  (VMU_FRAME_H * VMU_FRAME_STRIDE)

/* Compose the VMU's picture into an XBM, off the emulator thread. `on` reports
 * whether the LCD controller is enabled, which some games clear on an idle
 * auto-off; the pixels stay valid either way. */
void vmu_screen_render(const VmuCore* core, uint8_t* out, bool* on);

/* Draw a composed frame: the LCD centred, with sidebars so the play area's edge is
 * visible. No text: canvas text is not transparent and would punch a hole. */
void vmu_screen_blit(Canvas* canvas, const uint8_t* image);

/* Draw straight from a core (used by the host-side checks, not by the app). */
void vmu_screen_draw(Canvas* canvas, const VmuCore* core);
