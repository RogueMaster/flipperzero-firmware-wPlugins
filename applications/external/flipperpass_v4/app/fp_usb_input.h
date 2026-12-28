#pragma once
#include "fp_app.h"

bool fp_usb_input_start(FpApp* app);
bool fp_usb_input_poll(FpApp* app);
/* Hide the code before enabling CDC; drawing confirmation comes from draw_cb. */
void fp_usb_input_arm(FpApp* app);
void fp_usb_input_hidden_drawn(FpApp* app);
void fp_usb_input_stop(FpApp* app);
/* Accept only from the physical OK handler; result goes to the existing draft. */
bool fp_usb_input_accept(FpApp* app);
