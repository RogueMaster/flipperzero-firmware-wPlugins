#pragma once

#include <gui/canvas.h>
#include <stddef.h>
#include <stdint.h>

#include "../core/unassigned_look.h"
#include "view_point.h"

/* x and y in the canvas's own types, so each passes to a draw call uncast. */
typedef struct {
    int32_t x;
    int32_t y;
    size_t width;
} ViewPlate;

void view_plate_draw_white_str(Canvas* canvas, const ViewPoint* point, const char* str);

void view_plate_draw_white_icon(Canvas* canvas, const ViewPoint* point, const Icon* icon);

void view_plate_draw_outline(Canvas* canvas, const ViewPlate* plate);

void view_plate_draw_solid(Canvas* canvas, const ViewPlate* plate);

void view_plate_draw_cleared_outline(Canvas* canvas, const ViewPlate* plate);

void view_plate_draw_fill(Canvas* canvas, const ViewPlate* plate);

void view_plate_draw_split(Canvas* canvas, const ViewPlate* plate, size_t hold_width);

void view_plate_draw_lone_mark(Canvas* canvas, const ViewPoint* point, const Icon* mark);

void view_plate_draw_unassigned(Canvas* canvas, const ViewPlate* plate, UnassignedLook look);
