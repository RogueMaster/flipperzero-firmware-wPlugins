/* Writes a line of text over a picture, row by row. No Flipper dependency. */
#pragma once
#include <stdint.h>

#define OVERLAY_MAX 20 /* characters */

typedef enum {
    OverlayOff,
    OverlayTop,
    OverlayMiddle,
    OverlayBottom,
    OverlayCount,
} OverlayPosition;

/* Draws the part of the text that is on row y of a width x height RGB picture. */
void overlay_row(
    const char* text,
    OverlayPosition position,
    int width,
    int height,
    int y,
    uint8_t* rgb);
