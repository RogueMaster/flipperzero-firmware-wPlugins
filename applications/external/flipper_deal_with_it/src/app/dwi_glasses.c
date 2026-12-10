#include "include/app/dwi_glasses.h"

#define BYTES_PER_ROW ((DWI_GLASSES_W + 7) / 8)

/* XBM bit order: the least significant bit is the leftmost pixel of each byte. */
static const uint8_t glasses_bits[DWI_GLASSES_H * BYTES_PER_ROW] = {
    0xFF, 0xFF, 0xFF, 0x03, 0xEB, 0xCF, 0xFA, 0x03, 0xD6, 0xCF,
    0xF5, 0x01, 0xAC, 0x87, 0xEB, 0x00, 0xF8, 0x03, 0x7F, 0x00,
};

void dwi_glasses_draw(Canvas* canvas, int32_t x, int32_t y) {
    for(int32_t row = 0; row < DWI_GLASSES_H; row++) {
        int32_t top = y + row * DWI_GLASSES_SCALE;
        if(top < 0) {
            continue;
        }
        for(int32_t col = 0; col < DWI_GLASSES_W; col++) {
            if(glasses_bits[row * BYTES_PER_ROW + col / 8] & (1U << (col % 8))) {
                canvas_draw_box(
                    canvas, x + col * DWI_GLASSES_SCALE, top, DWI_GLASSES_SCALE, DWI_GLASSES_SCALE);
            }
        }
    }
}
