#pragma once
#include "fp_app.h"
#include <gui/canvas.h>
void fp_ui_draw(Canvas* canvas, FpApp* app);
void fp_ui_input(FpApp* app, const InputEvent* event);

void fp_ui_lock(FpApp* app);

bool fp_ui_contains_secrets(const FpApp* app);

bool fp_ui_tick(FpApp* app);
