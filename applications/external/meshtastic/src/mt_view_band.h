// Band scan: the noise across the LoRa band, measured with the Flipper's own Sub-GHz
// radio (a CC1101). It cannot hear LoRa as such, but it can say how strong whatever is
// on each frequency is: where the band is quiet, and where something is in the way.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

typedef struct MtViewBand MtViewBand;

MtViewBand* mt_view_band_alloc(MtModel* model);
void mt_view_band_free(MtViewBand* view);
View* mt_view_band_get_view(MtViewBand* view);

// The scan has the Sub-GHz radio to itself: called on the GUI thread as the screen is
// shown, before it takes the radio, and as it is left, after it has given it back.
typedef void (*MtViewBandRadioCallback)(void* context, bool scanning);
void mt_view_band_set_radio_callback(
    MtViewBand* view,
    MtViewBandRadioCallback callback,
    void* context);
