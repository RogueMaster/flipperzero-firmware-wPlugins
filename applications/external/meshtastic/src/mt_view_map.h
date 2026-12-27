// The map: the nodes that have said where they are, on a map from the SD card
// (apps_data/meshtastic/map.pmtiles, made by tools/mapslim.py), or on a blank one without
// it. The arrows move it, OK zooms in and OK held zooms out.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "mt_model.h"
#include <gui/view.h>

#define MT_MAP_PATH EXT_PATH("apps_data/meshtastic/map.pmtiles")

typedef struct MtViewMap MtViewMap;

// focus: the node to start on, the mesh as a whole when 0 (or it has no position).
MtViewMap* mt_view_map_alloc(MtModel* model, uint32_t focus);
void mt_view_map_free(MtViewMap* view);
View* mt_view_map_get_view(MtViewMap* view);

// The nodes again, where they are now. Safe to call from any thread.
void mt_view_map_update(MtViewMap* view);
