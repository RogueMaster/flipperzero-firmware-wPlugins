#pragma once

#include <gui/canvas.h>

#include "../core/layout.h"
#include "../core/unassigned_look.h"

void view_ok_button_draw(
    Canvas* canvas,
    const Layout* layout,
    const LayoutCell* flash,
    UnassignedLook look);
