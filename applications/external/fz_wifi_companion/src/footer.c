#include "footer.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* Match Flipper 1.5.1 elements_button_* geometry and Common/Button* key artwork.
 * Unlike the SDK's fixed center position, the OK button can move between its
 * neighbors. References: flipperdevices/flipperzero-firmware, tag 1.5.1,
 * applications/services/gui/elements.c and assets/icons/Common/Button*.png. */
static const uint8_t left_icon[] = {8, 12, 14, 15, 14, 12, 8};
static const uint8_t center_icon[] = {28, 34, 93, 93, 93, 34, 28};
static const uint8_t right_icon[] = {1, 3, 7, 15, 7, 3, 1};
enum {
    Left,
    Center,
    Right,
    ButtonCount,
    Gap = 2,
    Height = 12
};
typedef struct {
    char text[24];
    bool present;
    unsigned x, width;
} Button;

static unsigned widths(Canvas* canvas, Button buttons[ButtonCount]) {
    unsigned total = 0, count = 0;
    for(unsigned i = 0; i < ButtonCount; ++i) {
        Button* b = &buttons[i];
        b->width = b->present ? canvas_string_width(canvas, b->text) + (i == Center ? 18u : 16u) :
                                0;
        total += b->width;
        count += b->present;
    }
    return total + (count ? (count - 1) * Gap : 0);
}
static void shorten(char text[24]) {
    size_t n = strlen(text);
    if(n >= 3 && !strcmp(text + n - 3, "...")) n -= 3;
    if(n) --n;
    if(n > 20) n = 20;
    text[n] = 0;
    if(n) memcpy(text + n, "...", 4);
}
static void button(Canvas* canvas, const Button* b, unsigned key, unsigned height) {
    if(!b->present) return;
    unsigned body_x = b->x + (key == Left ? 0 : 3);
    unsigned body_width = b->width - (key == Center ? 6 : 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, body_x, height - Height, body_width, Height);
    for(unsigned i = 0; i < 3; ++i) {
        if(key != Left)
            canvas_draw_line(
                canvas, body_x - 1 - i, height - 1, body_x - 1 - i, height - Height + i);
        if(key != Right)
            canvas_draw_line(
                canvas,
                body_x + body_width + i,
                height - 1,
                body_x + body_width + i,
                height - Height + i);
    }
    canvas_set_color(canvas, ColorWhite);
    unsigned icon_x = key == Right ? body_x + body_width - 7 : body_x + (key == Left ? 3 : 1);
    unsigned text_x = body_x + (key == Left ? 10 : key == Center ? 11 : 3);
    canvas_draw_xbm(
        canvas,
        icon_x,
        height - 10,
        key == Center ? 7 : 4,
        7,
        key == Left   ? left_icon :
        key == Center ? center_icon :
                        right_icon);
    canvas_draw_str(canvas, text_x, height - 3, b->text);
}
void fw_footer_draw(Canvas* canvas, const char* left, const char* center, const char* right) {
    const char* labels[] = {left, center, right};
    Button buttons[ButtonCount] = {0};
    unsigned width = (unsigned)canvas_width(canvas), height = (unsigned)canvas_height(canvas);
    if(height < Height) return;
    canvas_set_font(canvas, FontSecondary);
    for(unsigned i = 0; i < ButtonCount; ++i) {
        snprintf(buttons[i].text, sizeof(buttons[i].text), "%.23s", labels[i] ? labels[i] : "");
        buttons[i].present = buttons[i].text[0] != 0;
    }
    /* Current menus fit without shortening. Reserve icons, padding, sloped edges
     * and gaps before positioning; future long combinations receive ellipses. */
    while(widths(canvas, buttons) > width) {
        unsigned largest = ButtonCount;
        for(unsigned i = 0; i < ButtonCount; ++i)
            if(buttons[i].text[0] &&
               (largest == ButtonCount || buttons[i].width > buttons[largest].width))
                largest = i;
        if(largest == ButtonCount) return; /* Canvas cannot even fit the key icons. */
        shorten(buttons[largest].text);
    }
    buttons[Right].x = width - buttons[Right].width;
    if(buttons[Center].present) {
        unsigned low = buttons[Left].width + (buttons[Left].present ? Gap : 0);
        unsigned high =
            buttons[Right].x - (buttons[Right].present ? Gap : 0) - buttons[Center].width;
        unsigned middle = (width - buttons[Center].width) / 2;
        buttons[Center].x = middle < low ? low : middle > high ? high : middle;
    }
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, height - Height, width, Height);
    for(unsigned i = 0; i < ButtonCount; ++i)
        button(canvas, &buttons[i], i, height);
    canvas_set_color(canvas, ColorBlack);
}
