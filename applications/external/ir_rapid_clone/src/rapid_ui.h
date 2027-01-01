#pragma once

#include "rapid_batch.h"
#include <gui/view.h>

typedef struct {
    size_t selected;
} RapidMenuModel;

// Only immutable preset data and a snapshot of the slots cross into the GUI thread.
typedef struct {
    const RapidPreset* preset;
    size_t step;
    size_t learned;
    bool recorded[RAPID_MAX_BUTTONS];
    const char* status;
} RapidCaptureModel;

void rapid_menu_draw(Canvas* canvas, void* model);
void rapid_capture_draw(Canvas* canvas, void* model);
