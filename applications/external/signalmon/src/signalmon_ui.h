#pragma once

#include <gui/canvas.h>
#include "signalmon_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Render the currently active Signalmon screen onto a 128x64 Flipper Canvas. */
void signalmon_ui_render(Canvas* canvas, const SignalmonState* state, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
