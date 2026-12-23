#pragma once

#include <gui/canvas.h>
#include <stdbool.h>
#include <stdint.h>

#include "../core/keymap_key.h"
#include "../core/layout.h"
#include "../core/plate_fit.h"
#include "../core/unassigned_look.h"

/* edge is the outline's column the plate keeps; beside it stand the tap, the joint, then the
 * hold. */
typedef struct {
    KeymapKey key;
    int32_t y;
    int32_t edge;
    bool edge_left;
    PlateFitPlate fit;
} ViewRingPlate;

void view_ring_plate_draw(
    Canvas* canvas,
    const ViewRingPlate* plate,
    const Layout* layout,
    const LayoutCell* flash,
    UnassignedLook look);
