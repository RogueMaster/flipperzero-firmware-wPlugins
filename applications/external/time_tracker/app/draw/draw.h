#ifndef DRAW_H
#define DRAW_H

#include <gui/canvas.h>

typedef struct {
    char name[50];
    bool running;
    bool completed;
    uint32_t total_minutes; // without the current session
    uint32_t session_seconds; // since the last start, 0 when stopped
} TimerScreen;

typedef struct {
    const char* label; // NULL: value takes the whole row
    const char* value;
} DetailsRow;

void draw_timer(Canvas* canvas, const TimerScreen* timer);
void draw_details(
    Canvas* canvas,
    const char* state,
    const DetailsRow* rows,
    uint16_t count,
    uint16_t offset);

#endif // DRAW_H
