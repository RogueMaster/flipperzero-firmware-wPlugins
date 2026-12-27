// Morse keyer: OK is a straight key, with a sidetone on the speaker; what is keyed is
// read as it comes and sent as a text message. A way around a keyboard with no space.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewKeyer MtViewKeyer;

// Right: send what was keyed to `to`. Called on the GUI thread.
typedef void (
    *MtViewKeyerSendCallback)(void* context, uint32_t to, uint8_t channel, const char* text);
// Up or Down changed the speed. Called on the GUI thread.
typedef void (*MtViewKeyerSpeedCallback)(void* context, uint8_t wpm);

MtViewKeyer* mt_view_keyer_alloc(MtModel* model);
void mt_view_keyer_free(MtViewKeyer* view);
View* mt_view_keyer_get_view(MtViewKeyer* view);
void mt_view_keyer_set_send_callback(
    MtViewKeyer* view,
    MtViewKeyerSendCallback callback,
    void* context);
void mt_view_keyer_set_speed_callback(
    MtViewKeyer* view,
    MtViewKeyerSpeedCallback callback,
    void* context);

// Who the message goes to, and the speed to start at; it starts empty.
void mt_view_keyer_set_target(MtViewKeyer* view, uint32_t to, uint8_t channel, uint8_t wpm);
