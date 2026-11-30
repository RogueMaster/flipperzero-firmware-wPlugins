#include "boar_book.h"

#include <stdio.h>

typedef struct {
    const char* title;
    const char* lines[3];
} BoarBookPage;

static const BoarBookPage pages[] = {
    {"Ohm's law", {"V = I x R", "I = V / R", "R = V / I"}},
    {"DC power", {"P = V x I", "P = I x I x R", "P = V x V / R"}},
    {"Resistors",
     {"Series: add resistances", "Parallel: add reciprocals,", "then invert the sum."}},
    {"Wavelength", {"In free space:", "wave (m) = 299.792458", "divided by f (MHz)."}},
    {"RSSI", {"Signal level in dBm.", "Closer to 0 means stronger.", "A peak is not a decode."}},
    {"CC1101 RX", {"300-348 MHz", "387-464 MHz", "779-928 MHz"}},
};

enum {
    PageCount = sizeof(pages) / sizeof(pages[0])
};

size_t boar_book_move(size_t page, bool forward) {
    return (page + (forward ? 1 : PageCount - 1)) % PageCount;
}

void boar_book_draw(Canvas* canvas, size_t page) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, pages[page].title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < 3; ++i) {
        canvas_draw_str(canvas, 3, 22 + 9 * i, pages[page].lines[i]);
    }
    char position[12];
    snprintf(position, sizeof(position), "%u/%u", (unsigned)page + 1, (unsigned)PageCount);
    canvas_draw_str(canvas, 3, 49, "Left / Right");
    canvas_draw_str_aligned(canvas, 125, 49, AlignRight, AlignBottom, position);
}
