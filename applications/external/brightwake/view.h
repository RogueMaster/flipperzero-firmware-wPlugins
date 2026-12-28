#pragma once
#include "flight.h"

// Draws one picture into fb: 16 bytes a row, bit 0 leftmost, 1 = a lit line or dot. Pages other than the map and
// the shipyard come out blank: ui.c draws those.
void view_render(const Game* g, uint8_t* fb);

// Turns that into the screen's own layout (a byte is eight dots down), ready to copy over in one go.
// dark: lit dots stay clear and the rest is inked. flip: upside down, for the left-handed setting.
void view_pages(const uint8_t* fb, uint8_t* pages, bool dark, bool flip);

int view_text_w(const char* s, int scale);

// How much work the last picture was, for the notes and the tests.
extern int view_faces; // drawn
extern int view_queued; // the most sorted in one go
