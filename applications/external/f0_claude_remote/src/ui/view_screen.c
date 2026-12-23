#include "view_screen.h"

static const ViewRectangle view_screen_rectangle = {.x = 0, .y = 0, .width = 128, .height = 64};

const ViewRectangle* view_screen(void) {
    return &view_screen_rectangle;
}
