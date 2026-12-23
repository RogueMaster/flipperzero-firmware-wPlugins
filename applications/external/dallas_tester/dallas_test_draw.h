#pragma once

#include <gui/canvas.h>
#include "dallas_test_worker.h"

// Screens that need only a Canvas and plain values, so they can be rendered on a PC. No icons,
// elements_* or View here: the waiting screen has an icon, so the view draws it.

// Live readout; needs samples_ok > 0.
void dallas_test_draw_result(Canvas* canvas, const DallasTestResult* r);

// Shown for DallasTestResult.bus_fault.
void dallas_test_draw_bus_fault(Canvas* canvas);
