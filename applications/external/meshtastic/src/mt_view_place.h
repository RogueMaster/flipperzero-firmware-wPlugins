// Location tags: a tag stuck at a known spot holds its coordinates (a geo: link). Read,
// it sets the radio's fixed position, standing in for the GPS the add-on lacks; or the
// radio's own position is written to a tag (Right switches between the two).
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewPlace MtViewPlace;

// OK on a place read from a tag: make it the radio's fixed position. alt_m is NULL when
// the tag has no altitude. Called on the GUI thread.
typedef void (
    *MtViewPlaceSetCallback)(void* context, int32_t lat_i, int32_t lon_i, const int32_t* alt_m);

MtViewPlace* mt_view_place_alloc(MtModel* model);
void mt_view_place_free(MtViewPlace* view);
View* mt_view_place_get_view(MtViewPlace* view);
void mt_view_place_set_set_callback(
    MtViewPlace* view,
    MtViewPlaceSetCallback callback,
    void* context);

// Redraw (Chirpy's frames). Safe to call from any thread.
void mt_view_place_update(MtViewPlace* view);
