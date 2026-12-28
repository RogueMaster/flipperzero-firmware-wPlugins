#pragma once
#include <gui/canvas.h>
#include "flight.h"

// The words on a page. The app thread writes them, the GUI thread (which has little stack) only draws them.
#define PAGE_ROWS 6
typedef struct {
    uint8_t ui, rows, sel, top, total, feet;
    bool msg; // the last foot line is news, not a caption
    char title[34], right[16];
    Row row[PAGE_ROWS];
    char foot[2][34];
} Page;

bool ui_is_list(int ui); // drawn from a Page, not by view.c
void ui_make(Page* p, const Game* g);
void ui_draw(Canvas* c, const Page* p);
